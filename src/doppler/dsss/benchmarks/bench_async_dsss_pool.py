"""Benchmark for Ccsds415Pool: the Python face of the five pool rows of
``native/benchmarks/async_dsss_pool/bench_async_dsss_pool_core.c`` at the
CCSDS 415.1-B-1 point, one carrier at a time.

Run: make bench-python PYTEST_BENCH_DIRS=src/doppler/dsss/benchmarks
     PYTEST_SELECT='-k async_dsss_pool'

A failed check here fails this file's pytest run, and ``jm bench`` then
refuses the whole pass (``bench_interleaved.py`` raises before it reads the
JSON); the JSON written beside it still holds the row. A push that leaves
steady state inside the window refuses the row here at that push, where the
C row skips it and keeps pushing (the ``AIR_ITERS`` comment in
``bench_async_dsss_pool_core.c`` states that rule), so a Python pool row can
refuse where its C row records.

The point (see ``bench_async_dsss_receiver.py``): a 1,023-chip Gold code,
11 MSa/s in, 3,000 symbols a second, 2.2 and 2.8 GHz. Each row is named as
its C row, ``push[415.1,<fc>,<row>]``:

- ``K=0,n=1,threads=1``: one pooled receiver, noise alone.
- ``K=9,threads=1|4|8``: ten receivers, nine emitters held and the tenth
  receiver idle, so the search runs every period, on that many threads.
- ``K=10,no-search,threads=1``: ten receivers, all ten held, so no receiver
  is idle and the search does not run, by design.

**Steady state is the C rule, one push at a time.** A push is timed only
when the pool holds the set of emitters the row expects: every tracking
receiver sits within 150 Hz of a different emitter's Doppler, and every
emitter is held by exactly one receiver. That set is the same as the push
before it, nothing has been released since, and it has been held for two
pushes. The search's period count advanced by exactly what the row expects
on that push: the periods fed when a receiver is idle, 0 when none is. The
untimed warm-up runs until the first push that holds the set, and the row is
refused if the set is not held within 80 pushes. The timed pushes are the
ITERS (10) steady pushes after that, the C rows' AIR_ITERS, and the first of
them is the push the C bench times first. Every timed push is checked after
it runs, and a push that leaves steady state refuses the row.

The stimulus is :class:`~doppler.dsss.benchmarks._async_stimulus.Scene`: the
K emitters, held at fixed Dopplers, and the design noise, streamed a push at
a time and built outside the timed call. The span -1,450 to +1,350 Hz is the
range :func:`_dopplers` spreads over; the emitters themselves sit at
-1,334.9 to +1,154.0 Hz for K=9, since the formula places each at
``(j + 0.37) / k`` of the span.
"""

import numpy as np
import pytest

from doppler.ccsds import ccsds415_chip_rate
from doppler.dsss import Ccsds415Pool
from doppler.dsss.benchmarks._async_stimulus import (
    CODE,
    FS_415,
    SF,
    Scene,
    code_period_samples,
)
from doppler.wfm import Ccsds415Frame

ITERS = 10  # timed pushes, as the C rows' AIR_ITERS (see the warm-up below)
#: The controller steps on whole groups of code periods
#: (DP_ASYNC_DSSS_POOL_PERIODS_PER_JOIN in the C header): the search is fed a
#: group at a time, so a push fed 40 periods searches 32 and holds 8.
PERIODS_PER_GROUP = 16
MAX_WARMUP_PUSHES = 80  # the steady state is refused past this
TOL_HZ = 150.0  # a tracked Doppler is matched within this of an emitter's
SPAN_LO_HZ, SPAN_HI_HZ = -1450.0, 1350.0  # the emitters' spread, held
NOISE_SEED = 8807  # the C twin's seed for these rows
TRACKING = 2  # the pool's receiver state for a held signal
IDLE = 3  # the pool's receiver state for a free one

CARRIERS = {"2.2GHz": 2.2e9, "2.8GHz": 2.8e9}
#: Each row's name suffix, emitters K, receivers n and threads: the C rows'
#: table, row for row.
ROWS = {
    "K=0,n=1,threads=1": (0, 1, 1),
    "K=9,threads=1": (9, 10, 1),
    "K=9,threads=4": (9, 10, 4),
    "K=9,threads=8": (9, 10, 8),
    "K=10,no-search,threads=1": (10, 10, 1),
}


def _dopplers(k):
    """Emitter j's Doppler, Hz: spread over the span at the C twin's spacing,
    ``f_lo + (f_hi - f_lo) * (j + 0.37) / k``, and held."""
    return [
        SPAN_LO_HZ + (SPAN_HI_HZ - SPAN_LO_HZ) * ((j + 0.37) / k)
        for j in range(k)
    ]


def _held(pool, dopplers, n_rx):
    """The set of emitters the pool holds, as one flag each, or None when it
    holds anything the row does not expect (the C twin's air_holds).

    A tracking receiver must sit within TOL_HZ of an emitter no other
    receiver has claimed; any tracking receiver that matches none is a
    ghost, a sidelobe or a duplicate, and the set is refused. Every emitter
    must be held once.
    """
    held = [False] * len(dopplers)
    n = 0
    for i in range(n_rx):
        st = pool.status(i)
        if st.state != TRACKING:
            continue
        match = next(
            (
                j
                for j, f in enumerate(dopplers)
                if not held[j] and abs(st.doppler_hz - f) < TOL_HZ
            ),
            None,
        )
        if match is None:
            return None
        held[match] = True
        n += 1
    if n != len(dopplers):
        return None
    return tuple(held)


