"""Benchmark for Ccsds415Receiver: the Python face of the two receiver rows
of ``native/benchmarks/async_dsss_receiver/bench_async_dsss_receiver_core.c``.

Run: make bench-python PYTEST_BENCH_DIRS=src/doppler/dsss/benchmarks
     PYTEST_SELECT='-k async_dsss_receiver'

A failed check here fails this file's pytest run, and ``jm bench`` then
refuses the whole pass (``bench_interleaved.py`` raises before it reads the
JSON); the JSON written beside it still holds the row. The track rows also
refuse when the symbols emitted differ by more than 2% from the samples fed
at the symbol rate; the C track rows print their symbol-up count and do not
gate on it.

The point is CCSDS 415.1-B-1: a 1,023-chip Gold code at the carrier times
31/21216 chips a second, 3,000 symbols a second, 11 MSa/s in, and a design
Es/N0 of 4 dB (38.77 dB-Hz). Two carriers, the band's ends, 2.2 and 2.8 GHz,
each a row of its own. One thread, the receiver's own; the rows set it
explicitly and assert it.

Two rows, each the Python face of the C row of the same regime:

- ``test_bench_steps_search`` is ``steps[search,415.1,<fc>]``: a receiver
  fed noise alone, one dwell (``coherent_bins`` code periods of input) a
  round. The row is recorded only if the receiver was still searching after
  the last round, every sample fed was searched, and no hit was refused.
- ``test_bench_steps_track`` is ``steps[track,415.1,<fc>]``: one emitter 1 kHz
  off and held; the receiver acquires and locks on its own, bounded at 3 s,
  then 65,536-sample rounds are timed with both locks up and no state change.

The window is the same on both faces of each pair: ``WARMUP`` untimed calls,
then ``ITERS`` timed rounds, the C side's constants being
``TRACK_SETTLE`` and ``SPEC_ITERS`` (search) / ``ITERATIONS`` (track) in the
C bench. Each timed call is ``steps(x, out)`` with a preallocated ``out``, the
same call shape the C row times. Every block is built outside the timed call,
and every check runs after the rounds, as the C rows' ``searching()`` and
``tracking()`` do.

The stimulus is :class:`~doppler.dsss.benchmarks._async_stimulus.Scene`, the
one the pool rows and the search-period test stream through.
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
from doppler.wfm import Ccsds415Frame

BLOCK = 65536  # samples a timed round of the tracking row
ITERS = 10  # timed rounds, both rows, as the C rows' SPEC_ITERS / ITERATIONS
WARMUP = 2  # untimed calls before the timed rounds, as the C rows' settle
MAX_LOCK_S = 3.0  # the lock is waited for this long, untimed
TRACK_DOPPLER_HZ = -1000.0  # the emitter's Doppler, held
NOISE_SEED = 7919  # the C twin's seed for these rows

CARRIERS = {"2.2GHz": 2.2e9, "2.8GHz": 2.8e9}


def _receiver(fc):
    rx = Ccsds415Receiver(
        np.asarray(CODE, np.uint8), carrier_freq_hz=fc, frame=Ccsds415Frame()
    )
    # One thread: the receiver's speed goal, and the C rows' setting.
    rx.set_threads(1)
    assert rx.threads == 1, "the row is one-thread by construction"
    return rx


def _rate(benchmark, n):
    if benchmark.stats:
        # MIN, not mean: the least-disturbed observation, per
        # docs/dev/contributing/benchmarking.md. ``n`` is the samples one
        # timed call takes. The table in the pull request compares the two
        # faces on the median instead; see the pull request body.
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
    out = np.empty(max(rx.steps_max_out(block), block), np.complex64)
    refused0 = rx.status().refused_hits
    calls = [0]

    def run(x):
        # The timed call is the step alone: no asserts inside it.
        rx.steps(x, out)
        calls[0] += 1

    benchmark.pedantic(
        run,
        setup=lambda: ((noise.next(block),), {}),
        rounds=ITERS,
        warmup_rounds=WARMUP,
    )

    # After the rounds, as the C row's searching(): the receiver never left
    # the search, every sample of every call was searched (the state counter
    # is cumulative from creation), and no hit was refused as a seed.
    st = rx.status()
    assert rx.lifecycle == "searching", (
        f"{carrier}: left the search ({rx.lifecycle})"
    )
    assert st.state_samples == calls[0] * block, (
        f"{carrier}: searched {st.state_samples} of {calls[0] * block} fed"
    )
    assert st.refused_hits == refused0, (
        f"{carrier}: refused hits {refused0} -> {st.refused_hits}"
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
    while fed < MAX_LOCK_S * FS_415 and not (
        rx.tracking and rx.code_locked and rx.symbol_locked
    ):
        rx.steps(src.next(BLOCK))
        fed += BLOCK
    assert (rx.tracking, rx.code_locked, rx.symbol_locked) == (1, 1, 1), (
        f"{carrier}: no lock within {MAX_LOCK_S} s"
    )

    out = np.empty(max(rx.steps_max_out(BLOCK), BLOCK), np.complex64)
    s0 = rx.status().state_samples
    calls = [0]
    emitted = [0]

    def run(x):
        # The timed call is the step alone. The symbol count is an add of
        # the returned length, kept so a tracker that stops emitting shows.
        emitted[0] += rx.steps(x, out).size
        calls[0] += 1

    benchmark.pedantic(
        run,
        setup=lambda: ((src.next(BLOCK),), {}),
        rounds=ITERS,
        warmup_rounds=WARMUP,
    )

    # After the rounds this row checks three things. Tracking, the code lock
    # and the symbol lock are all still up. Every call was tracked: the
    # cumulative state counter, counted from the lock-up point, advanced by
    # exactly the samples fed. The symbols emitted match the samples fed at
    # the symbol rate, to a symbol: a quick run is one call of 17.9. The C
    # row's post-round check requires only tracking and the code lock, and
    # does not count emitted symbols (#3745).
    assert (rx.tracking, rx.code_locked, rx.symbol_locked) == (1, 1, 1), (
        f"{carrier}: lost lock mid-row"
    )
    assert rx.status().state_samples - s0 == calls[0] * BLOCK, (
        f"{carrier}: left tracking in between"
    )
    expect = calls[0] * BLOCK * SYM_415 / FS_415
    assert emitted[0] == pytest.approx(expect, rel=0.02, abs=1), (
        f"{carrier}: {emitted[0]} symbols, expected about {expect:.0f}"
    )
    _rate(benchmark, BLOCK)
