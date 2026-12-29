"""The pinned uv on a dev box: `scripts/install-uv-pin.sh` and the
`make install-deps` that runs it (#3658), and which installer `make
install-docs-deps` picks (#3842).

The script is the one fetch of the pinned uv: `make install-deps` and `make
ci-run`'s container bootstrap both run it, so its cases hold both. The
make-level cases run the real `make install-deps` from the repo, because
what #3658 asks is about the target: a uv problem must not stop the system
packages, and must still fail the target with a reason that fits it.

No network is touched. `curl`, `jrx` and `sleep` are stubs that log their
calls; the "installer" the stub curl serves writes a fake `uv` printing the
version named in the URL, the way astral's versioned installer installs
that version. Any real uv is kept off PATH: on a box at the pin it would
make every case pass for the wrong reason (a PATH uv at the pin is left
alone).
"""

from __future__ import annotations

import os
import shutil
import subprocess
from pathlib import Path

import pytest

from doppler.tests._platform import posix_only
from doppler.tests._repo import repo_root

# Every case execs `#!/bin/sh` stubs (uv, curl, jrx, sleep) by path, which
# CreateProcess cannot run, and compares paths an MSYS sh prints against
# Windows ones. What it tests is POSIX-only too: `make install-deps` on a
# dev box is jrx, ~/.local/bin and astral's sh installer. The ci-run
# bootstrap that shares install-uv-pin.sh keeps its Windows coverage in
# test_ci_run_bootstrap.py, which runs everything through `sh`.
pytestmark = posix_only("execs #!/bin/sh stubs by path; install-deps is POSIX")

REPO = repo_root(__file__)
SCRIPT = REPO / "scripts" / "install-uv-pin.sh"
PIN = "9.9.9"

#: A stub `curl`: logs its call, then either fails as `curl -f` does on an
#: error page (exit 22) or writes an installer for the URL's version.
#: OLD_CURL stands for one before 7.71, which refuses an option it does not
#: know; asking for the version is no fetch, so it is not logged.
CURL = r"""#!/bin/sh
case "${OLD_CURL:-} $*" in 1*--retry-all-errors*) exit 2 ;; esac
case "$*" in *--version*) exit 0 ;; esac
echo "$*" >> "$STUB_DIR/curl.log"
[ -n "${CURL_FAILS:-}" ] && exit 22
url= out=
while [ $# -gt 0 ]; do
  case $1 in
    -o) out=$2; shift ;;
    https://*) url=$1 ;;
  esac
  shift
done
v=${url#https://astral.sh/uv/}
v=${v%%/*}
cat > "$out" <<EOF
mkdir -p "\$UV_INSTALL_DIR"
printf '#!/bin/sh\necho "uv $v"\n' > "\$UV_INSTALL_DIR/uv"
chmod +x "\$UV_INSTALL_DIR/uv"
[ "\${UV_DISABLE_UPDATE:-0}" = 1 ] || echo "$v" > "$STUB_DIR/receipt"
EOF
"""

#: Stubs that only log: the script's retry pause, and standard.mk's
#: package install.
LOGGER = '#!/bin/sh\necho "$*" >> "$STUB_DIR/{name}.log"\n'


def _exe(path: Path, text: str) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8")
    path.chmod(0o755)


def _fake_uv(path: Path, version: str) -> None:
    _exe(path, f'#!/bin/sh\necho "uv {version}"\n')


def _stubs(tmp_path: Path, path_uv: str | None) -> Path:
    stubs = tmp_path / "stubs"
    _exe(stubs / "curl", CURL)
    for name in ("sleep", "jrx"):
        _exe(stubs / name, LOGGER.format(name=name))
    if path_uv is not None:
        _fake_uv(stubs / "uv", path_uv)
    return stubs


def _log(stubs: Path, name: str) -> list[str]:
    log = stubs / f"{name}.log"
    return log.read_text(encoding="utf-8").splitlines() if log.exists() else []


def _version(uv: Path) -> str:
    return subprocess.run(
        [str(uv), "--version"], capture_output=True, text=True, check=True
    ).stdout.split()[1]


# ── the script ──────────────────────────────────────────────────────────────


@pytest.mark.parametrize("old", [False, True])
def test_an_old_curl_fetches_the_pin_too(tmp_path: Path, old: bool) -> None:
    """EL8's curl is 7.61. Failing case: it is given --retry-all-errors and
    fetches nothing (#4250). A newer one keeps the option."""
    r, bin_dir, stubs = _run(tmp_path, old_curl=old)
    assert r.returncode == 0, r.stderr
    assert _version(bin_dir / "uv") == PIN
    (call,) = _log(stubs, "curl")
    assert ("--retry-all-errors" in call) is not old, call


