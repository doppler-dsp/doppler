"""`make bench-ab`'s verdicts: the gate a performance PR is held to (#2759).

The worktrees, builds and timed passes need a bench box and minutes, so they
are exercised by hand (the issue's "reproduces #2744" check). What is pinned
here is the part that decides pass or fail, on synthetic snapshots shaped
like `make bench`'s own JSON: the per-pass best round, the tie rule, and
which verdicts fail the run. The module's doctests run too, so a docstring
example cannot drift from the code.
"""

import ast
import doctest
import importlib.util
import json
import os
import signal
import subprocess
import sys
import threading
import time
from concurrent.futures import ThreadPoolExecutor

import pytest

from doppler.tests._repo import repo_root

REPO = repo_root()
SCRIPTS = REPO / "scripts"


def _load():
    """bench_ab and the bench_interleaved it imported, by path.

    Every module the import adds to `sys.modules` (bench_interleaved,
    bench_report, ...) is removed again. Left there, it is what
    `inspect.getmodule` resolves those NAMES to, so another test's own
    by-path copy of the same script stops matching its functions and
    `doctest` finds nothing in it: test_bench_core_pinning's doctest runs
    read "attempted 0" on every Python leg of train #2772.
    """
    before = set(sys.modules)
    sys.path.insert(0, str(SCRIPTS))
    try:
        spec = importlib.util.spec_from_file_location(
            "bench_ab", SCRIPTS / "bench_ab.py"
        )
        mod = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(mod)
        return mod, sys.modules["bench_interleaved"]
    finally:
        sys.path.remove(str(SCRIPTS))
        for name in set(sys.modules) - before:
            del sys.modules[name]


AB, BI = _load()


#: The parallel mode's tests run where the mode does. Elsewhere (Windows has
#: no killpg, sessions, affinity, sh or SIGHUP) bench-ab refuses PARALLEL=1
#: by name, which test_parallel_refuses_a_platform_without_its_calls holds.
_REAL_UNSUPPORTED = AB.parallel_unsupported
needs_posix = pytest.mark.skipif(
    bool(AB.parallel_unsupported()),
    reason="the parallel mode needs os.killpg, sessions and "
    "sched_setaffinity; bench-ab refuses PARALLEL=1 without them",
)


def _snap(rows):
    """A `make bench` snapshot: {fullname: best round, seconds}."""
    return {
        "benchmarks": [
            {"fullname": k, "stats": {"min": v}} for k, v in rows.items()
        ]
    }


def _run(a_passes, b_passes):
    return AB.compare(
        AB.best_rounds([_snap(p) for p in a_passes]),
        AB.best_rounds([_snap(p) for p in b_passes]),
    )


def test_the_module_doctests_pass():
    failed, tried = doctest.testmod(AB)
    assert tried > 0 and failed == 0


def test_noise_within_the_spread_is_a_tie():
    """Same code, run-to-run noise: every row ties, nothing fails."""
    a = [{"r": 1.00, "s": 5.0}, {"r": 1.03, "s": 5.1}, {"r": 1.01, "s": 4.9}]
    b = [{"r": 1.02, "s": 5.0}, {"r": 1.00, "s": 5.2}, {"r": 1.04, "s": 4.95}]
    res = _run(a, b)
    assert {v["verdict"] for v in res.values()} == {"TIE"}
    assert AB.failures(res) == []


def test_one_row_slowed_in_b_fails_that_row_only():
    """The sabotage the issue asks for: one row 10% slower in B, every
    other row unchanged. That row, and only it, fails."""
    a = [{"r": 1.00, "s": 5.0}, {"r": 1.01, "s": 5.01}, {"r": 1.00, "s": 5.0}]
    b = [{"r": 1.10, "s": 5.0}, {"r": 1.11, "s": 5.01}, {"r": 1.10, "s": 5.0}]
    res = _run(a, b)
    assert res["r"]["verdict"] == "SLOWER"
    assert res["s"]["verdict"] == "TIE"
    assert AB.failures(res) == ["r"]


def test_a_faster_b_passes():
    a = [{"r": 2.0}, {"r": 2.01}]
    b = [{"r": 1.0}, {"r": 1.01}]
    res = _run(a, b)
    assert res["r"]["verdict"] == "FASTER" and AB.failures(res) == []


def test_a_row_b_never_measured_fails():
    """A gate cannot pass on a row it never saw: B dropping one is red."""
    res = _run([{"r": 1.0, "gone": 1.0}] * 2, [{"r": 1.0}] * 2)
    assert res["gone"]["verdict"] == "MISSING"
    assert AB.failures(res) == ["gone"]


def test_a_new_row_in_b_is_reported_not_failed():
    res = _run([{"r": 1.0}] * 2, [{"r": 1.0, "added": 3.0}] * 2)
    assert res["added"]["verdict"] == "NEW"
    assert AB.failures(res) == []


def test_the_tie_rule_uses_the_larger_band():
    """A noisy A cannot be beaten by a quiet B within A's own noise."""
    v = AB.verdict([1.0, 1.5], [1.3, 1.3])  # the medians 4 % apart
    assert v["band"] == 0.5 and v["tol"] == 0.5 and v["verdict"] == "TIE"


def test_one_outlier_pass_cannot_hide_a_regression():
    """#2771: A's one slow pass (3.0) widened a max - min band to 2.0, and
    B's 50% regression (1.5 against 1.0) read as a TIE. The band is the
    gap between the two best passes, so the outlier counts for nothing.
    Sabotage: take the band as max - min -> TIE, red."""
    res = _run(
        [{"r": 1.0}, {"r": 1.0}, {"r": 1.0}, {"r": 1.0}, {"r": 3.0}],
        [{"r": 1.5}] * 5,
    )
    assert res["r"]["verdict"] == "SLOWER"
    assert AB.failures(res) == ["r"]
    assert res["r"]["passes_a"] == [1.0, 1.0, 1.0, 1.0, 3.0]


def test_a_checkouts_bias_under_the_floor_is_a_tie():
    """A null A/A run of one commit read every B pass 0.54% above A's best
    (a steady bias between two checkouts). Under the 1% floor that is a
    TIE; 2% steady is SLOWER. Sabotage: FLOOR = 0 -> the bias is red."""
    a = [{"r": 89477.8}, {"r": 89558.8}, {"r": 89705.1}]
    b = [{"r": 89961.0}, {"r": 90078.4}, {"r": 90199.2}]
    assert _run(a, b)["r"]["verdict"] == "TIE"
    slow = [{"r": v["r"] * 1.02} for v in a]
    assert _run(a, slow)["r"]["verdict"] == "SLOWER"


# ── a verdict needs the medians too (#4158) ─────────────────────────────

#: Two runs of d393ef15f against f4ada4a10, each (A's passes, B's), in us.
#: The search push on every thread: A had one or two unusually quick passes in
#: both runs, so its min is 9.7 and 8.6 % lower and its median is not.
QUICK_PASSES = [
    (
        [749, 775, 783, 697, 804, 693, 771, 643, 735],
        [705, 740, 713, 766, 705, 776, 745, 752, 802],
    ),
    (
        [736, 750, 658, 771, 782, 717, 623, 723, 763],
        [699, 732, 699, 697, 781, 786, 797, 677, 698],
    ),
]
#: `dp_state_filter_stable()`, whose code moved in the file: 2 to 3 % by both.
MOVED_CODE = [
    (
        [2377, 2388, 2388, 2404, 2394, 2435, 2418, 2408, 2391],
        [2437, 2481, 2480, 2485, 2472, 2486, 2442, 2437, 2441],
    ),
    (
        [2377, 2347, 2443, 2426, 2387, 2388, 2407, 2386, 2434],
        [2484, 2473, 2479, 2441, 2480, 2396, 2441, 2438, 2488],
    ),
]


@pytest.mark.parametrize("a, b", QUICK_PASSES)
def test_a_few_quick_passes_are_not_a_slowdown(a, b):
    """Sabotage: judge by the mins alone -> SLOWER in both runs, red."""
    res = _run([{"r": t} for t in a], [{"r": t} for t in b])
    assert res["r"]["ratio"] > 1.08 and res["r"]["median"] < 1
    assert res["r"]["verdict"] == AB.UNSETTLED
    assert AB.failures(res) == []


@pytest.mark.parametrize("a, b", QUICK_PASSES)
def test_a_few_quick_passes_are_not_a_speedup(a, b):
    assert AB.verdict(b, a)["verdict"] == AB.UNSETTLED


@pytest.mark.parametrize("a, b", MOVED_CODE)
def test_a_small_steady_slowdown_is_still_slower(a, b):
    """The median excuses nothing by itself: here it agrees."""
    assert AB.verdict(a, b)["verdict"] == "SLOWER"
    assert AB.verdict(b, a)["verdict"] == "FASTER"


@pytest.mark.parametrize("slow", ["a", "b"])
def test_a_true_5_percent_with_one_slow_pass_is_slower(slow):
    """#2771's case at a small shift, the slow pass on either side.
    Sabotage: the mean in place of the median -> UNSETTLED for A's, red."""
    a = [1.000, 1.002, 1.001, 1.003, 1.004]
    b = [1.05 * t for t in a]
    (a if slow == "a" else b)[2] = 3.0
    assert AB.verdict(a, b)["verdict"] == "SLOWER"


#: Eight passes a side of the same two commits, us: the push that ends a
#: dwell. Each side has one or two quick passes, so the mins are 1.7 % apart
#: and the medians 12.1 %.
ESCAPED = (
    [915, 817, 724, 733, 939, 746, 746, 781],
    [871, 736, 854, 771, 916, 840, 858, 955],
)


@pytest.mark.parametrize(
    "a, b", [ESCAPED, ([1.0] * 5, [1.0, 1.2, 1.2, 1.2, 1.2])]
)
def test_a_slowdown_that_one_pass_escaped_is_not_a_tie(a, b):
    """The min alone reads the escaped pass. Sabotage: held to the tolerance
    as well -> the second case is a TIE, as its band is the slowdown."""
    v = AB.verdict(a, b)
    assert v["verdict"] == AB.UNSETTLED
    assert v["ratio"] < 1.02 and v["median"] > 1.05
    assert AB.verdict(b, a)["verdict"] == "TIE"  # quicker is not asked about
    under = [1.0, 1.045, 1.045, 1.045, 1.045]
    assert AB.verdict([1.0] * 5, under)["verdict"] == "TIE"


def test_the_medians_own_floor_is_1_percent():
    """The mins 3 % apart, the medians 0.5 %. Sabotage: any slower median is
    enough -> SLOWER, red."""
    a = [1.0, 1.005, 1.04, 1.04, 1.04]
    b = [1.03, 1.035, 1.0452, 1.05, 1.05]
    assert AB.verdict(a, b)["verdict"] == AB.UNSETTLED
    assert AB.verdict(b, a)["verdict"] == AB.UNSETTLED


def test_an_unsettled_first_run_does_not_confirm_a_slower_one():
    """Sabotage: UNSETTLED counted as flagged -> SLOWER stands, red."""
    now = {"r": {"verdict": "SLOWER", "ratio": 1.2}}
    res = AB.confirm(now, {"r": {"verdict": AB.UNSETTLED, "ratio": 1.1}})
    assert res["r"]["verdict"] == "UNCONFIRMED" and AB.failures(res) == []


def test_a_first_run_saved_before_the_median_still_prints():
    """A narrowed CONFIRM= carries rows from a JSON that has no `median`."""
    old = AB.verdict([1.0] * 3, [1.0] * 3)
    del old["median"]
    assert "TIE" in AB.render({"r": old})


def test_the_table_prints_the_median_and_the_spread(monkeypatch, capsys):
    a, b = QUICK_PASSES[0]
    _fake_main(monkeypatch, [{"r": t} for t in a], [{"r": t} for t in b])
    assert AB.main(["A", "B", "-k", "9"]) == 0
    out = capsys.readouterr().out
    head, row = (
        ln.split()
        for ln in out.splitlines()
        if " B/A" in ln or ln.startswith("c:r")
    )
    assert head[-5:] == ["median", "spread", "tol", "us", "verdict"]
    assert row[-5:-2] == ["1.096", "0.995", "25.0%"]
    assert "1 unsettled" in out


# ── bench_once counts only what its own pass wrote (#2771) ──────────────


def _write(path, mtime):
    path.write_text('{"benchmarks": []}')
    os.utime(path, (mtime, mtime))


