#!/usr/bin/env python3
"""A/B two commits on the benchmark suite: is B at least as fast as A?

`make bench-interleaved` answers a different question -- portable against
native builds of ONE commit, merged into a published set -- so every PR
that had to show it did not slow a row wrote a scratch harness for it
(#2744's is the one this replaces). This is that harness, once (#2759):

1. check A and B out into two throwaway worktrees and build both at the
   same flags (``--build portable`` by default, or ``native``), with
   ``bench_interleaved.setup_worktree`` -- the release tool's own builder;
2. run the suite alternately K times, A then B on even passes and B then A
   on odd ones, so neither side is systematically first, pinned to the
   fastest core class (``bench_report.fastest_cpus``) as a release run is;
3. per row, keep each pass's best round (``stats.min``), then report for
   each side the min of those K values, its band (second-best minus best
   pass), and the ratio B / A;
4. call a row a TIE when the two mins differ by no more than the
   tolerance: the larger of the two bands -- the run's own noise on the
   min -- and never less than 1% of A's min (``FLOOR``, the bias a null
   A/A run of one commit measured); SLOWER when B's min exceeds A's by more
   than that, and FASTER when it is below by more. The band ignores a single
   slow pass on purpose: the full max - min would let one outlier hide a
   regression (#2771);
5. and only when the medians of the K passes say so too, by more than 1%. A
   row whose mins moved and whose medians did not is UNSETTLED, which passes:
   one unusually quick pass on one side does that (#4158). So is a row whose
   mins tie and whose median is over 5% slower: one pass escaped a slowdown.

It exits 1 when any row is SLOWER, or when a row A measured is missing from
B (a gate cannot pass on a row it never saw), and writes nothing under
``benchmarks/published/``. ``BENCH_ARGS`` narrows the suite exactly as it
does for ``make bench``, e.g. ``BENCH_ARGS="--c-only acq"``.

**A SLOWER row is confirmed by a second run before it stops anything**
(#2984). An A/A run of one commit on a pinned bench box read 11 of 884 rows
SLOWER and 16 FASTER: about 1% of rows cross the tolerance by chance, so a
whole-suite run is rarely clean even on identical code. Rerun with
``--confirm FIRST.json`` (``make bench-ab ... CONFIRM=first.json``), the
first run's ``--json``, narrowed with ``BENCH_ARGS`` to the flagged
components if you like. Then a row fails only when it is SLOWER in BOTH
runs; one SLOWER in a single run is UNCONFIRMED and passes. A row the first
run flagged that the rerun did not measure is UNCHECKED and fails: absent
is not a pass. See `confirm`.

A renamed family is paired through ``benchmarks/renames.toml`` (#2900),
the table the benchmarks page and the label gate read: every row is keyed
by the ID it has NOW (``c:<component>::<row>``, ``py:<module>::<test>``),
so A's ``c:acq::<row>`` is judged against B's ``c:correlator::<row>``,
suffix for suffix, with nothing declared per run. Within a family a rename
put in force, a row on one side only is UNPAIRED and fails, and two A rows
the table makes one refuse the run.

**``--parallel`` (``PARALLEL=1``) runs A and B at the same instant** instead
of alternating them: each pass puts A on one physical core and B on another
of the same core class (`class_pairs`), and a row's verdict is the median of
its K per-pass B / A ratios against a band and a 5% floor (`paired_verdict`,
`PAIRED_FLOOR`), not min-of-K. It needs K of at least `PARALLEL_MIN_K`,
refuses a tree whose build moved during the passes, and leaves a row that
declares ``threads=<N|all>`` unpaired. The 1% gate above is the sequential
mode's; the parallel one is a faster read whose floor is 5%. See
docs/dev/contributing/benchmarking.md, ``PARALLEL=1``.

Examples
--------
    make bench-ab A=origin/main B=HEAD                     # whole suite, K=5
    make bench-ab A=origin/main B=HEAD K=7 \\
        BENCH_ARGS="--c-only async_dsss_pool"              # one C component
    make bench-ab A=v0.78.0 B=HEAD BUILD=native JSON=ab.json
    make bench-ab A=origin/main B=HEAD CONFIRM=ab.json \\
        BENCH_ARGS="--c-only tonemeas"                     # confirm a row
    make bench-ab A=origin/main B=HEAD PARALLEL=1          # paired, 5% floor
"""

from __future__ import annotations

import argparse
import contextlib
import fnmatch
import json
import os
import signal
import statistics
import subprocess
import sys
import tempfile
import threading
import time
from concurrent.futures import FIRST_EXCEPTION, ThreadPoolExecutor, wait

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bench_groups as bg
import bench_select as bsel
from bench_interleaved import (
    BUILD_ARGS,
    REPO,
    _remove_worktrees,
    bench_once,
    setup_worktree,
    timing_path,
    write_timing,
)
from bench_report import (
    canon,
    cpu_classes,
    fastest_cpus,
    machine_not_ready,
    read_renames,
    row_id,
)
from check_bench_threads import THREADS_PARAM
from check_fixed_tmp_paths import SCAN, find_fixed_tmp_paths


def worktree_path(side: str) -> str:
    """A fresh path for one side's worktree, unique to this run.

    A fixed path let two concurrent runs remove each other's checkout
    (#2771). The directory is made and removed again so `git worktree add`
    can create it; the name stays this run's.
    """
    d = tempfile.mkdtemp(prefix=f"doppler-bench-ab-{side}-")
    os.rmdir(d)
    return d


def best_rounds(snaps: list, suite: str | None = None) -> dict:
    """{row: [best round of each pass]} over K snapshots of one suite.

    With ``suite`` (``"c"`` or ``"py"``) a row is named by the page's row
    ID (`bench_report.row_id`), which a moved bench file does not change;
    without it, by its ``fullname``, falling back to ``name``. A pass whose
    row has no positive ``stats.min`` contributes nothing for that row.

    >>> s = [
    ...     {"benchmarks": [{"fullname": "x", "stats": {"min": 2.0}}]},
    ...     {
    ...         "benchmarks": [
    ...             {"fullname": "x", "stats": {"min": 1.5}},
    ...             {"name": "y", "stats": {"min": 0}},
    ...         ]
    ...     },
    ... ]
    >>> best_rounds(s)
    {'x': [2.0, 1.5]}
    """
    out: dict = {}
    for s in snaps:
        for b in s.get("benchmarks", []):
            if suite and b.get("name"):
                key = row_id("c" if suite == "c" else "python", b)
            elif suite:
                key = f"{suite}:{b.get('fullname')}"
            else:
                key = b.get("fullname") or b.get("name")
            m = b.get("stats", {}).get("min")
            if key and isinstance(m, (int, float)) and m > 0:
                out.setdefault(key, []).append(float(m))
    return out


SYSFS_CPU = "/sys/devices/system/cpu"


def cpu_list(text: str) -> list:
    """Sorted CPU numbers in a sysfs CPU list such as ``"0-3,10"``.

    >>> cpu_list("0-2,10")
    [0, 1, 2, 10]
    >>> cpu_list("5")
    [5]
    """
    out: set = set()
    for part in text.strip().split(","):
        lo, _, hi = part.partition("-")
        out.update(range(int(lo), int(hi or lo) + 1))
    return sorted(out)


def one_cpu_per_core(cpus: list, sysfs: str = SYSFS_CPU) -> list:
    """One logical CPU of each physical core among ``cpus``; siblings idle.

    The two hardware threads of one core share its execution units, so two
    passes on the siblings read each other's cost. Of the CPUs in ``cpus``
    that share a core (``topology/thread_siblings_list``) the lowest is kept
    and the rest are left idle, so no two passes ever share a core.

    The sysfs root is a parameter so the test can point it at a fake tree;
    a CPU with no topology file raises, since a pass on an unknown core is
    not a pass this mode can vouch for.

    >>> root = tempfile.mkdtemp()
    >>> for cpu, sib in [(0, "0,4"), (1, "1,5"), (4, "0,4"), (5, "1,5")]:
    ...     d = os.path.join(root, f"cpu{cpu}", "topology")
    ...     os.makedirs(d)
    ...     _ = open(os.path.join(d, "thread_siblings_list"), "w").write(sib)
    >>> one_cpu_per_core([0, 1, 4, 5], root)
    [0, 1]
    """
    chosen, seen = [], set()
    for cpu in sorted(cpus):
        path = os.path.join(
            sysfs, f"cpu{cpu}", "topology", "thread_siblings_list"
        )
        with open(path) as fh:
            core = tuple(cpu_list(fh.read()))
        if core not in seen:
            seen.add(core)
            chosen.append(cpu)
    return chosen


def _pinned_pass(wt: str, cpu: int, tag: str, on_start=None, timing=None):
    """One timed pass pinned to `cpu`, from a pool worker thread.

    ``preexec_fn`` runs in the forked child and `subprocess` documents it as
    unsafe in a threaded process (it can deadlock there), so the pass is not
    pinned that way. A Linux thread's CPU affinity is inherited by every
    child it forks, so the worker sets its own affinity first and then runs
    the pass: no preexec, and the pool reuses a thread only after the job
    that set its affinity has returned. Each job sets its own CPU, so a
    reused thread never carries the last job's core into the next.
    ``timing``, a dict, gets where the pass's time went (`bench_once`).
    """
    os.sched_setaffinity(0, [cpu])
    return bench_once(wt, None, tag=tag, on_start=on_start, timing=timing)