@pytest.mark.parametrize("private", [False, True])
def test_a_private_uv_is_not_the_one_self_update_moves(
    tmp_path: Path, private: bool
) -> None:
    """astral's installer writes one receipt per user. Failing case: it names
    bench-ready's copy, and the user's own uv refuses to update itself."""
    r, _, stubs = _run(tmp_path, uv_bin_only=private)
    assert r.returncode == 0, r.stderr
    assert (stubs / "receipt").exists() is not private


def _run(
    tmp_path: Path,
    *,
    curl_fails: bool = False,
    old_curl: bool = False,
    path_uv: str | None = None,
    uv_bin_only: bool = False,
) -> tuple[subprocess.CompletedProcess[str], Path, Path]:
    """Run the script into tmp_path/bin with only the tools it needs."""
    stubs = _stubs(tmp_path, path_uv)
    # The few real tools the script runs, linked beside the stubs so
    # nothing else (no real uv) is reachable.
    for tool in ("awk", "cat", "chmod", "mkdir", "mktemp", "rm", "sh"):
        found = shutil.which(tool)
        assert found, f"{tool} not on PATH"
        (stubs / tool).symlink_to(found)
    env = {
        "PATH": str(stubs),
        "HOME": str(tmp_path / "home"),
        "UV_VERSION": PIN,
        "STUB_DIR": str(stubs),
    }
    if curl_fails:
        env["CURL_FAILS"] = "1"
    if old_curl:
        env["OLD_CURL"] = "1"
    if uv_bin_only:
        env["UV_BIN_ONLY"] = "1"
    bin_dir = tmp_path / "bin"
    r = subprocess.run(
        [str(stubs / "sh"), str(SCRIPT), str(bin_dir)],
        capture_output=True,
        text=True,
        env=env,
        check=False,
    )
    return r, bin_dir, stubs


def test_a_wrong_version_is_replaced_with_the_pin(tmp_path: Path) -> None:
    # Failing case: a box's uv 0.13.13 against a 0.13.6 pin.
    _fake_uv(tmp_path / "bin" / "uv", "0.0.1")
    r, bin_dir, stubs = _run(tmp_path)
    assert r.returncode == 0, r.stderr
    assert _version(bin_dir / "uv") == PIN
    # The versioned installer's path, without its host: spelled whole, the
    # uv-pin gate reads this line as an installer naming a literal.
    assert f"/uv/{PIN}/install.sh" in _log(stubs, "curl")[0]
    assert "(was 0.0.1)" in r.stderr


def test_a_uv_at_the_pin_is_left_alone(tmp_path: Path) -> None:
    # Negative control: idempotent, so a second install-deps fetches
    # nothing and rewrites nothing.
    uv = tmp_path / "bin" / "uv"
    _fake_uv(uv, PIN)
    before = uv.stat().st_mtime_ns
    r, _, stubs = _run(tmp_path)
    assert r.returncode == 0, r.stderr
    assert _log(stubs, "curl") == [], "fetched although uv was the pin"
    assert uv.stat().st_mtime_ns == before
    assert "left alone" in r.stderr


def test_a_path_uv_at_the_pin_is_left_alone(tmp_path: Path) -> None:
    # CI's setup-uv puts the pin on PATH; nothing is installed beside it.
    r, bin_dir, stubs = _run(tmp_path, path_uv=PIN)
    assert r.returncode == 0, r.stderr
    assert _log(stubs, "curl") == []
    assert not (bin_dir / "uv").exists()


def test_bin_only_writes_the_pin_even_when_a_path_uv_is_the_pin(
    tmp_path: Path,
) -> None:
    # make bench-ready runs uv by absolute path, so the pin must land in
    # the bin dir even when a uv at the pin is already on PATH (a distro
    # uv). The default case above is the control: it writes nothing.
    r, bin_dir, stubs = _run(tmp_path, path_uv=PIN, uv_bin_only=True)
    assert r.returncode == 0, r.stderr
    assert _log(stubs, "curl"), "bin-only mode did not fetch"
    assert _version(bin_dir / "uv") == PIN


