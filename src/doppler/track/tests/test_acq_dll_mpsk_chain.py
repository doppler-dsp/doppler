"""Integration test: a real continuous-search hit seeding a real Dll seeding a
real MpskReceiver -- the full receive chain, not just the search->Dll
leg ``test_acq_dll_handoff.py`` already covers.

``test_async_dsss_receiver.py`` (despite its name) composes a genie-seeded
``Dll`` with ``Costas``/``SymbolSync``, a different architecture -- it does
not exercise ``MpskReceiver`` at all. This is the first test that drives
``Correlator -> Dll(segments) -> RateConverter -> MpskReceiver`` end to
end with a real acquisition search in front. See
``src/doppler/examples/dsss_receiver_demo.py`` (the gallery counterpart,
which runs the same chain composed into one ``DsssReceiver``, over more
epochs and plotted) for the full story this pins down as a fast, always-run
regression check.

The despreader's job is just to remove the code; ``Dll(segments=K)``'s
partial-correlation stream is a sub-multiple of the chip rate, nothing
more. ``RateConverter`` is what turns that into a clean samples/symbol
grid for a "normal" ``MpskReceiver``. Both ``test_resampled_chain_decodes``
and ``test_unresampled_chain_fails`` use the *same* ``Dll(segments=4)``
config -- the only difference is whether ``RateConverter`` sits in
between -- to isolate that the resample stage is what matters, not the
choice of ``segments``.
"""

import warnings

import numpy as np

from doppler.acquire import bin_to_signed
from doppler.correlation import Correlator
from doppler.resample import RateConverter
from doppler.track import Dll, MpskReceiver
from doppler.wfm import Gold

from ._mpsk_rx_harness import coherent_errors

SF = 1023  # CCSDS 415.0-G-1 command-link Gold code period
CHIP_RATE = 3.0e6  # Hz
SYM_RATE = 2100.0  # Hz -- chips/symbol = 1428.6, non-integer (asynchronous)
SPC = 2  # samples/chip
FS = CHIP_RATE * SPC
TE = SF * SPC  # samples per code epoch
TSYM = FS / SYM_RATE  # samples per symbol
DOPPLER_HZ = 50.0
PRE_SILENCE = TE * 5 + 311  # not a whole number of epochs

CODE = np.asarray(Gold().generate(SF)).astype(np.uint8)
_CSIGN = np.where(CODE & 1, -1.0, 1.0)

CN0_DBHZ = 97.0  # matches the gallery example's operating point
K = 4  # Dll's own tracking-optimal segments (Stage 2)
MPSK_SPS = 8  # MpskReceiver's own constructor default
MPSK_M_OUT = 4  # terminal outputs/symbol (was `n`, the retired NDA arm)


def _make_signal(n_sym, seed):
    rng = np.random.default_rng(seed)
    n = int(n_sym * TSYM) + 2 * TE
    idx = np.arange(n)
    data = (rng.integers(0, 2, n_sym + 4) * 2 - 1).astype(float)
    si = np.clip(np.floor(idx / TSYM).astype(int), 0, len(data) - 1)
    cph = (idx / SPC).astype(int) % SF
    sig = data[si] * _CSIGN[cph] * np.exp(2j * np.pi * (DOPPLER_HZ / FS) * idx)
    amp_snr = np.sqrt(10.0 ** (CN0_DBHZ / 10.0) / FS)
    sigma = 1.0 / amp_snr
    total_n = int(PRE_SILENCE) + n
    noise = (sigma / np.sqrt(2.0)) * (
        rng.standard_normal(total_n) + 1j * rng.standard_normal(total_n)
    )
    x = np.concatenate([np.zeros(int(PRE_SILENCE)), sig]).astype(
        np.complex64
    ) + noise.astype(np.complex64)
    return x, data


def _acquire(x):
    with warnings.catch_warnings():
        warnings.simplefilter("ignore", UserWarning)
        acq = Correlator(
            _CSIGN.astype(np.complex64),
            framing="continuous",
            sample_rate=SPC * CHIP_RATE,
            chip_rate=CHIP_RATE,
            cn0_dbhz=55.0,
            doppler_uncertainty=100.0,
            symbol_rate=SYM_RATE,
            pfa=1e-3,
            pd=0.9,
        )
    frame = acq.code_bins * acq.doppler_bins
    pos = 0
    while pos + frame <= len(x):
        hits = acq.push(x[pos : pos + frame])
        if len(hits):
            return hits[0], pos, acq
        pos += frame
    return None, None, acq


