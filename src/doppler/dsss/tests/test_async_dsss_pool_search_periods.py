"""The pool's search period count advances only while a receiver is idle.

``search_periods`` is the count of code periods the controller's search was
fed since create or reset (native/inc/doppler/async_dsss_pool/
async_dsss_pool_core.h). The search runs every period a receiver is idle, so
the count advances by the periods fed whenever one is; with none idle the
search is not fed and the count holds. This pins both regimes by count, at
the CCSDS 415.1-B-1 point, with the pool's own dwell as the push.

The three regimes are the ones the benchmark's rows rest on:

- no emitter, one receiver: the receiver is idle, so every period fed is
  searched and the count advances by exactly the periods fed;
- one emitter held by one receiver of two: the other is idle, so the count
  still advances by exactly the periods fed;
- one emitter held by the only receiver: nothing is idle, so the count does
  not advance at all.

The periods fed are read from the input alone: whole code periods of the
pool's own period in samples, the same counting the C test uses.
"""

import numpy as np
import pytest

from doppler.dsss import Ccsds415Pool
from doppler.dsss.benchmarks._async_stimulus import (
    CODE,
    Scene,
    code_period_samples,
)
from doppler.wfm import Ccsds415Frame

FC = 2.2e9
PERIODS_PER_PUSH = 40  # code periods in each push: a whole number of them
PERIODS_PER_GROUP = (
    16  # the controller's group: DP_ASYNC_DSSS_POOL_PERIODS_PER_JOIN
)
PUSHES = 3  # pushes checked in each regime
LOCK_PUSHES = 120  # pushes allowed for the held receiver to lock
NOISE_SEED = 8807
EMITTER_HZ = -1000.0


def _lock(pool, scene, block):
    """Push until one receiver tracks the emitter, or refuse. Returns the
    samples pushed, so the caller counts the lock's pushes too."""
    for n in range(1, LOCK_PUSHES + 1):
        pool.push(scene.next(block))
        if any(pool.status(i).state == 2 for i in range(pool.n_receivers)):
            return n * block
    raise AssertionError(f"no receiver locked within {LOCK_PUSHES} pushes")


@pytest.mark.parametrize(
    ("n_rx", "k", "advances"),
    [(1, 0, True), (2, 1, True), (1, 1, False)],
    ids=["idle-only", "held-beside-idle", "all-held"],
)
def test_search_periods_advance_only_with_an_idle_receiver(n_rx, k, advances):
    """The count advances by the periods fed while a receiver is idle, and
    holds when none is."""
    pool = Ccsds415Pool(
        np.asarray(CODE, np.uint8),
        n_receivers=n_rx,
        carrier_freq_hz=FC,
        threads=1,
        frame=Ccsds415Frame(),
    )
    period = code_period_samples(FC)
    block = PERIODS_PER_PUSH * period
    scene = Scene(FC, [EMITTER_HZ] * k, NOISE_SEED)
    pushed = 0
    if k:
        # Lock first, so the regime holds while it is measured.
        pushed = _lock(pool, scene, block)
    group = PERIODS_PER_GROUP * period
    for push in range(PUSHES):
        before = pool.search_periods
        pool.push(scene.next(block))
        # Whole groups of periods are fed, and the rest is held back for the
        # next push: the count of periods the controller took on this push.
        fed = PERIODS_PER_GROUP * ((pushed + block) // group - pushed // group)
        pushed += block
        expect = fed if advances else 0
        delta = pool.search_periods - before
        assert delta == expect, (
            f"push {push}: the search advanced {delta} periods, the regime "
            f"expects {expect} ({n_rx} receiver(s), {k} emitter(s))"
        )
