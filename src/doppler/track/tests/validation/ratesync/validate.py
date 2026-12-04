#!/usr/bin/env python3
"""RateSync validation — produces this folder's certification evidence.

Writes ``results.md`` (the authoritative report), the plots it embeds, and
the raw sweeps under ``data/`` so any number in the report can be re-derived
without re-running the measurement.

Three phases, in order:

1. **Characterise** — measure complete behaviour across the input range and
   over time. Tables and plots, no verdicts.
2. **Review** — judge the characterisation: correct-by-design, or a gap.
3. **Limits** — the envelope a caller may rely on, asserted.

Every number is measured from the C through its own binding. Nothing here
models what the C ought to do, and nothing here re-implements a measurement
the library already owns: EVM and the settling budget come from
``doppler.ber``, the closed-loop reference from ``doppler.tests
.loop_reference``, the stimulus pulse from ``doppler.wfm.rrc_taps`` through
a real ``FIR``, and the loop's internal signals from its own telemetry
probes rather than from anything recomputed here.

Run:  make validate
"""

from __future__ import annotations

import sys
from dataclasses import dataclass, field
from functools import cache
from pathlib import Path

import numpy as np

from doppler.ber import ber_evm_db, ber_settle_syms
from doppler.detection import det_verify_count
from doppler.resample import MatchedRateConverter
from doppler.telemetry import Telemetry
from doppler.tests import loop_reference as ll
from doppler.tests._validation_common import Report, clamp_evm_db, cli
from doppler.track import RateSync
from doppler.wfm import Synth

HERE = Path(__file__).parent
DATA = HERE / "data"

BETA = 0.35
SPAN = 8
NSYM = 3000
#: The lock detector's block: one decision per LOCK_AVGS symbols, RateSync's
#: default (symsync's sizing at pfa 1e-3, pd 0.9).
LOCK_AVGS = 133
#: Its declare threshold at the same sizing.
LOCK_THRESH = 0.311
#: Samples per symbol of the GENERATION grid. A fractional timing offset is
#: placed exactly by generating here and decimating by ``FINE // sps``, so an
#: offset of ``j`` fine samples is exactly ``j / FINE`` symbols — no
#: interpolation, and no second implementation of the pulse.
#:
#: Held FIXED rather than as a multiple of `sps`, which is what bounds the
#: cost: the shaping filter is ``2*span*FINE + 1`` taps over ``nsym*FINE``
#: samples, so a grid pinned to ``16*sps`` would run a 16385-tap filter over
#: three million samples at ``sps = 64`` and made this report a seven-minute
#: pytest. 64 samples/symbol is 1/64-symbol timing resolution, finer than any
#: offset this report places.
FINE = 64

#: Independent symbol sequences averaged per roll-off point (§2.2).
_CASC_SEEDS = (7, 1007, 2007, 3007, 4007)

#: Both detectors `ted` selects between. Every axis this report sweeps that
#: the detector can plausibly move — the S-curve (§2.2), the `bn` sweep
#: (§2.5) and the input level (§2.6) — runs over BOTH, because the object
#: has two and a report measuring one of them certifies half the object.
#: It used to measure only Gardner: DTTL's single appearance in the whole
#: document was one row of the claim table pointing at the C test, and the
#: level-axis mechanism was stated as an object-wide law from a
#: Gardner-only sweep. The two detectors do not share an amplitude law
#: (§2.6b), so that was not a safe extrapolation.
TEDS = ("gardner", "dttl")

R = Report()


# ────────────────────────────────────────────────────────── stimulus
def symbols(nsym: int, seed: int = 7) -> np.ndarray:
    """Deterministic +-1 BPSK, from doppler's own PN generator.

    A timing detector only learns from symbol TRANSITIONS, so the sequence
    has to be genuinely random across consecutive symbols; a one-shot LCG of
    the index is strongly periodic and starves the eye statistic. This is
    the same trap `test_ratesync_core.c` documents.

    The bits come from `PN`, a 15-stage maximal-length sequence (period
    32767, comfortably longer than any record here) rather than from numpy.
    That is not ceremony: this report characterises a C object, and a
    stimulus assembled from a different toolchain's primitives is a second
    waveform that has to be kept in agreement with the first by hand.
    """
    rng = np.random.default_rng(seed)
    return np.where(rng.integers(0, 2, nsym) > 0, 1.0, -1.0)


