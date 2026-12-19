#!/usr/bin/env python3
"""What Python's ThreadPoolExecutor costs, in the dp_parallel rod's terms.

The comparison half of ``native/validation/dp_parallel_rod.c``, for a reader
choosing between a doppler object's own threads and an executor of their own
(docs/design/dp-parallel.md). It hands ``n`` items of work to an executor
whose threads are already started, waits for all of them, and reports each
cell under the same keys and by the same break-even rule as the C rod: the
smallest work per share that beats the serial loop by 1.2x and from which no
larger share loses to it.

Two shapes, each using ``threads`` threads in all:

``all_submitted``
    every item is submitted, and the calling thread only waits;
``caller_runs_one``
    one item runs on the calling thread and the rest are submitted to
    ``threads - 1`` workers. `dp_pool_run` counts its caller the same way,
    but there the caller takes items until none are left. Here it takes one,
    so the shape is measured only with one item a thread: with more, the
    workers would hold the rest while the caller waited.

The work is one ``hashlib.sha256`` over a buffer sized to the requested time,
because that call releases the GIL for a buffer of 2048 bytes or more, as a
doppler call does. An item too small for such a buffer would hold the GIL and
measure something else, so it is refused. Work 0 is a function that returns:
the handoff alone.

Arrival is back to back, or after an idle gap slept outside the timed region.
Nothing here spins. Standard library only, and no hostname is written.

Usage::

    python scripts/pool_rod_python.py                # a table
    python scripts/pool_rod_python.py --emit         # JSON on stdout
    python scripts/pool_rod_python.py --check        # a second, few runs
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import platform
import statistics
import sys
import time
from concurrent.futures import ThreadPoolExecutor, wait
from typing import Callable

#: hashlib holds the GIL for a buffer shorter than this.
GIL_MIN_BYTES = 2048
#: The break-even rule, the C rod's: a share must gain this much, and no
#: larger share may fall below break-even itself.
GAIN = 1.2
#: A cell whose p99 exceeds this many medians is flagged, as in the C rod.
UNSTABLE = 5.0
SHAPES = ("all_submitted", "caller_runs_one")


def noop() -> bytes:
    """The empty item: what is left is the handoff."""
    return b""


def hash_rate(seconds: float = 0.05) -> float:
    """Bytes of sha256 per microsecond on this thread.

    The least time of many, over a buffer long enough that the call's fixed
    cost does not count.
    """
    buf = bytes(1 << 18)
    best = float("inf")
    end = time.perf_counter() + seconds
    while time.perf_counter() < end:
        t0 = time.perf_counter_ns()
        hashlib.sha256(buf).digest()
        best = min(best, (time.perf_counter_ns() - t0) / 1e3)
    return len(buf) / best


def buffer_bytes(work_us: float, rate: float) -> int:
    """The buffer length that hashes for `work_us` at `rate` bytes a us.

    Refuses a length whose hash would keep the GIL: such an item cannot run
    beside another, so its cell would not be about threads.

    Examples
    --------
    >>> buffer_bytes(10, 1000.0)
    10000
    >>> buffer_bytes(1, 1000.0)
    Traceback (most recent call last):
        ...
    ValueError: 1 us is 1000 bytes here; hashlib keeps the GIL below 2048
    """
    n = round(work_us * rate)
    if n < GIL_MIN_BYTES:
        raise ValueError(
            f"{work_us:g} us is {n} bytes here; hashlib keeps the GIL "
            f"below {GIL_MIN_BYTES}"
        )
    return n


def share_us(work_us: float, n: int, threads: int) -> float:
    """The work one thread gets when `n` items are split over `threads`.

    Examples
    --------
    >>> share_us(10, 4, 4), share_us(10, 5, 4)
    (10, 20)
    """
    return work_us * ((n + threads - 1) // threads)


def break_even(cells: list[dict], shape: str, threads: int, gap: int) -> dict:
    """The C rod's rule over the cells of one shape, thread count and gap.

    Cells with fewer items than threads are left out, and a share measured
    in several cells is judged by its worst.

    Returns
    -------
    dict
        ``share_us`` is None where no share in the grid qualifies.

    Examples
    --------
    >>> def cell(work, speedup):
    ...     return {
    ...         "primitive": "p",
    ...         "threads": 2,
    ...         "n": 2,
    ...         "gap_us": 0,
    ...         "work_us": work,
    ...         "speedup": speedup,
    ...     }
    >>> grid = [cell(10, 0.5), cell(30, 1.3), cell(100, 1.8)]
    >>> break_even(grid, "p", 2, 0)["share_us"]
    30

    A larger share that loses to the serial loop moves the answer past it:

    >>> grid = [cell(10, 1.3), cell(30, 0.9), cell(100, 1.8)]
    >>> break_even(grid, "p", 2, 0)["share_us"]
    100
    """
    worst: dict[float, float] = {}
    for c in cells:
        if (c["primitive"], c["threads"], c["gap_us"]) != (
            shape,
            threads,
            gap,
        ) or c["n"] < threads:
            continue
        s = share_us(c["work_us"], c["n"], threads)
        worst[s] = min(worst.get(s, float("inf")), c["speedup"])
    out = {
        "primitive": shape,
        "threads": threads,
        "gap_us": gap,
        "share_us": None,
        "speedup_at": None,
        "below_share_us": None,
        "speedup_below": None,
    }
    shares = sorted(worst)
    for k, s in enumerate(shares):
        if worst[s] >= GAIN and all(worst[b] >= 1.0 for b in shares[k + 1 :]):
            out["share_us"], out["speedup_at"] = s, worst[s]
            if k:
                below = shares[k - 1]
                out["below_share_us"] = below
                out["speedup_below"] = worst[below]
            break
    return out


def run_serial(
    _ex: ThreadPoolExecutor | None, n: int, fn: Callable[[], bytes]
) -> list[bytes]:
    """The loop every speedup is against."""
    return [fn() for _ in range(n)]


def run_all_submitted(
    ex: ThreadPoolExecutor, n: int, fn: Callable[[], bytes]
) -> list[bytes]:
    """Every item submitted; the caller waits."""
    futs = [ex.submit(fn) for _ in range(n)]
    wait(futs)
    return [f.result() for f in futs]


def run_caller_runs_one(
    ex: ThreadPoolExecutor, n: int, fn: Callable[[], bytes]
) -> list[bytes]:
    """All but one item submitted; the caller runs the last one."""
    futs = [ex.submit(fn) for _ in range(n - 1)]
    own = fn()
    wait(futs)
    return [f.result() for f in futs] + [own]


def measure(
    runner: Callable[..., list[bytes]],
    ex: ThreadPoolExecutor | None,
    n: int,
    fn: Callable[[], bytes],
    gap_us: int,
    runs: tuple[int, int, float],
) -> dict:
    """Time one cell: at least ``runs[0]`` runs, then up to ``runs[1]``
    while less than ``runs[2]`` seconds have gone into timed runs.

    Every run's results are checked after its clock stops, so an item that
    was dropped or went wrong raises instead of looking fast.
    """
    least, most, budget_s = runs
    want = [fn()] * n
    runner(ex, n, fn)  # not timed: the first run warms the cell
    took: list[float] = []
    while len(took) < least or (
        len(took) < most and sum(took) < budget_s * 1e6
    ):
        if gap_us:
            time.sleep(gap_us / 1e6)
        t0 = time.perf_counter_ns()
        got = runner(ex, n, fn)
        took.append((time.perf_counter_ns() - t0) / 1e3)
        if got != want:
            raise RuntimeError("a run did not return every item's result")
    took.sort()
    median = statistics.median(took)
    p99 = took[min(len(took) - 1, int(0.99 * len(took)))]
    return {
        "runs": len(took),
        "least_us": round(took[0], 3),
        "median_us": round(median, 3),
        "p99_us": round(p99, 3),
        "unstable": p99 > UNSTABLE * median,
    }


def started(workers: int) -> ThreadPoolExecutor:
    """An executor whose every thread exists: it starts them on demand, and
    a run must not pay for that."""
    ex = ThreadPoolExecutor(max_workers=workers)
    wait([ex.submit(time.sleep, 0.005) for _ in range(workers)])
    return ex


def grid(mode: str, cores: int) -> dict:
    """The cells a mode measures. Every thread count is at least 2."""
    if mode == "check":
        return {
            "threads": [2],
            "work_us": [0, 100],
            "gap_us": [0],
            "runs": (5, 5, 0.0),
        }
    return {
        "threads": sorted({t for t in (2, 4, 8, cores) if 2 <= t <= cores})
        or [2],
        "work_us": [0, 10, 30, 100, 300, 1000],
        "gap_us": [0, 1000],
        "runs": (40, 400, 0.05),
    }


def rod(mode: str) -> dict:
    """Measure the grid of `mode` and return the document `--emit` prints."""
    cores = os.cpu_count() or 1
    g = grid(mode, cores)
    rate = hash_rate()
    bodies: dict[float, Callable[[], bytes]] = {}
    skipped = []
    for w in g["work_us"]:
        if w == 0:
            bodies[w] = noop
            continue
        try:
            buf = bytes(buffer_bytes(w, rate))
        except ValueError:
            skipped.append(w)  # named in the document, never dropped
            continue
        bodies[w] = lambda b=buf: hashlib.sha256(b).digest()
    cells: list[dict] = []
    serial: dict[tuple, float] = {}

    def cell(name, runner, ex, t, n, w, gap):
        r = measure(runner, ex, n, bodies[w], gap, g["runs"])
        if name == "serial":
            serial[n, w, gap] = r["median_us"]
        r["speedup"] = round(serial[n, w, gap] / r["median_us"], 4)
        r["overhead_us"] = round(r["median_us"] - share_us(w, n, t), 3)
        head = {
            "primitive": name,
            "threads": t,
            "n": n,
            "work_us": w,
            "gap_us": gap,
        }
        cells.append({**head, **r})

    for t in g["threads"]:
        with started(t) as every, started(t - 1) as others:
            for gap in g["gap_us"]:
                for n in (t, 4 * t):
                    for w in bodies:
                        if (n, w, gap) not in serial:
                            cell("serial", run_serial, None, 1, n, w, gap)
                        cell(
                            "all_submitted",
                            run_all_submitted,
                            every,
                            t,
                            n,
                            w,
                            gap,
                        )
                        if n == t:
                            cell(
                                "caller_runs_one",
                                run_caller_runs_one,
                                others,
                                t,
                                n,
                                w,
                                gap,
                            )
    return {
        "schema": 1,
        "host": {
            "machine": platform.machine(),
            "logical_cores": cores,
            "python": platform.python_version(),
            "hash_bytes_per_us": round(rate, 1),
        },
        "mode": mode,
        "skipped_work_us": skipped,
        "cells": cells,
        "break_even": [
            break_even(cells, s, t, gap)
            for s in SHAPES
            for t in g["threads"]
            for gap in g["gap_us"]
        ],
    }


def render(doc: dict) -> str:
    """The document as a table and the break-even lines below it."""
    h = doc["host"]
    out = [
        f"python {h['python']}  {h['machine']}  {h['logical_cores']} cores  "
        f"sha256 {h['hash_bytes_per_us']:g} bytes/us",
        f"{'shape':16s}{'T':>3s}{'n':>5s}{'W_us':>6s}{'gap_us':>7s}"
        f"{'least_us':>10s}{'median_us':>11s}{'p99_us':>10s}{'speedup':>9s}",
    ]
    for c in doc["cells"]:
        out.append(
            f"{c['primitive']:16s}{c['threads']:3d}{c['n']:5d}"
            f"{c['work_us']:6g}{c['gap_us']:7d}{c['least_us']:10.1f}"
            f"{c['median_us']:11.1f}{c['p99_us']:10.1f}{c['speedup']:9.2f}"
            + (" UNSTABLE" if c["unstable"] else "")
        )
    for w in doc["skipped_work_us"]:
        out.append(f"not measured: {w:g} us of work keeps the GIL here")
    out.append(
        "break-even work per share, between two steps of the grid; one pass "
        "in one process"
    )
    for b in doc["break_even"]:
        what = (
            "never within the grid"
            if b["share_us"] is None
            else f"at most {b['share_us']:g} us ({b['speedup_at']:.2f}x)"
            if b["below_share_us"] is None
            else f"{b['below_share_us']:g} to {b['share_us']:g} us "
            f"({b['speedup_below']:.2f}x, {b['speedup_at']:.2f}x)"
        )
        out.append(
            f"  {b['primitive']:16s} T={b['threads']:<3d} "
            f"gap {b['gap_us']:5d} us: {what}"
        )
    return "\n".join(out)


def main(argv: list[str] | None = None) -> int:
    """Parse the arguments, measure, and print the table or the JSON."""
    ap = argparse.ArgumentParser(description=(__doc__ or "").split("\n")[0])
    ap.add_argument("--check", action="store_true", help="a few quick cells")
    ap.add_argument("--emit", action="store_true", help="JSON on stdout")
    args = ap.parse_args(argv)
    doc = rod("check" if args.check else "default")
    print(json.dumps(doc, indent=1) if args.emit else render(doc))
    return 0


if __name__ == "__main__":
    sys.exit(main())
