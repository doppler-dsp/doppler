"""A pass's time is the gaps between the step lines jm prints.

The run log used to say only that a pass ran: 885 seconds, with C 230 s,
Python launches 480 s and empty launches 142 s, all from a hand count. jm
prints a line before each step and no durations, so `phase_times` reads the
arrival time of each line and charges each step the time up to the next. These
tests hold that on fixed stamps, including the two bounds the docstring names
and a run with no Python phase.
"""

from __future__ import annotations

import importlib.util
import json
import sys
from typing import TYPE_CHECKING

from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from pathlib import Path
    from types import ModuleType

SCRIPTS = repo_root(__file__) / "scripts"
BUILD = "  build      project"
C_FIR = "  run        bench_fir_core"
C_NCO = "  run        bench_nco_core"
PY = "  run        pytest --benchmark-only src/doppler/x/test_a.py"
PY2 = "  run        pytest --benchmark-only src/doppler/x/test_b.py"


def _load() -> ModuleType:
    sys.path.insert(0, str(SCRIPTS))
    try:
        spec = importlib.util.spec_from_file_location(
            "bench_interleaved", SCRIPTS / "bench_interleaved.py"
        )
        assert spec and spec.loader
        mod = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(mod)
        return mod
    finally:
        sys.path.remove(str(SCRIPTS))


def test_each_step_runs_to_the_next_step_line() -> None:
    """Build 0.5 s, fir 2 s, nco 3 s, then Python 4 s to the end at 10 s."""
    inter = _load()
    got = inter.phase_times(
        [(0.5, BUILD), (1.0, C_FIR), (3.0, C_NCO), (6.0, PY)],
        started=0.0,
        ended=10.0,
    )
    assert got["jm_build_s"] == 0.5
    assert got["c_binaries_s"] == {
        "bench_fir_core": 2.0,
        "bench_nco_core": 3.0,
    }
    assert got["py_files_s"] == {
        "pytest --benchmark-only src/doppler/x/test_a.py": 4.0
    }
    assert got["c_phase_s"] == 5.0
    assert got["py_phase_s"] == 4.0
    assert got["wall_s"] == 10.0


def test_the_c_phase_ends_at_the_first_python_line() -> None:
    """The listing of Python files is printed after the C work and before the
    first Python step, so it is inside the C phase: the bound the docstring
    names, held here on fixed stamps."""
    inter = _load()
    got = inter.phase_times(
        [(1.0, C_FIR), (4.0, PY), (5.0, PY2)], started=0.0, ended=9.0
    )
    assert got["c_phase_s"] == 3.0
    files = got["py_files_s"]
    assert files["pytest --benchmark-only src/doppler/x/test_a.py"] == 1.0
    assert files["pytest --benchmark-only src/doppler/x/test_b.py"] == 4.0


def test_a_run_with_no_python_phase_has_none() -> None:
    """C-only (`--c-only`): no Python line, so the Python phase is zero and
    the last C binary runs to the end."""
    inter = _load()
    got = inter.phase_times([(1.0, C_FIR), (2.0, C_NCO)], 0.0, 5.0)
    assert got["py_phase_s"] == 0.0
    assert got["py_files_s"] == {}
    assert got["c_binaries_s"]["bench_nco_core"] == 3.0


def test_lines_that_are_not_steps_are_ignored() -> None:
    """Compiler output and pytest's own lines between steps belong to the
    step they sit in; they are not steps and do not split it."""
    inter = _load()
    got = inter.phase_times(
        [
            (1.0, C_FIR),
            (1.5, "[ 40%] Building CXX object x.o"),
            (3.0, C_NCO),
        ],
        0.0,
        4.0,
    )
    assert got["c_binaries_s"] == {
        "bench_fir_core": 2.0,
        "bench_nco_core": 1.0,
    }


def test_the_record_round_trips_through_write_timing(tmp_path: Path) -> None:
    """The per-pass record is one JSON file under build/bench-runs/, written
    whole each time."""
    inter = _load()
    path = tmp_path / "build" / "bench-runs" / "v9.9.9-timing.json"
    inter.write_timing(str(path), {"passes": [{"pass": 1}]})
    assert json.loads(path.read_text(encoding="utf-8")) == {
        "passes": [{"pass": 1}]
    }
