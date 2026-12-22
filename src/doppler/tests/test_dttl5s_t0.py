"""T0 of the 5 s DTTL plan, re-derived from the CSVs it cites.

``native/validation/lock_trials/PLAN_dttl_ber_5s.md`` sets T0, the time
after which a trial's sync counts, from a measurement: the 95th percentile
of ``first_up_s`` for ``rx.demod.sync.locked`` over the 100 trials of the
two 5 s lock-up CSVs, rounded up to a frame boundary.  The plan cites both
files by sha256 as T0's provenance.

That citation was frozen bytes, so changing a column nothing reads (the
machine that ran them, #3776) would have broken it silently.  This test
makes the provenance a recomputation instead:

- the plan's two sha256 lines are the hashes of the tracked files, so a
  change to either file must update the plan in the same commit;
- T0 recomputed from those files, by the plan's own method, is the plan's
  1.333 s, with its stated median, maximum and 95th percentile.
"""

from __future__ import annotations

import csv
import hashlib
import math
import re

from doppler.tests._repo import repo_root

ROOT = repo_root(__file__)
TRIALS = ROOT / "native/validation/lock_trials"
DATA = TRIALS / "data/dttl5s"
PLAN = TRIALS / "PLAN_dttl_ber_5s.md"
FILES = ("lock_trials_dttl5-2p2.csv", "lock_trials_dttl5-2p8.csv")
# One frame of the 415.1 period the plan rounds to: 1000 / 3000 s.
FRAME_S = 1000 / 3000


def _first_sync_times() -> list[float]:
    """``first_up_s`` of every ``rx.demod.sync.locked`` row, both files.

    A trial that never synced has an empty ``first_up_s``; the plan's set
    is the non-empty ones, sorted.
    """
    v = []
    for name in FILES:
        with (DATA / name).open(newline="", encoding="utf-8") as f:
            for row in csv.DictReader(f):
                if row["flag"] == "rx.demod.sync.locked" and row["first_up_s"]:
                    v.append(float(row["first_up_s"]))
    return sorted(v)


def _percentile(v: list[float], q: float) -> float:
    """Linear interpolation at (n - 1) q, the plan's method.

    >>> _percentile([0.0, 1.0, 2.0, 3.0], 0.5)
    1.5
    """
    h = (len(v) - 1) * q
    lo = math.floor(h)
    if lo + 1 == len(v):
        return v[lo]
    return v[lo] + (h - lo) * (v[lo + 1] - v[lo])


def test_the_plan_cites_the_tracked_files_by_their_hashes() -> None:
    plan = PLAN.read_text(encoding="utf-8")
    for name in FILES:
        cited = re.findall(
            rf"^- sha256 \S*{re.escape(name)} = ([0-9a-f]{{64}})$",
            plan,
            re.M,
        )
        actual = hashlib.sha256((DATA / name).read_bytes()).hexdigest()
        assert cited == [actual], (
            f"{name}: the plan cites {cited}, the file is {actual}; "
            "a change to the file updates the plan's sha256 line with it"
        )


def test_t0_is_the_plans_from_the_files_it_cites() -> None:
    v = _first_sync_times()
    assert len(v) == 100, "the plan's set is the 100 trials of both files"
    p95 = _percentile(v, 0.95)
    assert round(p95, 3) == 1.167
    assert round(_percentile(v, 0.5), 3) == 0.711
    assert round(v[-1], 3) == 1.238
    frames = math.ceil(p95 / FRAME_S)
    assert frames == 4
    assert round(frames * FRAME_S, 3) == 1.333