def _pass_job(wt: str, cpu: int, i: int, timing=None):
    """The ``fn(on_start)`` a wave job runs: pass ``i`` pinned to ``cpu``.

    A named factory rather than a lambda in the loop, so each job binds its
    own worktree, CPU, pass number and timing dict at creation time.

    >>> _pass_job("wt", 3, 0)  # doctest: +ELLIPSIS
    <function _pass_job.<locals>.job at ...>
    """

    def job(on_start):
        return _pinned_pass(
            wt, cpu, f"pass{i:02d}", on_start=on_start, timing=timing
        )

    return job


class StopSignalError(Exception):
    """A signal `StopSignals` turned into an exception: ``signum``."""

    def __init__(self, signum: int):
        super().__init__(f"signal {signum}")
        self.signum = signum


#: What ends a parallel run from outside: Ctrl-C, kill, a closed terminal.
#: Windows has no SIGHUP, and this module imports there: the sequential
#: mode runs on every platform CI does.
STOP_SIGNALS = tuple(
    getattr(signal, name)
    for name in ("SIGINT", "SIGTERM", "SIGHUP")
    if hasattr(signal, name)
)

#: What the parallel mode needs from the OS: process groups to kill a pass
#: whole, sessions to lead one, and thread affinity to pin it. Linux has
#: all three; Windows has none of them, and macOS no sched_setaffinity.
PARALLEL_NEEDS = ("killpg", "setsid", "sched_setaffinity")


def parallel_unsupported() -> list:
    """The `PARALLEL_NEEDS` this platform's ``os`` lacks, as ``os.<name>``.

    Empty on Linux; ``main`` refuses ``--parallel`` by these names, before
    any build. ``test_parallel_refuses_a_platform_without_its_calls``
    removes each need in turn and reads its name in the refusal."""
    return [f"os.{n}" for n in PARALLEL_NEEDS if not hasattr(os, n)]


class StopSignals:
    """`STOP_SIGNALS` turned into one `StopSignalError`, and held off cleanup.

    A parallel pass leads its own session (``start_new_session``), so a
    signal to bench-ab's group never reaches it, and SIGTERM or SIGHUP's
    default would end bench-ab with its passes still running on pinned
    cores. Raised instead, the signal unwinds through `run_wave`, which
    kills the wave's sessions, and main()'s cleanup, which removes the
    worktrees.

    Three rules make that hold under a real stop:

    - A signal that arrives ignored stays ignored: ``nohup make bench-ab
      PARALLEL=1 &`` survives its SSH session closing, as a sequential run
      does.
    - Only the first signal raises. A second Ctrl-C, sent because the first
      seemed to hang, is a no-op: it cannot abort the kills or the removal
      the first one started.
    - Inside `hold` (cleanup), a first signal is recorded and raised when
      the cleanup is done, so a stop never lands half way through one.

    `install` replaces the handlers, `restore` puts the old ones back; the
    instance `install` returns is the one `held` uses until then.
    """

    def __init__(self) -> None:
        self.old: dict = {}
        self.signum: int | None = None
        self.raised = False
        self.depth = 0

    @classmethod
    def install(cls) -> StopSignals:
        global _ACTIVE_STOPS
        stops = cls()
        for s in STOP_SIGNALS:
            if signal.getsignal(s) == signal.SIG_IGN:
                continue
            stops.old[s] = signal.signal(s, stops._handle)
        _ACTIVE_STOPS = stops
        return stops

    def restore(self) -> None:
        global _ACTIVE_STOPS
        for s, h in self.old.items():
            signal.signal(s, h)
        self.old = {}
        if _ACTIVE_STOPS is self:
            _ACTIVE_STOPS = None

    def _handle(self, signum, frame) -> None:
        if self.signum is None:
            self.signum = signum
        if self.depth == 0 and not self.raised:
            self.raised = True
            raise StopSignalError(signum)

    @contextlib.contextmanager
    def hold(self, deliver: bool = True):
        """Cleanup that a stop signal must not cut short. One that arrived
        during it is raised once it is done, or with ``deliver=False`` left
        in `signum` for the caller to read."""
        self.depth += 1
        try:
            yield
        finally:
            self.depth -= 1
            if self.depth == 0 and self.signum is not None and not self.raised:
                self.raised = True
                if deliver:
                    raise StopSignalError(self.signum)


#: The `StopSignals` main() installed, if any: `held` reads it.
_ACTIVE_STOPS: StopSignals | None = None


def held(deliver: bool = True):
    """`StopSignals.hold` of the installed handlers, or a no-op without."""
    if _ACTIVE_STOPS is None:
        return contextlib.nullcontext()
    return _ACTIVE_STOPS.hold(deliver)


def run_wave(pool, jobs: list) -> list:
    """Run one wave's passes at once; the first failure stops the others.

    ``jobs`` is ``[(label, fn), ...]`` and each ``fn(on_start)`` runs one pass
    and returns its result. The results come back in job order. When a pass
    raises, every pass still running in the wave is killed by the pid it
    reported (its process group, see `bench_interleaved._timed_make_bench`),
    so a wave never runs on to its end with a dead sibling. The run then
    exits naming each failed pass; a failure is never folded into a result.
    Anything raised while it waits, a `StopSignalError` included, kills every
    pass the same way before it propagates; a pass that reports its pid
    after that is killed on arrival.

    >>> run_wave(None, [])
    []
    """
    if not jobs:
        return []
    pids: dict = {}
    lock = threading.Lock()
    stopped = False

    def starter(label):
        def on_start(pid):
            with lock:
                pids[label] = pid
                late = stopped
            if late:
                with contextlib.suppress(OSError):
                    os.killpg(pid, signal.SIGKILL)

        return on_start

    def stop_all():
        """Kill every pass that reported a pid, and wait for every job.

        Held: a stop signal arriving now is raised only once every pass is
        dead and every job has returned, so it cannot leave one running."""
        nonlocal stopped
        with held():
            with lock:
                stopped = True
                victims = list(pids.values())
            for pid in victims:
                # A pid already reaped has nothing left to stop.
                with contextlib.suppress(OSError):
                    os.killpg(pid, signal.SIGKILL)
            wait(futs.values())

    futs: dict = {}
    try:
        # Submitted inside the try: a signal between two submits still
        # stops the passes already started.
        for label, fn in jobs:
            futs[label] = pool.submit(fn, starter(label))
        wait(futs.values(), return_when=FIRST_EXCEPTION)
    except BaseException:
        stop_all()
        raise
    failed = [
        label
        for label, _ in jobs
        if futs[label].done() and futs[label].exception() is not None
    ]
    if not failed:
        return [futs[label].result() for label, _ in jobs]
    stop_all()
    lines = [
        f"bench-ab: {label} failed: {futs[label].exception()}"
        for label in failed
    ]
    raise SystemExit(
        "\n".join(lines)
        + "\nbench-ab: the wave's other passes were stopped; no JSON is "
        "written, because a run with a missing pass is not a result"
    )


def class_pairs(classes: list, sysfs: str = SYSFS_CPU) -> list:
    """Pairs of physical cores WITHIN each core class: ``[(cls, x, y), ...]``.

    A relative time compares the two sides at one instant, so the two cores
    of a pair must be one class: a Zen 5 core against a Zen 5c one is a
    1.6x gap that no swap cancels. Within each class the physical cores
    (`one_cpu_per_core`) are taken two at a time, in order; a class with an
    odd core count leaves its last core unpaired and idle, and the class
    index ``cls`` is the position in ``classes``, fastest first.

    """
    out = []
    for cls, cpus in enumerate(classes):
        phys = one_cpu_per_core(cpus, sysfs)
        for i in range(0, len(phys) - 1, 2):
            out.append((cls, phys[i], phys[i + 1]))
    return out


def pair_schedule(k: int, pairs: list) -> list:
    """Waves of concurrent passes: ``[[(pass, pair, cls, cpu_a, cpu_b)]]``.

    ``pairs`` is `class_pairs`' output, ``[(cls, x, y), ...]``. A wave runs
    one pass on each pair at once, so with P pairs wave 0 holds passes
    ``0..P-1`` and K <= P is a single wave. A pair's sides swap cores when
    ``wave + pair`` is odd, so across the run a side sees both cores of its
    pair, and within one wave the orientation alternates by pair: a K <= P run
    is not all A on the low CPU. What remains (each pair's own core bias) is
    what the parallel null run measures.

    >>> pair_schedule(5, [(0, 0, 1), (0, 2, 3), (1, 4, 5)])
    ... # doctest: +NORMALIZE_WHITESPACE
    [[(0, 0, 0, 0, 1), (1, 1, 0, 3, 2), (2, 2, 1, 4, 5)],
     [(3, 0, 0, 1, 0), (4, 1, 0, 2, 3)]]
    """
    if not pairs:
        raise ValueError("pair_schedule needs at least one pair")
    n = len(pairs)
    waves = []
    for w, first in enumerate(range(0, k, n)):
        wave = []
        for p in range(min(n, k - first)):
            cls, x, y = pairs[p]
            # A takes the low CPU on even (wave + pair) and the high one on
            # odd: no pair keeps its side on one core, and the low CPU of a
            # class (which takes the interrupts) is not always A's.
            ca, cb = (x, y) if (w + p) % 2 == 0 else (y, x)
            wave.append((first + p, p, cls, ca, cb))
        waves.append(wave)
    return waves


