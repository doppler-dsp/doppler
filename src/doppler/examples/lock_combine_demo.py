"""lock_combine_demo.py -- one lock answer from a receiver's three loops.

The receiver of ``receiver_lock_demo.py`` has three lock flags: code, carrier
and symbol timing. An application wants one: is the link up. ``LockCombine``
watches the three objects and gives it, with no numbers asked.

Half way through, the signal stops and noise goes on. The answer
falls with the first flag that notices.

Then the promise: how often may that answer drop while the signal is good?
``size()`` chooses the verify counts for it, from what each flag knows about
its own checks.

Run:  python -m doppler.examples.lock_combine_demo  [out.png]
"""

from __future__ import annotations

import sys

import numpy as np

from doppler.detection import LockCombine
from doppler.examples._extra import require
from doppler.examples.receiver_lock_demo import TE, K, make_signal, run_chain
from doppler.source import AWGN

FS = 2e6  # samples a second into the code loop
SIGMA = 0.5  # noise, per rail, on a signal of amplitude 1


def make_scene():
    """The signal in noise, then as long again of noise alone."""
    code, rx = make_signal()
    stop = rx.size
    x = AWGN(seed=5, amplitude=SIGMA).generate(2 * stop).copy()
    x[:stop] += rx
    return code, x, stop


# --8<-- [start:watch]
def watch_link(code, x):
    """Every block's sample index, three flags and one answer."""
    lock, rows = LockCombine(), []

    def each_block(i, dll, costas, sync):
        if not rows:
            lock.watch(dll, costas, sync)
        rows.append(
            (i, *(not lock.down >> k & 1 for k in range(3)), lock.locked)
        )

    run_chain(code, x, each_block=each_block)
    return np.array(rows)


# --8<-- [end:watch]


# --8<-- [start:size]
def promise(dll, sync):
    """Size the code and timing flags so their answer keeps a promise."""
    lock = LockCombine()
    lock.watch(dll, sync)
    # SymbolSync states its own numbers when its lock is configured. The Dll
    # cannot: how often it misses depends on the C/N0 you design for. It
    # decides on 20 looks, each a K-th of a code period, at pfa 1e-3.
    lock.set_rates(0, interval=20 * TE / K, p_miss=0.01, p_false=1e-3)
    # Samples a second into each object: the Dll's input, and its partials.
    lock.size([FS, FS * K / TE])
    return lock.report()


# --8<-- [end:size]


def main(out_path="lock_combine_demo.png"):
    require("matplotlib")
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    code, x, stop = make_scene()
    rows = watch_link(code, x)
    at, flags, answer = rows[:, 0], rows[:, 1:4], rows[:, 4]
    assert (answer == flags.all(axis=1)).all()
    up = at[answer > 0]
    assert up.size and up[0] > 0  # it came up, and not at the start
    assert not answer[-1]  # and is down once the signal is gone
    fell = at[(at >= stop) & (answer == 0)][0]
    print(f"answer up at sample {up[0]:.0f}; the signal stops at {stop}, ")
    print(f"and the answer falls {(fell - stop) / FS * 1e3:.2f} ms later")

    dll, _, sync = run_chain(code, x[:stop])
    r = promise(dll, sync)
    print(
        f"over 600 s of good signal it drops with chance {r.drop_chance:.1e}"
    )
    print(f"a lost signal is reported in {r.loss_time * 1e3:.1f} ms")
    assert r.drop_chance <= 1e-3

    fig, ax = plt.subplots(figsize=(9, 3.8))
    names = ["code", "carrier", "timing", "LockCombine.locked"]
    colors = ["#1f77b4", "#ff7f0e", "#2ca02c", "#111111"]
    t = at / FS * 1e3
    for k, (_name, color) in enumerate(zip(names, colors)):
        base = (3 - k) * 1.3
        y = rows[:, k + 1]
        ax.fill_between(t, base, base + y, step="post", color=color, alpha=0.3)
        ax.step(t, base + y, where="post", color=color, lw=1.4)
    ax.axvline(stop / FS * 1e3, color="#c0392b", ls="--", lw=1.2)
    ax.text(
        stop / FS * 1e3, 5.1, " signal stops", color="#c0392b", va="bottom"
    )
    ax.set_yticks([(3 - k) * 1.3 + 0.5 for k in range(4)], names)
    ax.set_ylim(-0.2, 5.6)
    ax.set_xlabel("time (ms)")
    ax.set_title(
        "Three locks, one answer: up with the last, down with the first"
    )
    ax.grid(alpha=0.25, axis="x")
    fig.tight_layout()
    fig.savefig(out_path, dpi=120)
    print(f"wrote {out_path}")


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else "lock_combine_demo.png")
