"""Uniform state-serialization contract across every serializable type.

doppler's C state ABI is uniform — ``state_bytes`` / ``get_state`` /
``set_state`` over the ``dp_state.h`` envelope — so its *Python* face should be
tested uniformly too, rather than re-deriving the same invariants in each
module's test file.  This module is the Python sibling of the C
``DP_STATE_ROUNDTRIP_TEST`` macro: one parametrized matrix that asserts, for
every type carrying the triplet:

1. **Elastic resume** — serialize mid-stream, restore into a fresh instance
   built identically, and the continuation matches an uninterrupted run
   bit-for-bit (the whole point of the interface).
2. **Self-describing rejects** — the standard envelope makes a wrong-size or
   magic-clobbered blob raise ``ValueError`` and a non-``bytes`` argument raise
   ``TypeError``, never a silent reinterpretation.

Every ``Correlator`` flavor with running state has its own row, the
continuous search's included: a split mid-stream through ``push``, compared
on the blob (#2078). A blob from one flavor is refused by every other
(``test_correlator_flavor_blob_refused_by_every_other``).

Examples
--------
>>> import numpy as np
>>> from doppler.resample import RateConverter
>>> a = RateConverter(0.5)
>>> _ = a.execute(np.ones(512, dtype=np.complex64))
>>> b = RateConverter(0.5)
>>> b.set_state(a.get_state())  # resume from a's exact state
"""

from __future__ import annotations

import functools
from collections.abc import Callable
from typing import Any

import numpy as np
import pytest
from numpy.typing import NDArray

from doppler.accumulator import AccCf64, AccF32, AccTrace
from doppler.acquire import (
    BurstCapture,
    CarrierAcquisition,
)
from doppler.agc import AGC
from doppler.analyzer import Specan
from doppler.arith import AccQ8, AccQ15
from doppler.ber import BerMeter
from doppler.ccsds import ccsds415_chip_rate
from doppler.cellular import Gold3gpp
from doppler.coding import ConvEncoder, Viterbi
from doppler.correlation import Correlator
from doppler.cvt import (
    ADC,
    F32ToI8,
    F32ToI16,
    F32ToI16U32,
    F32ToI16U64,
    F32ToI32,
    F32ToUQ15,
)
from doppler.ddc import DDC, Ddcr, MatchedDDC
from doppler.delay import DelayCf64
from doppler.detection import LockDet
from doppler.dft import MatrixDFT
from doppler.dsss import (
    AsyncDsssPool,
    AsyncDsssReceiver,
    BurstDespreader,
    Ccsds415Pool,
    Ccsds415Receiver,
    Despreader,
)
from doppler.estimation import (
    MatchedSymbolTimingEstimator,
    SymbolTimingEstimator,
)
from doppler.filter import FIR, MovingAverage
from doppler.impairment import DopplerChannel
from doppler.ofdm import Ofdm
from doppler.resample import (
    CIC,
    Farrow,
    HalfbandDecimator,
    HalfbandDecimatorQ15,
    HalfbandDecimatorR2C,
    MatchedRateConverter,
    RateConverter,
    Resampler,
)
from doppler.source import AWGN, LO, NCO
from doppler.spectral import PSD, Spectrogram
from doppler.track import (
    CarrierMpsk,
    CarrierNda,
    Costas,
    Dll,
    KalmanStateFilter,
    LoopFilter,
    MpskReceiver,
    MpskReceiverR,
    RateSync,
    StateFilter,
    SymbolSync,
)
from doppler.wfm import (
    PN,
    STAGE_CRC16,
    Ccsds415Frame,
    FrameDesc,
    FrameReader,
    Gold,
    Synth,
    _SynthEngine,
    field_bits,
    zadoff_chu,
)

# A short 0/1 spreading code for the code-tracking compositions.
_CODE = (np.arange(31, dtype=np.uint8) & 1).astype(np.uint8)

# A short real-tapped, symmetric FIR — enough delay-line state to matter.
_FIR_TAPS = (np.array([0.1, -0.2, 0.3, 0.6, 0.3, -0.2, 0.1]) + 0j).astype(
    np.complex64
)
# 4-tap halfband FIR branch (real float32) for HalfbandDecimator.
_HB_TAPS = np.array([-0.21, 0.64, 0.64, -0.21], dtype=np.float32)
# A 16-sample reference frame for the correlators / PSD (fixed frame length).
_REF16 = (np.arange(16) + 0.5j).astype(np.complex64)
# A 31-chip 0/1 spreading code for the burst despreader.
_CODE31 = (np.arange(31, dtype=np.uint8) & 1).astype(np.uint8)
# The same chips as the continuous search's NRZ reference (0 -> +1, 1 -> -1).
_NRZ31 = np.where(_CODE31 & 1, -1, 1).astype(np.complex64)
# A COMPLEX preamble, Zadoff-Chu root 5 over 31 samples: the burst engines
# take any preamble by its samples (doppler#1470), and until these entries
# every round trip in the tree built them from a +-1 code.
_ZC31 = zadoff_chu(5, 31)
# CCSDS 131.0-B-3 section 3's inner code, as Viterbi takes it.
_CCSDS_POLY = np.array([0o171, 0o133], dtype=np.uint32)

# name -> (make, feed): `make()` builds a fresh instance; `feed(obj, seg)` runs
# one block and returns its output as an owned array (copy — some executes
# return a view into an internal buffer).  A generator (LO) ignores the segment
# values and emits len(seg) samples, so the same split logic drives every type.
_Feed = Callable[[Any, NDArray[np.complex64]], NDArray[np.complex64]]


def _acc_feed(conv: Callable[[NDArray[np.complex64]], NDArray[Any]]) -> _Feed:
    """Feed for a running accumulator: its resumable output is the total, not a
    per-sample stream, so step the block in and return the post-block
    accumulator — the matrix's continuation compare then asserts the restored
    sum matches an uninterrupted one. ``conv`` adapts the complex64 test stream
    to the accumulator's input dtype."""

    def feed(o: Any, seg: NDArray[np.complex64]) -> NDArray[np.complex64]:
        o.steps(conv(seg))
        return np.array([o.get()])

    return feed