#: What a timed pass may write under a built tree: its own snapshots and the
#: caches Python and pytest keep. Every other file is build output, and a
#: pass that changes one is a build that ran during measurement.
RUN_WRITES = ("benchmarks/history", ".pytest_cache", "__pycache__")


def _run_writes(rel: str, skip=RUN_WRITES) -> bool:
    """True when the tree-relative path `rel` is one a run writes.

    ``rel`` is ``/``-separated on every platform, as `build_manifest` keys it.

    >>> _run_writes("benchmarks/history/pass00-c.json")
    True
    >>> _run_writes("src/doppler/x/__pycache__/m.pyc")
    True
    >>> _run_writes("build/libdoppler.a")
    False
    """
    parts = rel.split("/")
    return any(rel == s or rel.startswith(s + "/") or s in parts for s in skip)


def _tree_rel(path: str, wt: str) -> str:
    """``path`` relative to ``wt``, ``/``-separated whatever ``os.sep`` is."""
    return os.path.relpath(path, wt).replace(os.sep, "/")


def build_manifest(wt: str, skip=RUN_WRITES) -> dict:
    """``{relpath: (size, mtime_ns)}`` of every file under a built tree.

    This is the proof that the tree was built exactly once: taken after the
    up-front build and again after the last pass, a changed size or mtime, or
    a file that appeared or vanished, means a build step ran while passes
    were measured. A symlink is recorded as itself (``lstat``), not followed.
    Keys are ``/``-separated on every platform (Windows walks with ``\\``),
    so `RUN_WRITES`, `depend_scan` and the refusal read one form.

    >>> import tempfile
    >>> d = tempfile.mkdtemp()
    >>> _ = os.makedirs(os.path.join(d, "build"))
    >>> _ = open(os.path.join(d, "build", "lib.a"), "w").write("x")
    >>> sorted(build_manifest(d))
    ['build/lib.a']
    """
    out = {}
    for root, dirs, files in os.walk(wt):
        dirs[:] = [
            d
            for d in dirs
            if not _run_writes(_tree_rel(os.path.join(root, d), wt), skip)
        ]
        for f in files:
            rel = _tree_rel(os.path.join(root, f), wt)
            if _run_writes(rel, skip):
                continue
            st = os.lstat(os.path.join(root, f))
            out[rel] = (st.st_size, st.st_mtime_ns)
    return out


#: CMake's dependency-scan state. ``cmake --build`` rewrites these on every
#: run even when it compiles nothing: jm bench runs it on each pass, and jm has
#: no run-only option. The proof therefore counts them apart from the outputs.
DEPEND_SCAN_NAMES = ("compiler_depend.make", "compiler_depend.internal")


def depend_scan(rel: str) -> bool:
    """True when ``rel`` is one of CMake's dependency-scan files.

    The name must match exactly, and the file must sit directly under a
    ``CMakeFiles/<target>.dir`` directory. A substring match would also catch
    a file a build really writes. ``rel`` is ``/``-separated, as
    `build_manifest` keys it.

    >>> rel = "build/CMakeFiles/bench_arith_core.dir/compiler_depend.make"
    >>> depend_scan(rel)
    True
    >>> depend_scan("build/compiler_depend.make")
    False
    >>> depend_scan("build/CMakeFiles/x.dir/compiler_depend.make.bak")
    False
    """
    parts = rel.split("/")
    return (
        len(parts) >= 3
        and parts[-1] in DEPEND_SCAN_NAMES
        and parts[-2].endswith(".dir")
        and parts[-3] == "CMakeFiles"
    )


def proof_split(before: dict, after: dict) -> tuple:
    """``(moved, rewritten)``: the outputs that moved, and the scan files.

    A moved output refuses the run. A rewritten scan file is counted and does
    not, because the scan is rewritten by every pass's ``cmake --build``.

    >>> scan = "x/CMakeFiles/t.dir/compiler_depend.make"
    >>> b = {scan: (1, 1), "lib.a": (2, 2)}
    >>> a = {scan: (1, 9), "lib.a": (2, 3)}
    >>> proof_split(b, a)
    (['lib.a'], ['x/CMakeFiles/t.dir/compiler_depend.make'])
    """
    changed = moved(before, after)
    return (
        [n for n in changed if not depend_scan(n)],
        [n for n in changed if depend_scan(n)],
    )


def moved(before: dict, after: dict) -> list:
    """The files whose size or mtime changed, or that appeared or vanished.

    >>> moved({"a": (1, 1), "b": (2, 2)}, {"a": (1, 9), "c": (3, 3)})
    ['a', 'b', 'c']
    >>> moved({"a": (1, 1)}, {"a": (1, 1)})
    []
    """
    return sorted(
        n for n in set(before) | set(after) if before.get(n) != after.get(n)
    )


#: The paired ratio's tolerance floor, as a fraction: the smallest shift
#: parallel mode reports. It is policy, not a fit: a bench shift under 5% is
#: recorded, not chased, unless a bug is suspected (#3104). A smaller shift
#: needs sequential mode, whose floor is 1%.
#:
#: What 0.05 flags on identical code, from three parallel nulls on
#: a Ryzen AI 9 465 (A = B, K = 5, portable). Only single-CPU paired rows are
#: counted (each row read under its current name, none `row_threaded`), and
#: each row's recorded median ratio and band is re-judged at 0.05 by
#: `paired_verdict`'s rule:
#:
#: - ab-par-null3, A = B = 1872ca682: 4 of 949 flagged (4 SLOWER, 0 FASTER)
#: - ab-par-null4, A = B = b25a51ed9: 11 of 954 (5 SLOWER, 6 FASTER)
#: - ab-par-null5, A = B = 1872ca682: 5 of 949 (2 SLOWER, 3 FASTER)
#:
#: The 20 flags fall on 20 different rows; none is flagged in two runs, so
#: a single run's flag is noise until a CONFIRM rerun flags it again.
#: The per-row lists and the run commands, then the recount with #3671's
#: threaded rows out:
#: https://github.com/doppler-dsp/doppler/pull/3638#issuecomment-7581140419
#: https://github.com/doppler-dsp/doppler/pull/3638#issuecomment-7584437162
PAIRED_FLOOR = 0.05


#: The fewest passes a parallel run takes: from here `paired_band` drops
#: the lowest and highest ratio, so one outlier pass cannot set the band.
#: main() refuses fewer, since below it ``[1.5, 1.5, 3.0]`` reads as a TIE.
PARALLEL_MIN_K = 4


def paired_band(ratios: list) -> float:
    """The spread of one row's paired ratios, one outlier pass dropped.

    With `PARALLEL_MIN_K` (four) or more passes the lowest and highest ratio
    are dropped before the range is taken, so one pass that caught a cron
    job or a thermal step cannot widen the band to its own size (the same
    reason `band` ignores the top pass). Fewer keeps them all; a parallel
    run never has fewer, because main() refuses it.

    >>> round(paired_band([1.0, 1.01, 1.02, 1.03, 2.0]), 6)
    0.02
    >>> round(paired_band([1.0, 1.1, 1.2]), 6)
    0.2
    """
    s = sorted(ratios)
    kept = s[1:-1] if len(s) >= PARALLEL_MIN_K else s
    return max(kept) - min(kept) if kept else 0.0


#: The verdict a row gets when it declares more than one thread. Its name is
#: not a failure: the mode cannot time it, so the table says so instead.
THREADED = "UNPAIRED-THREADS"


def row_threads(key: str) -> str:
    """The thread count a row's name declares: ``"1"`` when it names none.

    The snapshot keeps only the row's name, so the name is the one place
    the count reaches bench-ab. `THREADS_PARAM` is imported from the
    ``lint-bench-threads`` gate, so a declaration the gate accepts is one
    this reads. The gate is per file, though: a threaded row added to a
    source that already declares one passes it undeclared, and reads here
    as one thread (#3672). Any count but 1 is threaded: ``all`` and ``0``
    both mean every online core.

    >>> row_threads("c:async_dsss_pool::push[air,threads=16]")
    '16'
    >>> row_threads("c:correlator::op5M_U50k_nc254[threads=8]")
    '8'
    >>> row_threads("py:delay_doppler::test_bench_x[threads=all]")
    'all'
    >>> row_threads("py:delay_doppler::test_bench_x[air-threads=4]")
    '4'
    >>> row_threads("c:correlator::push[chunk=64]")
    '1'
    >>> row_threads("c:correlator::op5M_U50k_t8_nc254")  # not the spelling
    '1'
    """
    m = THREADS_PARAM.search(key)
    return m.group(1) if m else "1"


def row_threaded(key: str) -> bool:
    """Whether a row runs more than one thread: any count but 1.

    >>> [row_threaded(f"x::r[threads={n}]") for n in ("1", "4", "0", "all")]
    [False, True, True, True]
    """
    return row_threads(key) != "1"


