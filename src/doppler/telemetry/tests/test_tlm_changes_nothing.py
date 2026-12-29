"""Observing changes nothing: a watched object is the unwatched one.

The same input goes through an object with nobody watching, with every probe
reporting each time, and with every probe thinned. What comes out and the saved
state are the same bytes. Two compiled copies of one loop are enough to fail
it: under ``-ffast-math`` their last bits differ, and the probes then report on
an object that nobody runs.

A record says what the object holds, so a run that recorded nothing would hold
nothing: each watched run has to have records.
"""

import numpy as np
import pytest

from doppler.agc import AGC
from doppler.dsss import AsyncDsssReceiver
from doppler.telemetry import Telemetry
from doppler.telemetry.tests._placed import (
    OBJECTS,
    N,
    _code,
    _noise,
    _spread,
    _symbols,
    attach,
    cuts,
)
from doppler.tests.test_tlm_prefix_refusal import FACES
from doppler.track import (
    BpskReceiver,
    CarrierNda,
    MpskReceiver,
    MpskReceiverR,
    RateSync,
    SymbolSync,
)


def _real():
    """BPSK on a carrier at a quarter of the rate, real."""
    k = np.arange(N)
    x = _symbols() * np.exp(0.5j * np.pi * k)
    return x.real.astype(np.float32)