def test_a_failed_fetch_exits_non_zero(tmp_path: Path) -> None:
    # Failing case: both attempts fail, with one pause between them, and
    # the old uv is not reported as the pin.
    _fake_uv(tmp_path / "bin" / "uv", "0.0.1")
    r, bin_dir, stubs = _run(tmp_path, curl_fails=True)
    assert r.returncode != 0
    assert len(_log(stubs, "curl")) == 2, "the install is tried twice"
    assert _log(stubs, "sleep") == ["5"]
    assert "could not be installed" in r.stderr
    assert _version(bin_dir / "uv") == "0.0.1"


# ── make install-deps ───────────────────────────────────────────────────────


#: What a case must never reach for real: a uv at the pin passes every case
#: for the wrong reason, and a jrx or jbx would install packages on this box.
HIDDEN = ("uv", "uvx", "jrx", "jbx")


def _path_without_real_tools(tmp_path: Path) -> list[str]:
    """This PATH with every real ``HIDDEN`` tool gone and the others kept.

    A directory holding one (``~/.local/bin``, setup-uv's tool cache, or
    ``/usr/bin`` for a packaged uv) is replaced by a mirror of it that
    links everything else.
    """
    out = []
    for i, d in enumerate(os.environ["PATH"].split(os.pathsep)):
        p = Path(d)
        if not any((p / name).exists() for name in HIDDEN):
            out.append(d)
            continue
        mirror = tmp_path / f"path{i}"
        mirror.mkdir()
        for entry in p.iterdir():
            if entry.name not in HIDDEN:
                (mirror / entry.name).symlink_to(entry)
        out.append(str(mirror))
    return out


def _make(
    path: list[str], home: Path, stubs: Path, *args: str, **extra_env: str
) -> subprocess.CompletedProcess[str]:
    """Run the repo's own `make ARGS` with this PATH and a scratch HOME."""
    # The outer `make test-python`'s flags and variables are not this
    # make's: TEST_PATHS and friends would reach it through MAKEFLAGS.
    env = {
        k: v
        for k, v in os.environ.items()
        if k not in ("MAKEFLAGS", "MFLAGS", "MAKELEVEL", "MAKEOVERRIDES")
    }
    env.update(PATH=os.pathsep.join(path), HOME=str(home), STUB_DIR=str(stubs))
    env.update(extra_env)
    return subprocess.run(
        ["make", "-s", "--no-print-directory", *args],
        cwd=REPO,
        capture_output=True,
        text=True,
        env=env,
        check=False,
    )


def _install_deps(
    tmp_path: Path,
    *,
    path_uv: str | None = None,
    pin_bin_on_path: bool = False,
    curl_fails: bool = False,
    extra: tuple[str, ...] = (),
) -> tuple[subprocess.CompletedProcess[str], Path, Path]:
    """`make install-deps` with a scratch HOME and stubbed jrx/curl/sleep."""
    stubs = _stubs(tmp_path, path_uv)
    home = tmp_path / "home"
    pin_bin = home / ".local" / "bin"
    path = [str(stubs), *_path_without_real_tools(tmp_path)]
    if pin_bin_on_path:
        path.insert(0, str(pin_bin))
    env = {"CURL_FAILS": "1"} if curl_fails else {}
    r = _make(
        path, home, stubs, "install-deps", f"UV_VERSION={PIN}", *extra, **env
    )
    return r, pin_bin, stubs


def test_install_deps_ends_at_the_pin_when_its_bin_is_on_path(
    tmp_path: Path,
) -> None:
    # Negative control: the box the target is for. Packages installed,
    # the pin fetched, and PATH resolves it.
    r, pin_bin, stubs = _install_deps(tmp_path, pin_bin_on_path=True)
    assert r.returncode == 0, r.stdout + r.stderr
    assert _log(stubs, "jrx") == ["install-deps"]
    assert _version(pin_bin / "uv") == PIN
    assert "the pin" in r.stdout


def test_a_fresh_box_without_its_bin_on_path_still_gets_its_packages(
    tmp_path: Path,
) -> None:
    # Failing case: no uv at all, and ~/.local/bin not on PATH yet (Arch
    # never adds it; Debian only at a login after it exists). The pin is
    # installed, the packages still are, and the target fails last saying
    # the directory is not on PATH and how to add it.
    r, pin_bin, stubs = _install_deps(tmp_path)
    assert r.returncode != 0
    assert _log(stubs, "jrx") == ["install-deps"], "the packages were skipped"
    assert _version(pin_bin / "uv") == PIN
    assert "no uv on PATH" in r.stdout
    assert f"{pin_bin} is not on PATH" in r.stdout
    assert f'export PATH="{pin_bin}:$PATH"' in r.stdout


