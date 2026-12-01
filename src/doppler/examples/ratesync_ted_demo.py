"""BPSK at Es/N0 4 dB through `RateSync`, seen from the loop's telemetry.

One signal is recovered twice: with the opt-in derivative detector
(``ted="derivative"``, the "ML" detector, not certified) and with Gardner's,
at the same loop bandwidth.

The signal is the one the 4 dB timing runs use, made from shipped objects:
:class:`doppler.wfm.Synth` holds each random symbol for 64 samples,
:class:`doppler.impairment.DopplerChannel` runs its clock 0.7 ppm fast, and
:class:`doppler.filter.MovingAverage` averages 8 samples of which one is
kept. That leaves 8 samples a symbol, and a symbol edge that falls between
them shares its sample, as it does behind a front end that integrates.
:class:`doppler.source.AWGN` adds the noise.

**The loop starts itself** from the built-in estimator
(:meth:`doppler.track.RateSync.configure_acquisition`): 128 symbols an
attempt, until an estimate is good enough to start from. Until then the loop
is open.

The script checks what a reader would look for, and exits non-zero if either
detector fails it: it ends tracking with its output valid, and no stretch of
its decisions is wrong half the time, which is what a slipped symbol does.

Run:  python -m doppler.examples.ratesync_ted_demo  [out.png]
"""

from __future__ import annotations

import sys

# --8<-- [start:signal]
import numpy as np

from doppler.ber import BerMeter
from doppler.examples._extra import require
from doppler.filter import MovingAverage
from doppler.impairment import DopplerChannel
from doppler.source import AWGN
from doppler.telemetry import Telemetry
from doppler.track import RateSync
from doppler.wfm import Synth

SPS = 8  # samples a symbol at RateSync's input
HOLD = 64  # generator samples a symbol
STEP = HOLD // SPS  # generator samples averaged into one input sample
NSYM = 12000
ESN0_DB = 4.0
CLOCK_PPM = 0.7
M = 8  # RateSync's output samples a symbol
BN = 0.005  # loop noise bandwidth, per symbol
# The built-in estimator's start: it estimates over EST_SYMBOLS symbols,
# again and again, until an estimate's quality is EST_QUALITY or more. The
# quality is the one set for this pulse, this sps and this block length (see
# P4_QUALITY in native/validation/timing_loop_noise.c for what it rests on).
EST_SYMBOLS = 128
EST_QUALITY = 0.100306


def make_signal(nsym=NSYM, seed=1):
    """Return the input samples, the symbols sent and symbol 0's center.

    The center is in input samples from the first, from the generator's
    hold, the channel's published delay and dilation, and the average's own
    delay of ``(STEP - 1) / 2`` generator samples.
    """
    syms = np.random.default_rng(seed).integers(0, 2, nsym) * 2.0 - 1.0
    gen = Synth(
        type="symbols",
        symbols=syms.astype(np.complex64),
        sps=HOLD,
        fs=1.0,
        snr=100.0,  # 100 dB or more: no noise
    )
    held = np.asarray(gen.steps(nsym * HOLD))
    channel = DopplerChannel(fs=float(HOLD), doppler_ppm=CLOCK_PPM)
    moved = np.asarray(channel.execute(held))
    mean = np.asarray(MovingAverage(STEP).steps(moved))
    clean = mean[::STEP].copy()

    center = (0.5 * (HOLD - 1) + channel.delay_samples) / (
        1.0 + CLOCK_PPM * 1e-6
    )
    center = (center + 0.5 * (STEP - 1)) / STEP

    # Es is the clean samples' own average energy a symbol; N0 is the
    # noise power a sample, shared by I and Q.
    es = float(np.mean(np.abs(clean) ** 2)) * SPS
    n0 = es / 10.0 ** (ESN0_DB / 10.0)
    noise = AWGN(seed=seed + 1000, amplitude=float(np.sqrt(n0 / 2.0)))
    x = clean + np.asarray(noise.generate(len(clean)))
    return x.astype(np.complex64), syms, center


# --8<-- [end:signal]

# --8<-- [start:loop]
PROBES = ("e", "ctrl", "rate", "lock", "locked", "mu")


