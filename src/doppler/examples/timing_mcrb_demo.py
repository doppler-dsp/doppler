"""Symbol timing against the modified Cramér-Rao bound.

No unbiased estimate of the symbol timing from ``L`` symbols has a variance
below the modified Cramér-Rao bound (MCRB),
``1 / (8 pi^2 xi L Es/N0)``, where ``xi`` is the pulse's normalized
mean-square bandwidth as the receiver samples it
(:func:`doppler.estimation.timing_mcrb`; the derivation is
``docs/design/timing-estimator.md`` section 4.5).

This script measures :class:`doppler.estimation.SymbolTimingEstimator`
against that bound, from one block of 128 symbols, on the two pulses a
matched converter carries:

- the rectangle, averaged over each sample's own interval at 4.3 samples a
  symbol (the condition the estimator and the matched bank are designed
  for; a whole number of samples a symbol adds a sampling-phase bias,
  section 4.1);
- the root-raised cosine of roll-off 0.35 at 4 samples a symbol.

Each point is the spread of the estimate about its mean over independent
blocks: data, noise and the generator's seed change, the timing does not.
The estimator reads only the power line at the symbol rate, so it is not
efficient. It checks, and exits non-zero if either fails:

- every point's variance is at or above the bound (within the trials'
  statistical margin): a point below it would be a measurement defect;
- from 8 dB Es/N0 up, the estimator sits within 2.2 times the bound in
  rms. Measured: the rectangle settles at about 1.5 times. The root-raised
  cosine is 1.7 times at 8 dB and rises toward 1.9 at 16 dB, where the
  term of its variance that does not fall with Es/N0 (the data pattern's,
  section 4.1) begins to show against a bound that keeps falling.

Run:
    uv run python src/doppler/examples/timing_mcrb_demo.py
"""

from __future__ import annotations

from doppler.examples._extra import require

require("matplotlib")
import matplotlib

matplotlib.use("Agg")

import matplotlib.pyplot as plt

# --8<-- [start:measure]
import numpy as np

from doppler.estimation import SymbolTimingEstimator, timing_mcrb
from doppler.filter import MovingAverage
from doppler.resample import MatchedRateConverter
from doppler.wfm import Synth

L = 128  # symbols in a block
ESN0_DB = np.arange(0.0, 17.0, 2.0)
TRIALS = 200
LEAD = 8  # symbols the matched filter settles over, not estimated on

# The rectangle: generated at U samples a symbol and averaged over D, so
# each kept sample is the waveform's average over its own interval.
U, D = 43, 10
N_RECT = U / D  # 4.3 samples a symbol at the receiver
# The root-raised cosine, generated at the receiver's rate.
N_RRC, BETA, SPAN = 4, 0.35, 8

PULSE = {"rect": 0, "rrc": 1}  # DP_RC_PULSE_IANDD, DP_RC_PULSE_RRC


def block(pulse, esn0_db, seed):
    """One matched-filtered block of L symbols at Es/N0 ``esn0_db``.

    The generator draws the symbols, shapes them and adds the noise for
    ``esn0_db`` on its own grid. The rectangle is then averaged over D
    generator samples and kept one in D, which keeps the noise white and
    Es/N0 unchanged.
    """
    rng = np.random.default_rng(seed)
    nsym = L + 2 * LEAD
    syms = np.where(rng.integers(0, 2, nsym) > 0, 1.0, -1.0)
    if pulse == "rect":
        gen = Synth(
            type="symbols",
            symbols=syms.astype(np.complex64),
            pulse="rect",
            sps=U,
            fs=1.0,
            snr=esn0_db,
            snr_mode="esno",
            seed=seed,
        )
        x = np.asarray(gen.steps(nsym * U)).astype(np.complex64)
        x = np.asarray(MovingAverage(D).steps(x))[D - 1 :: D]
        sps = N_RECT
        mf = MatchedRateConverter(rate=1.0, pulse="iandd", pulse_sps=sps)
    else:
        gen = Synth(
            type="symbols",
            symbols=syms.astype(np.complex64),
            pulse="rrc",
            rrc_beta=BETA,
            rrc_span=SPAN,
            sps=N_RRC,
            fs=1.0,
            snr=esn0_db,
            snr_mode="esno",
            seed=seed,
        )
        x = np.asarray(gen.steps(nsym * N_RRC)).astype(np.complex64)
        sps = N_RRC
        mf = MatchedRateConverter(
            rate=1.0, pulse="rrc", beta=BETA, span=SPAN, pulse_sps=sps
        )
    y = np.asarray(mf.execute(x.astype(np.complex64)))
    first = round(LEAD * sps)
    return y[first : first + round(L * sps)], sps