def _symbols_over_a_code():
    """A 127-chip code at 2 samples a chip, its symbols on their own clock."""
    k = np.arange(4 * N)
    chips = 1.0 - 2.0 * _code(127)
    bits = 1.0 - 2.0 * np.random.default_rng(6).integers(0, 2, N)
    x = chips[k // 2 % 127] * bits[(k * 5000.0 / 2e6).astype(int)]
    return (x + _noise(k.size)).astype(np.complex64)


def _receiver(seeded):
    rx = AsyncDsssReceiver(
        _code(127),
        chip_rate=1e6,
        symbol_rate=5000.0,
        sample_rate=2e6,
        cn0_dbhz=65.0,
        doppler_uncertainty=100.0,
        carrier_freq_hz=0.0,
        fade_hold_s=0.0,
        reacquire=False,
        doppler_rate=0.0,
        frame=None,
    )
    if seeded:
        rx.seed(chip_phase=0.0, doppler_hz_est=0.0, cn0_dbhz_est=65.0)
    return rx


# name: the signal, the object, the call
WATCHED = {
    name: (row.signal, row.make, "push" if name == "Correlator" else "steps")
    for name, row in OBJECTS.items()
} | {
    "AGC": (_symbols, AGC, "steps"),
    "SymbolSync, dttl": (
        _symbols,
        lambda: SymbolSync(sps=8, ted="dttl"),
        "steps",
    ),
    "RateSync, rrc": (_symbols, lambda: RateSync(sps=8.0), "steps"),
    "RateSync, dttl": (
        _symbols,
        lambda: RateSync(sps=8.0, pulse="iandd", ted="dttl"),
        "steps",
    ),
    "RateSync, dttl_inphase": (
        _symbols,
        lambda: RateSync(sps=8.0, pulse="iandd", ted="dttl_inphase"),
        "steps",
    ),
    "CarrierNda": (_symbols, CarrierNda, "steps"),
    "MpskReceiver, m=4": (_symbols, MpskReceiver, "steps"),
    "MpskReceiver, bits": (_symbols, lambda: MpskReceiver(m=2), "bits"),
    "BpskReceiver": (_symbols, lambda: BpskReceiver(8e6, 1e6), "steps"),
    "BpskReceiver, bits": (_symbols, lambda: BpskReceiver(8e6, 1e6), "bits"),
    "MpskReceiverR": (
        _real,
        lambda: MpskReceiverR(m=2, sps=8.0, init_norm_freq=0.25),
        "steps",
    ),
    "MpskReceiverR, bits": (
        _real,
        lambda: MpskReceiverR(m=2, sps=8.0, init_norm_freq=0.25),
        "bits",
    ),
    "Despreader, bits": (_spread, OBJECTS["Despreader"].make, "bits"),
    "AsyncDsssReceiver": (
        _symbols_over_a_code,
        lambda: _receiver(True),
        "steps",
    ),
    "AsyncDsssReceiver, searching": (
        _symbols_over_a_code,
        lambda: _receiver(False),
        "steps",
    ),
}


def _run(make, call, x, size, decim):
    """The bytes out of each block and of the state after it, and records."""
    obj, tlm, records = make(), Telemetry(1 << 18), 0
    if decim:
        attach(obj, tlm, decim)
    out, at = [], 0
    for n in cuts(size):
        if at >= x.size:
            break
        got = getattr(obj, call)(x[at : at + n])
        # A push's detections are plain tuples.
        out.append(got.tobytes() if hasattr(got, "tobytes") else repr(got))
        out.append(obj.get_state())
        records += tlm.read().size
        at += n
    assert tlm.dropped == 0
    return out, records


@pytest.mark.parametrize("size", [1_000, 4_096, "random"])
@pytest.mark.parametrize("name", WATCHED)
def test_a_watched_object_is_the_unwatched_one(name, size):
    signal, make, call = WATCHED[name]
    x = signal()
    alone, none = _run(make, call, x, size, 0)
    each, many = _run(make, call, x, size, 1)
    thin, few = _run(make, call, x, size, 7)
    assert none == 0 and many > few > 0
    assert alone == each
    assert alone == thin
    # The case it rejects: one value of the state in its last bit.
    assert [*alone[:-1], bytes([alone[-1][0] ^ 1]) + alone[-1][1:]] != each


# How the stream is cut into blocks changes this much, and why.
CUT = {
    # Its carrier mix, which the LO documents.
    "Despreader": "near",
    "Despreader, bits": "output",
    # It counts a stage from the end of the push that entered it.
    "AsyncDsssReceiver": "output",
    "AsyncDsssReceiver, searching": "output",
}
# It levels a chunk at a time, counted from the start of the block.
WHOLE_CHUNKS = {"AGC": (1_000, 4_096)}


@pytest.mark.parametrize("name", WATCHED)
def test_the_blocks_change_nothing(name):
    """Unwatched, the stream in one block is the stream in any blocks."""
    signal, make, call = WATCHED[name]
    x = signal()

    def end(size, x=x):
        obj, out = make(), []
        for at in range(0, x.size, size):
            got = getattr(obj, call)(x[at : at + size])
            if got is not None:
                out.extend(got.tolist() if hasattr(got, "tolist") else got)
        return out, obj.get_state()

    whole, state = end(x.size)
    # A CarrierAcquisition gives no samples back: its state is its answer.
    assert whole or name == "CarrierAcquisition"
    how = CUT.get(name, "same")
    for size in WHOLE_CHUNKS.get(name, (1, 1_003, 4_096)):
        got, after = end(size)
        if how == "near":
            assert len(got) == len(whole)
            assert np.allclose(got, whole, rtol=0, atol=1e-6)
        else:
            assert got == whole
        assert how != "same" or after == state
    # The case it rejects: one sample of the stream left out.
    assert end(x.size, np.delete(x, x.size // 2)) != (whole, state)


# Classes with probes that have no row here, and what runs them.
NO_ROW = {
    "Ccsds415Receiver": "AsyncDsssReceiver, with one standard's arguments",
    "AsyncDsssPool": "AsyncDsssReceiver's, each on the pool's one worker",
    "Ccsds415Pool": "AsyncDsssPool, with one standard's arguments",
}


def test_every_class_with_probes_has_a_row():
    rows = {type(make()).__name__ for _, make, _ in WATCHED.values()}
    assert rows | set(NO_ROW) == {name.rpartition(".")[2] for name in FACES}
    assert not rows & set(NO_ROW)