def test_a_pass_that_wrote_nothing_new_is_refused(tmp_path):
    """A previous pass's snapshot must not be counted again: it would
    shrink the band and read as a measurement. Sabotage: drop the mtime
    filter -> the old file is returned, red."""
    _write(tmp_path / "old-c.json", 1000.0)
    with pytest.raises(SystemExit, match="wrote no new snapshot"):
        BI.fresh_snapshots(str(tmp_path), since=2000.0)


def test_a_c_only_pass_returns_its_own_c_snapshot(tmp_path):
    _write(tmp_path / "old-c.json", 1000.0)
    _write(tmp_path / "new-c.json", 3000.0)
    assert BI.fresh_snapshots(str(tmp_path), since=2000.0) == (
        None,
        str(tmp_path / "new-c.json"),
    )


def test_a_python_snapshot_is_paired_with_its_own_c_one(tmp_path):
    _write(tmp_path / "t1.json", 3000.0)
    _write(tmp_path / "t1-c.json", 3000.0)
    _write(tmp_path / "t0-c.json", 2500.0)  # newer than since, other pass
    assert BI.fresh_snapshots(str(tmp_path), since=2000.0) == (
        str(tmp_path / "t1.json"),
        str(tmp_path / "t1-c.json"),
    )


def test_a_python_snapshot_without_its_c_one_is_refused(tmp_path):
    _write(tmp_path / "t1.json", 3000.0)
    with pytest.raises(SystemExit, match="no C snapshot"):
        BI.fresh_snapshots(str(tmp_path), since=2000.0)


def test_a_python_only_pass_returns_its_python_snapshot_alone(tmp_path):
    """`jm bench --python-only` writes no C snapshot, so a Python-only
    shard of a two-box run is the Python file alone. Sabotage: drop the
    python_only early return -> "no C snapshot", red."""
    _write(tmp_path / "t0.json", 1000.0)  # a previous pass's
    _write(tmp_path / "t1.json", 3000.0)
    assert BI.fresh_snapshots(
        str(tmp_path), since=2000.0, python_only=True
    ) == (str(tmp_path / "t1.json"), None)


def test_a_python_only_pass_that_wrote_nothing_is_refused(tmp_path):
    _write(tmp_path / "t0.json", 1000.0)
    with pytest.raises(SystemExit, match="wrote no new snapshot"):
        BI.fresh_snapshots(str(tmp_path), since=2000.0, python_only=True)


def test_a_python_snapshot_with_a_stale_c_one_is_refused(tmp_path):
    """Its C twin exists but a previous pass wrote it."""
    _write(tmp_path / "t1.json", 3000.0)
    _write(tmp_path / "t1-c.json", 1000.0)
    with pytest.raises(SystemExit, match="no C snapshot"):
        BI.fresh_snapshots(str(tmp_path), since=2000.0)


def test_a_failed_build_removes_its_worktree(monkeypatch, capsys):
    """setup_worktree cleans up after `make pyext` fails, and says why."""
    calls = []

    class R:
        def __init__(self, rc, err=""):
            self.returncode, self.stderr, self.stdout = rc, err, ""

    def fake_run(cmd, cwd, **kw):
        calls.append(cmd)
        if cmd[0] == "make":
            return R(2, "the compiler said no")
        return R(0)

    monkeypatch.setattr(BI, "_run", fake_run)
    with pytest.raises(SystemExit, match="failed for abc1234"):
        BI.setup_worktree("portable", "abc1234", wt="/tmp/x-wt")
    after = calls[[c[0] for c in calls].index("make") + 1 :]
    assert ["git", "worktree", "remove", "--force", "/tmp/x-wt"] in after
    assert "the compiler said no" in capsys.readouterr().err


# ── the refusals and the exit code of main() (#2771) ────────────────────


def _git(cwd, *args):
    return subprocess.run(
        ["git", "-c", "user.email=t@t", "-c", "user.name=t", *args],
        cwd=cwd,
        check=True,
        text=True,
        capture_output=True,
    ).stdout.strip()


def test_a_dirty_head_is_refused(tmp_path, monkeypatch):
    """B=HEAD with an uncommitted edit would measure the committed tree."""
    _git(tmp_path, "init", "-q")
    (tmp_path / "f").write_text("1")
    _git(tmp_path, "add", "f")
    _git(tmp_path, "commit", "-q", "-m", "x")
    head = _git(tmp_path, "rev-parse", "--short", "HEAD")
    monkeypatch.setattr(AB, "REPO", str(tmp_path))
    assert AB.dirty_head("HEAD", head) == ""
    (tmp_path / "f").write_text("2")
    assert "uncommitted" in AB.dirty_head("HEAD", head)
    assert AB.dirty_head("@", head) != ""  # @ spells the checkout too
    assert AB.dirty_head("HEAD", "0000000") == ""  # another commit: fine
    # A name means its commit, even HEAD's: A=main on a dirty main, or the
    # full sha, is a fair question.
    branch = _git(tmp_path, "rev-parse", "--abbrev-ref", "HEAD")
    full = _git(tmp_path, "rev-parse", "HEAD")
    assert AB.dirty_head(branch, head) == ""
    assert AB.dirty_head(full, head) == ""


def _fake_main(monkeypatch, a_rows, b_rows):
    """main() over canned passes, no worktree, build or bench run."""
    monkeypatch.setattr(AB, "_resolve", lambda ref: ref)
    monkeypatch.setattr(AB, "dirty_head", lambda ref, c: "")
    monkeypatch.setattr(AB, "machine_not_ready", lambda: [])
    monkeypatch.setattr(AB, "fastest_cpus", lambda: None)
    monkeypatch.setattr(AB, "_remove_worktrees", lambda wts, **k: [])
    monkeypatch.setattr(AB, "worktree_path", lambda side: side)
    monkeypatch.setattr(AB, "setup_worktree", lambda b, c, wt, **k: wt)
    rows = {"A": iter(a_rows), "B": iter(b_rows)}
    monkeypatch.setattr(
        AB,
        "bench_once",
        lambda wt, cpus, timing=None: (
            {"benchmarks": []},
            _snap(next(rows[wt])),
        ),
    )
    # The timing record goes under the repo's build/; a test's goes nowhere.
    # (write_timing itself stays: it writes the run's --json record too.)
    monkeypatch.setattr(AB, "timing_path", lambda name: os.devnull)


def test_main_exits_0_on_a_tie_and_1_on_a_slower_row(monkeypatch):
    _fake_main(monkeypatch, [{"r": 1.0}] * 3, [{"r": 1.0}] * 3)
    assert AB.main(["A", "B", "-k", "3"]) == 0
    _fake_main(monkeypatch, [{"r": 1.0}] * 3, [{"r": 1.5}] * 3)
    assert AB.main(["A", "B", "-k", "3"]) == 1


def _moving_manifest(monkeypatch):
    """A build manifest that moves on every read."""
    reads = iter(range(100))
    monkeypatch.setattr(
        AB, "build_manifest", lambda wt, **k: {"bin": (next(reads), 0)}
    )


def test_a_sequential_run_takes_no_build_proof(monkeypatch, capsys):
    """The proof is the parallel mode's: sequential main() is main's, on
    every platform (Windows runs the sequential tool). Failing case: a
    manifest that moves on every read would refuse a sequential run if the
    proof gated it. Its negative control is the next test."""
    _fake_main(monkeypatch, [{"r": 1.0}] * 3, [{"r": 1.0}] * 3)
    _moving_manifest(monkeypatch)
    assert AB.main(["A", "B", "-k", "3"]) == 0
    out = capsys.readouterr().out
    assert "build proof" not in out and "builds:" not in out, out


@needs_posix
def test_a_moving_manifest_refuses_a_parallel_run(monkeypatch, capsys):
    """Negative control for the test above: the same moving manifest
    refuses a parallel run, so the sequential pass is not the fake's."""
    snaps = {s: _named({"x::r": 1.0}) for s in "AB"}
    _fake_parallel(monkeypatch, snaps)
    _moving_manifest(monkeypatch)
    assert AB.main(["A", "B", "-k", "4", "--parallel"]) == 1
    assert "the run is refused" in capsys.readouterr().out


def test_main_exits_1_when_b_never_measured_a_row(monkeypatch):
    _fake_main(monkeypatch, [{"r": 1.0, "x": 1.0}] * 3, [{"r": 1.0}] * 3)
    assert AB.main(["A", "B", "-k", "3"]) == 1


def test_main_refuses_k_under_3(monkeypatch):
    """At K = 2 the band is max - min again, so one outlier sets it."""
    _fake_main(monkeypatch, [{"r": 1.0}] * 2, [{"r": 1.0}] * 2)
    assert AB.main(["A", "B", "-k", "2"]) == 2


def test_main_exits_2_when_a_ref_is_a_dirty_head(monkeypatch, capsys):
    """main() acts on dirty_head's reason, before building anything."""
    _fake_main(monkeypatch, [{"r": 1.0}] * 3, [{"r": 1.0}] * 3)
    built = []
    monkeypatch.setattr(
        AB, "dirty_head", lambda ref, c: "dirty" if ref == "B" else ""
    )
    monkeypatch.setattr(
        AB, "setup_worktree", lambda b, c, wt, **k: built.append(wt) or wt
    )
    assert AB.main(["A", "B", "-k", "3"]) == 2
    assert built == []
    assert "dirty" in capsys.readouterr().out


# ── A family renamed between A and B (#2900) ───────────────────────────────
#
# corr2d:: rows on main are correlator:: rows on the branch.
# benchmarks/renames.toml pairs them suffix for suffix, and a governed row
# that does not pair fails.

RENAMES = {"c:corr2d": "c:correlator"}


def _renamed(monkeypatch, table=None):
    monkeypatch.setattr(
        AB, "read_renames", lambda root: RENAMES if table is None else table
    )


def test_a_renamed_family_pairs_through_the_table(monkeypatch, capsys):
    """Each A row is judged against B's row of the same suffix, and the
    verdict says which A name it was measured under."""
    a = {"corr2d::x": 1.0, "corr2d::y": 1.0, "fft::z": 1.0}
    b = {"correlator::x": 1.0, "correlator::y": 1.0, "fft::z": 1.0}
    _fake_main(monkeypatch, [a] * 3, [b] * 3)
    _renamed(monkeypatch)
    assert AB.main(["A", "B", "-k", "3"]) == 0
    out = capsys.readouterr().out
    assert "A c:corr2d::<row> is B c:correlator::<row>" in out
    assert "c:correlator::x <- c:corr2d::x" in out
    assert "3 tie" in out


def test_a_renamed_row_slower_in_b_still_fails(monkeypatch):
    """The rename pairs; it does not forgive."""
    _fake_main(
        monkeypatch, [{"corr2d::x": 1.0}] * 3, [{"correlator::x": 1.5}] * 3
    )
    _renamed(monkeypatch)
    assert AB.main(["A", "B", "-k", "3"]) == 1


@pytest.mark.parametrize(
    ("a", "b", "row"),
    [
        # B dropped one renamed row: A only.
        ({"corr2d::x": 1.0, "corr2d::y": 1.0}, {"correlator::x": 1.0}, "y"),
        # B grew a row in the renamed family that A never had: B only.
        # Unrenamed it would be NEW, which passes; renamed it must pair.
        (
            {"corr2d::x": 1.0},
            {"correlator::x": 1.0, "correlator::w": 1.0},
            "w",
        ),
    ],
)
def test_a_renamed_row_on_one_side_only_is_refused(
    monkeypatch, capsys, a, b, row
):
    # A row both sides share, so the run reaches its verdicts whatever the
    # rename pairs.
    a, b = {**a, "fft::z": 1.0}, {**b, "fft::z": 1.0}
    _fake_main(monkeypatch, [a] * 3, [b] * 3)
    _renamed(monkeypatch)
    assert AB.main(["A", "B", "-k", "3"]) == 1
    out = capsys.readouterr().out
    assert f"c:correlator::{row}" in out
    assert "UNPAIRED" in out


ROW_RENAMES = {"c:correlator::op_t8": "c:correlator::op[threads=8]"}


def test_a_renamed_row_pairs_and_governs_no_other_row(monkeypatch, capsys):
    """A row entry (#3671) pairs its own row and leaves the family alone: a
    row B grew beside it is NEW, which passes, not UNPAIRED. Failing case:
    a row entry that governed its family failed this run; one that indexed
    the table by family raised KeyError printing the banner."""
    a = {"correlator::op_t8": 1.0, "correlator::x": 1.0}
    b = {
        "correlator::op[threads=8]": 1.0,
        "correlator::x": 1.0,
        "correlator::w": 1.0,
    }
    _fake_main(monkeypatch, [a] * 3, [b] * 3)
    _renamed(monkeypatch, ROW_RENAMES)
    assert AB.main(["A", "B", "-k", "3"]) == 0
    out = capsys.readouterr().out
    assert "A c:correlator::op_t8 is B c:correlator::op[threads=8]" in out, out
    assert "2 tie" in out and "1 new" in out, out
    assert "UNPAIRED" not in out


