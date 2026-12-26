#!/usr/bin/env python3
"""How often each bench-ab rule is wrong, replayed on recorded A/A runs.

``make bench-ab``'s sequential verdict needs the least passes AND the medians
to agree (`bench_ab.verdict`, doppler#4158). This is what chose it. It reads
the ``JSON=`` files of runs that compared a commit with ITSELF, where every
SLOWER is false, and scales one side by 1.03 and by 1.05 for a slowdown that
is really there. Each row is read both ways round, since identical code has
no A and B.

The rules, each asked "is B slower?":

- ``least``: the least passes, against the band and the 1% floor;
- ``median``: B's median over A's by more than 1%;
- ``both``: the two above agree, the rule bench-ab uses;
- ``rank``: a one-sided Mann-Whitney test at 5%, and the median by over 1%.

``open`` is no rule: it is how often bench-ab reads the row UNSETTLED.

``twice`` counts a row only when two files of the same commit both say it, as
``CONFIRM=`` does; the files are taken in pairs, in the order given.

    make bench-ab A=<ref> B=<ref> K=5 JSON=aa1.json     # one commit, twice
    make bench-ab A=<ref> B=<ref> K=5 JSON=aa2.json
    make bench-ab-replay RUNS="aa1.json aa2.json"
"""

from __future__ import annotations

import argparse
import functools
import json
import math
import statistics
from pathlib import Path

import bench_ab

SHIFTS = (1.0, 1.03, 1.05)


@functools.cache
def _ways(n: int, m: int, u: int) -> int:
    """Orders of n and m passes in which exactly u pairs have B above A."""
    if u < 0:
        return 0
    if n == 0 or m == 0:
        return int(u == 0)
    return _ways(n - 1, m, u - m) + _ways(n, m - 1, u)


def rank_p(a: list, b: list) -> float:
    """The chance of B ranking this high over A if the two were the same.

    One-sided Mann-Whitney, exact; a tied pair counts as half, rounded down.

    >>> round(rank_p([1, 2, 3, 4, 5], [6, 7, 8, 9, 10]) * 252, 6)
    1.0
    >>> rank_p([6, 7], [1, 2])
    1.0
    """
    u = math.floor(sum((y > x) + 0.5 * (y == x) for x in a for y in b))
    n, m = len(a), len(b)
    over = sum(_ways(n, m, k) for k in range(u, n * m + 1))
    return over / math.comb(n + m, n)


def _median(a: list, b: list) -> bool:
    return statistics.median(b) > (1 + bench_ab.FLOOR) * statistics.median(a)


RULES = {
    "least": lambda a, b: min(b) - min(a) > bench_ab.verdict(a, b)["tol"],
    "median": _median,
    "both": lambda a, b: bench_ab.verdict(a, b)["verdict"] == "SLOWER",
    "rank": lambda a, b: _median(a, b) and rank_p(a, b) <= 0.05,
    "open": lambda a, b: (
        bench_ab.verdict(a, b)["verdict"] == bench_ab.UNSETTLED
    ),
}


def load(path: Path) -> tuple:
    """(commit, {row: (passes_a, passes_b)}) of one sequential A/A run."""
    d = json.loads(path.read_text(encoding="utf-8"))
    if d["a"] != d["b"]:
        raise SystemExit(f"{path}: {d['a']} against {d['b']} is not an A/A")
    if d.get("mode") not in (None, "sequential"):
        raise SystemExit(f"{path}: a {d['mode']} run has its own verdict")
    return d["a"], {
        r: (v["passes_a"], v["passes_b"])
        for r, v in d["rows"].items()
        if v.get("passes_a") and v.get("passes_b")
    }


def said(rule, rows: dict, shift: float) -> set:
    """The (row, way round) pairs `rule` calls slower at `shift`.

    >>> rows = {"r": ([1.0] * 5, [1.0] * 5)}
    >>> [len(said(RULES["both"], rows, s)) for s in SHIFTS]
    [0, 2, 2]
    """
    return {
        (r, way)
        for r, sides in rows.items()
        for way in (0, 1)
        if rule(sides[way], [t * shift for t in sides[1 - way]])
    }


def table(runs: list) -> str:
    """Rates in percent: once over every run, twice over the pairs."""
    pairs = [
        (one[1], two[1])
        for one, two in zip(runs[::2], runs[1::2])
        if one[0] == two[0]
    ]
    once = 2 * sum(len(rows) for _, rows in runs)
    both = 2 * sum(len(one.keys() & two.keys()) for one, two in pairs)
    head = [f"{100 * (s - 1):.0f}%" for s in SHIFTS]
    out = [
        f"{len(runs)} run(s), {once} readings; {len(pairs)} pair(s), {both}",
        f"{'':8}"
        + "".join(f"{'once ' + h:>11}" for h in head)
        # without a pair there is nothing to print under "twice"
        + "".join(f"{'twice ' + h:>11}" for h in head if both),
    ]
    for name, rule in RULES.items():
        line = f"{name:8}"
        for s in SHIFTS:
            n = sum(len(said(rule, rows, s)) for _, rows in runs)
            line += f"{100 * n / once:10.2f}%"
        for s in SHIFTS if both else ():
            n = sum(len(said(rule, x, s) & said(rule, y, s)) for x, y in pairs)
            line += f"{100 * n / both:10.2f}%"
        out.append(line)
    return "\n".join(out)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("runs", nargs="+", type=Path, help="JSON= of A/A runs")
    print(table([load(p) for p in ap.parse_args().runs]))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
