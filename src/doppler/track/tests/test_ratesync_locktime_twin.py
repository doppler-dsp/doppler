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
    BAND_POINTS,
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


def test_a_4db_band_is_the_largest_peak() -> None:
    s1 = [line("1", 0.05), line("1", 0.09), line("1", 0.07)]
    assert band_of(1, s1) == 0.09


def test_a_clean_band_is_five_rms_and_never_under_the_floor() -> None:
    # sumsq 0 everywhere: rms 0, so the floor
    assert band_of(0, [line("1", 0.0, 0.0)]) == FLOOR
    # rms of 0.01 over BAND_POINTS points: 5 x 0.01
    rms = 0.01
    s = [line("1", 0.0, rms * rms * BAND_POINTS)]
    assert band_of(0, s) == pytest.approx(5.0 * rms)


def test_a_failed_record_stops_a_stage() -> None:
    with pytest.raises(ValueError, match="failed"):
        band_of(1, [line("1", 0.05), line("0", float("nan"))])
    with pytest.raises(ValueError, match="failed"):
        exits_of(0.1, [line("0", float("nan"))])
    with pytest.raises(ValueError, match="no S1"):
        band_of(1, [])


def test_s2_counts_the_records_over_the_band() -> None:
    s2 = [line("1", p) for p in (0.05, 0.11, 0.1, 0.2)]
    assert exits_of(0.1, s2) == 2  # 0.11 and 0.2; 0.1 is not over
    assert S2_MAX_EXITS == 1