def _costas_order3() -> Any:
    """A Costas switched to its third-order loop, with a carrier rate
    seeded, so the order, the filter and the rate are all non-default."""
    c = Costas(0.01, 0.707, 0.0, 4, 0.0)
    c.set_order(3, 0.01)
    c.norm_rate = 1e-9
    return c


def _carrier_nda_order3():
    """A third-order CarrierNda with a rate and an average set."""
    o = CarrierNda(0.01, 0.707, 0.0, 4, 2, 2)
    o.set_order(3, 0.01)
    o.set_rate_average(50.0)
    o.norm_rate = 1e-7
    return o


def _burst_despreader_feed(o: Any, seg: NDArray[np.complex64]) -> NDArray[Any]:
    """Despread a block; return the serialized state (no output stream)."""
    o.steps(seg)
    return np.frombuffer(o.get_state(), dtype=np.uint8)


def _blob_after(action: Callable[[Any, NDArray[np.complex64]], Any]) -> _Feed:
    """Run ``action`` then return the serialized state — the whole-state resume
    observable for objects whose output stream is phase/threshold dependent
    (detectors, spectrum analyzer, signal generator)."""

    def feed(o: Any, seg: NDArray[np.complex64]) -> NDArray[Any]:
        action(o, seg)
        return np.frombuffer(o.get_state(), dtype=np.uint8)

    return feed