def test_an_undeclared_rename_shows_as_missing_and_new(monkeypatch, capsys):
    """With no table entry, the renamed family is MISSING on A's side and
    NEW on B's, and the run fails: a rename is never paired by
    resemblance."""
    a = {"corr2d::x": 1.0, "fft::z": 1.0}
    b = {"correlator::x": 1.0, "fft::z": 1.0}
    _fake_main(monkeypatch, [a] * 3, [b] * 3)
    _renamed(monkeypatch, {})
    assert AB.main(["A", "B", "-k", "3"]) == 1
    out = capsys.readouterr().out
    assert "1 missing" in out and "1 new" in out
    assert "c:corr2d::x" in out and "c:correlator::x" in out


def test_the_rows_make_bench_writes_pair_by_row_id():
    """Real rows carry a ``name`` and a ``fullname``. C rows pair by the
    page's ID, not the bench binary; a Python row keeps its ID when its
    bench file moves to another module (step 4 moves the correlator's)."""

    def row(name, full, m):
        return {"name": name, "fullname": full, "stats": {"min": m}}

    a = {
        "c": [{"benchmarks": [row("corr2d::x", "bench_corr2d_core::x", 1.0)]}]
        * 3,
        "py": [
            {
                "benchmarks": [
                    row(
                        "bench_correlator::test_t",
                        "src/doppler/spectral/benchmarks/"
                        "bench_correlator.py::test_t",
                        1.0,
                    )
                ]
            }
        ]
        * 3,
    }
    b = {
        "c": [
            {
                "benchmarks": [
                    row("correlator::x", "bench_correlator_core::x", 1.0)
                ]
            }
        ]
        * 3,
        "py": [
            {
                "benchmarks": [
                    row(
                        "bench_correlator::test_t",
                        "src/doppler/correlation/benchmarks/"
                        "bench_correlator.py::test_t",
                        1.0,
                    )
                ]
            }
        ]
        * 3,
    }
    r, bad = AB.judge({"A": a, "B": b}, RENAMES)
    assert bad == []
    assert r["c:correlator::x"]["verdict"] == "TIE"
    assert r["c:correlator::x"]["alias_from"] == "c:corr2d::x"
    assert r["py:correlator::test_t"]["verdict"] == "TIE"


def test_two_rows_the_table_makes_one_are_refused():
    """A row renamed onto one A already has would silently drop one."""
    *_, bad = AB.apply_renames(
        {"c:old::x": [1.0], "c:new::x": [1.0]},
        {"c:new::x": [1.0]},
        {"c:old": "c:new"},
    )
    assert any("makes one row, c:new::x" in p for p in bad), bad


# --- a SLOWER row is confirmed by a second run (#2984) -------------------


def _first_run(monkeypatch, tmp_path, a_rows, b_rows):
    """Run main() once with --json; return the path of the JSON it wrote."""
    first = tmp_path / "first.json"
    _fake_main(monkeypatch, a_rows, b_rows)
    AB.main(["A", "B", "-k", "3", "--json", str(first)])
    return str(first)


def _confirm(monkeypatch, first, a_rows, b_rows, a="A", b="B"):
    _fake_main(monkeypatch, a_rows, b_rows)
    return AB.main([a, b, "-k", "3", "--confirm", first])


def test_a_first_run_slower_row_asks_for_a_confirming_run(
    monkeypatch, tmp_path, capsys
):
    first = tmp_path / "first.json"
    _fake_main(monkeypatch, [{"r": 1.0}] * 3, [{"r": 1.5}] * 3)
    assert AB.main(["A", "B", "-k", "3", "--json", str(first)]) == 1
    assert f"rerun with CONFIRM={first}" in capsys.readouterr().out


def test_a_row_slower_in_both_runs_fails(monkeypatch, tmp_path, capsys):
    slow = ([{"r": 1.0}] * 3, [{"r": 1.5}] * 3)
    first = _first_run(monkeypatch, tmp_path, *slow)
    assert _confirm(monkeypatch, first, *slow) == 1
    assert "B fails on 1 row(s): c:r" in capsys.readouterr().out


def test_a_row_slower_in_one_run_only_passes(monkeypatch, tmp_path, capsys):
    """The A/A noise floor: about 1% of rows cross the tolerance by chance,
    and a chance crossing does not repeat on the same row."""
    tie = ([{"r": 1.0}] * 3, [{"r": 1.0}] * 3)
    slow = ([{"r": 1.0}] * 3, [{"r": 1.5}] * 3)
    first = _first_run(monkeypatch, tmp_path, *slow)
    assert _confirm(monkeypatch, first, *tie) == 0
    first = _first_run(monkeypatch, tmp_path, *tie)
    assert _confirm(monkeypatch, first, *slow) == 0
    assert "1 unconfirmed" in capsys.readouterr().out


def test_a_flagged_row_the_rerun_did_not_measure_fails(monkeypatch, tmp_path):
    """A rerun narrowed to other components has not cleared the row."""
    first = _first_run(
        monkeypatch,
        tmp_path,
        [{"r": 1.0, "s": 1.0}] * 3,
        [{"r": 1.5, "s": 1.0}] * 3,
    )
    assert (
        _confirm(monkeypatch, first, [{"s": 1.0}] * 3, [{"s": 1.0}] * 3) == 1
    )


def test_a_new_slower_row_in_the_rerun_still_fails(monkeypatch, tmp_path):
    """Nothing in the first run clears a row it never measured."""
    first = _first_run(
        monkeypatch, tmp_path, [{"r": 1.0}] * 3, [{"r": 1.0}] * 3
    )
    assert (
        _confirm(
            monkeypatch,
            first,
            [{"r": 1.0, "n": 1.0}] * 3,
            [{"r": 1.0, "n": 1.5}] * 3,
        )
        == 1
    )


def test_a_first_run_of_other_commits_is_refused(monkeypatch, tmp_path):
    slow = ([{"r": 1.0}] * 3, [{"r": 1.5}] * 3)
    first = _first_run(monkeypatch, tmp_path, *slow)
    assert _confirm(monkeypatch, first, *slow, b="C") == 2


def test_a_chained_confirm_keeps_a_twice_slower_row(monkeypatch, tmp_path):
    """A confirm run's own JSON records a flagged row as UNCHECKED (or
    UNCONFIRMED); fed to the next run as its first, that row has still read
    SLOWER before, and SLOWER again must fail (review of #2997)."""
    slow = ([{"r": 1.0, "s": 1.0}] * 3, [{"r": 1.5, "s": 1.0}] * 3)
    first = _first_run(monkeypatch, tmp_path, *slow)
    second = tmp_path / "second.json"
    _fake_main(monkeypatch, [{"s": 1.0}] * 3, [{"s": 1.0}] * 3)
    argv = ["A", "B", "-k", "3", "--confirm", first, "--json", str(second)]
    assert AB.main(argv) == 1
    assert _confirm(monkeypatch, str(second), *slow) == 1


def test_a_first_run_of_another_build_is_refused(monkeypatch, tmp_path):
    first = tmp_path / "first.json"
    _fake_main(monkeypatch, [{"r": 1.0}] * 3, [{"r": 1.5}] * 3)
    AB.main(["A", "B", "-k", "3", "--build", "native", "--json", str(first)])
    _fake_main(monkeypatch, [{"r": 1.0}] * 3, [{"r": 1.0}] * 3)
    argv = [
        "A",
        "B",
        "-k",
        "3",
        "--build",
        "portable",
        "--confirm",
        str(first),
    ]
    assert AB.main(argv) == 2


def _fake_topology(root, siblings):
    """A sysfs tree: {cpu: "sibling list"} under root/cpu<N>/topology."""
    for cpu, sib in siblings.items():
        d = root / f"cpu{cpu}" / "topology"
        d.mkdir(parents=True)
        (d / "thread_siblings_list").write_text(sib + "\n")


def test_cpu_list_reads_sysfs_ranges():
    assert AB.cpu_list("0-2,10\n") == [0, 1, 2, 10]
    assert AB.cpu_list("3") == [3]


def test_one_cpu_per_core_leaves_each_sibling_idle(tmp_path):
    # Two physical cores, each with two hardware threads: 0+4 and 1+5.
    _fake_topology(
        tmp_path,
        {0: "0,4", 1: "1,5", 4: "0,4", 5: "1,5"},
    )
    chosen = AB.one_cpu_per_core([0, 1, 4, 5], str(tmp_path))
    # 4 and 5 are 0's and 1's siblings: keeping either would share a core
    assert chosen == [0, 1]


def test_a_cpu_with_no_topology_file_is_refused(tmp_path):
    # Without its topology a CPU's core is unknown, so the mode must stop
    # rather than guess which pass shares a core with which.
    _fake_topology(tmp_path, {0: "0,4"})
    with pytest.raises(OSError):
        AB.one_cpu_per_core([0, 7], str(tmp_path))


def _check_schedule(k, pairs, waves):
    """The invariants the parallel mode relies on, as a list of problems."""
    problems = []
    seen = sorted(i for w in waves for i, *_ in w)
    if seen != list(range(k)):
        problems.append(f"passes {seen} are not 0..{k - 1} once")
    for w in waves:
        cpus = [c for _, _, _, ca, cb in w for c in (ca, cb)]
        if len(cpus) != len(set(cpus)):
            problems.append(f"a cpu runs two sides in one wave: {w}")
        for _, p, cls, ca, cb in w:
            if {ca, cb} != set(pairs[p][1:]) or cls != pairs[p][0]:
                problems.append(f"pass on pair {p} left its pair: {w}")
    return problems


CLASSES = {0: "0,4", 1: "1,5", 2: "2,6", 3: "3,7", 8: "8,9", 10: "10,11"}


def test_class_pairs_never_mix_two_classes(tmp_path):
    # Fast class 0-3 (four physical cores), slower class 8-11 (two physical
    # cores here, so one pair): the siblings of each core are left idle.
    _fake_topology(tmp_path, CLASSES)
    classes = [[0, 1, 2, 3], [8, 10]]
    pairs = AB.class_pairs(classes, str(tmp_path))
    assert pairs == [(0, 0, 1), (0, 2, 3), (1, 8, 10)]


def test_every_pass_runs_once_on_a_pair_of_its_class():
    pairs = [(0, 0, 1), (0, 2, 3), (1, 8, 10)]
    for k in (3, 5, 7):
        assert _check_schedule(k, pairs, AB.pair_schedule(k, pairs)) == []
    # Negative control: a wave that puts A on a core of another pair fails.
    bad = [[(0, 0, 0, 0, 1), (1, 1, 0, 8, 2)]]
    assert _check_schedule(2, pairs, bad)


def test_the_sides_swap_their_cores_on_the_next_wave():
    pairs = [(0, 0, 1)]  # one pair: every pass is its own wave
    waves = AB.pair_schedule(4, pairs)
    assert [w[0][3] for w in waves] == [0, 1, 0, 1]  # A's core alternates
    # K within the pair count is one wave, which never swaps: the pair's
    # core bias then reads into every ratio, and the null run measures it.
    one = AB.pair_schedule(3, [(0, 0, 1), (0, 2, 3), (1, 8, 10)])
    assert len(one) == 1 and [w[3] for w in one[0]] == [0, 3, 8]


def test_a_schedule_needs_a_pair():
    with pytest.raises(ValueError):
        AB.pair_schedule(3, [])


def test_a_class_that_slows_alone_shows_in_its_own_column():
    # Class 0 is unchanged, class 1 is 20% slower: the overall median reads
    # TIE, but the per-class ratio names the class that moved.
    rows = [(0, 1.0, 1.0)] * 3 + [(1, 1.0, 1.2)] * 2
    v = AB.paired_verdict(rows, floor=0.01)
    assert v["verdict"] == "TIE"
    assert v["by_class"] == {0: 1.0, 1: pytest.approx(1.2)}
    # Negative control: a verdict from one class alone would hide the other.
    assert AB.paired_verdict([(1, 1.0, 1.2)] * 5)["verdict"] == "SLOWER"


