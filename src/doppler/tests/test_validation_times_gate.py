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
rerun3468   #3468   366.1 s    0.82 s, passed (the same commit, rerun)
==========  ======  =========  ========================================
"""

from __future__ import annotations

import importlib.util
import math
import statistics
from typing import TYPE_CHECKING

import pytest

from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from pathlib import Path
    from types import ModuleType

REPO = repo_root(__file__)
SCRIPTS = REPO / "scripts"
FIXTURES = REPO / "src" / "doppler" / "tests" / "fixtures" / "validation_times"
RUNS = ("green3421", "red3425", "red3468", "rerun3468")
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
    runs = []
    for name in RUNS:
        ran = _run(gate, name)
        runs.append((ran, gate.run_speed(ran, budget)))

    def spread(t: str, normalized: bool) -> float:
        r = [
            ran[t] / budget[t][0] / (speed if normalized else 1.0)
            for ran, speed in runs
        ]
        return math.log(max(r) / min(r))

    # The yardstick is the runs' own noise: the median row's spread across
    # the runners once each is read against its run (0.082 in log terms
    # measured, over the 52 rows that never read 0.00 s).
    rows = [t for t in budget if all(ran.get(t, 0.0) > 0 for ran, _ in runs)]
    noise = statistics.median(spread(t, True) for t in rows)
    # Raw, the runners spread this row far past that noise (0.233, x1.26);
    # read against each run's speed it is no noisier than a typical row
    # (0.029).
    assert spread(ROW, False) > 2 * noise
    assert spread(ROW, True) <= noise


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


def test_a_fast_runner_flags_no_stale_row(gate: ModuleType) -> None:
    """Every row x0.35 is a fast runner, not a table gone stale."""
    ran = {t: s * 0.35 for t, s in _run(gate, "red3468").items()}
    _, stale, _ = gate.judge(ran, _budget(gate), strict=True)
    assert stale == []


def test_a_row_cheaper_than_its_run_is_stale(gate: ModuleType) -> None:
    """One row of 2 s or more at x0.3 of its run is a waiver to re-record."""
    ran = _run(gate, "red3468")
    row = "validate_acq_rate_pd"
    assert _budget(gate)[row][0] >= gate.STALE_FLOOR_S
    ran[row] *= 0.3
    _, stale, _ = gate.judge(ran, _budget(gate), strict=True)
    assert [x[0] for x in stale] == [row]


KEEPUP = "validate_wfm_follow_keepup"


def _fast(gate: ModuleType, keepup_s: float) -> dict[str, float]:
    """A run at about x0.5 of the table, as run 51481968050 was (#4017)."""
    base = _run(gate, "red3468")
    k = 0.51 / gate.run_speed(base, _budget(gate))
    return {**{t: s * k for t, s in base.items()}, KEEPUP: keepup_s}


def test_a_paced_row_is_not_read_against_a_fast_runner(
    gate: ModuleType,
) -> None:
    """0.34 s against 0.3 s recorded passes on a runner at x0.51."""
    over, stale, speed = gate.judge(
        _fast(gate, 0.34), _budget(gate), strict=True
    )
    assert speed == pytest.approx(0.51, abs=0.02)
    assert (over, stale) == ([], [])


def test_a_paced_row_past_its_own_seconds_fails(gate: ModuleType) -> None:
    """The mark is no mute button: past the tolerance, it is over."""
    over, _, _ = gate.judge(_fast(gate, 0.61), _budget(gate), strict=True)
    assert [o[0] for o in over] == [KEEPUP]


def test_the_same_row_unmarked_is_read_against_the_runner(
    gate: ModuleType,
) -> None:
    """The failing case the mark exists for: unmarked, 0.34 s is over."""
    budget = {**_budget(gate), KEEPUP: (0.3, "")}
    over, _, _ = gate.judge(_fast(gate, 0.34), budget, strict=True)
    assert [o[0] for o in over] == [KEEPUP]


def test_every_paced_row_waits_on_real_time(gate: ModuleType) -> None:
    """The mark is for a check whose source sleeps, and for no other."""
    marked = [t for t, e in _budget(gate).items() if gate.paced(e)]
    assert KEEPUP in marked
    for name in marked:
        src = REPO / "native/validation" / f"{name[len('validate_') :]}.c"
        assert "dp_thread_sleep_us (" in src.read_text(encoding="utf-8"), name


@pytest.mark.parametrize("strict", [False, True])
@pytest.mark.parametrize("recorded", [False, True])
def test_a_check_with_no_line_fails_on_any_machine(
    gate: ModuleType,
    monkeypatch: pytest.MonkeyPatch,
    tmp_path: Path,
    capsys: pytest.CaptureFixture[str],
    recorded: bool,
    strict: bool,
) -> None:
    """A run at half the table's times, with one check the table lacks.

    It fails without --strict too, and the line it prints is at the table's
    scale: 2.0 s here is 4.0 s there. Added as printed, the same run passes.
    """
    rows = {f"t{i}": 1.0 for i in range(gate.SPEED_MIN_ROWS)}
    log = tmp_path / "ctest.log"
    log.write_text(
        "".join(
            f"1/11 Test #1: {t} ....   Passed    {s:.2f} sec\n"
            for t, s in {**dict.fromkeys(rows, 0.5), "fresh": 2.0}.items()
        ),
        encoding="utf-8",
    )
    line = "fresh  4.0  # NEW: 2.00 s in a run at x0.50 of this table"
    table = tmp_path / "budget"
    table.write_text(
        "".join(f"{t}  {s}\n" for t, s in rows.items())
        + (f"{line}\n" if recorded else ""),
        encoding="utf-8",
    )
    monkeypatch.setattr(gate, "BUDGET", table)
    monkeypatch.setattr(gate, "ROOT", tmp_path)
    monkeypatch.setattr(gate, "sweep_tests", lambda _: {*rows, "fresh"})
    argv = ["check", "--ctest-log", str(log)]
    monkeypatch.setattr("sys.argv", argv + ["--strict"] * strict)
    assert gate.main() == (0 if recorded else 1)
    assert (line in capsys.readouterr().out) == (not recorded)
