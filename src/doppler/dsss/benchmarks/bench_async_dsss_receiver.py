"""Benchmark for Ccsds415Receiver: the Python face of the two receiver rows
of ``native/benchmarks/async_dsss_receiver/bench_async_dsss_receiver_core.c``.

Run: make bench-python PYTEST_BENCH_DIRS=src/doppler/dsss/benchmarks
     PYTEST_SELECT='-k async_dsss_receiver'

The point is CCSDS 415.1-B-1: a 1,023-chip Gold code at the carrier times
31/21216 chips a second, 3,000 symbols a second, 11 MSa/s in, and a design
Es/N0 of 4 dB (38.77 dB-Hz). Two carriers, the band's ends, 2.2 and 2.8 GHz,
each a row of its own. One thread, the receiver's own; the rows set it
explicitly and assert it.

Two rows, each the Python face of the C row of the same regime:

- ``test_bench_steps_search`` is ``steps[search,415.1,<fc>]``: a receiver
  fed noise alone, one dwell (``coherent_bins`` code periods of input) a
  round. The row is recorded only if the receiver was still searching after
  every round and took every block fed.
- ``test_bench_steps_track`` is ``steps[track,415.1,<fc>]``: one emitter 1 kHz
  off and held; the receiver acquires and locks on its own, bounded at 3 s,
  then 65,536-sample rounds are timed with both locks up and no state change.

The stimulus is :class:`~doppler.dsss.benchmarks._async_stimulus.Scene`, the
one the pool rows and the search-period test stream through. Every block is
built outside the timed call, so each row times ``steps()`` alone.
"""

import numpy as np
import pytest

from doppler.ccsds import ccsds415_chip_rate
from doppler.dsss import Ccsds415Receiver
from doppler.dsss.benchmarks._async_stimulus import (
    CODE,
    FS_415,
    SF,
    SYM_415,
    Scene,
)

BLOCK = 65536  # samples a timed round of the tracking row
ITERS = 20  # timed rounds, after one untimed warm-up round
MAX_LOCK_S = 3.0  # the lock is waited for this long, untimed
TRACK_DOPPLER_HZ = -1000.0  # the emitter's Doppler, held
NOISE_SEED = 7919  # the C twin's seed for these rows

CARRIERS = {"2.2GHz": 2.2e9, "2.8GHz": 2.8e9}


def _receiver(fc):
    rx = Ccsds415Receiver(np.asarray(CODE, np.uint8), carrier_freq_hz=fc)
    # One thread: the receiver's speed goal, and the C rows' setting.
    rx.set_threads(1)
    assert rx.threads == 1, "the row is one-thread by construction"
    return rx


def _rate(benchmark, n):
    if benchmark.stats:
        # MIN, not mean: the least-disturbed observation, per
        # docs/dev/contributing/benchmarking.md. ``n`` is the samples one
        # timed call takes.
        benchmark.extra_info["samples"] = n
        benchmark.extra_info["MSa_s"] = n / benchmark.stats["min"] / 1e6


@pytest.mark.parametrize(
    "carrier", CARRIERS, ids=[f"{c}-threads=1" for c in CARRIERS]
)
def test_bench_steps_search(benchmark, carrier):
    """The Python face of steps[search,415.1,<fc>]: noise alone, one dwell a
    round, every round searched."""
    fc = CARRIERS[carrier]
    rx = _receiver(fc)
    block = round(rx.coherent_bins * SF / ccsds415_chip_rate(fc) * FS_415)
    noise = Scene(fc, [], NOISE_SEED)

    def run(x):
        rx.steps(x)
        # Checked after every round, not at the end: a receiver that locks
        # on noise and comes back would read as a search that never ran.
        assert rx.lifecycle == "searching", (
            f"{carrier}: left the search ({rx.lifecycle})"
        )
        assert rx.consumed == block, (
            f"{carrier}: took {rx.consumed} of {block} samples"
        )

    benchmark.pedantic(
        run,
        setup=lambda: ((noise.next(block),), {}),
        rounds=ITERS,
        warmup_rounds=1,
    )
    _rate(benchmark, block)


@pytest.mark.parametrize(
    "carrier", CARRIERS, ids=[f"{c}-threads=1" for c in CARRIERS]
)
def test_bench_steps_track(benchmark, carrier):
    """The Python face of steps[track,415.1,<fc>]: lock on the emitter, then
    time 65,536-sample rounds with both locks up and no state change."""
    fc = CARRIERS[carrier]
    rx = _receiver(fc)
    src = Scene(fc, [TRACK_DOPPLER_HZ], NOISE_SEED)

    # Acquisition is untimed and bounded at MAX_LOCK_S. The row is refused if
    # it does not lock: a receiver that never locks would time a search.
    fed = 0
    while fed < MAX_LOCK_S * FS_415 and not (rx.tracking and rx.locked):
        rx.steps(src.next(BLOCK))
        fed += BLOCK
    assert rx.tracking == 1 and rx.locked == 1, (
        f"{carrier}: no lock within {MAX_LOCK_S} s"
    )

    out = []
    benchmark.pedantic(
        lambda x: out.append(rx.steps(x)),
        setup=lambda: ((src.next(BLOCK),), {}),
        rounds=ITERS,
        warmup_rounds=1,
    )

    assert rx.tracking == 1 and rx.locked == 1, f"{carrier}: lost lock mid-row"
    # Counted from the calls that ran: pedantic's warm-up is one, and
    # ``--benchmark-disable`` makes one call, not ITERS + 1. A tracker that
    # stops emitting would time a no-op, so the symbols must be there.
    emitted = sum(o.size for o in out)
    expect = len(out) * BLOCK * SYM_415 / FS_415
    assert emitted == pytest.approx(expect, rel=0.02), (
        f"{carrier}: {emitted} symbols, expected about {expect:.0f}"
    )
    _rate(benchmark, BLOCK)