def _frame_feed(method: str, n: int) -> _Feed:
    """Feed for fixed-frame accumulators (correlators / PSD): fold each
    n-sample frame through ``method`` and return the post-block state blob. The
    running accumulator is the resume observable; plans/ref are config."""

    def feed(o: Any, seg: NDArray[np.complex64]) -> NDArray[Any]:
        x = seg.astype(np.complex64)
        for i in range(0, (len(x) // n) * n, n):
            getattr(o, method)(x[i : i + n])
        return np.frombuffer(o.get_state(), dtype=np.uint8)

    return feed


def _spectrogram_feed(o: Any, seg: NDArray[np.complex64]) -> NDArray[Any]:
    """Push the whole segment at once, so the partial-frame carry is state."""
    o.push(seg.astype(np.complex64))
    return np.frombuffer(o.get_state(), dtype=np.uint8)


def _f32_to_int_feed(o: Any, seg: NDArray[np.complex64]) -> NDArray[Any]:
    """Feed for a float→int quantizer/ADC: convert the test stream to real
    float32 and return the quantized block. ADC (dithering on) resumes its
    PRNG; the converters resume their sticky clip flag."""
    return np.array(o.steps(seg.real.astype(np.float32)))


def _delay_feed(o: Any, seg: NDArray[np.complex64]) -> NDArray[Any]:
    """Push the block through the delay line; return the final window. The ring
    + head carry across calls, so a mid-stream split must resume."""
    w: Any = None
    for v in seg:
        w = o.push_ptr(complex(v))
    return np.array(w)


def _acctrace_feed(o: Any, seg: NDArray[np.complex64]) -> NDArray[Any]:
    """Fold fixed-length frames; return the serialized state itself. AccTrace
    exposes no trace getter, so the post-block state blob *is* the observable —
    a strict whole-state resume check that works for any serializable type."""
    r = seg.real.astype(np.float32)
    n = 8  # must match the AccTrace(n=...) below
    for i in range(0, (len(r) // n) * n, n):
        o.accumulate(r[i : i + n])
    return np.frombuffer(o.get_state(), dtype=np.uint8)


def _track_feed(o: Any, seg: NDArray[np.complex64]) -> NDArray[Any]:
    """Run a tracking-loop block; return the serialized state. These emit a
    decimated symbol stream whose length depends on internal phase, so the
    post-block state blob is the cleanest whole-state resume observable."""
    o.steps(seg)
    return np.frombuffer(o.get_state(), dtype=np.uint8)


def _dll_feed(o: Any, seg: NDArray[np.complex64]) -> NDArray[Any]:
    """Run a Dll block; return its output's bytes, then its blob's.

    The blob alone cannot see a running field the output depends on but
    get_state() leaves out: written the same way on both sides, the blobs
    agree while the resumed instance emits something else. The output's
    level is one (#2495), so the output is compared too; its length follows
    the state, and a resumed instance that matches emits the same count."""
    out = np.asarray(o.steps(seg), dtype=np.complex64)
    return np.concatenate(
        [out.view(np.uint8), np.frombuffer(o.get_state(), dtype=np.uint8)]
    )


def _make_aided_dll() -> Any:
    """A partial-correlation Dll with the symbol aid on: its chunk and
    look-back buffers and the aid's rings ride the blob field-wise, which the
    segments=1 entry never reaches."""
    d = Dll(
        code=_CODE,
        sps=2,
        init_chip=0.0,
        bn=0.02,
        zeta=0.707,
        spacing=0.5,
        segments=4,
    )
    d.set_symbol_period(13.5)
    return d


def _make_symbols_engine() -> Any:
    """A type=symbols synth with a fixed complex constellation attached. The
    stream is config (restored by set_symbols, not the blob), so make()
    reattaches it every call; sym_read_idx is the running field the round-trip
    must carry."""
    e = _SynthEngine(type="symbols", fs=1.0, freq=0.0, snr=100.0, sps=4)
    e.set_symbols(
        np.array([1 + 1j, -1 + 1j, 1 - 1j, -1 - 1j, 1j], np.complex64)
    )
    return e


def _make_dsss_engine() -> Any:
    """A type=dsss synth with a two-code burst attached (noisy, so the AWGN
    child rides the blob too). The chip pattern is config (rebuilt by
    set_dsss_chips); bit_idx/sym_pos are the running fields the round-trip
    must carry across a mid-burst split.

    The burst is a Frame's bits spread by the data code behind the unspread
    preamble -- the stimulus only has to be a burst, so it is built here
    rather than through a binding that exists for nothing else."""
    from doppler.wfm import Frame

    e = _SynthEngine(
        type="dsss", fs=1.0, freq=0.0, snr=-3.0, snr_mode="fs", seed=5, sps=2
    )
    rng = np.random.default_rng(3)
    acq = rng.integers(0, 2, 32, dtype=np.uint8)
    code = rng.integers(0, 2, 8, dtype=np.uint8)
    frame = Frame(
        sync=np.array([1, 1, 1, 0, 0, 1, 0], np.uint8),
        payload=rng.integers(0, 2, 40, dtype=np.uint8),
        crc="crc16",
    )
    bits = np.asarray(frame.bits())
    e.set_dsss_chips(
        np.concatenate([np.tile(acq, 3), (bits[:, None] ^ code).ravel()])
    )
    return e


def _make_dsss_cont_engine() -> Any:
    """A type=dsss synth in CONTINUOUS mode, prbs data (noisy, so the AWGN
    child rides the blob). The code + chips_per_symbol are config (rebuilt by
    set_dsss_cont); the running fields the split must carry are the chip/symbol
    clocks (chip_n, sym_idx, cur_data) AND the PN child that supplies the data.
    chips_per_symbol is non-integer -- the asynchronicity -- so symbol edges
    fall mid-code-epoch across the resume point."""
    e = _SynthEngine(
        type="dsss", fs=1.0, freq=0.0, snr=-3.0, snr_mode="fs", seed=5, sps=2
    )
    rng = np.random.default_rng(3)
    e.set_dsss_cont(rng.integers(0, 2, 31, dtype=np.uint8), 12.7, data="prbs")
    return e


def _make_ofdm() -> Any:
    """A layout of 600 OFDM symbols, 4 data subcarriers each, windowed.

    Four, not six: a `modulate` whose point count ends inside an OFDM symbol
    is refused (it raises), so the mutator-state probe, which offers lengths
    4, 8, 16 and 64, needs a symbol size those lengths are whole multiples
    of. 600 symbols keep the 2400 points the six-point layout held. At six
    every offered length was refused, and the gate read the
    refusals as inert calls (an empty array before the refusal raised).
    """
    o = Ofdm()
    m = np.zeros(8, np.uint8)
    m[[1, 2, 5, 6]] = 1
    c = o.add_class(8, m, cyclic_prefix=2, window=2)
    o.add_polarity(c, np.array([1, -1, 1j], np.complex64))
    o.add_run(c, 600)
    # Two more classes, not yet run: what the layout builders' probes extend
    # (a gain is accepted at its class's own length, so two lengths).
    o.add_class(4, np.ones(4, np.uint8), n_phase=16)
    o.add_class(8, np.ones(8, np.uint8), n_phase=16)
    return o


def _ofdm_feed(o: Any, seg: NDArray[np.complex64]) -> NDArray[np.complex64]:
    n = (seg.size // 4) * 4
    return np.array(o.modulate(seg[:n]))


_BER_TRUTH = np.random.default_rng(4110).integers(0, 2, 2048, dtype=np.uint8)


def _ber_meter() -> BerMeter:
    """A BPSK meter with its truth, aligned 5 symbols late.

    The feed's streams are at lag 0, so a restore that keeps the target's own
    alignment scores at the wrong lag and shows."""
    meter = BerMeter(m=2)
    meter.set_truth(_BER_TRUTH)
    late = (1.0 - 2.0 * _BER_TRUTH[5:]).astype(np.complex64)
    assert meter.align(late, t0=200)  # a marker inside what is left
    assert meter.lag == 5
    return meter


def _ber_feed(o: BerMeter, seg: NDArray[np.complex64]) -> None:
    """Score a burst on the alignment the meter HOLDS, then measure it.

    The first call is what makes a lost alignment show: it needs one from
    before the cut."""
    n = min(len(seg), len(_BER_TRUTH))
    rx = (1.0 - 2.0 * _BER_TRUTH[:n] + 0.3 * seg[:n]).astype(np.complex64)
    if o.align_ok:
        o.score(rx)
    o.measure(rx, 7.4)


def _framed(sent: bool = False) -> FrameDesc:
    """56 bits: a marker, 24 of data (zeros when it is sent), a check."""
    d = FrameDesc()
    d.add_field("sync", field_bits("0xEB90"))
    if sent:
        d.add_field("data", np.zeros(24, np.uint8))
    else:
        d.add_data("data", 24)
    d.add_derived("crc", 16)
    d.add_stage_over(STAGE_CRC16, "data", "crc")
    d.build()
    return d


def _frame_reader_feed(o: Any, seg: Any) -> None:
    """Noise, in which starts are counted as bad frames, then good frames,
    so that the reader has some to give out."""
    o.push((seg.real > 0).astype(np.uint8))
    o.push(np.tile(_framed(sent=True).bits(), 9))


def _frame_reader() -> Any:
    """It takes four errors in the marker, so that random bits hold a start
    every 26 bits and bad frames are counted."""
    return FrameReader(_framed(), max_errors=4)


def _any_frame() -> FrameDesc:
    """40 bits with no check: a stream of zeros is full of them, for a reader
    that allows its marker one wrong bit."""
    d = FrameDesc()
    d.add_field("sync", field_bits("0x0001"))
    d.add_data("data", 24)
    d.set_marker("sync")
    d.build()
    return d


def _code_alone(code: Any) -> Callable[[], NDArray[np.complex64]]:
    """`code`, two samples a chip, whose symbols are all zeros."""

    def signal() -> NDArray[np.complex64]:
        x = np.tile(np.repeat(1 - 2.0 * code, 2), 131072 // (2 * code.size))
        return x.astype(np.complex64)

    return signal


#: The 415.1-B-1 link at 2.2 GHz, two samples a chip and one code period a
#: symbol, so that a frame lasts whole code periods and can be sent again.
_CODE_415 = np.asarray(Gold().generate(1023), np.uint8)
_LINK_415 = {
    "sample_rate": 2 * ccsds415_chip_rate(2.2e9),
    "symbol_rate": float(np.nextafter(ccsds415_chip_rate(2.2e9) / 1023, 0)),
}


def _two_415_frames() -> NDArray[np.complex64]:
    """Two whole frames of two octets on that link, one after the other: the
    probe of test_mutator_state.py asks a pool's receiver 0 for frame 1."""
    frame = Ccsds415Frame(2)
    tx = Synth(
        type="dsss",
        fs=_LINK_415["sample_rate"],
        sps=2,
        symbol_rate=_LINK_415["symbol_rate"],
        snr=100.0,  # no noise of its own
        data_code=_CODE_415,
        frame=frame,
        data=np.unpackbits(np.frombuffer(b"AB", np.uint8)),
    )
    return np.tile(tx.steps(frame.nbits * 2 * _CODE_415.size), 2)


def _holding(
    new: Callable[[], Any], signal: Callable[[], NDArray[np.complex64]]
) -> tuple[Any, _Feed]:
    """A row for a receiver, or a pool of one, that holds a signal and gives
    out frames in every call: `new()` with the state of one that has locked
    on `signal()`, sent again and again. The noise rows never hold anything, so
    there is no frame in them to read. The segments are not used: a signal has
    to go on where it stopped, at a whole code period."""
    again = functools.lru_cache(maxsize=1)(signal)

    def push(o: Any) -> bool:
        x = again()
        pool = hasattr(o, "n_receivers")
        (o.push if pool else o.steps)(x)
        return bool((o.frames(0) if pool else o.frames()).size)

    @functools.lru_cache(maxsize=1)
    def locked() -> bytes:
        o = new()
        assert any(push(o) for _ in range(50)), "it never read a frame"
        held = bytes(o.get_state())
        # Here, not in feed(): end() lets the signal go, and is probed too.
        assert push(o) and push(o), "it does not go on reading frames"
        return held

    def make() -> Any:
        o = new()
        o.set_state(locked())
        return o

    def feed(o: Any, seg: Any) -> NDArray[Any]:
        push(o)
        return np.frombuffer(o.get_state(), dtype=np.uint8)

    return make, feed


#: Two samples a chip of a 31-chip m-sequence at 1 Mchip/s, in baseband.
_CODE_M31 = np.asarray(PN(seed=1, length=5).generate(31), np.uint8)
_HELD = {
    "chip_rate": 1e6,
    "symbol_rate": 1000.0,
    "cn0_dbhz": 60.0,
    "carrier_freq_hz": 0.0,
    "fade_hold_s": 0.0,
    "reacquire": False,
    "doppler_rate": 0.0,
    "max_errors": 1,
}

CASES: dict[str, tuple[Callable[[], Any], _Feed]] = {
    "FrameReader": (
        _frame_reader,
        _blob_after(_frame_reader_feed),
    ),
    "BerMeter": (_ber_meter, _blob_after(_ber_feed)),
    "LO": (lambda: LO(0.05), lambda o, seg: np.array(o.steps(len(seg)))),
    "CIC": (lambda: CIC(4), lambda o, seg: np.array(o.decimate(seg))),
    "FIR": (lambda: FIR(_FIR_TAPS), lambda o, seg: np.array(o.execute(seg))),
    "MovingAverage": (
        lambda: MovingAverage(7, gain=1.25),
        lambda o, seg: np.array(o.steps(seg)),
    ),
    "DDC": (lambda: DDC(-0.1, 0.25), lambda o, seg: np.array(o.execute(seg))),
    # compensate=1 appends the droop FIR after the CIC: a different cascade,
    # whose FIR delay line is in the blob (#1571).
    "DDC[compensate]": (
        lambda: DDC(-0.1, 1 / 16, compensate=1),
        lambda o, seg: np.array(o.execute(seg)),
    ),
    # The matched flavor plans a different cascade (the pulse forces a
    # terminal fractional stage the plain planner drops), so its blob has its
    # own shape — and the feed goes through the control port, the path a
    # receiver actually resumes on.
    "MatchedDDC": (
        lambda: MatchedDDC(-0.1, 2 / 16, pulse="rrc"),
        lambda o, seg: np.array(o.execute_ctrl(seg, 1e-4, 1e-4)),
    ),
    # Ddcr (handle module, gh-403): real input + caller-owned output buffer.
    "Ddcr": (
        lambda: Ddcr(0.1, 0.2),
        lambda o, seg: np.array(
            o.execute(
                seg.real.astype(np.float32), np.zeros(len(seg), np.complex64)
            )
        ),
    ),
    "Ddcr[compensate]": (
        lambda: Ddcr(0.1, 1 / 32, compensate=1),
        lambda o, seg: np.array(
            o.execute(
                seg.real.astype(np.float32), np.zeros(len(seg), np.complex64)
            )
        ),
    ),
    "RateConverter": (
        lambda: RateConverter(0.5),
        lambda o, seg: np.array(o.execute(seg)),
    ),
    # A matched cascade is a different plan (CIC + a pulse-shaped terminal
    # stage that the plain planner would have dropped), so its blob has a
    # different shape and needs its own row.
    "MatchedRateConverter": (
        lambda: MatchedRateConverter(
            2 / 17.333333333, compensate=1, pulse="rrc"
        ),
        lambda o, seg: np.array(o.execute(seg)),
    ),
    # The rectangle's optimum arms (arms="symbol") are a different bank on
    # the same plan: the blob carries the stages' input history, which the
    # bank does not change, so the arm kind is config and resume must hold
    # on it as on the sampled arms.
    "MatchedRateConverter[symbol]": (
        lambda: MatchedRateConverter(
            2 / 17.333333333, compensate=1, pulse="iandd", arms="symbol"
        ),
        lambda o, seg: np.array(o.execute(seg)),
    ),
    # One whole-section call per execute, so the feed is a slice; the blob
    # carries the centres, and the state round-trip is checked on the output.
    "MatrixDFT": (
        lambda: MatrixDFT(
            ly=4,
            lx=8,
            fc_rows=0.1,
            df_rows=0.0625,
            count_rows=3,
            fc_cols=0.2,
            df_cols=0.125,
            count_cols=5,
        ),
        lambda o, seg: np.array(
            o.execute(np.ascontiguousarray(seg[:32]), in_row_stride=8)
        ),
    ),
    "Resampler": (
        lambda: Resampler(0.5),
        lambda o, seg: np.array(o.execute(seg)),
    ),
    "HalfbandDecimator": (
        lambda: HalfbandDecimator(_HB_TAPS),
        lambda o, seg: np.array(o.execute(seg)),
    ),
    # Real input: the delay lines, the fs/4 phase and any held odd sample
    # carry across execute() calls (a jm object since #3002).
    "HalfbandDecimatorR2C": (
        lambda: HalfbandDecimatorR2C(_HB_TAPS),
        lambda o, seg: np.array(o.execute(seg.real.astype(np.float32))),
    ),
    # Farrow fractional-delay interpolator — the 4-tap delay line carries
    # across delay() calls, so a mid-stream split resumes.
    "Farrow": (
        lambda: Farrow("cubic"),
        lambda o, seg: np.array(o.delay(seg, 0.3)),
    ),
    # AGC — gain integrator + detector EMA + ramp memory carry across steps().
    "AGC": (
        lambda: AGC(0.0, 0.0025, 0.05),
        lambda o, seg: np.array(o.steps(seg)),
    ),
    # Running accumulators — resumable state is the total; feed returns it.
    "AccCf64": (
        lambda: AccCf64(0.0 + 0.0j),
        _acc_feed(lambda s: s.astype(np.complex128)),
    ),
    "AccF32": (
        lambda: AccF32(0.0),
        _acc_feed(lambda s: s.real.astype(np.float32)),
    ),
    "AccQ15": (
        lambda: AccQ15(0),
        _acc_feed(
            lambda s: np.clip(s.real * 1000, -32767, 32767).astype(np.int16)
        ),
    ),
    "AccQ8": (
        lambda: AccQ8(0),
        _acc_feed(lambda s: np.clip(s.real * 20, -127, 127).astype(np.int8)),
    ),
    # Float→int quantizers — sticky clip flag (and ADC's dither PRNG) resume.
    "F32ToI8": (lambda: F32ToI8(128.0), _f32_to_int_feed),
    "F32ToI16": (lambda: F32ToI16(32768.0), _f32_to_int_feed),
    "F32ToI32": (lambda: F32ToI32(2147483648.0), _f32_to_int_feed),
    "F32ToI16U32": (lambda: F32ToI16U32(32768.0), _f32_to_int_feed),
    "F32ToI16U64": (lambda: F32ToI16U64(32768.0), _f32_to_int_feed),
    "F32ToUQ15": (lambda: F32ToUQ15(32768.0), _f32_to_int_feed),
    "ADC": (lambda: ADC(8, 0.0, 1), _f32_to_int_feed),
    # Field-wise objects with owned buffers — packed/unpacked element-wise.
    "DelayCf64": (lambda: DelayCf64(4), _delay_feed),
    "AccTrace": (
        lambda: AccTrace(n=8, mode="mean", alpha=0.1),
        _acctrace_feed,
    ),
    # A mode that READS alpha, so the matrix's bit-exact resume covers the
    # alpha field. Both instances are built with the same alpha and nothing
    # here calls the setter, so this cannot show a blob resuming with the
    # wrong smoothing: test_state_carries_a_runtime_alpha
    # (accumulator/tests/test_acc_trace.py) does (#2000).
    "AccTraceExp": (
        lambda: AccTrace(n=8, mode="exp", alpha=0.25),
        _acctrace_feed,
    ),
    # The input is interleaved I/Q int16, two elements per sample: the feed
    # interleaves each complex sample, so an odd cut (777 samples) is 1554
    # elements, whole samples that still split the decimator mid-pair. Fed
    # only the real parts it was 777 elements, which the binding refuses as
    # half a sample (just-makeit#1999).
    "HalfbandDecimatorQ15": (
        lambda: HalfbandDecimatorQ15(_HB_TAPS),
        lambda o, seg: np.array(
            o.execute(
                np.clip(seg.view(np.float32) * 1000, -32767, 32767).astype(
                    np.int16
                )
            )
        ),
    ),
    # Compositions — children nested as self-validating sub-blobs.
    # DopplerChannel nests the resampler that realises the time dilation; its
    # own payload is the two sample clocks (input-side for the resampler
    # ctrl, output-side for the carrier phase) and the profile's last d with
    # its flag. A resume that restored only one clock would drift the carrier
    # against the code rate.
    "DopplerChannel": (
        lambda: DopplerChannel(
            fs=6.138e6,
            carrier_hz=2.5e9,
            doppler_ppm=20.0,
            doppler_rate_ppm_s=0.2,
        ),
        lambda o, seg: np.array(o.execute(seg)),
    ),
    "Dll": (
        lambda: Dll(
            code=_CODE,
            sps=2,
            init_chip=0.0,
            bn=0.02,
            zeta=0.707,
            spacing=0.5,
            segments=1,
        ),
        _dll_feed,
    ),
    "Dll (4 segments, symbol aid)": (
        lambda: _make_aided_dll(),
        _dll_feed,
    ),
    "SymbolSync": (
        lambda: SymbolSync(sps=8, bn=0.01, zeta=0.707, order="cubic"),
        _track_feed,
    ),
    # RateSync: a composition -- the owned RateConverter cascade and the loop
    # filter each carry a self-validating child blob, and the strobe ring and
    # prime countdown are running state too (a resumed instance that forgot
    # which output was on-time would restart the parity search).
    "RateSync": (
        lambda: RateSync(sps=8.0, pulse="rrc", m=2, bn=0.01),
        _track_feed,
    ),
    "Despreader": (
        lambda: Despreader(code=_CODE, sps=2, periods_per_bit=1),
        _track_feed,
    ),
    # On the shared noise stream the searching flavor stays searching, so
    # this row round-trips the embedded search's state (the tracking state's
    # round trip is the C suite's, test_async_dsss_receiver_core.c). The row
    # puts the receiver's setters under #2022's mutator gate (#2078). Wider
    # than one native span (+/- 16 kHz for 31 chips at 1 Mchip/s), so the
    # search has three Doppler tiles and set_threads() a pool to size.
    "AsyncDsssReceiver": (
        lambda: AsyncDsssReceiver(
            _CODE,
            chip_rate=1e6,
            symbol_rate=1000.0,
            cn0_dbhz=50.0,
            doppler_uncertainty=40000.0,
            carrier_freq_hz=0.0,
            fade_hold_s=0.0,
            reacquire=False,
            doppler_rate=0.0,
            frame=None,
        ),
        _track_feed,
    ),
    # The pool composes its receivers' blobs; on the shared noise stream they
    # stay searching, so this row round-trips each embedded search and the
    # pool's own clock (the controller's rules and a mid-capture resume with
    # holders are the C suite's, test_async_dsss_pool_core.c). The row puts
    # set_threads() under #2022's mutator gate.
    "AsyncDsssPool": (
        lambda: AsyncDsssPool(
            _CODE,
            n_receivers=2,
            chip_rate=1e6,
            symbol_rate=1000.0,
            cn0_dbhz=50.0,
            carrier_freq_hz=0.0,
            fade_hold_s=0.0,
            reacquire=False,
            doppler_rate=0.0,
            frame=None,
            doppler_uncertainty=40000.0,
            threads=1,
        ),
        lambda o, seg: (
            o.push(seg),
            np.frombuffer(o.get_state(), dtype=np.uint8),
        )[1],
    ),
    # The two at the 415.1-B-1 point (doppler/ccsds/ccsds_415.h): views of
    # the two above, so their rows put the same setters under #2022's gate
    # on the receiver the point builds, with the point's 1,023-chip code.
    "Ccsds415Receiver": (
        lambda: Ccsds415Receiver(_CODE_415),
        _track_feed,
    ),
    "Ccsds415Pool": (
        lambda: Ccsds415Pool(
            _CODE_415,
            n_receivers=2,
            threads=1,
        ),
        lambda o, seg: (
            o.push(seg),
            np.frombuffer(o.get_state(), dtype=np.uint8),
        )[1],
    ),
    # The four again, holding a signal with frames in it.
    "AsyncDsssReceiver (frames)": _holding(
        lambda: AsyncDsssReceiver(_CODE_M31, frame=_any_frame(), **_HELD),
        _code_alone(_CODE_M31),
    ),
    "AsyncDsssPool (frames)": _holding(
        lambda: AsyncDsssPool(
            _CODE_M31, n_receivers=1, threads=1, frame=_any_frame(), **_HELD
        ),
        _code_alone(_CODE_M31),
    ),
    "Ccsds415Receiver (frames)": _holding(
        lambda: Ccsds415Receiver(_CODE_415, **_LINK_415), _two_415_frames
    ),
    "Ccsds415Pool (frames)": _holding(
        lambda: Ccsds415Pool(_CODE_415, n_receivers=1, threads=1, **_LINK_415),
        _two_415_frames,
    ),
    "MpskReceiver": (lambda: MpskReceiver(m=4, sps=8, m_out=4), _track_feed),
    # sps > 2*m_out for the real twin: the cascade behind its R2C halfband
    # runs at twice the overall rate, and Ddcr needs that below 0.5.
    "MpskReceiverR": (
        lambda: MpskReceiverR(m=4, sps=16, m_out=4),
        lambda o, x: o.steps(x.real.astype(np.float32)),
    ),
    # Generators ignore the segment values, emitting len(seg) samples.
    "NCO": (
        lambda: NCO(0.01, 0),
        lambda o, seg: np.array(o.steps_u32(len(seg))),
    ),
    "AWGN": (
        lambda: AWGN(7, 1.0),
        lambda o, seg: np.array(o.generate(len(seg))),
    ),
    "PN": (
        lambda: PN(96, 1, 7),
        lambda o, seg: np.array(o.generate(len(seg))),
    ),
    "Gold": (
        lambda: Gold(),
        lambda o, seg: np.array(o.generate(len(seg))),
    ),
    # c_init = 0 holds register B at zero for good (gold's set_state admits
    # it from a zero seed); 247819 is a CRS c_init (cellular_core.h).
    "Gold3gpp (c_init=0)": (
        lambda: Gold3gpp(c_init=0),
        lambda o, seg: np.array(o.generate(len(seg))),
    ),
    "Gold3gpp": (
        lambda: Gold3gpp(c_init=247819),
        lambda o, seg: np.array(o.generate(len(seg))),
    ),
    # Tracking loops — carrier loops take complex baseband; LoopFilter takes a
    # real error stream (feed the segment's real part).
    "Costas": (
        lambda: Costas(0.01, 0.707, 0.0, 4, 0.0),
        lambda o, seg: np.array(o.steps(seg)),
    ),
    # Order 3 (docs/design/costas.md section 3): the third-order filter and
    # its rate travel too, and norm_rate is only settable there.
    "Costas (order 3)": (
        lambda: _costas_order3(),
        lambda o, seg: np.array(o.steps(seg)),
    ),
    "CarrierMpsk": (
        lambda: CarrierMpsk(0.01, 0.707, 0.0, 4, 0.0, 4),
        lambda o, seg: np.array(o.steps(seg)),
    ),
    "CarrierNda": (
        lambda: CarrierNda(0.01, 0.707, 0.0, 4, 2, 4),
        lambda o, seg: np.array(o.steps(seg)),
    ),
    # BPSK: the composer's denominators and block lock exist at M = 2 only,
    # so their values are probed on this row.
    "CarrierNda_m2": (
        lambda: CarrierNda(0.01, 0.707, 0.0, 4, 2, 2),
        lambda o, seg: np.array(o.steps(seg)),
    ),
    # The third order: its filter travels, and the setters it adds are only
    # taken there.
    "CarrierNda (order 3)": (
        lambda: _carrier_nda_order3(),
        lambda o, seg: np.array(o.steps(seg)),
    ),
    "LoopFilter": (
        lambda: LoopFilter(0.01, 0.707, 1.0),
        lambda o, seg: np.array(o.steps(seg.real.astype(np.float64))),
    ),
    # The third-order sibling: both accumulators (frequency and rate) must
    # travel, so a split that drops the rate shows in the second half.
    "StateFilter": (
        lambda: StateFilter(0.01, 1.0),
        lambda o, seg: np.array(o.steps(seg.real.astype(np.float64))),
    ),
    # The Kalman flavor: the covariance and the gains in force travel with
    # both accumulators, so a split during the high-gain start (a restored
    # covariance that is wrong shows in the second half's gains) is exact.
    "KalmanStateFilter": (
        lambda: KalmanStateFilter(sigma_e=1.0, sigma_a=2e-3),
        lambda o, seg: np.array(o.steps(seg.real.astype(np.float64))),
    ),
    # Feedforward symbol timing. Each segment is one block; the estimate
    # itself is the output, and the second segment's carries a rate only if
    # the symbol clock and the previous block came across in the blob.
    "SymbolTimingEstimator": (
        lambda: SymbolTimingEstimator(sps=4.3),
        lambda o, seg: np.array(
            [
                (e := o.estimate(seg)).tau,
                e.rate,
                e.quality,
                e.power,
                e.symbols,
                float(e.has_rate),
                e.eye,
            ]
        ),
    ),
    # The matched flavor: the same record, behind its own converter, whose
    # delay lines and terminal phase have to come across with the clock.
    "MatchedSymbolTimingEstimator": (
        lambda: MatchedSymbolTimingEstimator(sps=5.0, pulse="rrc"),
        lambda o, seg: np.array(
            [
                (e := o.estimate(seg)).tau,
                e.rate,
                e.quality,
                e.power,
                e.symbols,
                float(e.has_rate),
                e.eye,
            ]
        ),
    ),
    # Lock detector — a real metric stream wobbling across the hysteresis
    # band exercises both state-machine sides and the in-flight verify run.
    "LockDet": (
        lambda: LockDet(up_thresh=0.5, down_thresh=0.3, n_up=3, n_down=4),
        lambda o, seg: np.array(o.steps(seg.real.astype(np.float64))),
    ),
    # Detectors / correlators — running accumulator (or whole-struct), with the
    # opaque FFT plans + reference rebuilt by create().
    # One Correlator row per flavor with running state, each keyed by the
    # flavor `c.flavor` names.
    "Correlator[1d]": (
        lambda: Correlator(_REF16, dwell=5),
        _frame_feed("execute", 16),
    ),
    "Correlator[2d]": (
        lambda: Correlator(_REF16.reshape(4, 4), dwell=5),
        _frame_feed("execute", 16),
    ),
    # The delay-Doppler flavor: the same accumulator under its own magic,
    # with ny and ny_out as reject keys.
    "Correlator[delay_doppler]": (
        lambda: Correlator(_REF16[:4], doppler_rows=4, dwell=5, ny_out=8),
        _frame_feed("execute", 16),
    ),
    "PSD": (
        lambda: PSD(n=16, fs=1.0e6, window="hann", mode="mean", alpha=0.1),
        _frame_feed("accumulate", 16),
    ),
    # Spectrogram -- the framer carries up to nfft-1 samples across pushes, so
    # a push of any size leaves a partial frame in the blob. The feed pushes
    # the whole segment (not whole frames) so the carry is what resumes.
    "Spectrogram": (
        lambda: Spectrogram(nfft=16, hop=8, window="hann", mode="power"),
        _spectrogram_feed,
    ),
    "BurstDespreader": (
        lambda: BurstDespreader(code=_CODE31, sps=4),
        _burst_despreader_feed,
    ),
    # Viterbi — the path metrics, the survivor ring and its fill counter all
    # carry across calls, and the decoder is a link in a chain (behind the
    # receiver, in front of the R-S decoder) that is only checkpointable if
    # every link is. Fed real LLRs; the emitted bits are the observable.
    "Viterbi": (
        lambda: Viterbi(_CCSDS_POLY, k=7, depth=35),
        lambda o, seg: np.array(o.decode(seg.real.astype(np.float32))),
    ),
    # ConvEncoder — the shift register is the whole running state, and it is
    # the reason the object exists: an encoder resumed without it emits k-1
    # wrong symbols at the boundary, which decodes against a receiver of
    # one's own construction and against nothing else.
    # A modulator renders whole OFDM symbols, so the feed takes as many of the
    # segment's points as fill whole symbols (6 data subcarriers each); the
    # window's tail is what crosses the split.
    "Ofdm": (_make_ofdm, _ofdm_feed),
    "ConvEncoder": (
        lambda: ConvEncoder(_CCSDS_POLY, k=7, invert=0x2),
        lambda o, seg: np.array(o.encode((seg.real > 0).astype(np.uint8))),
    ),
    # Detectors / analyzer / generator — output is phase/threshold dependent,
    # so the post-block state blob is the resume observable.
    "Correlator[detector_1d]": (
        lambda: Correlator(_REF16, detect=1, dwell=3, threshold=0.0),
        _blob_after(lambda o, seg: o.push(seg)),
    ),
    "Correlator[detector_2d]": (
        lambda: Correlator(
            _REF16.reshape(4, 4), detect=1, dwell=3, threshold=0.0
        ),
        _blob_after(lambda o, seg: o.push(seg)),
    ),
    "Specan": (
        lambda: Specan(fs=1e6, span=1e5, rbw=1e3, navg=2),
        _blob_after(lambda o, seg: o.execute(seg)),
    ),
    "_SynthEngine": (
        lambda: _SynthEngine(),
        _blob_after(lambda o, seg: o.steps(len(seg))),
    ),
    "_SynthEngine[symbols]": (
        _make_symbols_engine,
        _blob_after(lambda o, seg: o.steps(len(seg))),
    ),
    "_SynthEngine[dsss]": (
        _make_dsss_engine,
        _blob_after(lambda o, seg: o.steps(len(seg))),
    ),
    "_SynthEngine[dsss-continuous]": (
        _make_dsss_cont_engine,
        _blob_after(lambda o, seg: o.steps(len(seg))),
    ),
    # PSDMF frequency refinement -- resumable state is the composed psd +
    # detector children's own running non-coherent averages plus the
    # carry buffer; design_snr=0.1 -> dwell_target=6686 (n_fft=16),
    # comfortably beyond the harness's 2048-sample stream so the object
    # never reaches its terminal (ready/give-up) state mid-test -- a
    # genuine in-progress resume, like PSD's/Correlator's own entries above.
    # Burst acquisition of a complex preamble: the engine's resumable state is
    # the partial frame in its ring plus the dwell counters. The 2048-sample
    # stream is not a whole number of 8 x 31 frames, so the cut lands
    # mid-frame. Compared on the blob, as the detectors are: the hits depend
    # on the whole running state.
    "Correlator[burst] (Zadoff-Chu)": (
        lambda: Correlator(
            _ZC31, framing="burst", reps=8, sample_rate=1.0e6, cn0_dbhz=50.0
        ),
        _blob_after(lambda o, seg: o.push(seg)),
    ),
    # The continuous search (#2078): its resumable state is the partial frame
    # in its ring, the non-coherent power accumulator and the dwell counters.
    # A frame is 62 samples (31 chips at 2 samples a chip, one Doppler bin)
    # and 60 dB-Hz sizes two non-coherent looks, so the 777-sample cut lands
    # mid-frame and mid-dwell. Compared on the blob, as the burst search is.
    "Correlator[continuous]": (
        lambda: Correlator(
            _NRZ31,
            framing="continuous",
            sample_rate=2.0e6,
            chip_rate=1.0e6,
            cn0_dbhz=60.0,
            doppler_uncertainty=1.0e3,
        ),
        _blob_after(lambda o, seg: o.push(seg)),
    ),
    # ...and the capture over it: the engine's state plus the history ring
    # and the pending bursts, nested.
    "BurstCapture (Zadoff-Chu)": (
        lambda: BurstCapture(
            _ZC31, burst_len=512, reps=8, fs=1.0e6, cn0_dbhz=50.0
        ),
        _blob_after(lambda o, seg: o.push(seg)),
    ),
    "CarrierAcquisition": (
        lambda: CarrierAcquisition(
            16000.0,
            1000.0,
            psd_template=np.array([], dtype=np.float32),
            resolution_hz=1000.0,
            zero_pad=1,
            design_snr=0.1,
        ),
        _blob_after(lambda o, seg: o.steps(seg)),
    ),
}


def _stream(n: int, seed: int) -> NDArray[np.complex64]:
    rng = np.random.default_rng(seed)
    return (rng.standard_normal(n) + 1j * rng.standard_normal(n)).astype(
        np.complex64
    )


@pytest.mark.parametrize("name", list(CASES))
def test_state_resume_is_bit_exact(name: str) -> None:
    make, feed = CASES[name]
    total, cut = 2048, 777  # odd cut → mid-state split
    x = _stream(total, seed=0)

    ref = make()
    feed(ref, x[:cut])
    tail = feed(ref, x[cut:])  # uninterrupted continuation

    a = make()
    feed(a, x[:cut])
    blob = a.get_state()
    assert isinstance(blob, bytes)
    assert len(blob) == a.state_bytes()

    b = make()  # a fresh, identically-built instance
    b.set_state(blob)
    assert np.array_equal(feed(b, x[cut:]), tail)


@pytest.mark.parametrize("name", list(CASES))
def test_state_blob_is_self_validating(name: str) -> None:
    make, feed = CASES[name]
    obj = make()
    feed(obj, _stream(256, seed=1))  # warm up some state
    blob = obj.get_state()

    with pytest.raises(ValueError):  # too short
        obj.set_state(blob[:-1])
    with pytest.raises(ValueError):  # too long
        obj.set_state(blob + b"\x00")
    with pytest.raises(ValueError):  # clobbered envelope magic
        obj.set_state(bytes([blob[0] ^ 0xFF]) + blob[1:])
    with pytest.raises(TypeError):  # not bytes
        obj.set_state(42)


def test_dll_refused_blob_changes_nothing() -> None:
    """A refused blob changes nothing on the instance that refused it
    (doppler#2092).

    A 4-segment Dll with the symbol aid on and a 42-segment one without it
    have blobs of the same size (56*38 = 32*64 + 8*10 bytes), so the
    binding's length check passes and the C restore is what refuses. It used
    to read the whole struct in first and check after, leaving the refusing
    instance with the blob's NULLs for its code and buffers. Asserted on the
    SAME instance: refused, the same blob after as before, and it tracks on
    exactly as an untouched twin does.
    """
    code = (np.arange(127, dtype=np.uint8) * 5 % 7 < 3).astype(np.uint8)

    def make(segments: int) -> Any:
        return Dll(
            code=code,
            sps=2,
            init_chip=0.0,
            bn=0.002,
            zeta=0.707,
            spacing=0.5,
            segments=segments,
        )

    aided = make(4)
    aided.set_symbol_period(9.5)
    b, twin = make(42), make(42)
    x = _stream(4 * 127 * 2, seed=3)
    for o in (aided, b, twin):
        o.steps(x)

    blob = aided.get_state()
    assert len(blob) == b.state_bytes()  # the collision the size check misses
    before = b.get_state()
    with pytest.raises(ValueError):
        b.set_state(blob)
    assert b.get_state() == before

    y = _stream(4 * 127 * 2, seed=4)
    assert np.array_equal(_track_feed(b, y), _track_feed(twin, y))


# Every Correlator row, by the flavor it builds: the cross-flavor refusal
# below offers each one's blob to every other.
_CORRELATOR_ROWS = [n for n in CASES if n.startswith("Correlator[")]


@pytest.mark.parametrize(
    ("src", "dst"),
    [(a, b) for a in _CORRELATOR_ROWS for b in _CORRELATOR_ROWS if a != b],
)
def test_correlator_flavor_blob_refused_by_every_other(
    src: str, dst: str
) -> None:
    """A blob from one Correlator flavor is refused by every other, and the
    refusing instance is left exactly as it was (#2752 step 4, section 6).

    One class serves seven flavors, and each flavor's blob names its own,
    so ``set_state`` must refuse a blob from another rather than read it as
    its own: the Python twin of the C ``_search_flavor_cross_load_check``.
    Refused is a ``ValueError``; unchanged is the target's own blob, read
    before and after, byte for byte.
    """
    make_src, feed_src = CASES[src]
    make_dst, feed_dst = CASES[dst]
    a = make_src()
    feed_src(a, _stream(256, seed=1))
    b = make_dst()
    feed_dst(b, _stream(256, seed=2))
    assert a.flavor != b.flavor
    blob, before = a.get_state(), b.get_state()
    with pytest.raises(ValueError):
        b.set_state(blob)
    assert b.get_state() == before
