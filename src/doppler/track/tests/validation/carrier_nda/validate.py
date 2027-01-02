#!/usr/bin/env python3
"""CarrierNda validation — produces this folder's certification evidence.

Writes ``results.md`` (the authoritative report), the plots it embeds, and
the raw sweeps under ``data/`` so any number in the report can be re-derived
without re-running the measurement.

Three phases, in order:

1. **Characterise** — measure complete behaviour across the input range and
   over time. Tables and plots, no verdicts.
2. **Review** — judge the characterisation: correct-by-design, or a gap.
3. **Limits** — the envelope a caller may rely on, asserted.

Every number is measured from the C through its own binding. Nothing here
models what the C ought to do, and nothing re-implements a measurement the
library already owns: the stimulus is ``doppler.wfm.Synth`` (carrier offset,
pulse shaping and the Es/N0 convention all its), the symbol labels are
``doppler.wfm.PN``, the constellation is ``doppler.mpsk.mpsk_map``, the EMA
coefficient the header derives is checked against
``doppler.detection.det_ema_alpha``, the closed-loop anchor is
``doppler.tests.loop_reference``, and the loop's internal signals come from
its own telemetry probes rather than from anything recomputed here.

**The header is the SSOT and it was read first.** `carrier_nda_core.h` states
the acquisition contract, what the arm window costs, and where the lock
threshold comes from; `test_carrier_nda_core.c` pins what a unit test can pin.
This report measures the LAWS those two state in prose — the ones a point
assertion cannot express — and section 1's claim table says, for every prose
claim in the header, which of the three carries it.

One surface deliberately does NOT appear here: ``dp_carrier_nda_disc()`` is
``JM_FORCEINLINE`` with no binding at all, so every claim about the
discriminator itself is reported **C-ONLY** with the C section that covers it
(see §2.1's note and finding `disc_forceinline_no_binding`). Measuring the loop
and calling it the detector is exactly the substitution
`docs/dev/contributing/validation.md` warns about.

Run:  make validate
"""

from __future__ import annotations

import sys
from dataclasses import dataclass, field
from math import isinf, sqrt
from pathlib import Path

import numpy as np
from scipy.stats import nct
from scipy.stats import t as student_t

from doppler.detection import det_ema_alpha
from doppler.mpsk import mpsk_map
from doppler.telemetry import Telemetry
from doppler.tests import loop_reference as ll
from doppler.tests._repo import build_dir, exe, repo_root
from doppler.tests._validation_common import (
    Report,
    cli,
    harness_blocks,
    wilson,
)
from doppler.track import CarrierNda
from doppler.wfm import PN, Synth

HERE = Path(__file__).parent
DATA = HERE / "data"
ROOT = repo_root(__file__)
#: The composed loop at the CCSDS 415.1 point, an update a code period: its
#: update takes a noise power and an arm sum, which no binding passes.
FADE = exe(build_dir(__file__) / "native/validation/validate_carrier_nda_fade")
DETECTORS = exe(
    build_dir(__file__) / "native/validation/validate_carrier_nda_detectors"
)

#: The shipped geometry, and the one every table defaults to: 8 samples per
#: symbol with `n = 4`, i.e. a **2-sample** moving-average arm. Both the arm
#: length and `m` move in their own sweeps (§2.4, §2.6, §2.7) because the
#: header's laws are stated across them, not at one point.
SPS = 8
N_ARM = 4
MS = (2, 4, 8)
#: `n` values swept, listed so `arm_len = SPS // n` runs 1, 2, 4, 8. The
#: arm_len = 1 row is the control: no averaging, so no data-transition loss
#: and no overlap between consecutive looks. Several laws in this report are
#: only attributable BECAUSE that row exists.
NS = (8, 4, 2, 1)

BN = 0.01
ZETA = 0.707

#: The standard carrier offset. Small enough to be inside the seeding window
#: (§2.5, `|df| <= bn/(4M)`) at the shipped `bn` and every M -- u = 0.24 at
#: M = 8 -- so a table about something else is never also a pull-in test. It
#: was 0.001 while the loop ran 1.67 times wider than `bn` said (#3224): u =
#: 0.8 at M = 8, past the corrected loop's window.
F0 = 0.0003

#: "Tracks": the mean tracked-frequency error under half the offset, a
#: relative test, so it means the same thing at whatever F0 the report runs.
TRACK_TOL = F0 / 2.0

#: `snr >= 100` is Synth's "clean" sentinel — no AWGN at all. Named rather
#: than written as a literal because a stray 99 silently adds noise to a
#: measurement whose whole point is that nothing else is present.
CLEAN = 100.0

NSYM = 8000

#: §2.1's and §2.2's realisations. A verdict from a few draws near an edge
#: is the draws' and the build's, not the loop's (#2952, #4153), so these
#: tables print how many draws passed and never a yes or no. Telemetry is
#: decimated by `ESNO_DECIM` to read the loop's own frequency probe.
ESNO_SEEDS = (7, 11, 13, 17, 19, 23, 29, 31)
ESNO_DECIM = 64

#: The draws where the report states a rate: M = 8's tracking edge, and how
#: often an RRC stream declares. 400 at about 2 ms each; none missing in 400
#: is under 1 % at 95 % confidence.
EDGE_SEEDS = tuple(range(101, 501))

#: The lock EMA's shipped coefficient (`DP_CARRIER_NDA_LOCK_ALPHA`) and the
#: analytic H0 standard deviation the header derives from it:
#: ``sqrt(Var_look * alpha/(2-alpha))`` with ``Var_look = 1/2`` exactly, for
#: every M. `DP_CARRIER_NDA_LOCK_NORM_SD` is that number as a macro; the C
#: test's section 15 pins the macro against the closed form, so this file
#: re-derives it rather than copying the digits.
ALPHA = 0.05
ANALYTIC_SD = sqrt(0.5 * ALPHA / (2.0 - ALPHA))

#: §2.7's noise record: samples, and how many the EMA's start-up drops.
H0_NSAMP = 200_000
H0_SKIP = 2_000

#: The smallest narrowing of the H0 spread §4 must catch, as a fraction of
#: it: the tolerance the 1-sample arm is held to against the derivation.
H0_NARROWING = 0.02
#: The chance §4's comparison fails a healthy loop, over all its geometries
#: together, and the chance it misses that narrowing in one of them.
H0_FALSE_RED = 1e-3
H0_MISS = 1e-3


def h0_draws() -> tuple[int, float, float]:
    """Noise draws the H0 comparison needs, its Student-t threshold, and the
    scatter of one draw's difference as a fraction of the spread.

    One record gives the spread to a relative error of
    ``sqrt(sum(rho_k**2) / (2 N))``: the EMA is a first-order filter, so
    ``rho_k = (1 - alpha)**|k|`` and the sum is
    ``(1 + q**2) / (1 - q**2)`` with ``q = 1 - alpha``. A difference of two
    spreads has `sqrt(2)` times that, taking them as independent. One draw
    cannot resolve the narrowing: the error is half of it, and a limit on one
    draw failed on whichever platform's rounding was unlucky (#2882).

    The mean over `n` draws is judged against its own standard error, so the
    threshold is Student's with ``n - 1`` degrees of freedom, and what the
    narrowing reads is noncentral t. `n` is the fewest draws at which that
    falls short of the threshold no oftener than `H0_MISS`.
    """
    q = 1.0 - ALPHA
    look = sqrt((1 + q * q) / (1 - q * q) / (2 * (H0_NSAMP - H0_SKIP)))
    sigma = sqrt(2.0) * look
    tail = H0_FALSE_RED / ((len(NS) - 1) * len(MS))
    for n in range(2, 1000):
        crit = float(student_t.isf(tail, n - 1))
        if nct.cdf(crit, n - 1, H0_NARROWING * sqrt(n) / sigma) <= H0_MISS:
            return n, crit, sigma
    raise AssertionError("no draw count resolves H0_NARROWING")


H0_DRAWS, H0_CRIT, H0_SIGMA = h0_draws()

#: The shipped decision rule, read back off a constructed object where it
#: matters. `CARRIER_NDA_LOCK_DEFAULT_UP` is private to `carrier_nda_core.c`,
#: which is finding `threshold_cited_wrong_macro`: the header's own
#: derivation cited a symbol its reader cannot reach. The Python face cannot
#: read it either, so this report exercises the rule through `configure_lock`
#: instead of asserting the constant.
UP_THRESH = 0.5
N_UP = 64

R = Report()


# ────────────────────────────────────────────────────────── stimulus
def tone(f0: float, nsamp: int, *, snr_db: float = CLEAN, seed: int = 7):
    """An unmodulated carrier at `f0` — the constant-modulus case.

    Generated by `Synth`, which owns the carrier-offset and the noise
    conventions, rather than by an exponential written here. The distinction
    is not cosmetic: this validator's whole §2.6 is a comparison against the
    constant-modulus reference, and a stimulus assembled from a different
    toolchain is a second waveform that has to be kept in agreement with the
    first by hand.
    """
    return np.asarray(
        Synth(
            type="tone",
            freq=f0,
            fs=1.0,
            snr=snr_db,
            snr_mode="fs",
            seed=seed,
        ).steps(nsamp)
    ).astype(np.complex64)


def noise_only(nsamp: int, *, seed: int = 7):
    """Pure noise, no carrier at all — the H0 input.

    The lock statistic is amplitude-invariant by construction (§2.9), so the
    noise LEVEL cannot reach the measurement and is deliberately not stated
    as a parameter: under H0 the limited sample's phase is uniform whatever
    the scale, which is the property §2.7 measures.
    """
    return np.asarray(
        Synth(type="noise", fs=1.0, seed=seed).steps(nsamp)
    ).astype(np.complex64)


def labels(m: int, nsym: int, *, seed: int = 1):
    """Random M-PSK labels from doppler's own PN generator.

    From `PN` — a 15-stage maximal-length sequence, period 32767 — rather
    than from numpy, for the reason the stimulus gate exists: this report
    characterises a C object and its stimulus should come from the C the
    object ships beside.

    Genuinely random consecutive symbols matter more here than the M-fold
    power law suggests. The discriminator is data-INDEPENDENT at lock, which
    is the whole point of an NDA detector, but §2.6 measures what the arm
    loses by averaging ACROSS symbol transitions — and transition density is
    a property of the sequence, so a strongly periodic stimulus would
    understate the loss.
    """
    bits_per = {2: 1, 4: 2, 8: 3}[m]
    raw = np.asarray(
        PN(poly=0, seed=seed, length=15).generate(nsym * bits_per)
    )
    bits = raw[: nsym * bits_per].astype(np.uint8).reshape(nsym, bits_per)
    weights = (1 << np.arange(bits_per)[::-1]).astype(np.uint8)
    return (bits * weights).sum(axis=1).astype(np.uint8)


def psk(
    m: int,
    f0: float,
    nsym: int = NSYM,
    *,
    sps: int = SPS,
    snr_db: float = CLEAN,
    pulse: str = "rect",
    seed: int = 7,
):
    """M-PSK on a carrier at `f0`, with NO symbol-timing alignment.

    The headline stimulus: the loop is handed a modulated stream and given
    no timing information whatsoever, which is the case the M-th power
    exists to make tractable.

    `pulse="rect"` is the default because it is the shape the header's
    arm-window claim is written about — a sample-and-hold symbol stream is
    what "the arm averages across data transitions" describes. `pulse="rrc"`
    is measured once, in §2.1, because it is a materially different regime
    (§2.2 and finding `track_vs_declare_envelopes` give what it costs).
    """
    points = mpsk_map(labels(m, nsym, seed=seed + 1), m)
    return np.asarray(
        Synth(
            type="symbols",
            symbols=points,
            sps=sps,
            pulse=pulse,
            rrc_beta=0.35,
            rrc_span=8,
            freq=f0,
            fs=1.0,
            snr=snr_db,
            snr_mode="esno",
            seed=seed,
        ).steps(nsym * sps)
    ).astype(np.complex64)


# ────────────────────────────────────────────────────────── measurement
def loop(m: int, *, n: int = N_ARM, bn: float = BN, sps: int = SPS):
    """A loop at the shipped defaults, seeded at zero — always a cold start."""
    return CarrierNda(bn=bn, zeta=ZETA, init_norm_freq=0.0, sps=sps, n=n, m=m)


