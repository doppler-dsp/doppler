#!/usr/bin/env python3
"""MpskReceiver demo: constellation pull-in, loop convergence, and BER.

Generates ``docs/assets/mpsk_receiver_demo.png`` (committed gallery asset):

  - Left   — QPSK received constellation, acquisition transient vs locked tail
             (a phase-rotating cloud collapses onto the 4 clusters).
  - Middle — the tracked carrier frequency and lock metric converging.
  - Right  — symbol error rate vs matched-filter Es/N0 for BPSK / QPSK / 8PSK,
             measured (M-th-power NDA throughout) against the coherent
             M-PSK bound, ~1-2 dB implementation loss.

Run:  uv run python src/doppler/examples/mpsk_receiver_demo.py
"""

from __future__ import annotations

import sys

# --8<-- [start:receiver]
import numpy as np

from doppler.ber import BerMeter, ber_settle_syms, ber_theory_ser
from doppler.examples._extra import require
from doppler.track import MpskReceiver
from doppler.wfm import Composer, Segment

# A QPSK signal at 8 samples/symbol with a residual carrier offset, from
# wfmgen's built-in PSK source. `fs=1.0` is the normalised face: with no
# sample rate declared, `freq` IS cycles per sample, which is the unit the
# receiver's pull-in bound is stated in two comments below -- so the offset
# and the bound can be compared without a conversion in between.
iq = np.asarray(
    Composer(
        [
            Segment(
                type="qpsk",  # Gray-coded, on the pi/4 grid, unit power
                sps=8,
                fs=1.0,  # normalised: freq is cycles/sample
                freq=0.0015,  # the residual offset, in those units
                num_samples=4000 * 8,
                seed=0,
            )
        ]
    ).compose()
)

# One discriminator, blind from the first strobe: the M-th-power NDA error
# steers the shared LO whether or not anything has declared lock.
# bn_carrier is normalised to the SYMBOL rate, not the sample rate, and
# carrier PULL-IN range scales with it: acquiring a 0.0015 cyc/sample offset
# (0.012 cycles a symbol) from a cold start (init_norm_freq defaults to 0)
# needs ~0.04 here, where it sits at u = df*M/bn = 1.2 and settles within
# about 5/bn. (It was 0.02 while the loop ran 1.67 times wider than
# bn_carrier said, #3224.)
rx = MpskReceiver(
    m=4,
    sps=8,
    m_out=4,
    pulse="iandd",
    bn_carrier=0.04,
    bn_timing=0.01,
    # The lock statistic is normalised: ~1.0 at lock for every M, so this is a
    # plain fraction of what a locked constellation reads. It used to be scaled
    # per-M (QPSK peaked at 0.619), where 0.4 meant 0.4/0.619 = 65% of the
    # ceiling -- so 0.65 here is the SAME operating point, not a retune.
    lock_thresh=0.65,
)
sym = rx.steps(iq)  # recovered symbols (~ len(iq) / sps)
bits = rx.bits(iq)  # hard Gray bits, LSB-first per symbol
assert rx.locked == 1  # the carrier lock indicator declared
# --8<-- [end:receiver]

# --8<-- [start:level]
# Diagnosing a LEVEL problem: use `agc_gain_db`, not `lock`.
#
# The front end's AGC applies the exact reciprocal of the input level, so
# `agc_gain_db` is an ABSOLUTE reading -- "the input is this far from the
# level the cascade was built for" -- and not merely a trend. `lock` cannot
# see a level error at all: it is the M-th-power carrier statistic and
# `dp_carrier_nda_disc` divides out its own |z|^M, so it is invariant to
# amplitude by construction. Watching `lock` to find a level problem is
# watching the one readout that is blind to it.
levels, gains, locks_by_level = (0.25, 1.0, 4.0), [], []
for amp in levels:
    rx_l = MpskReceiver(
        m=4, sps=8, m_out=4, pulse="iandd", bn_carrier=0.02, bn_timing=0.01
    )
    rx_l.steps((iq * amp).astype(np.complex64))
    gains.append(rx_l.agc_gain_db)
    locks_by_level.append(rx_l.lock)