def paired_verdict(rows: list, floor: float | None = None) -> dict:
    """One row's verdict from its paired ratios.

    ``rows`` is ``[(cls, a_min, b_min), ...]``, one per pass that measured
    the row on both sides; ``cls`` is the class its pair sat on. The value
    is the MEDIAN of the B / A ratios, the band is their spread
    (`paired_band`), and the verdict is SLOWER or FASTER when the median is
    further from 1 than the larger of the band and ``floor``. ``by_class``
    keeps each class's own median, so a change that helps one core type and
    hurts the other is visible rather than averaged away.

    >>> paired_verdict([(0, 1.0, 1.10)] * 5, floor=0.01)["verdict"]
    'SLOWER'
    >>> paired_verdict([(0, 1.0, 1.0)] * 4 + [(0, 1.0, 9.0)])["verdict"]
    'TIE'
    >>> paired_verdict([(0, 1.0, 1.0)] * 4 + [(0, 1.0, 9.0)])["ratio"]
    1.0
    """
    floor = PAIRED_FLOOR if floor is None else floor
    ratios = [b / a for _, a, b in rows]
    med = statistics.median(ratios)
    band = paired_band(ratios)
    tol = max(band, floor)
    if med - 1 > tol:
        v = "SLOWER"
    elif 1 - med > tol:
        v = "FASTER"
    else:
        v = "TIE"
    by_class: dict = {}
    for (cls, _, _), r in zip(rows, ratios):
        by_class.setdefault(cls, []).append(r)
    return {
        "n": len(rows),
        "a": statistics.median(a for _, a, _ in rows),
        "b": statistics.median(b for _, _, b in rows),
        "ratio": med,
        "band": band,
        "tol": tol,
        "ratios": ratios,
        "by_class": {c: statistics.median(r) for c, r in by_class.items()},
        "verdict": v,
    }


def judge_paired(
    passes: list, renames: dict, k: int, floor: float | None = None
):
    """Both suites' paired verdicts, rows under today's IDs.

    Returns ``(result, problems)``.

    ``passes`` is ``[{"cls": c, "A": {"c": snap, "py": snap},
    "B": {...}}, ...]``, one per pass. A row is paired within each pass that
    measured it on both sides; a row A measured that no pass paired is
    MISSING, and one only B measured is NEW. The renames are applied pass by
    pass, so a family's rename governs every pass the same way. A row paired
    in fewer than ``k`` passes is judged from fewer ratios, and that is a
    problem: a pass that silently dropped a row is not a pass.

    >>> one = {"benchmarks": [{"name": "x::r", "stats": {"min": 1.0}}]}
    >>> two = {"benchmarks": [{"name": "x::r", "stats": {"min": 1.5}}]}
    >>> side = lambda snap: {"c": snap, "py": None}
    >>> ps = [{"cls": 0, "A": side(one), "B": side(two)}] * 3
    >>> r, bad = judge_paired(ps, {}, 3)
    >>> r["c:x::r"]["verdict"], r["c:x::r"]["ratio"], r["c:x::r"]["n"], bad
    ('SLOWER', 1.5, 3, [])
    """
    result: dict = {}
    problems: list = []
    for suite in ("c", "py"):
        rows: dict = {}
        seen_a: set = set()
        seen_b: set = set()
        governed: dict = {}
        for p in passes:
            a = {
                k: v[0]
                for k, v in best_rounds([p["A"][suite] or {}], suite).items()
            }
            b = {
                k: v[0]
                for k, v in best_rounds([p["B"][suite] or {}], suite).items()
            }
            a, b, gov, bad = apply_renames(a, b, renames)
            problems += bad
            governed.update(gov)
            seen_a |= set(a)
            seen_b |= set(b)
            for key in a.keys() & b.keys():
                rows.setdefault(key, []).append((p["cls"], a[key], b[key]))
        suite_result = {}
        for key in sorted(seen_a | seen_b):
            if key in rows and row_threaded(key):
                suite_result[key] = {
                    "verdict": THREADED,
                    "threads": row_threads(key),
                }
            elif key in rows:
                suite_result[key] = paired_verdict(rows[key], floor)
                if len(rows[key]) < k:
                    problems.append(
                        f"{key} was paired in {len(rows[key])} of "
                        f"{k} passes: a pass dropped it, so it is not judged "
                        "from every pass"
                    )
            elif key in seen_a:
                suite_result[key] = {"verdict": "MISSING"}
            else:
                suite_result[key] = {"verdict": "NEW"}
        result.update(pair_governed(suite_result, governed))
    return result, sorted(set(problems))


def render_paired(result: dict, n_classes: int) -> str:
    """The paired table: medians, band, n, verdict, then B/A per class.

    ``n`` is how many passes paired the row; a row short of K is refused by
    `judge_paired`, and the column shows it.

    >>> v = paired_verdict([(0, 1e-6, 2e-6)] * 3 + [(1, 1e-6, 1e-6)] * 2)
    >>> print(render_paired({"x": v}, 2))  # doctest: +NORMALIZE_WHITESPACE
    row  A us  B us   B/A    band      n  verdict  class0 B/A  class1 B/A
    x    1.000  2.000  2.000  100.000%  5  TIE      2.000       1.000
    """
    head = (
        "row",
        "A us",
        "B us",
        "B/A",
        "band",
        "n",
        "verdict",
        *tuple(f"class{c} B/A" for c in range(n_classes)),
    )
    lines = []
    for key, v in result.items():
        row = f"{key} <- {v['alias_from']}" if v.get("alias_from") else key
        if "ratio" not in v:
            lines.append(
                (row, "", "", "", "", "", v["verdict"]) + ("",) * n_classes
            )
            continue
        # A row CONFIRM= carries over from a written record has its class
        # keys as strings: JSON keys are, whatever they were written from.
        by_class = {int(c): r for c, r in v["by_class"].items()}
        per = tuple(
            f"{by_class[c]:.3f}" if c in by_class else ""
            for c in range(n_classes)
        )
        lines.append(
            (
                row,
                f"{v['a'] * 1000000.0:.3f}",
                f"{v['b'] * 1000000.0:.3f}",
                f"{v['ratio']:.3f}",
                f"{v['band'] * 100:.3f}%",
                str(v["n"]),
                v["verdict"],
                *per,
            )
        )
    widths = [max(len(r[i]) for r in [head, *lines]) for i in range(len(head))]
    fmt = "  ".join(f"{{:<{w}}}" for w in widths)
    return "\n".join(fmt.format(*r).rstrip() for r in [head, *lines])


#: The smallest difference, as a fraction of A's min, that is a verdict.
#: Below it two worktrees of the SAME commit already differ: a null A/A run
#: on the bench box (a Ryzen AI 9 465, K = 5, 2026-11-02) read every B
#: pass of two rows above A's best, 0.36% and 0.54% apart, a steady bias of
#: the checkout (its path, its environment) that no band over passes sees.
#: 1% is about twice that. A real slowdown under 1% reads as a TIE.
FLOOR = 0.01


def band(x: list) -> float:
    """One side's noise band: its second-best pass minus its best.

    The gate compares mins, so the noise that matters is how far the min
    itself moves from pass to pass, which the gap between the two best
    passes estimates. The full max - min over K does not: one slow pass (a
    cron job, a thermal step) widens it to whatever that pass cost, and a
    50% regression then hides inside it (#2771). At K = 2 the two are the
    same, so `main` asks for K >= 3. One pass has no band.

    >>> band([1.0, 1.0, 1.0, 1.0, 3.0])  # the outlier is ignored
    0.0
    >>> round(band([1.02, 1.00, 1.05]), 6)
    0.02
    >>> band([1.0])
    0.0
    """
    if len(x) < 2:
        return 0.0
    lo = sorted(x)
    return lo[1] - lo[0]


#: The mins and the medians disagree: one of them moved, the other did not.
UNSETTLED = "UNSETTLED"


def verdict(a: list, b: list) -> dict:
    """Compare one row's K best rounds on each side.

    TIE when the two mins differ by no more than the tolerance: the larger
    of the two sides' bands (`band`: second-best minus best pass, the noise
    this very run measured on the min), and never less than `FLOOR` of A's
    min, the bias two checkouts of one commit already show. Otherwise
    SLOWER or FASTER for B, if the medians moved the same way by more than
    `FLOOR` too, and `UNSETTLED` if they did not: the min follows one
    unusually quick pass, which the band sees only when the second-best is
    far from it. ``median`` is the ratio of the medians. `spread_a` and
    `spread_b` keep each side's full max - min for the reader.

    Mins that tie are UNSETTLED too when B's median is slower by more than
    `PAIRED_FLOOR`: one pass that escaped a slowdown hides it from the min,
    and widens the band to its own size, so the tolerance cannot tell. The
    medians alone never make a row SLOWER, as they name too many rows on
    identical code. `bench_ab_replay` has the rates.

    >>> v = verdict([1.00, 1.02, 1.01], [1.01, 1.03, 1.00])
    >>> v["verdict"], round(v["ratio"], 3)
    ('TIE', 1.0)
    >>> verdict([1.00, 1.01], [1.20, 1.21])["verdict"]
    'SLOWER'
    >>> verdict([1.20, 1.21], [1.00, 1.01])["verdict"]
    'FASTER'
    >>> verdict([1, 1, 1, 1, 3], [1.5] * 5)["verdict"]  # one outlier pass
    'SLOWER'
    >>> verdict([1.0] * 5, [1.005] * 5)["verdict"]  # under the 1% floor
    'TIE'
    >>> verdict([0.8, 0.82, 1, 1, 1], [1.0] * 5)["verdict"]  # quick passes
    'UNSETTLED'
    >>> verdict([1.0] * 5, [1.0, 1.2, 1.2, 1.2, 1.2])["verdict"]  # one escaped
    'UNSETTLED'
    >>> verdict([1.0], [1.0])["band"]  # one pass has no band
    0.0
    """
    ma, mb = min(a), min(b)
    width = max(band(a), band(b), FLOOR * ma)
    mid = statistics.median(b) / statistics.median(a)
    if mb - ma > width:
        v = "SLOWER" if mid > 1 + FLOOR else UNSETTLED
    elif ma - mb > width:
        v = "FASTER" if mid < 1 - FLOOR else UNSETTLED
    elif mid > 1 + PAIRED_FLOOR:
        v = UNSETTLED
    else:
        v = "TIE"
    return {
        "a": ma,
        "b": mb,
        "band": max(band(a), band(b)),
        "tol": width,
        "spread_a": max(a) - ma,
        "spread_b": max(b) - mb,
        "passes_a": list(a),
        "passes_b": list(b),
        "ratio": mb / ma,
        "median": mid,
        "verdict": v,
    }


