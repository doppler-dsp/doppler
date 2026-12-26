"""state_filter_fade_demo.py — a carrier loop through a half-second fade.

A carrier drifts at 1.2 kHz/s and the signal goes away for half a second.
The loop has no detector meanwhile. A frequency that is merely kept is 600 Hz
off when the signal returns; :class:`doppler.track.StateFilter` knows the
rate, so it carries the frequency on: ``mark()`` while the signal is good,
``coast()`` while it is away.

The rate a coast runs on has noise, and its error grows with the length of
the fade. ``set_rate_average()`` lowers it, and ``coast_noise()`` says
beforehand how far off a coast ends.

Two views (saved to a PNG): the carrier's frequency with the kept and the
coasted estimate, and the coast's error with and without the average against
the figure ``coast_noise()`` gives.

Run:  python -m doppler.examples.state_filter_fade_demo  [out.png]
"""

from __future__ import annotations

import sys

# --8<-- [start:coast]
import numpy as np

from doppler.examples._extra import require
from doppler.track import StateFilter

T = 250e-6  # one loop update, seconds
RATE = 1200.0  # the carrier's drift, Hz/s
NOISE = 0.09  # rms error of the detector, cycles
LOCKED, FADE = round(3.0 / T), round(0.5 / T)  # updates


def through_a_fade(seed, t_avg=0.0):
    """Track a drifting carrier, then coast; return the error in Hz.

    The detector is ideal but for its noise. The error is the frequency the
    carrier has less the loop's, over the locked part and the fade.
    """
    noise = NOISE * np.random.default_rng(seed).normal(size=LOCKED)
    loop = StateFilter(bn=0.0075, t=1.0)
    loop.set_rate_average(t_avg / T)  # in updates; 0 is no averaging
    # Nothing known: start from zero. The average starts on the rates the
    # loop finds, and forgets the pull-in in a few averaging times.
    loop.seed(0.0, 0.0)
    freq = phase = 0.0  # cycles per update; cycles
    err = np.empty(LOCKED + FADE)
    for n in range(LOCKED + FADE):
        if n < LOCKED:
            phase += freq
            phase -= loop.step(phase + noise[n])
            loop.mark()  # this estimate is good
        else:
            loop.coast()  # no signal: carry on along the marked rate
        freq += RATE * T * T
        err[n] = (freq - loop.integ) / T
    return err, loop


# --8<-- [end:coast]


def main(out_path: str = "state_filter_fade_demo.png") -> None:
    raw, raw_loop = through_a_fade(1)
    avg, avg_loop = through_a_fade(1, t_avg=0.3)

    # --8<-- [start:sizing]
    def predicted(loop, updates):
        """Rms error, in Hz, a coast of this many updates ends with."""
        return loop.coast_noise(NOISE, updates) / T

    # --8<-- [end:sizing]

    kept = RATE * FADE * T
    print(f"after {FADE * T:g} s without a signal at {RATE:g} Hz/s:")
    print(f"  frequency kept:            {kept:7.1f} Hz off")
    for name, err, loop in (
        ("coast", raw, raw_loop),
        ("coast, rate over 0.3 s", avg, avg_loop),
    ):
        print(
            f"  {name + ':':26s} {err[-1]:+7.2f} Hz off "
            f"(predicted rms {predicted(loop, FADE):.2f})"
        )

    # The prediction, against 100 fades of each loop: an rms over 100 is
    # known to 7%, so 4 of its standard deviations is 28%.
    for t_avg, loop in ((0.0, raw_loop), (0.3, avg_loop)):
        ends = [through_a_fade(s, t_avg)[0][-1] for s in range(100, 200)]
        ratio = np.sqrt(np.mean(np.square(ends))) / predicted(loop, FADE)
        print(f"  100 fades, average {t_avg:g} s: rms / predicted {ratio:.2f}")
        assert abs(ratio - 1.0) < 4 / np.sqrt(2 * 100)
    # Averaging the rate pays, and either coast beats a kept frequency.
    assert predicted(avg_loop, FADE) < predicted(raw_loop, FADE) / 4
    assert abs(raw[-1]) < 0.1 * kept

    require("matplotlib")
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    t = (np.arange(LOCKED + FADE) - LOCKED) * T
    away = np.arange(FADE + 1)
    on = t > -0.25
    truth = RATE * (t + LOCKED * T)
    held = np.where(t < 0, truth - avg, RATE * LOCKED * T)
    kept_c, avg_c, raw_c = "#257de0", "#00b894", "#f47230"

    fig, (a, b) = plt.subplots(2, 1, figsize=(9, 7), sharex=True)
    a.plot(t[on], held[on], color=kept_c, lw=2, label="frequency kept")
    a.plot(
        t[on], (truth - avg)[on], color=avg_c, lw=2, label="coast, averaged"
    )
    a.plot(t[on], truth[on], color="0.1", ls="--", lw=1.6, label="carrier")
    a.set_ylabel("carrier frequency (Hz)")
    a.set_title(
        f"A drift of {RATE:g} Hz/s through a fade: a kept frequency ends "
        f"{kept:.0f} Hz off",
        fontsize=10,
    )
    a.legend(fontsize=8, loc="upper left")

    for err, loop, color, name in (
        (raw, raw_loop, raw_c, "coast"),
        (avg, avg_loop, avg_c, "coast, rate averaged over 0.3 s"),
    ):
        band = 2 * np.array([predicted(loop, int(n)) for n in away[::50]])
        b.fill_between(
            away[::50] * T, -band, band, color=color, alpha=0.18, lw=0
        )
        b.plot(t[on], err[on], color=color, lw=1.6, label=name)
    b.set_ylabel("carrier less estimate (Hz)")
    b.set_xlabel("time since the signal went away (s)")
    b.set_title(
        "The coast's error, and twice the rms coast_noise() gives (shaded)",
        fontsize=10,
    )
    b.legend(fontsize=8, loc="upper left")
    for ax in (a, b):
        ax.axvline(0.0, color="0.6", lw=1)
        ax.grid(alpha=0.25)
        ax.spines[["top", "right"]].set_visible(False)
    fig.tight_layout()
    fig.savefig(out_path, dpi=120)
    print(f"wrote {out_path}")


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else "state_filter_fade_demo.png")