# The law: gain + 20*log10(amp) is CONSTANT. Each 4x step must move the gain
# by exactly 20*log10(4) = 12.04 dB, which is what makes the number absolute.
offsets = [g + 20 * np.log10(a) for g, a in zip(gains, levels)]
assert max(offsets) - min(offsets) < 0.05, (
    f"agc_gain_db is not the reciprocal of the level: offsets {offsets}"
)
# And `lock` is unmoved across the same 16x span -- the blind spot, asserted
# so that a change making `lock` level-sensitive shows up here as a failure
# rather than as a surprise in the field.
assert max(locks_by_level) - min(locks_by_level) < 0.05, (
    f"lock became level-sensitive: {locks_by_level}"
)
print(
    f"level 0.25/1/4 -> agc_gain_db "
    f"{gains[0]:+.2f}/{gains[1]:+.2f}/{gains[2]:+.2f} dB "
    f"(steps {gains[0] - gains[1]:.2f}, {gains[1] - gains[2]:.2f}); "
    f"lock {locks_by_level[0]:.3f}/{locks_by_level[1]:.3f}/"
    f"{locks_by_level[2]:.3f} -- blind to the level"
)
# --8<-- [end:level]

PHI0 = {2: 0.0, 4: np.pi / 4, 8: 0.0}


def _signal(m, sps, foff, esn0_db, nsym, seed):
    """Rectangular (I&D-matched) M-PSK at a carrier offset + AWGN.

    Built by wfmgen through its ``symbols`` source, which takes an arbitrary
    constellation stream and owns the oversampling, the carrier offset and
    the noise. That face is what lets ONE function serve every M here: the
    ``bits`` source's ``modulation`` reaches bpsk and qpsk only, so 8PSK
    could not be expressed through it, and a per-M branch is exactly the
    duplication this is replacing.

    The symbol array is also the BER truth, so nothing has to be recovered
    or assumed to score against it.

    What this replaces is `sigma = sqrt(sps / (2 * 10**(esn0_db/10)))` -- a
    matched-filter Es/N0 convention written out by hand, where the `sps` is
    the boxcar's noise-bandwidth term and the `2` splits it across I and Q.
    `snr_mode="esno"` states it once. Verified equivalent rather than
    assumed: with the noise off the two waveforms are byte-identical, and at
    Es/N0 10 dB both measure 10.0 dB at the matched-filter output.
    """
    rng = np.random.default_rng(seed)
    idx = rng.integers(0, m, nsym)
    syms = np.exp(1j * (2 * np.pi * idx / m + PHI0[m])).astype(np.complex64)
    iq = Composer(
        [
            Segment(
                type="symbols",
                symbols=syms,
                sps=sps,
                fs=1.0,  # normalised: foff is cycles/sample
                freq=foff,
                snr=esn0_db,
                snr_mode="esno",
                num_samples=nsym * sps,
                seed=seed,
            )
        ]
    ).compose()
    return np.asarray(iq).astype(np.complex64), idx


def _settle_floor(bn_timing, bn_carrier):
    """Symbols to allow for settling: `2*(5/bn_t + 5/bn_c)`.

    Delegates to `ber.ber_settle_syms` -- the C implementation is the only
    one. 5/Bn per loop, the two budgets ADD because the loops are cascaded,
    and the sum DOUBLES for joint tracking.
    """
    return ber_settle_syms(bn_timing, bn_carrier)


# --8<-- [start:measure]
MARKER = 256  # symbols of the truth the meter detects


def _measure(out, idx, m, settle):
    """The settled error rates, by the library's BER meter.

    :class:`~doppler.ber.BerMeter` detects a marker, a stretch of the
    transmitted symbols, in the output, against a false-alarm limit. That
    gives the lag, and which of its M phases the NDA carrier loop locked to.
    If the marker is not there the meter refuses. It never tries a lag or a
    rotation for the fewest errors, so a loop that slips to another phase
    after the marker reads as the errors it makes.

    Returns the meter, scored from ``settle`` symbols in to an eighth from
    the end, and whether a second marker, near the end, was found at the same
    lag and phase: the loop held throughout.
    """
    lo, hi = settle, out.size - out.size // 8
    assert hi - lo > 500 + 2 * MARKER, "too few settled symbols to measure"
    meter = BerMeter(m=m)
    meter.set_truth(idx.astype(np.uint8))
    found = []
    for t0 in (hi - 2 * MARKER, lo + MARKER):  # score() uses the latest
        assert meter.align(out, t0=t0, n_marker=MARKER), (
            "the symbols sent were not found in the output"
        )
        found.append((meter.lag, meter.phase))
    (lag1, phase1), (lag0, phase0) = found
    held = lag1 == lag0 and np.cos(phase1 - phase0) > np.cos(np.pi / m)
    meter.score(out, lo, hi)
    return meter, held