class _Steady:
    """The C bench's steady-state rule, applied after each push (its
    bench_on_air loop, one push at a time).

    Parameters
    ----------
    pool : Ccsds415Pool
        The pool being pushed.
    dopplers : list of float
        The emitters' Dopplers, Hz, held.
    n_rx : int
        Receivers in the pool; ``len(dopplers) < n_rx`` means one is idle,
        so the search is expected to run.
    period : int
        One code period at the input rate, samples: the search counts whole
        periods.
    """

    def __init__(self, pool, dopplers, n_rx, period):
        self.pool = pool
        self.dopplers = dopplers
        self.n_rx = n_rx
        self.period = period
        self.pushed = 0
        self.released = 0
        self.held_set = None
        self.settled = 0

    def observe(self, x_len, search_before):
        """Account one push of ``x_len`` samples.

        Returns
        -------
        steady : bool
            The push is in steady state: the held set the row expects, the
            same as the push before, nothing released since, and a settled
            push, with the search as the row expects.
        delta : int
            Periods the search advanced on this push.
        want : int
            The periods the row expects it to advance by.
        """
        group = PERIODS_PER_GROUP * self.period
        before = self.pushed
        self.pushed += x_len
        fed = PERIODS_PER_GROUP * (self.pushed // group - before // group)
        now = _held(self.pool, self.dopplers, self.n_rx)
        rel = (
            self.pool.released_duplicate
            + self.pool.released_ghost
            + self.pool.released_lost
        )
        holds = now is not None and rel == self.released
        self.released = rel
        if holds:
            self.settled = self.settled + 1 if now == self.held_set else 1
        else:
            self.settled = 0
        self.held_set = now
        # One rule for every row: the search runs every period a receiver is
        # idle, so a row with an idle receiver expects the periods fed, and a
        # row with none expects 0.
        want = fed if len(self.dopplers) < self.n_rx else 0
        delta = self.pool.search_periods - search_before
        return self.settled >= 2 and delta == want, delta, want


def _row(benchmark, name, fc, k, n_rx, threads):
    """Time one row's pushes at steady state, or refuse it."""
    pool = Ccsds415Pool(
        np.asarray(CODE, np.uint8),
        n_receivers=n_rx,
        carrier_freq_hz=fc,
        threads=threads,
        frame=Ccsds415Frame(),
    )
    assert pool.threads == threads, f"{name}: pool runs {pool.threads} threads"
    chip = ccsds415_chip_rate(fc)
    period = code_period_samples(fc)
    block = round(pool.coherent_bins * SF / chip * FS_415)  # the pool's dwell
    dopplers = _dopplers(k)
    src = Scene(fc, dopplers, NOISE_SEED)
    steady = _Steady(pool, dopplers, n_rx, period)

    # Untimed: push until the pool holds the row's set for one push, then
    # time from the next push on, which is the push the C bench times first
    # (its settled count reaches 2 there). Both faces leave the same pushes
    # untimed: the ones before the first holding push, and that push.
    for _ in range(MAX_WARMUP_PUSHES):
        search_before = pool.search_periods
        pool.push(src.next(block))
        steady.observe(block, search_before)
        if steady.settled == 1:
            break
    else:
        raise AssertionError(
            f"{name}: not in steady state within {MAX_WARMUP_PUSHES} pushes "
            "(the expected set held, nothing released, the search as the row "
            "expects)"
        )

    armed = {"search_before": None}

    def check(what):
        ok, delta, want = steady.observe(block, armed["search_before"])
        assert ok, (
            f"{name}: {what} left steady state (search advanced {delta}, "
            f"the row expects {want})"
        )

    def setup():
        # The previous timed push is checked here, outside the timer.
        if armed["search_before"] is not None:
            check("a timed push")
        armed["search_before"] = pool.search_periods
        return ((src.next(block),), {})

    benchmark.pedantic(
        lambda x: pool.push(x),
        setup=setup,
        rounds=ITERS,
        warmup_rounds=0,
    )
    check("the last timed push")
    if benchmark.stats:
        benchmark.extra_info["samples"] = block
        benchmark.extra_info["MSa_s"] = block / benchmark.stats["min"] / 1e6


@pytest.mark.parametrize(
    "row",
    ROWS,
    ids=[
        "K=0,n=1,threads=1",
        "K=9,threads=1",
        "K=9,threads=4",
        "K=9,threads=8",
        "K=10,no-search,threads=1",
    ],
)
@pytest.mark.parametrize("carrier", CARRIERS, ids=["2.2GHz", "2.8GHz"])
def test_bench_push(benchmark, carrier, row):
    """The Python face of push[415.1,<carrier>,<row>]: the pool's push, timed
    at steady state, refused otherwise."""
    k, n_rx, threads = ROWS[row]
    _row(
        benchmark,
        f"push[415.1,{carrier},{row}]",
        CARRIERS[carrier],
        k,
        n_rx,
        threads,
    )
