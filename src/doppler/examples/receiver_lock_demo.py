"""receiver_lock_demo.py — a real closed-loop async DSSS receiver, watching
all three loops' lock decisions on one shared timeline.

Drives the same three-object composition proven end-to-end in
``src/doppler/track/tests/test_async_dsss_receiver.py`` —
``Dll(segments=K) -> Costas -> SymbolSync`` — but with a
``doppler.telemetry.Telemetry`` context attached to all three, so the
``.locked`` decision each loop declares (code, then carrier, then symbol
timing) can be read back and plotted together. This is the "tying it all
together" payoff of the lock-detector consistency pass: one shared
``lockdet_core.h`` decision rule, one shared telemetry bus, three
independent loops.

The signal starts on cold (no code, carrier, or timing knowledge) and the
receiver pulls all three in from scratch — the plot shows the real
acquisition cascade order: code locks first (it has the most processing
gain), then carrier, then symbol timing (which needs the carrier
de-rotated and the code removed before its own statistic is meaningful).

Run:  python -m doppler.examples.receiver_lock_demo  [out.png]
"""

from __future__ import annotations

import sys

# --8<-- [start:chain]
import numpy as np

from doppler.detection import det_verify_count
from doppler.examples._extra import require
from doppler.telemetry import Telemetry
from doppler.track import Costas, Dll, SymbolSync
from doppler.wfm import PN, Composer, Segment

SF, SPS, K = 127, 2, 8  # code chips, samples/chip, partials/epoch
TE = SF * SPS  # code-epoch length, samples
DSYM = 4e-3  # symbol-vs-code rate offset (independent, async clock)
F0 = 3e-4  # residual carrier after acquisition, cycles/sample
# The run is sized from what the slowest lock needs, so its margin is the
# rule's and not what is left over. SymbolSync locks last: its timing loop
# settles in about 5 / bn symbols (the loop filter's settling budget), and
# its lock then declares after N_UP consecutive passing decisions of AVGS
# symbols each (symsync's sizing: AVGS = 133 at pfa 1e-3 / pd 0.9, and N_UP
# from the same pfa and the library's per-decision budget of 1e-6,
# timing_lock_detector.md). That is
# DECLARE symbols; the run gives the lock twice that, so a change that
# doubles the time to declare still ends locked.
BN_TIMING = 0.02
AVGS = 133
N_UP = det_verify_count(1e-3, 1e-6)  # 2
DECLARE = AVGS * (-(-int(5 / BN_TIMING) // AVGS) + N_UP)  # 532 symbols
NSYM = 2 * DECLARE
# The telemetry ring holds the whole run: 17 probes, the Costas's seven once
# a partial (K a code epoch), the rest once an epoch, over NSYM symbols --
# about 71,000 records. A ring of 1 << 16 overflowed once the run grew to
# N_UP = 2, so this is the next power of two.
TLM_CAP = 1 << 17


def make_signal(seed=7):
    """Async-data DSSS-BPSK, cold start: no code/carrier/timing knowledge.

    wfmgen has this waveform as a first-class type. `--type dsss` with a
    `symbol_rate` selects the CONTINUOUS form, where the code repeats
    forever and the data rides it at a rate that is deliberately not a
    whole number of chips — which is the asynchronicity this whole demo
    exists to lock onto, and exactly what the hand-built index arithmetic
    (`si = floor((idx - 0.37*TE) / tsym)`) was expressing.

    The code is an m-sequence rather than a coin flip. SF = 127 is 2^7 - 1,
    so `PN(length=7)` fills the period exactly, and a DLL reads periodic
    autocorrelation sidelobes directly: an m-sequence's are a flat -1 at
    every non-zero lag, where `default_rng(7).integers(0, 2, 127)` had no
    such guarantee.
    """
    tsym = TE * (1.0 + DSYM)
    code = np.asarray(PN(length=7, seed=seed).generate(SF)).astype(np.uint8)
    rx = np.asarray(
        Composer(
            [
                Segment(
                    type="dsss",
                    data_code=code,  # code B, repeating forever
                    symbol_rate=1.0 / tsym,  # > 0 selects CONTINUOUS dsss
                    sps=SPS,  # samples per CHIP here, not per symbol
                    fs=1.0,  # normalised: F0 is cycles/sample
                    freq=F0,
                    num_samples=int(NSYM * tsym) + 2 * TE,
                    seed=seed,
                )
            ]
        ).compose()
    ).astype(np.complex64)
    return code, rx


def run_chain(code, rx, tlm=None, block=2 * TE, each_block=None):
    """Dll(segments=K) -> Costas -> boxcar MF -> SymbolSync, block-wise.

    Telemetry (if attached) is stamped with the RAW input sample index at
    the start of each block, so all three loops' probes -- despite running
    at different internal rates (epochs, partials, symbols) -- land on one
    shared timeline. ``each_block(i, dll, costas, sync)``, if given, is
    called after each block that produced symbols.
    """
    d = Dll(code, SPS, 0.0, 0.002, 0.707, 0.5, segments=K)
    cos = Costas(bn=0.02, zeta=0.707, tsamps=1)
    ss = SymbolSync(sps=round(K * (1.0 + DSYM)), bn=BN_TIMING, zeta=0.707)
    if tlm is not None:
        d.set_telemetry(tlm, "code")
        cos.set_telemetry(tlm, "car")
        ss.set_telemetry(tlm, "sync")
    for i in range(0, rx.size, block):
        if tlm is not None:
            tlm.set_now(i)
        part = d.steps(rx[i : i + block]).astype(np.complex64)
        if part.size == 0:
            # The stream's last block is shorter than an epoch, so it may
            # hold no partial: the Dll dumps its partials at the epoch's
            # end, and a block that starts exactly on the boundary has the
            # boundary either side of its first sample by an NCO step, set
            # by the build's arithmetic.
            continue
        wiped = cos.steps(part).astype(np.complex64)
        mf = np.convolve(wiped, np.ones(K), mode="same").astype(np.complex64)
        ss.steps(mf)
        if each_block is not None:
            each_block(i, d, cos, ss)
    return d, cos, ss


# --8<-- [end:chain]


def main(out_path="receiver_lock_demo.png"):
    require("matplotlib")
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    code, rx = make_signal()
    tlm = Telemetry(TLM_CAP)
    d, cos, ss = run_chain(code, rx, tlm)
    assert d.locked and cos.locked and ss.locked

    recs = tlm.read()
    assert tlm.dropped == 0

    fig, ax = plt.subplots(figsize=(9, 3.6))
    colors = {"code": "#1f77b4", "car": "#ff7f0e", "sync": "#2ca02c"}
    for i, prefix in enumerate(["code", "car", "sync"]):
        pid = tlm.probe_id(f"{prefix}.locked")
        r = recs[recs["probe"] == pid]
        y = r["value"].astype(float) + i * 1.15  # stack the three traces
        ax.step(r["n"], y, where="post", color=colors[prefix], lw=1.6)
        ax.text(
            r["n"][0],
            i * 1.15 + 0.5,
            f"{prefix}.locked",
            color=colors[prefix],
            fontsize=9,
            va="center",
            ha="right",
        )
    ax.set_xlabel("raw input sample index")
    ax.set_yticks([])
    ax.set_title(
        "Cold-start async DSSS receiver: Dll -> Costas -> SymbolSync\n"
        "the real acquisition cascade (code, then carrier, then timing)",
        fontsize=10,
    )
    ax.grid(alpha=0.25, axis="x")
    fig.tight_layout()
    fig.savefig(out_path, dpi=120)
    print(f"wrote {out_path}")


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else "receiver_lock_demo.png")
