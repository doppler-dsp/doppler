"""telemetry_fanin_demo.py — many emitters, one ring, one consumer.

Attaches three independent DSP objects to a **single** telemetry
context — an M-PSK receiver (``rx.*``), a DSSS code loop (``code0.*``)
and an AGC (``agc.*``) — and drives them block by block on one producer
thread while a single consumer drains the shared ring, demuxes by probe
name, and writes the capture to disk. This is the in-process model for
"take it all in": one ring, distinct prefixes, one ``read()`` loop.

The SPSC contract makes this safe by construction: *any number of
emitters* may share a context as long as they all step on one producer
thread (multiple threads or processes get a ring each — see the gallery
page for the NATS fan-in pattern that unifies those).

The scenario is built so every stream has a story:

  * ``rx``   — QPSK with a mid-stream outage: the carrier lock EMA
    (``rx.lock``) collapses, the verify-counted decision on it
    (``rx.car.locked``) withdraws, and both recover when the signal
    returns (the carrier is re-seeded during the outage, as a real
    outer acquisition would).
  * ``code0`` — PN-31 DSSS BPSK seeded half a chip off into a
    partial-correlation Dll: the code-lock CFAR statistic
    (``code0.lock``) climbs through pull-in and the verify-counted
    decision (``code0.locked``) declares once, two consecutive 20-look
    windows in.
  * ``agc``  — a -12 dB input level step: ``agc.gain_db`` ramps to
    re-level the output.

Run:  python -m doppler.examples.telemetry_fanin_demo  [out.png]
"""

from __future__ import annotations

import sys
import tempfile
from pathlib import Path

import numpy as np

from doppler.agc import AGC
from doppler.detection import det_threshold_noncoherent
from doppler.examples._extra import require
from doppler.telemetry import Telemetry
from doppler.track import Dll, MpskReceiver
from doppler.wfm import PN, Composer, Segment

SPS = 8  # rx samples/symbol
FOFF = 8e-4  # rx carrier offset, cycles/sample
CODE_LEN, CHIP_SPS = 31, 4  # ch0 spreading code / samples per chip
N_CLEAN = 3000 * SPS  # rx segment lengths, samples
N_OUT = 2000 * SPS
N = 2 * N_CLEAN + N_OUT  # common stream length for all three
BLK = 512  # producer block size (one set_now per block)


def _qpsk_seg(n_samples, snr_db, seed):
    """One wfmgen SEGMENT of rectangular-pulse QPSK with AWGN + FOFF.

    Returns the declaration rather than samples, because the three spans this
    demo needs — clean, outage, clean — are one scene rather than three
    waveforms that happen to be adjacent. See `sig_rx` below.

    `snr_mode="fs"` is per SAMPLE: the outage arm runs at -10 dB, which is
    only a sensible number when it means "noise is 10 dB above the signal in
    the full band". As an Es/N0 it would be a different, milder impairment.
    """
    return Segment(
        type="qpsk",
        sps=SPS,
        fs=1.0,  # normalised: FOFF is cycles/sample
        freq=FOFF,
        snr=snr_db,
        snr_mode="fs",
        num_samples=n_samples,
        seed=seed,
    )


def _mseq31():
    """Length-31 m-sequence — a low-sidelobe PN code, from the library.

    The code-lock detector's CFAR reference correlates at a random
    off-peak chip offset, which is only signal-free for a code with low
    periodic autocorrelation sidelobes (an m-sequence's are -1/31); a
    degenerate code (e.g. alternating 0/1, whose autocorrelation is
    2-periodic) would put signal in the noise tap and kill the ratio.

    `PN(length=5)` is that sequence and 2^5 - 1 = 31 fills the period
    exactly, so the five-line LFSR this replaces was a second implementation
    of a generator the library already owns. Checked rather than trusted:
    its off-peak autocorrelation is -1 at every one of the 30 non-zero lags.
    """
    return PN(length=5).generate(31)