def _decode_errors(syms, data, data_start):
    """`(errors, symbols)` past the first third, or `None` when refused.

    The shared meter detects the lag, within 100 symbols of where the
    hand-over says the data starts, and the sign.
    """
    sent = (data[data_start:] < 0).astype(np.uint8)  # +1 is symbol 0
    return coherent_errors(syms, sent, 2, len(syms) // 3, lag_span=100)


def _chain(x, s0, chip_phase, doppler_hz_est, resample: bool):
    dll = Dll(CODE, SPC, chip_phase, 0.002, 0.707, 0.5, segments=K)
    rest = x[s0:]
    nep = len(rest) // TE
    parts = [dll.steps(rest[e * TE : (e + 1) * TE]) for e in range(nep)]
    part = np.concatenate(parts)

    partial_rate = FS * K / TE
    if resample:
        target_rate = MPSK_SPS * SYM_RATE
        rc = RateConverter(rate=target_rate / partial_rate)
        stream = rc.execute(part)
        norm_freq = doppler_hz_est / target_rate
        sps, m_out = MPSK_SPS, MPSK_M_OUT
    else:
        stream = part
        norm_freq = doppler_hz_est / partial_rate
        sps = round(K * TSYM / TE)
        # m_out must be EVEN and 2..8 (Gardner needs a half-symbol gate),
        # and the terminal stage cannot interpolate, so m_out <= sps.
        m_out = next(c for c in (4, 2) if sps % c == 0 and sps >= c)

    rx = MpskReceiver(
        m=2,
        sps=sps,
        m_out=m_out,
        pulse="iandd",
        # Pull-in range scales with bn_carrier, and acquisition hands
        # off a residual of ~+50 Hz = 0.030*Rs here. 0.01 is too narrow
        # to close that; 0.02 is the measured knee, 0.04 leaves margin.
        bn_carrier=0.04,
        bn_timing=0.01,
        lock_thresh=0.3,
        init_norm_freq=norm_freq,
    )
    syms = rx.steps(stream)
    return rx, syms


def _handoff(x):
    hit, hitpos, acq = _acquire(x)
    assert hit is not None, "acquisition failed to find the continuous code"
    dop_bin = int(hit["row"])
    doppler_bins = acq.doppler_bins
    # The library's own mapping (clib_common.h, exposed as
    # doppler.acquire.bin_to_signed): fftfreq's convention except at the
    # Nyquist bin, where it reports +n/2. The fold that was written out
    # here differed there -- harmless as a frequency (the two are
    # aliases) and not harmless as a seed, since it is a full span from
    # what the search meant.
    k_fold = bin_to_signed(dop_bin, doppler_bins)
    doppler_hz_est = k_fold * acq.doppler_res_hz
    chip_phase = float(hit["chip_phase"])
    frame = acq.code_bins * acq.doppler_bins
    s0 = hitpos + frame
    data_start = round((s0 - PRE_SILENCE) / TSYM)
    return s0, chip_phase, doppler_hz_est, data_start


def test_resampled_chain_decodes():
    """Dll(segments=4) -> RateConverter -> MpskReceiver(sps=8, m_out=4) --
    the correct architecture -- decodes cleanly."""
    x, data = _make_signal(n_sym=1500, seed=6)
    s0, chip_phase, doppler_hz_est, data_start = _handoff(x)
    rx, syms = _chain(x, s0, chip_phase, doppler_hz_est, resample=True)
    got = _decode_errors(syms, data, data_start)
    assert got is not None, "the data was not found in the symbols"
    errors, symbols = got
    assert errors < 0.01 * symbols, f"{errors} errors in {symbols} symbols"
    assert rx.locked == 1, "MpskReceiver never declared carrier lock"


def test_unresampled_chain_fails():
    """The same Dll(segments=4) fed directly into MpskReceiver, with no
    resample stage (segments forced to double as sps) -- the earlier bug.
    Kept as a regression guard: proves the fix above is the resample
    stage, not the choice of segments."""
    x, data = _make_signal(n_sym=1500, seed=6)
    s0, chip_phase, doppler_hz_est, data_start = _handoff(x)
    _rx, syms = _chain(x, s0, chip_phase, doppler_hz_est, resample=False)
    # As many symbols as the chain that decodes, so the refusal below is
    # the meter's answer about them and not a record too short to judge.
    assert len(syms) > 1000
    got = _decode_errors(syms, data, data_start)
    assert got is None, (
        f"expected the un-resampled direct wiring to fail to decode at "
        f"segments={K}, but the data was found: (errors, symbols) = {got}"
    )