@pytest.mark.parametrize(
    ("ratios", "band"),
    [
        # K = 3: nothing dropped, so the outlier is the band
        ([1.5, 1.5, 3.0], 1.5),
        # K = 4 and 5: lowest and highest dropped, the outlier with them
        ([1.5, 1.5, 1.5, 3.0], 0.0),
        ([1.5, 1.5, 1.5, 1.5, 3.0], 0.0),
    ],
)
def test_the_paired_band_drops_an_outlier_from_four_passes(ratios, band):
    assert AB.paired_band(ratios) == pytest.approx(band)


def test_a_slowdown_with_one_outlier_is_slower_from_four_passes():
    """At K = 3 a 50% slowdown with one outlier pass reads as a TIE, which
    is why --parallel refuses it; from four the outlier is dropped."""
    three = [(0, 1.0, 1.5), (0, 1.0, 1.5), (0, 1.0, 3.0)]
    assert AB.paired_verdict(three)["verdict"] == "TIE"
    assert AB.paired_verdict(three[:1] + three)["verdict"] == "SLOWER"


# Spelled out, not read from `PARALLEL_NEEDS`: a name dropped there must
# fail its case here, not take the case with it.
@pytest.mark.parametrize("need", ["killpg", "setsid", "sched_setaffinity"])
def test_parallel_refuses_a_platform_without_its_calls(
    monkeypatch, capsys, need
):
    """Each call the mode needs, missing alone, refuses the run by its
    name. Failing case: without the refusal, a platform lacking affinity
    builds both trees and dies in the first pass; with a name dropped from
    `PARALLEL_NEEDS`, a platform lacking only that one does the same."""
    _fake_parallel(monkeypatch, {})
    monkeypatch.setattr(AB, "parallel_unsupported", _REAL_UNSUPPORTED)
    monkeypatch.delattr(AB.os, need, raising=False)

    def no_build(*a, **k):
        raise AssertionError("a build started")

    monkeypatch.setattr(AB, "setup_worktree", no_build)
    assert AB.main(["A", "B", "-k", "4", "--parallel"]) == 2
    out = capsys.readouterr().out
    assert "--parallel refused: this platform has no " in out, out
    assert f"os.{need}" in out, out


def _fake_parallel(monkeypatch, snaps):
    """main() --parallel over canned snapshots, one pair, no build or run.

    ``snaps`` maps a side to the C snapshot every one of its passes
    returns."""
    monkeypatch.setattr(AB, "_resolve", lambda ref: ref)
    monkeypatch.setattr(AB, "dirty_head", lambda ref, c: "")
    monkeypatch.setattr(AB, "machine_not_ready", lambda: [])
    # The platform check passes here, so a refusal that comes after it is
    # tested on every platform; a test that runs a pass is @needs_posix.
    monkeypatch.setattr(AB, "parallel_unsupported", lambda: [])
    monkeypatch.setattr(AB, "_remove_worktrees", lambda wts, **k: [])
    monkeypatch.setattr(AB, "worktree_path", lambda side: side)
    monkeypatch.setattr(AB, "setup_worktree", lambda b, c, wt, **k: wt)
    monkeypatch.setattr(AB, "read_renames", lambda repo: {})
    monkeypatch.setattr(AB, "cpu_classes", lambda: [[0, 1]])
    monkeypatch.setattr(AB, "class_pairs", lambda classes: [(0, 0, 1)])
    monkeypatch.setattr(AB, "build_manifest", lambda wt, **k: {})
    monkeypatch.setattr(AB, "fixed_tmp_hits", lambda c: [], raising=False)
    monkeypatch.setattr(
        AB,
        "bench_once",
        lambda wt, cpus, tag=None, on_start=None, timing=None: (
            {"benchmarks": []},
            snaps[wt],
        ),
    )
    # The per-pass timing record goes under the repo's build/; not here.
    monkeypatch.setattr(AB, "timing_path", lambda name: os.devnull)


def test_the_band_not_the_floor_decides_a_wide_row():
    """Median 1.07 is past the 5% floor, but the trimmed band (0.12) is
    wider: the row is a TIE. Judged on the floor alone it reads SLOWER."""
    rows = [(0, 1.0, r) for r in (1.0, 1.0, 1.07, 1.12, 1.2)]
    v = AB.paired_verdict(rows, floor=0.05)
    assert v["band"] == pytest.approx(0.12) and v["tol"] == v["band"]
    assert v["verdict"] == "TIE"
    # Negative control: the same median with no spread is SLOWER.
    assert AB.paired_verdict([(0, 1.0, 1.07)] * 5)["verdict"] == "SLOWER"


@needs_posix
def test_a_parallel_record_names_its_mode_and_confirms_only_its_mode(
    monkeypatch, tmp_path, capsys
):
    """``mode`` in the JSON is what keeps a parallel record from confirming
    a sequential run: dropped, it would read as sequential."""
    snaps = {s: _named({"x::r": 1.0}) for s in "AB"}
    _fake_parallel(monkeypatch, snaps)
    first = tmp_path / "first.json"
    assert (
        AB.main(["A", "B", "-k", "4", "--parallel", "--json", str(first)]) == 0
    )
    assert json.loads(first.read_text("utf-8"))["mode"] == "parallel"
    capsys.readouterr()
    assert AB.main(["A", "B", "-k", "4", "--confirm", str(first)]) == 2
    assert "parallel), not" in capsys.readouterr().out


@needs_posix
def test_a_confirm_shows_the_carried_rows_class_columns(
    monkeypatch, tmp_path, capsys
):
    """A row CONFIRM= carries over from the written record keeps its class
    B/A. Failing case: JSON turns the class keys into strings, and the
    table looked them up as ints, printing the column blank."""
    _fake_parallel(monkeypatch, {s: _named({"x::r": 1.0}) for s in "AB"})
    first = tmp_path / "first.json"
    assert (
        AB.main(["A", "B", "-k", "4", "--parallel", "--json", str(first)]) == 0
    )
    capsys.readouterr()
    # The rerun measures another row only: x::r is carried from the file.
    _fake_parallel(monkeypatch, {s: _named({"x::s": 1.0}) for s in "AB"})
    assert (
        AB.main(["A", "B", "-k", "4", "--parallel", "--confirm", str(first)])
        == 0
    )
    row = next(
        ln
        for ln in capsys.readouterr().out.splitlines()
        if ln.startswith("c:x::r ")
    )
    assert row.split()[-1] == "1.000", row


def test_a_tagged_pass_takes_the_callers_bench_args_and_its_tag(
    monkeypatch,
):
    """The inner ``make bench`` of a parallel pass gets the caller's
    BENCH_ARGS and its own ``--tag``, and clears GROUP= and ROW=."""
    seen: list = []

    def make(argv, wt, cpus, on_start=None):
        seen.append(argv)
        return 1, "", []

    monkeypatch.setattr(BI, "_timed_make_bench", make)
    monkeypatch.setenv("BENCH_ARGS", "--c-only rs")
    monkeypatch.delenv("MAKEFLAGS", raising=False)
    with pytest.raises(SystemExit):
        BI.bench_once("wt", None, tag="pass03")
    assert seen == [
        [
            "make",
            "bench",
            "GROUP=",
            "ROW=",
            "BENCH_ARGS=--c-only rs --tag pass03",
        ]
    ]


@pytest.mark.parametrize(
    ("classes", "pairs", "says"),
    [
        ([], [], "no core class could be read"),
        ([[0], [1]], [], "two physical cores of one core class"),
    ],
)
def test_a_machine_with_no_pair_is_refused_before_any_build(
    monkeypatch, capsys, classes, pairs, says
):
    snaps = {s: _named({"x::r": 1.0}) for s in "AB"}
    _fake_parallel(monkeypatch, snaps)
    monkeypatch.setattr(AB, "cpu_classes", lambda: classes)
    monkeypatch.setattr(AB, "class_pairs", lambda c: pairs)

    def no_build(*a, **k):
        raise AssertionError("a build started")

    monkeypatch.setattr(AB, "setup_worktree", no_build)
    assert AB.main(["A", "B", "-k", "4", "--parallel"]) == 2
    assert says in capsys.readouterr().out


@pytest.mark.parametrize(
    ("value", "flag"), [("1", True), ("0", False), ("", False)]
)
def test_parallel_is_on_only_at_1(value, flag):
    """``$(if $(PARALLEL),...)`` turned the mode on at PARALLEL=0 too."""
    r = subprocess.run(
        ["make", "-n", "bench-ab", "A=a", "B=b", f"PARALLEL={value}"],
        cwd=REPO,
        capture_output=True,
        text=True,
    )
    assert r.returncode == 0, r.stderr
    assert ("--parallel" in r.stdout) is flag, r.stdout


def test_parallel_at_another_value_is_an_error():
    r = subprocess.run(
        ["make", "-n", "bench-ab", "A=a", "B=b", "PARALLEL=yes"],
        cwd=REPO,
        capture_output=True,
        text=True,
    )
    assert r.returncode != 0
    assert "PARALLEL is 1 or 0, not 'yes'" in r.stderr


@needs_posix
def test_a_parallel_run_records_where_each_pass_went(monkeypatch, tmp_path):
    """#3649's per-pass record, which the parallel path did not write: one
    entry per pass and side, with its CPU and the time bench_once put in
    it."""
    snaps = {s: _named({"x::r": 1.0}) for s in "AB"}
    _fake_parallel(monkeypatch, snaps)

    def timed(wt, cpus, tag=None, on_start=None, timing=None):
        timing["total_s"] = 2.0
        return {"benchmarks": []}, snaps[wt]

    monkeypatch.setattr(AB, "bench_once", timed)
    path = tmp_path / "timing.json"
    monkeypatch.setattr(AB, "timing_path", lambda name: str(path))
    assert AB.main(["A", "B", "-k", "4", "--parallel"]) == 0
    record = json.loads(path.read_text("utf-8"))
    assert record["mode"] == "parallel"
    got = sorted((p["pass"], p["side"]) for p in record["passes"])
    assert got == [(i, s) for i in range(1, 5) for s in "AB"]
    assert {p["cpu"] for p in record["passes"]} == {0, 1}
    assert all(p["total_s"] == 2.0 for p in record["passes"])


@needs_posix
def test_parallel_refuses_k_under_4(monkeypatch, capsys):
    snaps = {s: _named({"x::r": 1.0}) for s in "AB"}
    _fake_parallel(monkeypatch, snaps)
    assert AB.main(["A", "B", "-k", "3", "--parallel"]) == 2
    assert "K of at least 4" in capsys.readouterr().out
    # Negative control: the same run at K = 4 is measured and passes.
    assert AB.main(["A", "B", "-k", "4", "--parallel"]) == 0


def test_one_outlier_pass_cannot_flip_a_paired_verdict():
    rows = [(0, 1.0, 1.0)] * 4 + [(0, 1.0, 9.0)]
    assert AB.paired_verdict(rows)["verdict"] == "TIE"
    # Negative control: with the outlier dropped a true slowdown is caught.
    assert AB.paired_verdict([(0, 1.0, 1.3)] * 5)["verdict"] == "SLOWER"


def _named(rows):
    """A C snapshot whose rows carry `name`, as jm's C JSON does: the row id
    `select_samples` and `row_id` read."""
    return {
        "benchmarks": [
            {"name": k, "stats": {"min": v}} for k, v in rows.items()
        ]
    }


