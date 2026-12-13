"""The stimulus shared by the DSSS benchmarks and the async tests.

Two operating points live here. The synchronous `DsssReceiver`'s rows
(bench_dsss_receiver.py) take their code, rates and 64k block from the
constants at the top, so the sync and the benchmark agree on the geometry
every row is indexed by. The validated point is the one
`src/doppler/dsss/tests/test_dsss_receiver.py` validates: a 1023-chip Gold
code at 3 Mcps, 2 samples per chip, 2100 data symbols per second, a +50 Hz
residual.

The asynchronous rows use the CCSDS 415.1-B-1 point instead, through
:class:`Scene`: the emitters, the converter, the Doppler channel and the
noise, built from shipped objects. The pool and receiver benches and the
search-period test all stream through it, so the stimulus has one home.

Not a pytest fixture: import the constants and use them at the point of use.
"""

import numpy as np

from doppler.ccsds import ccsds415_chip_rate, ccsds415_scene
from doppler.impairment import DopplerChannel
from doppler.resample import RateConverter
from doppler.source import AWGN
from doppler.wfm import PN, Gold, Synth, wfm_awgn_amplitude

SF = 1023
CHIP_RATE = 3.0e6
SYM_RATE = 2100.0
SPC = 2
FS = CHIP_RATE * SPC
BLOCK_64K = 65_536

CODE = np.asarray(Gold().generate(SF)).astype(np.uint8)

#: The CCSDS 415.1-B-1 point the async rows run at: 11 MSa/s in, 3,000
#: symbols a second, 4 dB Es/N0 (the link's floor), a 275-symbol data-free
#: window in every 1,000-symbol frame.
FS_415 = 11e6
SYM_415 = 3000.0
ESN0_415 = 4.0
CODE_ONLY_SYM = 275
FRAME_SYM = 1000
#: Emitter k sits this many chips after emitter k-1, so no two share a lag.
LAG_CHIPS = 98.5
#: Symbols in each emitter's stream: the longest a row runs, with room.
STREAM_SYM = int(SYM_415 * 12)


def awgn_amplitude(esn0_db, fs, sym_rate):
    """Per-component AWGN sigma for an Es/N0 over one symbol's samples.

    The noise the async rows add is sized the way the C twin sizes its own:
    the Es/N0 spread over the ``fs / sym_rate`` samples of a symbol, as the
    shipped ``wfm_awgn_amplitude`` takes it.

    Parameters
    ----------
    esn0_db : float
        Es/N0 at the receiver input, dB.
    fs : float
        The receiver's input sample rate, samples a second.
    sym_rate : float
        Symbols a second.

    Returns
    -------
    float
        The sigma each of the complex noise's components takes.

    Examples
    --------
    >>> from doppler.dsss.benchmarks._async_stimulus import awgn_amplitude
    >>> round(awgn_amplitude(4.0, 11e6, 3000.0), 4) > 0
    True
    """
    return float(
        wfm_awgn_amplitude(esn0_db - 10.0 * np.log10(fs / sym_rate), 1.0)
    )


NOISE_415 = awgn_amplitude(ESN0_415, FS_415, SYM_415)


def code_period_samples(fc):
    """One code period at the input rate, whole samples, at carrier ``fc``.

    The pool groups its periods by the receiver's ``tsamps``, which is
    ``floor(code_len * spc)`` with ``spc`` the samples per chip at the input
    rate (native/src/async_dsss_receiver/async_dsss_receiver_core.c). So this
    is the floor, not the nearest integer: at 2.8 GHz the period is 2,750
    samples where the exact value is 2,750.5.

    Parameters
    ----------
    fc : float
        The carrier, F_fwd, Hz.

    Returns
    -------
    int
        Samples in one code period at FS_415.

    Examples
    --------
    >>> from doppler.dsss.benchmarks._async_stimulus import code_period_samples
    >>> code_period_samples(2.8e9)
    2750
    """
    return int(np.floor(SF * FS_415 / ccsds415_chip_rate(fc) + 1e-9))


