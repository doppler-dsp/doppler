"""`scripts/install-uv-pin.sh`: the one fetch of the pinned uv (#3658).

`make install-deps` (through `make install-uv-pin`) and `make ci-run`'s
container bootstrap both run it, so these cases hold both. No network is
touched: `curl` is a stub on a PATH that holds nothing else, and the
"installer" it serves writes a fake `uv` printing the version named in the
URL, the way astral's versioned installer installs that version. The real
uv on the machine is kept off PATH, because on a box at the pin it would
make every case pass for the wrong reason (the script leaves a PATH uv at
the pin alone).
"""

from __future__ import annotations

import shutil
import subprocess
from typing import TYPE_CHECKING

from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from pathlib import Path

SCRIPT = repo_root(__file__) / "scripts" / "install-uv-pin.sh"
PIN = "9.9.9"

#: A stub `curl`: logs its call, then either fails as `curl -f` does on an
#: error page (exit 22) or writes an installer for the URL's version.
CURL = r"""#!/bin/sh
echo "$*" >> "$STUB_LOG"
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
EOF
"""


def _fake_uv(path: Path, version: str) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(f'#!/bin/sh\necho "uv {version}"\n', encoding="utf-8")
    path.chmod(0o755)


def _run(
    tmp_path: Path, *, curl_fails: bool = False, path_uv: str | None = None
) -> tuple[subprocess.CompletedProcess[str], Path, Path]:
    """Run the script into tmp_path/bin with only stubs on PATH."""
    stubs = tmp_path / "stubs"
    stubs.mkdir(exist_ok=True)
    # The few tools the script runs, linked so nothing else (no real uv)
    # is reachable.
    for tool in (
        "awk",
        "cat",
        "chmod",
        "mkdir",
        "mktemp",
        "rm",
        "sh",
        "sleep",
    ):
        found = shutil.which(tool)
        assert found, f"{tool} not on PATH"
        link = stubs / tool
        if not link.exists():
            link.symlink_to(found)
    curl = stubs / "curl"
    curl.write_text(CURL, encoding="utf-8")
    curl.chmod(0o755)
    if path_uv is not None:
        _fake_uv(stubs / "uv", path_uv)
    log = tmp_path / "curl.log"
    env = {
        "PATH": str(stubs),
        "HOME": str(tmp_path / "home"),
        "UV_VERSION": PIN,
        "STUB_LOG": str(log),
    }
    if curl_fails:
        env["CURL_FAILS"] = "1"
    sh = shutil.which("sh")
    assert sh
    bin_dir = tmp_path / "bin"
    r = subprocess.run(
        [sh, str(SCRIPT), str(bin_dir)],
        capture_output=True,
        text=True,
        env=env,
        check=False,
    )
    return r, bin_dir, log


def _version(uv: Path) -> str:
    return subprocess.run(
        [str(uv), "--version"], capture_output=True, text=True, check=True
    ).stdout.split()[1]


def test_a_wrong_version_is_replaced_with_the_pin(tmp_path: Path) -> None:
    # Failing case: swiftgo-ai9465-two's uv 0.13.13 against a 0.13.6 pin.
    _fake_uv(tmp_path / "bin" / "uv", "0.0.1")
    r, bin_dir, log = _run(tmp_path)
    assert r.returncode == 0, r.stderr
    assert _version(bin_dir / "uv") == PIN
    # The versioned installer's path, without its host: spelled whole, the
    # uv-pin gate reads this line as an installer naming a literal.
    assert f"/uv/{PIN}/install.sh" in log.read_text(encoding="utf-8")
    assert "(was 0.0.1)" in r.stderr


def test_a_uv_at_the_pin_is_left_alone(tmp_path: Path) -> None:
    # Negative control: idempotent, so a second install-deps fetches
    # nothing and rewrites nothing.
    uv = tmp_path / "bin" / "uv"
    _fake_uv(uv, PIN)
    before = uv.stat().st_mtime_ns
    r, _, log = _run(tmp_path)
    assert r.returncode == 0, r.stderr
    assert not log.exists(), "fetched although uv was already the pin"
    assert uv.stat().st_mtime_ns == before
    assert "left alone" in r.stderr


def test_a_path_uv_at_the_pin_is_left_alone(tmp_path: Path) -> None:
    # CI's setup-uv puts the pin on PATH; nothing is installed beside it.
    r, bin_dir, log = _run(tmp_path, path_uv=PIN)
    assert r.returncode == 0, r.stderr
    assert not log.exists()
    assert not (bin_dir / "uv").exists()


def test_a_failed_fetch_exits_non_zero(tmp_path: Path) -> None:
    # Failing case: both attempts fail, and the old uv is not reported as
    # the pin.
    _fake_uv(tmp_path / "bin" / "uv", "0.0.1")
    r, bin_dir, log = _run(tmp_path, curl_fails=True)
    assert r.returncode != 0
    calls = log.read_text(encoding="utf-8").splitlines()
    assert len(calls) == 2, "the install is tried twice"
    assert "could not be installed" in r.stderr
    assert _version(bin_dir / "uv") == "0.0.1"