@needs_posix
def test_parallel_row_judges_only_that_row(monkeypatch, capsys):
    """The failing case: A measures `blue seek` and its sibling `csv seek`
    in the same binary, B only `blue seek`. Judged whole, the sibling is
    MISSING and the run fails; with ROW= naming `blue seek`, the parallel
    path must cut each pass to that row before judge_paired, as the
    sequential path does, and pass."""
    row = "c:wfm_reader::blue seek"
    monkeypatch.setattr(AB, "_resolve", lambda ref: ref)
    monkeypatch.setattr(AB, "dirty_head", lambda ref, c: "")
    monkeypatch.setattr(AB, "machine_not_ready", lambda: [])
    monkeypatch.setattr(AB, "_remove_worktrees", lambda wts, **k: [])
    monkeypatch.setattr(AB, "worktree_path", lambda side: side)
    monkeypatch.setattr(AB, "setup_worktree", lambda b, c, wt, **k: wt)
    monkeypatch.setattr(AB, "read_renames", lambda repo: {})
    monkeypatch.setattr(AB, "cpu_classes", lambda: [[0, 1]])
    monkeypatch.setattr(AB, "class_pairs", lambda classes: [(0, 0, 1)])
    monkeypatch.setattr(AB, "build_manifest", lambda wt, **k: {})
    monkeypatch.setattr(AB, "fixed_tmp_hits", lambda commit: [])
    monkeypatch.setattr(AB.bg, "load", lambda: {})
    monkeypatch.setattr(AB.bg, "c_units", lambda: ["wfm_reader"])
    monkeypatch.setattr(AB.bg, "python_units", lambda: [])
    monkeypatch.setattr(
        AB.bsel,
        "selection_keep",
        lambda group, r, groups: ({"wfm_reader"}, f"ROW={r}"),
    )
    monkeypatch.setattr(AB, "timing_path", lambda name: os.devnull)
    snaps = {
        "A": _named(
            {"wfm_reader::blue seek": 1.0, "wfm_reader::csv seek": 2.0}
        ),
        "B": _named({"wfm_reader::blue seek": 1.0}),
    }
    monkeypatch.setattr(
        AB,
        "bench_once",
        lambda wt, cpus, tag=None, on_start=None, timing=None: (
            {"benchmarks": []},
            snaps[wt],
        ),
    )
    assert AB.main(["A", "B", "-k", "4", "--parallel", "--row", row]) == 0
    out = capsys.readouterr().out
    assert "measured 2 rows (A); ROW=" in out and "judged 1" in out, out
    assert "csv seek" not in out, out


def test_confirm_refuses_a_first_run_of_the_other_mode(tmp_path, capsys):
    head = AB._resolve("HEAD")
    first = tmp_path / "first.json"
    first.write_text(
        json.dumps(
            {
                "a": head,
                "b": head,
                "build": "portable",
                "mode": "sequential",
                "rows": {},
            }
        )
    )
    # Refused before any build starts: the confirm key is checked first.
    rc = AB.main(["HEAD", "HEAD", "--parallel", "--confirm", str(first)])
    assert rc == 2
    out = capsys.readouterr().out
    assert "sequential), not" in out and "parallel)" in out, out


def test_confirm_refuses_a_refused_runs_record_before_any_build(
    tmp_path, monkeypatch, capsys
):
    """A refused run's JSON matches same_run but holds no rows: confirming
    against it would measure every pass and then raise KeyError."""
    head = AB._resolve("HEAD")
    record = {
        "a": head,
        "b": head,
        "build": "portable",
        "mode": "parallel",
        "selection": {"group": "", "row": ""},
        "refused": True,
    }
    first = tmp_path / "first.json"
    first.write_text(json.dumps(record))

    def no_build(*a, **k):
        raise AssertionError("a build started")

    monkeypatch.setattr(AB, "setup_worktree", no_build)
    monkeypatch.setattr(AB, "dirty_head", lambda ref, c: "")
    monkeypatch.setattr(AB, "machine_not_ready", lambda: [])
    monkeypatch.setattr(AB, "cpu_classes", lambda: [[0, 1]])
    monkeypatch.setattr(AB, "class_pairs", lambda classes: [(0, 0, 1)])
    monkeypatch.setattr(AB, "parallel_unsupported", lambda: [])
    monkeypatch.setattr(AB, "fixed_tmp_hits", lambda c: [], raising=False)
    rc = AB.main(
        ["HEAD", "HEAD", "-k", "4", "--parallel", "--confirm", str(first)]
    )
    assert rc == 2
    assert "refused run's record" in capsys.readouterr().out
    # Negative control: the same record with rows gets past the check, to
    # the build.
    first.write_text(json.dumps({**record, "rows": {}}))
    with pytest.raises(AssertionError, match="a build started"):
        AB.main(
            ["HEAD", "HEAD", "-k", "4", "--parallel", "--confirm", str(first)]
        )


def test_a_tagged_pass_is_found_by_its_name_not_its_mtime(tmp_path):
    hist = tmp_path / "history"
    hist.mkdir()
    mine = hist / "pass00-c.json"
    mine.write_text("{}")
    other = hist / "pass01-c.json"
    other.write_text("{}")
    os.utime(mine, (1, 1))  # older: a by-mtime lookup would pick `other`
    py, c = BI.snapshots_for_tag(str(hist), "pass00")
    assert (py, c) == (None, str(mine))
    # Negative control: the by-mtime lookup the sequential path keeps would
    # have taken the newer pass's file for this one.
    assert BI.fresh_snapshots(str(hist), 0.0)[1] == str(other)


def test_a_tagged_pass_with_no_c_snapshot_is_refused(tmp_path):
    hist = tmp_path / "history"
    hist.mkdir()
    (hist / "pass00.json").write_text("{}")  # Python only, no C twin
    with pytest.raises(SystemExit):
        BI.snapshots_for_tag(str(hist), "pass00")


def test_a_tagged_python_only_pass_returns_its_python_snapshot(tmp_path):
    # A PARALLEL=1 run with BENCH_ARGS=--python-only (or a Python-only
    # GROUP=/ROW=) writes only pass00.json. Failing case: the pass was
    # refused as "no C snapshot beside it" whatever python_only said.
    hist = tmp_path / "history"
    hist.mkdir()
    (hist / "pass00.json").write_text("{}")
    py, c = BI.snapshots_for_tag(str(hist), "pass00", python_only=True)
    assert (py, c) == (str(hist / "pass00.json"), None)


def _built_tree(root):
    """A built tree in miniature: a library, a binary, a pyext .so."""
    for rel in ("build/libdoppler.a", "build/bench_x", "src/m/m.so"):
        p = root / rel
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text("built")
    return root


def test_an_unchanged_tree_passes_the_build_proof(tmp_path):
    t = _built_tree(tmp_path)
    before = AB.build_manifest(str(t))
    # A pass writes its snapshot, a pytest cache and bytecode: run writes,
    # not builds. Each is a file, since the manifest records files only.
    for rel in (
        "benchmarks/history/pass00-c.json",
        ".pytest_cache/v/cache/lastfailed",
        "src/doppler/x/__pycache__/m.cpython-314.pyc",
    ):
        (t / rel).parent.mkdir(parents=True, exist_ok=True)
        (t / rel).write_text("{}")
    assert AB.moved(before, AB.build_manifest(str(t))) == []


def test_the_build_proof_keys_paths_with_slashes_on_every_platform(
    tmp_path, monkeypatch
):
    """Windows walks a tree with backslashes, and the proof's own rules
    (`RUN_WRITES`, `depend_scan`) are written with ``/``. Failing case (the
    windows-latest leg at 0351f5618): a snapshot read as a moved output, a
    depend-scan file refused. ``os.sep`` set to a backslash here makes a
    split on it break as it did there, so on Linux this pins the two
    consumer splits. It does not pin `_tree_rel`'s ``replace``:
    ``posixpath.relpath`` never reads a patched ``os.sep``, so the producer
    is pinned only on the windows-latest leg, which runs on every PR."""
    t = _built_tree(tmp_path)
    monkeypatch.setattr(AB.os, "sep", "\\")
    before = AB.build_manifest(str(t))
    assert all("\\" not in rel for rel in before), sorted(before)
    # a snapshot (its directory pruned whole) and nested bytecode (matched
    # by a path component, which is where a split on os.sep fails)
    for rel in ("benchmarks/history/pass00-c.json", "src/x/__pycache__/m.pyc"):
        (t / rel).parent.mkdir(parents=True)
        (t / rel).write_text("{}", encoding="utf-8")
    scan = t / "build" / "CMakeFiles" / "t.dir" / "compiler_depend.make"
    scan.parent.mkdir(parents=True)
    scan.write_text("x", encoding="utf-8")
    after = AB.build_manifest(str(t))
    outputs, rewritten = AB.proof_split(before, after)
    assert outputs == [], outputs
    assert rewritten == ["build/CMakeFiles/t.dir/compiler_depend.make"]


def test_a_binary_touched_mid_run_is_named(tmp_path):
    t = _built_tree(tmp_path)
    before = AB.build_manifest(str(t))
    # The failing case: a relink or a touch of one binary during the passes.
    os.utime(t / "build" / "bench_x", ns=(1, 1))
    assert AB.moved(before, AB.build_manifest(str(t))) == ["build/bench_x"]


def test_a_file_that_appears_or_vanishes_is_named(tmp_path):
    t = _built_tree(tmp_path)
    before = AB.build_manifest(str(t))
    (t / "build" / "bench_x").unlink()
    (t / "build" / "new.o").write_text("x")
    assert AB.moved(before, AB.build_manifest(str(t))) == [
        "build/bench_x",
        "build/new.o",
    ]


def test_a_run_write_inside_the_build_tree_is_not_a_build(tmp_path):
    # Negative control: a snapshot under history IS excluded, but a build
    # output in the same tree is not, so the exclusion cannot hide a build.
    t = _built_tree(tmp_path)
    before = AB.build_manifest(str(t))
    (t / "benchmarks" / "history").mkdir(parents=True)
    (t / "benchmarks" / "history" / "x.json").write_text("{}")
    assert AB.moved(before, AB.build_manifest(str(t))) == []
    (t / "build" / "libdoppler.a").write_text("rebuilt, longer")
    assert AB.moved(before, AB.build_manifest(str(t))) == [
        "build/libdoppler.a"
    ]


def test_a_is_not_on_the_low_cpu_in_every_pass():
    # The low CPU of a class takes the interrupts, so A on it in every pass
    # would bias every ratio. The schedule must put B there sometimes.
    pairs = [(0, 0, 1), (0, 2, 3), (1, 8, 10)]
    waves = AB.pair_schedule(3, pairs)
    low = [(ca == min(pairs[p][1:])) for w in waves for _, p, _, ca, _ in w]
    assert not all(low)


@needs_posix
def test_a_pass_is_pinned_from_its_thread_not_with_preexec(monkeypatch):
    # The pass sets its own affinity first, then runs with no cpus argument
    # (so no preexec_fn). Failing case: a pass handed cpus would fork with a
    # preexec in a threaded process, which subprocess documents as unsafe.
    calls = []
    monkeypatch.setattr(
        AB.os,
        "sched_setaffinity",
        lambda pid, cpus: calls.append(("affinity", cpus)),
    )
    monkeypatch.setattr(
        AB,
        "bench_once",
        lambda wt, cpus=None, tag=None, on_start=None, timing=None: (
            calls.append(("run", cpus, tag, timing)) or 1
        ),
    )
    t: dict = {}
    AB._pinned_pass("wt", 3, "pass00", timing=t)
    # the pass's timing dict reaches bench_once, which fills it (#3649)
    assert calls == [("affinity", [3]), ("run", None, "pass00", t)]
    assert calls[1][3] is t


def _pass_with_rows(cls, rows_a, rows_b):
    def snap(rows):
        return {
            "benchmarks": [
                {"name": k, "stats": {"min": v}} for k, v in rows.items()
            ]
        }

    return {
        "cls": cls,
        "A": {"c": snap(rows_a), "py": None},
        "B": {"c": snap(rows_b), "py": None},
    }


def test_a_row_paired_in_fewer_passes_than_k_is_a_named_problem():
    full = _pass_with_rows(0, {"x::r": 1.0}, {"x::r": 1.0})
    dropped = _pass_with_rows(1, {}, {})  # this pass lost the row
    result, problems = AB.judge_paired([full, full, dropped], {}, 3)
    assert result["c:x::r"]["n"] == 2
    assert problems == [
        "c:x::r was paired in 2 of 3 passes: a pass dropped it, so it is "
        "not judged from every pass"
    ]
    # Negative control: the same row paired in every pass has no problem.
    _, clean = AB.judge_paired([full, full, full], {}, 3)
    assert clean == []


@needs_posix
def test_a_row_short_of_k_prints_its_table_and_json_then_fails(
    monkeypatch, tmp_path, capsys
):
    """Failing case: pass 2 of 4 drops row ``x::r`` on side B. The run
    fails, but after the table (n = 3) and the JSON, not before them."""
    full = _named({"x::r": 1.0, "x::s": 1.0})

    def snap(wt, cpus, tag=None, on_start=None, timing=None):
        # Passes run on threads, so the drop is keyed by side and tag.
        short = wt == "B" and tag == "pass01"
        return {"benchmarks": []}, (_named({"x::s": 1.0}) if short else full)

    _fake_parallel(monkeypatch, {})
    monkeypatch.setattr(AB, "bench_once", snap)
    out_json = tmp_path / "run.json"
    rc = AB.main(["A", "B", "-k", "4", "--parallel", "--json", str(out_json)])
    assert rc == 1
    out = capsys.readouterr().out
    lines = out.splitlines()
    problem = (
        "bench-ab: c:x::r was paired in 3 of 4 passes: a pass dropped it, "
        "so it is not judged from every pass"
    )
    assert problem in lines, out
    # The table's row line (it starts with the row id; the problem line
    # starts with "bench-ab:") comes before the refusal, its n column 3.
    row = next(i for i, ln in enumerate(lines) if ln.startswith("c:x::r "))
    assert lines[row].split()[5] == "3", lines[row]
    assert row < lines.index(problem), out
    record = json.loads(out_json.read_text("utf-8"))
    assert record["rows"]["c:x::r"]["n"] == 3
    assert any("3 of 4" in p for p in record["problems"])


