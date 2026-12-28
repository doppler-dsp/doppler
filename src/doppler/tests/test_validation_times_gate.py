"""The sweep spot checks' times are reported, and none of them fails a run.

`scripts/check_validation_times.py` once failed a run on a time: two trains
on a 1.01 s row (doppler#3447), whose runner was slower, and a pull request
on a check that uses every core, whose runner had fewer than the box that
estimated it (doppler#4189). A time is the machine's as much as the code's, so
it is now only reported. A check with no row, a row that cannot be read and a
log with no timings still fail, and no clock decides those.

The report reads each row against its run's speed. That is held on the sweep
timings of four real CI runs, kept as fixtures (the ctest lines only).
"""

from __future__ import annotations

import importlib.util
import math
import statistics
from typing import TYPE_CHECKING

import pytest

from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from collections.abc import Callable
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


def _budget(gate: ModuleType) -> dict[str, tuple[float, str]]:
    rows, bad = gate.parse_budget(gate.BUDGET.read_text(encoding="utf-8"))
    assert bad == []
    return rows


def _run(gate: ModuleType, name: str) -> dict[str, float]:
    text = (FIXTURES / f"{name}.txt").read_text(encoding="utf-8")
    budget = _budget(gate)
    return {t: s for t, s in gate.parse_ctest(text).items() if t in budget}


def test_the_runner_moves_the_speed_not_the_row(gate: ModuleType) -> None:
    """Read against its run, a row is no noisier than a typical one."""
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
    # the runners once each is read against its run.
    rows = [t for t in budget if all(ran.get(t, 0.0) > 0 for ran, _ in runs)]
    noise = statistics.median(spread(t, True) for t in rows)
    assert spread(ROW, False) > 2 * noise
    assert spread(ROW, True) <= noise


def test_too_few_rows_read_no_speed(gate: ModuleType) -> None:
    """Below SPEED_MIN_ROWS the ratio is read as it is."""
    budget = {f"t{i}": (1.0, "") for i in range(3)}
    ran = {"t0": 1.0, "t1": 1.0, "t2": 2.5}
    assert gate.compare(ran, budget) == (["t2"], [], 1.0)


@pytest.fixture
def main(
    gate: ModuleType,
    monkeypatch: pytest.MonkeyPatch,
    tmp_path: Path,
    capsys: pytest.CaptureFixture[str],
) -> Callable[..., tuple[int, str]]:
    """The gate's exit code and output on (seconds by test, extra rows)."""
    rows = [f"t{i}" for i in range(gate.SPEED_MIN_ROWS + 1)]
    monkeypatch.setattr(gate, "BUDGET", tmp_path / "table")
    monkeypatch.setattr(gate, "ROOT", tmp_path)
    monkeypatch.setattr(gate, "sweep_tests", lambda _: {*rows, "fresh"})
    monkeypatch.delenv("GITHUB_ACTIONS", raising=False)

    def run(
        took: dict[str, float], extra: str = "", scale: float = 1.0
    ) -> tuple[int, str]:
        gate.BUDGET.write_text(
            "".join(f"{t}  3.0\n" for t in rows) + extra, encoding="utf-8"
        )
        log = tmp_path / "ctest.log"
        log.write_text(
            "".join(
                f"1/9 Test #1: {t} ....   Passed    {s:.2f} sec\n"
                for t, s in {
                    **dict.fromkeys(rows, 3.0 * scale),
                    **took,
                }.items()
            ),
            encoding="utf-8",
        )
        monkeypatch.setattr("sys.argv", ["check", "--ctest-log", str(log)])
        rc = gate.main()
        return rc, capsys.readouterr().out

    return run


@pytest.mark.parametrize("ci", [False, True])
def test_a_check_at_ten_times_its_row_is_named_and_passes(
    main: Callable[..., tuple[int, str]],
    monkeypatch: pytest.MonkeyPatch,
    ci: bool,
) -> None:
    if ci:
        monkeypatch.setenv("GITHUB_ACTIONS", "true")
    rc, out = main({"t3": 30.0})
    assert rc == 0
    assert "LONGER        t3: 30.00 s, and its row says 3.0" in out
    assert "    t3  30.0  # MEASURED: 30.00 s" in out
    warned = [ln for ln in out.splitlines() if ln.startswith("::warning ")]
    assert len(warned) == ci
    assert "t3: 30.00 s" in "".join(warned) or not ci
    assert "1 longer and 0 shorter" in out.splitlines()[-1]


def test_a_check_far_under_its_row_is_named_and_passes(
    main: Callable[..., tuple[int, str]],
) -> None:
    rc, out = main({"t3": 0.3})
    assert rc == 0
    assert "SHORTER       t3: 0.30 s" in out
    assert "::warning" not in out


def test_a_check_too_short_to_read_is_not_named(
    main: Callable[..., tuple[int, str]],
) -> None:
    """It is the time it took that counts: 0.1 s grown to 30 s is named."""
    row = "fresh  0.1\n"
    rc, out = main({"fresh": 1.9}, extra=row)
    assert (rc, "LONGER" in out) == (0, False)
    rc, out = main({"fresh": 30.0}, extra=row)
    assert (rc, "LONGER        fresh: 30.00 s" in out) == (0, True)


def test_a_slower_runner_names_nobody(
    main: Callable[..., tuple[int, str]],
) -> None:
    rc, out = main({}, scale=10.0)
    assert rc == 0
    assert out.count("\n") == 1
    assert "at x10.00 of the table; 0 longer and 0 shorter" in out


def test_a_check_with_no_row_fails(
    main: Callable[..., tuple[int, str]],
) -> None:
    """The row it prints is at the table's scale; with it, the run passes."""
    row = "fresh  4.0  # MEASURED: 2.00 s in a run at x0.50 of this table"
    rc, out = main({"fresh": 2.0}, scale=0.5)
    assert (rc, row in out) == (1, True)
    assert "FAILED, 1 with no row" in out.splitlines()[-1]
    rc, out = main({"fresh": 2.0}, extra=f"{row}\n", scale=0.5)
    assert (rc, row in out) == (0, False)


@pytest.mark.parametrize(
    "row", ["fresh", "fresh  fast", "fresh  0.0", "fresh  2 s", "t3  4.0"]
)
def test_a_malformed_row_fails(
    main: Callable[..., tuple[int, str]], row: str
) -> None:
    """No seconds, none that read, none at all, or a test's second row."""
    rc, out = main({}, extra=f"{row}  # why\n")
    assert rc == 1
    assert "NOT A ROW" in out
    assert row in out


@pytest.mark.parametrize("text", ["", "No tests were found!!!\n"])
def test_a_log_with_no_timings_fails(
    gate: ModuleType,
    monkeypatch: pytest.MonkeyPatch,
    tmp_path: Path,
    capsys: pytest.CaptureFixture[str],
    text: str,
) -> None:
    log = tmp_path / "ctest.log"
    log.write_text(text, encoding="utf-8")
    monkeypatch.setattr("sys.argv", ["check", "--ctest-log", str(log)])
    assert gate.main() == 1
    assert "no per-test timings" in capsys.readouterr().out