def compare(a: dict, b: dict) -> dict:
    """{row: verdict} for every row either side measured.

    A row only A has is MISSING (B dropped it, or it failed to record); a
    row only B has is NEW. Neither has a ratio.

    >>> r = compare({"x": [1.0], "gone": [1.0]}, {"x": [1.0], "new": [2.0]})
    >>> sorted((k, v["verdict"]) for k, v in r.items())
    [('gone', 'MISSING'), ('new', 'NEW'), ('x', 'TIE')]
    """
    out = {}
    for row in sorted(set(a) | set(b)):
        if row not in b:
            out[row] = {"verdict": "MISSING"}
        elif row not in a:
            out[row] = {"verdict": "NEW"}
        else:
            out[row] = verdict(a[row], b[row])
    return out


def apply_renames(a: dict, b: dict, renames: dict) -> tuple:
    """Both sides' rows under the IDs they have now; which rows a rename
    in force governs.

    Returns ``(a_now, b_now, governed, problems)``:

    - ``a_now`` and ``b_now`` key every row by `bench_report.canon`, so a
      row A measured under a family the table renamed pairs with B's row
      of the new name;
    - ``governed`` maps each key a rename in force covers -- every renamed
      A row, and every B row in a family some A row's FAMILY was renamed
      into -- to the name A measured it under, or ``None`` for a B row A
      never had. A row entry governs its own row only, so a new row beside
      it is NEW, as anywhere else;
    - ``problems`` names two rows of one side that the table makes one.

    >>> a = {"c:corr2d::x": [1.0], "c:fft::y": [1.0]}
    >>> b = {"c:correlator::x": [1.0], "c:fft::y": [1.0]}
    >>> an, bn, gov, bad = apply_renames(a, b, {"c:corr2d": "c:correlator"})
    >>> sorted(an), gov, bad
    (['c:correlator::x', 'c:fft::y'], {'c:correlator::x': 'c:corr2d::x'}, [])
    """
    out, problems, governed, into = [], [], {}, set()
    for side, rows in (("A", a), ("B", b)):
        now: dict = {}
        for k, v in rows.items():
            n = canon(k, renames)
            if n in now:
                problems.append(
                    f"{side} measured both {now[n][0]} and {k}, which "
                    f"benchmarks/renames.toml makes one row, {n}"
                )
                continue
            now[n] = (k, v)
            if side == "A" and n != k:
                governed[n] = k
                fam = k.partition("::")[0]
                # A family rename governs every row of the new family; a
                # row entry (#3671) governs its own row and no other.
                if renames.get(fam, fam) != fam:
                    into.add(n.partition("::")[0])
        out.append({n: v for n, (_, v) in now.items()})
    for k in out[1]:
        if k.partition("::")[0] in into:
            governed.setdefault(k, None)
    return out[0], out[1], governed, problems


def pair_governed(result: dict, governed: dict) -> dict:
    """Refuse every renamed row that did not pair: absent is not a pass.

    Within a renamed family, a row on one side only would otherwise read as
    MISSING (A only) or, worse, NEW (B only), which the gate lets through.
    Either is UNPAIRED here, and UNPAIRED fails. A paired row keeps its
    verdict and records the A name it was measured under.

    >>> r = {"n::x": {"verdict": "TIE", "ratio": 1.0}}
    >>> r["n::y"] = {"verdict": "NEW"}
    >>> out = pair_governed(r, {"n::x": "o::x", "n::y": None})
    >>> out["n::x"]["alias_from"], out["n::y"]["verdict"]
    ('o::x', 'UNPAIRED')
    """
    out = dict(result)
    for key, was in governed.items():
        v = dict(out.get(key, {"verdict": "MISSING"}))
        # A threaded row paired on both sides has no ratio by design; it is
        # still paired, so the rename keeps its verdict.
        if "ratio" in v or v["verdict"] == THREADED:
            v["alias_from"] = was
        else:
            v = {"verdict": "UNPAIRED", "alias_from": was}
        out[key] = v
    return out


def failures(result: dict) -> list:
    """The rows that fail the gate: SLOWER, MISSING or UNPAIRED, in order.

    >>> failures(
    ...     {
    ...         "x": {"verdict": "TIE"},
    ...         "y": {"verdict": "SLOWER"},
    ...         "z": {"verdict": "MISSING"},
    ...         "w": {"verdict": "NEW"},
    ...         "u": {"verdict": "UNPAIRED"},
    ...         "c": {"verdict": "UNCHECKED"},
    ...         "f": {"verdict": "UNCONFIRMED"},
    ...     }
    ... )
    ['y', 'z', 'u', 'c']
    """
    return [r for r, v in result.items() if v["verdict"] in FAILING]


#: The verdicts that fail the run. UNCONFIRMED (SLOWER in one run of two)
#: is not one of them; UNCHECKED (flagged, then never re-measured) is.
FAILING = ("SLOWER", "MISSING", "UNPAIRED", "UNCHECKED")

#: A first run's verdicts that mean "this row has read SLOWER before". A
#: confirm run's own JSON can be the next run's first, and there a row
#: flagged once reads UNCONFIRMED or UNCHECKED, not SLOWER: counting only
#: SLOWER would let a row slow in runs 1 and 3 pass on run 3.
FLAGGED = ("SLOWER", "UNCONFIRMED", "UNCHECKED")


def confirm(result: dict, prior: dict) -> dict:
    """This run's verdicts, held against a first run of the same pair.

    A SLOWER row stands only when the first run (`prior`, its ``rows``)
    also flagged it -- SLOWER, or UNCONFIRMED or UNCHECKED when the first
    run was itself a confirm run (`FLAGGED`); then it carries
    ``confirmed``. SLOWER now but TIE, FASTER or UNSETTLED then is
    UNCONFIRMED, which passes: a chance crossing of the
    tolerance does not repeat on the same row. A row this run measured that
    the first did not has nothing to confirm it, so it keeps its verdict.

    A row the first run read SLOWER that this run did not measure (a rerun
    narrowed with ``BENCH_ARGS`` to other components) is UNCHECKED, which
    fails. Every other row only the first run measured keeps its first
    verdict, so the table is the whole suite either way.

    >>> first = {
    ...     "noise": {"verdict": "SLOWER"},
    ...     "real": {"verdict": "SLOWER"},
    ...     "skipped": {"verdict": "SLOWER"},
    ...     "kept": {"verdict": "TIE", "ratio": 1.0},
    ... }
    >>> now = {
    ...     "noise": {"verdict": "TIE", "ratio": 1.0},
    ...     "real": {"verdict": "SLOWER", "ratio": 1.1},
    ...     "fresh": {"verdict": "SLOWER", "ratio": 1.1},
    ... }
    >>> r = confirm(now, first)
    >>> {k: v["verdict"] for k, v in sorted(r.items())}
    ... # doctest: +NORMALIZE_WHITESPACE
    {'fresh': 'SLOWER', 'kept': 'TIE', 'noise': 'TIE', 'real': 'SLOWER',
     'skipped': 'UNCHECKED'}
    >>> r["real"]["confirmed"]
    True
    >>> confirm({"x": {"verdict": "SLOWER"}}, {"x": {"verdict": "TIE"}})["x"][
    ...     "verdict"
    ... ]
    'UNCONFIRMED'
    >>> twice = {"x": {"verdict": "UNCHECKED"}}  # flagged by a confirm run
    >>> again = confirm({"x": {"verdict": "SLOWER"}}, twice)
    >>> again["x"]["verdict"]
    'SLOWER'
    """
    out = {}
    for row, then in prior.items():
        if row in result:
            continue
        if then["verdict"] == "SLOWER":
            out[row] = {**then, "verdict": "UNCHECKED"}
        else:
            out[row] = then
    for row, v in result.items():
        then = prior.get(row, {}).get("verdict")
        if v["verdict"] == "SLOWER" and then in FLAGGED:
            out[row] = {**v, "confirmed": True}
        elif v["verdict"] == "SLOWER" and then is not None:
            out[row] = {**v, "verdict": "UNCONFIRMED", "first": then}
        else:
            out[row] = v
    return dict(sorted(out.items()))


