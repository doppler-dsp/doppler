"""carrier_nda_fade_demo.py — a carrier loop at both orders through a dropout.

A BPSK carrier drifts at 100 Hz/s and goes away for half a second. A
second-order :class:`doppler.track.CarrierNda` keeps the frequency it had and
is about 50 Hz off when the signal returns. ``set_order(3, bn)`` gives the
loop an estimate of the drift, and it coasts along that.

Two views (saved to a PNG): the carrier with the frequency each loop holds,
and the error of each.

Run:  python -m doppler.examples.carrier_nda_fade_demo  [out.png]
"""

from __future__ import annotations

import sys

# --8<-- [start:track]
import numpy as np

from doppler.examples._extra import require
from doppler.track import CarrierNda

FS = 8000.0  # samples a second, 8 a symbol
BN = 0.004  # loop noise bandwidth, cycles a sample: 32 Hz
BLOCK = 80  # samples between two looks at the signal: 10 ms


def track(x, present, order):
    """Follow a carrier; ``present`` says, block by block, if it is there."""
    loop = CarrierNda(bn=BN, sps=8, n=2, m=2)
    loop.set_order(order, BN)
    if order == 3:
        loop.set_rate_average(0.3 * FS)  # 0.3 s, in updates
    freq = []
    for block, here in zip(x.reshape(-1, BLOCK), present):
        loop.set_coast(not here)
        loop.steps(block)
        if here and loop.locked:
            loop.hold_here()  # this estimate is good
        freq.append(loop.norm_freq * FS)
    return np.array(freq), loop


# --8<-- [end:track]

DRIFT = 100.0  # Hz/s
START, GONE, BACK, END = 0.0, 3.0, 3.5, 5.0  # s
ESN0_DB = 10.0


def scene(seed):
    """The samples, the carrier at each block's end, and when it is there."""
    rng = np.random.default_rng(seed)
    n = np.arange(round(END * FS))
    t = n / FS
    bits = np.repeat(rng.choice([-1.0, 1.0], n.size // 8), 8)
    on = (t < GONE) | (t >= BACK)
    x = on * bits * np.exp(1j * np.pi * DRIFT * t**2)
    sigma = np.sqrt(0.5 * 8 / 10 ** (ESN0_DB / 10))
    x = x + sigma * (rng.normal(size=n.size) + 1j * rng.normal(size=n.size))
    end = (np.arange(n.size // BLOCK) + 1) * BLOCK / FS
    return x.astype(np.complex64), end, on.reshape(-1, BLOCK).all(axis=1)


def main(out_path: str = "carrier_nda_fade_demo.png") -> None:
    x, t, present = scene(1)
    f2, _ = track(x, present, 2)
    f3, loop = track(x, present, 3)
    truth = DRIFT * t
    back = np.searchsorted(t, BACK)
    for name, f in (("order 2", f2), ("order 3", f3)):
        print(
            f"{name}: {f[back] - truth[back]:+8.1f} Hz off when the signal "
            f"returns, {f[-1] - truth[-1]:+8.1f} Hz at the end"
        )
    print(f"the drift order 3 found: {loop.norm_rate * FS**2:.0f} Hz/s")
    # 50 Hz is the drift over the dropout, and what order 2 cannot know.
    assert abs(f2[back] - truth[back] + DRIFT * (BACK - GONE)) < 10.0
    # Over other noise: order 3 is on the carrier at the end every time.
    for seed in range(100, 120):
        x, t, present = scene(seed)
        f, _ = track(x, present, 3)
        assert abs(f[-1] - truth[-1]) < BN * FS / 4
        f, _ = track(x, present, 2)
        assert abs(f[-1] - truth[-1]) > BN * FS / 4

    require("matplotlib")
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    two, three = "#257de0", "#00b894"
    fig, (a, b) = plt.subplots(2, 1, figsize=(9, 7), sharex=True)
    show = t > GONE - 1.0
    for ax in (a, b):
        ax.axvspan(GONE, BACK, color="0.5", alpha=0.15, lw=0)
        ax.grid(alpha=0.25)
        ax.spines[["top", "right"]].set_visible(False)
    a.plot(t[show], f2[show], color=two, lw=2, label="order 2")
    a.plot(t[show], f3[show], color=three, lw=2, label="order 3")
    a.plot(t[show], truth[show], color="0.1", ls="--", lw=1.6, label="carrier")
    a.set_ylabel("frequency (Hz)")
    a.set_title(
        f"A carrier drifting at {DRIFT:g} Hz/s, gone for "
        f"{BACK - GONE:g} s (shaded)",
        fontsize=10,
    )
    a.legend(fontsize=8, loc="upper left")
    b.plot(t[show], (f2 - truth)[show], color=two, lw=1.8, label="order 2")
    b.plot(t[show], (f3 - truth)[show], color=three, lw=1.8, label="order 3")
    b.set_ylabel("loop less carrier (Hz)")
    b.set_xlabel("time (s)")
    b.legend(fontsize=8, loc="lower left")
    fig.tight_layout()
    fig.savefig(out_path, dpi=120)
    print(f"wrote {out_path}")


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else "carrier_nda_fade_demo.png")
