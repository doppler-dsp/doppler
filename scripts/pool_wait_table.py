#!/usr/bin/env python3
"""The guide's table of how long a pool takes to hold a satellite.

``make pool-wait-count`` plays drawn moments of the Starlink scene and writes
one line a satellite to ``build/pool-wait/``
(``validate_async_dsss_pool_scene --count``). This reads every file there, or
the ones named, and prints the table; ``--write`` puts it in
``docs/guide/dsss-receivers.md`` between its markers. The lines are not
committed: the draws are seeds, so the command makes them again.

A count may be split over machines: give each its own range of moments and
bring the files together. They are refused when they are not of one commit and
one setting, when a tree had edits, when a moment is missing or there twice, or
when the carriers were not given the same moments.

    python scripts/pool_wait_table.py [FILE ...]          # print it
    python scripts/pool_wait_table.py --write [FILE ...]  # and write the guide
"""

from __future__ import annotations

import argparse
import csv
import sys
from collections import Counter
from pathlib import Path
from typing import NamedTuple

from doppler.detection import det_rate_interval

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "docs" / "design"))
import _record_blocks as blocks  # noqa: E402

PAGE = ROOT / "docs" / "guide" / "dsss-receivers.md"
PARTS = ROOT / "build" / "pool-wait"

#: The table's columns, seconds after a satellite is up, and the inner edges of
#: its rows, dB. Both are choices. The lowest edge is not: it is the link's
#: floor, which the count prints.
WITHIN_S = (1, 5, 20)
EDGES_DB = (4.5, 5.0)

#: The carriers `make pool-wait-count` plays every moment at.
CARRIERS = ("2.2", "2.8")

#: Why a satellite is not in the table, by the count's word for it.
LEFT_OUT = {
    "outside": "past the {span_hz} Hz the search covers",
    "close": "within {apart_chips} chips of another in code phase",
    "waited": "waiting while every receiver was on another",
    "below": "under the link's floor",
}


class Count(NamedTuple):
    """Every satellite of a count, how many moments were drawn, what it was
    run with, and the last commit that changed the library."""

    rows: list[dict[str, str]]
    moments: int
    settings: dict[str, str]
    commit: str


def read(paths: list[Path]) -> Count:
    """The files as one count, refused when they are not one."""
    rows: list[dict[str, str]] = []
    heads = set()
    drawn: dict[str, Counter[int]] = {}
    if not paths:
        raise SystemExit("no count to read: run `make pool-wait-count`")
    for path in paths:
        lines = path.read_text(encoding="utf-8").splitlines()
        if (
            len(lines) < 5
            or not lines[0].startswith("# commit ")
            or not lines[1].startswith("# count ")
            or not lines[-1].startswith("# moments ")
        ):
            raise SystemExit(f"{path.name}: not a finished count")
        heads.add((lines[0], lines[1]))
        part = list(csv.DictReader(lines[2:-1]))
        rows += part
        first, last = (int(w) for w in lines[-1].split()[2::2])
        drawn.setdefault(part[0]["fc_ghz"], Counter()).update(
            range(first, last + 1)
        )
    if len(heads) != 1:
        raise SystemExit("the files are of more than one commit or setting")
    commit, head = heads.pop()
    if commit.endswith("-dirty"):
        raise SystemExit("a count from a tree with edits is refused")
    for fc, of in drawn.items():
        if max(of.values()) > 1:
            raise SystemExit(f"{fc} GHz: a moment is there twice")
        if len(of) != max(of):
            raise SystemExit(f"{fc} GHz: moments are missing from 1 on")
    if (
        set(drawn) != set(CARRIERS)
        or len({len(m) for m in drawn.values()}) > 1
    ):
        raise SystemExit("the carriers were not given the same moments")
    settings = dict(w.split("=") for w in head.split()[2:])
    return Count(rows, len(drawn[CARRIERS[0]]), settings, commit.split()[-1])


