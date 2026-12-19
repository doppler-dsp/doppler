"""The gate that keeps the dft module free of FFT, proven by sabotage.

``scripts/check_dft_isolation.py`` scans the module's directories under
``--root``. Each test seeds a small tree in ``tmp_path`` and runs the gate
over it, so the scan, the empty-state rule and the forbidden patterns are all
exercised, not just the file reader.

The planted cases are the sabotage: a clean tree is green, and each forbidden
line added to it turns the gate red. A gate that stays green under a planted
violation is a gate that checks nothing, so the planted cases are the claim.
"""

from __future__ import annotations

import subprocess
import sys
from typing import TYPE_CHECKING

import pytest

from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from pathlib import Path

REPO = repo_root(__file__)
SCRIPT = REPO / "scripts" / "check_dft_isolation.py"

SRC = "native/src/dft/matrix_core.c"
HDR = "native/inc/doppler/dft/matrix_core.h"
MANIFEST = "modules/dft.toml"

CLEAN_C = (
    '#include "doppler/dft/matrix_core.h"\n'
    '#include "doppler/dp_simd.h"\n'
    "\n"
    "/* The second stage is the dot kernel; dp_fft_ is named here in a\n"
    "   comment and must not count. */\n"
    "size_t dp_dft_matrix_execute_cf32 (void) { return 0; }\n"
)
CLEAN_H = (
    "#ifndef DP_DFT_MATRIX_CORE_H\n"
    "#define DP_DFT_MATRIX_CORE_H\n"
    "// no FFT here either: pffft_ and pocketfft are prose, not code\n"
    "size_t dp_dft_matrix_execute_cf32 (void);\n"
    "#endif\n"
)


def _tree(root: Path, *, declared: bool = True) -> Path:
    """Seed a clean dft module under ``root`` and return ``root``."""
    for rel, body in ((SRC, CLEAN_C), (HDR, CLEAN_H)):
        p = root / rel
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(body)
    if declared:
        m = root / MANIFEST
        m.parent.mkdir(parents=True, exist_ok=True)
        m.write_text('[module.dft]\nobjects = ["matrix"]\n')
    return root


def _run(root: Path, *files: Path):
    args = [sys.executable, str(SCRIPT), "--root", str(root)]
    args += [str(f) for f in files]
    return subprocess.run(args, capture_output=True, text=True, cwd=REPO)


def test_a_clean_module_passes(tmp_path: Path) -> None:
    """Comments may name the FFT; dp_dft_* names are not FFT names."""
    r = _run(_tree(tmp_path))
    assert r.returncode == 0, r.stdout + r.stderr
    assert "free of FFT includes and symbols" in r.stdout


@pytest.mark.parametrize(
    "line",
    [
        '#include "doppler/pocketfft/pocketfft.h"',
        "#include <pffft.h>",
        '#include "doppler/fft2d/fft2d_core.h"',
        '#include "doppler/fft/fft_core.h"',
        '#include "fft.h"',
    ],
    ids=["pocketfft", "pffft", "fft2d", "fft-dir", "fft-h"],
)
def test_a_planted_include_fails(tmp_path: Path, line: str) -> None:
    """Each forbidden include, planted once, is red and names the path."""
    root = _tree(tmp_path)
    src = root / SRC
    src.write_text(line + "\n" + src.read_text(encoding="utf-8"))
    r = _run(root)
    assert r.returncode == 1, r.stdout + r.stderr
    assert "includes" in r.stdout


@pytest.mark.parametrize(
    "line",
    [
        "void dp_fft_execute (void *);",
        "static void f (void) { dp_pocketfft_plan (0); }",
        "int dp_fft2d_forward (int);",
        "void pffft_transform (void);",
    ],
    ids=["dp_fft", "dp_pocketfft", "dp_fft2d", "pffft"],
)
def test_a_planted_symbol_fails(tmp_path: Path, line: str) -> None:
    """THE case an include scan misses: a forward declaration or a call.

    Reaching the FFT without a header is the shape someone uses precisely
    when they know an include would be noticed.
    """
    root = _tree(tmp_path)
    src = root / SRC
    src.write_text(src.read_text(encoding="utf-8") + line + "\n")
    r = _run(root)
    assert r.returncode == 1, r.stdout + r.stderr
    assert "references" in r.stdout


def test_a_planted_header_symbol_fails(tmp_path: Path) -> None:
    """The header is scanned too, not only the .c file."""
    root = _tree(tmp_path)
    hdr = root / HDR
    hdr.write_text(
        hdr.read_text(encoding="utf-8") + "void dp_fft_execute (void);\n"
    )
    r = _run(root)
    assert r.returncode == 1, r.stdout + r.stderr


def test_an_undeclared_empty_module_passes_with_a_notice(
    tmp_path: Path,
) -> None:
    """No manifest, no sources: the gate passes and says it is vacuous."""
    r = _run(tmp_path)
    assert r.returncode == 0, r.stdout + r.stderr
    assert "NOTICE" in r.stdout
    assert "passes vacuously" in r.stdout


def test_a_declared_module_with_no_sources_fails(tmp_path: Path) -> None:
    """Once the module is declared, reading nothing is a failure.

    The commit that declares the module also adds its first source, so this
    is the fail-closed state. The sources going missing must not pass.
    """
    m = tmp_path / MANIFEST
    m.parent.mkdir(parents=True)
    m.write_text("[module.dft]\n")
    r = _run(tmp_path)
    assert r.returncode == 1, r.stdout + r.stderr
    assert "read 0 files" in r.stdout


def test_a_named_missing_file_fails(tmp_path: Path) -> None:
    """A path the gate was asked to read but cannot is named, not skipped."""
    good = tmp_path / "matrix_core.c"
    good.write_text(CLEAN_C)
    r = _run(tmp_path, good, tmp_path / "gone.c")
    assert r.returncode == 1, r.stdout + r.stderr
    assert "gone.c" in r.stdout
    assert "did not read" in r.stdout


def test_the_real_tree_is_clean() -> None:
    """The gate as shipped, against the repository as it is today."""
    r = subprocess.run(
        [sys.executable, str(SCRIPT)],
        capture_output=True,
        text=True,
        cwd=REPO,
    )
    assert r.returncode == 0, r.stdout + r.stderr


def test_an_object_directory_is_scanned(tmp_path: Path) -> None:
    """The scope follows the manifest: a planted FFT call in an object's own
    directory is caught, because `modules/dft.toml` declares that object.

    Without this, the gate covered only the module's two directories, and the
    object's sources, which jm places under `<obj>/`, were never read.
    """
    root = _tree(tmp_path)
    obj = root / "native/src/dft_matrix/dft_matrix_core.c"
    obj.parent.mkdir(parents=True)
    obj.write_text("void dp_fft_execute (void);\n")
    m = root / MANIFEST
    m.write_text('[module.dft]\nobjects = ["dft_matrix"]\n')
    r = _run(root)
    assert r.returncode == 1, r.stdout + r.stderr
    assert "dft_matrix_core.c" in r.stdout
