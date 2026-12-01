"""Fast twin of the `ratesync_4db` characterization subject.

The subject makes 600 runs of 60 s. This makes none of them. It holds what
the sweep stands on: the committed list is the planned one, no two
generators share a word, and each kind of bad output, record or verdict is
refused, beside the good one it differs from in one way. The harness's own
short runs and their bad cases are `--planned-check`, which ctest runs.

**What it does not cover.** Any result, and the memory ceiling on the
machine that makes the sweep: the sweep proves that itself, first.
"""

from __future__ import annotations

import hashlib
import json
import subprocess
from typing import TYPE_CHECKING

import pytest

from doppler.track.tests.characterization.ratesync_4db.characterize import (
    HARNESS,
    MEMORY_LIMIT,
    PLAN_COLUMNS,
    RUNS,
    SIGNALS,
    bpsk_case,
    ceiling_on,
    check_output,
    check_sweep,
    complete,
    csv_text,
    draw,
    plan,
    read_csv,
    seeds_apart,
    verdict,
    write_csv,
)
from doppler.track.tests.characterization.ratesync_4db.report import (
    loss,
    report,
    result,
)

if TYPE_CHECKING:
    from pathlib import Path

#: The harness's own seeds, for its short runs and its pairs (`p4_check()`).
CHECK_SEEDS = [
    base + 2 * i
    for base in (
        0x34644263686B0001,
        0x34644263686B1001,
        0x3464427061690001,
        0x3464427061691001,
    )
    for i in range(8)
]

#: Seeds other work has reserved; no run may use one.
RESERVED = range(1730600001, 1730600401)

CAPPED = (
    f"mem-guard: ceiling 9999M, shared across x; this command capped at "
    f"the lower of {MEMORY_LIMIT} and 9999M\n"
)


def _seeds(test: str = "main", signals: int = SIGNALS) -> list[int]:
    return [
        draw(test, s, what)
        for s in range(signals)
        for what in ("data", "noise")
    ]


def test_committed_list_is_the_planned_one() -> None:
    rows = read_csv(RUNS)
    assert rows == plan()
    assert len(rows) == 2 * SIGNALS
    assert len({r["id"] for r in rows}) == len(rows)
    assert all(abs(float(r["ppm"])) <= 1.0 for r in rows)
    assert {r["start"] for r in rows} == {"estimator"}
    # both detectors get one signal
    for a, b in zip(rows[::2], rows[1::2]):
        assert (a["detector"], b["detector"]) == ("derivative", "gardner")
        assert all(
            a[c] == b[c] for c in PLAN_COLUMNS if c not in ("id", "detector")
        )


def test_every_seed_is_its_own() -> None:
    seeds = _seeds() + CHECK_SEEDS
    assert seeds_apart(seeds)
    assert not set(seeds) & set(RESERVED)
    # the same seed, and one three words along, aren't apart
    assert not seeds_apart([*seeds, seeds[0]])
    assert not seeds_apart(
        [seeds[0], (seeds[0] + 3 * 0x9E3779B97F4A7C15) % 2**64]
    )
    assert seeds_apart([seeds[0], (seeds[0] + 4 * 0x9E3779B97F4A7C15) % 2**64])


def test_a_ceiling_counts_only_when_it_is_the_runs_own() -> None:
    assert ceiling_on(CAPPED, MEMORY_LIMIT)
    assert not ceiling_on(CAPPED, "32M")
    assert not ceiling_on("", MEMORY_LIMIT)
    assert not ceiling_on(
        "mem-guard: ceiling 9999M, shared across x\n", MEMORY_LIMIT
    )
    assert not ceiling_on(
        CAPPED + "mem-guard: no systemd user session; running unguarded\n",
        MEMORY_LIMIT,
    )


def _output(run: dict[str, str], **change: str) -> str:
    row = {**run, "ran": "1", "held": "1", "rms": "0.01", "unknown": "0"}
    row.update(at_4db="1", ber_symbols="1000")
    row.update(change)
    return ",".join(row) + "\n" + ",".join(row.values()) + "\n"


def test_a_run_counts_only_when_it_is_whole_and_its_own() -> None:
    ml, gardner = plan("twin", 1)
    assert check_output(ml, 0, _output(ml), CAPPED)[0] == ""
    good = _output(ml)
    bad = [
        (0, good, ""),  # no ceiling
        (1, _output(ml, held="0"), CAPPED),
        (0, _output(ml, held="0"), CAPPED),
        (1, good, CAPPED),
        (0, _output(ml, ran="0"), CAPPED),
        (124, good, CAPPED),  # out of time
        (137, "", CAPPED),  # killed
        (139, "", CAPPED),  # crashed
        (2, "", CAPPED),  # refused
        (0, "", CAPPED),
        (0, good.splitlines()[0] + "\n", CAPPED),  # no row
        (0, good + good.splitlines()[1] + "\n", CAPPED),  # two
        (0, good[: len(good) - 5], CAPPED),  # cut off
        (0, good[:-1], CAPPED),
        (0, _output(ml, data_seed="1"), CAPPED),
        (0, _output(ml, id="other"), CAPPED),
        (0, _output(gardner), CAPPED),
        (0, _output(ml, at_4db="0"), CAPPED),  # the level is off
        (0, _output(ml, ber_symbols="0"), CAPPED),  # nothing counted
    ]
    for status, out, err in bad:
        assert check_output(ml, status, out, err)[0], (status, out)
    # Gardner isn't judged, but its run has to be made
    assert (
        check_output(gardner, 0, _output(gardner, held="0"), CAPPED)[0] == ""
    )
    assert check_output(
        gardner, 0, _output(gardner, held="0", ran="0"), CAPPED
    )[0]
    assert check_output(gardner, 1, _output(gardner), CAPPED)[0]


