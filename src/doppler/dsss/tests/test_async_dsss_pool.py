"""AsyncDsssPool through the binding: construction and its refusals, the
status record, symbols, the threads mutator and reset.

The controller's rules (exclusions, ranks, duplicates, releases) and their
sabotages are the C suite's,
``native/tests/async_dsss_pool/test_async_dsss_pool_core.c``; the state round
trip is in the shared matrix,
``src/doppler/tests/test_state_serialization.py``. This file checks what the
binding adds: the Python face reaches each of those C entry points.
"""

import numpy as np
import pytest

from doppler.ccsds import ccsds415_point
from doppler.dsss import AsyncDsssPool, Ccsds415Pool
from doppler.wfm import Gold

CODE = np.asarray(Gold().generate(1023)).astype(np.uint8)
SPEC = {
    "chip_rate": 3.069e6,
    "symbol_rate": 2700.0,
    "sample_rate": 2 * 3.069e6,
    "doppler_uncertainty": 500.0,
    # no RF carrier, no frame, and receivers the pool lets go
    "carrier_freq_hz": 0.0,
    "fade_hold_s": 2.0,
    "reacquire": False,
    "doppler_rate": 0.0,
    "frame": None,
}


def _pool(**kw):
    return AsyncDsssPool(CODE, **{**SPEC, "threads": 1, **kw})


def test_defaults():
    p = AsyncDsssPool(CODE, **SPEC)
    assert p.n_receivers == 3
    assert 1 <= p.threads <= p.n_receivers + 1
    assert p.samples == 0
    assert p.released_lost == 0 and p.released_duplicate == 0
    assert p.released_ghost == 0
    assert p.coherent_bins == 1


@pytest.mark.parametrize(
    ("kw", "cause"),
    [
        ({"n_receivers": 0}, "n_receivers is 0 and must be 1 to 16"),
        ({"n_receivers": 17}, "n_receivers is 17 and must be 1 to 16"),
        ({"threads": -1}, "threads is -1 and must be >= 0"),
        ({"fade_hold_s": -1.0}, "fade_hold_s is -1 s and must be from 0"),
    ],
)
def test_refuses(kw, cause):
    with pytest.raises(ValueError, match=cause):
        _pool(**kw)


def test_push_status_symbols():
    p = _pool(n_receivers=2)
    # 16 code periods: a whole number of the pool's joins (it feeds the
    # receivers DP_ASYNC_DSSS_POOL_PERIODS_PER_JOIN periods at a time, 4, 8
    # or 16), so every sample pushed has reached them.
    n = 16 * 2046
    assert p.push(np.zeros(n, dtype=np.complex64)) == 0
    assert p.samples == n
    st = p.status(0)
    # 3 is idle: a pooled receiver waits for the controller's seed
    assert st.state == 3 and st.state_samples == n
    assert type(st).__name__ == "PoolReceiverStatus"
    assert p.status(2).state == -1  # past the pool
    assert p.symbols(0).size == 0
    assert p.symbols(5).size == 0


def test_threads_and_reset():
    p = _pool()
    p.set_threads(2)
    assert p.threads == 2
    with pytest.raises(ValueError, match="threads refused"):
        p.set_threads(-1)
    assert p.threads == 2
    p.push(np.zeros(1000, dtype=np.complex64))
    p.reset()
    assert p.samples == 0


def test_telemetry_on_several_workers():
    """One context takes every receiver's probes on two workers, before and
    after the number changes. That the records are one worker's is the C
    test's (_test_telemetry_workers_change_nothing)."""
    from doppler.telemetry import Telemetry

    p = _pool(n_receivers=2, threads=2)
    tlm = Telemetry(1 << 12)
    with pytest.raises(ValueError, match="set_telemetry failed"):
        p.set_telemetry(tlm, "p", 0)
    p.set_telemetry(tlm, "p")
    assert {"p.r0.state", "p.r1.state"} <= set(tlm.probe_names)
    p.set_threads(1)
    p.set_threads(2)
    # The pool keeps the context alive: drop ours and keep pushing.
    del tlm
    p.push(np.zeros(4092, dtype=np.complex64))
    p.set_telemetry(None, "p")
    p.set_threads(2)
    assert p.threads == 2


def test_415_pool_sign_and_release():
    """With no argument past the code, the 415 pool finds the sign of a
    signal sent half a turn round, and frees its receiver 0.3 s after the
    signal ends."""
    code = np.asarray(Gold().generate(1023), np.uint8)
    p = Ccsds415Pool(code, n_receivers=1)
    point = ccsds415_point(2.2e9)
    fs = point.sample_rate
    group = 16 * round(fs * 1023 / point.chip_rate)
    rng = np.random.default_rng(5)
    off, end = 0.6, 1.2
    down = freed = None
    known = []
    for at in range(0, int(end * fs), group):
        i = np.arange(at, at + group)
        x = rng.normal(size=(group, 2)) @ np.array([1, 1j]) / 2**0.5
        if at < off * fs:
            # The opening of a frame, code alone, at a C/N0 of 50 dB-Hz.
            chip = (i * point.chip_rate / fs).astype(np.int64) % 1023
            x -= (1e5 / fs) ** 0.5 * (1 - 2.0 * code[chip])
        p.push(x.astype(np.complex64))
        st = p.status(0)
        if at < off * fs:
            if st.polarity_known:
                known.append(p.symbols(0).real)
        elif down is None and not st.symbol_locked:
            down = at
        if freed is None and p.released_lost:
            freed = at
    # The push that finds the sign holds symbols from before it.
    y = np.concatenate(known[1:])
    assert y.size > 100 and (y > 0).all()
    assert down is not None and freed is not None
    assert abs((freed - down) / fs - 0.3) <= 1.01 * group / fs
    assert p.status(0).polarity_known == 0