def judge(samples: dict, renames: dict) -> tuple:
    """Both suites' verdicts, rows under today's IDs: (result, problems).

    >>> c = {"benchmarks": [{"name": "old::x", "stats": {"min": 1.0}}]}
    >>> d = {"benchmarks": [{"name": "new::x", "stats": {"min": 1.0}}]}
    >>> s = {"A": {"c": [c] * 3, "py": []}, "B": {"c": [d] * 3, "py": []}}
    >>> r, bad = judge(s, {"c:old": "c:new"})
    >>> r["c:new::x"]["verdict"], r["c:new::x"]["alias_from"], bad
    ('TIE', 'c:old::x', [])
    """
    result: dict = {}
    problems: list = []
    for suite in ("c", "py"):
        a = best_rounds(samples["A"][suite], suite)
        b = best_rounds(samples["B"][suite], suite)
        a, b, governed, bad = apply_renames(a, b, renames)
        problems += bad
        result.update(pair_governed(compare(a, b), governed))
    return result, problems


def select_samples(
    samples: dict,
    keep: set,
    renames: dict,
    c_all: set,
    py_all: set,
    row: str = "",
) -> dict:
    """Each pass's snapshots cut to the rows the selection owns.

    This runs BEFORE `judge`, so the missing-row check, the verdicts, the
    table, the JSON and the exit code all see only the selection's rows. A
    keep test is `bench_select.owns`, the one predicate `make bench` uses:
    the owner must be kept, and a ROW names one row, so a sibling row of the
    same unit is dropped although the unit ran. Ids are canonical (`canon`),
    so a renamed family's A row matches. A benchmark with no name cannot be
    owned by anything, and is dropped.

    >>> s = {
    ...     "A": {
    ...         "c": [{"benchmarks": [{"name": "w::a"}, {"name": "z::b"}]}],
    ...         "py": [],
    ...     }
    ... }
    >>> cut = select_samples(s, {"w"}, {}, {"w", "z"}, set())
    >>> [b["name"] for b in cut["A"]["c"][0]["benchmarks"]]
    ['w::a']
    """
    out: dict = {}
    for side, suites in samples.items():
        out[side] = {}
        for suite, snaps in suites.items():
            kind = "c" if suite == "c" else "python"
            cut = []
            for snap in snaps:
                rows = []
                for b in snap.get("benchmarks", []):
                    if not b.get("name"):
                        continue
                    if bsel.owns(
                        row_id(kind, b), keep, row, c_all, py_all, renames
                    ):
                        rows.append(b)
                cut.append({**snap, "benchmarks": rows})
            out[side][suite] = cut
    return out


def empty_selection(label: str, judged: int) -> str | None:
    """Why a selection that judged no rows is an error, or None.

    A selection whose rows the passes never produced must not read as a pass
    with zero rows; that is what a renamed or moved group would look like.

    >>> empty_selection("GROUP=box-c", 0)
    'bench-ab: GROUP=box-c judged no row the passes measured; nothing passed'
    >>> empty_selection("GROUP=box-c", 88) is None
    True
    """
    if judged:
        return None
    return (
        f"bench-ab: {label} judged no row the passes measured; nothing passed"
    )


def same_run(prior: dict, ours: tuple) -> bool:
    """Whether a first run (`prior`, its JSON) measured this same run.

    `ours` is (A, B, build, selection, mode): the one key a confirm run must
    match. A JSON without a ``selection`` was a whole-suite run, and one
    without a ``mode`` a sequential one. Mode is in the key because a
    sequential verdict is a min over passes and a parallel one a median of
    paired ratios: a row confirmed across the two is not confirmed at all.

    >>> sel = {"group": "box-c", "row": ""}
    >>> p = {
    ...     "a": "x",
    ...     "b": "y",
    ...     "build": "portable",
    ...     "selection": sel,
    ...     "mode": "parallel",
    ... }
    >>> same_run(p, ("x", "y", "portable", sel, "parallel"))
    True
    >>> same_run(p, ("x", "y", "portable", sel, "sequential"))
    False
    >>> same_run(
    ...     {"a": "x", "b": "y", "build": "portable"},
    ...     ("x", "y", "portable", sel, "sequential"),
    ... )
    False
    >>> same_run(
    ...     {"a": "x", "b": "y", "build": "portable"},
    ...     ("x", "y", "portable", {"group": "", "row": ""}, "sequential"),
    ... )
    True
    """
    theirs = (
        prior.get("a"),
        prior.get("b"),
        prior.get("build"),
        prior.get("selection") or {"group": "", "row": ""},
        prior.get("mode", "sequential"),
    )
    return theirs == ours


def _spread(v: dict) -> float:
    """The wider side's max - min over its min."""
    return max(v["spread_a"] / v["a"], v["spread_b"] / v["b"])


def render(result: dict) -> str:
    """A fixed-width table, one row per benchmark, times in microseconds.

    ``A us``, ``B us`` and ``B/A`` are the mins. ``median`` is B/A of the
    medians, and ``spread`` the wider side's (max - min) / min.

    >>> table = render({"x": verdict([1e-6, 1.1e-6], [2e-6, 2e-6])})
    >>> print(table)  # doctest: +NORMALIZE_WHITESPACE
    row  A us  B us  B/A   median spread tol us verdict
    x    1.000 2.000 2.000 1.905  10.0%  0.100  SLOWER
    """
    head = (
        "row",
        "A us",
        "B us",
        "B/A",
        "median",
        "spread",
        "tol us",
        "verdict",
    )
    lines = []
    for key, v in result.items():
        # A renamed row names what A measured it as, so the pairing is in
        # the verdict table and not only in the rename line above it.
        row = f"{key} <- {v['alias_from']}" if v.get("alias_from") else key
        if "ratio" in v:
            lines.append(
                (
                    row,
                    f"{v['a'] * 1e6:.3f}",
                    f"{v['b'] * 1e6:.3f}",
                    f"{v['ratio']:.3f}",
                    # a row carried from a first run of before #4158 has none
                    f"{v['median']:.3f}" if "median" in v else "",
                    f"{_spread(v):.1%}",
                    f"{v['tol'] * 1e6:.3f}",
                    v["verdict"],
                )
            )
        else:
            lines.append((row, *[""] * (len(head) - 2), v["verdict"]))
    widths = [max(len(r[i]) for r in [head, *lines]) for i in range(len(head))]
    fmt = "  ".join(f"{{:<{w}}}" for w in widths)
    return "\n".join(fmt.format(*r).rstrip() for r in [head, *lines])


def dirty_head(ref: str, commit: str) -> str:
    """Why `ref` cannot be measured as named, or "" if it can.

    A worktree is checked out from the COMMIT, so `B=HEAD` with uncommitted
    changes measures the committed tree and silently drops the edit
    (#2771). Refuse only a ref SPELLED as the checkout (``HEAD`` or ``@``)
    whose tracked files differ from it. A branch name or a sha names a
    commit, and means it even when it is HEAD's: `A=main` on a dirty main
    is a fair question. Untracked files are not part of a build.

    >>> dirty_head("main", "abc1234")  # a name, not the checkout: no git
    ''
    """
    if ref not in ("HEAD", "@"):
        return ""
    head = subprocess.run(
        ["git", "rev-parse", "--short", "HEAD"],
        cwd=REPO,
        text=True,
        capture_output=True,
    ).stdout.strip()
    if commit != head:
        return ""
    dirty = subprocess.run(
        ["git", "status", "--porcelain", "--untracked-files=no"],
        cwd=REPO,
        text=True,
        capture_output=True,
    ).stdout.strip()
    if not dirty:
        return ""
    return (
        f"{ref} is the checkout's HEAD ({commit}) and its tracked files "
        "have uncommitted changes, which a worktree would not see: commit "
        "them, or name the commit you mean"
    )


def _resolve(ref: str) -> str:
    r = subprocess.run(
        ["git", "rev-parse", "--short", "--verify", f"{ref}^{{commit}}"],
        cwd=REPO,
        text=True,
        capture_output=True,
    )
    if r.returncode != 0:
        raise SystemExit(f"bench-ab: {ref!r} names no commit")
    return r.stdout.strip()