@needs_posix
def test_a_failed_pass_stops_its_wave_and_names_it(tmp_path):
    # Failing case: without fail-fast the sleeper runs its full 30 s, and the
    # wave ends only then. The sibling's pid must also be gone afterwards.
    sleeper_pids = []

    def sleeper(on_start):
        def record(pid):
            sleeper_pids.append(pid)
            on_start(pid)

        rc, _, _ = BI._timed_make_bench(
            ["sh", "-c", "sleep 30"], str(tmp_path), None, on_start=record
        )
        return rc

    def failer(on_start):
        rc, _, _ = BI._timed_make_bench(
            ["sh", "-c", "sleep 0.2; exit 3"],
            str(tmp_path),
            None,
            on_start=on_start,
        )
        if rc:
            raise RuntimeError(f"exit {rc}")
        return rc

    started = time.monotonic()
    with (
        ThreadPoolExecutor(max_workers=2) as pool,
        pytest.raises(SystemExit) as err,
    ):
        AB.run_wave(
            pool,
            [
                ("pass 1 side A cpu 0", sleeper),
                ("pass 1 side B cpu 1", failer),
            ],
        )
    assert time.monotonic() - started < 15
    assert "pass 1 side B cpu 1 failed" in str(err.value)
    assert "pass 1 side A cpu 0" not in str(err.value)
    assert sleeper_pids
    with pytest.raises(ProcessLookupError):
        os.kill(sleeper_pids[0], 0)  # the killed sibling is gone


def _sleeping_job(procs):
    """A wave job that leads its own session running ``sleep 60``, as a
    pinned pass does, and reports its pid."""

    def job(on_start):
        p = subprocess.Popen(["sleep", "60"], start_new_session=True)
        procs.append(p)
        on_start(p.pid)
        return p.wait()

    return job


@pytest.fixture
def unhandled(monkeypatch):
    """A stop signal no handler of bench-ab's caught is recorded, not fatal:
    without this, the failing case would end the pytest process."""
    seen: list = []
    old = {
        s: signal.signal(s, lambda n, f: seen.append(n))
        for s in AB.STOP_SIGNALS
    }
    yield seen
    for s, h in old.items():
        signal.signal(s, h)


@pytest.fixture
def stops(unhandled):
    """bench-ab's stop handlers installed over `unhandled`, then removed."""
    installed = AB.StopSignals.install()
    yield installed
    installed.restore()


@needs_posix
@pytest.mark.parametrize("signum", AB.STOP_SIGNALS)
def test_a_stop_signal_kills_every_pass_in_the_wave(signum, stops, unhandled):
    procs: list = []
    jobs = [(f"p{i}", _sleeping_job(procs)) for i in range(4)]
    threading.Timer(1.0, os.kill, (os.getpid(), signum)).start()
    with (
        ThreadPoolExecutor(max_workers=4) as pool,
        pytest.raises(AB.StopSignalError) as e,
    ):
        AB.run_wave(pool, jobs)
    assert e.value.signum == signum
    assert len(procs) == 4
    # each session was killed, well short of its 60 s
    assert all(p.wait(timeout=5) == -signal.SIGKILL for p in procs)
    assert unhandled == []


@needs_posix
def test_a_second_signal_cannot_cut_the_kills_short(
    monkeypatch, stops, unhandled
):
    """A second Ctrl-C, sent while the first one's kills run, is a no-op.
    Failing case: if it raised, the kills after the first would be skipped
    and three passes would sleep on, past the 5 s wait."""
    procs: list = []
    jobs = [(f"p{i}", _sleeping_job(procs)) for i in range(4)]
    real_killpg = os.killpg
    calls: list = []

    def killpg_then_signal(pid, sig):
        calls.append(pid)
        if len(calls) == 1:
            os.kill(os.getpid(), signal.SIGINT)  # the impatient second one
        real_killpg(pid, sig)

    monkeypatch.setattr(AB.os, "killpg", killpg_then_signal)
    threading.Timer(1.0, os.kill, (os.getpid(), signal.SIGINT)).start()
    with (
        ThreadPoolExecutor(max_workers=4) as pool,
        pytest.raises(AB.StopSignalError),
    ):
        AB.run_wave(pool, jobs)
    assert len(calls) == 4
    assert all(p.wait(timeout=5) == -signal.SIGKILL for p in procs)
    assert unhandled == []


@needs_posix
def test_only_the_first_stop_signal_raises(stops, unhandled):
    """Outside any held cleanup (the pool shutting down, the unwind into
    main), a second signal is a no-op. Failing case: it raises again, out
    of whatever cleanup the first one started."""
    with pytest.raises(AB.StopSignalError):
        os.kill(os.getpid(), signal.SIGTERM)
        time.sleep(1)
    os.kill(os.getpid(), signal.SIGINT)
    time.sleep(0.2)  # delivered here: nothing is raised
    assert stops.signum == signal.SIGTERM
    assert unhandled == []


@needs_posix
def test_a_first_signal_in_a_failed_passs_cleanup_waits_for_it(
    monkeypatch, stops, unhandled
):
    """One pass fails, and a FIRST stop signal lands during the kills of its
    siblings. The kill-and-wait is held: every sibling is killed, then the
    stop is raised at the hold's exit. Failing case: unheld, the signal
    raises out of the first kill and two siblings sleep on."""
    procs: list = []

    def failer(on_start):
        time.sleep(0.5)
        raise RuntimeError("exit 3")

    jobs = [(f"s{i}", _sleeping_job(procs)) for i in range(3)]
    jobs.append(("f", failer))
    real_killpg = os.killpg
    calls: list = []

    def killpg_then_signal(pid, sig):
        calls.append(pid)
        if len(calls) == 1:
            os.kill(os.getpid(), signal.SIGTERM)
            time.sleep(0.1)  # delivered here, inside the held kills
        real_killpg(pid, sig)

    monkeypatch.setattr(AB.os, "killpg", killpg_then_signal)
    with (
        ThreadPoolExecutor(max_workers=4) as pool,
        pytest.raises(AB.StopSignalError) as e,
    ):
        AB.run_wave(pool, jobs)
    assert e.value.signum == signal.SIGTERM
    assert len(calls) == 3
    assert all(p.wait(timeout=5) == -signal.SIGKILL for p in procs)
    assert unhandled == []


@needs_posix
def test_a_pass_that_starts_after_the_stop_is_killed_on_arrival(
    stops, unhandled
):
    """Failing case: the late pass reports its pid after the stop, and
    without the kill on arrival it would sleep its full 60 s."""
    procs: list = []

    def late(on_start):
        time.sleep(1.5)  # starts after the signal at 0.5 s
        p = subprocess.Popen(["sleep", "60"], start_new_session=True)
        procs.append(p)
        on_start(p.pid)
        return p.wait()

    threading.Timer(0.5, os.kill, (os.getpid(), signal.SIGTERM)).start()
    started = time.monotonic()
    with (
        ThreadPoolExecutor(max_workers=1) as pool,
        pytest.raises(AB.StopSignalError),
    ):
        AB.run_wave(pool, [("late", late)])
    assert time.monotonic() - started < 15
    assert procs[0].wait(timeout=5) == -signal.SIGKILL


@needs_posix
def test_a_signal_that_arrives_ignored_stays_ignored(
    monkeypatch, capsys, unhandled
):
    """``nohup make bench-ab PARALLEL=1 &`` and the SSH session closes: the
    SIGHUP was ignored when bench-ab started, so the run measures on.
    Failing case: replaced by the stop handler, it ends the run with 129."""
    snaps = {s: _named({"x::r": 1.0}) for s in "AB"}
    _fake_parallel(monkeypatch, snaps)
    signal.signal(signal.SIGHUP, signal.SIG_IGN)

    def hung_up(wt, cpus, tag=None, on_start=None, timing=None):
        os.kill(os.getpid(), signal.SIGHUP)
        time.sleep(0.2)
        return {"benchmarks": []}, snaps[wt]

    monkeypatch.setattr(AB, "bench_once", hung_up)
    assert AB.main(["A", "B", "-k", "4", "--parallel"]) == 0
    assert "stopped by signal" not in capsys.readouterr().out
    assert signal.getsignal(signal.SIGHUP) == signal.SIG_IGN


@needs_posix
@pytest.mark.parametrize("signum", AB.STOP_SIGNALS)
def test_a_stop_signal_removes_the_worktrees_and_restores_handlers(
    monkeypatch, capsys, unhandled, signum
):
    removed: list = []
    snaps = {s: _named({"x::r": 1.0}) for s in "AB"}
    _fake_parallel(monkeypatch, snaps)
    monkeypatch.setattr(
        AB,
        "_remove_worktrees",
        lambda wts, **k: removed.append(dict(wts)) or [],
    )
    before = signal.getsignal(signum)

    def killed_pass(wt, cpus, tag=None, on_start=None, timing=None):
        # The signal lands while the main thread waits on the wave.
        os.kill(os.getpid(), signum)
        time.sleep(0.5)
        return {"benchmarks": []}, snaps[wt]

    monkeypatch.setattr(AB, "bench_once", killed_pass)
    assert AB.main(["A", "B", "-k", "4", "--parallel"]) == 128 + signum
    assert f"stopped by signal {signum}" in capsys.readouterr().out
    assert removed == [{"A": "A", "B": "B"}]
    assert signal.getsignal(signum) is before
    # Failing case the fixture guards: without bench-ab's handler the
    # signal reaches the fallback, and the run would have measured on.
    assert unhandled == []


@needs_posix
def test_a_stop_during_a_build_removes_the_tree_being_built(
    monkeypatch, capsys, unhandled
):
    """The signal lands inside A's build. Failing case: with the path
    recorded only once its build returned, nothing would be removed."""
    removed: list = []
    _fake_parallel(monkeypatch, {})
    monkeypatch.setattr(
        AB,
        "_remove_worktrees",
        lambda wts, **k: removed.append(dict(wts)) or [],
    )

    def building(build, commit, wt, **kw):
        assert kw["own_session"] is True  # a parallel build is killed whole
        os.kill(os.getpid(), signal.SIGTERM)
        time.sleep(0.5)
        raise AssertionError("the signal did not stop the build")

    monkeypatch.setattr(AB, "setup_worktree", building)
    assert AB.main(["A", "B", "-k", "4", "--parallel"]) == 128 + 15
    assert removed == [{"A": "A"}]
    assert unhandled == []


def _proc_state(pid):
    """The state letter ``/proc/<pid>/stat`` gives (``Z`` for a zombie),
    or None when the pid is gone."""
    try:
        with open(f"/proc/{pid}/stat", encoding="utf-8") as fh:
            # The state follows the parenthesized command name.
            return fh.read().rpartition(")")[2].split()[0]
    except (FileNotFoundError, ProcessLookupError):
        # gone, or reaped between the open and the read
        return None


def _dead(pid):
    """Dead whether or not anyone reaped it: in a container whose PID 1
    reaps nothing, a killed orphan stays a zombie and its pid stays taken,
    so `os.kill(pid, 0)` still succeeds."""
    return _proc_state(pid) in (None, "Z", "X")


@needs_posix
def test_a_stopped_build_takes_every_process_below_it(tmp_path, stops):
    """`_run_own_session` kills the build's whole session on a stop, its
    grandchildren included. Failing case: `subprocess.run` kills only the
    direct child, and the grandchild here would sleep its 60 s."""
    pidfile = tmp_path / "grandchild"
    cmd = ["sh", "-c", f"sleep 60 & echo $! > {pidfile}; wait"]
    threading.Timer(1.0, os.kill, (os.getpid(), signal.SIGTERM)).start()
    with pytest.raises(AB.StopSignalError):
        BI._run_own_session(cmd, str(tmp_path))
    grandchild = int(pidfile.read_text(encoding="utf-8"))
    deadline = time.monotonic() + 5
    while not _dead(grandchild) and time.monotonic() < deadline:
        time.sleep(0.05)
    assert _dead(grandchild), _proc_state(grandchild)