def main(out_path="telemetry_fanin_demo.png"):
    require("matplotlib")
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    # ── the three emitters, one shared context ──────────────────────
    tlm = Telemetry(1 << 14)

    rx = MpskReceiver(
        m=4,
        sps=SPS,
        init_norm_freq=FOFF,
        lock_thresh=0.4,
        bn_carrier=0.03,
    )
    rx.set_telemetry(tlm, "rx")

    code = _mseq31()
    ch = Dll(code=code, sps=CHIP_SPS, init_chip=0.5, bn=0.005, segments=4)
    ch.set_telemetry(tlm, "code0")

    agc = AGC(ref_db=0.0, loop_bw=0.0025, alpha=0.05)
    agc.set_telemetry(tlm, "agc")

    n_probes = len(tlm.probe_names)
    print(f"one ring, three emitters, {n_probes} probes:")
    for name, pid in sorted(tlm.probe_names.items()):
        print(f"  {pid:3d}  {name}")

    # ── per-emitter input streams (same length, shared sample clock) ─
    # ONE SCENE, three segments — not three waveforms concatenated. A
    # composer plays its segments back to back on a shared sample clock,
    # which is exactly what "the link degrades for a while and recovers"
    # is, so the outage becomes a declared span rather than an array seam.
    # The np.concatenate this replaces had to be told the lengths twice:
    # once to build each piece and again to know where the outage sat.
    sig_rx = Composer(
        [
            _qpsk_seg(N_CLEAN, 25.0, seed=4),
            _qpsk_seg(N_OUT, -10.0, seed=6),  # outage: noise-dominated
            _qpsk_seg(N_CLEAN, 25.0, seed=5),
        ]
    ).compose()
    rng_ch = np.random.default_rng(11)
    chips = (1.0 - 2.0 * (code % 2)).astype(np.complex64)
    sig_ch = np.tile(
        np.repeat(chips, CHIP_SPS), N // (CODE_LEN * CHIP_SPS) + 1
    )[:N]
    sig_ch = sig_ch + 0.126 * (  # ~15 dB/sample AWGN
        rng_ch.standard_normal(N) + 1j * rng_ch.standard_normal(N)
    ).astype(np.complex64)
    sig_agc = np.full(N, 0.5, np.complex64)
    sig_agc[N // 2 :] = 0.125  # -12 dB level step mid-stream

    # ── produce block-wise; the single consumer drains per block ────
    chunks = []
    reseeded = False
    for i in range(0, N, BLK):
        if not reseeded and i >= N_CLEAN + N_OUT:
            rx.norm_freq = FOFF  # acq re-seed on drop-back (outage walked
            reseeded = True  # the NCO; see the lockdet gallery page)
        tlm.set_now(i)
        rx.steps(sig_rx[i : i + BLK])
        ch.steps(sig_ch[i : i + BLK])
        agc.steps(sig_agc[i : i + BLK])
        chunks.append(tlm.read())  # ONE consumer, keeping up
    tlm.flush()  # a flag reports its changes, and here how it ends
    chunks.append(tlm.read())
    recs = np.concatenate(chunks)
    assert tlm.dropped == 0  # the drain cadence kept the ring ahead
    # Each emitter's records are in time order. Between emitters the order is
    # that of the steps() calls, a block at a time.
    for p in np.unique(recs["probe"]):
        n = recs["n"][recs["probe"] == p].astype(np.int64)
        assert np.all(np.diff(n) >= 0)

    # ── the disk model: the capture IS the wire format ───────────────
    cap = Path(tempfile.mkdtemp()) / "tlm_capture.npy"
    np.save(cap, recs)
    back = np.load(cap)
    assert np.array_equal(back, recs)
    print(f"\ncaptured {len(recs)} records ({recs.nbytes} bytes) -> {cap}")

    # ── demux by probe name (id -> per-source series) ────────────────
    def series(name):
        return recs[recs["probe"] == tlm.probe_id(name)]["value"]

    def at(name):
        return recs[recs["probe"] == tlm.probe_id(name)]["n"]

    per_emitter = {
        p: int(
            np.sum(
                [len(series(n)) for n in tlm.probe_names if n.startswith(p)]
            )
        )
        for p in ("rx.", "code0.", "agc.")
    }
    for p, cnt in per_emitter.items():
        print(f"  {p:5s} {cnt} records")

    # ── figure: three emitters on one shared sample axis ────────────
    # Each probe emits at a fixed event rate (per symbol / code period /
    # gain update), so the event ordinal maps back to sample time. A flag
    # emits only when it changes, so it is drawn as steps on its records'
    # `n`, which is on that one clock too, from set_now().
    lock = series("rx.lock")
    trk = series("rx.car.locked")
    clk = series("code0.lock")
    cld = series("code0.locked")
    gdb = series("agc.gain_db")
    t_rx = np.arange(lock.size) * SPS
    t_ch = np.arange(clk.size) * CODE_LEN * CHIP_SPS
    t_ag = np.arange(gdb.size) * (N // max(gdb.size, 1))

    fig, (ax0, ax1, ax2) = plt.subplots(3, 1, figsize=(9.6, 8.0), sharex=True)
    ax0.plot(t_rx, lock, lw=0.7, color="#607d8b", label="rx.lock")
    ax0.plot(
        at("rx.car.locked"),
        trk * 0.9,
        drawstyle="steps-post",
        lw=1.4,
        color="#1565c0",
        label="rx.car.locked (scaled)",
    )
    ax0.axvspan(N_CLEAN, N_CLEAN + N_OUT, color="#b71c1c", alpha=0.08)
    ax0.text(N_CLEAN + N_OUT / 2, 0.98, "outage", ha="center", color="#b71c1c")
    ax0.set_ylim(-0.6, 1.1)  # outage spikes clip; the story is the flags
    ax0.set_ylabel("rx")
    ax0.legend(loc="lower right", fontsize=8)
    ax0.set_title("one ring, three emitters, one consumer")

    eta = det_threshold_noncoherent(1e-3, 20)  # the default CFAR eta
    ax1.plot(t_ch, clk, lw=0.9, color="#607d8b", label="code0.lock")
    ax1.plot(
        at("code0.locked"),
        cld * clk.max(),
        drawstyle="steps-post",
        lw=1.4,
        color="#2e7d32",
        label="code0.locked (scaled)",
    )
    ax1.axhline(eta, color="#e65100", lw=1.0, ls="--", label="CFAR η")
    ax1.set_ylabel("code0")
    ax1.legend(loc="lower right", fontsize=8)

    ax2.plot(t_ag, gdb, lw=1.2, color="#e65100", label="agc.gain_db")
    ax2.axvline(N // 2, color="#b71c1c", lw=0.8, ls="--")
    ax2.text(
        N // 2,
        np.mean(gdb),
        "  -12 dB input step",
        color="#b71c1c",
        fontsize=8,
    )
    ax2.set_ylabel("agc, dB")
    ax2.set_xlabel("sample index")
    ax2.legend(loc="lower right", fontsize=8)

    fig.tight_layout()
    fig.savefig(out_path, dpi=110)
    print(f"wrote {out_path}")


if __name__ == "__main__":
    main(*sys.argv[1:2])