def fixed_tmp_hits(commit: str) -> list:
    """The fixed ``/tmp/`` literals in `commit`'s benchmark sources.

    A parallel run starts its passes at once across the two trees, so a
    benchmark that writes a fixed ``/tmp/`` file shares that file with its
    own concurrent copies (#3640). Each side is scanned before anything is
    built, and a hit refuses the run by name. The scan is
    ``check_fixed_tmp_paths.find_fixed_tmp_paths``, the one
    ``make lint-fixed-tmp-paths`` runs; this only gives it a tree.

    The worktree does not exist yet, so the commit's benchmark sources --
    the directories the scanner's own ``SCAN`` names, nothing else -- are
    read out of git with ``git archive`` into a temporary directory, which
    is removed on return. Only the directories the commit has are asked
    for: ``git archive`` treats a pathspec that matches nothing as fatal,
    and an older A may predate one of them.

    Parameters
    ----------
    commit : str
        A commit in `REPO`.

    Returns
    -------
    list of str
        ``"relpath:line"`` per hit, sorted; empty when the commit is clean.
    """
    files = subprocess.run(
        ["git", "ls-tree", "-r", "--name-only", commit],
        cwd=REPO,
        capture_output=True,
        text=True,
    ).stdout.splitlines()
    # fnmatch's * crosses "/", so "src/doppler/*/benchmarks/*" matches any
    # file under any module's benchmarks, as the pathspec glob does.
    spec = [
        f":(glob){top}/**"
        for top, _ in SCAN
        if any(fnmatch.fnmatch(f, f"{top}/*") for f in files)
    ]
    if not spec:
        return []
    arc = subprocess.run(
        ["git", "archive", "--format=tar", commit, "--", *spec],
        cwd=REPO,
        capture_output=True,
    )
    if arc.returncode != 0:
        raise SystemExit(
            f"bench-ab: could not read {commit}'s benchmark sources: "
            + arc.stderr.decode(errors="replace").strip()
        )
    with tempfile.TemporaryDirectory(prefix="doppler-bench-ab-scan-") as d:
        subprocess.run(["tar", "-x", "-C", d], input=arc.stdout, check=True)
        return find_fixed_tmp_paths(d)