def _record_sessions(monkeypatch):
    """Patch the build and the removal to record their ``own_session``;
    returns the two lists, builds then removals."""
    builds: list = []
    removals: list = []
    monkeypatch.setattr(
        AB,
        "setup_worktree",
        lambda b, c, wt, **k: builds.append(k["own_session"]) or wt,
    )
    monkeypatch.setattr(
        AB,
        "_remove_worktrees",
        lambda wts, **k: removals.append(k["own_session"]) or [],
    )
    return builds, removals


@needs_posix
def test_a_parallel_run_builds_and_removes_out_of_the_terminal(
    monkeypatch,
):
    """main() asks each build and the removal for its own session in
    parallel mode. Failing case: the argument dropped, and git or a build
    back in the terminal's process group."""
    snaps = {s: _named({"x::r": 1.0}) for s in "AB"}
    _fake_parallel(monkeypatch, snaps)
    builds, removals = _record_sessions(monkeypatch)
    assert AB.main(["A", "B", "-k", "4", "--parallel"]) == 0
    assert (builds, removals) == ([True, True], [True])


def test_a_sequential_run_builds_and_removes_as_on_main(monkeypatch):
    """main() asks no build and no removal for its own session in
    sequential mode, which stays as on main. Failing case: ``own_session``
    hard-coded True, and a sequential build out of the terminal's reach."""
    _fake_main(monkeypatch, [{"r": 1.0}] * 3, [{"r": 1.0}] * 3)
    builds, removals = _record_sessions(monkeypatch)
    assert AB.main(["A", "B", "-k", "3"]) == 0
    assert (builds, removals) == ([False, False], [False])


@needs_posix
def test_a_worktree_the_removal_cannot_take_is_named(
    monkeypatch, capsys, unhandled
):
    """A stop, then a removal that leaves A on disk. Failing case: the run
    said "the worktrees removed" whatever git did."""
    snaps = {s: _named({"x::r": 1.0}) for s in "AB"}
    _fake_parallel(monkeypatch, snaps)
    monkeypatch.setattr(AB, "_remove_worktrees", lambda wts, **k: ["A"])

    def killed_pass(wt, cpus, tag=None, on_start=None, timing=None):
        os.kill(os.getpid(), signal.SIGTERM)
        time.sleep(0.5)
        return {"benchmarks": []}, snaps[wt]

    monkeypatch.setattr(AB, "bench_once", killed_pass)
    assert AB.main(["A", "B", "-k", "4", "--parallel"]) == 128 + 15
    out = capsys.readouterr().out
    assert "bench-ab: worktree not removed: A" in out.splitlines(), out
    assert "1 worktree(s) remain, named above" in out, out
    assert "the worktrees removed" not in out, out


def test_the_removal_reports_what_it_left_and_leaves_the_terminal(
    monkeypatch, tmp_path
):
    """`_remove_worktrees` returns each path still on disk, and with
    ``own_session`` runs git out of the terminal's process group, so a
    second Ctrl-C reaches bench-ab, which holds it, and not git. Failing
    cases: git in the foreground group, or a remaining path unreported."""
    calls: list = []
    real_run = BI._run

    def recording_run(cmd, cwd, **kw):
        calls.append(kw.get("start_new_session"))
        return real_run(cmd, cwd, **kw)

    monkeypatch.setattr(BI, "_run", recording_run)
    stray = tmp_path / "not-a-worktree"
    stray.mkdir()  # git refuses to remove it, so it stays
    gone = tmp_path / "never-made"
    assert BI._remove_worktrees(
        {"A": str(stray), "B": str(gone)}, own_session=True
    ) == [str(stray)]
    assert calls == [True, True]


def test_a_parallel_build_runs_in_its_own_session(monkeypatch):
    """`setup_worktree(own_session=True)` takes the build through
    `_run_own_session`, the path a stop kills whole. Failing case: the
    plain `_run`, which kills only the direct `make`."""
    seen: list = []

    class R:
        returncode, stderr, stdout = 0, "", ""

    def fake_run(cmd, cwd, **kw):
        seen.append(("run", cmd[0]))
        return R()

    def fake_own(cmd, cwd, env=None):
        seen.append(("own", cmd[0]))
        return R()

    monkeypatch.setattr(BI, "_run", fake_run)
    monkeypatch.setattr(BI, "_run_own_session", fake_own)
    # The flavour check reads the build's cache; the fake build writes none.
    monkeypatch.setattr(BI, "cmake_cache_value", lambda wt, key: "OFF")
    BI.setup_worktree("portable", "abc1234", wt="/tmp/x-wt", own_session=True)
    assert ("own", "make") in seen and ("run", "make") not in seen, seen
    # Negative control: the release tool's default keeps the plain run.
    seen.clear()
    BI.setup_worktree("portable", "abc1234", wt="/tmp/x-wt")
    assert ("run", "make") in seen and ("own", "make") not in seen, seen


@needs_posix
def test_a_stop_during_the_final_removal_lets_it_finish(
    monkeypatch, capsys, unhandled
):
    """A signal while the worktrees are being removed is held: the removal
    completes, then the run reports the stop. Failing case: raised there,
    it would escape main() half way through the removal."""
    snaps = {s: _named({"x::r": 1.0}) for s in "AB"}
    _fake_parallel(monkeypatch, snaps)
    removed: list = []

    def removing(wts, **k):
        os.kill(os.getpid(), signal.SIGTERM)
        time.sleep(0.2)
        removed.append(dict(wts))
        return []

    monkeypatch.setattr(AB, "_remove_worktrees", removing)
    assert AB.main(["A", "B", "-k", "4", "--parallel"]) == 128 + 15
    assert removed == [{"A": "A", "B": "B"}]
    assert "stopped by signal 15" in capsys.readouterr().out
    assert unhandled == []


@needs_posix
@pytest.mark.skipif(
    not hasattr(os, "sched_getaffinity") or len(os.sched_getaffinity(0)) < 2,
    reason="needs Linux affinity and two CPUs, as the mode does",
)
def test_a_pinned_pass_child_runs_on_its_cpu(monkeypatch, tmp_path):
    """A real child of a pinned pass reads its own affinity: the worker
    thread's CPU reaches it through Popen, and the main thread keeps its
    own. Failing case: pinning the process, or nothing, shows here."""
    mine = os.sched_getaffinity(0)
    cpu = max(mine)
    probe = [
        sys.executable,
        "-c",
        "import os; print(sorted(os.sched_getaffinity(0)))",
    ]

    def real_child(wt, cpus=None, tag=None, on_start=None, timing=None):
        rc, _, stamps = BI._timed_make_bench(probe, wt, cpus, on_start)
        assert rc == 0
        return stamps[-1][1]

    monkeypatch.setattr(AB, "bench_once", real_child)
    with ThreadPoolExecutor(max_workers=1) as pool:
        seen = pool.submit(AB._pinned_pass, str(tmp_path), cpu, "t").result()
    assert seen == f"[{cpu}]"
    assert os.sched_getaffinity(0) == mine


def test_a_clean_wave_returns_its_results_in_job_order():
    with ThreadPoolExecutor(max_workers=2) as pool:
        out = AB.run_wave(
            pool, [("a", lambda on_start: 1), ("b", lambda on_start: 2)]
        )
    assert out == [1, 2]


@pytest.mark.parametrize(
    "name",
    [
        "build/CMakeFiles/bench_x.dir/bench_x.c.o",
        "build/libdoppler.a",
        "build/libdoppler.so",
        "build/bench_arith_core",
    ],
)
def test_a_moved_output_refuses_the_run(name):
    # Failing case: an object, library, shared object or bench binary that
    # moves is a build during measurement, so it must be in the refusal list.
    moved_list, scan = AB.proof_split({name: (1, 1)}, {name: (1, 2)})
    assert moved_list == [name]
    assert scan == []


def test_a_moved_depend_scan_file_is_counted_not_refused():
    # Failing case: the scan is rewritten by every pass's cmake --build, so
    # counting it as a refusal would refuse every parallel run.
    name = "build/CMakeFiles/bench_x.dir/compiler_depend.make"
    moved_list, scan = AB.proof_split({name: (1, 1)}, {name: (1, 2)})
    assert moved_list == []
    assert scan == [name]


@pytest.mark.parametrize(
    "name",
    [
        "build/compiler_depend.make",
        "build/CMakeFiles/x.dir/compiler_depend.make.bak",
        "build/CMakeFiles/x.dir/notcompiler_depend.make",
        "build/CMakeFiles/x.dir/compiler_depend.o",
        "build/x.dir/compiler_depend.make",
    ],
)
def test_a_name_that_only_resembles_a_scan_file_still_refuses(name):
    # Negative control: a substring match or a wrong directory must not pass
    # a file off as scan state, or a real output could slip through.
    assert AB.depend_scan(name) is False
    assert AB.proof_split({name: (1, 1)}, {name: (1, 2)})[0] == [name]


@needs_posix
def test_a_refused_run_record_keeps_its_passes_and_moved_files(
    monkeypatch, tmp_path, capsys
):
    """main()'s refused branch, end to end: a build output that moves
    between the manifests refuses the run, and its JSON keeps the passes
    and the moved file but carries no verdict rows."""
    snaps = {s: _named({"x::r": 1.0}) for s in "AB"}
    _fake_parallel(monkeypatch, snaps)
    reads = {"A": iter([(1, 1), (2, 1)]), "B": iter([(1, 1), (1, 1)])}
    monkeypatch.setattr(
        AB, "build_manifest", lambda wt, **k: {"lib.a": next(reads[wt])}
    )
    path = tmp_path / "run.json"
    rc = AB.main(["A", "B", "-k", "4", "--parallel", "--json", str(path)])
    assert rc == 1
    assert "build output moved in A: lib.a" in capsys.readouterr().out
    loaded = json.loads(path.read_text(encoding="utf-8"))
    assert loaded["refused"] is True and loaded["mode"] == "parallel"
    assert loaded["moved"] == {"A": ["lib.a"], "B": []}
    assert "rows" not in loaded
    # numbered from 1, as the per-pass timing record numbers them
    assert [p["pass"] for p in loaded["passes"]] == [1, 2, 3, 4]
    # and the schedule numbers the same passes the same way
    assert sorted(p[0] for w in loaded["schedule"] for p in w) == [1, 2, 3, 4]


def test_a_run_record_writes_to_a_bare_file_name(
    monkeypatch, tmp_path, capsys
):
    # Failing case: JSON=run.json has no directory, and makedirs("") raises.
    monkeypatch.chdir(tmp_path)
    _fake_main(monkeypatch, [{"r": 1.0}] * 3, [{"r": 1.0}] * 3)
    assert AB.main(["A", "B", "-k", "3", "--json", "run.json"]) == 0
    assert json.loads((tmp_path / "run.json").read_text("utf-8"))["rows"]


def test_a_row_declaring_threads_above_one_is_not_paired():
    # Failing case: a row that declares threads=4 is pinned to one CPU in the
    # parallel mode, so it times contention and must not get a ratio.
    one = {
        "benchmarks": [{"name": "x::push[threads=4]", "stats": {"min": 1.0}}]
    }
    two = {
        "benchmarks": [{"name": "x::push[threads=4]", "stats": {"min": 1.5}}]
    }

    def side(snap):
        return {"c": snap, "py": None}

    ps = [{"cls": 0, "A": side(one), "B": side(two)}] * 3
    result, problems = AB.judge_paired(ps, {}, 3)
    assert result["c:x::push[threads=4]"]["verdict"] == AB.THREADED
    assert "ratio" not in result["c:x::push[threads=4]"]
    assert AB.THREADED not in AB.FAILING
    assert problems == []
    assert AB.failures(result) == []