# --8<-- [end:measure]


def main(out_path: str = "mpsk_receiver_demo.png") -> None:
    require("matplotlib")
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    fig, (ax_c, ax_l, ax_b) = plt.subplots(1, 3, figsize=(13, 4.2))

    # ── Left + middle: QPSK pull-in and loop convergence ──────────────────
    # Seed the loop at zero while the signal carries a real offset, so the
    # acquisition transient (the cloud) is visible before lock.
    sps = 8
    foff = 0.0015
    bn_c, bn_t = 0.04, 0.01
    tx, idx = _signal(4, sps, foff=foff, esn0_db=20, nsym=4000, seed=1)
    rx = MpskReceiver(
        m=4,
        sps=sps,
        m_out=4,
        init_norm_freq=0.0,
        bn_carrier=bn_c,
        bn_timing=bn_t,
    )
    # process in fine blocks to log the loop state over time
    freqs, locks = [], []
    sym_chunks = []
    step = 256
    for i in range(0, tx.size, step):
        sym_chunks.append(rx.steps(tx[i : i + step]))
        freqs.append(rx.norm_freq)
        locks.append(rx.lock)
    out = np.concatenate(sym_chunks)
    # ── self-validation: the front-panel receiver really pulls in ────────
    # The tracked carrier must land on the injected offset, the lock
    # metric must rise well off its cold-start value, and the SETTLED tail
    # must decode the transmitted symbols essentially error-free (the
    # coherent QPSK SER at Es/N0 = 20 dB is ~1e-23). "Settled" is the
    # budget below, not a fraction of the record — measuring from 999
    # symbols reads SER 3.5e-2 on the same decode that is exactly 0 from
    # 1500, because the first 1500 are the joint acquisition transient.
    settle = _settle_floor(bn_t, bn_c)
    meter, held = _measure(out, idx, 4, settle)
    tail_ser = meter.ser()
    print(
        f"QPSK pull-in: freq err {abs(freqs[-1] - foff):.2e} cyc/sample, "
        f"lock {locks[0]:.2f} -> {locks[-1]:.2f}, "
        f"tail SER at most {tail_ser.hi:.1e}, {tail_ser.errors} errors in "
        f"{tail_ser.symbols} (from symbol {settle})"
    )
    assert abs(freqs[-1] - foff) < 1e-4, "carrier did not converge on f0"
    assert locks[-1] > 0.5, "lock metric never rose"
    assert held and tail_ser.hi < 3e-3, (
        "locked receiver failed to decode the symbols"
    )
    early = out[:120]
    tail = out[-400:]
    ax_c.scatter(
        early.real, early.imag, s=6, c="tab:red", alpha=0.5, label="acquiring"
    )
    ax_c.scatter(
        tail.real, tail.imag, s=6, c="tab:blue", alpha=0.6, label="locked"
    )
    ax_c.set_aspect("equal")
    ax_c.set_title("QPSK pull-in: cloud → 4 clusters", fontsize=10)
    ax_c.set_xlabel("I")
    ax_c.set_ylabel("Q")
    ax_c.legend(fontsize=8, loc="upper right")
    ax_c.grid(alpha=0.3)

    t = np.arange(len(freqs)) * step / sps
    ax_l.plot(t, freqs, "-", color="tab:green", lw=1.4, label="tracked freq")
    ax_l.axhline(foff, color="k", ls="--", lw=1.0, label="true f0")
    ax_l.set_xlabel("symbol index")
    ax_l.set_ylabel("tracked freq (cycles/sample)", color="tab:green")
    ax_l.tick_params(axis="y", labelcolor="tab:green")
    axr = ax_l.twinx()
    axr.plot(t, locks, "-", color="tab:purple", lw=1.4, label="lock")
    axr.set_ylabel("lock metric", color="tab:purple")
    axr.tick_params(axis="y", labelcolor="tab:purple")
    ax_l.set_title("Carrier acquisition + lock", fontsize=10)
    ax_l.grid(alpha=0.3)

    # ── Right: BER vs Es/N0 per M (M-th-power NDA throughout) ─────────────
    orders = [
        (2, "BPSK", "tab:blue"),
        (4, "QPSK", "tab:orange"),
        (8, "8PSK", "tab:green"),
    ]
    db_grid = np.arange(4, 17, 2.0)
    for m, name, col in orders:
        meas = []
        sers = {}
        for db in db_grid:
            tx2, idx2 = _signal(m, sps, 0.0005, db, nsym=20000, seed=100 + m)
            rxm = MpskReceiver(
                m=m,
                sps=sps,
                # m_out=8 is the default now, and this panel is the reason it
                # is: it measures against the coherent bound, and a
                # one-symbol-wide rectangle sampled only 4x/symbol leaves
                # 1-2 dB on the table (measured SER/theory 2.98/2.09/5.04 at
                # m_out=4 against 1.57/1.05/1.39 at 8, with EVM moving onto
                # -(Es/N0) exactly). Timing-error variance, not the carrier
                # loop -- the Gardner gate sits m_out/2 back. Passed
                # explicitly regardless, because this panel's claim is about
                # this value and should not move if the default ever does.
                m_out=8,
                init_norm_freq=0.0005,
                bn_carrier=0.005,
                bn_timing=0.005,
                lock_thresh=0.3,
            )
            out2 = rxm.steps(tx2)
            meter, held = _measure(out2, idx2, m, _settle_floor(0.005, 0.005))
            sers[db] = (meter.ser(), held)
            meas.append(meter.ber())
        # ── self-validation per order ─────────────────────────────────────
        # At the top of the grid the receiver decodes essentially
        # error-free; just above its acquisition threshold the measured
        # SER sits on the coherent bound to within the ~1-2 dB
        # implementation loss — a factor of a few in probability, never
        # orders of magnitude.
        top, held = sers[db_grid[-1]]
        assert held and top.hi < 2e-3, f"{name} did not decode at 16 dB"
        chk = {2: 6.0, 4: 8.0, 8: 14.0}[m]
        ser, held = sers[chk]
        assert held, f"{name} slipped at {chk:.0f} dB"
        bound = ber_theory_ser(m, 10 ** (chk / 10))
        print(
            f"{name}: SER/theory at Es/N0 {chk:.0f} dB = "
            f"{ser.p_hat / bound:.2f} "
            f"({ser.lo / bound:.2f} to {ser.hi / bound:.2f})"
        )
        assert 0.3 * bound < ser.lo and ser.hi < 3.0 * bound, (
            f"{name} SER departs from the bound"
        )
        slips = [db for db, (_, h) in sers.items() if not h]
        if slips:
            where = " and ".join(f"{db:.0f}" for db in slips)
            print(f"{name}: slips to another phase at Es/N0 {where} dB")
        th = [
            max(
                ber_theory_ser(m, 10 ** (d / 10)) / {2: 1, 4: 2, 8: 3}[m],
                1e-12,
            )
            for d in db_grid
        ]
        # Points with errors carry their interval; one without shows the most
        # its rate can be.
        some = [i for i, r in enumerate(meas) if r.errors]
        none = [i for i, r in enumerate(meas) if not r.errors]
        ax_b.errorbar(
            db_grid[some],
            [meas[i].p_hat for i in some],
            yerr=[
                [meas[i].p_hat - meas[i].lo for i in some],
                [meas[i].hi - meas[i].p_hat for i in some],
            ],
            fmt="o",
            ms=5,
            capsize=2,
            color=col,
            label=f"{name} meas",
        )
        ax_b.plot(
            db_grid[none], [meas[i].hi for i in none], "v", ms=5, color=col
        )
        ax_b.semilogy(
            db_grid, th, "-", color=col, alpha=0.6, label=f"{name} bound"
        )
    ax_b.set_xlabel("matched-filter Es/N0 (dB)")
    ax_b.set_ylabel("BER")
    ax_b.set_ylim(1e-6, 1)
    ax_b.set_title("BER vs Es/N0 (NDA throughout)", fontsize=10)
    ax_b.legend(fontsize=7, ncol=3, loc="lower left")
    ax_b.grid(alpha=0.3, which="both")

    fig.tight_layout()
    fig.savefig(out_path, dpi=120)
    print(f"wrote {out_path}")


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else "mpsk_receiver_demo.png")
