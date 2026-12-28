"""The pool-wait table counts what its lines say, and refuses a bad set.

``scripts/pool_wait_table.py`` writes a table of the guide from files that
are not committed, so nothing can compare the two later. What is held here is
the counting, on lines whose answer is known, and each refusal, on the fault
it is for.
"""

from __future__ import annotations

import re
import sys
from typing import TYPE_CHECKING, Any

import pytest

from doppler.tests._repo import repo_root

ROOT = repo_root(__file__)
sys.path.insert(0, str(ROOT / "scripts"))
import pool_wait_table as table  # noqa: E402

if TYPE_CHECKING:
    from pathlib import Path

HEAD = (
    "# count floor_db=4 span_hz=1500 apart_chips=1.5 latitude_deg=35 "
    "length_s=30 days=100 receivers=10"
)
COLUMNS = "fc_ghz,moment,norad_id,what,esn0_db,up_s,locked_after_s"
#: Four counted, at 4.2, 4.2, 4.7 and 9 dB. The first is never held, the last
#: is up for 3 s only, and a fifth satellite is not counted.
LINES = [
    "2.2,1,11,counted,4.20,29.98,nan",
    "2.2,1,12,counted,4.20,29.98,3.000",
    "2.2,2,13,counted,4.70,29.98,0.500",
    "2.2,2,14,counted,9.00,3.00,0.600",
    "2.2,2,15,close,9.00,29.98,nan",
]


def part(
    path: Path,
    lines: list[str],
    moments: str = "1 to 2",
    commit: str = "123456789",
    fc: str = "2.2",
) -> Path:
    """One file of a count."""
    text = [f"# commit {commit}", HEAD, COLUMNS]
    text += [f"{fc}{line[3:]}" for line in lines]
    text += [f"# moments {moments}"] if moments else []
    path.write_text("\n".join(text) + "\n", encoding="utf-8")
    return path


def both(tmp_path: Path, lines: list[str]) -> list[Path]:
    """A count at both carriers, the same at each."""
    return [part(tmp_path / fc, lines, fc=fc) for fc in table.CARRIERS]


def test_the_table_counts_its_lines(tmp_path: Path) -> None:
    """Every cell is the lines' own count, over those up long enough."""
    out: Any = table.render(table.read(both(tmp_path, LINES)))
    rows = {}
    for line in out.splitlines():
        if line.startswith("| "):
            name, *cells = (c.strip() for c in line.strip("|").split("|"))
            rows[name] = [c.split("), ")[-1] for c in cells]
    assert rows["4 to 4.5 dB"] == ["0 of 4", "2 of 4", "2 of 4"]
    assert rows["4.5 to 5 dB"] == ["2 of 2", "2 of 2", "2 of 2"]
    assert rows["5 dB and up"] == ["2 of 2", "—", "—"]
    assert rows["all"] == ["4 of 8", "4 of 6", "4 of 6"]
    assert "2 moments drawn" in out
    assert "10 satellites, one counted at each carrier" in out
    assert "2 of 2 were not held within 20 s" in out
    assert "2 within 1.5 chips of another" in out
    assert "`123456789`" in out


def test_the_interval_is_by_moment() -> None:
    """Ten moments, half with all held and half with none, are ten trials
    however many satellites each has. Held or not at random inside each
    moment, they are as many trials as satellites."""
    alike = [
        (str(m), str(s), m % 2 == 0) for m in range(10) for s in range(20)
    ]
    mixed = [
        (str(m), str(s), s % 2 == 0) for m in range(10) for s in range(20)
    ]
    ten = table.det_rate_interval(4.5, 9, 0.95)
    each = table.det_rate_interval(100, 200, 0.95)
    assert table.interval(alike) == pytest.approx((ten.lo, ten.hi))
    assert table.interval(mixed) == pytest.approx((each.lo, each.hi))
    # all held at two carriers: every satellite once
    twice = [("1", str(s), True) for s in range(20)] * 2
    once = table.det_rate_interval(20, 20, 0.95)
    assert table.interval(twice) == pytest.approx((once.lo, once.hi))


@pytest.mark.parametrize(
    ("share", "says"),
    [
        (1, "100"),
        (3174 / 3175, "99.97"),
        (0.999999, "99.99"),
        (0.9676, "96.8"),
        (0, "0.0"),
    ],
)
def test_only_all_of_them_is_100(share: float, says: str) -> None:
    """A share under one is never printed as 100."""
    assert table.percent(share) == says


@pytest.mark.parametrize(
    ("parts", "says"),
    [
        ([], "no count"),
        ([{"moments": ""}], "not a finished count"),
        ([{"commit": "123456789-dirty"}], "edits"),
        ([{}, {}], "twice"),
        ([{"moments": "2 to 3"}], "missing"),
        ([{}, {"moments": "3 to 4", "commit": "abc"}], "more than one"),
        ([{}], "same moments"),
        ([{}, {"fc": "2.8"}, {"moments": "3 to 4"}], "same moments"),
    ],
)
def test_a_bad_set_is_refused(
    tmp_path: Path, parts: list[dict[str, str]], says: str
) -> None:
    """Unfinished, edited, repeated, gapped and mixed counts are refused."""
    files = [part(tmp_path / str(i), LINES, **p) for i, p in enumerate(parts)]
    with pytest.raises(SystemExit, match=says):
        table.read(files)


def test_the_nightly_check_allows_what_the_guide_says() -> None:
    """``make pool-wait-check`` takes its share of late satellites from the
    guide's table: what the low end of the interval for all of them, within a
    second, leaves. A new count changes both or this is red."""
    guide = table.PAGE.read_text(encoding="utf-8")
    low = re.search(r"^\| all +\| [\d.]+% \(([\d.]+) to ", guide, re.M)
    check = (
        ROOT / "native" / "validation" / "async_dsss_pool_scene.c"
    ).read_text(encoding="utf-8")
    late = re.search(r"^#define PS_BUSY_LATE ([\d.]+)$", check, re.M)
    assert low
    assert late
    assert float(late[1]) == pytest.approx(1 - float(low[1]) / 100)
