"""The C archive is named for what was built, and holds it (#3820).

``make package-c-tarball`` named the archive with ``uname -m``. On Windows on
Arm that is the shell's architecture, and one machine builds for x64 and for
ARM64 there, so an ARM64 build could be published as ``windows-x86_64``.
The name itself is held with the rest of what the Makefile decides on
Windows, in ``test_makefile_interpreter.py``.
"""

from __future__ import annotations

import struct
import subprocess
import sys
from typing import TYPE_CHECKING

import pytest

from doppler.tests._repo import nested_make_env, repo_root

if TYPE_CHECKING:
    from pathlib import Path

ROOT = repo_root(__file__)
SCRIPT = ROOT / "scripts" / "check_pe_machine.py"
X64, ARM64 = 0x8664, 0xAA64


def _pe(path: Path, machine: int) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    head = b"MZ".ljust(0x3C, b"\0") + struct.pack("<I", 0x80)
    path.write_bytes(
        head.ljust(0x80, b"\0") + b"PE\0\0" + struct.pack("<H", machine)
    )


def _check(prefix: Path, name: str) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        [sys.executable, str(SCRIPT), str(prefix), name],
        capture_output=True,
        text=True,
    )


@pytest.mark.parametrize(
    ("own", "other", "name", "is_"),
    [
        (ARM64, X64, "windows-arm64", "windows-x86_64"),
        (X64, ARM64, "windows-x86_64", "windows-arm64"),
    ],
)
def test_a_binary_of_the_other_machine_is_named(
    tmp_path: Path, own: int, other: int, name: str, is_: str
) -> None:
    _pe(tmp_path / "bin" / "doppler.dll", own)
    r = _check(tmp_path, name)
    assert r.returncode == 0, r.stdout + r.stderr
    _pe(tmp_path / "bin" / "doppler_stream.dll", other)
    r = _check(tmp_path, name)
    assert r.returncode == 1
    assert f"bin/doppler_stream.dll is {is_}, not {name}" in r.stdout


def test_nothing_to_read_is_not_a_pass(tmp_path: Path) -> None:
    assert "no .dll or .exe" in _check(tmp_path, "windows-arm64").stdout
    (tmp_path / "a.dll").write_bytes(b"MZ")
    r = _check(tmp_path, "windows-arm64")
    assert r.returncode == 1
    assert "a.dll is no PE file" in r.stdout


def test_packaging_a_windows_archive_reads_its_binaries() -> None:
    """``make -n``: the recipe asks, for the name the archive gets."""
    for name, asked in (("windows-arm64", True), ("linux-x86_64", False)):
        r = subprocess.run(
            [
                "make",
                "-n",
                "package-c-tarball",
                "VERSION=1.2.3",
                f"C_PLATFORM={name}",
            ],
            cwd=ROOT,
            env=nested_make_env("BUILD_DIR", "C_INSTALL_DIR"),
            capture_output=True,
            text=True,
        )
        assert r.returncode == 0, r.stderr
        assert (f"package-c-prefix {name}" in r.stdout) == asked
        assert f"doppler-1.2.3-{name}." in r.stdout
