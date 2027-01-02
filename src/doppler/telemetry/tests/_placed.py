"""Every object that places its events, and how to run it.

One table for the test that holds the objects to the claim and for the report
that states it. The signal is the same for every way of cutting it into blocks.
"""

from collections.abc import Callable
from typing import NamedTuple

import numpy as np

from doppler.acquire import CarrierAcquisition
from doppler.correlation import Correlator
from doppler.dsss import AsyncDsssReceiver, Despreader
from doppler.telemetry import Telemetry
from doppler.track import (
    CarrierNda,
    Costas,
    Dll,
    MpskReceiver,
    RateSync,
    SymbolSync,
)

START = 2**37 + 5
N = 20_000


def _noise(n):
    rng = np.random.default_rng(4164)
    x = rng.standard_normal(2 * n, dtype=np.float32).view(np.complex64)
    return x * np.float32(0.3)


def _code(sf):
    return np.random.default_rng(1).integers(0, 2, sf, dtype=np.uint8)


def _spread():
    """A code at 2 samples a chip with data on it, in noise."""
    chips = 1.0 - 2.0 * _code(31)
    bits = 1.0 - 2.0 * np.random.default_rng(2).integers(0, 2, N)
    k = np.arange(N) // 2
    return (chips[k % 31] * bits[k // 31] + _noise(N)).astype(np.complex64)


def _symbols():
    """BPSK, rectangular, 8 samples a symbol, a carrier and noise."""
    k = np.arange(N)
    bits = 1.0 - 2.0 * np.random.default_rng(3).integers(0, 2, N)
    x = bits[k // 8] * np.exp(2j * np.pi * 1e-4 * k)
    return (x + _noise(N)).astype(np.complex64)


def _dll(segments, aid=0.0):
    dll = Dll(code=_code(31), sps=2, init_chip=3.25, segments=segments)
    if aid:
        dll.set_symbol_period(aid)
    return dll


def _searcher():
    ref = (1 - 2 * _code(31).astype(np.int8)).astype(np.complex64)
    return Correlator(
        ref, framing="continuous", sample_rate=2e6, chip_rate=1e6, cn0_dbhz=70
    )


def _refiner():
    return CarrierAcquisition(
        sample_rate_hz=8000.0,
        symbol_rate_hz=1000.0,
        psd_template=np.array([], dtype=np.float32),
        pfa=1e-9,
    )


class Placed(NamedTuple):
    """A row: the signal and the object."""

    signal: Callable
    make: Callable


OBJECTS = {
    "Dll": Placed(_spread, lambda: _dll(1)),
    "Dll, partials": Placed(_spread, lambda: _dll(4)),
    "Dll, aided": Placed(_spread, lambda: _dll(4, 4.0)),
    "Costas": Placed(_symbols, lambda: Costas(tsamps=8)),
    "CarrierNda": Placed(
        _symbols, lambda: CarrierNda(bn=0.01, sps=8, n=4, m=2)
    ),
    "SymbolSync": Placed(_symbols, lambda: SymbolSync(sps=8)),
    "RateSync": Placed(
        _symbols, lambda: RateSync(sps=8.0, pulse="iandd", m=2)
    ),
    "MpskReceiver": Placed(
        _symbols, lambda: MpskReceiver(m=2, sps=8, m_out=2, agc=0)
    ),
    "Correlator": Placed(_spread, _searcher),
    "CarrierAcquisition": Placed(lambda: _noise(N), _refiner),
    "Despreader": Placed(
        _spread, lambda: Despreader(code=_code(31), sps=2, init_chip=3.25)
    ),
}


def attach(obj, tlm, decim=1):
    """Every probe the object has, on one context."""
    obj.set_telemetry(tlm, "p", decim)
    if hasattr(obj, "set_steer_telemetry"):
        obj.set_steer_telemetry(tlm, "p.steer", decim)


def _wave():
    """`_spread()` with a symbol every 124 samples, long enough to lock on."""
    return np.tile(_spread(), 6)


def _receiver():
    rx = AsyncDsssReceiver(
        _code(31),
        chip_rate=1e6,
        symbol_rate=1e6 / 62,
        sample_rate=2e6,
        carrier_freq_hz=0.0,
        doppler_uncertainty=500.0,
        cn0_dbhz=70.0,
        doppler_rate=0.0,
        frame=None,
    )
    rx.seed(0.0, 0.0, 70.0)
    return rx


#: Those with a flag among their probes that changes on their signal: a `Dll`
#: locks with the aid. A receiver's own events are on its parts' samples, so
#: the table above has the parts and not the receiver.
FLAGGED = {
    k: v
    for k, v in OBJECTS.items()
    if k not in ("Dll", "Dll, partials", "Correlator", "CarrierAcquisition")
} | {"AsyncDsssReceiver": Placed(_wave, _receiver)}


#: The last part of a flag's name, or of a state's. A receiver has them all.
STATES = (
    "locked",
    "state",
    "handover_hz",
    "refused",
    "ho_src",
    "had_lock",
    "coast",
    "hold",
    "release",
    "polarity_known",
)


def flags(make, x):
    """What each of an object's flags wrote, and the same of every event.

    By name: the records as attached, and those of a run on which each
    probe's decimation was set to 1, which takes a flag off its changes.
    """
    got = []
    for every in (False, True):
        tlm = Telemetry(1 << 21)
        obj = make()
        attach(obj, tlm)
        names = tlm.probe_names
        if every:
            for name in names:
                tlm.set_decim(name, 1)
        tlm.set_now(START)
        (obj.push if hasattr(obj, "push") else obj.steps)(x)
        recs = tlm.read()
        assert tlm.dropped == 0
        got.append({k: recs[recs["probe"] == i] for k, i in names.items()})
    return {
        k: (got[0][k], got[1][k])
        for k in got[0]
        if k.rpartition(".")[2] in STATES and got[1][k].size
    }


def changes(recs):
    """The first record, and each whose value is not the one before's.

    By its bits, as the library has it: -0.0 is not 0.0, and a NaN that stays
    is no change.
    """
    if not recs.size:
        return recs
    bits = recs["value"].copy().view(np.uint32)
    return recs[np.append(True, bits[1:] != bits[:-1])]


def flags_wrong(got, every):
    """How many of a flag's records are not its changes, sample and value."""
    want = changes(every)
    n = min(got.size, want.size)
    unlike = (got["n"][:n] != want["n"][:n]) | (
        got["value"][:n] != want["value"][:n]
    )
    return int(unlike.sum()) + abs(got.size - want.size)


def values_on_change(make, x):
    """How a value on change fares beside others on next.

    Every second probe that is not a flag is on change and the rest on a row
    each 1,000 samples, and then the other way around. Returns the values, the
    records they are to have, and how many of them are wrong.
    """
    values = due = wrong = 0
    for half in (None, 0, 1):
        tlm = Telemetry(1 << 21)
        obj = make()
        attach(obj, tlm)
        names = {
            k: i
            for k, i in tlm.probe_names.items()
            if k.rpartition(".")[2] not in STATES
        }
        if half is not None:
            tlm.set_cadence("p", 1000, "next")
            names = {k: i for k, i in names.items() if i % 2 == half}
            for name in names:
                tlm.set_cadence(name, 1, "change")
        tlm.set_now(START)
        (obj.push if hasattr(obj, "push") else obj.steps)(x)
        recs = tlm.read()
        assert tlm.dropped == 0
        got = {k: recs[recs["probe"] == i] for k, i in names.items()}
        if half is None:
            every = got
            continue
        for name, mine in got.items():
            values += every[name].size > 0
            due += changes(every[name]).size
            wrong += flags_wrong(mine, every[name])
    return values, due, wrong


def drops(make, x, room=64):
    """Every probe on change, into a ring that nobody reads.

    Returns the changes, from a run with room for all, and then the records
    the small ring holds and those it counts as dropped. A change is tried
    again at each event while there is no room, and is still one of them.
    """
    count = []
    for records in (1 << 21, room):
        tlm = Telemetry(records)
        obj = make()
        attach(obj, tlm)
        tlm.set_cadence("p", 1, "change")
        tlm.set_now(START)
        (obj.push if hasattr(obj, "push") else obj.steps)(x)
        count.append((tlm.read().size, tlm.dropped))
    (every, none), (kept, dropped) = count
    assert none == 0
    return every, kept, dropped


# The Despreader's carrier mix moves its last bits with where a stream is cut.
NEAR = {"Despreader": 1e-3}


def cuts(size):
    """Block lengths, without end."""
    if size == "random":
        rng = np.random.default_rng(7)
        while True:
            yield int(rng.integers(1, 3000))
    while True:
        yield size


def run(make, x, size, number=True):
    """Each push's records, and the sample each push began at."""
    # Room for the whole signal in one push: a CarrierNda updates every 2
    # samples, and every update is a record of each probe.
    tlm = Telemetry(1 << 18)
    obj = make()
    attach(obj, tlm)
    steps = obj.push if hasattr(obj, "push") else obj.steps
    at, recs, pushes = 0, [], []
    for n in cuts(size):
        if at >= x.size:
            break
        if number:
            tlm.set_now(START + at)
        steps(x[at : at + n])
        got = tlm.read()
        recs.append(got)
        pushes.append(np.full(got.size, at))
        at += n
    assert tlm.dropped == 0
    return np.concatenate(recs), np.concatenate(pushes)


def lateness(recs, push):
    """How many samples before the push that brought it each record is on."""
    return push - (recs["n"] - np.uint64(START)).astype(np.int64)


def same(name, got, recs):
    """Whether two runs' records agree: to the bit, but for ``NEAR``.

    Probe by probe: an object with two events, as a `Dll` with its periods
    and its steers, hands each one's over in blocks of its own, so how the
    two lie among each other depends on the cut.
    """
    got = got[np.argsort(got["probe"], kind="stable")]
    recs = recs[np.argsort(recs["probe"], kind="stable")]
    near = NEAR.get(name)
    if near is None:
        return got.tobytes() == recs.tobytes()
    return (
        got.size == recs.size
        and all(
            np.array_equal(got[f], recs[f]) for f in ("n", "probe", "flags")
        )
        and np.allclose(got["value"], recs["value"], rtol=near, atol=near)
    )