def _payload(seed):
    """One emitter's PRBS data, one bit per symbol, with the data-free window
    of each frame zeroed: the window the search integrates across."""
    # PN's length is the register's, 15 bits (an m-sequence of 32,767), not
    # the number of symbols wanted; the stream takes what it needs of it.
    prbs = PN(seed=seed, length=15).generate(STREAM_SYM + 64)
    return np.where(
        np.arange(len(prbs)) % FRAME_SYM < CODE_ONLY_SYM, 0, prbs
    ).astype(np.uint8)


class _Emitter:
    """One emitter at the point, streamed a block at a time at FS.

    The library's continuous DSSS synth spreads its PRBS data at two samples
    a chip, a RateConverter takes that to FS, and a DopplerChannel holds the
    emitter's Doppler (no ramp). The emitter starts :data:`LAG_CHIPS` times
    its index after the first sample, as the C twin's does. The converter
    returns a number of samples that does not match what it was given, so
    the chain's output waits in a buffer until the caller asks for it.
    """

    def __init__(self, fc, doppler_hz, index):
        chip = ccsds415_chip_rate(fc)
        scene = ccsds415_scene(fc, 2.0, doppler_hz)
        self.syn = Synth(
            type="dsss",
            fs=2.0 * chip,
            sps=2,
            data_code=CODE.tobytes(),
            symbol_rate=SYM_415,
            data=_payload(100 + index).tobytes(),
        )
        self.rc = RateConverter(rate=scene.ratio)
        self.ch = DopplerChannel(
            fs=FS_415,
            carrier_hz=fc,
            doppler_ppm=scene.start_ppm,
            doppler_rate_ppm_s=0.0,
        )
        self.lead = round(LAG_CHIPS * index / chip * FS_415)
        self.stage = np.zeros(0, np.complex64)

    def next(self, n):
        """The next ``n`` samples of this emitter at FS, lag included."""
        parts, need = [], n
        if self.lead:
            z = min(self.lead, need)
            parts.append(np.zeros(z, np.complex64))
            self.lead -= z
            need -= z
        while need:
            if not len(self.stage):
                clean = self.syn.steps(4096)
                self.stage = self.ch.execute(self.rc.execute(clean))
                continue
            take = min(need, len(self.stage))
            parts.append(self.stage[:take])
            self.stage = self.stage[take:]
            need -= take
        return np.concatenate(parts)


class Scene:
    """Emitters on one carrier and the noise, streamed a block at a time.

    Each emitter is one :class:`_Emitter` on the point's code and PRBS; the
    AWGN is added once, after the emitters are summed, at the design Es/N0.
    With no emitters the stream is the noise alone, which is what the
    search-only rows measure.

    Parameters
    ----------
    fc : float
        The carrier, F_fwd, Hz: 2.2e9 or 2.8e9 at the point.
    dopplers_hz : sequence of float
        Each emitter's Doppler at the stream's first sample, Hz. It holds.
    noise_seed : int
        The AWGN's seed. The rows use the C twin's seeds, so the noise
        matches the C rows' noise sample for sample.

    Examples
    --------
    >>> from doppler.dsss.benchmarks._async_stimulus import Scene
    >>> x = Scene(2.2e9, [], noise_seed=7919).next(8)
    >>> x.shape, x.dtype
    ((8,), dtype('complex64'))
    """

    def __init__(self, fc, dopplers_hz, noise_seed):
        self._emitters = [
            _Emitter(fc, f, k) for k, f in enumerate(dopplers_hz)
        ]
        self._noise = AWGN(seed=noise_seed, amplitude=NOISE_415)

    def next(self, n):
        """The next ``n`` samples: every emitter summed, plus the noise."""
        x = self._noise.generate(n).astype(np.complex64)
        for e in self._emitters:
            x += e.next(n)
        return x
