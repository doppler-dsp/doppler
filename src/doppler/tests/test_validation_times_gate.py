"""The sweep spot-check timing gate reads each row against its run's speed.

`scripts/check_validation_times.py --strict` failed two trains on one row
(doppler#3447): validate_mpsk_receiver_ber at 1.01 s against 0.5 s recorded,
on runners whose whole sweep ran x1.27 slower than a green one. The cause
was the runner, not the change, and a sub-second row has the least headroom
against it. The gate now divides each row's ratio by the run's median ratio.

The cases run the gate's judgement over the sweep timings of three real CI
runs, kept as fixtures (the ctest lines only, as `parse_ctest` reads them):

==========  ======  =========  ========================================
fixture     PR      sweep      the row's outcome under the old rule
==========  ======  =========  ========================================
green3421   #3421   369.1 s    0.80 s, passed
red3425     #3425   467.8 s    1.01 s, failed (x2.02)
red3468     #3468   470.1 s    1.01 s, failed (x2.02)
==========  ======  =========  ========================================
"""

from __future__ import annotations

import importlib.util
from typing import TYPE_CHECKING

import pytest

from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from types import ModuleType

REPO = repo_root(__file__)
SCRIPTS = REPO / "scripts"
FIXTURES = REPO / "src" / "doppler" / "tests" / "fixtures" / "validation_times"
RUNS = ("green3421", "red3425", "red3468")
ROW = "validate_mpsk_receiver_ber"


@pytest.fixture
def gate(monkeypatch: pytest.MonkeyPatch) -> ModuleType:
    monkeypatch.syspath_prepend(str(SCRIPTS))
    spec = importlib.util.spec_from_file_location(
        "_t_check_validation_times", SCRIPTS / "check_validation_times.py"
    )
    assert spec and spec.loader
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def _run(gate: ModuleType, name: str) -> dict[str, float]:
    text = (FIXTURES / f"{name}.txt").read_text(encoding="utf-8")
    budget = gate.parse_budget(gate.BUDGET.read_text(encoding="utf-8"))
    return {t: s for t, s in gate.parse_ctest(text).items() if t in budget}


def _budget(gate: ModuleType) -> dict[str, tuple[float, str]]:
    return gate.parse_budget(gate.BUDGET.read_text(encoding="utf-8"))


@pytest.mark.parametrize("name", RUNS)
def test_each_real_run_passes(gate: ModuleType, name: str) -> None:
    over, _, _ = gate.judge(_run(gate, name), _budget(gate), strict=True)
    assert over == []


def test_the_runner_moves_the_speed_not_the_verdict(gate: ModuleType) -> None:
    """Under the table #3425 and #3468 failed on, the row reads the same."""
    budget = _budget(gate)
    budget[ROW] = (0.5, "")
    rel = []
    for name in RUNS:
        ran = _run(gate, name)
        speed = gate.run_speed(ran, budget)
        rel.append(ran[ROW] / budget[ROW][0] / speed)
    # raw ratios 1.60, 2.02, 2.02; read against each run's own speed
    assert max(rel) / min(rel) < 1.02, rel


@pytest.mark.parametrize("name", RUNS)
@pytest.mark.parametrize("row", [ROW, "validate_dll_jitter"])
def test_a_real_x3_on_a_sub_second_row_fails(
    gate: ModuleType, name: str, row: str
) -> None:
    ran = _run(gate, name)
    ran[row] *= 3.0
    over, _, _ = gate.judge(ran, _budget(gate), strict=True)
    assert [o[0] for o in over] == [row]


def test_a_whole_run_slowdown_reads_as_the_runner(gate: ModuleType) -> None:
    """Every row x1.6 slower is a slower runner: no row is over."""
    base = _run(gate, "red3468")
    ran = {t: s * 1.6 for t, s in base.items()}
    over, _, speed = gate.judge(ran, _budget(gate), strict=True)
    assert over == []
    assert speed == pytest.approx(1.6 * gate.run_speed(base, _budget(gate)))


def test_too_few_rows_read_no_speed(gate: ModuleType) -> None:
    """Below SPEED_MIN_ROWS the raw ratio is the verdict, as it was."""
    budget = {f"t{i}": (1.0, "") for i in range(3)}
    ran = {"t0": 1.0, "t1": 1.0, "t2": 2.5}
    over, _, speed = gate.judge(ran, budget, strict=True)
    assert speed == 1.0
    assert [o[0] for o in over] == ["t2"]