def run(x, m: int, *, n: int = N_ARM, bn: float = BN, decim: int = 0):
    """Push one stream through a loop; return it, its output and its probes.

    With `decim`, the four telemetry channels are captured at that rate —
    the object's own instrumentation, rather than anything reconstructed
    from the outputs here. The ring is sized from the record so a long
    sweep cannot silently drop records and report a shorter run.
    """
    c = loop(m, n=n, bn=bn)
    tlm = None
    if decim:
        want = 4 * (len(x) // decim + 1)
        size = 1 << max(12, int(np.ceil(np.log2(max(want, 2)))) + 1)
        tlm = Telemetry(size)
        c.set_telemetry(tlm, "car", decim)
        # The flag beside its statistic, not only its changes.
        tlm.set_decim("car.locked", decim)
    y = np.asarray(c.steps(x))
    return c, y, (tlm.read_dict() if tlm is not None else {})


def draws(
    m: int, seeds: tuple[int, ...], **stimulus
) -> tuple[list[float], list[float], list[bool]]:
    """One M-PSK stream a seed, each through a loop started cold at zero.

    Parameters
    ----------
    m : int
        Constellation order.
    seeds : tuple of int
        One noise and data realisation each.
    **stimulus
        Passed to `psk`: the pulse or the Es/N0.

    Returns
    -------
    tuple of list
        The mean tracked-frequency error over the second half of each record,
        read from the object's own `car.freq` probe; the lock statistic at
        its end; and whether the loop declares there.
    """
    errs, stats, decl = [], [], []
    for s in seeds:
        c, _, t = run(
            psk(m, F0, NSYM, seed=s, **stimulus), m, decim=ESNO_DECIM
        )
        f = np.asarray(t["car.freq"])
        errs.append(abs(float(np.mean(f[len(f) // 2 :])) - F0))
        stats.append(c.lock)
        decl.append(bool(c.locked))
    return errs, stats, decl


def rate(k: int, n: int) -> str:
    """`k` of `n` as a percentage with its 95 % interval."""
    lo, hi = wilson(k, n)
    return f"{k / n:.1%} ({lo:.1%} to {hi:.1%} at 95 % confidence)"


def acquired(c, f0: float, *, rel: float = 0.05, floor: float = 1e-5) -> bool:
    """Did this loop end up tracking `f0`, and does it say so?

    Both halves, deliberately. The tracked frequency alone would call a
    SILENT false lock a success — §2.3 shows the loop sitting a whole `1/M`
    away with a lock statistic of +1.0000 — and `locked` alone would call
    the loud dead zone a success on the one run in twenty where the noise
    happens to clear the threshold for the verify count.
    """
    return bool(abs(c.norm_freq - f0) < max(rel * abs(f0), floor) and c.locked)


def capture_edge(
    bn: float, m: int, *, n: int = N_ARM, nsamp: int = 200_000
) -> float:
    """Largest carrier offset this configuration pulls in from cold, bisected.

    Answers a question with a stated budget, because the honest answer
    depends on one: pull-in TIME grows steeply with the offset (§2.5), so a
    "range" measured on a short record is really reporting the record. The
    budget is `nsamp` and it is quoted everywhere this is used.
    """

    def ok(f: float) -> bool:
        c, _, _ = run(tone(f, nsamp), m, n=n, bn=bn)
        return acquired(c, f)

    lo, hi = 1e-4, 0.4
    if not ok(lo):
        return float("nan")
    for _ in range(13):
        mid = 0.5 * (lo + hi)
        lo, hi = (mid, hi) if ok(mid) else (lo, mid)
    return lo


def pullin_samples(
    f0: float,
    bn: float,
    m: int,
    *,
    n: int = N_ARM,
    nsamp: int = 1_000_000,
    decim: int = 64,
    snr_db: float = CLEAN,
    seed: int = 7,
    tol_floor: float = 5e-4,
) -> int:
    """Samples until the tracked frequency reaches and stays within 5% of `f0`.

    Read off the object's own `car.freq` probe, and taken as the LAST
    excursion rather than the first arrival — a loop crossing its target on
    the way past has not settled, and a first-crossing measure reports the
    overshoot as the answer.

    `decim` is the probe's throttle and therefore the answer's RESOLUTION,
    so it is a parameter rather than a constant: §2.10 compares settling
    times that differ by a few percent, and at the default 64 every row of
    that table quantised to the same number and reported a perfect 1.00x
    agreement that was the sampling grid talking.

    `tol_floor` is the absolute part of the settling tolerance and it
    belongs to the NOISE, not to the loop. With noise present a 5%
    relative window at a small offset is tighter than the loop's own
    jitter, so a purely relative test reports a locked loop as never
    having settled -- measured, that alone turned 8/8 acquisitions at
    `u = 0.5` into 4/8 at 6 dB. Noiseless, the floor must be 0: §2.5
    compares offsets of `u * bn / M`, which shrink with M, so a FIXED
    absolute floor is a different relative criterion at each order and
    duly reported M = 8 settling in half the time of M = 2 at the same
    `u`. That was the floor being generous, not the loop being faster.

    Returns `nsamp` when the loop did not end up on `f0` at all, so a
    caller can tell "did not acquire" from "acquired late" by comparing
    against its own budget.
    """
    _, _, rec = run(
        tone(f0, nsamp, snr_db=snr_db, seed=seed), m, n=n, bn=bn, decim=decim
    )
    f = np.asarray(rec.get("car.freq", []))
    if f.size == 0:
        return nsamp
    tol = max(0.05 * abs(f0), tol_floor)
    if abs(f[-1] - f0) >= tol:
        return nsamp
    out = np.flatnonzero(np.abs(f - f0) > tol)
    return (int(out[-1]) + 1) * decim if out.size else 0


def u_max_for(
    t_const: float,
    m: int,
    bn: float,
    *,
    snr_db: float = CLEAN,
    seeds: tuple = (7,),
) -> float:
    """Largest `u = |df|*M/bn` that settles within `t_const` loop constants.

    The inverse of §2.5's law, and the form a composer actually needs: a
    coarse acquisition ahead of this loop has to place the residual inside
    a stated window, and the useful statement of that window is "seed
    within this, and be locked within that many loop time constants".

    Bisected on `u` rather than fitted from the forward sweep, because a
    fit would smooth exactly the knee being located. Every seed in `seeds`
    must clear the budget, so the answer is a worst case over the noise
    realisations rather than a median — a seeding rule that holds half the
    time is not a seeding rule.

    Returns NaN if even the smallest offset misses the budget, which is
    how a too-tight budget reports itself rather than returning a
    meaningless zero.
    """
    budget = int(t_const / bn * 1.5 + 20_000)

    def ok(u: float) -> bool:
        f0 = u * bn / m
        return all(
            pullin_samples(
                f0,
                bn,
                m,
                nsamp=budget,
                decim=8,
                snr_db=snr_db,
                seed=s,
                tol_floor=0.0 if snr_db >= CLEAN else 5e-4,
            )
            * bn
            <= t_const
            for s in seeds
        )

    lo, hi = 0.05, 40.0
    if not ok(lo):
        return float("nan")
    for _ in range(11):
        mid = 0.5 * (lo + hi)
        lo, hi = (mid, hi) if ok(mid) else (lo, mid)
    return lo


def h0_stats(m: int, *, n: int = N_ARM, nsamp: int = H0_NSAMP, seed: int = 13):
    """Mean, sd and worst excursion of the lock EMA on noise-only input.

    The first `H0_SKIP` samples are dropped: the EMA starts at 0 and its own
    transient is not the H0 law. That start is BELOW the H0 mean of zero
    only by chance, so including it biases the sd downward — the direction
    that would flatter the threshold.
    """
    _, _, rec = run(noise_only(nsamp, seed=seed), m, n=n, decim=1)
    v = np.asarray(rec["car.lock"])[H0_SKIP:]
    return float(v.mean()), float(v.std()), float(v.max())


def narrowing_t(wide, ref) -> float:
    """Mean of `wide - ref` over the draws, in its own standard errors."""
    d = np.asarray(wide) - np.asarray(ref)
    return float(d.mean() / (d.std(ddof=1) / sqrt(d.size)))


def false_declares(
    m: int, n: int, n_up: int, *, trials: int = 60, nsamp: int = 200_000
) -> int:
    """Trials, out of `trials`, in which `locked` ever asserts on pure noise.

    The whole trial is one `steps()` call and the verdict is read from the
    `car.locked` probe rather than from the property afterwards: `locked`
    drops again after `n_down` below-threshold samples, so an end-of-run
    poll misses every false lock that has already released — which is most
    of them.
    """
    bad = 0
    for t in range(trials):
        c = loop(m, n=n)
        c.configure_lock(UP_THRESH, 0.4, n_up, 32)
        tlm = Telemetry(1 << 12)
        c.set_telemetry(tlm, "car", 8192)
        c.steps(noise_only(nsamp, seed=7919 * t + 31 * m + n))
        lk = np.asarray(tlm.read_dict().get("car.locked", []))
        bad += int(lk.size > 0 and lk.max() > 0)
    return bad


def residual_carrier(y, m: int) -> float:
    """Frequency left in the de-rotated stream, cycles/sample.

    `steps()` returns the wiped-off samples, so over the settled tail this
    is whatever the loop failed to remove.

    **Measured through the object's own trick, not on the raw phase.** A
    line fitted to `unwrap(angle(y))` measures the DATA on any modulated
    row — the symbol sequence dominates the phase — and duly reported
    8.1e-4 cyc/sample of "residual carrier" on a stream whose tracked
    frequency was correct to 1.2e-7. Limiting the sample and raising it to
    the Mth power is exactly what `dp_carrier_nda_disc` does, and it strips
    the modulation for the same reason: what is left is M times the
    residual carrier phase, so the slope divided by M is the answer. The
    constant-modulus rows are unaffected by the change, which is the check
    that it measures the same quantity.

    Samples whose M-th power lost magnitude are dropped: an RRC stream
    passes through zero between symbols, and the phase of a near-zero
    sample is noise rather than a carrier.
    """
    u = y.astype(np.complex128)
    a = np.abs(u)
    u = np.where(a > 1e-12, u / np.maximum(a, 1e-12), 0.0)
    half = u.size // 2
    z = u[half:] ** m
    keep = np.abs(z) > 0.5
    if keep.sum() < 16:
        return float("nan")
    idx = np.arange(half, u.size)[keep]
    ph = np.unwrap(np.angle(z[keep]))
    return float(np.polyfit(idx, ph, 1)[0] / (2.0 * np.pi * m))


def _csv(path, cols, header: str) -> None:
    """Write one raw sweep, unless this run is measurement-only."""
    if R.write:
        np.savetxt(
            path,
            np.column_stack(cols),
            delimiter=",",
            header=header,
            comments="",
        )


# ═════════════════════════════════════════════════ 1. OBJECT SUMMARY
# Every prose claim carrier_nda_core.h makes, against test_carrier_nda_core.c,
# the C validation harnesses under native/validation/, and this report. The C
# section numbers are that file's own; `NEW` marks a section the campaign
# added and proved by sabotage before trusting it.
CLAIM_MAP: list[tuple[str, str, str]] = [
    (
        "C1",
        "locks with no data and no symbol timing — a bare carrier, or a "
        "modulated carrier before timing lock",
        "C §4 §5 + §2.1",
    ),
    (
        "C2",
        "per sample: NCO wipe-off, a free-running I/Q boxcar of `sps/n` "
        "samples, one output per input — no rate change",
        "C §2 + §2.1",
    ),
    (
        "C3",
        "the M-th power strips the data, so the discriminator is "
        "independent of the symbols and of symbol timing",
        "C §3 §5 + §2.1 §2.6",
    ),
    (
        "C4",
        "`phase_error` = `Im((z/|z|)^M)` scaled 1, 1/2, 1/4 so the S-curve "
        "slope at lock is 2 for every M",
        "**C-ONLY** — C §3 + `carrier_nda_scurve.c`; see "
        f"{R.ref('disc_forceinline_no_binding')}",
    ),
    (
        "C5",
        "`lock_signal` = `Re((z/|z|)^M)`, bounded in +-1 at every M and "
        "every input scale",
        "**C-ONLY** — C §14 NEW (with a vacuity precondition)",
    ),
    (
        "C6",
        "under H0 the per-look variance is 1/2 for EVERY M, so one "
        "`lock_thresh` is one Pfa at every order",
        "C §15 NEW + §2.7 — holds per-look; **NOT** through the arm, see "
        f"{R.ref('h0_variance_exact_look_not')}",
    ),
    (
        "C7",
        "the threshold chain: alpha = 0.05 -> N_eff = 39, sd_H0 = 0.1132, "
        "shipped 0.5 = eta 4.416",
        "C §15 NEW + §2.7 — alpha re-derived here from `det_ema_alpha`",
    ),
    (
        "C8",
        "the verify count is NOT sized by that Pfa and must not be; n_up = 8 "
        "false-locked 4 trials in 30, 64 was clean over 300",
        "§2.8 — reproduced, and localised to a geometry, see "
        f"{R.ref('h0_variance_exact_look_not')}",
    ),
    (
        "C9",
        "both outputs divide out the detector's own amplitude law, so the "
        "loop gain is invariant to input scale (1e-5 to 1e15, 6.5e-7 rel)",
        "C §9 (the detector, exact) + §2.9 (the loop, 8 decades)",
    ),
    (
        "C10",
        "there is no AGC in this loop and none is wanted",
        "C §9 + §2.9 — the claim that retired it",
    ),
    (
        "C11",
        "acquisition bound 1: loop capture, roughly `k*bn/M`, where pull-in "
        "is prompt — violating it is LOUD",
        "§2.3 §2.4 §2.5 — LOUD confirmed; `k*bn/M` bounds TIME, see "
        f"{R.ref('first_bound_right')}",
    ),
    (
        "C12",
        "acquisition bound 2: the aliasing ceiling `1/(2M)` cyc/sample, with "
        "stable false locks spaced `1/M` apart — violating it is SILENT",
        "§2.3 — spacing exact; the ceiling is never what binds, see "
        f"{R.ref('first_bound_right')}",
    ),
    (
        "C13",
        "both bounds scale as `1/M`, so 8PSK needs four times tighter tuning "
        "than BPSK at the same bandwidth",
        "§2.4 — exact to four digits at every arm length",
    ),
    (
        "C14",
        "nothing else in the loop depends on the update rate, so it is free "
        "margin for whoever picks it",
        "§2.4 — the ARM also moves the ceiling, see "
        f"{R.ref('first_bound_right')}",
    ),
    (
        "C15",
        "`n` sets the arm to `sps/n` samples and the window is not free: "
        "coherent gain falls as it widens",
        "§2.6 — direction confirmed",
    ),
    (
        "C16",
        "for the half-symbol arm the gain is `1/2 + 1/(M+1)` — 5/6, 7/10, "
        "11/18 — against unity for constant modulus",
        "§2.6 — unity confirmed; the closed form does **not** reproduce, "
        f"{R.ref('half_symbol_closed_form_wrong')}",
    ),
    (
        "C17",
        "`bn` is in cycles per sample and n-invariant: the arm emits every "
        "sample, so `n` only sets the window length",
        "C §7 + §2.10",
    ),
    (
        "C18",
        "the tracked carrier is the NCO centre plus the loop integrator; the "
        "instantaneous command is `get_nco_freq`",
        "**C-ONLY** — unreachable from Python, see "
        f"{R.ref('get_nco_freq_readout')}",
    ),
    (
        "C19",
        "lifecycle: m in {2,4,8}, `sps % n == 0`, "
        "`sps/n <= DP_BOXCAR_MAX_LEN`; "
        "init == create; destroy may be NULL",
        "C §1 §2 + §2.11",
    ),
    (
        "C20",
        "`reset` re-seeds to the create-time frequency with zero phase and "
        "clears arm, integrator, lock EMA and lock decision; config survives",
        "C §6 + §2.11",
    ),
    (
        "C21",
        "seven telemetry probes at the sample rate, `decim` the throttle, and "
        "the attach fails WHOLE",
        "C telemetry + §2.11",
    ),
    (
        "C22",
        "pointer-free POD state: a whole-struct snapshot resumes the loop "
        "exactly, and the envelope rejects a clobbered blob",
        "C serializable + §2.11",
    ),
    (
        "C23",
        "a NaN or degenerate arm sample yields zero, never a NaN into the "
        "loop filter",
        "**C-ONLY** — C §9 (`dp_carrier_nda_disc(0)` is exactly zero)",
    ),
    (
        "C24",
        "the M-fold ambiguity is resolved downstream; the loop resolves to "
        "one of m carrier phases",
        "§2.1 §2.3 — and the unstable equilibrium it implies, "
        f"{R.ref('fold_ambiguity_sharp_edge_worth')}",
    ),
    (
        "C25",
        "`set_order(3, bn)` changes a live loop's order: the frequency and "
        "the hold point's go with it, and every refusal changes nothing",
        "C §23a, and `test_carrier_nda_order3.py` for the exceptions",
    ),
    (
        "C26",
        "at order 3 the loop follows a frequency ramp with no steady error",
        "C §23b + §2.14",
    ),
    (
        "C27",
        "at order 3 a coast goes on along the marked ramp, one `hold()` or "
        "`update()` a period, and a second coast in the same dropout is the "
        "first one continued, with a `hold_here()` or without",
        "C §23c, §23f + §2.15",
    ),
    (
        "C28",
        "a loop back from a coast holds its rate until lock, or for `5/bn` "
        "updates",
        "C §23d, §23e (a blob inside it) + §2.16",
    ),
    (
        "C29",
        "the third order has a lower gain edge, which a detector gain far "
        "under 1 crosses",
        f"§2.14 — measured, see {R.ref('slope_under_the_floor')}",
    ),
    (
        "C30",
        "on a steep ramp a third-order loop has to be given the rate: at the "
        "CCSDS 415.1 point within 10 % or 100 Hz/s is enough, and with none "
        "it does not pull in",
        "§2.15",
    ),
]


def section_summary() -> None:
    # The title and the provenance line belong to the executive summary,
    # which is rendered ahead of everything here — see Report.executive.
    R.md("## 1. The object — design and expectations")
    R.md()
    R.md(
        "`dp_carrier_nda_state_t` is **carrier recovery that needs neither "
        "data nor symbol timing**. Per sample it de-rotates the input with an "
        "integer-phase NCO, slides a free-running I/Q boxcar of `sps/n` "
        "samples, and runs an M-th-power discriminator on the window average "
        "— raising the arm sample to the Mth power strips the M-PSK "
        "modulation, leaving M times the carrier phase. That is what lets it "
        "acquire a bare carrier, or a modulated one before timing lock, and "
        "it is why the same mechanism costs an M-fold ambiguity in phase "
        "**and in frequency**."
    )
    R.md()
    R.md("### Where the design lives — this report does not restate it")
    R.md()
    R.table(
        ["source", "holds"],
        [
            [
                "[`native/inc/doppler/carrier_nda/carrier_nda_core.h`]"
                "(../../../../../../native/inc/doppler/carrier_nda/carrier_nda_core.h)",
                "the contract: the acquisition bounds and which one is "
                "silent, what the arm window costs, the threshold chain, and "
                "why the verify count is not derived from it",
            ],
            [
                "[`native/tests/carrier_nda/test_carrier_nda_core.c`]"
                "(../../../../../../native/tests/carrier_nda/test_carrier_nda_core.c)",
                "the gate: sections 1-9 from the object's own landing, 14 "
                "and 15 added by this audit and each proved by sabotage",
            ],
            [
                "[`native/validation/`](../../../../../../native/validation/)",
                "the C harnesses that reach what no binding does — "
                "`carrier_nda_scurve.c` (the discriminator's exact form), "
                "`carrier_nda_lock.c` (the statistic's H0/H1 laws), "
                "`carrier_nda_pullin.c` and `carrier_nda_step_response.c`",
            ],
            [
                "[`docs/design/mpsk.md`]"
                "(../../../../../../docs/design/mpsk.md)",
                "the rationale: the discriminator's canonical definition, "
                "where it reads, and the false-lock geometry",
            ],
            [
                "[`docs/design/lock-detect.md`]"
                "(../../../../../../docs/design/lock-detect.md)",
                "why a verify count sized on a per-look Pfa is wrong "
                "wherever the looks are correlated — tree-wide",
            ],
        ],
    )
    R.md("### What this report adds")
    R.md()
    R.md(
        "A unit test pins points; it cannot state a **law**. The header "
        "asserts in prose that the acquisition window scales as `1/M`, that "
        "violating one bound is loud and violating the other is silent, that "
        "the arm window costs a stated coherent gain, and that one threshold "
        "means one false-alarm rate at every M. Nothing measured any of "
        "them. This report characterises each as a law across the axes it is "
        "claimed on — M, the arm length, `bn`, the carrier offset, the input "
        "level and Es/N0 — reviews what they mean, and pins the envelope."
    )
    R.md()
    R.md(
        'The header explicitly delegates one of them: *"A caller choosing '
        "`n` is choosing a sensitivity loss, and the validation report is "
        'the evidence for what each choice costs."* That is §2.6.'
    )
    R.md()
    R.md("### Claim coverage — every prose claim in the header")
    R.md()
    R.md(
        "The campaign's order is header first: enumerate what the header "
        "asserts, then ask of each whether it is pinned, pinned only at "
        "literals, or absent. `NEW` marks a `test_carrier_nda_core.c` "
        "section this audit added; each was proved by sabotaging the "
        "implementation and watching it go red before it was trusted. "
        "**C-ONLY** marks a claim no binding can reach — chiefly everything "
        "about `dp_carrier_nda_disc` itself, which is `JM_FORCEINLINE` and "
        "has "
        f"no Python face (**{R.ref('disc_forceinline_no_binding')}**)."
    )
    R.md()
    R.table(
        ["#", "claim in `carrier_nda_core.h`", "covered by"],
        [[t, c, w] for t, c, w in CLAIM_MAP],
    )
    R.md()


# ═════════════════════════════════════════════════ 2. CHARACTERISE
@dataclass
class Data:
    """Everything phase 1 measured, handed to review and limits."""

    cold: list = field(default_factory=list)
    step: dict = field(default_factory=dict)
    esno: list = field(default_factory=list)
    esno_grid: tuple = ()
    edge: dict = field(default_factory=dict)
    rrc: dict = field(default_factory=dict)
    cap_map: dict = field(default_factory=dict)
    edges: dict = field(default_factory=dict)
    edge_bn: list = field(default_factory=list)
    ptime: dict = field(default_factory=dict)
    ptime_fracs: tuple = ()
    useed: dict = field(default_factory=dict)
    useed_snr: list = field(default_factory=list)
    seed_budgets: tuple = ()
    arm_cost: dict = field(default_factory=dict)
    arm_cm: dict = field(default_factory=dict)
    h0: dict = field(default_factory=dict)
    h0_sds: dict = field(default_factory=dict)
    verify: list = field(default_factory=list)
    amp: dict = field(default_factory=dict)
    amps: tuple = ()
    settle_n: list = field(default_factory=list)
    ref: dict = field(default_factory=dict)
    life: dict = field(default_factory=dict)
    interval: tuple[float, float, int] = (0.0, 0.0, 0)
    hold: dict = field(default_factory=dict)
    fade: dict = field(default_factory=dict)
    detectors: dict = field(default_factory=dict)


def characterise() -> Data:
    print("\nPHASE 1 — CHARACTERISE")
    d = Data()
    R.md("## 2. Characterisation")
    R.md()
    R.md(
        "Measured behaviour, no verdicts. Section numbers in *(italics)* "
        "track `test_carrier_nda_core.c`; this report's own numbering is "
        "sequential and does not mirror it, because one section here "
        "routinely merges several there."
    )
    R.md()

    # --- 2.1 the headline ---------------------------------------------
    R.md("### 2.1 Cold start with no data and no symbol timing")
    R.md("*(sections 2, 4, 5)*")
    R.md()
    R.md(
        f"The capability the object exists for. Every row starts from "
        f"`init_norm_freq = 0` against a true carrier of `{F0:g}` "
        f"cycles/sample, at the shipped geometry (`sps = {SPS}`, "
        f"`n = {N_ARM}`, so a {SPS // N_ARM}-sample arm) and `bn = {BN:g}`. "
        f"The modulated rows carry random M-PSK with **no timing alignment "
        f"of any kind** — the arm is free-running and knows nothing of "
        f"symbol boundaries. The figures are one record's; `locked` counts "
        f"the records that declare, one for the tone and "
        f"{len(ESNO_SEEDS)} of random data for the others."
    )
    R.md()
    rows = []
    for m in MS:
        for name, x in (
            ("unmodulated tone", tone(F0, 40_000)),
            ("M-PSK, rect", psk(m, F0, NSYM)),
            ("M-PSK, RRC 0.35", psk(m, F0, NSYM, pulse="rrc")),
        ):
            c, y, _ = run(x, m)
            res = residual_carrier(y, m)
            if name == "unmodulated tone":
                stats, decl = [c.lock], [bool(c.locked)]
            else:
                pulse = "rrc" if "RRC" in name else "rect"
                _, stats, decl = draws(m, ESNO_SEEDS, pulse=pulse)
            d.cold.append(
                (
                    m,
                    name,
                    len(x),
                    len(y),
                    c.norm_freq,
                    min(stats),
                    all(decl),
                    res,
                )
            )
            rows.append(
                [
                    m,
                    name,
                    f"{c.norm_freq:.6f}",
                    f"{c.norm_freq - F0:+.2e}",
                    f"{c.lock:+.4f}",
                    f"{sum(decl)}/{len(decl)}",
                    f"{res:+.1e}",
                    "yes" if len(y) == len(x) else "**no**",
                ]
            )
    R.table(
        [
            "M",
            "stimulus",
            "tracked (cyc/sample)",
            "error",
            "lock",
            "locked",
            "residual in output",
            "one out per in",
        ],
        rows,
    )
    _worst = max(abs(r[4] - F0) for r in d.cold)
    R.md(
        f"**Every configuration acquires**, on data it has never been told "
        f"the timing of, to within {_worst:.1e} cycles/sample. On the "
        f"constant-modulus and rect-pulse rows the de-rotated stream "
        f"`steps()` returns is left carrier-free to the float floor. The "
        f"residual column is measured by limiting the output and raising it "
        f"to the Mth power — the discriminator's own construction — because "
        f"a line fitted to the raw phase of a modulated stream measures the "
        f'data rather than the carrier, and reported 8.1e-4 of "residual" '
        f"on a row whose frequency was correct to 1.2e-7 until it was "
        f"changed."
    )
    R.md()
    d.rrc = {m: draws(m, EDGE_SEEDS, pulse="rrc") for m in (4, 8)}
    _nd = len(EDGE_SEEDS)
    R.md(
        "An RRC-shaped stream is the outlier and it is charged twice. Its "
        "steady-state accuracy drops by four orders — the M-th power of a "
        "pulse-shaped sample carries the pulse's own amplitude excursions "
        "into the discriminator — and its lock statistic falls to where the "
        "threshold is. At the end of a record the loop declares in "
        f"{rate(sum(d.rrc[4][2]), _nd)} of {_nd} at M = 4 and in "
        f"{rate(sum(d.rrc[8][2]), _nd)} at M = 8, with no noise at all. "
        "Acquisition is unaffected: averaged over the second half of each "
        f"record, the worst of those {2 * _nd} has the carrier to "
        f"{max(d.rrc[4][0] + d.rrc[8][0]):.1e} cycles/sample, where the table "
        "reads the loop at one record's last sample. That the loop can be "
        "working while `locked` says otherwise is the subject of §2.2, and "
        "it is the single most important thing a caller can take from this "
        "report."
    )
    R.md()
    R.md(
        "The discriminator's own claims — the `{1, 1/2, 1/4}` scaling, the "
        "S-curve slope of 2, the `+-1` bound, the exact zero on a "
        "degenerate sample — are **C-ONLY** "
        f"(**{R.ref('disc_forceinline_no_binding')}**). `dp_carrier_nda_disc` "
        "is `JM_FORCEINLINE` and no binding reaches it, so measuring the "
        "loop and reporting it as the detector would be measuring whatever "
        "the binding happens to expose. `test_carrier_nda_core.c` sections "
        "3, 9 and 14 and `native/validation/carrier_nda_scurve.c` carry "
        "them instead."
    )
    R.md()

    # --- 2.2 tracking is not declaring --------------------------------
    R.md("### 2.2 Tracking and declaring are two different envelopes")
    R.md()
    R.md(
        "The loop pulls the frequency in long after the lock statistic has "
        "stopped being able to say so. Measured on rect M-PSK at the "
        "shipped geometry, sweeping Es/N0 — the tracked-frequency error and "
        "the lock statistic side by side."
    )
    R.md()
    R.md(
        f"Each point runs {len(ESNO_SEEDS)} noise realisations. "
        f"`|freq error|` is the worst seed's mean tracked-frequency error "
        f"over the second half of the record, read from the object's own "
        f"`car.freq` probe; `inside` counts the seeds within "
        f"{TRACK_TOL:g}, half the offset, and `locked` those that declare. "
        f"Below, a point tracks, or declares, only if every seed does. "
        f"Near an edge a count is a probability, so it is printed as one. "
        f"`lock` is the median end-of-record statistic."
    )
    R.md()
    d.esno_grid = (30.0, 20.0, 17.0, 16.0, 15.0, 10.0, 6.0, 3.0)
    rows = []
    for m in MS:
        for e in d.esno_grid:
            errs, stats, decl = draws(m, ESNO_SEEDS, snr_db=e)
            err = max(errs)
            inside = sum(x < TRACK_TOL for x in errs)
            tracks = inside == len(errs)
            lock = float(np.median(stats))
            locked = all(decl)
            d.esno.append((m, e, err, lock, locked, tracks))
            rows.append(
                [
                    m,
                    f"{e:g}",
                    f"{err:.1e}",
                    f"{inside}/{len(errs)}",
                    f"{lock:+.4f}",
                    f"{sum(decl)}/{len(decl)}",
                ]
            )
    R.table(
        ["M", "Es/N0 (dB)", "|freq error|", "inside", "lock", "locked"],
        rows,
    )
    _csv(
        DATA / "esno.csv",
        [
            np.array([r[0] for r in d.esno]),
            np.array([r[1] for r in d.esno]),
            np.array([r[2] for r in d.esno]),
            np.array([r[3] for r in d.esno]),
            np.array([float(r[4]) for r in d.esno]),
        ],
        "m,esno_db,freq_error,lock,locked",
    )
    R.md("![tracking and declaring](esno.png)")
    R.md()
    _track = [r for r in d.esno if r[5]]
    _decl = [r for r in d.esno if r[4]]
    R.md(
        f"Of {len(d.esno)} points swept, {len(_track)} track and only "
        f"{len(_decl)} declare. The gap is the object's honest sensitivity "
        f"statement, and it widens with M: the M-th power multiplies the "
        f"noise-induced phase excursion by M, so the coherent gain the "
        f"statistic is built from collapses at high order long before the "
        f"loop, which integrates, gives up. `docs/design/mpsk.md` already "
        f"rules that `lock`/`locked` are **telemetry and user reassurance, "
        f"never control**; this table is the measurement that rule needs to "
        "be more than an assertion "
        f"(**{R.ref('track_vs_declare_envelopes')}**)."
    )
    R.md()
    d.edge = {e: draws(8, EDGE_SEEDS, snr_db=e)[0] for e in (15.0, 16.0, 17.0)}
    _miss = {e: sum(x >= TRACK_TOL for x in v) for e, v in d.edge.items()}
    _e8 = {r[1]: r[3] for r in d.esno if r[0] == 8}
    _low = max(r[2] for r in d.esno if r[0] <= 4 and r[1] >= 15.0)
    R.md(
        f"**M = 8 meets its tracking edge at 15 to 16 dB.** Over "
        f"{len(EDGE_SEEDS)} further draws at each, "
        f"{rate(_miss[15.0], len(EDGE_SEEDS))} miss {TRACK_TOL:g} at 15 dB, "
        f"{rate(_miss[16.0], len(EDGE_SEEDS))} at 16 and "
        f"{rate(_miss[17.0], len(EDGE_SEEDS))} at 17. The errors at "
        f"15 dB run without a gap from {np.median(d.edge[15.0]):.1e} at the "
        f"median to {max(d.edge[15.0]):.1e}, so whether a few draws all pass "
        f"there is the draws' and the compiler's (#4153). At 16 dB the "
        f"largest is {max(d.edge[16.0]):.1e}, too near the limit to say that "
        f"no draw misses; at 17 dB it is {max(d.edge[17.0]):.1e}. The lock "
        f"statistic is near zero at 15 and 16 dB, {_e8[15.0]:+.2f} and "
        f"{_e8[16.0]:+.2f}, against {_e8[20.0]:+.2f} at 20 dB. The tracking "
        f"claim below stops where every draw holds with room to spare: "
        f"M = 8 from 17 dB, and M of 4 and below from 15 dB, where the "
        f"largest error in the table is {_low:.1e}."
    )
    R.md()

    # --- 2.3 the capture map ------------------------------------------
    R.md("### 2.3 The capture map — every `k/M` is a stable lock")
    R.md()
    R.md(
        "The header names two acquisition bounds and says the second one "
        "fails silently. Sweeping the true carrier from DC past the first "
        "alias, with the loop always seeded at zero, shows the whole "
        "structure at once."
    )
    R.md()
    m_map = 4
    fs_map = np.linspace(0.0, 1.4 / m_map, 29)
    tracked, locks, decl = [], [], []
    for f in fs_map:
        c, _, _ = run(tone(float(f), 200_000), m_map)
        tracked.append(c.norm_freq)
        locks.append(c.lock)
        decl.append(bool(c.locked))
    d.cap_map = {
        "m": m_map,
        "f": fs_map,
        "tracked": np.array(tracked),
        "lock": np.array(locks),
        "locked": np.array(decl),
    }
    _csv(
        DATA / "capture_map.csv",
        [
            fs_map,
            np.array(tracked),
            np.array(locks),
            np.array(decl, dtype=float),
        ],
        "f_true,tracked,lock,locked",
    )
    rows = []
    for f, t, lk, dc in zip(fs_map, tracked, locks, decl):
        if not dc:
            continue
        rows.append(
            [
                f"{f:.5f}",
                f"{t:+.6f}",
                f"{t - f:+.5f}",
                f"{lk:+.4f}",
                "TRUE"
                if abs(t - f) < 1e-4
                else f"**false, off by 1/{m_map}**",
            ]
        )
    R.table(
        ["true carrier", "tracked", "error", "lock", "which lock"],
        rows,
    )
    R.md("![the capture map](capture_map.png)")
    R.md()
    _alias = [
        r
        for f, t, lk, dc in zip(fs_map, tracked, locks, decl)
        if dc and abs(t - f) > 1e-4
        for r in [lk]
    ]
    R.md(
        f"Three regimes, and the middle one is the only safe failure. Below "
        f"the capture edge the loop tracks the carrier exactly. Beyond it "
        f"there is a wide **loud** dead zone: the frequency walks, `lock` "
        f"sits at the noise level and `locked` never asserts — unmistakable "
        f"in telemetry. Then, centred on `1/M` and with the *same capture "
        f"width as the true one*, a second stable lock: the tracked "
        f"frequency is wrong by exactly `1/M` and the lock statistic reads "
        f"{max(_alias):+.4f}. Nothing self-referenced detects that. The "
        f"constellation is stationary, so EVM and blind moment estimators "
        f"look clean, and the object's own lock statistic — which is "
        f"measuring the M-th power, and the M-th power really has "
        f"converged — is at its ceiling."
    )
    R.md()
    R.md(
        f"The header's `1/(2M)` is the ambiguity midpoint rather than a "
        f"cliff: `1/(2M)` = {0.5 / m_map:g} for M = {m_map} lands in the "
        f"middle of the dead zone, equidistant from the true lock and the "
        f"false one. What a caller must satisfy is stricter and simpler — "
        f"be inside the capture band of the TRUE carrier (§2.4), which at "
        f"the shipped geometry is several times narrower than `1/(2M)`."
    )
    R.md()

    # --- 2.4 the ceiling ------------------------------------------------
    R.md("### 2.4 The pull-in ceiling — exactly `1/M`, and the arm sets it")
    R.md()
    R.md(
        "The capture edge of §2.3, measured across M and arm length at "
        "`bn = 0.02`, on a 200 000-sample budget. `bn` is deliberately wide "
        "here: §2.5 shows the edge saturates above a knee, so this is the "
        "structural ceiling rather than a bandwidth-limited one."
    )
    R.md()
    rows = []
    for n in NS:
        arm = SPS // n
        vals = [capture_edge(0.02, m, n=n) for m in MS]
        d.edges[arm] = vals
        prod = [m * v for m, v in zip(MS, vals)]
        rows.append(
            [
                arm,
                *[f"{v:.5f}" for v in vals],
                f"{min(prod):.4f} - {max(prod):.4f}",
                f"{0.5 / MS[1] / vals[1]:.1f}x",
            ]
        )
    R.table(
        [
            "arm length (samples)",
            *[f"M = {m}" for m in MS],
            "M x edge",
            "vs the 1/(2M) ceiling, M = 4",
        ],
        rows,
    )
    _csv(
        DATA / "pullin_edge.csv",
        [np.array([SPS // n for n in NS])]
        + [
            np.array([d.edges[SPS // n][i] for n in NS])
            for i in range(len(MS))
        ],
        "arm_len," + ",".join(f"edge_m{m}" for m in MS),
    )
    _sp = [
        max(v) / min(v)
        for v in ([m * e for m, e in zip(MS, d.edges[a])] for a in d.edges)
    ]
    R.md(
        f"**`M x edge` is constant to four digits at every arm length**, so "
        f"the `1/M` law the header states for both bounds is exact rather "
        f"than approximate: the worst spread across M at a fixed arm is "
        f"{max(_sp) - 1:.2%}. An 8PSK caller really does need four times "
        f"tighter tuning than a BPSK one at the same bandwidth."
    )
    R.md()
    R.md(
        f"The arm length moves it too, and the header does not say so. A "
        f"1-sample arm reaches {d.edges[1][1]:.5f} at M = 4 and an 8-sample "
        f"arm only {d.edges[8][1]:.5f} — a factor of "
        f"{d.edges[1][1] / d.edges[8][1]:.1f} — while the header assigns `n` "
        f'a sensitivity cost alone and says *"nothing else in the loop '
        f'depends on"* the update rate. At the shipped geometry the '
        f"ceiling is {0.5 / 4 / d.edges[2][1]:.1f}x tighter than the "
        f"`1/(2M)` aliasing ceiling, which is why the aliasing bound is "
        f"never what a caller hits by pulling in — they hit it only by "
        "being SEEDED near an alias, as §2.3 does deliberately "
        f"(**{R.ref('first_bound_right')}**)."
    )
    R.md()

    # --- 2.5 the loop's own law ------------------------------------------
    R.md("### 2.5 `bn/M` is the loop's own scale — and the seeding number")
    R.md()
    R.md(
        'The header calls the first bound *"loop capture, roughly '
        '`k*bn/M`"* — and it is right, in the strongest available sense: '
        "`bn/M` is the scale the whole acquisition behaviour collapses "
        "onto. Sweeping the initial offset in units of "
        "`u = df * M / bn` and reporting the settling time in loop time "
        "constants (`T * bn`), both M and `bn` drop out."
    )
    R.md()
    d.ptime_fracs = US = (0.125, 0.25, 0.5, 1.0, 2.0, 4.0, 8.0)
    rows = []
    for m in MS:
        for bn in (0.02, 0.01, 0.005):
            vals = []
            for u in US:
                f0 = u * bn / m
                # Budget scaled to the law being measured, so a long
                # pull-in is not recorded as a failure to pull in.
                budget = int(min(4e6, 60.0 / bn * u * u + 4e4))
                t = pullin_samples(
                    f0, bn, m, nsamp=budget, decim=16, tol_floor=0.0
                )
                vals.append(t * bn if t < budget else float("nan"))
            d.ptime[(m, bn)] = vals
            rows.append(
                [
                    m,
                    f"{bn:g}",
                    *[("—" if np.isnan(v) else f"{v:.1f}") for v in vals],
                ]
            )
    R.table(
        ["M", "bn", *[f"u = {u:g}" for u in US]],
        rows,
    )
    _csv(
        DATA / "pullin_time.csv",
        [np.array(US)]
        + [
            np.array(d.ptime[(m, bn)])
            for m in MS
            for bn in (0.02, 0.01, 0.005)
        ],
        "u,"
        + ",".join(
            f"Tbn_m{m}_bn{bn:g}" for m in MS for bn in (0.02, 0.01, 0.005)
        ),
    )
    _lin = [d.ptime[k][i] for k in d.ptime for i in (0, 1)]
    _u4 = [d.ptime[(m, bn)][5] for m in MS for bn in (0.02, 0.01, 0.005)]
    _u8 = [
        d.ptime[(m, bn)][6]
        for m in MS
        for bn in (0.02, 0.01, 0.005)
        if not np.isnan(d.ptime[(m, bn)][6])
    ]
    R.md(
        "Nine (M, bn) pairs spanning a factor of four in both, and one "
        "curve — M drops out to the third decimal, and `bn` to within a "
        "few percent."
    )
    R.md()
    R.md(
        f"**Two regimes, and the boundary is near `u = 1/3`.** Inside it "
        f"the settling time does not depend on the offset at all: every "
        f"cell at `u <= 1/4` reads between {min(_lin):.2f} and "
        f"{max(_lin):.2f} "
        f"loop time constants, which is simply the loop's own step "
        f"response — a linear second-order loop settles in a fixed number "
        f"of time constants whatever the size of the step. That is the "
        f'strongest form of "predictable" available: not merely bounded, '
        f"but constant, and the same constant at every M and every `bn`."
    )
    R.md()
    R.md(
        f"Outside it the beat-note term takes over and the cost is "
        f"quadratic: {min(_u4):.0f} to {max(_u4):.0f} constants at "
        f"`u = 4`, and {min(_u8):.0f} to {max(_u8):.0f} at `u = 8` where "
        f"the record reaches it. That is the classical "
        f"type-2 pull-in law, and it is why `bn` is not buying time "
        f"INSTEAD of range — it sets the scale on which range is measured, "
        f"so doubling `bn` doubles the offset reachable in the same number "
        f"of loop constants."
    )
    R.md()
    R.md(
        f"The dashes are where that law meets the OTHER limit. §2.4's "
        f"ceiling is an absolute frequency — the arm's, not the loop's — so "
        f"in these normalised units it MOVES with `bn`: at `bn = 0.02` it "
        f"sits at `u = {d.edges[SPS // N_ARM][1] * 4 / 0.02:.1f}`, and at "
        f"`bn = 0.005` at `u = {d.edges[SPS // N_ARM][1] * 4 / 0.005:.1f}`, "
        f"where the loop's own quadratic is what binds. Two limits in two "
        f"different units, and which one a caller meets first depends on "
        f"`bn`."
    )
    R.md()
    R.md(
        "That the wall is absolute rather than bandwidth-scaled is what "
        "the record-length sweep shows directly, at M = 4:"
    )
    R.md()
    rows = []
    budgets = (100_000, 400_000, 1_600_000)
    for bn in (0.01, 0.005, 0.002, 0.001):
        vals = [capture_edge(bn, 4, nsamp=nb) for nb in budgets]
        d.edge_bn.append((bn, vals))
        rows.append([f"{bn:g}", *[f"{v:.5f}" for v in vals]])
    R.table(["bn", *[f"{nb // 1000}k samples" for nb in budgets]], rows)
    R.md(
        f"Every bandwidth converges on the same {d.edges[2][1]:.5f}, given "
        f"record. A narrow loop reaches it slowly — `bn = 0.002` reads "
        f"{d.edge_bn[2][1][0]:.5f} on 100k samples and "
        f"{d.edge_bn[2][1][2]:.5f} on 1.6M — but it is the same wall, "
        f"because an arm window is a filter and does not know what `bn` is."
    )
    R.md()
    R.md(
        "**Inverted, that law is the seeding requirement** — the form a "
        "composer needs, because this loop is meant to be handed a residual "
        "by a coarse acquisition rather than to find one by grinding. For a "
        "budget in loop time constants, the largest `u` that meets it:"
    )
    R.md()
    d.seed_budgets = TCS = (2, 5, 10, 30, 100)
    rows = []
    near = 0.0
    for m in MS:
        for bn in (0.02, 0.01, 0.005):
            vals = [u_max_for(t, m, bn) for t in TCS]
            d.useed[(m, bn)] = vals
            # u at the arm's absolute wall, for this bn: the wall is a
            # frequency, so in these units it moves.
            wall = d.edges[SPS // N_ARM][1] * 4 / bn
            near = max(near, vals[-1] / wall)
            rows.append(
                [
                    m,
                    f"{bn:g}",
                    *[f"{v:.2f}" for v in vals],
                    f"{wall:.1f}",
                ]
            )
    R.table(
        ["M", "bn", *[f"within {t} / bn" for t in TCS], "u at the wall"],
        rows,
    )
    _u2 = [v[0] for v in d.useed.values()]
    R.md(
        f"**Seed within `|df| <= bn/(4M)` and the loop is settled inside "
        f"two loop time constants — `2/bn` samples — at every M and every "
        f"`bn` measured.** The measured worst case is {min(_u2):.2f} and "
        f"the best {max(_u2):.2f}, across a factor of four in each, so "
        f"`u = 1/4` is the design value with margin rather than a fitted "
        f"edge. That is the header's `k*bn/M` with `k` measured, and it is "
        f"the number a coarse acquisition has to hit: its frequency bin "
        f"must be no wider than `bn/(2M)`, so that whichever bin wins "
        f"leaves the residual inside `+-bn/(4M)`. A residual inside `bn/M` "
        f"settles within five constants (worst "
        f"{min(v[1] for v in d.useed.values()):.2f}). Until #3224 the loop "
        f"ran 1.67 times wider than `bn` said, and the same table read "
        f"`u = 1.42` within two constants: the rule was `bn/M` then."
    )
    R.md()
    R.md(
        "Buying more budget buys surprisingly little reach — a 50x longer "
        "wait moves the window by about 4x, which is the quadratic law seen "
        "from the other side — and past a point it buys nothing at all, "
        "because the arm's wall arrives. No budget here gets that far: the "
        f"nearest is at {near:.0%} of it."
    )
    R.md()
    R.md(
        "With noise, at the shipped `bn` and M = 4, worst case over four "
        "seeds:"
    )
    R.md()
    rows = []
    for snr in (CLEAN, 20.0, 10.0, 6.0):
        vals = [
            u_max_for(t, 4, BN, snr_db=snr, seeds=(7, 11, 13, 17)) for t in TCS
        ]
        d.useed_snr.append((snr, vals))
        rows.append(
            [
                "clean" if snr >= CLEAN else f"{snr:g}",
                *[f"{v:.2f}" for v in vals],
            ]
        )
    R.table(
        ["SNR (dB, over fs)", *[f"within {t} / bn" for t in TCS]],
        rows,
    )
    _csv(
        DATA / "seeding.csv",
        [np.array(TCS, dtype=float)]
        + [
            np.array(d.useed[(m, bn)])
            for m in MS
            for bn in (0.02, 0.01, 0.005)
        ]
        + [np.array(v) for _, v in d.useed_snr],
        "loop_constants,"
        + ",".join(
            f"umax_m{m}_bn{bn:g}" for m in MS for bn in (0.02, 0.01, 0.005)
        )
        + ","
        + ",".join(
            f"umax_snr{'clean' if s >= CLEAN else f'{s:g}'}"
            for s, _ in d.useed_snr
        ),
    )
    R.md("![pull-in: the ceiling, and the number to seed within](pullin.png)")
    R.md()
    _n6 = d.useed_snr[-1][1][0]
    R.md(
        f"Noise erodes the window rather than the law: at 6 dB the "
        f"two-constant window is {_n6:.2f} against {min(_u2):.2f} clean, so "
        f"a seed inside `bn/(4M)` still lands, with less margin. The erosion "
        f"is the reason to seed rather than to rely on the outer range at "
        f"all — the slow beat-note grind that a perfect integrator makes "
        f"possible in principle is exactly the part of acquisition noise "
        f"disrupts, and its duration is not predictable from the offset "
        f"alone (**{R.ref('first_bound_right')}**)."
    )
    R.md()

    # --- 2.6 what n costs -------------------------------------------------
    R.md("### 2.6 What `n` costs — the arm window's coherent gain")
    R.md()
    R.md(
        "The section the header delegates here. The arm averages across "
        "data transitions, so the coherent gain surviving the M-th power "
        "falls as the window widens. Measured as the settled lock "
        "statistic, which IS that gain: at lock the statistic is the mean "
        "of `Re((z/|z|)^M)`, so a constant-modulus input reads exactly 1.0 "
        "and anything less is what the window lost."
    )
    R.md()
    rows = []
    for m in MS:
        gains, cms = [], []
        for n in NS:
            # The lock probe's mean over the record's second half, not the
            # EMA's last sample: one sample of a 39-look EMA on data spreads
            # by a few thousandths, enough to reorder two window lengths.
            _, _, t = run(psk(m, F0, NSYM), m, n=n, decim=ESNO_DECIM)
            lk = np.asarray(t["car.lock"])
            gains.append(float(np.mean(lk[len(lk) // 2 :])))
            cc, _, _ = run(tone(F0, 64_000), m, n=n)
            cms.append(cc.lock)
        d.arm_cost[m] = gains
        d.arm_cm[m] = cms
        half = gains[NS.index(2)]
        pred = 0.5 + 1.0 / (m + 1)
        rows.append(
            [
                m,
                *[f"{g:+.4f}" for g in gains],
                f"{pred:.4f}",
                f"{half / pred:.2f}x",
            ]
        )
    R.table(
        [
            "M",
            *[f"arm = {SPS // n}" for n in NS],
            "header's 1/2 + 1/(M+1)",
            "measured / predicted",
        ],
        rows,
    )
    _csv(
        DATA / "arm_cost.csv",
        [np.array([SPS // n for n in NS])]
        + [np.array(d.arm_cost[m]) for m in MS]
        + [np.array(d.arm_cm[m]) for m in MS],
        "arm_len,"
        + ",".join(f"gain_m{m}" for m in MS)
        + ","
        + ",".join(f"const_mod_m{m}" for m in MS),
    )
    R.md("![what the arm window costs](arm_cost.png)")
    R.md()
    R.md(
        f"The direction is the header's and it holds at every M: a "
        f"1-sample arm loses nothing ({min(d.arm_cost[m][0] for m in MS):.4f} "
        f"at worst) and an 8-sample arm loses most "
        f"({min(d.arm_cost[m][-1] for m in MS):.4f} at M = 8). The "
        f"CONSTANT-MODULUS control reads 1.00000 at every M and every arm "
        f"length, which is what attributes the loss to data transitions "
        f"rather than to the averaging itself."
    )
    R.md()
    _hm = {m: d.arm_cost[m][NS.index(2)] for m in MS}
    R.md(
        f"The closed form does not reproduce. For the half-symbol arm the "
        f"header predicts 5/6, 7/10 and 11/18; the object delivers "
        f"{_hm[2]:.4f}, {_hm[4]:.4f} and {_hm[8]:.4f} — the prediction is "
        f"11% LOW at BPSK, 6% low at QPSK and 4% HIGH at 8PSK, so it is not "
        f"a constant offset either. BPSK is the case that shows why: every "
        f"sample of a real BPSK stream is real, so the arm's average is "
        f"real too and its square is positive whatever the transition did. "
        f"The only windows that lose anything are the ones straddling a "
        f"transition near the midpoint, where the average passes through "
        f"zero — a small, discrete loss rather than `1/2 + 1/(M+1)` = 0.833 "
        f"(**{R.ref('half_symbol_closed_form_wrong')}**). The measured table "
        'above is the answer to *"what does '
        f'this `n` cost me"*; the closed form is not.'
    )
    R.md()

    # --- 2.7 the H0 law ---------------------------------------------------
    R.md("### 2.7 The lock statistic under H0 — the spread the threshold uses")
    R.md("*(sections 14, 15)*")
    R.md()
    _a = det_ema_alpha(0.0, 15.9)
    R.md(
        f"The header derives the threshold rather than picking it: "
        f"`alpha = det_ema_alpha(0.0, 15.9 dB)` — which this report "
        f"re-evaluates through the library at {_a:.5f}, the shipped "
        f"{ALPHA:g} — giving `N_eff = (2-alpha)/alpha` = "
        f"{(2 - ALPHA) / ALPHA:.0f} looks, and a post-EMA H0 standard "
        f"deviation of `sqrt(1/2 * alpha/(2-alpha))` = {ANALYTIC_SD:.5f} "
        f"**for every M**, because the limited statistic's per-look "
        f"variance is exactly 1/2 whatever the constellation order. The "
        f"shipped up-threshold of {UP_THRESH:g} is then "
        f"{UP_THRESH / ANALYTIC_SD:.3f} sigma."
    )
    R.md()
    R.md(
        "Measured on noise-only input, through the object, at every arm "
        "length — which is where the derivation meets the rest of the loop. "
        f"Each figure is the mean over {H0_DRAWS} noise draws of "
        f"{H0_NSAMP:,} samples:"
    )
    R.md()
    rows = []
    for n in NS:
        arm = SPS // n
        runs = [
            np.array([h0_stats(m, n=n, seed=13 + k) for k in range(H0_DRAWS)])
            for m in MS
        ]
        d.h0_sds[arm] = [v[:, 1] for v in runs]
        stats = [tuple(float(x) for x in v.mean(axis=0)) for v in runs]
        d.h0[arm] = stats
        rows.append(
            [
                arm,
                *[f"{s[1]:.4f}" for s in stats],
                *[f"{UP_THRESH / s[1]:.2f}" for s in stats],
            ]
        )
    R.table(
        [
            "arm length",
            *[f"sd, M = {m}" for m in MS],
            *[f"eta, M = {m}" for m in MS],
        ],
        rows,
    )
    _csv(
        DATA / "lock_h0.csv",
        [np.array([SPS // n for n in NS])]
        + [
            np.array([d.h0[SPS // n][i][1] for n in NS])
            for i in range(len(MS))
        ]
        + [
            np.array([d.h0[SPS // n][i][0] for n in NS])
            for i in range(len(MS))
        ],
        "arm_len,"
        + ",".join(f"sd_m{m}" for m in MS)
        + ","
        + ",".join(f"mean_m{m}" for m in MS),
    )
    R.md("![the H0 spread, and what it does to the verify count](lock_h0.png)")
    R.md()
    _one = d.h0[1]
    R.md(
        f"**At a 1-sample arm the derivation is exact and M-independent**, "
        f"as claimed: {_one[0][1]:.4f}, {_one[1][1]:.4f}, {_one[2][1]:.4f} "
        f"against the analytic {ANALYTIC_SD:.4f}. That row is the control, "
        f"and it is what makes the rest of the table attributable."
    )
    R.md()
    _w = d.h0[8]
    R.md(
        f"**Through a longer arm it is neither.** At an 8-sample arm the "
        f"spread runs {_w[0][1]:.4f} at M = 2 down to {_w[2][1]:.4f} at "
        f"M = 8 — a factor of {_w[0][1] / _w[2][1]:.2f} across M, where the "
        f"claim is that there is none. The mechanism is the arm's overlap: "
        f"consecutive boxcar outputs share `arm_len - 1` samples, so "
        f"consecutive looks are correlated and the EMA averages fewer "
        f"independent ones than `N_eff` counts. The M-th power is what "
        f"breaks the tie — it multiplies the residual phase difference "
        f"between neighbouring looks by M, so a high order decorrelates the "
        f"overlap away and a low one does not. The per-look law the header "
        f"derives is exactly right; what it omits is that the object never "
        "presents the detector with independent looks "
        f"(**{R.ref('h0_variance_exact_look_not')}**)."
    )
    R.md()
    R.md(
        f"The consequence is the threshold's meaning. `eta` is "
        f"{UP_THRESH / _w[0][1]:.2f} sigma at M = 2 with an 8-sample arm "
        f"against the derived {UP_THRESH / ANALYTIC_SD:.2f}, so the "
        f"per-look false-alarm rate there is orders of magnitude above the "
        f"5e-6 the chain was sized for. §2.8 is what that costs in "
        f"practice."
    )
    R.md()

    # --- 2.8 the verify count ---------------------------------------------
    R.md("### 2.8 The verify count against noise-only input")
    R.md()
    R.md(
        "`carrier_nda_core.c` records a direct Monte Carlo behind the "
        "shipped `n_up = 64`: `n_up = 8` false-locked 4 trials in 30, "
        "`n_up = 16` 7 in 100, `n_up = 32` 1 in 100, and 64 was clean over "
        "300. Repeated here through the binding, 60 trials of 200 000 "
        "noise-only samples each, at four geometries — the two orders whose "
        "H0 spread §2.7 separates, each at the widest arm and at the "
        "shipped one. Every false lock counts, however short: `car.locked` "
        "is recorded whenever it changes."
    )
    R.md()
    rows = []
    for m, n in ((2, 1), (2, N_ARM), (4, 1), (4, N_ARM)):
        vals = [false_declares(m, n, u) for u in (8, 16, 32, 64)]
        d.verify.append((m, SPS // n, vals))
        rows.append([m, SPS // n, *[f"{v}/60" for v in vals]])
    R.table(
        ["M", "arm length", *[f"n_up = {u}" for u in (8, 16, 32, 64)]],
        rows,
    )
    _csv(
        DATA / "verify_count.csv",
        [
            np.array([r[0] for r in d.verify]),
            np.array([r[1] for r in d.verify]),
            *[np.array([r[2][i] for r in d.verify]) for i in range(4)],
        ],
        "m,arm_len,n_up8,n_up16,n_up32,n_up64",
    )
    _worst = next(r for r in d.verify if r[0] == 2 and r[1] == 8)
    _dflt = [r for r in d.verify if r[1] == SPS // N_ARM]
    _most = [max(r[2][i] for r in _dflt) for i in range(3)]
    R.md(
        f"**The failure reproduces, and it belongs to a geometry.** At "
        f"M = 2 with an 8-sample arm — the widest spread in §2.7 — "
        f"`n_up = 8` false-declares {_worst[2][0]}/60 and the count has to "
        f"reach 64 before the column is clean, exactly the shape "
        f"`carrier_nda_core.c` records. At the SHIPPED geometry "
        f"({SPS // N_ARM}-sample arm) the most at either order is "
        f"{_most[0]}/60 at 8, {_most[1]}/60 at 16 and {_most[2]}/60 at 32. "
        f"So the shipped `n_up = 64` is not over-provisioned: "
        f"it is what makes one verify count safe across the whole `n` axis "
        f"the constructor accepts, rather than only at the default. Raise "
        "it rather than lower it, as the header says "
        f"(**{R.ref('h0_variance_exact_look_not')}**)."
    )
    R.md()

    # --- 2.9 amplitude ----------------------------------------------------
    R.md("### 2.9 Amplitude invariance through the closed loop")
    R.md("*(section 9)*")
    R.md()
    R.md(
        "The claim that retired this loop's arm AGC: the discriminator "
        "divides out its own `|z|^M`, so the input level cannot reach the "
        "loop gain. The C test proves it on the detector, exactly, over "
        "twenty decades. Here it is the LOOP that is measured — same "
        "carrier, scaled input, and the answer must not move."
    )
    R.md()
    d.amps = (1e-4, 1e-2, 1.0, 1e2, 1e4)
    base = tone(F0, 40_000)
    rows = []
    for m in MS:
        fs = []
        for a in d.amps:
            c, _, _ = run((a * base).astype(np.complex64), m)
            fs.append(c.norm_freq)
        d.amp[m] = fs
        rows.append(
            [
                m,
                *[f"{f:.7f}" for f in fs],
                f"{max(fs) - min(fs):.1e}",
            ]
        )
    R.table(
        ["M", *[f"amplitude {a:g}" for a in d.amps], "spread"],
        rows,
    )
    R.md(
        f"Eight decades of input level, and the tracked carrier moves by at "
        f"most {max(max(v) - min(v) for v in d.amp.values()):.1e} "
        f"cycles/sample — the float rounding floor, not a level dependence. "
        f"There is no AGC anywhere in this object and none is needed."
    )
    R.md()

    # --- 2.10 bn and the closed-loop limit --------------------------------
    R.md("### 2.10 `bn` is n-invariant, against the closed-loop reference")
    R.md("*(section 7)*")
    R.md()
    R.md(
        "`doppler.tests.loop_reference` closes the simplest possible loop "
        "around a real `LoopFilter` and a real `NCO` with **subtraction** "
        "as the detector: no S-curve shape, no finite slope, no self-noise. "
        "That is the limit on closed-loop behaviour, and this loop's "
        "settling is a deduction from it rather than an unanchored number."
    )
    R.md()
    rows = []
    for name, drive in ll.standard_drives().items():
        r = ll.run(drive, name=name)
        s_ = ll.settle(r)
        d.ref[name] = (s_.peak, s_.samples, s_.residual)
        rows.append(
            [name, f"{s_.peak:.5f}", f"{s_.samples}", f"{s_.residual:.2e}"]
        )
    R.table(
        [
            "drive",
            "peak |error| (cyc)",
            "settle (updates)",
            "residual |error| (cyc)",
        ],
        rows,
    )
    R.md(
        f"The reference absorbs a frequency ramp — which is what a carrier "
        f"offset is — in "
        f"{d.ref[f'ramp, {ll.RAMP:g} cyc/sample'][1]} updates at "
        f"`bn = {ll.BN:g}`. The NDA loop updates once per input SAMPLE and "
        f"its `bn` is in cycles per sample, so the two are directly "
        f"comparable, and `n` must not enter."
    )
    R.md()
    rows = []
    for n in NS:
        s = pullin_samples(
            0.0015, 0.005, 4, n=n, nsamp=200_000, decim=4, tol_floor=0.0
        )
        d.settle_n.append((SPS // n, s))
        rows.append([SPS // n, f"{s:,}"])
    R.table(["arm length", "samples to settle (bn = 0.005)"], rows)
    _s = [s for _, s in d.settle_n]
    R.md(
        f"Settling moves by {max(_s) / max(min(_s), 1):.2f}x across a "
        f"factor of eight in arm length, so `bn` names one loop bandwidth "
        f"whatever `n` is — the gains are configured with `t = 1` because "
        f"the moving-average arm emits every sample, and `n` genuinely only "
        f"sets the window. This is the property that was wrong before the "
        f"arm became a moving average: applying `bn` per arm dump scaled "
        f"the real loop bandwidth by `n`."
    )
    R.md()

    # --- 2.11 lifecycle, state and instrumentation ------------------------
    R.md("### 2.11 Lifecycle, reset, telemetry and state")
    R.md("*(sections 1, 2, 6)*")
    R.md()
    x = tone(0.0012, 8_000)
    c = loop(4)
    y1 = np.asarray(c.steps(x))
    f1, l1 = c.norm_freq, c.lock
    c.reset()
    after = (c.norm_freq, c.lock, bool(c.locked))
    y2 = np.asarray(c.steps(x))
    d.life["reset_clears"] = after
    d.life["reset_repeats"] = bool(
        c.norm_freq == f1 and c.lock == l1 and np.array_equal(y1, y2)
    )
    c.norm_freq = 0.005
    d.life["reseed"] = (c.norm_freq, c.lock, bool(c.locked))

    c = loop(4)
    tlm = Telemetry(1 << 14)
    c.set_telemetry(tlm, "car", 8)
    c.steps(tone(F0, 4096))
    rec = tlm.read_dict()
    d.life["probes"] = sorted(tlm.probe_names)
    d.life["records"] = {k: len(v) for k, v in rec.items()}
    d.life["flag"] = rec["car.locked"].tolist()

    a = loop(4)
    a.steps(x[:4000])
    blob = a.get_state()
    b = loop(4)
    b.set_state(blob)
    d.life["state_bytes"] = a.state_bytes()
    d.life["resume"] = bool(
        np.array_equal(
            np.asarray(a.steps(x[4000:])), np.asarray(b.steps(x[4000:]))
        )
    )

    R.table(
        ["property", "measured"],
        [
            [
                "`reset()` clears the loop",
                f"norm_freq {after[0]:g}, lock {after[1]:g}, "
                f"locked {after[2]}",
            ],
            [
                "`reset()` reproduces the first run",
                "bit for bit, output stream included"
                if d.life["reset_repeats"]
                else "**no**",
            ],
            [
                "`norm_freq = x` RE-SEEDS",
                f"norm_freq {d.life['reseed'][0]:g}, lock "
                f"{d.life['reseed'][1]:g}, locked {d.life['reseed'][2]} — "
                f"it is a re-seed, not a write",
            ],
            [
                "telemetry probes",
                ", ".join(f"`{p}`" for p in d.life["probes"]),
            ],
            [
                "records at `decim = 8` over 4096 samples",
                ", ".join(
                    f"{k} {v}" for k, v in sorted(d.life["records"].items())
                ),
            ],
            ["serialized size", f"{d.life['state_bytes']} bytes"],
            [
                "resume from a blob",
                "bit-exact" if d.life["resume"] else "**no**",
            ],
        ],
    )
    R.md(
        "`norm_freq = x` is the one surface whose name understates it: it "
        "re-seeds the NCO, resets the loop filter and drops the lock, so it "
        "is a re-acquisition rather than a nudge. The header says so; a "
        "caller reading only the property name would not expect it."
    )
    R.md()
    R.md(
        "The instantaneous NCO command — `dp_carrier_nda_get_nco_freq`, which "
        'the header calls *"the right readout for observing the loop track '
        'dynamics"* — has no Python face and no telemetry probe of its '
        "own: `car.freq` emits the integrator estimate, the same quantity "
        "`norm_freq` reads. So the one readout that rides a frequency ramp "
        f"with no lag is C-only (**{R.ref('get_nco_freq_readout')}**)."
    )
    R.md()

    R.md("### 2.12 How often the block lock decides")
    R.md()
    c = loop(2)
    c.set_block_lock(34, 1e-3, 3, 7)
    ends, was = [], c.lock
    for i, v in enumerate(noise_only(4000)):
        c.steps(np.array([v], np.complex64))
        if c.lock != was:
            was = c.lock
            ends.append(i)
    d.interval = (float(np.mean(np.diff(ends))), c.lock_interval, len(ends))
    R.md(
        f"`lock_interval` is the time a sized verify count needs. Over "
        f"{d.interval[2]} decisions of a 34-update block on noise the "
        f"statistic changed every {d.interval[0]:g} samples, and "
        f"`lock_interval` reads {d.interval[1]:g}."
    )
    R.md()
    # A phase step on a settled loop, at both orders.
    d.step = {}
    for order in (2, 3):
        c = loop(2)
        c.set_order(order, BN)
        nsamp = int(40 / BN)
        c.steps(np.ones(nsamp, np.complex64))
        said = c.settle_time
        y = c.steps(np.full(nsamp, np.exp(0.1j), np.complex64))
        took = int(np.flatnonzero(np.abs(np.angle(y)) > 0.002)[-1]) + 1
        d.step[order] = (said, took)
    R.md(
        "`settle_time` is the samples after which a phase step's error stays "
        "within 2 %. After a step of 0.1 rad at M = 2, no noise and `bn` "
        f"{BN:g}, the second-order loop took {d.step[2][1]} samples and "
        f"`settle_time` reads {d.step[2][0]:g}; the third-order one took "
        f"{d.step[3][1]} and it reads {d.step[3][0]:g}."
    )
    R.md()

    R.md("### 2.13 Held through a dropout")
    R.md()
    # Two loops on one signal, then on the same noise: one held, one left to
    # run. The mark is taken on the signal, and noise arrives before the
    # caller knows, so the hold has something to go back over.
    f0, f1, late, gone = 0.004, 0.005, 400, 8000
    sig, lost = tone(f0, 6000, snr_db=10.0), noise_only(gone)
    held, free = loop(2), loop(2)
    for c in (held, free):
        c.steps(sig)
        c.hold_here()
        c.steps(lost[:late])
    mark = loop(2)
    mark.steps(sig)
    held.set_coast(True)
    back = held.norm_freq
    held.steps(lost[late:])
    free.steps(lost[late:])
    d.hold = {
        "marked": mark.norm_freq,
        "back": back,
        "held": held.norm_freq,
        "free": free.norm_freq,
        "locked": held.locked,
    }
    # The signal comes back somewhere else: one that stayed at the mark would
    # look right at the old frequency whether the hold had ended or not.
    held.set_coast(False)
    held.steps(tone(f1, 6000, snr_db=10.0))
    d.hold |= {"moved": f1, "again": held.norm_freq}
    R.table(
        ["", "`norm_freq`, held", "left to run"],
        [
            [
                f"marked on the signal, which is at {f0:g}",
                f"{d.hold['marked']:.5f}",
                f"{d.hold['marked']:.5f}",
            ],
            [
                f"after {gone:,} samples of noise",
                f"{d.hold['held']:.5f}",
                f"{d.hold['free']:.5f}",
            ],
            [
                f"the hold off, the signal back at {f1:g}",
                f"{d.hold['again']:.5f}",
                "",
            ],
        ],
    )
    R.md(
        f"The hold began {late} samples into the noise and went back to the "
        "mark. While held the lock is down."
    )
    R.md()
    third_order(d)
    detectors(d)
    return d


def third_order(d: Data) -> None:
    """§2.14 to §2.16: the third order, from the C harness."""
    b = d.fade = harness_blocks(
        FADE, "carrier_nda", ROOT, ("--check", "--emit")
    )
    R.md("### 2.14 The third order: the detector's slope, and a ramp")
    R.md()
    R.md(
        "§2.14 to §2.16 are `native/validation/carrier_nda_fade.c`: the "
        "loop a receiver composes, one update a code period, at the CCSDS "
        "415.1 numbers (2.8 GHz, Es/N0 4 dB, the receiver's own bandwidth "
        "and lock rule). The Doppler rates are the pass geometry's: "
        "overhead from 350 km, and what a prediction leaves of it. "
        "`make validate-c` runs both carriers and the whole grid."
    )
    R.md()
    floor = b["slope"][0]["floor"]
    R.table(
        [
            "signal under the point",
            "limiter",
            "averaged",
            "unit",
            "unit, once its average has followed",
        ],
        [
            [
                f"{u['drop_db']:g} dB",
                *(
                    f"{r['at_drop']:.3f}"
                    for r in b["slope"]
                    if r["m"] == 2 and r["drop_db"] == u["drop_db"]
                ),
                f"{u['settled']:.3f}",
            ]
            for u in b["slope"]
            if u["denominator"] == "unit"
        ],
    )
    R.md(
        f"The slope at M = 2, as a share of a clean signal's. The "
        f"third-order loop is unstable under **{floor:.3f}**."
    )
    R.md()
    R.table(
        ["signal over the point", "M = 4", "M = 8"],
        [
            [
                f"{abs(r4['drop_db']):g} dB",
                f"{r4['at_drop']:.3f}",
                f"{r8['at_drop']:.3f}",
            ]
            for r4, r8 in zip(
                (r for r in b["slope"] if r["m"] == 4),
                (r for r in b["slope"] if r["m"] == 8),
            )
        ],
    )
    R.md(
        "M = 4 and 8 have the limiter only, and need a stronger arm sum "
        "before the third order is stable:"
    )
    R.md()
    R.table(
        [
            "M",
            "Es/N0 the third order needs, dB",
            "the arm sum's SNR there, dB",
        ],
        [
            [
                f"{r['m']:.0f}",
                f"{r['esn0_db']:.1f}",
                f"{r['snr_update_db']:.1f}",
            ]
            for r in b["need"]
        ],
    )
    R.table(
        ["order", "rate, Hz/s", "mean error, deg", "rms, deg", "slips"],
        [
            [
                f"{r['order']:.0f}",
                f"{r['rate_hz_s']:.1f}",
                f"{r['mean_deg']:.2f}",
                f"{r['rms_deg']:.2f}",
                f"{r['slips']:.0f}",
            ]
            if _follows(r)
            else [
                f"{r['order']:.0f}",
                f"{r['rate_hz_s']:.1f}",
                "does not follow",
                "",
                "",
            ]
            for r in b["ramp"]
        ],
    )
    R.md(f"On a ramp for {b['ramp'][0]['seconds']:.0f} s.")
    R.md()

    R.md("### 2.15 The third order through a fade")
    R.md()
    R.table(
        [
            "order",
            "rate, Hz/s",
            "coasts",
            "lost",
            "error at the return, Hz: median",
            "95%",
        ],
        [
            [
                f"{r['order']:.0f}",
                f"{r['rate_hz_s']:.1f}",
                f"{r['coasts']:.0f}",
                f"{r['lost']:.0f} of {r['draws']:.0f}",
                f"{r['err50_hz']:.2f}",
                f"{r['err95_hz']:.2f}",
            ]
            for r in b["fade"]
        ],
    )
    R.md(
        "The signal is gone for half a second. **Every row includes the "
        "flag's delay:** the coast starts only when the loop's own lock has "
        "had time to fall, 7 missed blocks and the one the signal ended in, "
        "86 ms. Until then the loop runs on noise and is still marked. The "
        "harness checks that the lock falls within it. With two coasts, a "
        "flag rises on noise in the middle and the loop runs as long again."
    )
    R.md()
    R.md(
        "**Above, and in §2.14's ramps, an order-3 loop is given the ramp's "
        "exact rate before it starts.** The same fade against what it is "
        "given:"
    )
    R.md()
    R.table(
        [
            "rate, Hz/s",
            "rate, `bn`^2 cycles an update squared",
            "rate given",
            "lost",
            "error at the return, Hz: median",
        ],
        [
            [
                f"{r['rate_hz_s']:.1f}",
                f"{r['rate_bn2']:.2f}",
                r["told"],
                f"{r['lost']:.0f} of {r['draws']:.0f}",
                f"{r['err50_hz']:.2f}",
            ]
            for r in b["told"]
        ],
    )
    R.md(
        "The loop finds the slow ramp from nothing and never the fast one. A "
        "receiver takes the rate from its acquisition."
    )
    R.md()

    R.md("### 2.16 Coming back")
    R.md()
    R.table(
        [
            "rate error, Hz/s",
            "lost, third order as it is",
            "lost, rate held to lock",
            "lost, `CarrierNda`",
        ],
        [
            [
                f"{r['dr_hz_s']:+.0f}",
                f"{r['as_is_lost']:.0f}",
                f"{r['held_lost']:.0f}",
                f"{r['shipped_lost']:.0f}",
            ]
            for r in b["pullin"]
        ],
    )
    R.md(
        f"Of {b['pullin'][0]['draws']:.0f} draws a row, a coast that ends "
        "15 Hz off. An error of the opposite sign to the frequency's is "
        "where the loop as it is learns a wrong rate; one of 50 Hz/s of the "
        "same sign is where a rate held without limit never lets it pull in. "
        f"Where the hold stops paying is {R.ref('hold_turns_on_same_sign')}."
    )
    R.md()
    R.md(
        "A start that is not told the rate spends one budget on two errors "
        "(`dp_carrier_nda_start_share()`): the rate, as a share of 0.1 "
        "`bn`^2 cycles an update squared, and the frequency, as a share of "
        "0.38 `bn` cycles an update."
    )
    R.md()
    R.table(
        ["rate's share", "frequency's share", "sum", "never pulled in"],
        [
            [
                f"{r['x'] / 0.1:.1f}",
                f"{r['e']:.1f}",
                f"{_share(r):.1f}",
                f"{r['lost']:.0f} of {r['draws']:.0f}",
            ]
            for r in b["norate"]
        ],
    )
    R.md(
        "At `bn` 0.04. `carrier_nda_fade.c norate 1000` runs three "
        "bandwidths, both carriers and 35 pairs of errors, and fails if a "
        "start inside the budget is lost. A start inside it may slip a cycle "
        "before its lock is declared."
    )
    R.md()


def detectors(d: Data) -> None:
    """§2.17: the detectors a loop could use, from the C harness."""
    b = d.detectors = harness_blocks(
        DETECTORS, "carrier_nda", ROOT, ("--check", "--emit")
    )
    R.md("### 2.17 The slope through a fade, and other detectors")
    R.md()
    R.md(
        "`native/validation/carrier_nda_detectors.c`. The slope is the "
        "loop's gain. A fade lowers it at once, the unit form's average "
        "brings part of it back, and the signal's return raises it until the "
        "average has followed. SNR is the arm's."
    )
    R.md()
    R.table(
        ["`M`", "form", "SNR", "fade", "begins", "settled", "ends"],
        [
            [
                f"{r['m']:.0f}",
                str(r["form"]),
                f"{r['snr_db']:.0f} dB",
                f"{r['drop_db']:.0f} dB",
                f"{r['at_drop']:.2f}",
                f"{r['settled']:.2f}",
                f"{r['at_return']:.2f}",
            ]
            for r in b["swing"]
            if r["drop_db"] in (0, 3, 6)
        ],
    )
    R.md(
        "Seven detectors, each with a slope of 1 on a clean signal. `/k` is "
        "divided by its own slope at the measured SNR, `dd` is "
        "decision-directed. Loss is the noise over the slope, against "
        "1/(2 SNR); jitter is the third-order loop's at `bn*t` 0.01."
    )
    R.md()
    rms = {(r["m"], r["snr_db"], r["form"]): r for r in b["jitter"]}
    R.table(
        ["`M`", "SNR", "form", "slope", "loss, dB", "jitter", "slips"],
        [
            [
                f"{r['m']:.0f}",
                f"{r['snr_db']:.0f} dB",
                str(r["form"]),
                f"{r['settled']:.2f}",
                f"{r['loss_db']:.1f}",
                f"{j['rms_deg']:.1f}°",
                f"{j['slips']:.0f}",
            ]
            for r in b["slope"]
            if r["drop_db"] == 0
            and (r["m"], r["snr_db"]) in ((2, 3), (4, 10), (8, 16))
            for j in (rms[r["m"], r["snr_db"], r["form"]],)
        ],
    )
    R.md(
        "The locks each keeps through a fade, and the offsets each pulls in "
        "from, take more draws than a report runs: `make validate-c` prints "
        'them, and `docs/design/carrier-nda.md` quotes them under "Which '
        'detector".'
    )
    R.md()


def _follows(r: dict) -> bool:
    """A ramp row whose loop tracks: not a slip in a run."""
    return r["slips"] == 0


def _fade(d: Data, order: int, coasts: int) -> dict:
    """§2.15's row on the steepest pass."""
    rows = [
        r
        for r in d.fade["fade"]
        if r["order"] == order and r["coasts"] == coasts
    ]
    return max(rows, key=lambda r: r["rate_hz_s"])


def _share(r: dict) -> float:
    """A `norate` row's share of the start's budget."""
    return r["x"] / 0.1 + r["e"]


def _pullin(d: Data, dr: float) -> dict:
    """§2.16's row at a rate error."""
    return next(r for r in d.fade["pullin"] if r["dr_hz_s"] == dr)


def _slope(d: Data, m: int, den: str, drop: float) -> dict:
    """§2.14's row."""
    return next(
        r
        for r in d.fade["slope"]
        if (r["m"], r["denominator"], r["drop_db"]) == (m, den, drop)
    )


# ═════════════════════════════════════════════════ 3. REVIEW
def review(d: Data) -> None:
    print("\nPHASE 2 — REVIEW")
    R.md("## 3. Review — findings, with verdicts")
    R.md()
    R.md(
        "`BY DESIGN` — correct and intended. `GAP` — a real shortfall, open. "
        "`FIXED` — found by this audit and repaired in the same pass. "
        "`C-ONLY` — a claim no binding reaches, carried in C."
    )
    R.md()

    R.find(
        "scale_invariance_quote",
        "FIXED",
        "The header quoted the discriminator's scale invariance as 5e-7 "
        "relative while `test_carrier_nda_core.c` section 9, which is what "
        "measures it, records 6.5e-7 at M = 8 and a scale of 1e15. Two "
        "numbers for one measurement, and the tighter one was the prose. "
        "Corrected to what the test holds, with the note that ~5 float eps "
        "is the rounding floor a float detector has rather than a level "
        "dependence.",
    )
    R.find(
        "threshold_cited_wrong_macro",
        "FIXED",
        "The threshold derivation cited `CARRIER_NDA_LOCK_DEFAULT_UP`, which "
        "is defined in `carrier_nda_core.c` and is invisible from the header "
        "— a derivation naming a symbol its own reader cannot reach, and a "
        "test hard-coding 0.5 would not have noticed `create()` installing "
        "something else. Section 15 now reads the threshold back off a "
        "CONSTRUCTED object and checks it against the analytic sd.",
    )
    R.find(
        "lock_default_docstring",
        "FIXED",
        "`configure_lock`'s docstring published `8 up` as the default — the "
        "value the same paragraph reports as false-locking 4 trials in 30 — "
        "against a shipped 64. Both faces needed the fix: `jm apply` "
        "updates the `.pyi` from the header and does NOT reconcile the "
        "sacred `_ext` fragment, so the runtime docstring had to be "
        "corrected as its own edit.",
    )
    R.find(
        "lock_detection_guide_stale",
        "GAP",
        "`docs/guide/lock-detection.md` is stale on this object in two "
        'ways: it classes CarrierNda as having "no closed-form (pfa, pd) '
        'sizing yet", which the header now derives in full, and it calls '
        'the statistic the "M-th-power arm ratio EMA" — a name from '
        "before the arm AGC was retired and the statistic became the "
        "limited `Re((z/|z|)^M)`. A guide describing a detector that no "
        "longer exists is worse than no guide. Filed as gh-736.",
    )
    R.find(
        "face_parity_checks_two_sections",
        "GAP",
        "`scripts/check_doc_face_parity.py` compares only "
        '`SECTIONS = ("Examples", "Raises")`, so a divergence in '
        "DESCRIPTION prose between the `.pyi` and the runtime docstring is "
        'invisible to it. It reported "0 divergent" for the entire time '
        f"{R.ref('lock_default_docstring')} was live, which is precisely the "
        "divergence it exists to catch. "
        "Filed as gh-736.",
    )

    _ceil = d.edges[SPS // N_ARM][1]
    _u2 = [v[0] for v in d.useed.values()]
    R.find(
        "first_bound_right",
        "GAP",
        f"The acquisition contract's first bound is RIGHT and now has a "
        f"measured constant; what the contract omits is a third bound in "
        f"different units. `k*bn/M` is not merely approximate — `bn/M` is "
        f"the scale the loop's whole acquisition behaviour collapses onto "
        f"(§2.5: nine (M, bn) pairs spanning 4x in each land on one curve "
        f"of settling time against `u = |df|*M/bn`), and inverting it gives "
        f"the number a composer needs: seed within `|df| <= bn/(4M)` and the "
        f"loop is settled within two loop time constants at every M and "
        f"`bn` measured, worst case {min(_u2):.2f} clean and "
        f"{d.useed_snr[-1][1][0]:.2f} at 6 dB, in units of `bn/M`. So "
        f"`k = 1/4` is the design value, and a coarse acquisition ahead of "
        f"this loop needs a frequency bin no wider than `bn/(2M)`. The "
        f"omission is the ARM's "
        f"absolute wall: pull-in also stops at a frequency that does not "
        f"scale with `bn` at all — {d.edges[1][1]:.5f} at a 1-sample arm "
        f"against {d.edges[8][1]:.5f} at an 8-sample one (M = 4), "
        f"{_ceil:.5f} at the shipped geometry — set by a window the header "
        f"charges a sensitivity cost alone. It is {0.5 / 4 / _ceil:.1f}x "
        f"tighter than the `1/(2M)` aliasing ceiling, so the aliasing bound "
        f"is unreachable by pulling in, and because it is a frequency "
        f"rather than a multiple of `bn` it binds FIRST at wide `bn`: at "
        f"`bn = 0.02` it sits at `u = 6.1`, inside the loop's own reach. "
        f"The LOUD/SILENT distinction is unaffected and confirmed. "
        f"Filed as gh-732.",
    )
    _hm = {m: d.arm_cost[m][NS.index(2)] for m in MS}
    R.find(
        "half_symbol_closed_form_wrong",
        "GAP",
        f"The header's closed form for the half-symbol arm, "
        f"`1/2 + 1/(M+1)`, does not reproduce: measured "
        f"{_hm[2]:.4f} / {_hm[4]:.4f} / {_hm[8]:.4f} against the predicted "
        f"0.8333 / 0.7000 / 0.6111, so it is 11% low at BPSK, 6% low at "
        f"QPSK and 4% high at 8PSK — wrong in both directions, so not a "
        f"missing constant. The direction of the claim is right and the "
        f"constant-modulus reference is exactly 1.0 as stated; it is the "
        f"formula that is not the object's. §2.6's measured table is the "
        f"answer the header delegates to this report, and the formula "
        f"should be replaced by a pointer to it. Filed as gh-733.",
    )
    _w = d.h0[8]
    R.find(
        "h0_variance_exact_look_not",
        "GAP",
        f'"Its H0 variance is 1/2 for EVERY M" is exact per look and does '
        f"not survive the arm. At a 1-sample arm the post-EMA spread is "
        f"{d.h0[1][0][1]:.4f} / {d.h0[1][1][1]:.4f} / {d.h0[1][2][1]:.4f} "
        f"against the analytic {ANALYTIC_SD:.4f} — the derivation, "
        f"confirmed. At an 8-sample arm it is {_w[0][1]:.4f} / "
        f"{_w[1][1]:.4f} / {_w[2][1]:.4f}, a factor of "
        f"{_w[0][1] / _w[2][1]:.2f} across M, because consecutive boxcar "
        f"outputs overlap and the M-th power decorrelates that overlap "
        f"faster at high order. So `eta` is "
        f"{UP_THRESH / _w[0][1]:.2f} sigma rather than "
        f"{UP_THRESH / ANALYTIC_SD:.2f} at M = 2 with a wide arm, and one "
        f"`lock_thresh` does not mean one Pfa across the `n` axis the "
        f"constructor accepts. §2.8 shows what it costs and why the shipped "
        f"`n_up = 64` is the thing holding the false-alarm budget. Filed "
        f"as gh-734.",
    )
    R.find(
        "get_nco_freq_readout",
        "GAP",
        "`dp_carrier_nda_get_nco_freq` — the instantaneous NCO command, which "
        "the header calls the right readout for observing loop dynamics "
        "because its mean rides a ramp with no lag — is reachable from "
        "neither the Python face nor telemetry. `car.freq` emits the "
        "integrator-only estimate, which is what `norm_freq` already "
        "returns, so the two published views of the loop's frequency are "
        "the same view. Same shape as resamp's `get_ctrl_acc` before it was "
        "bound: the diagnostic that matters is the one the binding "
        "skipped. Filed as gh-735.",
    )
    R.find(
        "disc_forceinline_no_binding",
        "C-ONLY",
        "`dp_carrier_nda_disc` is `JM_FORCEINLINE` and has no binding, so "
        "every claim about the discriminator itself — the `{1, 1/2, 1/4}` "
        "scaling that equalises the S-curve slope, the slope of 2, the "
        "`+-1` bound, exact zero on a degenerate sample, and the twenty "
        "decades of scale invariance — is unreachable from Python by "
        "construction. It is carried by `test_carrier_nda_core.c` sections "
        "3, 9 and 14 and by `native/validation/carrier_nda_scurve.c`; this "
        "report measures the LOOP those properties produce and says so "
        "wherever it does.",
    )
    R.find(
        "fold_ambiguity_sharp_edge_worth",
        "BY DESIGN",
        "The M-fold ambiguity has a sharp edge worth stating: the loop's "
        "stable phases are the 0-grid, so a pi/4-offset QPSK constellation "
        "— which is what `mpsk_map` produces, and what a caller will hand "
        "it — sits exactly on the detector's UNSTABLE equilibrium. On a "
        "noiseless stream seeded with zero frequency error the loop can "
        "hang there and report `lock = -1.0000`, a perfect ANTI-lock. Any "
        "carrier offset or any noise breaks it and the loop settles on a "
        "stable phase with `lock = +1`. Correct behaviour for an M-th-power "
        "detector, but it is how a validator or a caller measures -1 and "
        "concludes the detector is inverted, so it belongs in the record. "
        "`native/validation/carrier_nda_lock.c` documents the same trap "
        "from the other side.",
    )
    _at = {
        r["drop_db"]: r
        for r in d.fade["slope"]
        if r["m"] == 2 and r["denominator"] == "unit"
    }
    R.find(
        "slope_under_the_floor",
        "BY DESIGN",
        f"A fade takes the third-order loop under its lower gain edge: at an "
        f"8 dB drop the unit form's slope is {_at[8.0]['at_drop']:.2f} of "
        f"nominal against a floor of {_at[8.0]['floor']:.2f}, until its "
        f"average follows ({_at[8.0]['settled']:.2f}), and at 12 dB it stays "
        f"under ({_at[12.0]['settled']:.2f}). An unstable loop needs time to "
        f"leave, and the caller's flags stop it first, which is what "
        f"`set_coast()` is for. In `carrier_nda_fade.c fade 1000`, half a "
        f"second with no signal loses 41 to 43 of 1000 third-order loops "
        f"left to run, against 4 second-order ones at 29.4 Hz/s. Coasted, "
        f"the third order loses none, in any fade of the sweep. **At order "
        f"3, coast a fade; do not run through it.**",
    )
    R.find(
        "hold_turns_on_same_sign",
        "BY DESIGN",
        "Holding the rate on the way back is not better everywhere. In "
        "`carrier_nda_fade.c pullin 1000` at 15 Hz off, it loses none where "
        "the free loop loses 26, for a rate error of -50 Hz/s. For one of "
        "the frequency's own sign it turns between 30 and 40 Hz/s: 3 lost "
        "against 5 at +30, 9 against 8 at +40, and 18 against 8 at +50. A "
        "rate held to lock with no limit loses 47, 668 and 980 there. An "
        "averaged rate of a receiver at this point is well inside: "
        "`carrier_nda_fade.c rate 1000` prints its error at the end of a "
        "fade.",
    )
    R.find(
        "track_vs_declare_envelopes",
        "BY DESIGN",
        f"Tracking and declaring are different envelopes, and the gap is "
        f"wide: of {len(d.esno)} points in §2.2, "
        f"{sum(1 for r in d.esno if r[5])} track the carrier and "
        f"{sum(1 for r in d.esno if r[4])} declare lock. An RRC-shaped "
        f"stream at M = 8 is tracked to {max(d.rrc[8][0]):.0e}, averaged "
        f"over the second half of a record, and declares in "
        f"{sum(d.rrc[8][2])} of {len(EDGE_SEEDS)} records with no noise "
        f"at all (§2.1). This is consistent with `docs/design/mpsk.md`, "
        f"which rules that `lock`/`locked` are telemetry and user "
        f"reassurance and NEVER control — but a caller who gates a receiver "
        f"on `locked` has built exactly the control path that rule "
        f"forbids, and will refuse a loop that is working. The rule needed "
        f"a measurement behind it and now has one.",
    )


# ═════════════════════════════════════════════════ 4. LIMITS
def limits(d: Data) -> None:
    print("\nPHASE 3 — LIMITS")
    R.md("## 4. Limits")
    R.md()
    R.md(
        "Claims a caller may rely on. A failure here is a regression, not a "
        "new finding — every one is asserted by "
        "`src/doppler/track/tests/test_validation_limits.py`, which runs "
        "this same `build()` in the ordinary pytest suite."
    )
    R.md()

    # --- the headline capability ---------------------------------------
    R.limit(
        all(abs(r[4] - F0) < TRACK_TOL for r in d.cold),
        f"every M acquires the carrier from a cold start at every stimulus "
        f"— unmodulated, rect M-PSK and RRC M-PSK — with NO symbol timing "
        f"(worst error {max(abs(r[4] - F0) for r in d.cold):.1e})",
    )
    R.limit(
        all(r[2] == r[3] for r in d.cold),
        "and emits exactly one de-rotated sample per input sample on every "
        "one of them — the arm is a moving average, not a decimator",
    )
    # Keyed on the STIMULUS, not on `locked`: the RRC rows declare in some
    # draws and not in others, so a limit written "wherever it declares"
    # would change meaning with the seed.
    _cm = [r for r in d.cold if "RRC" not in r[1]]
    R.limit(
        all(abs(r[7]) < 1e-6 for r in _cm),
        f"on the constant-modulus and rect-pulse inputs the header's "
        f"contract is written for, the de-rotated stream is carrier-free to "
        f"the float floor (worst residual "
        f"{max(abs(r[7]) for r in _cm):.1e} cycles/sample)",
    )
    R.limit(
        all(abs(r[7]) < 5e-4 for r in d.cold),
        f"and an RRC-shaped input, which costs the loop four orders of "
        f"steady-state accuracy, still leaves the residual inside the same "
        f"5e-4 tolerance the frequency is held to (worst "
        f"{max(abs(r[7]) for r in d.cold):.1e}) — usable output does not "
        f"depend on the lock decision ({R.ref('track_vs_declare_envelopes')})",
    )
    R.limit(
        all(r[5] > 0.8 and r[6] for r in d.cold if "RRC" not in r[1]),
        f"a rect-pulse or unmodulated input declares lock at every M, in "
        f"every draw of §2.1, with the statistic above 0.8 where "
        f"{UP_THRESH:g} declares (least "
        f"{min(r[5] for r in d.cold if 'RRC' not in r[1]):.2f})",
    )

    # --- tracking vs declaring ------------------------------------------
    _track = [r for r in d.esno if r[5]]
    R.limit(
        len(_track) > len([r for r in d.esno if r[4]]),
        f"the TRACKING envelope is strictly wider than the DECLARING one "
        f"({len(_track)} of {len(d.esno)} Es/N0 points track, "
        f"{len([r for r in d.esno if r[4]])} declare) — `locked` is a "
        f"telemetry statement about the M-th power, not a statement about "
        f"whether the loop is working ({R.ref('track_vs_declare_envelopes')})",
    )
    R.limit(
        all(r[5] for r in d.esno if r[1] >= (17.0 if r[0] == 8 else 15.0))
        and max(d.edge[17.0]) < TRACK_TOL <= max(d.edge[15.0]),
        f"and every M tracks to better than {TRACK_TOL:g} cycles/sample (half "
        f"the offset): M of 4 and below at Es/N0 of 15 dB and above, and "
        f"M = 8 at 17 dB and above, there in all of {len(EDGE_SEEDS)} draws "
        f"(worst {max(d.edge[17.0]):.1e}); at 15 dB "
        f"{sum(x >= TRACK_TOL for x in d.edge[15.0])} of them miss (§2.2)",
    )

    # --- the acquisition contract ---------------------------------------
    _prod = {a: [m * e for m, e in zip(MS, v)] for a, v in d.edges.items()}
    R.limit(
        all(max(p) / min(p) < 1.02 for p in _prod.values()),
        f"the pull-in ceiling scales as exactly `1/M`: `M x edge` is "
        f"constant to "
        f"{max(max(p) / min(p) for p in _prod.values()) - 1:.2%} at every "
        f"arm length, so an 8PSK caller needs four times tighter tuning "
        f"than a BPSK one",
    )
    _arms = [d.edges[a][1] for a in sorted(d.edges)]
    R.limit(
        all(b < a for a, b in zip(_arms, _arms[1:])),
        f"and it tightens monotonically as the arm window widens "
        f"({' > '.join(f'{v:.4f}' for v in _arms)} cyc/sample, M = 4) — the "
        f"arm is not sensitivity-only ({R.ref('first_bound_right')})",
    )
    R.limit(
        all(
            v < 0.5 / m / 3.0 for a in d.edges for m, v in zip(MS, d.edges[a])
        ),
        "the ceiling is at least 3x below the `1/(2M)` aliasing ceiling at "
        "every geometry, so pulling in can never reach the aliasing bound — "
        "a caller reaches it only by being SEEDED near an alias",
    )
    # The widest bn swept in §2.5, which is the row at its ceiling on the
    # middle record (the corrected loop, #3224, needs more than 100k
    # samples to reach it): middle budget against long budget.
    _, _mid, _long = d.edge_bn[0][1]
    R.limit(
        abs(_mid - _long) < 0.02 * _long,
        f"the pull-in RANGE is bn-independent: at "
        f"`bn = {d.edge_bn[0][0]:g}` a 400k budget and a 1.6M budget give "
        f"the same edge to {abs(_mid - _long) / _long:.1%}",
    )
    R.limit(
        all(
            b >= a
            for vals in (d.edge_bn[i][1] for i in range(len(d.edge_bn)))
            for a, b in zip(vals, vals[1:])
        ),
        "and narrowing `bn` never widens it — a longer record only ever "
        "recovers range that a narrow loop had not reached yet",
    )
    # --- the loop's own scale, and the seeding rule that falls out -------
    #
    # The linear regime is the first two columns (u = 0.125, 0.25) and the
    # nonlinear one is everything from u = 1; they are asserted separately
    # because they are different claims. A single "monotone in u" limit
    # spanned both and FAILED -- correctly, and for the interesting reason:
    # inside the lock-in region settling does not grow with the offset at
    # all, so the two columns differ only by the probe's resolution.
    _lin = [d.ptime[k][i] for k in d.ptime for i in (0, 1)]
    R.limit(
        max(_lin) / min(_lin) < 1.15 and max(_lin) < 2.5,
        f"inside `u = |df|*M/bn <= 1/4` the settling time does not depend on "
        f"the offset: every (M, bn) pair reads {min(_lin):.2f} to "
        f"{max(_lin):.2f} loop time constants, which is the loop's own step "
        f"response — predictable in the strongest sense, CONSTANT rather "
        f"than merely bounded",
    )
    _nl = [[v for v in d.ptime[k][3:] if not np.isnan(v)] for k in d.ptime]
    R.limit(
        all(all(b > a for a, b in zip(v, v[1:])) for v in _nl if len(v) > 1),
        "and outside it the beat-note term takes over: settling grows "
        "strictly with `u` at every (M, bn) from `u = 1` upward",
    )
    _quad = [
        d.ptime[k][5] / d.ptime[k][4]
        for k in d.ptime
        if not np.isnan(d.ptime[k][5])
    ]
    R.limit(
        all(v > 3.0 for v in _quad),
        f"superlinearly — doubling `u` from 2 to 4 costs "
        f"{min(_quad):.1f}x to {max(_quad):.1f}x, against the 4x of the "
        f"classical quadratic type-2 pull-in law",
    )
    _spread = [
        max(vs) / min(vs)
        for vs in (
            [d.ptime[(m, bn)][i] for m in MS]
            for bn in (0.02, 0.01, 0.005)
            for i in range(len(d.ptime_fracs))
        )
        if not any(np.isnan(v) for v in vs)
    ]
    R.limit(
        bool(_spread) and max(_spread) < 1.02,
        f"M drops out of the collapse entirely: at a fixed `u` and `bn` the "
        f"three orders agree to {max(_spread) - 1:.2%}, which is what makes "
        f"`u` a design variable rather than a curve fit",
    )
    _u2 = [v[0] for v in d.useed.values()]
    R.limit(
        all(v >= 0.25 for v in _u2),
        f"**the seeding rule**: a residual inside `|df| <= bn/(4M)` settles "
        f"within two loop time constants (`2/bn` samples) at every M and "
        f"`bn` measured — worst case {min(_u2):.2f}, best "
        f"{max(_u2):.2f}, so `u = 1/4` carries margin",
    )
    _n6 = d.useed_snr[-1][1][0]
    R.limit(
        _n6 >= 0.25,
        f"and it survives noise: at 6 dB the two-constant window is still "
        f"{_n6:.2f} in the same units, so a coarse acquisition placing the "
        f"residual inside `bn/(4M)` hands over a loop that locks promptly "
        f"rather than one that grinds",
    )
    R.limit(
        all(
            all(b >= a for a, b in zip(v, v[1:]))
            for v in list(d.useed.values()) + [v for _, v in d.useed_snr]
        ),
        "a longer budget never buys a smaller window, at every noise level "
        "measured",
    )

    # --- the false lock, in both directions ------------------------------
    cm = d.cap_map
    _true = [
        (f, t, lk)
        for f, t, lk, dc in zip(
            cm["f"], cm["tracked"], cm["lock"], cm["locked"]
        )
        if dc and abs(t - f) < 1e-4
    ]
    _false = [
        (f, t, lk)
        for f, t, lk, dc in zip(
            cm["f"], cm["tracked"], cm["lock"], cm["locked"]
        )
        if dc and abs(t - f) >= 1e-4
    ]
    _dead = [
        (f, lk)
        for f, t, lk, dc in zip(
            cm["f"], cm["tracked"], cm["lock"], cm["locked"]
        )
        if not dc
    ]
    R.limit(
        bool(_false),
        f"the SILENT failure is reproducible: seeding at zero against a "
        f"carrier near `1/M` gives {len(_false)} stable false locks in the "
        f"swept band",
    )
    R.limit(
        all(abs((t - f) + 1.0 / cm["m"]) < 1e-4 for f, t, _ in _false),
        f"and each is wrong by EXACTLY `1/M` = {1.0 / cm['m']:g} "
        f"cycles/sample, which is what makes the false locks a lattice "
        f"rather than a drift",
    )
    R.limit(
        all(lk > 0.9 for _, _, lk in _false),
        f"while reading a lock statistic of at least "
        f"{min(lk for _, _, lk in _false):+.4f} — nothing self-referenced "
        f"detects it, which is why it takes an external reference, a sync "
        f"word or a seeded coarse estimate",
    )
    R.limit(
        all(lk < 0.2 for _, lk in _dead),
        f"the OTHER failure is loud, as promised: outside every capture "
        f"band the statistic stays below "
        f"{max(lk for _, lk in _dead):+.4f} and `locked` never asserts",
    )
    R.limit(
        len(_true) > 1 and all(lk > 0.99 for _, _, lk in _true),
        "and inside the true band the loop tracks exactly, with the "
        "statistic at its ceiling",
    )

    # --- what the arm costs ----------------------------------------------
    R.limit(
        all(abs(v - 1.0) < 1e-4 for m in MS for v in d.arm_cm[m]),
        "a CONSTANT-MODULUS input costs the arm nothing at any window "
        "length or any M (1.0000 throughout) — the loss is data "
        "transitions, not averaging",
    )
    R.limit(
        all(
            b <= a + 1e-3
            for m in (4, 8)
            for a, b in zip(d.arm_cost[m], d.arm_cost[m][1:])
        ),
        "and with data present the coherent gain falls monotonically as the "
        "window widens at M = 4 and 8 — the header's direction, measured",
    )
    # At M = 2 the statistic is limited, (z/|z|)^2: a window straddling a
    # sign change off its centre keeps unit magnitude and the carrier's
    # phase, so it costs nothing; only a window centred on a transition
    # sums to zero. At 8 samples a symbol that is one position in 8, half of
    # them a sign change: 1/16 of looks at EVERY even window, a gain of
    # 15/16 whatever the length. The old loop's data happened to fall in
    # order; the claim was never M = 2's.
    _m2 = d.arm_cost[2][1:]
    R.limit(
        max(_m2) - min(_m2) < 0.03 and max(_m2) <= 15.0 / 16.0 + 0.005,
        f"and at M = 2 it is flat, {min(_m2):.3f} to {max(_m2):.3f} over "
        f"windows of 2 to 8: the limited statistic loses only the looks "
        f"centred on a transition, 1/16 at every even length, so 15/16 is "
        f"its ceiling and the loop's jitter takes the rest",
    )
    R.limit(
        all(d.arm_cost[m][0] > 0.999 for m in MS),
        "a 1-sample arm loses nothing at any M, which is the control that "
        "attributes the rest of the sweep",
    )
    R.limit(
        all(d.arm_cost[m][NS.index(2)] > 0.55 for m in MS),
        f"the half-symbol arm still clears the shipped declare threshold at "
        f"every M (worst {min(d.arm_cost[m][NS.index(2)] for m in MS):.4f} "
        f"against {UP_THRESH:g}) — a caller may choose it, and §2.6's table "
        "rather than the header's closed form is what it costs "
        f"({R.ref('half_symbol_closed_form_wrong')})",
    )

    # --- the lock statistic's H0 law --------------------------------------
    R.limit(
        all(abs(s[1] - ANALYTIC_SD) < 0.02 * ANALYTIC_SD for s in d.h0[1]),
        f"with a 1-sample arm the post-EMA H0 spread matches the derived "
        f"{ANALYTIC_SD:.5f} at every M to within 2% — the threshold chain "
        f"is arithmetically sound",
    )
    R.limit(
        all(abs(s[0]) < 0.02 for v in d.h0.values() for s in v),
        "and the statistic is zero-mean under H0 at every M and every arm "
        "length, which is the property a threshold is measured from",
    )
    _low = min(
        narrowing_t(d.h0_sds[a][i], d.h0_sds[1][i])
        for a in d.h0_sds
        if a != 1
        for i in range(len(MS))
    )
    # The failing case: the geometry nearest the 1-sample arm, narrowed by
    # the least the draw count was sized to catch.
    _cut = narrowing_t((1.0 - H0_NARROWING) * d.h0_sds[2][-1], d.h0_sds[1][-1])
    R.limit(
        _low >= -H0_CRIT > _cut,
        "no geometry has a NARROWER H0 spread than the independent-look "
        "derivation predicts — the arm's overlap can only cost effective "
        f"looks, never add them (over {H0_DRAWS} noise draws the lowest mean "
        f"difference from the 1-sample arm is {_low:+.1f} of its standard "
        f"errors, refused below {-H0_CRIT:.1f}; the M = {MS[-1]} 2-sample arm "
        f"narrowed by {H0_NARROWING:.0%} reads {_cut:+.1f}). {H0_DRAWS} is "
        f"the fewest draws that miss a {H0_NARROWING:.0%} narrowing, and "
        f"refuse a healthy loop, at most {H0_MISS:.1%} of the time each: one "
        f"draw's difference scatters by {H0_SIGMA:.1%}, from the lock "
        "average's coefficient and the record's length",
    )
    R.limit(
        d.h0[8][0][1] > 1.4 * ANALYTIC_SD,
        f"but a wide arm at low M is far outside it: "
        f"{d.h0[8][0][1]:.4f} at M = 2 with an 8-sample arm, "
        f"{d.h0[8][0][1] / ANALYTIC_SD:.2f}x the derived value, so the "
        f"shipped 0.5 is only {UP_THRESH / d.h0[8][0][1]:.2f} sigma there "
        f"({R.ref('h0_variance_exact_look_not')})",
    )

    # --- the verify count, asserted in BOTH directions --------------------
    _worst = next(r for r in d.verify if r[0] == 2 and r[1] == 8)
    R.limit(
        all(r[2][3] == 0 for r in d.verify),
        "the shipped `n_up = 64` gives ZERO false declares against "
        "noise-only input at every geometry measured, including the worst",
    )
    R.limit(
        _worst[2][0] > 0,
        f"and the test is not vacuous: at the same geometry `n_up = 8` — "
        f"the value a composing receiver uses on this same statistic — "
        f"false-declares {_worst[2][0]}/60. A verify count shorter than "
        f"`N_eff` is counting one look several times",
    )
    R.limit(
        all(b <= a for a, b in zip(_worst[2], _worst[2][1:])),
        f"with the count monotone in between "
        f"({' -> '.join(str(v) for v in _worst[2])} over 60 trials at "
        f"n_up = 8, 16, 32, 64)",
    )

    # --- amplitude, and the absent AGC ------------------------------------
    R.limit(
        all(max(v) - min(v) < 1e-6 for v in d.amp.values()),
        f"eight decades of input amplitude move the tracked carrier by at "
        f"most {max(max(v) - min(v) for v in d.amp.values()):.1e} "
        f"cycles/sample at every M — the loop gain is amplitude-invariant "
        f"and needs no AGC in front of it",
    )

    # --- bn, n and the reference -------------------------------------------
    _s = [s for _, s in d.settle_n]
    R.limit(
        max(_s) / max(min(_s), 1) < 1.5,
        f"`bn` is n-invariant: settling moves by "
        f"{max(_s) / max(min(_s), 1):.2f}x across a factor of eight in arm "
        f"length, so one `bn` is one loop bandwidth whatever `n` is",
    )

    # --- lifecycle ---------------------------------------------------------
    R.limit(
        d.life["reset_repeats"],
        "`reset()` reproduces the first run bit for bit, output stream "
        "included",
    )
    R.limit(
        d.life["reset_clears"] == (0.0, 0.0, False),
        "and leaves the loop at its seed frequency with the lock EMA "
        "cleared and the lock decision dropped",
    )
    R.limit(
        d.life["reseed"][1] == 0.0 and not d.life["reseed"][2],
        "writing `norm_freq` is a RE-SEED, not a nudge: it drops the lock "
        "and clears the integrator",
    )
    R.limit(
        d.life["probes"]
        == [
            "car.e",
            "car.freq",
            "car.freq_rate",
            "car.freq_rate_held",
            "car.lock",
            "car.locked",
            "car.nco",
        ],
        f"the loop publishes exactly seven probes "
        f"({', '.join(d.life['probes'])})",
    )
    R.limit(
        {n for k, n in d.life["records"].items() if k != "car.locked"}
        == {4096 // 8},
        f"all but the flag emitted once per input sample and thinned by "
        f"`decim` alone ({4096 // 8} records per probe over 4096 samples at "
        f"decim 8)",
    )
    R.limit(
        d.life["flag"] == [0.0, 1.0],
        "and the flag, `car.locked`, written when it changes, whatever "
        "`decim` is: twice on a tone, unlocked and then locked",
    )
    R.limit(
        d.life["resume"],
        f"and a {d.life['state_bytes']}-byte state blob resumes the loop "
        f"bit-exactly in a fresh instance",
    )
    R.limit(
        d.interval[2] > 100 and d.interval[0] == d.interval[1],
        f"`lock_interval` is the samples between two block-lock decisions "
        f"({d.interval[0]:g} counted over {d.interval[2]} decisions)",
    )
    (two, two_took), (three, three_took) = d.step[2], d.step[3]
    R.limit(
        abs(two / two_took - 1) < 0.01
        and abs(three / three_took - 1) < 0.01
        and three_took > 2 * two_took,
        f"`settle_time` is the time a phase step takes to come within 2 %, to "
        f"1 %, at both orders ({two:g} said and {two_took} measured, "
        f"{three:g} and {three_took})",
    )
    h = d.hold
    R.limit(
        h["marked"] == h["back"] == h["held"]
        and abs(h["free"] - h["marked"]) > 1e-4
        and not h["locked"],
        f"`set_coast(True)` goes back to the frequency `hold_here()` marked "
        f"and keeps it to the bit through noise, unlocked; left to run the "
        f"loop walks off by {abs(h['free'] - h['marked']):.1e}",
    )
    R.limit(
        abs(h["again"] - h["moved"]) < 2e-4
        and abs(h["marked"] - h["moved"]) > 5e-4,
        "`set_coast(False)` lets it follow the signal again: back at "
        f"{h['moved']:g}, it is found to "
        f"{abs(h['again'] - h['moved']):.1e}",
    )

    # --- the third order ---------------------------------------------------
    r2, r3 = (
        max(
            (r for r in d.fade["ramp"] if r["order"] == k and _follows(r)),
            key=lambda r: r["rate_hz_s"],
        )
        for k in (2, 3)
    )
    R.limit(
        r3["rate_hz_s"] > 50 * r2["rate_hz_s"]
        and abs(r3["mean_deg"]) < 0.1 * r2["mean_deg"],
        f"order 3 follows {r3['rate_hz_s']:.0f} Hz/s with "
        f"{abs(r3['mean_deg']):.2f} deg of steady error; order 2 stands "
        f"{r2['mean_deg']:.1f} deg off at {r2['rate_hz_s']:.0f} Hz/s and "
        "does not follow the other",
    )
    one, two, gone = _fade(d, 3, 1), _fade(d, 3, 2), _fade(d, 2, 1)
    R.limit(
        one["lost"] == two["lost"] == 0 and gone["lost"] == gone["draws"],
        f"half a second without a signal at {one['rate_hz_s']:.0f} Hz/s "
        f"loses {one['lost']:.0f} of {one['draws']:.0f} at order 3 given "
        f"the rate, {two['lost']:.0f} with the coast broken in two, and all "
        f"{gone['draws']:.0f} at order 2",
    )
    steep = [r for r in d.fade["told"] if r["rate_hz_s"] > 1000]
    slow = [r for r in d.fade["told"] if r["rate_hz_s"] < 1000]
    none = next(r for r in steep if r["told"] == "nothing")
    R.limit(
        all(r["lost"] == 0 for r in slow)
        and all(r["lost"] == 0 for r in steep if r is not none)
        and none["lost"] == none["draws"],
        f"order 3 through that fade needs its rate to 10 % or 100 Hz/s, and "
        f"loses all {none['draws']:.0f} given none; at "
        f"{slow[0]['rate_hz_s']:.0f} Hz/s it needs none",
    )
    p30, p50, m50 = _pullin(d, 30.0), _pullin(d, 50.0), _pullin(d, -50.0)
    R.limit(
        m50["shipped_lost"] == p30["shipped_lost"] == 0
        and p50["shipped_lost"] < 0.1 * p50["held_lost"],
        "a return 15 Hz off pulls in on a rate 30 Hz/s wrong either way, "
        f"and at 50 Hz/s the limit of `5/bn` updates loses "
        f"{p50['shipped_lost']:.0f} where a hold without one loses "
        f"{p50['held_lost']:.0f}",
    )
    inside = [r for r in d.fade["norate"] if _share(r) < 1.0 + 1e-9]
    both = next(r for r in d.fade["norate"] if _share(r) > 1.5)
    R.limit(
        len(inside) == 3
        and all(r["lost"] == 0 for r in inside)
        and both["lost"] > 0,
        "a start not told the rate pulls in while its two errors sum to 1 "
        "or less (`dp_carrier_nda_start_share()`): none of "
        f"{sum(r['draws'] for r in inside):.0f} lost, and "
        f"{both['lost']:.0f} of {both['draws']:.0f} with each at its own "
        "limit",
    )
    top = {
        int(r["order"]): r["max_hz_s"]
        for r in d.fade["maxrate"]
        if r["fc_ghz"] == 2.8
    }
    R.limit(
        r2["rate_hz_s"] < top[2] < r3["rate_hz_s"] and isinf(top[3]),
        f"`dp_carrier_nda_max_norm_rate()` is {top[2]:.0f} Hz/s for the "
        f"order-2 loop, which follows {r2['rate_hz_s']:.0f} and not "
        f"{r3['rate_hz_s']:.0f}, and no limit for order 3",
    )
    held = [r for r in d.fade["hold"] if r["share"] <= 0.5]
    past = [r for r in d.fade["hold"] if r["share"] > 0.5]
    near = ("lost_0", "lost_0p05", "lost_0p1")
    R.limit(
        len(held) == 4
        and all(r["slipped"] == 0 for r in held)
        and all(r[k] == 0 for r in held for k in near)
        and past[0]["slipped"] == past[0]["runs"],
        "the second-order loop holds more than that limit: at 0.5 of the "
        f"rate it has no rest point past, none of "
        f"{sum(r['runs'] for r in held):.0f} runs of "
        f"{held[0]['seconds']:.0f} s slips and none of "
        f"{sum(r['starts'] for r in held) * len(near):.0f} starts within "
        f"0.1 `bn` is lost; at {past[0]['share']:.1f} every run slips",
    )
    need = {int(r["m"]): r["esn0_db"] for r in d.fade["need"]}
    R.limit(
        need[2] < 4.0 - 9.0 and need[4] > 4.0 and need[8] > need[4] + 5.0,
        f"at Es/N0 4 dB the third order is stable at M = 2, which needs "
        f"{need[2]:.1f} dB, and not at 4 or 8, which need {need[4]:.1f} and "
        f"{need[8]:.1f} dB",
    )
    at, down = _slope(d, 2, "unit", 0.0), _slope(d, 2, "unit", 8.0)
    R.limit(
        at["at_drop"] > 3 * at["floor"] and down["at_drop"] < down["floor"],
        f"the unit form's slope is {at['at_drop']:.2f} at Es/N0 4 dB, over "
        f"three times the third order's floor of {at['floor']:.2f}, and "
        f"{down['at_drop']:.2f}, under it, at an 8 dB drop",
    )
    unit = {
        r["drop_db"]: r
        for r in d.detectors["swing"]
        if r["form"] == "unit" and r["m"] == 2
    }
    R.limit(
        unit[3]["at_drop"] > 0.4
        and unit[3]["at_return"] < 2.0
        and unit[6]["at_drop"] < 0.4,
        "a fade of 3 dB from an arm SNR of 3 dB keeps the unit form's slope "
        f"from {unit[3]['at_drop']:.2f} to {unit[3]['at_return']:.2f}, inside "
        "the 0.4 to 2 the third-order filter is proved stable over; one of "
        f"6 dB, at {unit[6]['at_drop']:.2f}, leaves it",
    )


# ═════════════════════════════ front matter (written last, read first)
def executive(d: Data) -> None:
    """The status line, and the six things a caller should leave with.

    Authored against the body rather than derived from it, because "what
    matters" is judgement — but every one of these is a claim §2 measures
    and §4 asserts, so a reader can chase any of them down.
    """
    ceiling = d.edges[SPS // N_ARM][1]
    seed_u = min(v[0] for v in d.useed.values())
    alias = [
        lk
        for f, t, lk, dc in zip(
            d.cap_map["f"],
            d.cap_map["tracked"],
            d.cap_map["lock"],
            d.cap_map["locked"],
        )
        if dc and abs(t - f) > 1e-4
    ]
    tracks = sum(1 for r in d.esno if r[5])
    declares = sum(1 for r in d.esno if r[4])
    R.executive(
        "CarrierNda",
        [
            f"**Seed it.** A residual inside `|df| <= bn/(4M)` is locked "
            f"within `2/bn` samples, and inside that window the settling "
            f"time does not depend on the offset at all — constant, not "
            f"merely bounded (worst case measured {seed_u:.2f} in units of "
            f"`bn/M`, {d.useed_snr[-1][1][0]:.2f} at 6 dB Es/N0). So a "
            f"coarse acquisition in front of this loop needs a frequency "
            f"bin no wider than `bn/(2M)` (§2.5). `bn` is the closed "
            f"loop's own noise bandwidth (#3224).",
            f"**Its worst failure is silent, and reproducible.** Every "
            f"`k/M` is a stable lock of the same width as the true one: "
            f"the loop sits there reporting a lock statistic of "
            f"{max(alias):+.4f} with the tracked frequency wrong by exactly "
            f"`1/M`. Nothing self-referenced detects it — it takes an "
            f"external reference, a sync word, or a search bounded to "
            f"`|df| < 1/(2M)` (§2.3).",
            f"**`lock` and `locked` are telemetry, never control.** They "
            f"describe the M-th power, not whether the loop is working: of "
            f"{len(d.esno)} Es/N0 points swept, {tracks} track the carrier "
            f"and only {declares} declare, and an RRC-shaped input at "
            f"M = 8 is tracked to {max(d.rrc[8][0]):.0e} on average and "
            f"hardly ever declares. A "
            f"receiver gated on `locked` will refuse a working loop (§2.2).",
            f"**Pull-in stops at a frequency, not at a multiple of `bn`.** "
            f"The arm window sets an absolute ceiling — {ceiling:.5f} "
            f"cycles/sample at the shipped geometry, M = 4 — which does not "
            f"move with `bn` and is {0.5 / 4 / ceiling:.1f}x tighter than "
            f"the `1/(2M)` aliasing ceiling. Widening the arm tightens it "
            f"further (§2.4).",
            f"**The input level cannot reach the loop.** Eight decades of "
            f"amplitude move the tracked carrier by at most "
            f"{max(max(v) - min(v) for v in d.amp.values()):.1e} "
            f"cycles/sample: the discriminator divides out its own `|z|^M`, "
            f"so there is no AGC in this object and none is wanted (§2.9).",
            f"**What `n` costs is the table in §2.6, not the header's "
            f"closed form.** `1/2 + 1/(M+1)` does not reproduce — measured "
            f"{d.arm_cost[2][NS.index(2)]:.4f} / "
            f"{d.arm_cost[4][NS.index(2)]:.4f} / "
            f"{d.arm_cost[8][NS.index(2)]:.4f} for the half-symbol arm "
            f"against 0.8333 / 0.7000 / 0.6111 predicted (gh-733).",
        ],
    )


# ═════════════════════════════════════════════════ plots
def plots(d: Data) -> None:
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    # --- §2.2 the two envelopes -----------------------------------------
    fig, (a1, a2) = plt.subplots(1, 2, figsize=(13, 4.5))
    for m in MS:
        pts = [r for r in d.esno if r[0] == m]
        a1.semilogy(
            [r[1] for r in pts],
            [max(r[2], 1e-9) for r in pts],
            "o-",
            lw=1.3,
            label=f"M = {m}",
        )
        a2.plot(
            [r[1] for r in pts],
            [r[3] for r in pts],
            "o-",
            lw=1.3,
            label=f"M = {m}",
        )
    a1.axhline(
        TRACK_TOL, color="0.4", ls=":", lw=1.1, label="tracking tolerance"
    )
    a1.invert_xaxis()
    a1.set_xlabel("Es/N0 (dB)")
    a1.set_ylabel("|tracked - true| (cyc/sample)")
    a1.set_title("The loop tracks well past where the statistic can say so")
    a1.grid(True, which="both", alpha=0.3)
    a1.legend(fontsize=8)
    a2.axhline(
        UP_THRESH, color="tab:red", ls="--", lw=1.1, label="declare threshold"
    )
    a2.invert_xaxis()
    a2.set_xlabel("Es/N0 (dB)")
    a2.set_ylabel("lock statistic")
    a2.set_title(
        "Declaring is the narrower envelope "
        f"({R.number('track_vs_declare_envelopes')})"
    )
    a2.grid(True, alpha=0.3)
    a2.legend(fontsize=8)
    fig.tight_layout()
    fig.savefig(HERE / "esno.png", dpi=110)
    plt.close(fig)

    # --- §2.3 the capture map -------------------------------------------
    cm = d.cap_map
    fig, (a1, a2) = plt.subplots(2, 1, figsize=(9, 7), sharex=True)
    a1.plot(
        cm["f"], cm["tracked"], "o-", lw=1.3, color="tab:blue", label="tracked"
    )
    a1.plot(cm["f"], cm["f"], ls=":", lw=1.2, color="0.4", label="truth")
    a1.plot(
        cm["f"],
        cm["f"] - 1.0 / cm["m"],
        ls="--",
        lw=1.2,
        color="tab:red",
        label=f"truth - 1/{cm['m']} (the alias)",
    )
    a1.set_ylabel("tracked carrier (cyc/sample)")
    a1.set_title(
        f"Seeded at zero, M = {cm['m']}: the true lock and its `1/M` twin "
        f"are indistinguishable from inside"
    )
    a1.grid(True, alpha=0.3)
    a1.legend(fontsize=8)
    a2.plot(
        cm["f"],
        cm["lock"],
        "o-",
        lw=1.3,
        color="tab:green",
        label="lock statistic",
    )
    a2.scatter(
        cm["f"][cm["locked"]],
        cm["lock"][cm["locked"]],
        s=70,
        facecolors="none",
        edgecolors="tab:red",
        lw=1.4,
        label="locked = True",
    )
    a2.axhline(
        UP_THRESH, color="tab:red", ls="--", lw=1.0, label="declare threshold"
    )
    a2.axvline(
        0.5 / cm["m"],
        color="0.5",
        ls=":",
        lw=1.2,
        label=f"1/(2M) = {0.5 / cm['m']:g}",
    )
    a2.set_xlabel("true carrier offset (cyc/sample)")
    a2.set_ylabel("lock statistic")
    a2.grid(True, alpha=0.3)
    a2.legend(fontsize=8)
    fig.tight_layout()
    fig.savefig(HERE / "capture_map.png", dpi=110)
    plt.close(fig)

    # --- §2.4 / §2.5 the ceiling and the time ---------------------------
    fig, (a1, a2) = plt.subplots(1, 2, figsize=(13, 4.5))
    arms = sorted(d.edges)
    for i, m in enumerate(MS):
        a1.loglog(
            arms, [d.edges[a][i] for a in arms], "o-", lw=1.4, label=f"M = {m}"
        )
        a1.axhline(
            0.5 / m, ls=":", lw=1.0, color=f"C{i}", label=f"1/(2M), M = {m}"
        )
    a1.set_xticks(arms)
    a1.set_xticklabels([str(a) for a in arms])
    a1.set_xlabel("arm length (samples)")
    a1.set_ylabel("pull-in ceiling (cyc/sample)")
    a1.set_title(
        "The ceiling is 1/M, and the ARM moves it "
        f"({R.number('first_bound_right')})"
    )
    a1.grid(True, which="both", alpha=0.3)
    a1.legend(fontsize=7, ncol=2)
    # Every (M, bn) on ONE axis in normalised coordinates: the argument IS
    # that they lie on one curve, so plotting them separately would show
    # nine lines and prove nothing.
    for (m, bn), vals in d.ptime.items():
        a2.loglog(
            d.ptime_fracs,
            [v if not np.isnan(v) else np.nan for v in vals],
            "o-",
            lw=1.0,
            alpha=0.75,
            color=f"C{MS.index(m)}",
            label=f"M = {m}" if bn == 0.01 else None,
        )
    a2.axvline(
        1.0, color="tab:green", ls="--", lw=1.4, label="u = 1: seed here"
    )
    a2.axhline(2.0, color="0.4", ls=":", lw=1.1, label="2 loop constants")
    a2.set_xlabel("normalised offset  u = |df| * M / bn")
    a2.set_ylabel("settling time, in loop constants (T * bn)")
    a2.set_title("Nine (M, bn) pairs, one curve — and where to seed")
    a2.grid(True, which="both", alpha=0.3)
    a2.legend(fontsize=8)
    fig.tight_layout()
    fig.savefig(HERE / "pullin.png", dpi=110)
    plt.close(fig)

    # --- §2.6 the arm cost ----------------------------------------------
    fig, ax = plt.subplots(figsize=(9, 5))
    arms = [SPS // n for n in NS]
    # The header's closed form is stated for the HALF-SYMBOL arm alone, so
    # it is drawn as a point at that arm length and not as a horizontal
    # line: a line would assert a prediction across an axis the header
    # never makes one on, and the gap to the measurement would then read as
    # a trend rather than as three separate disagreements.
    half_arm = SPS // 2
    for i, m in enumerate(MS):
        ax.semilogx(
            arms, d.arm_cost[m], "o-", lw=1.4, base=2, label=f"M = {m}, M-PSK"
        )
        ax.scatter(
            [half_arm],
            [0.5 + 1.0 / (m + 1)],
            marker="x",
            s=90,
            color=f"C{i}",
            zorder=5,
            label=f"header's 1/2 + 1/(M+1), M = {m}",
        )
    ax.semilogx(
        arms,
        d.arm_cm[MS[0]],
        "s--",
        lw=1.2,
        base=2,
        color="0.3",
        label="constant modulus (all M)",
    )
    ax.set_xticks(arms)
    ax.set_xticklabels([str(a) for a in arms])
    ax.set_xlabel("arm length (samples)")
    ax.set_ylabel("coherent gain = settled lock statistic")
    ax.set_title(
        "What the arm window costs, and what it does not "
        f"({R.number('half_symbol_closed_form_wrong')})"
    )
    ax.grid(True, which="both", alpha=0.3)
    ax.legend(fontsize=7, ncol=2)
    fig.tight_layout()
    fig.savefig(HERE / "arm_cost.png", dpi=110)
    plt.close(fig)

    # --- §2.7 / §2.8 the H0 spread and the verify count -----------------
    fig, (a1, a2) = plt.subplots(1, 2, figsize=(13, 4.5))
    arms = sorted(d.h0)
    for i, m in enumerate(MS):
        a1.semilogx(
            arms,
            [d.h0[a][i][1] for a in arms],
            "o-",
            lw=1.4,
            base=2,
            label=f"M = {m}",
        )
    a1.axhline(
        ANALYTIC_SD,
        color="0.3",
        ls="--",
        lw=1.2,
        label=f"derived {ANALYTIC_SD:.4f}",
    )
    a1.set_xticks(arms)
    a1.set_xticklabels([str(a) for a in arms])
    a1.set_xlabel("arm length (samples)")
    a1.set_ylabel("H0 standard deviation of the lock EMA")
    a1.set_title(
        "One threshold is one Pfa only at a 1-sample arm "
        f"({R.number('h0_variance_exact_look_not')})"
    )
    a1.grid(True, which="both", alpha=0.3)
    a1.legend(fontsize=8)
    ups = (8, 16, 32, 64)
    for m, arm, vals in d.verify:
        a2.plot(ups, vals, "o-", lw=1.4, label=f"M = {m}, arm = {arm}")
    a2.set_xscale("log", base=2)
    a2.set_xticks(ups)
    a2.set_xticklabels([str(u) for u in ups])
    a2.set_xlabel("verify count n_up")
    a2.set_ylabel("false declares in 60 noise-only trials")
    a2.set_title("Why the shipped count is 64 and not 8")
    a2.grid(True, which="both", alpha=0.3)
    a2.legend(fontsize=8)
    fig.tight_layout()
    fig.savefig(HERE / "lock_h0.png", dpi=110)
    plt.close(fig)


def build(write: bool = True) -> Report:
    """Measure, review and assert; emit the report only when asked.

    ``write=False`` is the pytest path: every measurement still runs, so
    every limit is genuinely exercised, but nothing is written into the
    repo. See ``doppler/tests/_validation_common.py``.
    """
    global R
    R = Report(write=write)
    if write:
        DATA.mkdir(parents=True, exist_ok=True)
    section_summary()
    d = characterise()
    review(d)
    limits(d)
    executive(d)
    if write:
        plots(d)
    R.summary(
        "\n- Raw sweeps: `data/esno.csv`, `data/capture_map.csv`, "
        "`data/pullin_edge.csv`, `data/pullin_time.csv`, `data/seeding.csv`, "
        "`data/arm_cost.csv`, `data/lock_h0.csv`, `data/verify_count.csv` — "
        "so any number above can be re-derived rather than taken on the "
        "report's word."
    )
    R.emit(HERE / "results.md")
    return R


if __name__ == "__main__":
    sys.exit(cli(build, HERE))