def spread(pulse, esn0_db):
    """The estimate's rms about its mean, in symbols, over TRIALS blocks."""
    tau = np.empty(TRIALS)
    for k in range(TRIALS):
        y, sps = block(pulse, esn0_db, seed=1000 * int(esn0_db) + k + 1)
        tau[k] = SymbolTimingEstimator(sps=sps).estimate(y).tau
    # the timing is a phase of the symbol: its mean is a circular mean
    mean = np.angle(np.mean(np.exp(2j * np.pi * tau))) / (2 * np.pi)
    err = (tau - mean + 0.5) % 1.0 - 0.5
    return float(np.sqrt(np.mean(err**2)))


def bound(pulse, esn0_db):
    """The MCRB's rms, in symbols, for this pulse as the receiver sees it."""
    return timing_mcrb(PULSE[pulse], BETA, N_RECT, float(esn0_db), L) ** 0.5


# --8<-- [end:measure]


def main(out_path="timing_mcrb_demo.png"):
    colors = {"rect": "#2e6f9e", "rrc": "#c1666b"}
    labels = {
        "rect": f"rectangle, {N_RECT} samples a symbol",
        "rrc": f"root-raised cosine {BETA}, {N_RRC} samples a symbol",
    }
    # the variance's standard error over TRIALS blocks: a point is held
    # below the bound only by more than three of them
    margin = 1.0 - 3.0 * np.sqrt(2.0 / (TRIALS - 1))
    fig, ax = plt.subplots(figsize=(7.5, 4.8))
    for pulse in ("rect", "rrc"):
        meas = np.array([spread(pulse, e) for e in ESN0_DB])
        mcrb = np.array([bound(pulse, e) for e in ESN0_DB])
        ratio = meas / mcrb
        for e, m, b, r in zip(ESN0_DB, meas, mcrb, ratio):
            print(
                f"  {pulse:4s} {e:4.0f} dB: rms {m:.4f}, MCRB {b:.4f} "
                f"(x{r:.2f})"
            )
        below = meas**2 < margin * mcrb**2
        assert not below.any(), (
            f"{pulse}: below the MCRB at {ESN0_DB[below]} dB, a measurement "
            "defect"
        )
        high = ESN0_DB >= 8.0
        assert (ratio[high] < 2.2).all(), (
            f"{pulse}: {ratio[high].max():.2f} x the MCRB from 8 dB up"
        )
        ax.semilogy(
            ESN0_DB,
            meas,
            "o",
            color=colors[pulse],
            label=f"{labels[pulse]}: measured",
        )
        ax.semilogy(
            ESN0_DB,
            mcrb,
            "-",
            color=colors[pulse],
            label=f"{labels[pulse]}: MCRB",
        )
    ax.set_xlabel("Es/N0 (dB)")
    ax.set_ylabel("timing error rms (symbols)")
    ax.set_title(
        f"SymbolTimingEstimator from {L} symbols against the MCRB",
        fontsize=11,
    )
    ax.grid(alpha=0.3, which="both")
    ax.legend(fontsize=8)
    fig.tight_layout()
    fig.savefig(out_path, dpi=140)
    print(f"wrote {out_path}")


if __name__ == "__main__":
    main()