def test_a_shadowing_uv_fails_install_deps_after_its_packages(
    tmp_path: Path,
) -> None:
    # Failing case: a package manager's uv 0.0.1 comes first on PATH. The
    # pin goes into ~/.local/bin, the packages are installed, and the
    # target names the uv in the way.
    r, pin_bin, stubs = _install_deps(
        tmp_path, path_uv="0.0.1", pin_bin_on_path=False
    )
    assert r.returncode != 0
    assert _log(stubs, "jrx") == ["install-deps"], "the packages were skipped"
    assert _version(pin_bin / "uv") == PIN
    assert f"{stubs / 'uv'} (0.0.1)" in r.stdout
    assert f"ahead of {stubs}" in r.stdout


@pytest.mark.parametrize("pin_bin_on_path", [False, True])
def test_a_failed_fetch_does_not_stop_the_packages(
    tmp_path: Path, pin_bin_on_path: bool
) -> None:
    # Failing case: astral unreachable. The packages are still installed;
    # the target still fails, and its last words are about the fetch, not
    # PATH: there is no pin at ~/.local/bin/uv to put on PATH, and with
    # ~/.local/bin already on PATH that advice would be false twice.
    r, pin_bin, stubs = _install_deps(
        tmp_path, curl_fails=True, pin_bin_on_path=pin_bin_on_path
    )
    assert r.returncode != 0
    assert _log(stubs, "jrx") == ["install-deps"], "the packages were skipped"
    assert "could not be installed" in r.stderr
    closing = r.stdout.strip().splitlines()
    assert closing, "the target printed no closing message"
    # The message wraps where its line ends; compare its words.
    assert f"was not installed into {pin_bin}" in " ".join(r.stdout.split())
    assert "re-run" in closing[-1]
    assert "is not on PATH" not in r.stdout
    assert "ahead of" not in r.stdout


def test_the_opt_out_installs_packages_and_no_uv(tmp_path: Path) -> None:
    r, pin_bin, stubs = _install_deps(tmp_path, extra=("INSTALL_UV_PIN=0",))
    assert r.returncode == 0, r.stdout + r.stderr
    assert _log(stubs, "jrx") == ["install-deps"]
    assert _log(stubs, "curl") == []
    assert not (pin_bin / "uv").exists()


# ── make install-docs-deps ──────────────────────────────────────────────────

#: A stub `curl` for `curl … | bash`: logs its call and prints an installer
#: that puts a logging `jrx` where the real one goes.
CURL_JRX = r"""#!/bin/sh
echo "$*" >> "$STUB_DIR/curl.log"
cat <<'EOF'
mkdir -p "$HOME/.local/bin"
printf '#!/bin/sh\necho "$*" >> "$STUB_DIR/jrx.log"\n' \
    > "$HOME/.local/bin/jrx"
chmod +x "$HOME/.local/bin/jrx"
EOF
"""


@pytest.mark.parametrize(
    ("present", "runs", "fetches"),
    [
        (("jrx", "jbx"), "jrx", False),
        (("jrx",), "jrx", False),
        (("jbx",), "jbx", False),
        ((), "jrx", True),
    ],
    ids=["both", "jrx-only", "jbx-only", "neither"],
)
def test_install_docs_deps_picks_its_installer(
    tmp_path: Path, present: tuple[str, ...], runs: str, fetches: bool
) -> None:
    """jrx wins, its deprecated name jbx still serves an older box, and only
    a box with neither fetches one. Failing case: branches swapped, so a box
    with both runs jbx, or a box with jbx alone runs a jrx it lacks."""
    stubs = tmp_path / "stubs"
    _exe(stubs / "curl", CURL_JRX)
    # doxygen and dot: the target's closing check that the group provided them.
    for name in (*present, "doxygen", "dot"):
        _exe(stubs / name, LOGGER.format(name=name))
    path = [str(stubs), *_path_without_real_tools(tmp_path)]
    r = _make(path, tmp_path / "home", stubs, "install-docs-deps")
    assert r.returncode == 0, r.stdout + r.stderr
    other = "jbx" if runs == "jrx" else "jrx"
    assert _log(stubs, runs) == ["install-deps -g docs"]
    assert _log(stubs, other) == [], f"{other} ran as well"
    assert len(_log(stubs, "curl")) == int(fetches)