def test_a_sweep_is_the_whole_list_in_order_and_nothing_else() -> None:
    planned = plan("twin", 3)
    rows = [dict(r) for r in planned]
    status = [{"id": r["id"]} for r in planned]
    assert complete(planned, rows, status) == ""
    assert complete(planned, rows[:-1], status)
    assert complete(planned, rows, status[:-1])
    assert complete(planned, [*rows, rows[0]], status)
    assert complete(planned, [rows[1], rows[0], *rows[2:]], status)
    assert complete(planned, rows, [*status, {"id": "extra"}])
    assert complete(planned, [{**rows[0], "ppm": "0"}, *rows[1:]], status)


def _verdict(lines: list[str], n: int) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        [str(HARNESS), "--planned-verdict", str(n)],
        input="".join(line + "\n" for line in lines),
        capture_output=True,
        text=True,
        check=False,
    )


def test_the_verdict_needs_every_run() -> None:
    good = ["0.01 0"] * SIGNALS
    assert _verdict(good, SIGNALS).returncode == 0
    assert _verdict(good[:-1], SIGNALS).returncode == 2
    assert _verdict([*good, good[0]], SIGNALS).returncode == 2
    assert _verdict([*good[:-1], "x 0"], SIGNALS).returncode == 2
    assert _verdict(good[:-1], SIGNALS - 1).returncode == 2
    for last in ("nan 0", "0.01 1"):
        p = _verdict([*good[:-1], last], SIGNALS)
        assert p.returncode == 1
        assert p.stdout.rstrip().endswith("UNDECIDED")
    p = _verdict(["0.02 0"] * SIGNALS, SIGNALS)
    assert p.returncode == 1
    assert p.stdout.rstrip().endswith("FAIL")


@pytest.mark.parametrize("n", [8, SIGNALS])
def test_the_harness_uses_students_t(n: int) -> None:
    stats = pytest.importorskip("scipy.stats")
    # half the signals at a mean square of 1e-4, half at 3e-4
    lines = [f"{(1e-4 if i % 2 else 3e-4) ** 0.5:.17g} 0" for i in range(n)]
    out = _verdict(lines, n).stdout.splitlines()
    got = dict(zip(out[0].split(","), out[1].split(",")))
    t = stats.t.ppf(0.95, n - 1)
    half = t * 1e-4 * (n / (n - 1)) ** 0.5 / n**0.5
    assert float(got["hi95"]) == pytest.approx((2e-4 + half) ** 0.5, rel=1e-6)
    assert float(got["lo95"]) == pytest.approx((2e-4 - half) ** 0.5, rel=1e-6)


def _saved(folder: Path) -> list[dict[str, str]]:
    """Make a saved sweep of made-up outputs, 8 signals, and return its rows.

    It is what `sweep()` writes, so the checks of saved data and the report
    can be held without a run.
    """
    planned = plan("twin", 8, 20_000)
    (folder / "raw").mkdir(parents=True)
    rows = []
    for i, run in enumerate(planned):
        made = {
            "rms": f"{0.01 + 0.0001 * (i % 5):.5f}",
            "slips": "0",
            "lost": "0",
            "missing": "0",
            "valid_in": str(3200 + i),
            "within": "32222",
            "esn0_scored_db": "4.001",
            "ber_errors": str(230 + i),
        }
        out = _output(run, **made)
        (folder / "raw" / f"{run['id']}.out").write_text(out, encoding="utf-8")
        (folder / "raw" / f"{run['id']}.err").write_text(
            CAPPED, encoding="utf-8"
        )
        rows.append(check_output(run, 0, out, CAPPED)[1])
    write_csv(folder / "runs.csv", rows)
    write_csv(
        folder / "status.csv",
        [{"id": r["id"], "exit_status": "0", "failure": ""} for r in planned],
    )
    (folder / "front.txt").write_text("exit status 0\n", encoding="utf-8")
    (folder / "verdict.csv").write_text(verdict(rows, 8)[1], encoding="utf-8")
    build = {
        "commit": "0" * 40,
        "test": "twin",
        "signals": 8,
        "nsym": 20_000,
        "machine": "none",
        "compiler": "none",
        "runs_sha256": hashlib.sha256(csv_text(planned).encode()).hexdigest(),
    }
    (folder / "build.json").write_text(json.dumps(build), encoding="utf-8")
    return rows