def interval(of: list[tuple[str, str, bool]]) -> tuple[float, float]:
    """The 95% interval on the share held, by drawn moment.

    A moment is drawn once and played at every carrier, and its satellites
    are in one sky, so they are not independent trials. The count is made
    smaller by what that costs: the variance of the share from one moment to
    the next, over what independent satellites would have. With all or none
    held there is no variance to see, and each satellite counts once, not
    once a carrier.

    Parameters
    ----------
    of : list of tuple
        Moment, satellite, and whether it was held in time.

    Returns
    -------
    tuple of float
        The lower and upper limits.
    """
    n, k = len(of), sum(held for *_, held in of)
    p = k / n
    if 0 < k < n:
        off: Counter[str] = Counter()
        for moment, _, held in of:
            off[moment] += held - p
        m = len(off)
        seen = sum(v * v for v in off.values()) * m / max(m - 1, 1)
        fewer = max(1.0, seen / (n * p * (1 - p)))
    else:
        fewer = n / len({one[:2] for one in of})
    r = det_rate_interval(k / fewer, n / fewer, 0.95)
    return r.lo, r.hi


def percent(share: float) -> str:
    """One decimal, and 100 only for all of them."""
    if share == 1:
        return "100"
    text = f"{100 * share:.1f}"
    if text == "100.0":
        text = f"{100 * share:.2f}"
    return "99.99" if text == "100.00" else text


def in_time(row: dict[str, str], within_s: float) -> bool:
    """Whether a satellite was held; never held is nan, not <= anything."""
    return float(row["locked_after_s"]) <= within_s


def cell(rows: list[dict[str, str]], within_s: float) -> str:
    """The share held in time, of those up that long, and its interval."""
    of = [
        (r["moment"], r["norad_id"], in_time(r, within_s))
        for r in rows
        if float(r["up_s"]) >= within_s
    ]
    if not of:
        return "—"
    k = sum(held for *_, held in of)
    lo, hi = interval(of)
    return (
        f"{percent(k / len(of))}% ({percent(lo)} to {percent(hi)}), "
        f"{k} of {len(of)}"
    )


def render(count: Count) -> str:
    """The table, and the line that says what is in it."""
    floor = float(count.settings["floor_db"])
    edges = [floor, *EDGES_DB, float("inf")]
    held = [r for r in count.rows if r["what"] == "counted"]
    body = []
    for lo, hi in [*zip(edges, edges[1:]), (floor, float("inf"))]:
        of = [r for r in held if lo <= float(r["esn0_db"]) < hi]
        name = (
            "all"
            if (lo, hi) == (floor, float("inf"))
            else f"{lo:g} dB and up"
            if hi == float("inf")
            else f"{lo:g} to {hi:g} dB"
        )
        body.append([name, *(cell(of, t) for t in WITHIN_S)])
    head = ["Es/N0", *(f"held within {t} s" for t in WITHIN_S)]
    why = Counter(r["what"] for r in count.rows)
    out = "; ".join(
        f"{why[k]} {text.format(**count.settings)}"
        for k, text in LEFT_OUT.items()
        if why[k]
    )
    last = WITHIN_S[-1]
    close = [
        r
        for r in count.rows
        if r["what"] == "close" and float(r["up_s"]) >= last
    ]
    late = sum(not in_time(r, last) for r in close)
    return (
        blocks.table(head, body)
        + f"\n\n{count.moments} moments drawn over {count.settings['days']} "
        f"days, each played {count.settings['length_s']} s at "
        f"{' and '.join(CARRIERS)} GHz from a pool that holds nothing: "
        f"{len(count.rows)} satellites, one counted at each carrier. A column "
        f"has only those up that long. Left out: {out}. Of those left "
        f"out as close and up {last} s, {late} of {len(close)} were not "
        f"held within "
        f"{last} s. In brackets, the 95% interval, by moment. "
        "`make pool-wait-count`, the library as of "
        f"`{count.commit}`."
    )


def main(argv: list[str] | None = None) -> int:
    """Print the table, and with ``--write`` put it in the guide."""
    ap = argparse.ArgumentParser(description=(__doc__ or "").splitlines()[0])
    ap.add_argument("--write", action="store_true")
    ap.add_argument("files", nargs="*", type=Path)
    a = ap.parse_args(argv)
    count = read(a.files or sorted(PARTS.glob("*.csv")))
    return blocks.main(
        PAGE,
        "pool-wait",
        "pool-wait",
        "scripts/pool_wait_table.py",
        lambda: {"held": render(count)},
        __doc__ or "",
        ["--write"] if a.write else [],
    )


if __name__ == "__main__":
    raise SystemExit(main())