@needs_posix
def test_an_all_threaded_selection_says_why_and_the_tally_counts_it(
    monkeypatch, capsys
):
    snaps = {s: _named({"x::r[threads=4]": 1.0}) for s in "AB"}
    _fake_parallel(monkeypatch, snaps)
    assert AB.main(["A", "B", "-k", "4", "--parallel"]) == 1
    out = capsys.readouterr().out
    assert (
        "bench-ab: 1 row(s) judged for the whole suite declare threads=, "
        "which the parallel "
        "mode does not time (one CPU per pass); run them without "
        "PARALLEL=1"
    ) in out, out
    assert "no row was measured on both sides" not in out, out
    # A threaded row beside one B alone measured: both reasons are named.
    snaps = {
        "A": _named({"x::r[threads=4]": 1.0}),
        "B": _named({"x::r[threads=4]": 1.0, "x::new": 1.0}),
    }
    _fake_parallel(monkeypatch, snaps)
    assert AB.main(["A", "B", "-k", "4", "--parallel"]) == 1
    out = capsys.readouterr().out
    assert "1 row(s) judged for the whole suite declare" in out, out
    assert (
        "bench-ab: no row was measured on both sides (1 ran on one side only)"
    ) in out, out
    # With one paired row beside it, the run passes, and the closing tally
    # counts the threaded row instead of leaving it out.
    snaps = {s: _named({"x::r[threads=4]": 1.0, "x::s": 1.0}) for s in "AB"}
    _fake_parallel(monkeypatch, snaps)
    assert AB.main(["A", "B", "-k", "4", "--parallel"]) == 0
    assert "1 unpaired-threads" in capsys.readouterr().out


@pytest.mark.parametrize(
    ("name", "threaded"),
    [
        ("x::push[air,threads=4]", True),
        ("x::map[threads=all]", True),
        ("x::map[threads=0]", True),
        ("x::push[air,threads=1]", False),
        # the pre-#3671 spellings are not read: lint holds the one spelling
        ("x::op5M_U50k_t8_nc254", False),
        ("x::delay_doppler_256x4096_all", False),
    ],
)
def test_only_the_threads_param_declares_a_threaded_row(name, threaded):
    assert AB.row_threaded(name) is threaded


_gate_spec = importlib.util.spec_from_file_location(
    "check_bench_threads", SCRIPTS / "check_bench_threads.py"
)
assert _gate_spec is not None and _gate_spec.loader is not None
GATE = importlib.util.module_from_spec(_gate_spec)
_gate_spec.loader.exec_module(GATE)


@pytest.mark.parametrize(
    ("kind", "written", "accepts", "reads"),
    [
        ("c", '"push[air,threads=4]"', True, True),
        ("c", '"push[threads=4]"', True, True),
        ("c", '"push[threads=4,air]"', True, True),
        ("c", '"push[threads=%d]"', True, True),  # a printf count
        ("c", '"push[air, threads=4]"', False, False),  # the space
        ("c", '"push[air,nthreads=4]"', False, False),
        ("py", '["threads=4"]', True, True),
        ("py", '["air-threads=4"]', True, True),  # pytest's join
        ("py", '["air threads=4"]', False, False),
        # the one Python format the gate can see is formatted
        ("py", '[f"threads={n}" for n in (4,)]', True, True),
        ("py", '[f"threads={n}x" for n in (4,)]', False, False),  # lookahead
        ("py", '[f"threads {n}" for n in (4,)]', False, False),
        # a field that renders other than a count: 4.0, and 'all' quoted
        ("py", '[f"threads={n:.1f}" for n in (4,)]', False, False),
        ("py", '[f"threads={n!r}" for n in ("all",)]', False, False),
        # the f forgotten, or a % never applied: pytest keeps it as written
        ("py", '["threads={n}"]', False, False),
        ("py", '["threads=%d"]', False, False),
        # formatted, but by text the gate cannot tell from the two above
        ("py", '["threads=%d" % n for n in (4,)]', False, True),
        ("py", '["threads={}".format(n) for n in (4,)]', False, True),
    ],
)
def test_the_gate_accepts_only_what_bench_ab_reads(
    tmp_path, kind, written, accepts, reads
):
    """One regex, two readers. Each spelling is rendered as the row name
    the benchmark would record -- C's ``%d`` formatted, Python's ``ids=``
    evaluated -- not typed by hand. A declaration ``make lint`` accepts is
    one bench-ab reads as threaded; the gate refuses more than that only
    where it cannot see a format is applied, and says to use an f-string.
    Failing cases (#3638's reviews): ``[air, threads=4]`` and
    ``air-threads=all`` taken by the gate and read as one thread; a plain
    ``"threads={n}"`` and ``"threads=%d"`` taken and rendered unformatted;
    ``{n:.1f}`` and ``{n!r}`` taken and rendered ``4.0`` and ``'all'``."""
    if kind == "c":
        rel = "native/benchmarks/x/bench_x.c"
        text = (
            "dp_thread_create (&t, f, 0);\n"
            f"jm_bench_add (b, {written}, t, 5, 1);\n"
        )
        literal = ast.literal_eval(written)
        name = "c:x::" + (literal % 4 if "%" in literal else literal)
    else:
        rel = "src/doppler/x/benchmarks/bench_x.py"
        text = (
            f'@pytest.mark.parametrize("n", [4], ids={written})\n'
            "def test_x(benchmark, n):\n    X(nthreads=n)\n"
        )
        name = f"py:x::test_x[{eval(written, {})[0]}]"
    (tmp_path / rel).parent.mkdir(parents=True)
    (tmp_path / rel).write_text(text, encoding="utf-8")
    found = GATE.find_undeclared_threads(tmp_path)
    assert (found == []) is accepts, (found, name)
    # threaded at all, not merely "not 4": a loose count reads `{n}` too
    assert AB.row_threaded(name) is reads, (AB.row_threads(name), name)
    if reads:
        assert AB.row_threads(name) == "4", name
    if not accepts and kind == "py" and "threads=" in written:
        assert 'f"threads={n}"' in found[0], found


def test_a_threaded_row_through_the_real_renames_stays_threaded():
    """Item 3 of #3638's review: pair_governed rewrote a THREADED verdict
    (no ratio) to UNPAIRED, which fails. The real table renames this row
    from its pre-#3671 name, so A has the old name and B the new one."""
    renames = AB.read_renames(str(REPO))
    old = "correlator::op5M_U50k_t8_nc254"
    new = "correlator::op5M_U50k_nc254[threads=8]"
    assert renames["c:" + old] == "c:" + new

    def side(name):
        return {
            "c": {"benchmarks": [{"name": name, "stats": {"min": 1.0}}]},
            "py": None,
        }

    ps = [{"cls": 0, "A": side(old), "B": side(new)}] * 4
    result, problems = AB.judge_paired(ps, renames, 4)
    assert problems == []
    assert result["c:" + new]["verdict"] == AB.THREADED
    assert result["c:" + new]["alias_from"] == "c:" + old
    assert AB.failures(result) == []
    # Negative control: a renamed row B never measured is still UNPAIRED.
    gone = [{"cls": 0, "A": side(old), "B": side("correlator::x")}] * 4
    result, _ = AB.judge_paired(gone, renames, 4)
    assert result["c:" + new]["verdict"] == "UNPAIRED"


def test_a_row_declaring_threads_one_stays_paired():
    # Negative control: threads=1 is one thread, timed on one CPU as intended,
    # so it must keep its ratio and still be judged.
    one = {
        "benchmarks": [{"name": "x::push[threads=1]", "stats": {"min": 1.0}}]
    }
    two = {
        "benchmarks": [{"name": "x::push[threads=1]", "stats": {"min": 1.5}}]
    }

    def side(snap):
        return {"c": snap, "py": None}

    ps = [{"cls": 0, "A": side(one), "B": side(two)}] * 3
    result, _ = AB.judge_paired(ps, {}, 3)
    assert result["c:x::push[threads=1]"]["verdict"] == "SLOWER"


def test_the_paired_floor_reports_5_percent_not_4():
    """Parallel mode reports a shift of 5% or more, by the rule that a
    bench shift under 5% is recorded, not chased (#3104). A row with a
    tight band (every pass the same ratio) shows the floor alone: +4% is a
    TIE; +5.5% and +6% are SLOWER; -5.5% is FASTER. The failing cases: a
    floor at or below 0.04 flags the +4% row; one at or above 0.055 passes
    +5.5%. (+6% alone would not catch 0.06: 1.06 - 1 is 0.0600...05 in
    floating point, just over that floor.)"""
    cases = (
        (1.04, "TIE"),
        (1.055, "SLOWER"),
        (1.06, "SLOWER"),
        (0.945, "FASTER"),
    )
    for ratio, verdict in cases:
        v = AB.paired_verdict([(0, 1.0, ratio)] * 5)
        assert v["band"] == 0.0, v
        assert v["verdict"] == verdict, (ratio, v)


def _two_commit_repo(tmp_path):
    """A repo whose first commit is clean and whose second is not.

    The first commit's benchmark mentions /tmp only in a comment (prose,
    which the scanner passes); the second adds a fixed ``"/tmp/..."``
    literal on line 2, the #3640 shape.
    """
    bench = tmp_path / "native/benchmarks/x/bench_x.c"
    bench.parent.mkdir(parents=True)
    py = tmp_path / "src/doppler/x/benchmarks/bench_x.py"
    py.parent.mkdir(parents=True)
    py.write_text("def test_x():\n    pass\n")
    bench.write_text("/* scratch lives in /tmp */\n")
    _git(tmp_path, "init", "-q")
    _git(tmp_path, "add", ".")
    _git(tmp_path, "commit", "-q", "-m", "clean")
    clean = _git(tmp_path, "rev-parse", "--short", "HEAD")
    bench.write_text(
        '/* scratch lives in /tmp */\nfopen ("/tmp/dp_x.bin", "wb");\n'
    )
    _git(tmp_path, "commit", "-q", "-am", "fixed path")
    fixed = _git(tmp_path, "rev-parse", "--short", "HEAD")
    return clean, fixed


def test_a_commit_without_a_scanned_directory_is_scanned_not_refused(
    tmp_path, monkeypatch
):
    """Failing case: an older A with only one of SCAN's directories. git
    archive refuses an unmatched pathspec, so asking for every SCAN entry
    would end the run on A's history rather than its sources. Each side is
    tried alone, the glob one (``src/doppler/*/benchmarks``) included."""
    monkeypatch.setattr(AB, "REPO", str(tmp_path))
    _git(tmp_path, "init", "-q")
    for rel, text, hit in (
        (
            "native/benchmarks/x/bench_x.c",
            'fopen ("/tmp/dp_x.bin", "wb");\n',
            "native/benchmarks/x/bench_x.c:1",
        ),
        (
            "src/doppler/x/benchmarks/bench_x.py",
            'open("/tmp/dp_x.bin", "wb")\n',
            "src/doppler/x/benchmarks/bench_x.py:1",
        ),
    ):
        _git(tmp_path, "rm", "-rq", "--ignore-unmatch", ".")
        p = tmp_path / rel
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(text)
        _git(tmp_path, "add", rel)
        _git(tmp_path, "commit", "-q", "-m", rel)
        head = _git(tmp_path, "rev-parse", "--short", "HEAD")
        assert AB.fixed_tmp_hits(head) == [hit]


class _BuiltError(Exception):
    """Raised by the fake builder once both sides reached it."""


def _parallel_main(monkeypatch, repo):
    """main()'s parallel path up to the build, recording what it builds."""
    _fake_main(monkeypatch, [], [])
    monkeypatch.setattr(AB, "REPO", str(repo))
    monkeypatch.setattr(AB, "cpu_classes", lambda: [[0, 1]])
    monkeypatch.setattr(AB, "class_pairs", lambda classes: [(0, 0, 1)])
    monkeypatch.setattr(AB, "parallel_unsupported", lambda: [])
    built = []

    def setup(build, commit, wt, **kw):
        built.append(commit)
        if len(built) == 2:
            raise _BuiltError
        return wt

    monkeypatch.setattr(AB, "setup_worktree", setup)
    return built


def test_a_parallel_side_with_a_fixed_tmp_path_is_refused_unbuilt(
    tmp_path, monkeypatch, capsys
):
    # Failing case: B's benchmark writes "/tmp/dp_x.bin", which ten
    # concurrent passes would share (#3640). The run is refused by
    # relpath:line before either side's worktree is built.
    clean, fixed = _two_commit_repo(tmp_path)
    built = _parallel_main(monkeypatch, tmp_path)
    assert AB.main([clean, fixed, "-k", "4", "--parallel"]) == 2
    assert built == []
    out = capsys.readouterr().out
    assert (
        f"bench-ab: B ({fixed}) names a fixed /tmp/ path: "
        "native/benchmarks/x/bench_x.c:2"
    ) in out
    assert f"A ({clean}) names" not in out
    # Negative control: a /tmp mention in a comment is prose, so a clean
    # pair goes on to setup_worktree for both sides.
    built = _parallel_main(monkeypatch, tmp_path)
    with pytest.raises(_BuiltError):
        AB.main([clean, clean, "-k", "4", "--parallel"])
    assert built == [clean, clean]