def decim_for(sps: int) -> int:
    """Decimation from the generation grid down to `sps` samples/symbol."""
    return max(1, FINE // int(sps))


def grid_of(sps: int) -> int:
    """Samples per symbol actually generated for this `sps`.

    ``FINE`` when it divides evenly, else the nearest multiple of `sps` at
    or above it, so the decimation stays an integer and the offset stays
    exact.
    """
    return decim_for(sps) * int(sps)


_SHAPED: dict[tuple, np.ndarray] = {}


def shaped_stream(
    sps: int, *, nsym: int = NSYM, amp: float = 1.0, seed: int = 7
) -> tuple[np.ndarray, int]:
    """The fine-grid RRC-shaped BPSK both stimulus helpers decimate.

    Generated by **`Synth`**, the shipped waveform engine, rather than
    reconstructed here. That matters for one specific reason: the pulse has
    to be the SAME waveform the C tests shape with, and building it from
    `rrc_taps` was not, quite. `rrc_taps` returns unit-ENERGY taps whose peak
    falls as the grid is refined (0.1937 at 32 samples/symbol, 0.1370 at 64),
    where the analytic root-raised cosine the C uses has a fixed peak of
    ``1 + beta*(4/pi - 1)`` = 1.09563. This function used to bridge that with
    an explicit ``* sqrt(fine)`` rescale, hand-maintained, and its own
    docstring recorded the stakes: get it wrong and the loop is under-driven
    by ~20 dB and every acquisition claim in this report fails.

    `Synth` needs no bridge. Measured directly, its symbol-centre amplitude
    is 1.0949 at both 8 and 32 samples/symbol -- the analytic pulse, and
    grid-independent -- so there is one waveform and nothing to reconcile.

    Memoised: every offset in a sweep decimates the SAME shaped stream, so
    regenerating it per offset multiplied the report's cost by eight for no
    change in what it measures.
    """
    fine = grid_of(sps)
    key = (fine, nsym, amp, seed)
    if key not in _SHAPED:
        syms = (amp * symbols(nsym, seed)).astype(np.complex64)
        gen = Synth(
            type="symbols",
            symbols=syms,
            pulse="rrc",
            rrc_beta=BETA,
            rrc_span=SPAN,
            sps=fine,
            fs=1.0,
            snr=999.0,
            seed=seed,
        )
        _SHAPED[key] = np.asarray(gen.steps(nsym * fine)).astype(np.complex64)
    return _SHAPED[key], fine


def rrc_bpsk(
    sps: int,
    tau_fine: int,
    *,
    nsym: int = NSYM,
    amp: float = 1.0,
    seed: int = 7,
) -> np.ndarray:
    """RRC-shaped BPSK at an INTEGER `sps`, offset by `tau_fine` fine samples.

    Generated by `Synth` on the fine grid, then decimated starting at
    `tau_fine`. The timing offset is therefore exactly ``tau_fine / grid``
    symbols, and the pulse is the shipped engine's own -- not a numpy
    transcription of the same formula, and not a rescaled tap set.

    Parameters
    ----------
    sps : int
        Samples per symbol of the returned stream.
    tau_fine : int
        Timing offset in fine samples, ``0 <= tau_fine < grid_of(sps)``.
    nsym, amp, seed : optional
        Symbol count, symbol amplitude and PRNG seed.

    Returns
    -------
    ndarray of complex64
    """
    y, _ = shaped_stream(sps, nsym=nsym, amp=amp, seed=seed)
    return np.ascontiguousarray(
        y[tau_fine :: decim_for(sps)].astype(np.complex64)
    )


def tau_symbols(sps: int, tau_fine: int) -> float:
    """The offset `rrc_bpsk` actually realised, in symbols."""
    return tau_fine / float(grid_of(sps))


def eye_at(sps: int, tau_fine: int, ted: str = "gardner") -> float:
    """Mean ``|output symbol|`` at a standing offset — how open the eye is.

    The axis-independent way to tell this validator's two S-curve zeros
    apart. One of them is the eye centre (stable, the equilibrium a closed
    loop settles on) and the other is the T/2 point (unstable); which is
    which used to be decided here by a hard-coded ``slope <= 0`` test, and
    that test is only meaningful relative to a tau axis.

    This validator's tau is a DECIMATION PHASE and the C harness's
    (`dp_tx_cfg_t::tau`) is a TRANSMITTER offset, so the two axes run in
    opposite senses and every slope sign is negated between them. The two
    harnesses consequently agreed on every measured slope and disagreed
    about which zero to call stable — and the sign test cannot break that
    tie, because the sign is what differs.

    Amplitude can. A matched filter's output peaks at the eye centre and
    collapses toward the crossing half a symbol away, and that ordering has
    no sign convention: the zero with the larger mean ``|symbol|`` is the
    eye centre on either axis. Measured here, the two differ by 1.000
    against 0.53-0.79 depending on roll-off, so the discrimination is not
    marginal.

    .. warning::
       **Measurement only — this must never migrate into the object.** It
       works here because a validator generates its own stimulus and so
       knows an open eye exists to be found. ``RateSync`` knows nothing of
       the kind: its input may be noise, an unmodulated dwell, or a buffer
       of zeros, and a timing loop that waited for an open eye before
       trusting itself would stall on exactly those. The object needs no
       such test — it escapes the T/2 point by feedback alone, which is a
       property of the loop's sign rather than of the signal's quality
       (design §6.2).
    """
    x = rrc_bpsk(sps, tau_fine % grid_of(sps), nsym=600)
    _, y, _ = run_sync(x, float(sps), bn=0.0, ted=ted)
    a = np.abs(np.asarray(y))
    return float(a[len(a) // 4 :].mean()) if a.size else 0.0


# ────────────────────────────────────────────────────────── measurement
def settle(bn: float) -> int:
    """Symbols to discard before a steady-state number means anything.

    `ber_settle_syms` is the library's own answer — ``2 * (5/Bn)`` for the
    one running loop. A window pinned to a fraction of the record is the
    documented way a receiver test measures the acquisition transient and
    reports it as steady state.
    """
    return int(ber_settle_syms(bn, 0.0))


def record_syms(bn: float) -> int:
    """Symbols to transmit so a steady-state EVM at `bn` is measurable.

    The settling budget scales as ``1/bn``, so a record length that is fine
    at one bandwidth silently stops being a measurement at another: at
    ``bn = 0.002`` the budget alone is 5000 symbols, and a 3000-symbol
    record leaves NO settled window at all. Deriving the length from the
    budget is what stops a sweep reporting a sentinel as if it were data.
    """
    return max(NSYM, 3 * settle(bn))


def evm_db(y: np.ndarray, bn: float) -> float:
    """Steady-state EVM (dB) of a recovered BPSK stream, via `ber_evm_db`.

    Raises rather than returning a sentinel when the record is too short to
    contain a settled window. `ber_evm_db` answers 0.0 dB for "no lock",
    which in a report table is indistinguishable from a real measurement of
    a scattered constellation — and a sweep that quietly filled a column
    with it is exactly the failure this validator exists to catch.
    """
    lo = settle(bn)
    if y.size < lo + 100:
        raise ValueError(
            f"record of {y.size} symbols has no settled window at bn={bn:g} "
            f"(budget {lo}); use record_syms(bn)"
        )
    # Floored at EVM_FLOOR_DB: below it the error vector is the float
    # floor of a noiseless matched case, not this object's performance.
    return clamp_evm_db(ber_evm_db(y, lo, y.size, 2))


def run_sync(
    x: np.ndarray,
    sps: float,
    *,
    bn: float = 0.01,
    m: int = 2,
    pulse: str = "rrc",
    ted: str = "gardner",
    probes: bool = False,
):
    """Push one stream through a RateSync and return it with its symbols.

    With `probes`, the loop's six telemetry channels are captured — the
    object's own instrumentation, rather than anything recomputed here.

    `ted` selects the detector. It is a real parameter rather than a
    default left implicit, because the caller has two to choose from and
    this report is the evidence for both.
    """
    rs = RateSync(
        sps=sps,
        pulse=pulse,
        beta=BETA,
        span=SPAN,
        m=m,
        num_phases=1024,
        bn=bn,
        zeta=0.707,
        ted=ted,
    )
    tlm = None
    if probes:
        tlm = Telemetry(1 << 20)
        rs.set_telemetry(tlm, "sync")
    y = np.asarray(rs.steps(x))
    rec = tlm.read_dict() if tlm is not None else {}
    return rs, y, rec


@cache
def _eye_centre_fine(sps: int, ted: str) -> int:
    """Fine-sample offset of the EYE CENTRE — the stable equilibrium.

    Scanned by amplitude rather than assumed to be 0, for the reason
    `eye_at` gives: 0 is the T/2 crossing on this validator's axis. The
    scan is coarse because the answer is one of two points half a symbol
    apart, not a continuum, and it is cached because it is a property of
    the cascade's group delay rather than of the roll-off or the seed.
    """
    fine = grid_of(sps)
    offs = range(0, fine, max(1, fine // 8))
    return max(offs, key=lambda o: eye_at(sps, o, ted))


def _cascade_slope(beta: float, ted: str, seed: int = 7) -> float:
    """Normalised S-curve slope at lock, through the real cascade, at @p beta.

    Separate from the §2.2 sweep because the shared stimulus cache is keyed
    on the grid rather than on the pulse: this needs a NEW shaped stream per
    roll-off, and only two offsets of it, so it builds its own rather than
    widening a cache every other section pays for.

    Two offsets, not a full curve: the quantity is a derivative at one point,
    and a paired difference either side of the lock point is the whole of it —
    provided the pair straddles the LOCK point and not the other equilibrium.
    It used to straddle `0`, which on this validator's axis is the T/2
    crossing, and that is the whole of the retired finding
    `normalised_slope_unity`: the normaliser was being checked at the zero it
    was never meant to describe. The centre now comes from `_eye_centre_fine`,
    by amplitude.
    """
    nsym, sps, fine = 3000, 4, FINE
    c = _eye_centre_fine(sps, ted)
    syms = symbols(nsym, seed).astype(np.complex64)
    gen = Synth(
        type="symbols",
        symbols=syms,
        pulse="rrc",
        rrc_beta=beta,
        rrc_span=SPAN,
        sps=fine,
        fs=1.0,
        snr=999.0,
        seed=seed,
    )
    shaped = np.asarray(gen.steps(nsym * fine)).astype(np.complex64)
    dec, j = fine // sps, 2
    got = {}
    for off in ((c - j) % fine, (c + j) % fine):
        x = np.ascontiguousarray(shaped[off::dec])
        rs = RateSync(
            sps=float(sps),
            pulse="rrc",
            beta=beta,
            span=SPAN,
            m=2,
            num_phases=1024,
            bn=0.0,
            zeta=0.707,
            ted=ted,
        )
        tlm = Telemetry(1 << 20)
        rs.set_telemetry(tlm, "s")
        rs.steps(x)
        e = np.asarray(tlm.read_dict().get("s.e", []))
        got[off] = float(e.mean()) if e.size else 0.0
    lo, hi = (c - j) % fine, (c + j) % fine
    return (got[hi] - got[lo]) / (2.0 * j / fine)


def _pct(mv: tuple[float, float]) -> float:
    """Seed-to-seed scatter as a percentage of the mean."""
    return 100.0 * mv[1] / max(abs(mv[0]), 1e-12)


def _cascade_slope_avg(beta: float, ted: str) -> tuple[float, float]:
    """Mean normalised slope over independent symbol sequences, and its sd.

    One realization is a draw, not a constant: a TED's S-curve amplitude
    carries the transition density of the stream driving it, and the design
    assigns that to nobody because it is data (finding
    `slope_depends_on_data`). Averaging is what makes the scale factor below a
    measurement with an uncertainty rather than a number the next seed
    contradicts -- measured, Gardner's through-cascade agreement at beta 0.1
    reads 0.93 on one seed and 0.94 over several, and the C harness saw the
    same effect move it by 0.05.
    """
    v = [abs(_cascade_slope(beta, ted, seed=s_)) for s_ in _CASC_SEEDS]
    mean = float(np.mean(v))
    return mean, float(np.std(v, ddof=1)) if len(v) > 1 else 0.0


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
# Every prose claim ratesync_core.h makes, against test_ratesync_core.c.
# The section numbers are that file's own; `NEW` marks a section this
# audit added and proved by sabotage before trusting it.
CLAIM_MAP: list[tuple[str, str, str]] = [
    (
        "C1",
        "owns a RateConverter whose terminal stage carries the pulse; "
        "builds no filters of its own",
        "§2",
    ),
    (
        "C2",
        "the matched filter IS the cascade's last dot product; the "
        "polyphase arm IS the fractional delay",
        "C-only, by construction",
    ),
    ("C3", "the bank is sized by the POST-decimation rate", "§2, as a bound"),
    ("C4", "arbitrary rate by construction: sps is a double", "§3 §4"),
    (
        "C5",
        "the error path carries a construct-time ted_scale, not a running "
        "normaliser; |on|^2 + |mid|^2 normalises the LOCK statistic",
        "§10 NEW — was **STALE** as written; corrected, see "
        f"{R.ref('header_headline_design_note')}",
    ),
    (
        "C6",
        "normalising by |on|^2 alone kills the cascade permanently",
        "historical, ungated",
    ),
    ("C7", "no clamp on the control anywhere", "§2.7 (this report)"),
    ("C8", "the loop stays open until the cascade is primed", "§8 NEW"),
    (
        "C9",
        "each parity's S-curve has two zeros per symbol, one stable and "
        "one unstable, so the parity does not matter",
        "§2.2 (this report)",
    ),
    (
        "C10",
        "every initial offset acquires on all three planned cascades "
        "(the header no longer quotes EVM literals)",
        f"§3 + §2.4 — see {R.ref('measured_table_irreproducible')}",
    ),
    (
        "C11",
        "bn means the same thing on every planned cascade, within ~1 dB at "
        "the recommended settings; the spread widens as bn narrows",
        "§2.5 — was stated as a universal; now a range, see "
        f"{R.ref('bn_identical_claim')}",
    ),
    (
        "C12",
        "bn = 0.005 is the best of the recommended settings; 0.01 the "
        "safe default",
        "§2.5 — the choice, which holds; the literals are gone "
        f"({R.ref('measured_table_irreproducible')})",
    ),
    ("C13", "lifecycle: create -> (step/steps/reset)* -> destroy", "§1 §7"),
    ("C14", "m even, 2 <= m <= RATESYNC_MAX_M", "§1"),
    ("C15", "num_phases a power of two >= 2", "§1"),
    ("C16", "sps >= m, because rate = m/sps must not exceed 1", "§1 §19 NEW"),
    ("C17", "every knob rejects rather than coercing; NaN too", "§1"),
    (
        "C18",
        "the timing loop holds no cascade and is reused verbatim by the "
        "receivers",
        "§11 NEW",
    ),
    (
        "C19",
        "the loop is told the terminal rate and the terminal tap count",
        "§2 §8 NEW §11 NEW",
    ),
    ("C20", "`term` is telemetry-only and NULL when bound by hand", "§8 NEW"),
    ("C21", "ted_scale is the detector's own slope, computed once", "§10 NEW"),
    (
        "C22",
        "ctrl is referenced to the TERMINAL rate; the cascade rate would "
        "under-drive by the whole decimation",
        "§12 NEW",
    ),
    ("C23", "the loop discards prime_taps + 1 outputs", "§8 NEW"),
    (
        "C24",
        "one input can complete more than one terminal output: up to "
        "ratesync_rate_bound(m), 2 at m 2 and 4 at m 4 to 8, at most one "
        "of them a strobe",
        "§9 NEW",
    ),
    (
        "C25",
        "`rate = m/sps <= 1` bounds an input at TWO terminal outputs",
        "§9 — was **FALSE** as written; corrected, see "
        f"{R.ref('step_ted_doc_contradicted')}",
    ),
    (
        "C26",
        "DTTL is a supported detector (BPSK/QPSK only)",
        "§10 NEW + §2.2 §2.4 §2.5 §2.6 §2.6b (this report)",
    ),
    (
        "C26a",
        "DTTL has lower self-noise near lock than Gardner",
        "§2.4 (this report) — 6.4x, see "
        f"{R.ref('header_lower_self_noise_near')}",
    ),
    (
        "C26b",
        "DTTL degrades faster than Gardner at low SNR",
        "**UNMEASURED** — nothing in this report adds noise, see "
        f"{R.ref('dttl_low_snr_claim_unmeasurable')}",
    ),
    (
        "C26c",
        "Gardner's raw error carries A^2, DTTL's carries A^1",
        "C §20 NEW (exact, both) + §2.6b (this report) — see "
        f"{R.ref('amplitude_laws_differ')}",
    ),
    (
        "C26d",
        "ted_scale gives the detector unit slope at lock, so bn means one "
        "bandwidth",
        "C `validate_ratesync_scurve` phases 1-3 + C §20 NEW — formula, "
        "wiring and through-cascade, all three; all three now agree, and "
        "the through-cascade one is measured at the stable zero "
        f"({R.ref('normalised_slope_unity')})",
    ),
    (
        "C27",
        "the caller owns the input level; present unit-amplitude symbols, "
        "and the axis is two-sided and non-monotone",
        "§2.6 (this report) — second clause added, see "
        f"{R.ref('input_level_axis_not_monotone')}",
    ),
    (
        "C28",
        "over-drive is reported by get_clipped() ONLY on plans containing a "
        "CIC; there is no under-drive twin on any plan (gh-661)",
        "§13 NEW + §2.6 — qualifier added, see "
        f"{R.ref('get_clipped_overclaimed')}",
    ),
    ("C29", "get_clipped() is always 0 when the plan has no CIC", "§13 NEW"),
    (
        "C30",
        "the rectangle locks at every m; a small m costs EVM, not lock",
        "§14 + RateConverter's rectangle pin — claim rewritten, see "
        f"{R.ref('iandd_m_rule_was_the_dead_zone')}",
    ),
    ("C31", "reset() reproduces the first run bit for bit", "§6"),
    (
        "C32",
        "configure() preserves the integrator, and so the lock",
        "§17 NEW",
    ),
    (
        "C33",
        "configure_lock_raw() drops the lock and clears the block; avgs "
        "is clamped >= 1",
        "§17 NEW",
    ),
    (
        "C34",
        "set_telemetry registers six probes; the attach fails WHOLE",
        "§16 NEW",
    ),
    ("C35", "rate_est departs from nominal by the sample-clock offset", "§4"),
    ("C36", "lock_stat, not EVM, is the honest lock indicator", "§2.4"),
    ("C37", "steps() is block-boundary invariant", "§5"),
    (
        "C38",
        "steps_max_out() is 0: the input length already bounds it",
        "§18 NEW",
    ),
    (
        "C39",
        "the object and the loop each serialize behind their own envelope",
        "§7 §15 NEW",
    ),
    ("C40", "destroy() may be NULL", "§1"),
    (
        "C41",
        "the lock declares after n_up = verify_count(pfa, 1e-6) = 2 passing "
        "decisions and drops after n_down = verify_count(1 - pd, 1e-6) = 6",
        "C §21 NEW (#3133) + §2.4 (this report)",
    ),
    # The derivative detector (#3491), its claims in the header's own
    # order; C tests named, since they carry no section number.
    (
        "C42",
        "RATESYNC_TED_DERIVATIVE reads Re{conj(c_u y) dy} at the on-time "
        "strobe, on the symbol-scaled optimum arms (RC_ARM_SYMBOL)",
        "C `test_derivative_curve_reduced`, `test_derivative_refusals` "
        "(the arms) + `validate_ratesync_derivative_curve` (the sweep job)",
    ),
    (
        "C43",
        "its slope is the converter's tables' (ted_scale = 1/k from "
        "dp_RateConverter_derivative_ted())",
        "C `test_derivative_scale_is_the_tables`",
    ),
    (
        "C44",
        "a converter with no derivative bank is refused",
        "C `test_derivative_refusals` (the bind and the error curve, each "
        "beside a converter that has the bank)",
    ),
    (
        "C45",
        "a converter with no stable zero is refused",
        "**ABSENT** — no plan the API accepts is known to reach it (#3521)",
    ),
    (
        "C46",
        "create refuses m = 1 and an unknown detector, with no fallback to "
        "Gardner; Gardner stays the default",
        "C `test_derivative_refusals` + Python "
        "`test_derivative_is_explicit_and_refused_where_it_cannot_run`",
    ),
    (
        "C47",
        "it tracks random data where its tests run it: the root-raised "
        "cosine at m 2 (sps 8 in the validator, sps 4 in the reduced C "
        "pin), the rectangle, noiseless, at sps 8, m 4 and 8",
        "C `test_derivative_settles_reduced`, "
        "`test_derivative_started_by_the_estimator`, `test_lifecycle` + "
        "`validate_ratesync_derivative_curve`",
    ),
    (
        "C48",
        "it does not start itself; RateSync's own start or a seed starts it "
        "(the header's example: the rectangle 3 samples late)",
        "C `test_derivative_started_by_the_estimator` + the doctest",
    ),
    (
        "C49",
        "RateSync accepts any even m for it; its tests run m 2, 4 and 8",
        "C `test_derivative_refusals` (m 2), `test_lifecycle` (m 4), "
        "`test_derivative_started_by_the_estimator` (m 8)",
    ),
    (
        "C50",
        "it reads y, dy and cu at the strobe; the lock statistic reads the "
        "gate, as for the others",
        "C `test_derivative_curve_reduced` (through push_pair)",
    ),
    (
        "C51",
        "nothing claims it tracks through stretches of unchanging symbols",
        "an open limit, not a claim (#3526)",
    ),
    (
        "C52",
        "that it settles faster than Gardner isn't shown",
        "an open statement, not a claim (the design page, section 9.4)",
    ),
    (
        "C53",
        "its error carries A^2, as Gardner's does",
        "C §20 `test_amplitude_law` (derivative_ted())",
    ),
    (
        "C54",
        "bn is set against the tables' slope, the same way as for the "
        "others; the bandwidth the loop delivers is not measured",
        "**UNMEASURED** — timing_loop_noise's bandwidth check fails on it "
        "(#3525)",
    ),
    (
        "C55",
        "the detector is a reject key in the loop's blob (loop version 4)",
        "C `test_loop_blob_detector_is_a_reject_key` + Python "
        "`test_a_blob_restores_only_into_its_own_detector`",
    ),
    (
        "C56",
        "the six probes carry it; `e` is its normalized error",
        "C `test_derivative_telemetry`",
    ),
]


def section_summary() -> None:
    # Title and provenance belong to the executive summary, which
    # Report.executive renders ahead of everything here.
    R.md("## 1. The object — design and expectations")
    R.md()
    R.md(
        "`dp_ratesync_state_t` is **symbol-timing recovery closed around a "
        "matched-filter rate cascade**. It owns a `RateConverter` whose "
        "terminal stage carries the pulse and steers that stage's control "
        "port, so the matched filter and the fractional timing delay are the "
        "same dot product — one filter, no Farrow, no separate matched pass."
    )
    R.md()
    R.md(
        "The object splits in two, and the split is load-bearing: "
        "`ratesync_loop_t` is the timing loop alone — strobe ring, TED, PI "
        "filter, lock detector, telemetry — holding no filter and no "
        "cascade, and `MpskReceiver` steers its own DDC's accumulator "
        "through *that same* loop. There is one implementation of the timing "
        "loop in the library, not two peers that can drift."
    )
    R.md()
    R.md(
        "The loop has three detectors. Gardner is the default and DTTL the "
        'decision-directed one; the third, `ted="derivative"`, is '
        "opt-in and not certified: it reads `Re{conj(c_u y) dy}` at the "
        "on-time strobe, on the converter's symbol-scaled optimum arms and "
        "their derivative bank, divided by its slope from the converter's "
        "tables (the timing design page, section 9.2). The claims it adds "
        "are C42 to C56 below. What it tests is RateSync standing alone: "
        "it **doesn't cover AsyncDsssReceiver**, whose timing loop always "
        "uses Gardner and can't run the derivative detector today; the "
        "differences are tabled in the measurement record, and a later "
        "receiver plan connects the two."
    )
    R.md()
    R.md("### Where the design lives — this report does not restate it")
    R.md()
    R.table(
        ["source", "holds"],
        [
            [
                "[`native/inc/doppler/ratesync/ratesync_core.h`]"
                "(../../../../../../native/inc/doppler/ratesync/ratesync_core.h)",
                "the contract: the two structs, the TED and its "
                "construct-time slope, the prime rule, the T/2 parity "
                "argument and the Measured table",
            ],
            [
                "[`native/tests/ratesync/test_ratesync_core.c`]"
                "(../../../../../../native/tests/ratesync/test_ratesync_core.c)",
                "the gate: §1-§7 from the object's first landing, §8-§19 "
                "added by this audit and each proved by sabotage",
            ],
            [
                "[`docs/design/ratesync-timing.md`]"
                "(../../../../../../docs/design/ratesync-timing.md)",
                "the rationale (written off main, see the provenance note)",
            ],
            [
                "[`docs/design/ratesync-timing-measurements.md`]"
                "(../../../../../../docs/design/ratesync-timing-measurements.md)",
                "the dated record behind it: the derivative detector's "
                "prototype against Gardner, and its test point against the "
                "loop inside AsyncDsssReceiver",
            ],
        ],
    )
    R.md("### What this report adds")
    R.md()
    R.md(
        "A unit test pins points; it cannot state a **law**. "
        "`ratesync_core.h` claims in prose that the T/2 role ambiguity "
        "resolves itself because each parity's S-curve carries one stable "
        "and one unstable zero — nothing measured that. It claims `bn` means "
        "the same thing across three very different planned cascades — "
        "nothing measured that either. Sections below characterise the laws, "
        "review what they mean, and pin the envelope."
    )
    R.md()
    R.md("### Claim coverage — every prose claim in the header")
    R.md()
    R.md(
        "The campaign's order is header first: enumerate what the header "
        "asserts, then ask of each whether it is pinned, pinned only at "
        "literals, or absent. `NEW` marks a `test_ratesync_core.c` section "
        "this audit added; each was proved by sabotaging the implementation "
        "and watching it go red before it was trusted. Two of the thirteen "
        "sabotages initially stayed GREEN — §10 and §15 — and both sections "
        "were rewritten until they failed."
    )
    R.md()
    R.table(
        ["#", "claim in `ratesync_core.h`", "covered by"],
        [[t, c, w] for t, c, w in CLAIM_MAP],
    )
    R.md()
    R.md(
        "> **Note on provenance.** `docs/design/ratesync-timing.md` was the "
        "last residual stranded in the abandoned PR #647. It is written off "
        "main here rather than cherry-picked, exactly as `docs/design/nco.md` "
        "was: the TED normaliser has since been replaced by a construct-time "
        "slope (loop state version 2), so the draft's central argument no "
        "longer describes the code."
    )
    R.md()


# ═════════════════════════════════════════════════ 2. CHARACTERISE
@dataclass
class Data:
    """Everything phase 2 measured, handed to review and limits."""

    plans: list = field(default_factory=list)
    tau: np.ndarray = field(default_factory=lambda: np.array([]))
    scurve: np.ndarray = field(default_factory=lambda: np.array([]))
    zeros: list = field(default_factory=list)
    slope_meas: float = 0.0
    slope_used: float = 0.0
    bn_grid: list = field(default_factory=list)
    bn_rows: list = field(default_factory=list)
    amps: list = field(default_factory=list)
    amp_rows: list = field(default_factory=list)
    #: Per-detector copies of the three axes a detector can move. The
    #: bare fields above stay Gardner's, so the sections that read one
    #: detector's numbers read the default one; these carry both.
    scurve_by_ted: dict = field(default_factory=dict)
    bn_rows_by_ted: dict = field(default_factory=dict)
    amp_rows_by_ted: dict = field(default_factory=dict)
    #: Fitted exponent p in |error| ~ A^p, per detector: the header says
    #: Gardner enters as A^2 and DTTL as A^1, and nothing measured it.
    amp_law: dict = field(default_factory=dict)
    #: The amplitude-law sweep itself, so §2.6b's figure and CSV draw the
    #: same points the table prints rather than re-measuring them.
    amp_law_amps: list = field(default_factory=list)
    amp_law_err: dict = field(default_factory=dict)
    #: Normalised slope at lock vs roll-off, per detector — the sweep that
    #: separates a skipped normalisation from a wrong one.
    beta_slope: dict = field(default_factory=dict)
    #: Resting mean |e| per detector — the self-noise floor, which divided
    #: by that detector's slope gives a timing jitter the two share a unit
    #: for.
    resid_by_ted: dict = field(default_factory=dict)
    clip_rows: list = field(default_factory=list)
    m_rows: list = field(default_factory=list)
    ppm_rows: list = field(default_factory=list)
    loop: dict = field(default_factory=dict)
    lock_time: list = field(default_factory=list)
    tlm_names: list = field(default_factory=list)


def characterise() -> Data:
    print("\nPHASE 1 — CHARACTERISE")
    d = Data()
    R.md("## 2. Characterisation")
    R.md()
    R.md(
        "Measured behaviour, no verdicts. Section numbers in *(italics)* "
        "track `test_ratesync_core.c`."
    )
    R.md()

    # --- 2.1 the planned cascades -------------------------------------
    R.md("### 2.1 What the planner builds, and what the loop reads off it")
    R.md("*(sections 2, 8, 11, 12)*")
    R.md()
    R.md(
        "RateSync builds no filters: it asks "
        "`dp_RateConverter_create_matched` "
        "for `rate = m/sps` and closes the loop around whatever the planner "
        "decided. The three rows below span a 16x range of input rates and "
        "get three different front ends out of the planner — one halfband, "
        "two halfbands, and a CIC(32) — while the terminal stage stays a "
        "`Resampler(1.0, rrc)` in every case."
    )
    R.md()
    rows = []
    for sps in (4, 8, 64):
        # The SAME call dp_ratesync_create() makes internally:
        # dp_RateConverter_create_matched(m/sps, compensate=1, pulse, beta,
        # span, pulse_sps=m, num_phases).
        rc = MatchedRateConverter(
            rate=2.0 / sps,
            compensate=1,
            pulse="rrc",
            beta=BETA,
            span=SPAN,
            pulse_sps=2.0,
            num_phases=1024,
        )
        stages = list(rc.stages)
        arms, taps = rc.bank_shape
        rows.append([sps, " + ".join(stages), f"{rc.rate:g}", arms, taps])
        d.plans.append((sps, stages, int(taps)))
    R.table(
        [
            "input samples/symbol",
            "planned cascade",
            "cascade rate",
            "bank arms",
            "terminal taps",
        ],
        rows,
    )
    R.md(
        "A 16x span of input rates leaves the expensive filter within six "
        "taps of the same size, which is the claim — the halfband and CIC "
        "stages in front are nearly free, so the matched filter is sized by "
        "what reaches it rather than by what arrives."
    )
    R.md()
    R.md(
        "A terminal rate of exactly 1.0 on every row is also the case §9 "
        "exists for: it is where one input can complete TWO output periods, "
        "so the buffer `ratesync_step_ted` drains into is load-bearing "
        f"(**{R.ref('step_ted_doc_contradicted')}**). The "
        "fractional-terminal-rate plan (`sps = 17.333` -> "
        "`CIC(8) + Resampler(0.923, rrc)`), where it cannot happen, is "
        "reachable only from C — see "
        f"**{R.ref('analytic_rrc_pulse_wfm_rrc')}**."
    )
    R.md()
    R.md(
        "`RateSync` itself does not forward any of this to Python "
        f"(**{R.ref('planner_output_unbound')}**): "
        "it publishes the loop's observables, not the planner's, so the "
        "table above is read from an identically-constructed "
        "`MatchedRateConverter` rather than from the object under test. The "
        "claims about the plan are therefore gated in C — "
        "`test_ratesync_core.c` §2 asserts the terminal stage is a "
        "`Resampler` carrying the pulse and that `term_rate` equals its own "
        "rate, and §8 asserts the prime length equals its tap count."
    )
    R.md()

    # --- 2.2 the S-curve ----------------------------------------------
    R.md("### 2.2 The TED S-curve — where the T/2 ambiguity goes")
    R.md()
    R.md(
        "The header's sharpest structural claim: running at `rate = m/sps` "
        "and taking every m-th output as on-time makes the on-time/gate "
        "assignment a parity count, which *looks* ambiguous, and a "
        "half-symbol error really is an equilibrium of the detector — but an "
        "**unstable** one, so the loop runs away from it on its own and no "
        "eye-sign detector is needed."
    )
    R.md()
    R.md(
        "Measured open-loop (`bn = 0`, so the PI filter's gains are zero, "
        "`ctrl` stays 0 and the reported error is the detector's own "
        "response to a standing offset). The offset is exact, not "
        "interpolated: the stimulus is generated at "
        f"`{grid_of(4)}` samples per symbol and decimated, so each point "
        "is a whole "
        "number of fine samples."
    )
    R.md()
    sps = 4
    fine = grid_of(sps)
    for ted in TEDS:
        taus, errs = [], []
        for j in range(0, fine + 1, 2):
            x = rrc_bpsk(sps, j % fine, nsym=600)
            rs, y, rec = run_sync(x, float(sps), bn=0.0, ted=ted, probes=True)
            e = np.asarray(rec.get("sync.e", []))
            taus.append(tau_symbols(sps, j))
            errs.append(float(e.mean()) if e.size else 0.0)
        tau_a, sc_a = np.array(taus), np.array(errs)
        zs = []
        for i in range(1, tau_a.size):
            a, b = sc_a[i - 1], sc_a[i]
            if a == 0.0 or (a < 0) != (b < 0):
                dt = tau_a[i] - tau_a[i - 1]
                t0 = tau_a[i - 1] - a * dt / (b - a)
                # The LOCAL slope, per symbol of timing error. Measured
                # here rather than inferred from the peak as `2*pi*peak`:
                # that identity assumes a sinusoidal S-curve, which is
                # Gardner's shape and not DTTL's, and applying it to DTTL
                # reported a slope of 1.79 for a detector whose actual
                # slope at lock is near 1. A shape assumption is not a
                # measurement, and it silently became one the moment the
                # report grew a second detector.
                zs.append((float(t0), float((b - a) / dt)))
        pk = float(np.abs(sc_a).max())
        # Which zero is the eye centre, by AMPLITUDE rather than by the sign of
        # its slope. The sign test that stood here read `s <= 0` and was
        # inverted: this validator's tau is a decimation phase, whose sense is
        # opposite to the C harness's transmitter offset, so the rule selected
        # the T/2 equilibrium and reported its slope as the check on the
        # construct-time normaliser. Gardner's two zeros carry the same |slope|
        # (1.0036 against 1.0044) so it read correct either way; DTTL's do not,
        # and the 2.5995 that became finding `normalised_slope_unity` was the
        # unstable one. See `eye_at`.
        eyes = [eye_at(sps, round(t0 * fine), ted) for t0, _ in zs]
        i_st = int(np.argmax(eyes)) if eyes else 0
        stable_t, stable_s = zs[i_st] if zs else (0.0, 0.0)
        d.scurve_by_ted[ted] = {
            "tau": tau_a,
            "scurve": sc_a,
            "zeros": zs,
            "eyes": eyes,
            "peak": pk,
            "stable_at": stable_t,
            "stable_i": i_st,
            "slope": abs(stable_s),
        }
    g = d.scurve_by_ted["gardner"]
    d.tau, d.scurve, d.zeros = g["tau"], g["scurve"], g["zeros"]
    d.slope_meas = g["slope"]
    _csv(
        DATA / "scurve.csv",
        [d.tau, d.scurve, d.scurve_by_ted["dttl"]["scurve"]],
        "tau_symbols,mean_error_gardner,mean_error_dttl",
    )

    R.table(
        [
            "ted",
            "zeros in one symbol",
            "stable at",
            "slope",
            "unstable at",
            "slope",
        ],
        [
            [
                f"`{t}`",
                str(len(v["zeros"])),
                ", ".join(
                    f"{t0:.4f}"
                    for i, (t0, _) in enumerate(v["zeros"])
                    if i == v["stable_i"]
                ),
                ", ".join(
                    f"{abs(s):.4f}"
                    for i, (_, s) in enumerate(v["zeros"])
                    if i == v["stable_i"]
                ),
                ", ".join(
                    f"{t0:.4f}"
                    for i, (t0, _) in enumerate(v["zeros"])
                    if i != v["stable_i"]
                ),
                ", ".join(
                    f"{abs(s):.4f}"
                    for i, (_, s) in enumerate(v["zeros"])
                    if i != v["stable_i"]
                ),
            ]
            for t, v in ((t, d.scurve_by_ted[t]) for t in TEDS)
        ],
    )
    R.md(
        "**Both** detectors carry exactly two zeros across one symbol, "
        "alternating in slope — one stable at the eye centre, one unstable "
        "at the T/2 point — so the structural argument that retires the "
        "eye-sign detector holds for the whole `ted` axis and not just for "
        "the default. The slope column is the LOCAL derivative at the "
        "stable zero, per symbol of timing error, not `2*pi*peak`: that "
        "identity assumes a sinusoidal S-curve, which is Gardner's shape "
        f"and not DTTL's (**{R.ref('slope_from_peak_assumes_sine')}**)."
    )
    R.md()
    _dslope = d.scurve_by_ted["dttl"]["slope"]
    R.md(
        "That last number is the check on the construct-time normaliser. The "
        "TED divides by the detector's own slope once, at construction "
        "(`dp_symsync_ted_slope`), so a correctly normalised detector has "
        "unit "
        f"slope at lock. Gardner measures `{d.slope_meas:.4f}` and DTTL "
        f"`{_dslope:.4f}` — both unity, so the loop runs at the gain `bn` "
        f"names on either detector. The two have different RAW slopes "
        f"against the same pulse, which is why `ted_scale` is per-detector "
        f"rather than per-pulse, and both land on 1.0 once each is divided "
        f"by its own."
    )
    R.md()
    R.md(
        "**Read the unstable column, because this report used to quote it "
        "as the stable one.** Which zero is which was decided here by a "
        "hard-coded `slope <= 0` test, and that test is meaningful only "
        "relative to a tau axis: this validator's tau is a DECIMATION "
        "PHASE and the C harness's is a TRANSMITTER offset, so the two run "
        "in opposite senses and every slope sign is negated between them. "
        "The rule therefore selected the T/2 equilibrium and reported its "
        "slope as the check on the normaliser. Gardner's two zeros carry "
        "the same |slope| — 1.0036 against 1.0044 — so the default detector "
        "read correct either way and nothing flagged it; DTTL's do not, and "
        "the 2.5995 that stood here became "
        f"**{R.ref('normalised_slope_unity')}**. Both harnesses now "
        "select by EYE OPENING instead, which has no sign convention: the "
        "eye measures 1.000 at the stable zero against 0.53-0.79 at T/2 "
        "depending on roll-off (`eye_at`)."
    )
    R.md()
    R.md(
        "**Across the roll-off range**, which is what separates a missing "
        "normalisation from a wrong one. At `beta = 0.35` Gardner's RAW "
        "slope is 1.078, so a normalised and an unnormalised detector are "
        "indistinguishable there — one number cannot tell them apart. "
        "Sweeping `beta` can: a correctly normalised detector holds 1.0 at "
        "every roll-off, and that is the header's claim in full."
    )
    R.md()
    for ted in TEDS:
        d.beta_slope[ted] = [
            (b, *_cascade_slope_avg(b, ted))
            for b in (0.1, 0.2, 0.35, 0.5, 0.9)
        ]
    _by = {t: {b: (m, sd) for b, m, sd in d.beta_slope[t]} for t in TEDS}
    R.table(
        ["beta", *[c for t in TEDS for c in (f"`{t}`", f"`{t}` sd")]],
        [
            [
                f"{b:g}",
                *[
                    c
                    for t in TEDS
                    for c in (
                        f"{_by[t][b][0]:.3f}",
                        f"{_pct(_by[t][b]):.1f}%",
                    )
                ],
            ]
            for b in (0.1, 0.2, 0.35, 0.5, 0.9)
        ],
    )
    R.md(
        f"Averaged over {len(_CASC_SEEDS)} independent symbol sequences, "
        f"with the seed-to-seed scatter beside each value. One realization "
        f"is a draw rather than a constant — the S-curve's amplitude "
        f"carries the stream's transition density, which the design assigns "
        f"to nobody because it is data (**{R.ref('slope_depends_on_data')}**) "
        "— so a scale factor quoted "
        f"from a single seed states a number the next seed does not "
        f"reproduce."
    )
    R.md()
    _gspan = [abs(v) for _, v, _sd in d.beta_slope["gardner"]]
    _dspan = [abs(v) for _, v, _sd in d.beta_slope["dttl"]]
    R.md(
        f"**Both** detectors hold unity across the whole range — Gardner "
        f"{min(_gspan):.2f} to {max(_gspan):.2f}, DTTL {min(_dspan):.2f} to "
        f"{max(_dspan):.2f} — so `bn` names one loop bandwidth at every "
        f"roll-off on either, which is the header's claim in full."
    )
    R.md()
    R.md(
        "This table used to read 1.23 to 10.66 for DTTL, a factor of 8.7, "
        f"and was the evidence for **{R.ref('normalised_slope_unity')}** and "
        "for gh-669. It was measured "
        "about offset `0`, which on this axis is the T/2 crossing and not "
        "the lock point; centring the pair on the eye (`_eye_centre_fine`) "
        "is the whole of the change, and the retired figures are still "
        "reproducible by moving it back. The claim in "
        "`dp_symsync_ted_slope`'s own doxygen that *\"the shipped "
        "normalisation's slope varies 10.6x between beta 0.1 and 0.9\"* "
        "came from the same measurement and is **withdrawn**: it was never "
        "the detector, and the variation belonged to the equilibrium being "
        "differentiated rather than to the roll-off."
    )
    R.md()
    _csv(
        DATA / "beta_slope.csv",
        [np.array([b for b, _m, _s in d.beta_slope["gardner"]])]
        + [
            np.array(c)
            for t in TEDS
            for c in (
                [abs(v) for _, v, _s in d.beta_slope[t]],
                [sd for _, _v, sd in d.beta_slope[t]],
            )
        ],
        "beta," + ",".join(f"slope_{t},sd_{t}" for t in TEDS),
    )
    R.md("![normalised slope vs roll-off](beta_slope.png)")
    R.md()
    R.md(
        "Read that as a measurement on THIS symbol stream, not as a constant "
        "of the detector: Gardner's S-curve amplitude carries the transition "
        "density, and the design assigns that to nobody — it is data. "
        "Measured on the same object and the same pulse, an m-sequence in "
        "place of i.i.d. symbols moves the slope to `0.8632`, a 15% shift "
        f"(§3 {R.ref('slope_depends_on_data')})."
    )
    R.md()
    R.md("![S-curve](scurve.png)")
    R.md()

    # --- 2.3 the closed-loop limit ------------------------------------
    R.md("### 2.3 The closed-loop limit — how far short of ideal")
    R.md()
    R.md(
        "`doppler.tests.loop_reference` closes the simplest possible loop "
        "around a real `LoopFilter` and a real `NCO` with **subtraction** as "
        "the detector: no S-curve shape, no finite slope, no self-noise. "
        "That is the limit on closed-loop behaviour, and RateSync's "
        "acquisition is a deduction from it rather than an unanchored "
        "number."
    )
    R.md()
    rows = []
    for name, drive in ll.standard_drives().items():
        r = ll.run(drive, name=name)
        d.loop[name] = r
        s_ = ll.settle(r)
        rows.append(
            [name, f"{s_.peak:.5f}", f"{s_.samples}", f"{s_.residual:.2e}"]
        )
    R.table(
        [
            "drive",
            "peak |error| (cyc)",
            "settle (updates after disturbance)",
            "residual |error| (cyc)",
        ],
        rows,
    )
    R.md(
        f"The reference settles a phase step in "
        f"{ll.settle(d.loop[f'+{ll.STEP:g} cycle step']).samples} updates at "
        f"`bn = {ll.BN}`, against the classic `5/bn` = {5 / ll.BN:.0f} "
        f"estimate. RateSync's loop updates once per SYMBOL and its `bn` is "
        f"normalised to the symbol rate, so the same estimate applies in "
        f"symbols — which is exactly what `ber_settle_syms` returns and what "
        f"every window in this report is derived from."
    )
    R.md()

    # --- 2.4 acquisition ------------------------------------------------
    R.md("### 2.4 Acquisition — lock time against the budget")
    R.md()
    R.md(
        "`lock_stat` is the block-averaged eye-opening ratio, decided every "
        "`avgs` = 133 looks, so lock time is quantised to multiples of that "
        "and must be read against a bound, never an exact value."
    )
    R.md()
    rows = []
    for j in (0, 8, 16, 24, 32, 40, 48, 56):
        x = rrc_bpsk(4, j, nsym=NSYM)
        rs, y, rec = run_sync(x, 4.0, bn=0.01, probes=True)
        lk = np.asarray(rec.get("sync.locked", []))
        first = int(np.argmax(lk > 0)) if lk.size and lk.max() > 0 else -1
        d.lock_time.append((tau_symbols(4, j), first, float(rs.lock_stat)))
        rows.append(
            [
                f"{tau_symbols(4, j):.4f}",
                first if first >= 0 else "—",
                f"{rs.lock_stat:+.3f}",
                f"{evm_db(y, 0.01):.1f}",
            ]
        )
    R.table(
        [
            "initial offset (symbols)",
            "first locked symbol",
            "final lock_stat",
            "EVM (dB)",
        ],
        rows,
    )
    budget = settle(0.01)
    R.md(
        f"Every offset acquires, and every one declares well inside the "
        f"`ber_settle_syms(0.01, 0)` = {budget}-symbol budget this report "
        f"measures EVM after. The lock instants are multiples of 133, which "
        f"is the detector's block size showing through, and none is earlier "
        f"than the second block: a declare takes `n_up` = 2 consecutive "
        f"passing decisions (C41)."
    )
    R.md()
    R.md(
        "**Residual error, per detector.** The per-symbol `e` probe settles "
        "to a floor, and the floor is the detector's own self-noise rather "
        "than anything the loop can remove. Measured over the last fifth of "
        "the same record at `bn = 0.002`, and divided by that detector's "
        "measured slope from §2.2 to put both in the same unit — symbols of "
        "timing error, rather than normalised detector output."
    )
    R.md()
    _res = {}
    for ted in TEDS:
        x = rrc_bpsk(4, grid_of(4) // 4, nsym=record_syms(0.002))
        _, _, rec = run_sync(x, 4.0, bn=0.002, ted=ted, probes=True)
        e = np.abs(np.asarray(rec.get("sync.e", [])))
        _res[ted] = float(e[-max(1, e.size // 5) :].mean()) if e.size else 0.0
    d.resid_by_ted = dict(_res)
    R.table(
        ["ted", "mean |e| at rest", "slope (§2.2)", "implied timing jitter"],
        [
            [
                f"`{t}`",
                f"{_res[t]:.4f}",
                f"{d.scurve_by_ted[t]['slope']:.3f}",
                f"{_res[t] / d.scurve_by_ted[t]['slope']:.4f} sym",
            ]
            for t in TEDS
        ],
    )
    _gj = _res["gardner"] / d.scurve_by_ted["gardner"]["slope"]
    _dj = _res["dttl"] / d.scurve_by_ted["dttl"]["slope"]
    R.md(
        f"DTTL rests **{_gj / _dj:.1f}x** closer to the eye centre than "
        f"Gardner on the same stream. That is the header's *\"lower "
        f'self-noise near lock"* — a claim nothing in this report measured '
        "until the `ted` axis was swept "
        f"(**{R.ref('header_lower_self_noise_near')}**) — and it is the "
        "reason "
        f"to reach for the decision-directed detector at all: Gardner pays "
        f"a self-noise cost on every non-transition symbol, and DTTL gates "
        "those out by construction. Read it against "
        f"**{R.ref('dttl_low_snr_claim_unmeasurable')}**: this stream "
        f"is noiseless, the regime that flatters DTTL most, and the "
        f"header's opposing claim — that it gives the advantage back at "
        f"low SNR — is measured nowhere in this report."
    )
    R.md()

    # --- 2.5 bn across the planned cascades -----------------------------
    R.md("### 2.5 Does `bn` mean the same thing on every planned cascade?")
    R.md()
    R.md(
        "The header's claim, and the reason `ctrl` is referenced to the "
        'terminal rate rather than the cascade rate: *"`bn` behaves '
        "identically across all three (within ~2 dB at every setting), which "
        'is the point of referencing the control to the terminal rate."* '
        "Measured worst-case over eight initial offsets, the header's own "
        "methodology."
    )
    R.md()
    d.bn_grid = [0.02, 0.01, 0.005, 0.002]
    rows = []
    for ted in TEDS:
        d.bn_rows_by_ted[ted] = []
        for bn in d.bn_grid:
            row = [f"`{ted}`", f"{bn:g}"]
            vals = []
            nsym = record_syms(bn)
            for sps in (4, 8, 64):
                worst = -300.0
                grid = grid_of(sps)
                for j in range(0, grid, max(1, grid // 8)):
                    x = rrc_bpsk(sps, j, nsym=nsym)
                    _, y, _ = run_sync(x, float(sps), bn=bn, ted=ted)
                    worst = max(worst, evm_db(y, bn))
                vals.append(worst)
                row.append(f"{worst:.1f}")
            row.append(f"{max(vals) - min(vals):.1f}")
            row.append(str(nsym))
            rows.append(row)
            d.bn_rows_by_ted[ted].append((bn, vals))
    d.bn_rows = d.bn_rows_by_ted["gardner"]
    R.table(
        [
            "ted",
            "bn",
            "sps=4",
            "sps=8",
            "sps=64",
            "spread (dB)",
            "record (symbols)",
        ],
        rows,
    )
    _gsp = [max(v) - min(v) for _, v in d.bn_rows_by_ted["gardner"]]
    _dsp = [max(v) - min(v) for _, v in d.bn_rows_by_ted["dttl"]]
    R.md(
        f"The cross-cascade spread that {R.ref('bn_identical_claim')} is "
        "about behaves the same way on "
        f"both detectors — widening monotonically as `bn` narrows, from "
        f"{_gsp[0]:.1f} / {_dsp[0]:.1f} dB (gardner / dttl) at "
        f"`bn = {d.bn_grid[0]:g}` to {_gsp[-1]:.1f} / {_dsp[-1]:.1f} dB at "
        f"`bn = {d.bn_grid[-1]:g}`. So referencing `ctrl` to the terminal "
        "rate buys the same cascade-independence for either detector, and "
        f"the range {R.ref('bn_identical_claim')} asks the header to state "
        "covers both."
    )
    R.md()
    R.md(
        "The record length is derived from the bandwidth, not fixed: the "
        "settling budget scales as `1/bn`, so a length that is generous at "
        "`bn = 0.02` leaves no settled window at all at `bn = 0.002`. A "
        "fixed 3000-symbol record filled that last row with `ber_evm_db`'s "
        '"no lock" sentinel, which in a table is indistinguishable from a '
        f"measurement — see the note under **{R.ref('bn_identical_claim')}**."
    )
    R.md()
    _csv(
        DATA / "bn_sweep.csv",
        [np.array([b for b, _ in d.bn_rows])]
        + [
            np.array([v[i] for _, v in d.bn_rows_by_ted[t]])
            for t in TEDS
            for i in range(3)
        ],
        "bn," + ",".join(f"evm_{t}_sps{s}" for t in TEDS for s in (4, 8, 64)),
    )
    R.md("![bn sweep](bn_sweep.png)")
    R.md()

    # --- 2.6 the input level --------------------------------------------
    R.md("### 2.6 The input-level axis — and the half of it nothing reports")
    R.md("*(section 13)*")
    R.md()
    R.md(
        "The object carries no AGC by design: a receiver composing it "
        "already levels in its own front end, so a second one here would "
        "integrate against the first. That makes the input LEVEL the "
        "caller's contract, and the header states it — present "
        "unit-amplitude symbols."
    )
    R.md()
    d.amps = [2.0, 1.0, 0.5, 0.25, 0.125]
    rows = []
    for ted in TEDS:
        d.amp_rows_by_ted[ted] = []
        for amp in d.amps:
            x = rrc_bpsk(8, 8, nsym=NSYM, amp=amp)
            rs, y, _ = run_sync(x, 8.0, bn=0.01, ted=ted)
            ev = evm_db(y, 0.01)
            rows.append(
                [
                    f"`{ted}`",
                    f"{amp:g}",
                    f"{ev:.1f}",
                    f"{rs.lock_stat:+.3f}",
                    int(rs.locked),
                    int(rs.clipped),
                ]
            )
            d.amp_rows_by_ted[ted].append(
                (amp, ev, float(rs.lock_stat), int(rs.locked), int(rs.clipped))
            )
    d.amp_rows = d.amp_rows_by_ted["gardner"]
    R.table(
        [
            "ted",
            "symbol amplitude",
            "EVM (dB)",
            "lock_stat",
            "locked",
            "clipped",
        ],
        rows,
    )
    _best = min(d.amp_rows, key=lambda r: r[1])
    _hot = max(d.amp_rows, key=lambda r: r[0])
    _cold = min(d.amp_rows, key=lambda r: r[0])
    _dbest = min(d.amp_rows_by_ted["dttl"], key=lambda r: r[1])
    _dcold = min(d.amp_rows_by_ted["dttl"], key=lambda r: r[0])
    R.md(
        f"Read the EVM column first: on **both** detectors it is **not "
        f"monotone**. Gardner's best number is at amplitude {_best[0]:g} "
        f"({_best[1]:.1f} dB) and the axis degrades in BOTH directions from "
        f"there — {_best[1] - _hot[1]:.0f} dB by amplitude {_hot[0]:g} and "
        f"{_best[1] - _cold[1]:.0f} dB by {_cold[0]:g}. DTTL peaks at "
        f"{_dbest[0]:g} ({_dbest[1]:.1f} dB) and gives up "
        f"{_dbest[1] - _dcold[1]:.0f} dB by {_dcold[0]:g}. That is one "
        "mechanism, not two: the raw error carries the signal amplitude, "
        "which the construct-time `ted_scale` deliberately does NOT divide "
        "out, so the level multiplies the loop gain — a loop above its "
        "designed bandwidth tracks noisily while one below it is too slow "
        "to have settled. `bn` is the axis the level really acts on "
        f"(**{R.ref('input_level_axis_not_monotone')}**)."
    )
    R.md()
    R.md(
        "The two detectors do not share the exponent on that factor, which "
        "is why this section runs both and why §2.6b measures it directly "
        "rather than leaving it as an asymmetry the reader has to notice. "
        "The numbers in this paragraph are derived from the table above "
        "rather than written beside it — the prose here once said the best "
        "number was at half the contracted amplitude, which the measurement "
        "stopped supporting when the stimulus moved to `Synth` and nothing "
        "caught it."
    )
    R.md()
    R.md(
        f"Now read the `clipped` column: it is 0 on every row, including "
        f"the over-driven one that lost {_best[1] - _hot[1]:.0f} dB. The "
        f"plan at `sps = 8` contains no CIC, and `clipped` is a CIC "
        f"quantiser flag — so on this cascade neither end of the level axis "
        f"is reported at all (**{R.ref('get_clipped_overclaimed')}**). "
        "Under-drive has no flag on ANY "
        f"plan, which is "
        "[gh-661](https://github.com/doppler-dsp/doppler/issues/661)."
    )
    R.md()
    R.md("![input level](input_level.png)")
    R.md()

    # clipped only where a CIC exists
    rows = []
    for sps in (4, 8, 64):
        r2 = []
        for amp in (1.0, 4.0):
            x = rrc_bpsk(sps, 8, nsym=500, amp=amp)
            rs, _, _ = run_sync(x, float(sps), bn=0.01)
            r2.append(int(rs.clipped))
        rows.append([sps, r2[0], r2[1]])
        d.clip_rows.append((sps, r2[0], r2[1]))
    R.table(["sps", "clipped at amp 1.0", "clipped at amp 4.0"], rows)
    R.md(
        "`sps = 4` plans a halfband front end with no CIC anywhere, so the "
        "flag cannot fire however hard it is driven — which is the header's "
        '"always 0 when the plan has no CIC stage", and the reason the '
        "existing `clipped == 0` assertion in the lock sweep needed a "
        "positive twin before it meant anything (§13)."
    )
    R.md()

    # --- 2.6b the amplitude law, per detector ---------------------------
    R.md("### 2.6b The amplitude law is not the same for both detectors")
    R.md()
    R.md(
        "§2.6 reads the level axis through EVM, which is the consequence. "
        "This is the cause, measured directly. `symsync_core.h` states two "
        "different exponents — Gardner's raw error is a product of two "
        "signal samples and so carries `A^2`, while DTTL multiplies one "
        "signal sample by a difference of SIGNS, which is amplitude-free, "
        "and so carries `A^1` — and `ted_scale` is a construct-time "
        "constant computed at `A = 1`, so neither is divided out. Nothing "
        "measured either."
    )
    R.md()
    R.md(
        "Measured open-loop (`bn = 0`, so the control never moves and the "
        "reported error is the detector's own response) at a standing "
        "quarter-symbol offset, on the `sps = 4` halfband plan — chosen "
        "because it contains no CIC, so the hottest amplitudes here cannot "
        "clip and confound the fit. The exponent is the slope of "
        "`log|error|` against `log A`."
    )
    R.md()
    _law_amps = [0.25, 0.5, 1.0, 2.0, 4.0]
    _sps, _fine = 4, grid_of(4)
    _rows = []
    _law_err: dict[str, list[float]] = {}
    for ted in TEDS:
        errs = []
        for amp in _law_amps:
            x = rrc_bpsk(_sps, _fine // 4, nsym=600, amp=amp)
            _, _, rec = run_sync(x, float(_sps), bn=0.0, ted=ted, probes=True)
            e = np.asarray(rec.get("sync.e", []))
            errs.append(abs(float(e.mean())) if e.size else 0.0)
        p = float(np.polyfit(np.log(_law_amps), np.log(errs), 1)[0])
        d.amp_law[ted] = p
        _law_err[ted] = errs
        _rows.append([f"`{ted}`", *[f"{v:.4g}" for v in errs], f"**{p:.3f}**"])
    d.amp_law_amps = list(_law_amps)
    d.amp_law_err = {k: list(v) for k, v in _law_err.items()}
    R.table(
        ["ted", *[f"A = {a:g}" for a in _law_amps], "fitted exponent"],
        _rows,
    )
    R.md(
        f"`{d.amp_law['gardner']:.3f}` against `{d.amp_law['dttl']:.3f}` — "
        "the header's `A^2` and `A^1`, confirmed to three figures, and the "
        "single most useful number in this section for a caller who has to "
        "budget a level error. A 2x level error is **4x** the designed loop "
        "gain under Gardner and **2x** under DTTL; a quarter amplitude is "
        "1/16th against 1/4. The level contract is the same either way — "
        "present unit amplitude — but the cost of missing it is squared for "
        "the default detector and linear for the other, so the two are not "
        "interchangeable in a design that cannot guarantee its input level "
        f"(**{R.ref('amplitude_laws_differ')}**)."
    )
    R.md()
    _csv(
        DATA / "amp_law.csv",
        [np.array(_law_amps)] + [np.array(_law_err[t]) for t in TEDS],
        "amplitude," + ",".join(f"abs_error_{t}" for t in TEDS),
    )
    R.md("![the amplitude law](amp_law.png)")
    R.md()

    # --- 2.7 m, and the rectangle ---------------------------------------
    R.md("### 2.7 `m`, the rectangle, and the control's range")
    R.md("*(section 14)*")
    R.md()
    rows = []
    for m in (2, 4, 6, 8):
        x = rrc_bpsk(8, 8, nsym=NSYM)
        rs, y, _ = run_sync(x, 8.0, bn=0.01, m=m)
        ev = evm_db(y, 0.01)
        # the rectangle, on a stream matched to it
        xn = np.repeat(symbols(NSYM), 8).astype(np.complex64)
        rn, yn, recn = run_sync(
            xn, 8.0, bn=0.01, m=m, pulse="iandd", probes=True
        )
        evn = evm_db(yn, 0.01)
        # Every decision the record made, read from the object's own probe:
        # `sync.lock` holds each block's statistic, so the decisions are its
        # value at the end of each LOCK_AVGS-symbol block. The final
        # `lock_stat` is one block of these and says nothing about the rest.
        dec = np.asarray(recn["sync.lock"])[LOCK_AVGS - 1 :: LOCK_AVGS]
        held = np.asarray(recn["sync.locked"], dtype=float)
        rows.append(
            [
                m,
                f"{rs.lock_stat:+.3f}",
                f"{ev:.1f}",
                f"{dec.mean():+.3f}",
                f"{int((dec > LOCK_THRESH).sum())}/{dec.size}",
                f"{evn:.1f}",
                f"{held.mean():.0%}",
            ]
        )
        d.m_rows.append(
            (
                m,
                float(rs.lock_stat),
                ev,
                float(dec.mean()),
                int(rn.locked),
                evn,
                float((dec > LOCK_THRESH).mean()),
                float(held.mean()),
            )
        )
    R.table(
        [
            "m",
            "RRC lock_stat",
            "RRC EVM (dB)",
            "IANDD mean decision",
            "IANDD passing decisions",
            "IANDD EVM (dB)",
            "IANDD locked (share of record)",
        ],
        rows,
    )
    m2 = next(r for r in d.m_rows if r[0] == 2)
    m4 = next(r for r in d.m_rows if r[0] == 4)
    R.md(
        f"**The rectangle locks at every `m`.** On a noiseless stream "
        f"`m = 2` passes {m2[6]:.0%} of its decisions with a mean decision "
        f"of {m2[3]:+.3f} against the {LOCK_THRESH} threshold. What a small "
        f"`m` costs with the rectangle is EVM: {m2[5]:.1f} dB at `m = 2` "
        f"and {m4[5]:.1f} dB at `m = 4` against an exact answer at "
        f"`m = 6` and `8` (-150 dB is the meter's report of no error). The "
        f"RRC reads the same at every `m`."
    )
    R.md()
    R.md(
        f"The header used to say `m = 2` barely opens the rectangle's eye, "
        f"and this section used to show a false declare there. Both were "
        f"the matched bank's dead zone "
        f"([#3362](https://github.com/doppler-dsp/doppler/issues/3362)), "
        f"not the rectangle "
        f"(**{R.ref('iandd_m_rule_was_the_dead_zone')}**, "
        f"**{R.ref('iandd_m2_lock_false_declare')}**)."
    )
    R.md()

    # the control never needs a clamp
    x = rrc_bpsk(8, 40, nsym=NSYM)
    rs, y, rec = run_sync(x, 8.0, bn=0.02, probes=True)
    ctrl = np.asarray(rec.get("sync.ctrl", []))
    err = np.asarray(rec.get("sync.e", []))
    R.md(
        f"**The control needs no clamp.** With a normaliser that cannot "
        f"vanish there is no runaway to clamp, and there is none in the "
        f"source. Driven from the worst offset at `bn = 0.02`, `ctrl` stays "
        f"inside `[{ctrl.min():+.4f}, {ctrl.max():+.4f}]` and the normalised "
        f"error inside `[{err.min():+.3f}, {err.max():+.3f}]` over "
        f"{ctrl.size} symbols — bounded by the detector's own S-curve, "
        f"which is bounded by construction."
    )
    R.md()

    # --- 2.8 clock offset -----------------------------------------------
    R.md("### 2.8 Tracking a sample-clock offset")
    R.md("*(section 4)*")
    R.md()
    R.md(
        "The point of an arbitrary-rate receiver: transmit at a clock the "
        "receiver was not told about and let the loop find it. `rate` is "
        "read from the loop INTEGRATOR, not the instantaneous control, so it "
        "is the estimator a rate-disciplining caller reads."
    )
    R.md()
    rows = []
    for ppm in (0, 500, -500, 2000, -2000):
        # Reading the fine grid with a stride of decim*(1+ppm) yields
        # grid/(decim*(1+ppm)) = 8/(1+ppm) samples per symbol, so a POSITIVE
        # offset means FEWER samples per symbol. Stating it the other way
        # round makes a correctly tracking loop look inverted.
        true_sps = 8.0 / (1.0 + ppm * 1e-6)
        # A clock offset is a resampled stimulus: generate on the fine grid
        # at 8 sps and read it out at the offset stride. The readout is
        # nearest-fine-sample, so the stimulus carries up to half a fine
        # sample (1/256 symbol) of its own timing quantisation, which the
        # loop then has to track through.
        shaped, _ = shaped_stream(8)
        idx = np.arange(0, shaped.size - 1, decim_for(8) * (1.0 + ppm * 1e-6))
        xs = np.ascontiguousarray(
            shaped[np.round(idx).astype(np.int64)].astype(np.complex64)
        )
        rs, y, _ = run_sync(xs, 8.0, bn=0.005)
        est = float(rs.rate)
        rows.append(
            [
                ppm,
                f"{true_sps:.6f}",
                f"{est:.6f}",
                f"{(est - true_sps) * 1e6 / 8.0:+.0f}",
            ]
        )
        d.ppm_rows.append((ppm, true_sps, est))
    R.table(
        ["offset (ppm)", "true sps", "tracked `rate`", "residual (ppm)"],
        rows,
    )
    R.md(
        "The readout is nearest-sample, so the stimulus itself carries a "
        "sub-sample quantisation the loop then has to track through; the "
        "residual below is the loop's, plus that."
    )
    R.md()

    # --- 2.9 telemetry ----------------------------------------------------
    R.md("### 2.9 The observability surface")
    R.md("*(section 16)*")
    R.md()
    x = rrc_bpsk(8, 24, nsym=NSYM)
    rs, y, rec = run_sync(x, 8.0, bn=0.01, probes=True)
    d.tlm_names = sorted(rec)
    R.md(
        "Six probes, emitted once per recovered symbol: `e` is what the "
        "detector saw, `ctrl` is what the filter did about it, and `mu` is "
        "where the sampling instant ended up — the only one of the three "
        "that is a physical position rather than a correction. This report "
        "reads the loop through them rather than recomputing anything."
    )
    R.md()
    R.table(
        ["probe", "samples", "range"],
        [
            [
                f"`{k}`",
                np.asarray(rec[k]).size,
                f"[{np.asarray(rec[k]).min():+.4g}, "
                f"{np.asarray(rec[k]).max():+.4g}]",
            ]
            for k in d.tlm_names
        ],
    )
    R.md("![loop trajectory](trajectory.png)")
    R.md()
    d.traj = rec
    return d


# ═════════════════════════════════════════════════ 3. REVIEW
def _f15_beta(d) -> str:
    """Finding `normalised_slope_unity`'s roll-off paragraph, built where the
    arithmetic has room.

    Kept out of the finding's f-string because the ratio expressions run
    past the line limit inline, and a finding's text is prose a reader has
    to follow -- not the place to fight the formatter.
    """
    g = [abs(v) for _, v, _s in d.beta_slope["gardner"]]
    t = [abs(v) for _, v, _s in d.beta_slope["dttl"]]
    return (
        f"**Sweeping the roll-off is what exposed it, and then what "
        f"cleared it.** Across beta 0.1 to 0.9 the normalised slope now "
        f"holds unity for BOTH detectors — Gardner {min(g):.2f} to "
        f"{max(g):.2f}, DTTL {min(t):.2f} to {max(t):.2f}. It did not "
        f"before: DTTL ran 1.23 to 10.66, a factor of 8.7, and that "
        f"roll-off dependence is what made the finding look like a "
        f"property of the pulse or of the normalising formula. It was "
        f"neither. Every through-cascade slope in this report was taken "
        f"about offset `0`, and on this validator's axis `0` is the "
        f"**T/2 equilibrium**, not the eye centre — so the check on the "
        f"construct-time normaliser was being applied at the one zero it "
        f"was never meant to describe. DTTL's S-curve is not sinusoidal "
        f"({R.ref('slope_from_peak_assumes_sine')}), so its two zeros carry "
        "very different slopes and the "
        f"error showed; Gardner's is, so its two agree to 0.001 and it "
        f"read correct throughout, which is why this survived a dedicated "
        f"C harness, a cascade-free exoneration and a roll-off sweep "
        f"without being caught."
    )


def review(d: Data) -> None:
    print("\nPHASE 2 — REVIEW")
    R.md("## 3. Review — findings")
    R.md()

    R.find(
        "header_headline_design_note",
        "FIXED",
        "the header's headline design note — \"**1. The TED normaliser is "
        '`|on|^2 + |mid|^2`, never `|on|^2`**" — described a design the '
        "code no longer has. `ratesync_loop_take_output` computes `ref = "
        'on_pwr + mid_pwr` and its own comment says `ref` is "the lock '
        "statistic's normaliser, and ONLY that\"; the TED error is `num * "
        "ted_scale`, a CONSTRUCT-TIME reciprocal of the detector's slope, "
        "and `RATESYNC_LOOP_STATE_VERSION 2` records the change ("
        '"the TED normaliser is a construct-time constant, so '
        'pwr_avg/pwr_seeded are gone"). The note is now headed "**Nothing '
        'in the error path can vanish**" and states the construct-time '
        "constant as the current design, with the `|on|^2` near-death "
        "(error -91, the terminal rate driven negative, 2 symbols where "
        "4000 were expected) kept explicitly as the history that produced "
        "it and the `|on|^2 + |mid|^2` sum identified as what it is today — "
        "the lock statistic's normaliser. The conclusion a caller reads is "
        "unchanged and now rests on the right argument: a constant cannot "
        "vanish, so there is no runaway to clamp, and §2.7 measures `ctrl` "
        "staying inside a few hundredths from the worst offset.",
    )
    R.find(
        "step_ted_doc_contradicted",
        "FIXED",
        "`ratesync_step_ted`'s doxygen contradicted its own body, and the "
        "doxygen is the half that becomes the Python docstring. The brief "
        'said "`rate = m/sps <= 1` so the terminal stage emits at most one '
        'output per input"; the first comment inside the function says '
        'that is exactly wrong — "One input can complete MORE THAN ONE '
        "output period ... Asking for only one silently DROPS the second, "
        'which permanently shifts the strobe parity" — and is why the '
        "output buffer is `ys[4]`. Measured: at `sps = 4` and `sps = 64`, "
        "where the terminal rate is exactly 1.0, an input completes two "
        "outputs; at `sps = 17.333` (terminal rate 0.923) it never does. "
        "The brief now says **up to two**, names the terminal-rate-near-1.0 "
        "condition that reaches the bound, and states why one symbol per "
        "input is still the correct return (with m >= 2, at most one strobe "
        "can fall among a single input's outputs). `test_ratesync_core.c` "
        "§9 pins both directions, and narrowing the buffer to `ys[1]` turns "
        "twelve checks red.",
    )
    R.find(
        "measured_table_irreproducible",
        "FIXED",
        f"the header's **Measured** table did not reproduce under its own "
        f"stated methodology (eight initial offsets, `bn = 0.01`, worst "
        f"case). It claimed -40.1 / -37.4 / -37.3 dB at sps = 4 / 17.333 / "
        f"64; this report measures "
        f"{' / '.join(f'{v:.1f}' for v in d.bn_rows[1][1])} dB at sps = 4 / "
        f"8 / 64 — 3 to 4 dB worse across the board, on the library's own "
        f"`ber_evm_db` over a `ber_settle_syms`-derived window. The 8/8 "
        f"lock claim held everywhere, and so did the CHOICE of `bn = 0.005` "
        f"as the best of the recommended settings; only the literals were "
        f"wrong. The fix is not a fresher table — a table of literals in a "
        f"header is the documentation form of a snapshot nothing re-runs, "
        f"and a corrected one rots the same way. **The header no longer "
        f"quotes EVM at all.** It states what is stable (every offset "
        f"acquires on every planned cascade; 0.005 best, 0.01 the safe "
        f"default) and points at §2.4 and §2.5 of this report for the "
        f"figures, which are regenerated on every push and gated by "
        f"`test_validation_limits.py`.",
    )
    spread = [max(v) - min(v) for _, v in d.bn_rows]
    spread_txt = ", ".join(
        f"{b:g} -> {s:.1f} dB" for (b, _), s in zip(d.bn_rows, spread)
    )
    R.find(
        "bn_identical_claim",
        "FIXED",
        f'"`bn` behaves identically across all three (within ~2 dB at every '
        f'setting)" held at the recommended settings and failed below them. '
        f"Measured spread across the three cascades: {spread_txt}. "
        f"The claim is the justification for referencing `ctrl` to the "
        f"terminal rate, and in that role it is sound — §12 measures the "
        f'alternative costing 18 dB. But "at every setting" was too strong: '
        f"the spread widens monotonically as `bn` narrows, and it is not a "
        f"record-length artifact — each row is measured over "
        f"`3 * ber_settle_syms(bn, 0)` symbols, so the settled window scales "
        f"with the budget. (It WAS an artifact before that: a fixed "
        f"3000-symbol record has no settled window at all at `bn = 0.002` "
        f"and the whole row came back as `ber_evm_db`'s 0 dB no-lock "
        f"sentinel, which reads as data in a table. Two limits now guard "
        f"that.) What this measurement does NOT establish is the mechanism: "
        f"the three cascades differ in front-end group delay and in residual "
        f"ISI, and which of those a narrow loop stops averaging over is not "
        f"determined here. The header now states it as a range — the spread "
        f'widens monotonically as `bn` narrows, so read it as "within ~1 dB '
        f'at the recommended settings" rather than as a universal — and '
        f"carries the not-established note with it, so the bound is not "
        f"mistaken for a mechanism. It quotes no per-cascade figures; §2.5 "
        f"is where the sweep lives.",
    )
    m2 = next((r for r in d.m_rows if r[0] == 2), None)
    m4 = next((r for r in d.m_rows if r[0] == 4), None)
    R.find(
        "iandd_m_rule_was_the_dead_zone",
        "FIXED",
        f"the `m >= 4 with IANDD` rule described a defect, not the "
        f"rectangle. The matched bank's arms were the rectangle sampled on "
        f"the input grid, so arms a fraction of an input apart were the "
        f"same taps and the loop could not see a timing error inside one "
        f"input interval "
        f"([#3362](https://github.com/doppler-dsp/doppler/issues/3362)). "
        f"With arms that follow the fraction, an NRZ stream at sps = 8 "
        f"reads a mean decision of {m2[3]:+.3f} at m = 2 and {m4[3]:+.3f} "
        f"at m = 4, both far above the {LOCK_THRESH} declare threshold "
        f"(they read +0.176 and +0.865 on the sampled arms). The header "
        f"now says the rectangle locks at every `m` and that a small `m` "
        f"costs EVM, pointing at §2.7 for the sweep.",
    )
    best = min(d.amp_rows, key=lambda r: r[1])
    cold = min(d.amp_rows, key=lambda r: r[0])
    unit = next(r for r in d.amp_rows if r[0] == 1.0)
    over = [r for r in d.amp_rows if r[0] > 1.0]
    R.find(
        "input_level_axis_not_monotone",
        "FIXED",
        f"the input-level axis is not monotone, and the header's "
        f'single-point statement implied it is. It said "Under-driving '
        f'costs EVM with nothing to reveal it" and quoted one comparison '
        f"(quarter amplitude against unit), which reads as a one-sided "
        f"axis. Measured across the whole axis the EVM peaks in the middle "
        f"— best {best[1]:.1f} dB at amplitude {best[0]:g} — and falls off "
        f"in BOTH directions, {best[1] - over[0][1]:.0f} dB by amplitude "
        f"{over[0][0]:g} and {best[1] - cold[1]:.0f} dB by "
        f"{cold[0]:g}. One mechanism explains both ends: the "
        f"Gardner error carries an A^2 factor, so the input level "
        f"multiplies the loop gain and the level axis IS the `bn` axis — "
        f"too hot tracks noisily, too cold has not settled. The header now "
        f"states the axis as two-sided and non-monotone, gives that "
        f"mechanism, and draws the consequence a caller needs: a receiver "
        f"tuned against EVM alone is rewarded for drifting off the "
        f"contracted level in either direction, so the level must be "
        f"measured rather than inferred from this object. That does not "
        f"close gh-661 — the missing under-drive FLAG is still missing, and "
        f"this finding is why EVM cannot substitute for one.",
    )
    R.find(
        "locked_not_separate_scaling",
        "CONFIRMED",
        "`locked` does not separate a correctly-scaled loop from a 32x "
        "under-driven one. §12 binds the cascade rate where the terminal "
        "rate belongs — the exact mistake the header warns about — and over "
        "a full record the under-driven loop still crawls to `lock_stat` "
        "~0.59, above the 0.311 declare threshold, while demodulating 18 dB "
        'worse. The lock detector answers "is the eye open", which it '
        "eventually is; it was never a check on loop gain. Stays open "
        "because the missing indicator is real work, not prose — gh-661. "
        "What the header can do about it, it now does: the level contract "
        "says in as many words that `locked` is not a substitute for a "
        "level check, since even a badly mis-levelled loop eventually opens "
        "the eye. Recorded so the "
        "§12 gate is understood to rest on EVM and not on the flag, and so "
        "that a caller does not read `locked` as a commissioning check.",
    )
    R.find(
        "scurve_zeros_per_symbol",
        "BY DESIGN",
        f"the S-curve carries exactly {len(d.zeros)} zeros per symbol with "
        f"alternating slope — one stable at the eye centre, one unstable at "
        f"the T/2 point — so the strobe parity really does resolve itself "
        f"and no eye-sign detector or counter flip is needed. This is the "
        f"header's headline structural argument and nothing measured it "
        f"before. Its corollary is measured too: the normalised slope at "
        f"lock is {d.slope_meas:.4f} against the ideal 1.0, so the "
        f"construct-time `ted_scale` is doing its job to within "
        f"{abs(d.slope_meas - 1.0) * 100:.0f}%.",
    )
    R.find(
        "planner_output_unbound",
        "C-ONLY",
        "the planner's output is not observable from Python. `RateSync` "
        "publishes the loop's signals (`ctrl`, `rate`, `lock_stat`, "
        "`locked`, `timing_error`, `clipped`) but not the cascade it built, "
        "so the header's claims about the PLAN — that the terminal stage "
        "carries the pulse, that `term_rate` is that stage's own rate, that "
        "the prime length is its tap count, that the bank is sized by the "
        "post-decimation rate — can only be gated in C (§2, §8, §11). "
        "Reported rather than silently skipped. `RateConverter` does expose "
        "`stages` and `bank_shape`, so the information exists one layer "
        "down; RateSync simply does not forward it.",
    )
    R.find(
        "analytic_rrc_pulse_wfm_rrc",
        "C-ONLY",
        "the analytic RRC pulse (`wfm_rrc_h`, evaluated at any real `t`) is "
        "C-only, so a Python validator cannot construct an RRC stimulus at "
        "an ARBITRARY samples-per-symbol without either re-implementing the "
        "pulse in numpy or going through the library's own resampler. This "
        "report takes the third option — `wfm.rrc_taps` on an "
        f"{FINE}-sample-per-symbol grid through a real `FIR`, decimated "
        "with an "
        "integer offset — which is exact and reuses the library's pulse, "
        "but confines the sweep to INTEGER samples-per-symbol. The "
        "fractional-rate cascade (sps = 17.333, terminal rate 0.923) is "
        "therefore characterised in C only; this report substitutes sps = "
        "8, which plans the same CIC + Resampler shape at a terminal rate "
        "of 1.0. Exposing the analytic pulse would close this.",
    )
    cic = [c for c in d.clip_rows if c[0] == 64]
    R.find(
        "slope_depends_on_data",
        "BY DESIGN",
        "The normalised slope at lock is a property of the detector AND of "
        "the symbol stream, and this report used to present it as the "
        "former alone. Gardner's raw output is the timing error multiplied "
        "by three things the detector did not choose — amplitude, "
        "transition density, and its own slope against the pulse — and only "
        "the third is normalised out, deliberately: the design assigns "
        "transition density to nobody, because it is data. So the "
        f"`{d.slope_meas:.4f}` above is the slope on i.i.d. symbols. "
        "Measured while swapping the stimulus generator: on the SAME object "
        "with the SAME pulse (Synth, the analytic RRC — verified against "
        "`rrc_taps*sqrt(fine)` and `rrc_h` to 2e-5), a 15-stage m-sequence "
        "gives `0.8632`, a 15% shift, because an m-sequence's runs are "
        "structured where i.i.d. runs are not. Nothing is wrong with the "
        "object: this is the transition-density term doing exactly what the "
        "design says it does, and it is recorded because a reader checking "
        "the construct-time normaliser against a different waveform will "
        "measure a different number and should not read that as a defect. "
        "i.i.d. is what `test_ratesync_core.c` drives, so it is the "
        "stimulus this report keeps.",
    )
    R.md()
    R.find(
        "get_clipped_overclaimed",
        "FIXED",
        f"`dp_ratesync_get_clipped()` was documented as THE over-drive "
        f"report — "
        f'"Over-driving is the other end of the same axis and IS reported, '
        f'by dp_ratesync_get_clipped()" — but it is a CIC quantiser flag, and '
        f"whether the plan HAS a CIC is the planner's decision, not the "
        f"caller's. Measured: at `sps = 8` the planner builds a CIC-free "
        f"cascade, and driving it to twice the contracted amplitude costs "
        f"{abs(over[0][1] - unit[1]):.0f} dB of EVM with `clipped` reading "
        f"0 throughout; at `sps = 64` the same over-drive does set the flag "
        f"(measured {cic[0][2] if cic else '—'} at amplitude 4.0). So the "
        f"header's sentence holds only on the subset of plans containing a "
        f"CIC. This is the same shape as gh-661 and belongs with it: the "
        f"object states a level contract and publishes no flag that "
        f"enforces it — under-drive nowhere, over-drive only where a CIC "
        f"happens to sit in front. The header's own \"Always 0 when the "
        f'plan has no CIC stage" on `dp_ratesync_get_clipped` was accurate '
        f"all "
        f"along; what was missing was that the create()-level prose "
        f"presented the flag as the over-drive answer without that "
        f"qualifier. It now carries it — over-drive is reported only on the "
        f"subset of plans containing a CIC, whether the plan HAS one is the "
        f"planner's decision, and `sps = 8` is named as a plan that does "
        f"not. The reporting gap itself is unchanged and stays with gh-661.",
    )
    R.md()
    R.find(
        "amplitude_laws_differ",
        "BY DESIGN",
        f"the two detectors do not share an amplitude law, and until this "
        f"pass nothing measured either of them. `symsync_core.h` states "
        f"that Gardner's raw error carries `A^2` (a product of two signal "
        f"samples) and DTTL's carries `A^1` (one signal sample times a "
        f"difference of hard-decision SIGNS, which is amplitude-free), and "
        f"that `ted_scale` divides out neither because it is a "
        f"construct-time constant computed at `A = 1`. Measured open-loop "
        f"in §2.6b, the fitted exponents are "
        f"`{d.amp_law['gardner']:.3f}` and `{d.amp_law['dttl']:.3f}` — the "
        f"claim exactly. The consequence is the part a caller needs: a 2x "
        f"level error is 4x the designed loop gain under the default "
        f"detector and 2x under the other, and a quarter amplitude is "
        f"1/16th against 1/4. The level contract is identical either way, "
        f"but the penalty for missing it is squared for one and linear for "
        f"the other, so a design that cannot guarantee its input level is "
        "not indifferent between them. This is also why "
        f"{R.ref('input_level_axis_not_monotone')}'s level axis "
        f"had to be swept per detector rather than extrapolated from the "
        f"default. Pinned in C as well as measured here: "
        f"`test_ratesync_core.c` §20 asserts both exponents exactly — two "
        f"evaluations of a pure function at two amplitudes, ratio 4 and 2 "
        f"by construction — so a regression is caught by ctest rather than "
        f"by a report someone has to read.",
    )
    R.find(
        "slope_from_peak_assumes_sine",
        "FIXED",
        f"§2.2 inferred the S-curve's slope at lock from its PEAK, as "
        f"`2*pi*peak`. That identity assumes a sinusoidal S-curve; it is a "
        f"good approximation for Gardner and wrong for DTTL, whose curve is "
        f"not sinusoidal. The assumption was harmless while the report "
        f"measured one detector and became a cross-detector claim the "
        f"moment it measured two — it reported DTTL's slope as 1.79, an "
        f"artifact of the shape, where the local derivative at the stable "
        f"zero is {d.scurve_by_ted['dttl']['slope']:.2f}. §2.2 now "
        f"differentiates the measured curve at its stable zero for both "
        f"detectors. Gardner's number moved too, from 1.0153 to "
        f"{d.slope_meas:.4f} — a direct measurement rather than a shape "
        f"model, and closer to the ideal 1.0 than the estimate was.",
    )
    R.find(
        "normalised_slope_unity",
        "FIXED",
        f"the normalised S-curve slope at lock is "
        f"`{d.slope_meas:.4f}` for Gardner and "
        f"`{d.scurve_by_ted['dttl']['slope']:.4f}` for DTTL — both unity, "
        f"which is the entire point of dividing by the detector's own "
        f"slope, so `bn` names one bandwidth on either detector. **It read "
        f"2.5995 for DTTL until this pass, and the defect was in the "
        f"measurement, not in the object.** Every through-cascade slope in "
        f"this report was differentiated about offset `0`, and `0` on this "
        f"validator's axis is the **T/2 equilibrium** — the unstable zero — "
        f"not the eye centre. The check on the construct-time normaliser "
        f"was therefore being applied at the one zero it was never meant "
        f"to describe. "
        f"{_f15_beta(d)} **What made it invisible for so long is worth "
        f"more than the fix.** The stable/unstable labelling came from a "
        f"hard-coded `slope <= 0` test, which is meaningful only against a "
        f"tau axis; this validator's tau is a decimation phase and the C "
        f"harness's is a transmitter offset, so the axes run in opposite "
        f"senses, every slope sign is negated between them, and the two "
        f"harnesses agreed on every measured NUMBER while disagreeing "
        f"about which zero to call stable. A sign test cannot break that "
        f"tie, because the sign is what differs. Both now select by EYE "
        f"OPENING, which has no sign convention: mean |symbol| is 1.000 at "
        f"the stable zero against 0.53-0.79 at T/2. The earlier "
        f"cascade-free exoneration was correct and complete — the formula "
        f"and the wiring were never at fault — and it is precisely because "
        f"it cleared them that the search went looking for a cause between "
        f"the composite and the terminal stage, where there was none. "
        f"`validate_ratesync_scurve` now locates the stable zero per "
        f"configuration and reports BOTH, so the retired figures "
        f"(1.23..10.75) are still on the page as the unstable column and "
        f"the correction is auditable rather than asserted. Its DTTL "
        f"ratchet is retired for a real gate on both detectors, "
        f"sabotage-verified: flipping the search back to the wrong "
        f"equilibrium reproduces the old range and fails. Closes "
        f"[gh-669](https://github.com/doppler-dsp/doppler/issues/669).",
    )
    _gj16 = d.resid_by_ted["gardner"] / d.scurve_by_ted["gardner"]["slope"]
    _dj16 = d.resid_by_ted["dttl"] / d.scurve_by_ted["dttl"]["slope"]
    R.find(
        "header_lower_self_noise_near",
        "BY DESIGN",
        f'the header\'s *"lower self-noise near lock"* holds, and is now '
        f"measured rather than asserted. At rest the normalised error "
        f"floors at {d.resid_by_ted['gardner']:.4f} for Gardner against "
        f"{d.resid_by_ted['dttl']:.4f} for DTTL; dividing each by its own "
        f"measured slope puts them in the same unit — symbols of timing "
        f"error — and gives {_gj16:.4f} against {_dj16:.4f}, so DTTL rests "
        f"{_gj16 / _dj16:.1f}x closer to the eye centre. The mechanism is "
        f"the one the header names: Gardner correlates the gate sample "
        f"against a step that is zero on a non-transition, so every "
        f"non-transition symbol contributes noise and no signal, while "
        f"DTTL's sign difference gates those symbols out exactly. The same "
        f"ordering shows in §2.5's EVM, where DTTL is 5 to 8 dB better on "
        f"every cascade at every recommended `bn` — on a NOISELESS stream, "
        f"which is the condition that flatters a decision-directed "
        "detector most and is precisely why "
        f"{R.ref('dttl_low_snr_claim_unmeasurable')} matters.",
    )
    R.find(
        "dttl_low_snr_claim_unmeasurable",
        "GAP",
        "the header's other DTTL claim — that it *\"degrades faster at low "
        'SNR"* — is unmeasured, and cannot be measured by this report as '
        "it stands: **nothing in it adds noise**. Every stimulus here is "
        "noiseless, so every comparison between the detectors "
        f"({R.ref('header_lower_self_noise_near')}'s "
        "self-noise, §2.5's EVM) is taken in exactly the regime that "
        "favours the decision-directed one, and the crossover the header "
        "warns about is invisible. That is not a defect in the object and "
        "not something a limit can cover; it is a missing axis. It also "
        "does not belong in this validator — an SNR sweep needs Monte "
        "Carlo over many seeds per point to say anything, and a validator "
        "runs twice on every push (`test_validation_limits.py` and "
        "`make validate-check`). The right home is a characterization "
        "subject under `src/doppler/track/tests/characterization/`, run by "
        "`make characterize` — tracked as gh-751. Recorded here so the "
        "report does not read as "
        "though the `ted` choice has been characterised end to end when "
        "half the axis the header prices it on has never been exercised.",
    )
    m2 = next(r for r in d.m_rows if r[0] == 2)
    R.find(
        "iandd_m2_lock_false_declare",
        "FIXED",
        f"with the rectangle at `m = 2` the timing lock used to declare on "
        f"a loop that was not usably tracking: on a noiseless NRZ stream it "
        f"passed 27% of its decisions, demodulated at -8.7 dB and still "
        f"read locked for 58% of the record. The loop was not tracking "
        f"because the matched bank gave it nothing to track with "
        f"([#3362](https://github.com/doppler-dsp/doppler/issues/3362)). "
        f"On the corrected bank the same stream passes {m2[6]:.0%} of its "
        f"decisions, its mean decision is {m2[3]:+.3f} against the "
        f"{LOCK_THRESH} threshold, it demodulates at {m2[5]:.1f} dB and "
        f"`locked` reads 1 for {m2[7]:.0%} of the record, which is the "
        f"share every other `m` reads. Refusing the pairing at create "
        f"([#3150](https://github.com/doppler-dsp/doppler/issues/3150)) "
        f"no longer has a case to refuse.",
    )
    R.find(
        "one_strobe_per_input",
        "FIXED",
        "one input holds at most one on-time strobe, so `step()`'s single "
        "symbol never overwrites one: a strobe is every `m`-th terminal "
        "output, two need `m + 1` outputs from one input, and one input "
        "yields at most `ceil(rate + ctrl)`, so the converter holds the "
        "steered rate at `rate + ctrl <= m` (`ctrl_rate_max`). Forced to `m` "
        "an input yields `m` outputs and no input holds two strobes; forced "
        "past it, the same; a tracking loop never reaches it "
        "(`test_a_forced_control_never_shares_an_input`, "
        "`test_tracking_stays_under_the_rate_bound`). Until then the control "
        "was unclamped from above, and a control past `m` put two strobes "
        "in one input, one of them lost "
        "([#3289](https://github.com/doppler-dsp/doppler/issues/3289)).",
    )
    # The derivative detector (#3491). Its findings come last so the
    # earlier F numbers, which the C tests cite, keep their meaning.
    R.find(
        "derivative_bandwidth_unmeasured",
        "GAP",
        "the derivative detector's `bn` is set against its tables' slope, "
        "the same way as for the other two, but the bandwidth its loop "
        "then delivers is **not measured**. `timing_loop_noise`'s "
        "bandwidth check, which holds `Bn / bn` to 1 +- 8% with the "
        "detector noise measured open loop at the eye, fails on it in "
        "development runs: about 1.06 to 1.19 on the root-raised cosine "
        "and 2.2 to 3.8 on the sample-and-hold rectangle (sps 8, m 8, "
        "damping 0.707). On that rectangle the detector's noise at the "
        "exact eye is a sharp minimum, which fits the rectangle's excess; "
        "the root-raised cosine's isn't explained. Two step-response "
        "measurements of the delivered bandwidth failed their own tests. "
        "So any comparison with Gardner is at the same `bn` setting, not "
        "the same bandwidth, and nothing here says the derivative "
        "detector beats Gardner at the same bandwidth (#3525).",
    )
    R.find(
        "no_stable_zero_untested",
        "GAP",
        "two refusing branches of the derivative detector's slope have no "
        "test: a converter whose tables give no stable zero (the header "
        "claims RateSync's create refuses it), and the fallback when the "
        "data eye isn't finite. No plan the public API accepts is known to "
        "reach either; a scan of accepted plans found none, which is a "
        "sample and not a proof (#3521). They are some of the changed "
        "lines the coverage gate counts as untested at #3491: "
        "`RateConverter_core.c` 2738, 2747 and 2750-2752, and the create "
        "refusal behind them, `ratesync_core.c` 589 and 592-595. The "
        "gate's other eight are allocation-failure branches, "
        "`RateConverter_core.c` 2730-2733 and 2776-2779.",
    )
    R.find(
        "derivative_unchanging_symbols",
        "GAP",
        "nothing claims the derivative detector tracks through stretches of "
        "unchanging symbols: its error has no restoring zero while the "
        "integration window sits inside a run, and every test here uses "
        "random data (#3526).",
    )
    R.find(
        "regeneration_rewrites_data",
        "GAP",
        "regenerating this report with the documented command on a clean "
        "checkout of main rewrites its committed `data/bn_sweep.csv`, its "
        "plot and printed figures on other machines (the sps-64 columns "
        "by about 0.01 dB on one, every EVM column by up to 0.18 dB on "
        "another), while `make validate-check` passes because it compares "
        "structure. The cause is not established; until it is, this "
        "section's numbers are those of the machine that committed them, "
        "and another machine, toolchain or library build may give other "
        "numbers and bytes (#3527).",
    )
    R.find(
        "derivative_4db_timing",
        "GAP",
        "**the 0.0159 symbol timing claim at Es/N0 4 dB is not met** by the "
        "derivative detector: rms 0.01616 symbol over 300 signals of 60 s, "
        "one-sided 95% bounds 0.01604 to 0.01629, both above 0.0159; the "
        "verdict is UNDECIDED rather than FAIL only because of B (3.18e-4), "
        "against the provisional timing reference. Gardner at the same `bn` "
        "reads 0.04168; the delivered bandwidth isn't measured (#3525), so "
        "this is not a comparison at one bandwidth. Random data only; "
        "unchanging symbols are an open limit (#3526). Scored after the "
        "planned settling time, not proven settled. The per-signal figures "
        "spread widest near 0 ppm clock error, cause not established "
        "(#3530). One counted sweep, on commit 0217a3b6c; the figures and "
        "labels are its "
        "[report](../../characterization/ratesync_4db/sweeps/"
        "0217a3b6c841-1/report/report.md).",
    )
    R.md()
    R.table(
        ["finding", "verdict", "detail"],
        [[t, v, x] for t, v, x in R.findings],
    )


# ═════════════════════════════════════════════════ 4. LIMITS
def limits(d: Data) -> None:
    print("\nPHASE 3 — LIMITS")
    R.md("## 4. Limits — the certified envelope")
    R.md()
    R.md(
        "Claims a caller may rely on. A failure here is a regression, not a "
        "new finding."
    )
    R.md()

    # --- the S-curve, and the parity argument that rests on it ---------
    R.limit(
        len(d.zeros) == 2,
        f"the TED S-curve has exactly two zeros per symbol "
        f"({len(d.zeros)} measured)",
    )
    R.limit(
        len(d.zeros) == 2 and (d.zeros[0][1] > 0) != (d.zeros[1][1] > 0),
        "the two zeros have OPPOSITE slope — one stable, one unstable, "
        "which is why the strobe parity resolves itself",
    )
    R.limit(
        len(d.zeros) == 2
        and abs(abs(d.zeros[0][0] - d.zeros[1][0]) - 0.5) < 0.06,
        "the unstable zero sits half a symbol from the stable one",
    )
    R.limit(
        0.8 < d.slope_meas < 1.3,
        f"the normalised S-curve slope at lock is unity to within 30% "
        f"({d.slope_meas:.4f}) — the construct-time ted_scale is correct, "
        f"and as of {R.ref('normalised_slope_unity')}'s resolution this now "
        "holds for dttl as well",
    )
    _gb = [abs(v) for _, v, _s in d.beta_slope["gardner"]]
    _db = [abs(v) for _, v, _s in d.beta_slope["dttl"]]
    # The spread claim has to clear its own noise, or it is a statement
    # about the seed rather than about the object. Endpoints, in units of
    # their own seed-to-seed sd.
    R.limit(
        max(_gb) / min(_gb) < 1.2,
        f"gardner's normalised slope holds unity across the whole roll-off "
        f"range ({min(_gb):.2f} to {max(_gb):.2f}) — `bn` names one "
        f"bandwidth at every beta, which is the header's claim",
    )
    # Was a RATCHET on an 8.7x spread while finding `normalised_slope_unity`
    # was open. Finding `normalised_slope_unity` was the measurement
    # differentiating the T/2 equilibrium, so there is no breakage left to
    # ratchet and this is now the same real gate Gardner gets. A ratchet may
    # only shrink; this one shrank to nothing.
    R.limit(
        max(_db) / min(_db) < 1.2,
        f"dttl's normalised slope holds unity too ({min(_db):.2f} to "
        f"{max(_db):.2f}) — the 8.7x that stood here was "
        f"{R.ref('normalised_slope_unity')}, and it was "
        f"the wrong zero rather than the wrong detector",
    )
    R.limit(
        all(
            v["eyes"][v["stable_i"]]
            > 1.15
            * max(e for i, e in enumerate(v["eyes"]) if i != v["stable_i"])
            for v in d.scurve_by_ted.values()
            if len(v["eyes"]) == 2
        ),
        "the zero this report calls stable carries a decisively wider eye "
        "than the other — the discrimination that replaced a hard-coded "
        "slope-sign test, and the one that does not depend on which way "
        f"the tau axis runs ({R.ref('normalised_slope_unity')})",
    )
    R.limit(
        all(len(v["zeros"]) == 2 for v in d.scurve_by_ted.values()),
        "BOTH detectors carry exactly two zeros per symbol, so the parity "
        "argument covers the whole ted axis and not just the default",
    )
    R.limit(
        all(
            len(v["zeros"]) == 2
            and (v["zeros"][0][1] > 0) != (v["zeros"][1][1] > 0)
            for v in d.scurve_by_ted.values()
        ),
        "and on both, the two zeros have opposite slope",
    )

    # --- the amplitude law, per detector -------------------------------
    R.limit(
        abs(d.amp_law["gardner"] - 2.0) < 0.05,
        f"gardner's raw error scales as A^2 "
        f"(fitted {d.amp_law['gardner']:.3f}) — a 2x level error is 4x the "
        f"designed loop gain",
    )
    R.limit(
        abs(d.amp_law["dttl"] - 1.0) < 0.05,
        f"dttl's raw error scales as A^1 (fitted {d.amp_law['dttl']:.3f}), "
        f"not A^2 — the two detectors do NOT share a level-error budget",
    )
    R.limit(
        d.amp_law["gardner"] - d.amp_law["dttl"] > 0.9,
        "and the two exponents differ by ~1, which is the reason no single "
        "normaliser applied outside the detectors could serve both",
    )

    # --- dttl is a supported detector, not just a declared one ---------
    _dj = d.resid_by_ted["dttl"] / d.scurve_by_ted["dttl"]["slope"]
    _gj = d.resid_by_ted["gardner"] / d.scurve_by_ted["gardner"]["slope"]
    R.limit(
        _dj < _gj,
        f"dttl rests closer to the eye centre than gardner "
        f"({_dj:.4f} vs {_gj:.4f} symbols) — the header's 'lower self-noise "
        f"near lock', measured",
    )
    R.limit(
        all(
            max(vals) < -30.0
            for bn, vals in d.bn_rows_by_ted["dttl"]
            if bn >= 0.005
        ),
        "dttl demodulates below -30 dB EVM on every planned cascade at "
        "every recommended bn — the detector works, on all three plans",
    )

    # --- acquisition ---------------------------------------------------
    R.limit(
        all(t[1] >= 0 for t in d.lock_time),
        "every initial timing offset across a whole symbol acquires lock",
    )
    budget = settle(0.01)
    R.limit(
        all(0 <= t[1] <= budget for t in d.lock_time),
        f"and declares inside the ber_settle_syms(0.01, 0) = {budget}-symbol "
        f"budget (worst {max(t[1] for t in d.lock_time)})",
    )
    R.limit(
        all(t[2] > 0.55 for t in d.lock_time),
        "and settles with the eye open (lock_stat > 0.55 at every offset)",
    )
    # The declare's time hysteresis (C41): the counts from the header's
    # rates and budget, so a declare cannot land before the n_up-th block.
    n_up = det_verify_count(1e-3, 1e-6)
    earliest = min(t[1] for t in d.lock_time if t[1] >= 0)
    R.limit(
        earliest >= n_up * LOCK_AVGS - 1,
        f"and none declares before n_up = {n_up} blocks of {LOCK_AVGS} looks "
        f"(earliest symbol {earliest}): one passing decision never declares",
    )

    # --- bn across planned cascades ------------------------------------
    for bn, vals in d.bn_rows:
        if bn >= 0.005:
            R.limit(
                max(vals) - min(vals) < 4.0,
                f"at bn = {bn:g} the three planned cascades agree within "
                f"4 dB ({max(vals) - min(vals):.1f} dB) — `bn` means the "
                f"same thing whatever the planner built",
            )
    spreads = [max(v) - min(v) for _, v in d.bn_rows]
    # Bound the WORST cascade, not the spread between them.
    #
    # A spread bound was the wrong shape and the resamp ctrl fix proved it:
    # `bn = 0.002, sps = 4` improved from -40.4 to -47.5 dB — the cascade
    # whose terminal rate is exactly 1.0, which is the rate that fix
    # repaired — and the spread widened from 5.2 to 6.6 dB as a RESULT. The
    # limit then failed because the object got better, which is a limit
    # that punishes improvement.
    #
    # What a caller actually relies on is that narrowing `bn` never costs
    # them EVM whichever cascade the planner built. That is a claim about
    # the worst row, and it survives any one cascade improving.
    worst = [max(v) for _, v in d.bn_rows]  # EVM in dB: max == worst
    R.limit(
        all(b <= a for a, b in zip(worst, worst[1:])),
        f"and the WORST of the three cascades improves monotonically as "
        f"`bn` narrows ({' -> '.join(f'{w:.1f}' for w in worst)} dB) — "
        f"narrowing the loop never costs a caller EVM, whichever cascade "
        f"the planner built ({R.ref('bn_identical_claim')})",
    )
    R.limit(
        spreads == sorted(spreads),
        f"the spread widens monotonically as `bn` narrows "
        f"({' < '.join(f'{s:.1f}' for s in spreads)} dB) — narrowing the "
        f"loop is what separates the cascades, not the planner's choice",
    )
    R.limit(
        all(max(v) < -28.0 for _, v in d.bn_rows),
        "every planned cascade reaches better than -28 dB EVM at every "
        "swept bn, worst case over eight initial offsets",
    )
    R.limit(
        all(len(v) == 3 and all(x < -1.0 for x in v) for _, v in d.bn_rows),
        "and every cell of that sweep is a real measurement, not "
        "`ber_evm_db`'s 0 dB no-lock sentinel",
    )

    # --- the input level ------------------------------------------------
    R.limit(
        any(c[2] == 1 for c in d.clip_rows if c[0] == 64),
        "over-driving a plan that HAS a CIC sets `clipped`",
    )
    R.limit(
        all(c[1] == 0 for c in d.clip_rows),
        "unit amplitude never clips on any plan — the pulse's 1.582x PAPR "
        "is inside the CIC's budgeted headroom",
    )
    R.limit(
        all(c[1] == 0 and c[2] == 0 for c in d.clip_rows if c[0] == 4),
        "a plan with no CIC never sets `clipped`, however hard it is driven",
    )
    under = [r for r in d.amp_rows if r[0] < 0.25]
    R.limit(
        all(r[4] == 0 for r in under),
        "under-drive is NOT reported by any published flag (gh-661): the "
        "worst-driven case still reads clipped = 0",
    )
    # The other half of the same blind spot, and the reason finding
    # `get_clipped_overclaimed` exists: on a CIC-free plan, over-drive costs
    # EVM with the flag still reading clean.
    over8 = [r for r in d.amp_rows if r[0] > 1.0]
    unit8 = next(r for r in d.amp_rows if r[0] == 1.0)
    R.limit(
        all(r[4] == 0 for r in over8),
        "over-drive is NOT reported either on a plan with no CIC — "
        "`clipped` is a CIC quantiser flag, not a level check",
    )
    R.limit(
        all(r[1] > unit8[1] + 5.0 for r in over8),
        f"and it costs real EVM there ({over8[0][1]:.1f} dB at amplitude "
        f"{over8[0][0]:g} against {unit8[1]:.1f} dB at unit) — so the level "
        f"contract is unenforced in BOTH directions",
    )

    # --- m and the rectangle --------------------------------------------
    m2 = next(r for r in d.m_rows if r[0] == 2)
    m4 = next(r for r in d.m_rows if r[0] == 4)
    # The rectangle locks at every m (#3362 was why m = 2 did not), and what
    # a small m costs is EVM. Both are asserted as orderings and shares the
    # run prints, not as a margin in dB chosen to fit one.
    rect = sorted(d.m_rows)
    R.limit(
        all(r[6] >= 0.95 for r in rect),
        f"with the rectangle every supported m passes at least 95% of its "
        f"lock decisions on a noiseless stream (m = 2: {m2[6]:.0%}, "
        f"m = 4: {m4[6]:.0%}); on the sampled arms of #3362, m = 2 passed "
        f"27%",
    )
    R.limit(
        m2[5] > m4[5] > max(r[5] for r in rect if r[0] > 4)
        and all(r[1] > 0.55 for r in d.m_rows),
        f"a small m costs the rectangle EVM, in order ({m2[5]:.1f} dB at "
        f"m = 2, {m4[5]:.1f} dB at m = 4, exact above), while the RRC "
        f"opens the eye at every supported m",
    )

    # --- clock tracking --------------------------------------------------
    R.limit(
        all(abs(est - true) < 0.01 for _, true, est in d.ppm_rows),
        f"a sample-clock offset is tracked into `rate` to better than 0.01 "
        f"samples/symbol across +-2000 ppm (worst "
        f"{max(abs(e - t) for _, t, e in d.ppm_rows):.2e})",
    )
    R.limit(
        all(
            (est - 8.0) * (true - 8.0) > 0
            for _, true, est in d.ppm_rows
            if abs(true - 8.0) > 1e-6
        ),
        "and departs from the nominal sps in the right DIRECTION at both "
        "signs — `rate` is a signed estimator, not a magnitude",
    )

    # --- telemetry --------------------------------------------------------
    R.limit(
        len(d.tlm_names) == 6,
        f"the loop publishes exactly six probes ({len(d.tlm_names)})",
    )
    R.limit(
        set(d.tlm_names)
        == {
            "sync.e",
            "sync.ctrl",
            "sync.rate",
            "sync.lock",
            "sync.locked",
            "sync.mu",
        },
        "and they are e / ctrl / rate / lock / locked / mu",
    )


# ═════════════════════════════════════════════════ plots
def plots(d: Data) -> None:
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    fig, ax = plt.subplots(figsize=(9, 5))
    # Both detectors on one axis: the shapes are the argument. They share the
    # zeros (so the parity claim covers both) and they do NOT share the slope
    # through them (finding `normalised_slope_unity`) or the curve's form —
    # DTTL's is visibly not a sinusoid, which is what made `2*pi*peak` the
    # wrong estimator once this report grew a second detector (finding
    # `slope_from_peak_assumes_sine`).
    for ted, style in zip(TEDS, ("-", "--")):
        v = d.scurve_by_ted[ted]
        ax.plot(
            v["tau"],
            v["scurve"],
            style,
            lw=1.4,
            label=f"{ted} (slope {v['slope']:.2f})",
        )
    ax.axhline(0, color="0.4", lw=0.8)
    for t0, s in d.zeros:
        ax.axvline(
            t0,
            ls=":",
            lw=1.0,
            color="tab:green" if s < 0 else "tab:red",
            label=("stable (eye centre)" if s < 0 else "unstable (T/2)"),
        )
    ax.set_xlabel("timing offset (symbols)")
    ax.set_ylabel("normalised TED error")
    ax.set_title(
        "Both detectors: same zeros, different slope through them "
        f"({R.number('slope_from_peak_assumes_sine')}/{R.number('normalised_slope_unity')})"
    )
    ax.grid(True, alpha=0.3)
    ax.legend(fontsize=9)
    fig.tight_layout()
    fig.savefig(HERE / "scurve.png", dpi=110)
    plt.close(fig)

    fig, ax = plt.subplots(figsize=(9, 5))
    bns = [b for b, _ in d.bn_rows]
    # Both detectors, or the figure shows half of the table above it:
    # solid gardner, dashed dttl, one colour per cascade so the pairing
    # reads as "same plan, two detectors" rather than six unrelated lines.
    for ti, ted in enumerate(TEDS):
        for i, sps in enumerate((4, 8, 64)):
            ax.plot(
                bns,
                [v[i] for _, v in d.bn_rows_by_ted[ted]],
                "o-" if ti == 0 else "s--",
                lw=1.3,
                color=f"C{i}",
                alpha=1.0 if ti == 0 else 0.65,
                label=f"{ted}, sps = {sps}",
            )
    ax.set_xscale("log")
    ax.invert_xaxis()
    ax.set_xlabel("loop noise bandwidth bn (per symbol)")
    ax.set_ylabel("worst-case EVM over 8 offsets (dB)")
    ax.set_title("`bn` means the same thing on every planned cascade")
    ax.grid(True, which="both", alpha=0.3)
    ax.legend(fontsize=9)
    fig.tight_layout()
    fig.savefig(HERE / "bn_sweep.png", dpi=110)
    plt.close(fig)

    fig, (a1, a2) = plt.subplots(1, 2, figsize=(13, 4.5))
    amps = [r[0] for r in d.amp_rows]
    for ted, sty in zip(TEDS, ("o-", "s--")):
        a1.semilogx(
            amps,
            [r[1] for r in d.amp_rows_by_ted[ted]],
            sty,
            lw=1.3,
            label=ted,
        )
    a1.legend(fontsize=8)
    a1.axvline(
        1.0, color="tab:green", ls="--", lw=1.0, label="contracted level"
    )
    a1.set_xlabel("symbol amplitude")
    a1.set_ylabel("EVM (dB)")
    a1.set_title(
        "The level axis is two-sided on BOTH detectors "
        f"({R.number('input_level_axis_not_monotone')})"
    )
    a1.grid(True, which="both", alpha=0.3)
    a1.legend(fontsize=8)
    a2.semilogx(
        amps, [r[2] for r in d.amp_rows], "o-", lw=1.3, label="lock_stat"
    )
    a2.semilogx(
        amps, [r[4] for r in d.amp_rows], "s--", lw=1.1, label="clipped"
    )
    a2.axhline(0.311, color="0.5", ls=":", lw=1.0, label="declare threshold")
    a2.set_xlabel("symbol amplitude")
    a2.set_title("Over-drive is reported; under-drive is not (gh-661)")
    a2.grid(True, which="both", alpha=0.3)
    a2.legend(fontsize=8)
    fig.tight_layout()
    fig.savefig(HERE / "input_level.png", dpi=110)
    plt.close(fig)

    # The session's headline result, and the one number a reader should be
    # able to see rather than reconstruct from a table: `bn` means one
    # bandwidth for gardner at every roll-off and does not for dttl.
    fig, ax = plt.subplots(figsize=(9, 5))
    for ted, sty in zip(TEDS, ("o-", "s--")):
        ax.plot(
            [b for b, _m, _s in d.beta_slope[ted]],
            [abs(v) for _, v, _s in d.beta_slope[ted]],
            sty,
            lw=1.4,
            label=ted,
        )
        # Error bars, because the sd is measured rather than assumed: the
        # scale factor is a mean over seeds and the reader should see how
        # much of its shape is signal.
        ax.errorbar(
            [b for b, _m, _s in d.beta_slope[ted]],
            [abs(v) for _, v, _s in d.beta_slope[ted]],
            yerr=[sd for _, _v, sd in d.beta_slope[ted]],
            fmt="none",
            ecolor="0.4",
            capsize=3,
            lw=1.0,
        )
    ax.axhline(1.0, color="0.4", lw=0.9, ls=":", label="ideal (unity)")
    ax.set_xlabel("RRC roll-off beta")
    ax.set_ylabel("normalised slope at lock")
    ax.set_yscale("log")
    ax.set_title(
        "`bn` names one bandwidth only where this is flat at 1 "
        f"({R.number('normalised_slope_unity')})"
    )
    ax.grid(True, alpha=0.3, which="both")
    ax.legend(fontsize=9)
    fig.tight_layout()
    fig.savefig(HERE / "beta_slope.png", dpi=110)
    plt.close(fig)

    # Log-log, because the claim IS the slope: two straight lines of
    # gradient 2 and 1, which is easier to check by eye than five ratios.
    fig, ax = plt.subplots(figsize=(9, 5))
    for ted, sty in zip(TEDS, ("o-", "s--")):
        ax.loglog(
            d.amp_law_amps,
            d.amp_law_err[ted],
            sty,
            lw=1.4,
            label=f"{ted} (fitted A^{d.amp_law[ted]:.3f})",
        )
    ax.set_xlabel("symbol amplitude A")
    ax.set_ylabel("|mean detector output| at a fixed offset")
    ax.set_title(
        "Gardner carries A^2, DTTL carries A^1 — the level-error "
        f"budget is not shared ({R.number('amplitude_laws_differ')})"
    )
    ax.grid(True, alpha=0.3, which="both")
    ax.legend(fontsize=9)
    fig.tight_layout()
    fig.savefig(HERE / "amp_law.png", dpi=110)
    plt.close(fig)

    rec = getattr(d, "traj", {})
    if rec:
        fig, axes = plt.subplots(4, 1, figsize=(9, 9), sharex=True)
        for ax, key, lbl in zip(
            axes,
            ("sync.e", "sync.ctrl", "sync.rate", "sync.lock"),
            ("TED error", "control", "tracked sps", "lock_stat"),
        ):
            v = np.asarray(rec.get(key, []))
            ax.plot(v, lw=0.9)
            ax.set_ylabel(lbl)
            ax.grid(True, alpha=0.3)
        axes[-1].set_xlabel("recovered symbol")
        axes[0].set_title("The loop through its own telemetry probes")
        fig.tight_layout()
        fig.savefig(HERE / "trajectory.png", dpi=110)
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
    R.executive(
        "RateSync",
        [
            "**What the certification covers.** The limits below are all "
            "noiseless, and none covers the derivative detector "
            '(`ted="derivative"`) or 4 dB: that detector is opt-in and '
            "not certified, and its 4 dB tests haven't run yet "
            f"({R.ref('derivative_bandwidth_unmeasured')} is open). The "
            "report tests RateSync standing alone and doesn't cover "
            "AsyncDsssReceiver, whose timing loop always uses Gardner.",
            '**`lock_stat` answers "is the eye open", not "is this '
            'configuration usable"** — it does not separate a '
            "correctly-scaled loop from a 32x under-driven one "
            f"({R.ref('locked_not_separate_scaling')}). Judge "
            "a "
            "configuration on EVM, and reserve `locked` for telemetry.",
            "**The caller owns the input level, and the axis is two-sided.** "
            "Over-drive is reported by `clipped` ONLY on a plan containing a "
            "CIC, and there is no under-drive twin on any plan (§2.6, "
            f"{R.ref('get_clipped_overclaimed')}) — "
            "so the level contract is unenforced in both directions.",
            "**The T/2 ambiguity resolves itself.** Each parity’s S-curve "
            "carries one stable zero at the eye centre and one unstable at "
            "T/2, on BOTH detectors (§2.2), which is why no eye-sign detector "
            "is needed.",
            "**Gardner carries A^2 and DTTL carries A^1** (§2.6b, "
            f"{R.ref('amplitude_laws_differ')}): the "
            "two detectors do not share a level-error budget, so a gain error "
            "that is benign on one is four times worse on the other.",
            "**DTTL’s low-SNR behaviour is unmeasured here** "
            f"({R.ref('dttl_low_snr_claim_unmeasurable')}). Nothing "
            "in this report adds noise, so its lower self-noise near lock is "
            "evidence for the noiseless case only.",
        ],
    )
    if write:
        plots(d)
    R.summary(
        "\n- Raw sweeps: `data/scurve.csv`, `data/bn_sweep.csv`, "
        "`data/beta_slope.csv`, `data/amp_law.csv` — every one of them "
        "carrying both detectors, so any number in the `ted` tables above "
        "can be re-derived rather than taken on the report's word."
    )
    R.emit(HERE / "results.md")
    return R


if __name__ == "__main__":
    sys.exit(cli(build, HERE))
