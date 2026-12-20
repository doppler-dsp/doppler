"""Any installed uv runs the make targets (#3694).

pyproject.toml pins uv to one version, because uv.lock's bytes depend on the
uv that writes it, and a contributor's uv is whatever winget, brew or pacman
installed that day. `scripts/uv-at-pin.sh` keeps the pinned one beside it and
the Makefile puts that first on PATH.

The uv on PATH is a stub with the real refusal's words, and astral's
installer is a stub curl's, so no network is touched. The make-level cases
run the repo's own Makefile with them.
"""

from __future__ import annotations

import os
import subprocess
from typing import TYPE_CHECKING

import pytest

from doppler.tests._platform import posix_only
from doppler.tests._repo import nested_make_env, repo_root

if TYPE_CHECKING:
    from pathlib import Path

pytestmark = posix_only("execs #!/bin/sh stubs by path")

REPO = repo_root(__file__)
PIN = subprocess.run(
    ["python3", "scripts/check_uv_pin.py", "--print-version"],
    cwd=REPO,
    capture_output=True,
    text=True,
    check=True,
).stdout.strip()

REFUSAL = (
    f"error: Required uv version `=={PIN}` does not match the running "
    "version `99.0.0`"
)

# What uv does: `--version` always answers, and whatever reads the project
# is refused.
OFF_PIN = f"""
case "$*" in
--version) echo "uv 99.0.0" ;;
*) echo '{REFUSAL}' >&2; exit 2 ;;
esac
"""

# astral's installer, as install-uv-pin.sh downloads and runs it. The uv it
# installs names its own version, taken from the URL, as its interpreter.
CURL = r"""
echo "$*" >> "$STUBS/curl.log"
[ -z "${CURL_FAILS:-}" ] || exit 22
while [ $# -gt 0 ]; do
  case $1 in
    -o) out=$2; shift ;;
    https://*) url=${1#https://astral.sh/uv/} ;;
  esac
  shift
done
cat > "$out" <<EOF
cat > "\$UV_INSTALL_DIR/uv" <<'UV'
#!/bin/sh
case "\$1" in
--version) echo "uv ${url%%/*}" ;;
*) echo "/python/of/${url%%/*}" ;;
esac
UV
chmod +x "\$UV_INSTALL_DIR/uv"
[ "\${UV_DISABLE_UPDATE:-0}" = 1 ] || echo "\$UV_INSTALL_DIR" > "\$STUBS/receipt"
EOF
"""


def _exe(path: Path, body: str) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text("#!/bin/sh\n" + body, encoding="utf-8")
    path.chmod(0o755)


@pytest.fixture
def env(tmp_path: Path) -> dict[str, str]:
    """A box whose only uv is off the pin."""
    stubs = tmp_path / "my stubs"
    _exe(stubs / "uv", OFF_PIN)
    _exe(stubs / "curl", CURL)
    _exe(stubs / "sleep", "exit 0\n")
    base = nested_make_env("UV", "PYTHON_EXECUTABLE", "JUST_BUILDIT_PYTHON")
    return {
        **base,
        "PATH": f"{stubs}:{os.environ['PATH']}",
        "STUBS": str(stubs),
        "XDG_CACHE_HOME": f"{tmp_path}/my cache",
        "UV_PYTHON": "3.12",
    }


def _fetches(env: dict[str, str]) -> int:
    log = os.path.join(env["STUBS"], "curl.log")
    if not os.path.exists(log):
        return 0
    with open(log, encoding="utf-8") as f:
        return len(f.readlines())


def _script(
    env: dict[str, str], *args: str
) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        ["sh", "scripts/uv-at-pin.sh", "python3", *args],
        cwd=REPO,
        capture_output=True,
        text=True,
        env=env,
    )


