"""`make ci-run`'s bootstrap keeps uv's Python out of the bind-mounted tree.

uv writes absolute symlinks into UV_PYTHON_INSTALL_DIR. Under the checkout
those name `/w/...`, a path only the container has, so on the host the
symlinks dangle and `jm status`'s tree snapshot dies on them, reporting
"drift" (#3589). The install dir must therefore sit outside the checkout
the container mounts at /w.

The bootstrap is run here with a fake uv already in place, so no network is
touched: its version check passes and it execs the command it was given.
"""

from __future__ import annotations

import os
import subprocess
import sys
from typing import TYPE_CHECKING

from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from pathlib import Path

REPO = repo_root(__file__)
BOOTSTRAP = REPO / "scripts" / "ci-run-bootstrap.sh"
PIN = "9.9.9"


def _install_dir(tmp_path: Path) -> str:
    """UV_PYTHON_INSTALL_DIR as the bootstrap exports it, in a fake /w."""
    state = tmp_path / "w" / "build-ci"  # where the container sees it
    uv = state / "uv-bin" / "uv"
    uv.parent.mkdir(parents=True)
    uv.write_text(f'#!/bin/sh\necho "uv {PIN}"\n', encoding="utf-8")
    uv.chmod(0o755)
    env = {**os.environ, "UV_VERSION": PIN}
    r = subprocess.run(
        [
            "sh",
            str(BOOTSTRAP),
            str(state),
            sys.executable,
            "-c",
            "import os; print(os.environ['UV_PYTHON_INSTALL_DIR'])",
        ],
        capture_output=True,
        text=True,
        env=env,
        check=False,
    )
    assert r.returncode == 0, r.stdout + r.stderr
    return r.stdout.strip()


def test_uv_python_is_not_under_the_mounted_checkout(tmp_path: Path) -> None:
    """Under the checkout, the host's jm status snapshot fails (#3589)."""
    mounted = tmp_path / "w"
    got = _install_dir(tmp_path)
    assert got, "the bootstrap exported no UV_PYTHON_INSTALL_DIR"
    assert not got.startswith(str(mounted)), (
        f"UV_PYTHON_INSTALL_DIR={got} is inside the bind mount {mounted}; "
        "uv's absolute links into it dangle on the host"
    )