def _run_meta(commits, args, mode, plan, build_seconds, classes) -> dict:
    """The fields every JSON record of a run carries, measured or refused.

    >>> _run_meta(
    ...     {"A": "a", "B": "b"},
    ...     type(
    ...         "N",
    ...         (),
    ...         {"k": 5, "build": "portable", "group": "", "row": ""},
    ...     ),
    ...     "sequential",
    ...     None,
    ...     0.0,
    ...     None,
    ... )["k"]
    5
    """
    return {
        "a": commits["A"],
        "b": commits["B"],
        "k": args.k,
        "build": args.build,
        # The confirm key (`same_run`) reads this beside a, b, build and mode.
        "selection": {"group": args.group, "row": args.row},
        "mode": mode,
        "build_seconds": None if plan is None else round(build_seconds, 1),
        "classes": classes,
        # pair_schedule numbers passes from 0; the record, like passes[].pass
        # and the timing record, from 1.
        "schedule": None
        if plan is None
        else [[[i + 1, *rest] for i, *rest in wave] for wave in plan],
    }


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("a", help="the baseline ref")
    ap.add_argument("b", help="the candidate ref")
    ap.add_argument("-k", type=int, default=5, help="passes per side")
    ap.add_argument(
        "--build",
        choices=sorted(BUILD_ARGS),
        default="portable",
        help="the flags BOTH sides build at",
    )
    ap.add_argument(
        "--parallel",
        action="store_true",
        help="run A and B at the same time, each on its own physical core "
        "of one class, and judge each pass's B / A ratio (see judge_paired)",
    )
    ap.add_argument("--json", help="also write the result here")
    ap.add_argument(
        "--group",
        default="",
        help="judge only this group's rows (GROUP= in make bench-ab)",
    )
    ap.add_argument(
        "--row",
        default="",
        help="judge only this one row (ROW= in make bench-ab)",
    )
    ap.add_argument(
        "--confirm",
        metavar="FIRST_JSON",
        help="a first run's --json of the same A and B: a row then fails "
        "only if it is SLOWER in both runs (#2984)",
    )
    args = ap.parse_args(argv)
    if args.group and args.row:
        ap.error("--group and --row are one selection; give one")
    selection = {"group": args.group, "row": args.row}
    keep = None
    label = "the whole suite"
    if args.group or args.row:
        got = bsel.selection_keep(args.group, args.row, bg.load())
        if got is None:
            return 2
        keep, label = got[0], got[1]
    # The table in THIS checkout: a branch that renames a family declares
    # the rename in the same commit.
    renames = read_renames(REPO)
    if args.k < 3:
        # The band is second-best minus best. At K = 2 that is max - min,
        # which one slow pass widens enough to hide a regression (#2771).
        print(
            "bench-ab: K must be at least 3, or one outlier pass sets the band"
        )
        return 2
    if args.parallel and args.k < PARALLEL_MIN_K:
        # The paired band drops the lowest and highest ratio only from
        # PARALLEL_MIN_K passes on (paired_band). Below that the band is the
        # whole range, and one outlier pass makes a 50% slowdown a TIE.
        print(
            f"bench-ab: --parallel needs K of at least {PARALLEL_MIN_K}: the "
            "paired band drops one outlier pass only from there, and below "
            "it one outlier sets the band"
        )
        return 2

    mode = "parallel" if args.parallel else "sequential"
    commits = {"A": _resolve(args.a), "B": _resolve(args.b)}
    prior = None
    if args.confirm:
        with open(args.confirm) as fh:
            prior = json.load(fh)
        # The rerun confirms THIS pair at THESE flags. A first run of other
        # commits, or another build, says nothing about it and would clear
        # a row it never measured. K may differ: it only sets the band.
        ours = (commits["A"], commits["B"], args.build, selection, mode)
        if not same_run(prior, ours):
            print(
                f"bench-ab: {args.confirm} was measured with "
                f"{prior.get('a')} against {prior.get('b')} "
                f"({prior.get('build')} build, selection "
                f"{prior.get('selection') or 'whole suite'}, "
                f"{prior.get('mode', 'sequential')}), not "
                f"{ours[0]} against {ours[1]} ({ours[2]} build, selection "
                f"{selection if args.group or args.row else 'whole suite'}, "
                f"{mode}); a confirm run must match all of it"
            )
            return 2
        if "rows" not in prior:
            # A refused run (a build moved mid-measurement) keeps its
            # passes but renders no verdict, so it has no rows to confirm.
            print(
                f"bench-ab: {args.confirm} is a refused run's record and "
                "holds no verdict to confirm; rerun without CONFIRM="
            )
            return 2
    for ref in (args.a, args.b):
        why = dirty_head(ref, _resolve(ref))
        if why:
            print(f"bench-ab: {why}")
            return 2
    print(
        f"A = {args.a} ({commits['A']}), B = {args.b} ({commits['B']}), "
        f"K = {args.k}, {args.build} build, {mode}",
        flush=True,
    )
    # Both sides run under the same conditions, interleaved, so drift
    # cancels; an unready machine widens the bands rather than biasing
    # one side. Say so instead of refusing.
    for p in machine_not_ready():
        print(f"  warning: {p} (the bands will be wider)")

    classes = None
    plan = None
    if args.parallel:
        lacks = parallel_unsupported()
        if lacks:
            print(
                "bench-ab: --parallel refused: this platform has no "
                f"{', '.join(lacks)}, which the mode needs to pin, stop and "
                "kill each pass. Run without PARALLEL=1"
            )
            return 2
        classes = cpu_classes()
        pairs = class_pairs(classes)
        if not classes:
            print(
                "bench-ab: --parallel refused: no core class could be read "
                "from cpufreq. A machine or container without cpufreq has no "
                "classes to pair within, so it cannot run this mode"
            )
            return 2
        if not pairs:
            print(
                "bench-ab: --parallel needs two physical cores of one core "
                f"class; this machine has {len(classes)} class(es) and "
                f"{sum(map(len, classes))} CPU(s)"
            )
            return 2
        plan = pair_schedule(args.k, pairs)
        print(
            f"parallel: {len(pairs)} pair(s), each two physical cores of one "
            "class:"
        )
        for i, (cls, x, y) in enumerate(pairs):
            print(f"  pair {i}: class {cls}, cpus {x} and {y}")
        # Before either side builds: a benchmark that writes a fixed /tmp/
        # path collides with its own concurrent copies (#3640).
        hits = {side: fixed_tmp_hits(commits[side]) for side in "AB"}
        if hits["A"] or hits["B"]:
            for side in "AB":
                for where in hits[side]:
                    print(
                        f"bench-ab: {side} ({commits[side]}) names a fixed "
                        f"/tmp/ path: {where}"
                    )
            print(
                "bench-ab: --parallel refused: concurrent passes would share "
                "that file, so nothing was measured. Run without --parallel, "
                "or make the path per-process (#3640)"
            )
            return 2
    wts = {}
    passes = []
    samples = {s: {"py": [], "c": []} for s in ("A", "B")}
    # Sequential passes run in bench-ab's own process group and stop with
    # it, as on main; parallel ones do not (see StopSignals).
    stops = StopSignals.install() if plan is not None else None
    try:
        # Every build finishes before the first timed pass: a build runs
        # unpinned, and while it ran it would load the cores a pass measures.
        built = time.monotonic()
        # One checkout per commit, each built once here. Every pass runs in
        # its side's tree, under its own snapshot tag. The path is recorded
        # before its build starts, so a stop during the build removes it;
        # a parallel build leads its own session, killed whole on a stop.
        for side in "AB":
            wts[side] = worktree_path(side)
            setup_worktree(
                args.build,
                commits[side],
                wt=wts[side],
                cmake_args=BUILD_ARGS[args.build],
                own_session=plan is not None,
            )
        build_seconds = time.monotonic() - built
        # The proof that each tree is built once: its build outputs now, and
        # again after the last pass (below). Any move fails the run. It is
        # the parallel mode's, whose passes run make bench concurrently in
        # one tree; a sequential run is main's, unchanged.
        before = None
        if plan is not None:
            print(
                f"builds: 2 checkout(s) in {build_seconds:.0f} s",
                flush=True,
            )
            before = {side: build_manifest(wts[side]) for side in "AB"}
        if plan is None:
            cpus = fastest_cpus()
            # Where each pass's time went (#3649), beside bench-interleaved's
            # records under build/bench-runs/, rewritten after every pass.
            timing = {
                "A": commits["A"],
                "B": commits["B"],
                "pinned_cpus": cpus,
                "passes": [],
            }
            for i in range(args.k):
                for side in ("A", "B") if i % 2 == 0 else ("B", "A"):
                    print(f"pass {i + 1}/{args.k} [{side}] ...", flush=True)
                    t = {"pass": i + 1, "side": side}
                    py, c = bench_once(wts[side], cpus, timing=t)
                    timing["passes"].append(t)
                    write_timing(
                        timing_path(f"ab-{commits['A']}-{commits['B']}"),
                        timing,
                    )
                    samples[side]["py"].append(py)
                    samples[side]["c"].append(c)
        else:
            # Where each pass's time went (#3649), as the sequential path
            # records it: one entry per pass and side, rewritten after every
            # wave, so an interrupted run keeps what it measured.
            timing = {
                "A": commits["A"],
                "B": commits["B"],
                "mode": "parallel",
                "passes": [],
            }
            with ThreadPoolExecutor(max_workers=2 * len(pairs)) as pool:
                for wave in plan:
                    recs, jobs, times = [], [], []
                    for i, p, cls, ca, cb in wave:
                        print(
                            f"pass {i + 1}/{args.k} [A cpu {ca} | B cpu {cb}, "
                            f"pair {p}, class {cls}] ...",
                            flush=True,
                        )
                        rec = {
                            "pass": i + 1,
                            "pair": p,
                            "cls": cls,
                            "cpu": {"A": ca, "B": cb},
                        }
                        passes.append(rec)
                        for side, cpu in (("A", ca), ("B", cb)):
                            # Not `label`: that names the selection, and is
                            # printed with the judged count after the passes.
                            job = f"pass {i + 1} side {side} cpu {cpu}"
                            t = {"pass": i + 1, "side": side, "cpu": cpu}
                            times.append(t)
                            recs.append((rec, side))
                            jobs.append(
                                (job, _pass_job(wts[side], cpu, i, timing=t))
                            )
                    # A wave ends with its slowest pass, or with its first
                    # failure, which stops the rest (run_wave): the next wave
                    # must not start while this one still runs.
                    for (rec, side), (py, c) in zip(
                        recs, run_wave(pool, jobs)
                    ):
                        rec[side] = {"py": py, "c": c}
                    timing["passes"] += times
                    write_timing(
                        timing_path(f"ab-par-{commits['A']}-{commits['B']}"),
                        timing,
                    )
        if plan is not None:
            after = {side: build_manifest(wts[side]) for side in "AB"}
    except StopSignalError:
        pass  # stops.signum has it; reported once the worktrees are gone
    finally:
        # A stop arriving now is recorded, not raised: the removal finishes.
        with held(deliver=False):
            left = _remove_worktrees(wts, own_session=plan is not None)
        for wt in left:
            print(f"bench-ab: worktree not removed: {wt}")
        if stops is not None:
            stops.restore()
    if stops is not None and stops.signum is not None:
        print(
            f"bench-ab: stopped by signal {stops.signum}: every build and "
            "pass still running was killed and "
            + (
                f"{len(left)} worktree(s) remain, named above"
                if left
                else "the worktrees removed"
            )
            + "; nothing was judged"
        )
        return 128 + stops.signum

    if plan is not None:
        split = {side: proof_split(before[side], after[side]) for side in "AB"}
        outputs = {side: split[side][0] for side in "AB"}
        scans = {side: split[side][1] for side in "AB"}
        print(
            f"build proof: {len(before['A'])} file(s) in A and "
            f"{len(before['B'])} in B, "
            f"{len(outputs['A']) + len(outputs['B'])} moved, "
            f"{len(scans['A']) + len(scans['B'])} depend-scan file(s) "
            "rewritten"
        )
        if outputs["A"] or outputs["B"]:
            for side in "AB":
                for name in outputs[side]:
                    print(f"bench-ab: build output moved in {side}: {name}")
            print(
                "bench-ab: a build ran during the measurement, so the passes "
                "are not one built tree's; the run is refused"
            )
            # A refused run keeps what it measured, so its passes are not
            # thrown away with the log. No verdict is rendered for it.
            if args.json:
                write_timing(
                    args.json,
                    {
                        **_run_meta(
                            commits, args, mode, plan, build_seconds, classes
                        ),
                        "refused": True,
                        "moved": outputs,
                        "depend_scan_rewritten": scans,
                        "passes": passes,
                    },
                )
            return 1

    # One selection for both modes. A parallel run's passes are laid out as
    # a sequential run's samples, pass by pass in order, so the same
    # select_samples cuts them; the cut is written back into each pass for
    # judge_paired. The produced count, the empty-selection error and the
    # judged count are then the same lines in either mode.
    if plan is not None:
        samples = {
            side: {
                suite: [rec[side][suite] for rec in passes]
                for suite in ("py", "c")
            }
            for side in ("A", "B")
        }
    c_all, py_all = set(bg.c_units()), set(bg.python_units())
    produced = len(best_rounds(samples["A"]["c"], "c")) + len(
        best_rounds(samples["A"]["py"], "py")
    )
    if keep is not None:
        samples = select_samples(
            samples, keep, renames, c_all, py_all, row=args.row
        )
        if plan is not None:
            for i, rec in enumerate(passes):
                for side in ("A", "B"):
                    for suite in ("py", "c"):
                        rec[side][suite] = samples[side][suite][i]
    if plan is None:
        result, problems = judge(samples, renames)
    else:
        result, problems = judge_paired(passes, renames, args.k)
    print(
        f"bench-ab: the passes measured {produced} rows (A); {label} judged "
        f"{len(result)}"
    )
    gone = empty_selection(label, len(result)) if keep is not None else None
    if gone:
        print(gone)
        return 1
    aliases = {
        v["alias_from"]: k for k, v in result.items() if v.get("alias_from")
    }
    olds = {a.partition("::")[0] for a in aliases}
    for old in sorted(olds & set(renames)):
        print(
            f"rename in force (benchmarks/renames.toml): A {old}::<row> "
            f"is B {renames[old]}::<row>"
        )
    # A row entry (#3671) renames one row, not its family.
    for a, now in sorted(aliases.items()):
        if a.partition("::")[0] not in renames:
            print(
                f"rename in force (benchmarks/renames.toml): A {a} is B {now}"
            )
    if problems and plan is None:
        for p in problems:
            print(f"bench-ab: {p}")
        return 1
    # A parallel run's problems (a row a pass dropped) fail it too, but only
    # after its table and JSON: K passes of measurement are not thrown away
    # with the refusal, and the table's n column shows the short row.
    if not any("ratio" in v for v in result.values()):
        threaded = sum(v["verdict"] == THREADED for v in result.values())
        one_side = len(result) - threaded
        if threaded:
            print(
                f"bench-ab: {threaded} row(s) judged for {label} declare "
                "threads=, which the parallel mode does not time (one CPU "
                "per pass); run them without PARALLEL=1"
            )
        if one_side or not result:
            print(
                "bench-ab: no row was measured on both sides"
                + (f" ({one_side} ran on one side only)" if one_side else "")
            )
        for p in problems:
            print(f"bench-ab: {p}")
        return 1
    if prior is not None:
        result = confirm(result, prior["rows"])
        print(f"confirming against {args.confirm}: a row fails only if it")
        print("is SLOWER in both runs, or flagged then and not rerun")
    if plan is None:
        print(render(result))
    else:
        print(render_paired(result, len(classes)))
    if args.json:
        write_timing(
            args.json,
            {
                **_run_meta(commits, args, mode, plan, build_seconds, classes),
                "passes": None
                if plan is None
                else [
                    {
                        k: v
                        for k, v in rec.items()
                        if k in ("pass", "pair", "cls", "cpu")
                    }
                    for rec in passes
                ],
                "renames": renames,
                "rows": result,
                **({} if plan is None else {"problems": problems}),
            },
        )
    bad = failures(result)
    counts = {
        v: sum(r["verdict"] == v for r in result.values())
        for v in (
            "FASTER",
            "TIE",
            UNSETTLED,
            "UNCONFIRMED",
            "SLOWER",
            "UNCHECKED",
            "MISSING",
            "UNPAIRED",
            THREADED,
            "NEW",
        )
    }
    print(", ".join(f"{n} {v.lower()}" for v, n in counts.items() if n))
    if problems:
        for p in problems:
            print(f"bench-ab: {p}")
        print(f"bench-ab: the run fails on {len(problems)} problem(s)")
        return 1
    if bad:
        print(f"bench-ab: B fails on {len(bad)} row(s): {', '.join(bad)}")
        if prior is None and any(
            result[r]["verdict"] == "SLOWER" for r in bad
        ):
            first = args.json or "first.json"
            kept = "" if args.json else f" (this run kept none: JSON={first})"
            print(
                "bench-ab: one run cannot tell a SLOWER row from noise; "
                f"rerun with CONFIRM={first}{kept}, and only a row SLOWER "
                "in both runs fails"
            )
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
