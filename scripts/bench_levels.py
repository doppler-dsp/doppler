#!/usr/bin/env python3
"""Which C benchmark rows answer at more than one level (`make bench-levels`).

The same binary on one machine can read a different floor per process: one
start's minimum for a row lands at one level, and a fresh start may land at
another. #3653 measured this: an interleaver row whose run-time-sized memcpy
call reads one of two levels, depending on the process. A release keeps the
minimum over K passes, so its published number depends on which levels those
passes happened to draw. This report finds the rows where that happens.

It runs every C bench binary of the current build ``N`` times (default 30),
each start a fresh process pinned to the fastest core class, as a release
pins (`bench_report.fastest_cpus`). For each row it takes each start's
minimum, sorts those, and splits them into clusters: a new cluster begins
wherever a value is more than ``GAP`` (5 percent) above the one before it. A
cluster of ``MIN_SIZE`` (2) or more starts is a level. A row with two or more
levels is flagged, and the table gives each level's range and start count.

Rows whose lowest start minimum is under 1 microsecond go in their own table.
At that scale a 5 percent gap is inside run-to-run noise: #3653's M3 runs read
fft n=256 at 0.27, 0.29 and 0.31 us, so a split there says less about the code.

Every run writes its raw per-start values to ``build/bench-runs/`` as JSON, so
the tables can be printed again (``--reprint``) without measuring again.

This is a report, not a gate: it exits 0 whenever it measured. It refuses
(exit 2, nothing measured) on a machine the release would refuse, and when
the build has no C benchmark binary.

Usage::

    make bench-levels                       # N=30, every C bench binary
    make bench-levels N=10 COMPONENTS="fir nco"
    python scripts/bench_levels.py --reprint build/bench-runs/levels-X.json
"""

from __future__ import annotations

import argparse
import datetime
import json
import os
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from bench_report import fastest_cpus, machine_not_ready

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
#: A gap above this fraction between neighbours separates two levels.
GAP = 0.05
#: The fewest starts a level must hold to count, so one start cannot flag.
MIN_SIZE = 2
#: Below this, a row's lowest minimum is in the noise band of the gap, so the
#: row is reported in its own table.
FAST_S = 1e-6


def _clusters(values, gap: float = GAP, min_size: int = MIN_SIZE):
    """The sorted values, split into clusters that are big enough to count.

    >>> _clusters([1.0, 1.0, 2.0])
    [[1.0, 1.0]]
    """
    vals = sorted(v for v in values if v > 0)
    if not vals:
        return []
    groups = [[vals[0]]]
    for prev, v in zip(vals, vals[1:]):
        if v > prev * (1 + gap):
            groups.append([v])
        else:
            groups[-1].append(v)
    return [g for g in groups if len(g) >= min_size]


def levels(values, gap: float = GAP, min_size: int = MIN_SIZE) -> list[int]:
    """Sizes of the clusters ``values`` split into, if big enough to count.

    Sorted, the values split wherever the next is more than ``gap`` above the
    previous. Only clusters of ``min_size`` or more count as levels, so a
    single outlier start is not a level and does not flag a row.

    >>> levels([1.0] * 10 + [1.2] * 10)
    [10, 10]
    >>> levels([1.0] * 29 + [1.5])  # one interrupted start
    [29]
    >>> levels([1.0] * 9 + [1.01] * 9)  # 1 percent apart: one level
    [18]
    >>> levels([1.0, 1.0, 2.0, 2.0])  # two starts each side: two levels
    [2, 2]
    >>> levels([])
    []
    """
    return [len(g) for g in _clusters(values, gap, min_size)]


def spans(values, gap: float = GAP, min_size: int = MIN_SIZE):
    """Each level as ``(lowest, highest, count)``, in seconds.

    >>> spans([1.0] * 10 + [1.2] * 10)
    [(1.0, 1.0, 10), (1.2, 1.2, 10)]
    """
    return [(g[0], g[-1], len(g)) for g in _clusters(values, gap, min_size)]


def flagged(rows: dict[str, list[float]]) -> dict[str, list[int]]:
    """Each row whose per-start minimums hold more than one level, with the
    sizes of those levels.

    >>> flagged({"a": [1.0] * 10, "b": [1.0] * 10 + [1.2] * 10})
    {'b': [10, 10]}
    """
    out = {}
    for name, values in rows.items():
        sizes = levels(values)
        if len(sizes) > 1:
            out[name] = sizes
    return out


def split_fast(hits: list[str], values: dict[str, list[float]]):
    """Separate flagged rows into ``(a microsecond or more, under one)``.

    A row is under a microsecond when its lowest start minimum is below
    `FAST_S`.

    >>> values = {"a": [2e-6, 3e-6, 3e-6], "b": [2e-7, 3e-7, 3e-7]}
    >>> split_fast(["a", "b"], values)
    (['a'], ['b'])
    """
    slow, fast = [], []
    for name in hits:
        lowest = min(v for v in values[name] if v > 0)
        (fast if lowest < FAST_S else slow).append(name)
    return slow, fast


def find_binaries(build: str, components=None) -> dict[str, Path]:
    """The built C bench binaries under ``build``, by component name.

    The build tree mirrors the source tree, so the binary sits wherever cmake
    put it. A recursive scan finds it wherever that is (jm's own fallback),
    skipping cmake's scratch tree and anything not executable.

    >>> find_binaries("/nonexistent")
    {}
    """
    found = {}
    root = Path(build)
    if not root.is_dir():
        return found
    for p in sorted(root.rglob("bench_*_core")):
        if not p.is_file() or "CMakeFiles" in p.parts:
            continue
        if not os.access(p, os.X_OK):
            continue
        comp = p.name[len("bench_") : -len("_core")]
        if components and comp not in components:
            continue
        found.setdefault(comp, p)
    return found


