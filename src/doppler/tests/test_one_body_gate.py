"""The one-body gate, exercised over a copy of the sources it reads.

`scripts/check_one_body.py` holds the functions that byte-equality tests
rely on to one compiled body each (`DP_ONE_BODY`). Two copies of
one inlined function were compiled differently twice -- by GCC 13 on AArch64
(doppler#2831) and by GCC 16 at -march=native with AVX-512 (doppler#3782) --
and both times the twins differed in the last bits.

Each case copies the real sources into a temporary root, changes one, and
points `--root` there, because a gate that can only run against the real
tree cannot be sabotaged. The two sabotages are the two ways the list can
stop meaning anything: a listed function loses its attribute, and a listed
name no longer names a function.
"""

from __future__ import annotations

import importlib.util
import subprocess
import sys
from typing import TYPE_CHECKING

from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from pathlib import Path
    from types import ModuleType

REPO = repo_root(__file__)
SCRIPT = REPO / "scripts" / "check_one_body.py"


def _gate() -> ModuleType:
    """The script as a module, for its ONE_BODY and MACRO."""
    spec = importlib.util.spec_from_file_location("check_one_body", SCRIPT)
    assert spec is not None and spec.loader is not None
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


GATE = _gate()
CORR = "native/src/correlator/correlator_core.c"
MPSK = "native/src/mpsk_receiver/mpsk_receiver_core.c"
COSTAS = "native/src/costas/costas_core.c"


def _seed(tmp_path: Path, source: str, old: str, new: str) -> Path:
    """A root holding the real sources, with one exact edit to `source`."""
    for name in GATE.ONE_BODY:
        text = (REPO / name).read_text(encoding="utf-8")
        if name == source:
            assert text.count(old) == 1, old
            text = text.replace(old, new)
        dst = tmp_path / name
        dst.parent.mkdir(parents=True)
        dst.write_text(text, encoding="utf-8")
    return tmp_path


def _run(root: Path) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        [sys.executable, str(SCRIPT), "--root", str(root)],
        capture_output=True,
        text=True,
    )


def test_the_tree_passes() -> None:
    r = _run(REPO)
    assert r.returncode == 0, r.stdout + r.stderr


def test_the_list_holds_the_function_3782_was_about() -> None:
    """The row and the general frame are the two #3782 found split."""
    assert {"corr2d_row", "corr2d_general_frame"} <= set(GATE.ONE_BODY[CORR])


def test_a_listed_function_without_the_attribute_fails(tmp_path: Path) -> None:
    """Sabotage: corr2d_row back to a plain static, as it was before #3782."""
    root = _seed(
        tmp_path,
        CORR,
        f"{GATE.MACRO} static void\ncorr2d_row (",
        "static void\ncorr2d_row (",
    )
    r = _run(root)
    assert r.returncode == 1, r.stdout + r.stderr
    assert f"corr2d_row does not carry {GATE.MACRO}" in r.stdout


def test_a_listed_name_that_names_no_function_fails(tmp_path: Path) -> None:
    """Sabotage: the function renamed, so the listed name checks nothing."""
    root = _seed(
        tmp_path,
        CORR,
        f"{GATE.MACRO} static void\ncorr2d_general_frame (",
        f"{GATE.MACRO} static void\ncorr2d_general_frame_v2 (",
    )
    r = _run(root)
    assert r.returncode == 1, r.stdout + r.stderr
    assert "corr2d_general_frame is listed" in r.stdout
    assert "defined 0 times" in r.stdout


def test_another_file_without_the_attribute_fails(tmp_path: Path) -> None:
    """Sabotage: a file other than the correlator's is read too."""
    root = _seed(
        tmp_path,
        MPSK,
        f"{GATE.MACRO} static size_t\nmpsk_rx_run_real (",
        "static size_t\nmpsk_rx_run_real (",
    )
    r = _run(root)
    assert r.returncode == 1, r.stdout + r.stderr
    assert f"mpsk_rx_run_real does not carry {GATE.MACRO}" in r.stdout


def test_a_watched_loop_without_the_attribute_fails(tmp_path: Path) -> None:
    """Sabotage: a loop the compiler may build again for a watched caller."""
    root = _seed(
        tmp_path,
        COSTAS,
        f"{GATE.MACRO} static size_t\ncostas_run (",
        "JM_FORCEINLINE static size_t\ncostas_run (",
    )
    r = _run(root)
    assert r.returncode == 1, r.stdout + r.stderr
    assert f"costas_run does not carry {GATE.MACRO}" in r.stdout
