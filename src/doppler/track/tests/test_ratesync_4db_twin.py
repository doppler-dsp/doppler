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

import subprocess

import pytest

from doppler.track.tests.characterization.ratesync_4db.characterize import (
    HARNESS,
    MEMORY_LIMIT,
    PLAN_COLUMNS,
    RUNS,
    SIGNALS,
    ceiling_on,
    check_output,
    complete,
    draw,
    plan,
    read_csv,
    seeds_apart,
)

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