def run_start(binary: Path, comp: str, cpus) -> dict[str, float] | None:
    """One fresh process of ``binary``; its per-row minimum in seconds.

    The binary writes ``bench_<comp>_core.json`` into its working directory,
    so each start runs in a new temporary one. Returns None when the process
    exits non-zero or writes no JSON: that start is dropped, not counted.
    """
    with tempfile.TemporaryDirectory() as tmp:
        r = subprocess.run(
            [str(binary.resolve())],
            cwd=tmp,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
            preexec_fn=(lambda: os.sched_setaffinity(0, cpus))
            if cpus
            else None,
        )
        out = Path(tmp) / f"bench_{comp}_core.json"
        if r.returncode != 0 or not out.exists():
            return None
        data = json.loads(out.read_text(encoding="utf-8"))
    return {
        b["name"]: b["stats"]["min"]
        for b in data.get("benchmarks", [])
        if isinstance(b.get("stats", {}).get("min"), (int, float))
    }


def _row_line(name: str, values: list[float]) -> str:
    """One table row: the row, its level count, and each level's range in
    microseconds with its start count."""
    found = spans(values)
    # Three significant figures, trailing zeros kept: a level at 0.021 us and
    # one at 0.024 us must not both read 0.02.
    parts = [f"{lo * 1e6:#.3g}-{hi * 1e6:#.3g} x{n}" for lo, hi, n in found]
    return f"{name:<56} {len(found):>6}  " + " | ".join(parts)


def render(values: dict[str, list[float]], starts: int) -> str:
    """The two tables and the summary line, as the report prints them."""
    hits = sorted(flagged(values))
    slow, fast = split_fast(hits, values)
    header = f"{'row':<56} {'levels':>6}  level: range (us) x starts"
    out = [f"Flagged rows at a microsecond or more ({len(slow)}):", header]
    out += [_row_line(n, values[n]) for n in slow]
    out += [
        "",
        f"Flagged rows under a microsecond ({len(fast)}); a 5 percent gap "
        "is inside run-to-run noise here, so read these as a weaker signal:",
        header,
    ]
    out += [_row_line(n, values[n]) for n in fast]
    out.append(
        f"\n{len(hits)} of {len(values)} rows flagged across {starts} starts "
        f"(gap > {GAP:.0%}, levels of >= {MIN_SIZE})"
    )
    return "\n".join(out)


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument(
        "--starts",
        "-n",
        type=int,
        default=30,
        help="fresh process starts per binary (default 30)",
    )
    ap.add_argument(
        "--build",
        default=os.path.join(REPO, "build"),
        help="the build tree whose C bench binaries are run",
    )
    ap.add_argument(
        "--out",
        default=None,
        help="raw-values JSON (default build/bench-runs/levels-<UTC>.json)",
    )
    ap.add_argument(
        "--reprint",
        metavar="JSON",
        help="print the tables from a raw-values JSON; measures nothing",
    )
    ap.add_argument(
        "components",
        nargs="*",
        help="component names to run (default: every C bench binary)",
    )
    a = ap.parse_args(argv)

    if a.reprint:
        raw = json.loads(Path(a.reprint).read_text(encoding="utf-8"))
        print(render(raw["values"], raw["starts"]))
        return 0

    problems = machine_not_ready()
    if problems:
        print("bench-levels: this machine is not ready to measure:")
        for p in problems:
            print(f"  - {p}")
        return 2
    binaries = find_binaries(a.build, a.components or None)
    if not binaries:
        print(f"bench-levels: no C bench binary under {a.build}")
        return 2

    cpus = fastest_cpus()
    print(
        f"bench-levels: {len(binaries)} binaries x {a.starts} starts on cpus "
        f"{cpus if cpus else 'unpinned'}",
        flush=True,
    )
    values: dict[str, list[float]] = {}
    failed: dict[str, int] = {}
    for comp, binary in binaries.items():
        print(f"  {comp}", flush=True)
        for _ in range(a.starts):
            mins = run_start(binary, comp, cpus)
            if mins is None:
                failed[comp] = failed.get(comp, 0) + 1
                continue
            for name, m in mins.items():
                values.setdefault(f"{comp}::{name}", []).append(m)
    if failed:
        print(
            "bench-levels: starts dropped (non-zero exit or no JSON): "
            + ", ".join(f"{c} x{n}" for c, n in sorted(failed.items()))
        )

    # The raw values are written before anything is printed, so a run that
    # takes hours is never run again for a change to how it is printed.
    stamp = datetime.datetime.now(datetime.timezone.utc).strftime(
        "%Y%m%dT%H%M%SZ"
    )
    out = a.out or os.path.join(
        REPO, "build", "bench-runs", f"levels-{stamp}.json"
    )
    os.makedirs(os.path.dirname(out), exist_ok=True)
    with open(out, "w", encoding="utf-8") as fh:
        json.dump(
            {
                "starts": a.starts,
                "cpus": cpus,
                "binaries": sorted(binaries),
                "failed": failed,
                "values": values,
            },
            fh,
            indent=1,
        )
        fh.write("\n")
    print(f"raw values: {out}\n")
    print(render(values, a.starts))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
