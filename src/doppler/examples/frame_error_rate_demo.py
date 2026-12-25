"""A frame error rate you can quote: found, checked, and lost frames apart.

Short frames, each a 32-bit sync word, 64 bits of data and a CRC-16, go over
BPSK in white noise. The receiver knows only the sync word and the layout. It
looks for the word, checks the CRC, and hands both answers to `FrameMeter`,
which keeps the two ways to lose a frame apart:

- the sync word was not found;
- it was found, and the check failed.

The figure has both rates against Es/N0, with their 99 % intervals, on the
curves the bit error rate predicts.

Run:
    python -m doppler.examples.frame_error_rate_demo
"""

from __future__ import annotations

from doppler.examples._extra import require

require("matplotlib")
import matplotlib

matplotlib.use("Agg")

import matplotlib.pyplot as plt
import numpy as np

from doppler.ber import FrameMeter, ber_theory_ber
from doppler.detection import SyncFinder
from doppler.source import AWGN
from doppler.wfm import STAGE_CRC16, FrameDesc, wfm_awgn_amplitude

SYNC = np.array([0x1ACFFC1D >> i & 1 for i in range(31, -1, -1)], np.uint8)
DATA = 64
GAP = 40  # symbols before a frame, not known to the receiver
ESN0_DB = (0.0, 2.0, 4.0, 5.0, 6.0, 7.0)


# --8<-- [start:measure]
def frame(data):
    """Sync word, data, and a CRC-16 over the data."""
    d = FrameDesc()
    d.add_field("sync", SYNC)
    d.add_field("data", data)
    d.add_derived("check", 16)
    d.add_stage_over(STAGE_CRC16, "data", "check")
    d.build()
    return d


def measure(esn0_db, target_errors=200, seed=1):
    """Send frames until enough were lost; return the meter."""
    rng = np.random.default_rng(seed)
    noise = AWGN(seed=seed, amplitude=wfm_awgn_amplitude(esn0_db, 1.0))
    layout = frame(np.zeros(DATA, np.uint8))
    size = layout.bits().size
    finder = SyncFinder(SYNC)
    # As many wrong bits as leave 1 false find in 1,000 searches.
    allowed = finder.max_errors_for(GAP + size, pfa=1e-3)
    meter = FrameMeter(target_errors=target_errors)

    while not meter.enough:
        sent = np.concatenate(
            [
                rng.integers(0, 2, GAP, dtype=np.uint8),
                frame(rng.integers(0, 2, DATA, dtype=np.uint8)).bits(),
            ]
        )
        rx = 1.0 - 2.0 * sent + noise.generate(sent.size)
        bits = (rx.real < 0).astype(np.uint8)

        hit = finder.find(bits, allowed)
        got = bits[hit.offset :][:size] ^ hit.inverted
        found = hit.found and got.size == size
        # A frame that was not found is an error too: leave it out, and the
        # rate gets better as the receiver gets worse at finding frames.
        meter.add(
            sync_ok=int(found),
            crc=layout.crc_ok(got) if found else 0,
        )
    return meter


# --8<-- [end:measure]


def predicted(esn0_db, allowed):
    """Sync missed, and frame lost, from the bit error rate alone."""
    p = ber_theory_ber(2, 10 ** (esn0_db / 10))
    found = 0.0
    term = (1 - p) ** SYNC.size
    for k in range(allowed + 1):
        found += term
        term *= (SYNC.size - k) / (k + 1) * p / (1 - p)
    return 1 - found, 1 - found * (1 - p) ** (DATA + 16)


def main(out_path="frame_error_rate_demo.png"):
    n = GAP + SYNC.size + DATA + 16
    allowed = SyncFinder(SYNC).max_errors_for(n, pfa=1e-3)
    fine = np.linspace(ESN0_DB[0], ESN0_DB[-1], 80)
    curve = np.array([predicted(e, allowed) for e in fine])

    print(f"{'Es/N0':>6} {'frames':>7} {'lost':>5}  frame error rate")
    fer, miss, clear = [], [], []
    for e in ESN0_DB:
        meter = measure(e, seed=int(10 * e) + 7)
        r = meter.fer()
        s = meter.sync_miss()
        fer.append((r.p_hat, r.p_hat - r.lo, r.hi - r.p_hat))
        lost = meter.frames - meter.sync_detected
        if lost:
            miss.append((e, s.p_hat, s.p_hat - s.lo, s.hi - s.p_hat))
        else:  # none missed: the run still says how many there can be
            clear.append((e, s.hi))
        print(
            f"{e:6.1f} {meter.frames:7d} {meter.errors:5d}  "
            f"{r.p_hat:.2e} ({r.lo:.2e} to {r.hi:.2e})"
        )
        # The rate is the one the bit error rate predicts, at every point.
        _, want = predicted(e, allowed)
        assert r.lo < want < r.hi, f"{e} dB: {want:.3e} is not in {r}"
        want = predicted(e, allowed)[0]
        assert s.lo <= want <= s.hi, f"{e} dB: {want:.3e} is not in {s}"
        assert meter.errors == lost + meter.sync_detected - meter.crc_passed

    # Nearly every loss at 4 dB and up is a failed check, not a missed word.
    assert all(k[1] < 0.02 * f[0] for k, f in zip(miss, fer) if k[0] >= 4)

    fig, ax = plt.subplots(figsize=(7.5, 5.0))
    for rows, style, color, name in (
        ([(e, *f) for e, f in zip(ESN0_DB, fer)], "o", "#2e6f9e", "lost"),
        (miss, "s", "#c1666b", "sync word missed"),
    ):
        at, hat, down, up = np.array(rows).T
        ax.errorbar(
            at,
            hat,
            yerr=(down, up),
            fmt=style,
            color=color,
            capsize=3,
            label=f"{name}, measured, 99 % interval",
        )
    if clear:
        at, top = np.array(clear).T
        ax.errorbar(
            at,
            top,
            yerr=0.6 * top,
            uplims=True,
            fmt="none",
            color="#c1666b",
            label="no sync word missed: 99 % upper limit",
        )
    ax.semilogy(fine, curve[:, 1], color="#2e6f9e", lw=1.2, alpha=0.6)
    ax.semilogy(fine, curve[:, 0], color="#c1666b", lw=1.2, alpha=0.6)
    ax.plot([], [], color="0.4", lw=1.2, label="predicted")
    ax.set_yscale("log")
    ax.set_ylim(1e-5, 2.0)
    ax.set_xlabel("$E_s/N_0$ (dB)")
    ax.set_ylabel("share of frames sent")
    ax.set_title("Measured rates sit on the predicted curves", fontsize=11)
    ax.grid(alpha=0.3, which="both")
    ax.legend(fontsize=9, loc="lower left")
    fig.tight_layout()
    fig.savefig(out_path, dpi=140)
    print(f"wrote {out_path}")


if __name__ == "__main__":
    main()
