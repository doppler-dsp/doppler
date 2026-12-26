"""`make bench-ab-replay`: the rules' error rates from recorded A/A runs."""

from __future__ import annotations

import doctest
import json
import sys
from typing import TYPE_CHECKING

import pytest

from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from pathlib import Path

SCRIPTS = repo_root(__file__) / "scripts"


@pytest.fixture
def replay(monkeypatch):
    before = set(sys.modules)
    monkeypatch.syspath_prepend(str(SCRIPTS))
    import bench_ab_replay

    yield bench_ab_replay
    for name in set(sys.modules) - before:
        del sys.modules[name]


def _run(path: Path, a: str, b: str, rows: dict) -> Path:
    rows = {r: {"passes_a": x, "passes_b": y} for r, (x, y) in rows.items()}
    path.write_text(json.dumps({"a": a, "b": b, "rows": rows}))
    return path


def test_the_doctests(replay) -> None:
    failed, tried = doctest.testmod(replay)
    assert tried > 0 and failed == 0


def test_the_table_counts_both_ways_round_once_and_twice(
    replay, tmp_path
) -> None:
    """Row `q` has two quick passes on one side in the first run only: a
    false SLOWER by the mins, one reading of four, and in no pair twice."""
    even = [1.0, 1.0, 1.0, 1.0, 1.0]
    quick = [0.8, 0.8, 1.0, 1.0, 1.0]
    one = _run(
        tmp_path / "1", "x", "x", {"q": (quick, even), "r": (even,) * 2}
    )
    two = _run(tmp_path / "2", "x", "x", {"q": (even,) * 2, "r": (even,) * 2})
    out = replay.table([replay.load(one), replay.load(two)]).splitlines()
    assert out[0] == "2 run(s), 8 readings; 1 pair(s), 4"
    by = {ln.split()[0]: ln.split()[1:] for ln in out[2:]}
    assert by["least"][0] == "12.50%" and by["least"][3] == "0.00%"
    assert by["both"][0] == "0.00%"
    assert {r[2] for r in by.values()} >= {"100.00%"}


def test_a_run_of_two_commits_is_refused(replay, tmp_path) -> None:
    with pytest.raises(SystemExit, match="not an A/A"):
        replay.load(_run(tmp_path / "1", "x", "y", {}))
