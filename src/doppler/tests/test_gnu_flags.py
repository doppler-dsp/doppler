"""dp_gnu_flags spells a GCC-style flag for the C driver CMake found.

The function is cmake/dp_gnu_flags.cmake. It is run here through
``cmake -P`` with the variables a clang-cl configure sets (``MSVC`` and
``CMAKE_C_COMPILER_ID=Clang``), so its clang-cl arm is checked on any box,
not only on a Windows runner -- whose clang 20 hides the failure the
-fcx-limited-range rule is for (doppler#3694; the reasons are at the
function).
"""

from __future__ import annotations

import re
import shutil
import subprocess
from typing import TYPE_CHECKING

import pytest

from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from pathlib import Path

REPO = repo_root(__file__)
MODULE = REPO / "cmake" / "dp_gnu_flags.cmake"


def _root_minimum() -> str:
    """The VERSION of the root CMakeLists.txt's cmake_minimum_required."""
    text = (REPO / "CMakeLists.txt").read_text(encoding="utf-8")
    m = re.search(r"cmake_minimum_required\(VERSION ([0-9.]+)", text)
    assert m, "the root CMakeLists.txt names no cmake_minimum_required"
    return m.group(1)


def _flags(tmp_path: Path, *flags: str, clang_cl: bool = True) -> list[str]:
    """What dp_gnu_flags gives for ``flags``, as a list.

    Parameters
    ----------
    tmp_path : Path
        Where the driving script is written.
    *flags : str
        The GCC-style flags, as a CMakeLists.txt would name them.
    clang_cl : bool
        Configure as clang-cl (``MSVC`` and a Clang compiler ID) or as
        gcc on a POSIX box.

    Returns
    -------
    list of str
        The flags as the compiler would be handed them.
    """
    cmake = shutil.which("cmake")
    assert cmake, "cmake is not on PATH; dp_gnu_flags cannot be run"
    driver = (
        "set(MSVC 1)\nset(CMAKE_C_COMPILER_ID Clang)\n"
        if clang_cl
        else "set(CMAKE_C_COMPILER_ID GNU)\n"
    )
    # The root's minimum, so the module runs under the policies the real
    # configure gives it. A bare `cmake -P` sets none: CMake 3.x then leaves
    # CMP0057 unset and if() has no IN_LIST (the CI image's 3.28.3), while
    # CMake 4 sets every policy up to 3.5 regardless, which hid it on 4.2.3.
    script = tmp_path / "drive.cmake"
    script.write_text(
        f"cmake_minimum_required(VERSION {_root_minimum()})\n"
        f'{driver}include("{MODULE.as_posix()}")\n'
        f"dp_gnu_flags(out {' '.join(flags)})\n"
        'message(STATUS "flags=${out}")\n',
        encoding="utf-8",
    )
    r = subprocess.run(
        [cmake, "-P", str(script)],
        capture_output=True,
        text=True,
        check=True,
    )
    line = next(x for x in r.stdout.splitlines() if "flags=" in x)
    return line.split("flags=", 1)[1].split(";")


def test_clang_cl_gets_each_gcc_flag_behind_clang(tmp_path: Path) -> None:
    got = _flags(tmp_path, "-O3", "-funroll-loops", "-ffp-contract=off")
    assert got == [
        "/clang:-O3",
        "/clang:-funroll-loops",
        "/clang:-ffp-contract=off",
    ]


def test_clang_cl_takes_a_warning_flag_bare(tmp_path: Path) -> None:
    """Behind /clang: a -W flag is accepted and then ignored."""
    got = _flags(tmp_path, "-ffp-contract=off", "-Wno-overriding-option")
    assert got == ["/clang:-ffp-contract=off", "-Wno-overriding-option"]


@pytest.mark.parametrize(
    "flags",
    [
        ("-O3", "-funroll-loops", "-fno-fast-math", "-ffp-contract=off"),
        ("-fno-fast-math",),
    ],
)
def test_clang_cl_turning_fast_math_off_keeps_complex_math_inline(
    tmp_path: Path, flags: tuple[str, ...]
) -> None:
    """Else __muldc3/__divdc3, which the MSVC link cannot resolve.

    Last, because clang 21 resets a range named before -fno-fast-math."""
    got = _flags(tmp_path, *flags)
    assert got == [f"/clang:{f}" for f in flags] + [
        "/clang:-fcx-limited-range"
    ]


def test_elsewhere_every_flag_is_verbatim(tmp_path: Path) -> None:
    flags = ("-O3", "-fno-fast-math", "-ffp-contract=off", "-Wno-x")
    got = _flags(tmp_path, *flags, clang_cl=False)
    assert got == list(flags)