def recover(x, ted, start=None):
    """Run one detector over the signal.

    With ``start`` None the loop starts itself, from the built-in estimator.
    Otherwise it is told: ``start`` is a symbol center in input samples
    (:meth:`doppler.track.RateSync.seed`).

    Returns the symbols, one telemetry record a symbol of each of
    ``PROBES``, and the object, for its state at the end.
    """
    rs = RateSync(sps=SPS, pulse="iandd", m=M, bn=BN, ted=ted)
    tlm = Telemetry(1 << 17)
    rs.set_telemetry(tlm, "sync")
    if start is None:
        rs.configure_acquisition(EST_SYMBOLS, EST_QUALITY)
    else:
        rs.seed(start)
    y = np.asarray(rs.steps(x))
    got = tlm.read_dict()
    probes = {p: np.asarray(got[f"sync.{p}"]) for p in PROBES}
    if any(len(v) != len(y) for v in probes.values()):
        raise RuntimeError("the telemetry is not one record a symbol")
    return y, probes, rs


# --8<-- [end:loop]

# --8<-- [start:check]
WINDOW = 500  # symbols a stretch
# A slipped stream reads other symbols' data: half wrong. The received
# signal at 4 dB is wrong about one time in eighty. A quarter parts them.
MOST_WRONG = 0.25


def stretch_errors(y, syms):
    """Return the share of wrong decisions in each stretch of ``WINDOW``.

    The meter finds the lag once, near the start, and every stretch is
    scored at that lag, so a symbol gained or lost later shows.
    """
    meter = BerMeter(m=2)
    meter.set_truth((syms < 0).astype(np.uint8))
    meter.align(y, n_marker=WINDOW)
    if not meter.align_ok:
        raise RuntimeError("the symbols do not line up with those sent")
    shares = []
    for lo in range(WINDOW, len(y) - WINDOW + 1, WINDOW):
        meter.reset()
        meter.score(y, lo=lo, hi=lo + WINDOW)
        # symbols past the end of those sent are skipped, not scored
        if meter.symbols > WINDOW // 2:
            shares.append(meter.errors / meter.symbols)
    return np.array(shares)


# --8<-- [end:check]


def figure(runs, out):
    """Draw both detectors' telemetry, one column each."""
    require("matplotlib")
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    fig, axes = plt.subplots(4, 2, figsize=(11, 10), sharex=True, sharey="row")
    for col, (ted, (y, probes, _, _)) in enumerate(runs.items()):
        k = np.arange(len(y))
        axes[0, col].plot(k, y.real, ".", ms=0.8)
        axes[0, col].set_title(ted)
        axes[1, col].plot(k, probes["e"], ".", ms=0.8)
        # the probe is the tracked samples a symbol, sps / (1 + offset)
        offset = (SPS / probes["rate"] - 1.0) * 1e6
        axes[2, col].plot(k, offset, lw=0.8)
        axes[2, col].axhline(CLOCK_PPM, color="k", lw=0.8)
        axes[3, col].plot(k, probes["lock"], lw=0.8)
        axes[3, col].set_xlabel("symbol")
    for row, label in enumerate(
        (
            "recovered symbol (real)",
            "detector output",
            "clock offset (ppm), true in black",
            "lock statistic",
        )
    ):
        axes[row, 0].set_ylabel(label)
    fig.suptitle(
        f"BPSK, Es/N0 {ESN0_DB:g} dB, clock {CLOCK_PPM:g} ppm fast, "
        f"bn {BN:g}, started by the built-in estimator"
    )
    fig.tight_layout()
    fig.savefig(out, dpi=110)


def main():
    """Recover the signal both ways, check each, and draw them."""
    x, syms, _ = make_signal()
    runs = {}
    failed = False
    for ted in ("derivative", "gardner"):
        y, probes, rs = recover(x, ted)
        shares = stretch_errors(y, syms)
        ok = (
            rs.lifecycle == "tracking"
            and rs.valid
            and shares.max() < MOST_WRONG
        )
        failed = failed or not ok
        runs[ted] = (y, probes, rs, shares)
        print(
            f"{ted:10s} {len(y)} symbols, {rs.lifecycle}, "
            f"valid {bool(rs.valid)}, wrong decisions in a stretch of "
            f"{WINDOW}: {shares.min():.3f} to {shares.max():.3f}"
            f"{'' if ok else '  FAILED'}"
        )
    figure(runs, sys.argv[1] if len(sys.argv) > 1 else "ratesync_ted_demo.png")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
