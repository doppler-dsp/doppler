"""The design page's timing-loop table holds what `timing.csv` measured.

The page kept 14 slips after both locks when a new measurement put 21 in the
file: nothing compared the two.
"""

from __future__ import annotations

from pathlib import Path

import pytest

from doppler.tests._repo import repo_root

_PAGE = repo_root(__file__) / "docs/design/async-dsss-receiver.md"
_CSV = Path(__file__).parent / "validation/mpsk_receiver/data/timing.csv"
_COUNTS = ("slips", "slips_after", "slips_twice", "slips_locked")
_RMS = ("drift_rms", "jitter_rms")


def _measured(loop: str) -> list[str]:
    """The CSV's row for `loop`, as the page rounds it."""
    head: list[str] = []
    for line in _CSV.read_text(encoding="utf-8").splitlines():
        cells = line.split(",")
        if "slips_locked" in cells:
            head = cells
        elif head and cells[1] == loop:
            row = dict(zip(head, cells))
            return [row[c] for c in _COUNTS] + [
                f"{float(row[c]):.3f}" for c in _RMS
            ]
    raise AssertionError(f"{_CSV.name} has no slip row for {loop}")


@pytest.mark.parametrize(
    ("loop", "label"),
    [("both", "DTTL on both rails"), ("inphase", "**in-phase** (built)")],
)
def test_the_page_has_the_measured_slips(loop: str, label: str) -> None:
    text = _PAGE.read_text(encoding="utf-8")
    rows = [
        [cell.strip() for cell in line.strip().strip("|").split("|")]
        for line in text.splitlines()
        if line.strip().startswith(f"| {label} ")
    ]
    assert [r[1:] for r in rows] == [_measured(loop)]