def _edit(folder: Path, name: str, old: str, new: str) -> None:
    text = (folder / name).read_text(encoding="utf-8")
    assert old in text, (name, old)
    (folder / name).write_text(text.replace(old, new, 1), encoding="utf-8")


def test_a_saved_sweep_agrees_with_itself(tmp_path: Path) -> None:
    good = tmp_path / "good"
    rows = _saved(good)
    assert check_sweep(good) == []
    first = rows[0]["id"]
    edits = {
        # a column the verdict doesn't read, so only the raw output tells
        "a row that isn't raw's": ("runs.csv", ",3200,", ",3100,"),
        "a failure not said": (f"raw/{first}.out", ",1,1,", ",1,0,"),
        "a verdict not the harness's": ("verdict.csv", "PASS", "FAIL"),
        "a list not planned": ("build.json", '"nsym": 20000', '"nsym": 9'),
        "a front end that failed": ("front.txt", "status 0", "status 1"),
    }
    for i, (what, edit) in enumerate(edits.items()):
        folder = tmp_path / str(i)
        _saved(folder)
        _edit(folder, *edit)
        assert check_sweep(folder), what
        assert report(folder) == 2, what
        assert not (folder / "report").exists(), what
    extra = tmp_path / "extra"
    _saved(extra)
    (extra / "raw" / "more.out").write_text("", encoding="utf-8")
    assert check_sweep(extra)
    assert check_sweep(tmp_path / "nothing")


def test_the_report_says_what_it_must(tmp_path: Path) -> None:
    pytest.importorskip("matplotlib")
    folder = tmp_path / "s"
    _saved(folder)
    assert report(folder) == 0
    text = (folder / "report" / "report.md").read_text(encoding="utf-8")
    for needed in (
        "against the provisional timing\n    reference",
        "against the provisional timing reference",
        "unchanging symbols are an\n    open limit",
        "not proven settled",
        "not certified",
        "#3525",
        "**PASS**",
        "per 128-symbol block, not per run",
        "A DEVELOPMENT folder",
    ):
        assert needed in text, needed
    assert (folder / "report" / "rms.png").exists()
    # what was seen in the counted result is said of no other folder
    assert "Cause not established" not in text
    # never written over
    assert report(folder) == 2


def test_the_first_lines_say_whether_the_claim_is_met() -> None:
    row = {
        "rms": "0.0162",
        "held": "1",
        "slips": "0",
        "lost": "0",
        "valid_in": "3200",
        "within": "32222",
        "ber_errors": "1250",
        "ber_symbols": "100000",
        "esn0_scored_db": "4.0",
    }
    by = {"derivative": [row], "gardner": [row]}
    v = {"n": "300", "b": "0.000318", "limit": "0.0159"}

    def said(rms: float, lo: float, hi: float, verdict_: str) -> str:
        return result(
            {
                **v,
                "rms": str(rms),
                "lo95": str(lo),
                "hi95": str(hi),
                "verdict": verdict_,
            },
            by,
        )

    undecided = said(0.01616, 0.01604, 0.01629, "UNDECIDED")
    assert "claim is not met" in undecided
    assert "Both bounds are above 0.0159" in undecided
    assert "only because of B" in undecided
    passed = said(0.0150, 0.0148, 0.0152, "PASS")
    assert "claim is met" in passed
    assert "Both bounds" not in passed
    # a bound under the limit isn't said to be above it
    assert "Both bounds" not in said(0.0159, 0.0158, 0.0160, "UNDECIDED")
    failed = said(0.0200, 0.0198, 0.0202, "FAIL")
    assert "Both bounds are above" in failed
    assert "only because of B" not in failed


def test_the_loss_is_the_error_counts() -> None:
    def rows(errors: int) -> list[dict[str, str]]:
        return [
            {
                "ber_errors": str(errors),
                "ber_symbols": "100000",
                "esn0_scored_db": "4.0",
            }
        ]

    # 1,250 errors in 100,000 is the ideal receiver's rate at 4 dB
    ideal, worse = loss(rows(1250)), loss(rows(2500))
    assert abs(ideal["loss_db"]) < 0.02
    assert ideal["low_db"] < ideal["loss_db"] < ideal["high_db"]
    assert worse["loss_db"] > 0.8


def test_the_simple_case_is_written_into_a_new_folder(tmp_path: Path) -> None:
    assert bpsk_case(tmp_path) == 0
    assert bpsk_case(tmp_path) == 0  # a second folder, not the first again
    one, two = tmp_path / "bpsk-1", tmp_path / "bpsk-2"
    rows = read_csv(one / "bpsk_loop.csv")
    assert {r["detector"] for r in rows} == {"derivative", "gardner"}
    assert len({(r["esn0_db"], r["seed"]) for r in rows}) == 3
    assert len(read_csv(one / "bpsk_input.csv")) == 3 * 12 * 8
    assert (two / "bpsk_loop.csv").read_bytes() == (
        one / "bpsk_loop.csv"
    ).read_bytes()
