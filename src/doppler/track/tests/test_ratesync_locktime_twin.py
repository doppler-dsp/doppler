"""Fast twin of the `ratesync_locktime` characterization subject.

The subject makes about 2.5 million records. This makes none of them. It
holds what the stages stand on: the seed bases equal the C program's, the
stages' seeds are apart from each other and from the reserved range, the
58 rows are the planned ones, the band comes from S1 as the plan says, and
the stage's refusals (a failed record, an S2 exit count over the limit) fire,
each beside the good case it differs from in one way.

**What it does not cover.** Any lock time, and the C program's own
definitions (its window, record and scoring), which the stage runs prove on
a real record.
"""

from __future__ import annotations

import re
from pathlib import Path

import pytest

from doppler.track.tests.characterization.ratesync_locktime.characterize import (  # noqa: E501
    CLEAN,
    DRAWS_PER_ROW,
    FLOOR,
    PER_SET,
    RESERVED,
    ROWS,
    S1_N,
    S2_MAX_EXITS,
    S2_N,
    SEED_BASES,
    SETS,
    band_of,
    chunks,
    exits_of,
    reuse_stage,
    seed_ranges,
    seeds_apart,
)

C = (
    Path(__file__).resolve().parents[4]
    / "native"
    / "validation"
    / "ratesync_locktime.c"
)


def line(ok: str, peak: float, sumsq: float = 1.0) -> list[str]:
    """Return one band line, as the program prints it."""
    return ["band", "x", "1", "0", ok, f"{peak}", f"{sumsq}"]


def test_seed_bases_equal_the_c_programs() -> None:
    src = C.read_text(encoding="utf-8")
    for name, value in SEED_BASES.items():
        m = re.search(rf"#define {name} (\d+)ull", src)
        assert m is not None, name
        assert int(m.group(1)) == value, name
    assert f"#define LT_PER_SET {PER_SET}ull" in src
    assert f"#define LT_N_PER_ROW {DRAWS_PER_ROW}u" in src


def test_seeds_are_apart_and_clear_of_the_reserved_range() -> None:
    assert seeds_apart()
    for first, last in seed_ranges():
        assert last < RESERVED[0] or first > RESERVED[1]


def test_the_stage_spans_are_wide_enough_for_their_records() -> None:
    # a set's records must fit in the stride between sets
    assert S1_N <= PER_SET
    assert S2_N <= PER_SET


def test_there_are_58_rows_in_6_settings() -> None:
    assert ROWS == 58
    assert len(SETS) == 6
    assert set(CLEAN) == {0, 2, 4, 5}


def test_chunks_cover_the_records_once() -> None:
    parts = chunks(0, 2500, 1000)
    assert parts == [(0, 1000), (1000, 1000), (2000, 500)]
    assert sum(n for _, n in parts) == 2500


def test_a_band_is_the_largest_peak_or_the_floor() -> None:
    s1 = [line("1", 0.05), line("1", 0.09), line("1", 0.07)]
    assert band_of(s1) == (0.09, "S1 max")
    # every peak under the floor: the floor sets it, and says so
    assert band_of([line("1", 0.0004), line("1", 0.0)]) == (FLOOR, "floor")


def test_a_noiseless_band_no_longer_follows_the_rms() -> None:
    # the first run's 5 x rms rule, which failed S2: a large rms with a small
    # peak must NOT move the band any more
    assert band_of([line("1", 0.002, 5.0)]) == (0.002, "S1 max")


def test_a_failed_record_stops_a_stage() -> None:
    with pytest.raises(ValueError, match="failed"):
        band_of([line("1", 0.05), line("0", float("nan"))])
    with pytest.raises(ValueError, match="failed"):
        exits_of(0.1, [line("0", float("nan"))])
    with pytest.raises(ValueError, match="no S1"):
        band_of([])


def test_s2_counts_the_records_over_the_band() -> None:
    s2 = [line("1", p) for p in (0.05, 0.11, 0.1, 0.2)]
    assert exits_of(0.1, s2) == 2  # 0.11 and 0.2; 0.1 is not over
    assert S2_MAX_EXITS == 1


def test_the_report_statistics_match_known_values() -> None:
    from doppler.track.tests.characterization.ratesync_locktime import (
        report as rp,
    )

    # Clopper-Pearson 0 of 10 and 10 of 10 (the standard table values)
    lo, hi = rp.clopper_pearson(0, 10)
    assert lo == 0.0
    assert hi == pytest.approx(0.30850, abs=1e-4)
    lo, hi = rp.clopper_pearson(10, 10)
    assert lo == pytest.approx(0.69150, abs=1e-4)
    assert hi == 1.0
    # and 3 of 10: (0.0667, 0.6525)
    lo, hi = rp.clopper_pearson(3, 10)
    assert (lo, hi) == pytest.approx((0.06674, 0.65245), abs=1e-4)
    # Wilson 0 of 10: upper 0.2775
    assert rp.wilson(0, 10)[1] == pytest.approx(0.2775, abs=1e-3)
    # the 99.9% point of 1e4 draws sits at rank 9990 and its interval is
    # about ranks 9984 to 9996 (the review's own arithmetic)
    point, lo_r, hi_r = rp.quantile_ranks(10_000, 0.999)
    assert point == 9990
    assert 9982 <= lo_r <= 9986
    assert 9994 <= hi_r <= 9998
    # the median of 101 draws is rank 51
    assert rp.quantile_ranks(101, 0.5)[0] == 51


def test_a_draw_with_no_exit_settled_by_the_first_scored_output() -> None:
    from doppler.track.tests.characterization.ratesync_locktime import (
        report as rp,
    )

    assert rp.settle(-1) == 100
    assert rp.settle(0) == 1
    draws = [(k, 0, -1) for k in range(5)] + [(5, 0, 2500), (6, 0, -2)]
    s = rp.stats(draws)
    assert (s["settled"], s["censored"], s["unresolved"]) == (5, 1, 1)
    assert s["mean"] is None  # something is censored: no mean


def test_a_reuse_refuses_steady_lines_that_differ(tmp_path) -> None:
    src, raw = tmp_path / "src", tmp_path / "new"
    (src / "raw").mkdir(parents=True)
    raw.mkdir()
    (src / "raw" / "steady.csv").write_text("steady,a,1,0.1,0,1\n")
    (src / "raw" / "band_s1.csv").write_text("band,a,1,0,1,0.1,1\n")
    (src / "build.json").write_text('{"commit": "abc"}')
    rec: dict[str, object] = {}
    other = reuse_stage(src, raw, ["steady,a,1,0.2,0,1\n"], rec)
    assert other[2] == "the steady lines differ on a re-run"
    assert (raw / "band_s1.csv").read_bytes() == (
        src / "raw" / "band_s1.csv"
    ).read_bytes()
    assert rec["reused"]["steady_sha256"]  # type: ignore[index]