def _make(
    tmp_path: Path, env: dict[str, str], *args: str, goal: str = "ask"
) -> subprocess.CompletedProcess[str]:
    """Print the interpreter make chose, and the uv its recipes run."""
    probe = tmp_path / "probe.mk"
    probe.write_text(
        "ask: ; @echo '$(PYTHON_EXECUTABLE)'; $(UV) --version\n"
        "named: ; @echo '$(_PY_UV)'\n",
        encoding="utf-8",
    )
    return subprocess.run(
        ["make", "-s", "-f", "Makefile", "-f", str(probe), goal, *args],
        cwd=REPO,
        capture_output=True,
        text=True,
        env=env,
    )


def test_make_runs_the_pinned_uv_beside_another(
    tmp_path: Path, env: dict[str, str]
) -> None:
    """Failing case: uv's refusal, in every target that reads the project."""
    r = _make(tmp_path, env)
    assert r.stdout.splitlines() == [f"/python/of/{PIN}", f"uv {PIN}"], (
        r.stdout + r.stderr
    )
    assert "99.0.0" in r.stderr and PIN in r.stderr, "said nothing"
    # In full, because make before 4.4 does not export PATH to $(shell).
    named = _make(tmp_path, env, goal="named").stdout
    assert named == f'"{env["XDG_CACHE_HOME"]}/doppler/uv/{PIN}/uv"\n'
    assert _fetches(env) == 1
    again = _make(tmp_path, env)
    assert again.stdout == r.stdout and not again.stderr, again.stderr
    assert _fetches(env) == 1, "fetched again"
    mine = subprocess.run(
        ["uv", "--version"], capture_output=True, text=True, env=env
    )
    assert mine.stdout == "uv 99.0.0\n", "the box's own uv was changed"
    receipt = os.path.join(env["STUBS"], "receipt")
    assert not os.path.exists(receipt), "the receipt names our copy"


def test_a_uv_that_accepts_the_project_is_used_as_it_is(
    env: dict[str, str], tmp_path: Path
) -> None:
    _exe(tmp_path / "my stubs" / "uv", "echo fine\n")
    r = _script(env)
    assert (r.returncode, r.stdout, r.stderr) == (0, "", "")
    assert _fetches(env) == 0


def test_only_the_version_refusal_fetches(
    env: dict[str, str], tmp_path: Path
) -> None:
    """Another uv would fail the same way on, say, a broken uv.toml."""
    _exe(tmp_path / "my stubs" / "uv", "echo 'error: bad uv.toml' >&2\nexit 2")
    r = _script(env)
    assert (r.returncode, r.stdout) == (0, "")
    assert _fetches(env) == 0


def test_a_failed_fetch_says_so_and_names_no_directory(
    tmp_path: Path, env: dict[str, str]
) -> None:
    env["CURL_FAILS"] = "1"
    r = _script(env)
    assert r.returncode != 0 and r.stdout == "", r.stdout
    assert "could not be installed" in r.stderr, r.stderr
    r = _make(tmp_path, env, goal="python-executable-check")
    assert r.returncode != 0
    assert REFUSAL in r.stdout + r.stderr, r.stdout + r.stderr


def test_a_native_make_gets_a_windows_path(
    env: dict[str, str], tmp_path: Path
) -> None:
    """`/c/...` in the PATH of a native process names nothing."""
    _exe(
        tmp_path / "my stubs" / "cygpath",
        f'[ "$1" = -u ] && echo "{tmp_path}/local" || echo "C:$2"\n',
    )
    del env["XDG_CACHE_HOME"]
    env["LOCALAPPDATA"] = "C:\\Users\\a b"
    where = f"{tmp_path}/local/doppler/uv/{PIN}\n"
    assert _script(env, ";").stdout == f"C:{where}"
    assert _script(env, ":").stdout == where


def test_a_caller_naming_a_uv_and_a_goal_about_it_fetch_nothing(
    tmp_path: Path, env: dict[str, str]
) -> None:
    uv = f"UV={env['STUBS']}/uv".replace(" ", "\\ ")
    r = _make(tmp_path, env, uv)
    assert "uv 99.0.0" in r.stdout, r.stdout + r.stderr
    for goal in ("print-uv-version", "bench-pin-check", "help"):
        _make(tmp_path, env, goal=goal)
    assert _fetches(env) == 0
