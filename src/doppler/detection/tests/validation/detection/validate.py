"""Certify `doppler.detection` — the sizing helpers every detector shares.

Run:  python -m doppler.detection.tests.validation.detection.validate
      make validate          (regenerates every report)
      make validate-check    (fails if the committed report is stale)

The object is 19 pure functions across five statistical families
(`docs/design/detection.md` §2), all stateless, all bound. So this report has
no streams, no lock, no state round-trip — every measurement is either an
exact identity between two shipped functions, or a frequency measured against
a probability the module priced.

**Where the heavy measurement lives.** The models are checked against
Monte-Carlo, and resolving a 1e-4 tail needs millions of draws, which is not a
per-push cost. That sweep is the characterization subject
`models/`; this validator re-runs a coarse slice of it — enough to
prove each family is wired to the law it claims, not enough to see the tails.
The split is deliberate and the report says which numbers came from which.
"""

from __future__ import annotations

import math
import re
import sys
from dataclasses import dataclass, field
from pathlib import Path

import numpy as np

from doppler.ber import BerMeter
from doppler.detection import (
    det_dwell,
    det_dwell_gauss,
    det_dwell_power,
    det_ema_alpha,
    det_n_noncoh,
    det_pd,
    det_pd_noncoherent,
    det_pd_power,
    det_pfa_cell,
    det_q_inv,
    det_rate_interval,
    det_ratio_block_len,
    det_ratio_lock_len,
    det_ratio_pd,
    det_ratio_threshold,
    det_snr,
    det_snr_power,
    det_threshold,
    det_threshold_f,
    det_threshold_f_dof,
    det_threshold_gauss,
    det_threshold_noncoherent,
    det_threshold_power,
    det_verify_count,
    det_verify_delay,
    marcum_q,
)
from doppler.tests._repo import repo_root
from doppler.tests._validation_common import Report, cli, wilson

HERE = Path(__file__).resolve().parent
R = Report()

#: Records a marker length is counted over.
MARKER_TRIALS = 4000
SHORT_TRIALS = 1000  # at three quarters of the length: far from the limit
#: What each column of the marker table is: its name, m, and Es/N0 in dB
#: (None is no noise).
MARKER_COLUMNS = (
    ("BPSK, no noise", 2, None),
    ("BPSK at 4 dB", 2, 4.0),
    ("QPSK, no noise", 4, None),
)
#: Marker lengths by lags searched, one a column: what `--lengths` finds.
MARKER_LENGTHS = {
    7: (1149, 1443, 139),
    8: (608, 741, 100),
    16: (140, 171, 47),
    32: (83, 105, 33),
    64: (61, 82, 27),
    200: (46, 71, 24),
}

#: Draws for the coarse H0 slice. Resolves pfa=1e-2 to ~3 % relative, which
#: is enough to tell the five families apart (their thresholds differ by more
#: than 10 % at this pfa) and nowhere near enough to see a tail. The tails are
#: the characterization subject's job, and saying so is why this constant has
#: a comment rather than a bigger value.
N_DRAWS = 200_000
SEED = 20260824

PFAS = (1e-2, 1e-3, 1e-4, 1e-6)
LOOKS = (1, 2, 4, 8, 16)
DWELLS = (1, 4, 16, 64)


@dataclass
class Data:
    """Everything §3 and §4 read, measured once in §2."""

    h0_rows: list[list[str]] = field(default_factory=list)
    h0_worst_sigma: float = 0.0
    thr_growth_ok: bool = False
    thr_growth_rows: list[list[str]] = field(default_factory=list)
    f_rows: list[list[str]] = field(default_factory=list)
    f_ratio_16: float = 0.0
    f_ratio_monotone: bool = False
    est_quality_rows: list[list[str]] = field(default_factory=list)
    est_rel_16: float = 0.0
    lock_len: list[tuple[float, int, int, float, float]] = field(
        default_factory=list
    )
    sens_db_16: float = 0.0
    sens_db_halves: bool = False
    budget_rows: list[list[str]] = field(default_factory=list)
    budget_100_1e3: float = 0.0
    search_over_16: float = 0.0
    search_over_200: float = 0.0
    f_dof_closed_worst: float = 1.0
    f_dof_equal: bool = False
    #: Per width and column: the lower limit of the share placed at the
    #: stated length, and the upper limit at three quarters of it.
    marker: list[tuple[float, float]] = field(default_factory=list)
    marker_8psk: float = 0.0
    power_exact: bool = False
    power_worst: float = 0.0
    noncoh_reduces: bool = False
    inverse_worst: float = 0.0
    minimal_ok: bool = False
    bigrun_monotone_to: int = 0
    fail_closed_ok: bool = False
    verify_conservative: bool = False
    verify_gap: float = 0.0
    marcum_envelope_worst_sigma: float = 0.0
    thr_roundtrip_worst: float = 0.0
    power_thr_worst: float = 0.0
    q_inv_signed: bool = False
    gauss_scaling_ok: bool = False
    ema_worst: float = 0.0
    pd_is_pfa_worst: float = 0.0
    quadruple_db_worst: float = 0.0
    marcum_special_ok: bool = False
    #: Of 95 % intervals on a rate: the least and greatest mean coverage over
    #: the trial counts, and the normal approximation's least.
    rate_cover: tuple[float, float] = (0.0, 1.0)
    rate_cover_normal: float = 1.0


def _rng(tag: int) -> np.random.Generator:
    return np.random.default_rng(SEED + tag)


def _se(p_hat: float, n: int) -> float:
    return float(np.sqrt(max(p_hat, 1.0 / n) * (1.0 - p_hat) / n))


def _csv(path: Path, header: str, rows: list[list[float]]) -> None:
    # A limits-only run (the pytest path, `build(write=False)`) has no
    # report for the CSV to support, and must not write into the repo.
    if not R.write:
        return
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("w", encoding="utf-8") as fh:
        fh.write(header + "\n")
        for r in rows:
            fh.write(",".join(f"{v:.10g}" for v in r) + "\n")


# ── 1. the object ─────────────────────────────────────────────────────


def section_object() -> None:
    R.md("## 1. The object — five laws behind one prefix")
    R.md()
    R.md(
        "`doppler.detection`'s `det_*` helpers turn a statistic's null "
        "distribution into a threshold and an integration time. They are "
        "stateless, thread-safe, and shared by every object in the library "
        "that declares anything — `Correlator`, `LockDet`, `Dll`, "
        "`BurstDespreader`, `BerMeter`. A change here moves all of them at "
        "once, which is the reason this report exists."
    )
    R.md()
    R.md("Neither of these is restated here:")
    R.md()
    R.table(
        ["page", "owns"],
        [
            [
                "[`docs/design/detection.md`](../../../../../../docs/design/detection.md)",
                "why the five families exist, why they must not be crossed, "
                "and what each errs toward",
            ],
            [
                "`native/inc/doppler/detection/detection_core.h`",
                "the contract per function — the SSOT this report audits",
            ],
        ],
    )
    R.md("### 1.1 The claim inventory")
    R.md()
    R.md(
        "Step 1 of `docs/dev/contributing/validation.md`: every prose claim "
        "the header makes, and where it is pinned. `test_detection_core.c` "
        "is the C test; `test_detection.py` is the Python one. Three rows "
        "were **absent** in C when this certification began, and all three "
        "are load-bearing for `acq`."
    )
    R.md()
    R.table(
        ["header claim", "pinned where", "here"],
        [
            [
                "`Pfa = exp(-eta^2/2)` inverts exactly",
                "C, round-trip at 3 pfa values",
                "—",
            ],
            [
                "`Pd = Q_1(sqrt(2M)*snr, eta)`; `snr=0` gives Pfa",
                "C + Python",
                "§2.2",
            ],
            [
                "`det_dwell`/`det_snr` invert `det_pd`, minimally",
                "C, incl. the value one below failing",
                "§2.5",
            ],
            [
                "the non-coherent trio reduces to the coherent one at "
                "`n_noncoh = 1`",
                "**was Python only** — now C too",
                "§2.3",
            ],
            [
                "`det_threshold_noncoherent` solves "
                "`marcum_q(n, 0, eta) = pfa`",
                "**was Python only** — now C too",
                "§2.3",
            ],
            [
                "`det_n_noncoh` re-derives the threshold each step",
                "**was Python only** — now C too",
                "§2.3",
            ],
            [
                "the chi-square gate realizes 41x the priced pfa at n=16",
                "**was nowhere** — now C, and Monte-Carlo",
                "§2.4",
            ],
            [
                "the series converges across `a, b <= 15`",
                "**was nowhere** — now C, vs Monte-Carlo",
                "§2.6",
            ],
            [
                "envelope and power are the same detector",
                "C, at 4 grid points",
                "§2.2",
            ],
            [
                "`det_verify_count` is a conservative budget",
                "C, degenerate cases included",
                "§2.5",
            ],
            ["every helper fails closed on nonsense", "C", "§2.7"],
            [
                "the Pd model is unreliable past a few hundred looks "
                "(`correlator_core.h`)",
                "nowhere",
                "§2.3 — **contradicted**, "
                f"{R.ref('acq_core_states_twice_lines')}",
            ],
        ],
    )


# ── 2. characterisation ───────────────────────────────────────────────


def characterise() -> Data:
    d = Data()
    R.md("## 2. Characterisation")
    R.md()
    R.md("Measured behaviour. No verdicts — those are §3.")
    R.md()

    _sec_h0(d)
    _sec_coherent(d)
    _sec_noncoherent(d)
    _sec_fratio(d)
    _sec_search_floor(d)
    _sec_inverses(d)
    _sec_marcum(d)
    _sec_identities(d)
    _sec_boundaries(d)
    _sec_rate_interval(d)
    _sec_lock_len(d)
    return d


def _sec_h0(d: Data) -> None:
    R.md("### 2.1 Each family's threshold delivers the rate it was sold at")
    R.md()
    R.md(
        "Draw the null statistic each family claims, count exceedances of "
        "the threshold that family's helper returns, compare to the `pfa` "
        "asked for. `sigma` is the distance in standard errors of the "
        "measured frequency — under 3 the draw cannot tell the model from "
        "the truth. The 1e-6 row is reported and **not** asserted: at "
        f"{N_DRAWS:,} draws it expects 0.2 hits, so it is measuring the draw."
    )
    R.md()
    rows: list[list[str]] = []
    csv: list[list[float]] = []
    worst = 0.0
    tag = 0

    def cell(name: str, pfa: float, stat: np.ndarray, thr: float) -> None:
        nonlocal worst
        hit = float(np.mean(stat > thr))
        se = _se(hit, N_DRAWS)
        sig = abs(hit - pfa) / se
        if pfa >= 1e-4:
            worst = max(worst, sig)
        rows.append(
            [name, f"{pfa:.0e}", f"{thr:.4f}", f"{hit:.3e}", f"{sig:.1f}"]
        )
        csv.append([pfa, thr, hit, se, sig])

    for pfa in PFAS:
        r = _rng(tag := tag + 1)
        z = r.standard_normal(N_DRAWS) + 1j * r.standard_normal(N_DRAWS)
        cell("envelope · Rayleigh(1)", pfa, np.abs(z), det_threshold(pfa))

        r = _rng(tag := tag + 1)
        cell(
            "power · Exp(1)",
            pfa,
            r.exponential(1.0, N_DRAWS),
            det_threshold_power(pfa),
        )

        r = _rng(tag := tag + 1)
        cell(
            "gaussian · N(0,1)",
            pfa,
            r.standard_normal(N_DRAWS),
            det_q_inv(pfa),
        )

        r = _rng(tag := tag + 1)
        acc = np.zeros(N_DRAWS)
        for _ in range(4):
            z = r.standard_normal(N_DRAWS) + 1j * r.standard_normal(N_DRAWS)
            acc += np.abs(z) ** 2
        cell(
            "non-coherent · chi2(8)",
            pfa,
            np.sqrt(acc),
            det_threshold_noncoherent(pfa, 4),
        )

    R.table(["family", "pfa", "threshold", "measured", "sigma"], rows)
    _csv(
        HERE / "data" / "h0_rates.csv",
        "pfa,threshold,measured,stderr,sigma",
        csv,
    )
    d.h0_rows = rows
    d.h0_worst_sigma = worst
    R.md(
        f"Worst deviation over the resolved rows (pfa >= 1e-4): "
        f"**{worst:.1f} sigma**. Raw sweep: `data/h0_rates.csv`."
    )
    R.md()


def _sec_coherent(d: Data) -> None:
    R.md("### 2.2 Coherent depth is free — and power is the same detector")
    R.md()
    R.md(
        "Coherent integration raises the non-centrality to "
        "`a = sqrt(2M)*snr` and leaves the threshold alone: `det_threshold` "
        "depends on `pfa` and nothing else. Doubling `M` is a clean 3 dB, "
        "and it costs the detector nothing at the gate."
    )
    R.md()
    rows = []
    for dwell in DWELLS:
        snr = det_snr(dwell, 0.9, 1e-6)
        rows.append(
            [
                str(dwell),
                f"{snr:.4f}",
                f"{20 * np.log10(snr):+.2f}",
                f"{det_pd(snr, dwell, det_threshold(1e-6)):.4f}",
            ]
        )
    R.table(
        ["dwell", "snr for Pd=0.9", "dB", "Pd achieved"],
        rows,
    )
    R.md(
        "Each quadrupling of dwell buys 6.02 dB, exactly, because the "
        "non-centrality goes as `sqrt(M)` and nothing else moves."
    )
    R.md()

    worst = 0.0
    for pfa in PFAS:
        eta, p = det_threshold(pfa), det_threshold_power(pfa)
        for dwell in DWELLS:
            for snr in (0.1, 0.5, 1.0, 2.0):
                worst = max(
                    worst,
                    abs(
                        det_pd(snr, dwell, eta)
                        - det_pd_power(snr * snr, dwell, p)
                    ),
                )
    d.power_worst = worst
    d.power_exact = worst == 0.0
    R.md(
        f"The envelope and power families agree **exactly** — worst "
        f"`|det_pd - det_pd_power|` over a 64-point grid is `{worst:.1e}`, "
        f"not merely small. A power SNR `s` is an amplitude SNR `sqrt(s)` "
        f"and the Q_1 arguments are identical, so any difference at all "
        f"would mean one of them had grown its own arithmetic."
    )
    R.md()


def _sec_noncoherent(d: Data) -> None:
    R.md("### 2.3 Non-coherent looks are not free — the threshold moves")
    R.md()
    R.md(
        "Magnitude-squared accumulation survives the data-modulation sign "
        "flips a coherent sum cannot, but the H0 law widens from Rayleigh "
        "to chi2(2M) and the threshold grows with the look count. Some of "
        "the SNR bought is handed straight back, and this is why "
        "`det_n_noncoh` re-derives the threshold at every iteration rather "
        "than sizing against a fixed one."
    )
    R.md()
    rows = []
    prev = 0.0
    ok = True
    eta1 = det_threshold_noncoherent(1e-3, 1)
    for nc in LOOKS:
        eta = det_threshold_noncoherent(1e-3, nc)
        ok &= eta > prev
        rows.append(
            [
                str(nc),
                f"{eta:.4f}",
                f"{20 * np.log10(eta / eta1):+.2f}",
                f"{marcum_q(nc, 0.0, eta):.3e}",
            ]
        )
        prev = eta
    R.table(
        ["n_noncoh", "threshold", "dB vs 1 look", "marcum_q(n,0,eta)"],
        rows,
    )
    d.thr_growth_rows = rows
    d.thr_growth_ok = ok
    d.noncoh_reduces = det_threshold_noncoherent(1e-6, 1) == det_threshold(
        1e-6
    ) and det_pd_noncoherent(0.5, 8, 1, eta1) == det_pd(0.5, 8, eta1)
    R.md(
        "The last column is the threshold checked against the law it claims "
        "to solve, not against a literal: `marcum_q` is independently "
        "pinned, and every row returns the `pfa` that was asked for."
    )
    R.md()

    R.md("#### The model does not break where the tree says it does")
    R.md()
    R.md(
        '`correlator_core.h` states twice that this model is *"non-monotonic '
        "and "
        'unreliable past a few hundred looks"*, and bounds its search at '
        "`DP_CORRELATOR_N_NONCOH_SAFETY_CEILING = 256` on that basis. Swept "
        "out to "
        "1024 looks at pfa=1e-3, n_coh=16, snr=0.15, both the threshold and "
        "Pd increase at **every** step:"
    )
    R.md()
    big = []
    prev_eta, prev_pd, first_bad = 0.0, -1.0, 0
    for nc in (1, 16, 128, 256, 512, 1024):
        eta = det_threshold_noncoherent(1e-3, nc)
        pd = det_pd_noncoherent(0.15, 16, nc, eta)
        if (eta <= prev_eta or pd <= prev_pd) and not first_bad:
            first_bad = nc
        big.append([str(nc), f"{eta:.4f}", f"{pd:.6f}"])
        prev_eta, prev_pd = eta, pd
    R.table(["n_noncoh", "threshold", "Pd"], big)
    d.bigrun_monotone_to = 0 if first_bad else 1024
    R.md(
        "First non-monotonic look count: **none**. The characterization "
        "subject takes the accuracy half to Monte-Carlo and finds agreement "
        "within 0.2-0.6 sigma out to 512 looks. Recorded as "
        f"{R.ref('acq_core_states_twice_lines')}; the ceiling "
        "belongs to `acq`, so moving it is not this report's call."
    )
    R.md()


def _sec_lock_len(d: Data) -> None:
    R.md("### 2.10 A lock block a strong signal can hold")
    R.md()
    R.md(
        "`det_ratio_block_len` gives the shortest block that detects, which "
        "on a strong signal is a few terms, at a threshold a steady phase "
        "error can keep it under. `det_ratio_lock_len` also keeps "
        "the threshold at or below a level the caller names, 0.5 here. "
        "`pfa` is 1e-3, `pd` 0.99 and the jitter 0.005 rad^2."
    )
    R.md()
    rows = []
    for g in (1.0, 1.884, 2.397, 10.0, 100.0, 1000.0):
        b = det_ratio_block_len(g, 0.005, 1e-3, 0.99, 10**6)
        n = det_ratio_lock_len(g, 0.005, 1e-3, 0.99, 0.5, 10**6)
        t = det_ratio_threshold(1e-3, n)
        p = det_ratio_pd(n, 1e-3, g, 0.005)
        d.lock_len.append((g, b, n, t, p))
        rows.append(
            [
                f"{g:g}",
                str(b),
                f"{det_ratio_threshold(1e-3, b):.3f}",
                str(n),
                f"{t:.3f}",
                f"{p:.4f}",
            ]
        )
    R.table(
        [
            "SNR a term",
            "shortest that detects",
            "its threshold",
            "`det_ratio_lock_len`",
            "its threshold",
            "its Pd",
        ],
        rows,
    )


def _sec_fratio(d: Data) -> None:
    R.md("### 2.4 A threshold on an estimated reference, and how good it is")
    R.md()
    R.md(
        "Every family above prices a statistic normalised by a **known** "
        "noise power. `BurstDespreader` has one burst and estimates the "
        "noise from it — `sum Im^2` against `sum Re^2` — so its exact H0 "
        "law is `R^2 = n*F(n,n)`, whose tail is fatter."
    )
    R.md()
    R.md(
        "None of what follows is a defect. Estimating a reference from `n` "
        "samples means the threshold inherits that estimate's uncertainty; "
        "the only question worth asking is how much, and `det_threshold_f` "
        "exists because doppler already prices it. **How good the estimate "
        "is comes first, because everything else follows from it.** "
        "`sigma_hat^2 = sum Im^2 / n` is unbiased but not sharp: it is "
        "`sigma^2 * chi2(n)/n`, so its relative standard deviation is "
        "`sqrt(2/n)`."
    )
    R.md()
    q_rows = []
    for n in (4, 8, 16, 32, 64, 128):
        rel = float(np.sqrt(2.0 / n))
        q_rows.append(
            [str(n), f"{rel * 100:.1f}%", f"{10 * np.log10(1 + rel):.2f}"]
        )
        if n == 16:
            d.est_rel_16 = rel
    R.table(
        ["n", "1-sigma relative error on the noise estimate", "dB"], q_rows
    )
    d.est_quality_rows = q_rows
    R.md(
        f"At the sixteen prompts a short burst affords, the floor is known "
        f"to about {d.est_rel_16 * 100:.0f}% (1 sigma). Both numbers below "
        f"follow from that one."
    )
    R.md()
    R.md(
        "Because a ratio of two estimates is not a ratio to a constant, "
        "the difference lands in one of two places depending on which gate "
        "is used — and they are different quantities, which is why "
        '"costs 41x" is not a usable sentence. **Using the known-noise '
        "gate, the false-alarm rate moves.** `realized` is what that gate "
        "delivers, found by inverting `det_threshold_f` on its own "
        "quantile."
    )
    R.md()

    def realized(g: float, n: int) -> float:
        lo, hi = 1e-15, 0.9999
        for _ in range(200):
            mid = float(np.sqrt(lo * hi))
            if det_threshold_f(mid, n) > g:
                lo = mid
            else:
                hi = mid
        return float(np.sqrt(lo * hi))

    pfa = 1e-3
    rows, csv, ratios = [], [], []
    for n in (4, 8, 16, 32, 64):
        # Even n only: n // 2 would price chi2(n-1) otherwise. Asserted so
        # a later edit to this tuple cannot reintroduce the approximation.
        assert n % 2 == 0, f"the chi-square comparator needs even n, got {n}"
        eta = det_threshold_noncoherent(pfa, n // 2)
        g = eta * eta / n
        rp = realized(g, n)
        ratios.append(rp / pfa)
        rows.append(
            [
                str(n),
                f"{g:.4f}",
                f"{det_threshold_f(pfa, n):.4f}",
                f"{rp:.2e}",
                f"{rp / pfa:.1f}x",
            ]
        )
        csv.append([n, g, det_threshold_f(pfa, n), rp, rp / pfa])
    R.table(
        [
            "n",
            "chi2 gate (F units)",
            "correct F gate",
            "realized pfa",
            "ratio",
        ],
        rows,
    )
    _csv(
        HERE / "data" / "fratio_penalty.csv",
        "n,chi2_gate,f_gate,realized_pfa,ratio",
        csv,
    )
    d.f_rows = rows
    d.f_ratio_16 = ratios[2]
    d.f_ratio_monotone = all(a > b for a, b in zip(ratios, ratios[1:]))
    R.md(
        f"41 is a multiplier on the false-alarm **rate**, not a cost — "
        f"quoted as a cost it names no unit. It shrinks monotonically as "
        f"the estimate hardens ({ratios[0]:.0f}x to {ratios[-1]:.0f}x)."
    )
    R.md()
    R.md(
        "**Using `det_threshold_f`, the sensitivity moves instead.** Keep "
        "the rate you asked for and the same information shortfall lands "
        "in the threshold, in dB. This is the number a link budget uses."
    )
    R.md()
    srows, sdb = [], []
    for n in (4, 8, 16, 32, 64, 128):
        eta = det_threshold_noncoherent(pfa, n // 2)
        g_known = eta * eta / n
        g_f = det_threshold_f(pfa, n)
        db = float(10 * np.log10(g_f / g_known))
        sdb.append(db)
        srows.append([str(n), f"{g_known:.4f}", f"{g_f:.4f}", f"{db:.2f} dB"])
        if n == 16:
            d.sens_db_16 = db
    R.table(
        ["n", "known-noise gate", "correct F gate", "sensitivity given up"],
        srows,
    )
    # Doubling n tightens sqrt(2/n) by sqrt(2) and roughly halves the dB
    # cost -- the two prices are one quantity seen from two sides.
    d.sens_db_halves = all(0.4 < b / a < 0.75 for a, b in zip(sdb, sdb[1:]))
    R.md(
        "Both columns are `sqrt(2/n)` seen from two sides, which is why "
        "they fall together: doubling the prompts folded into the "
        "reference tightens the estimate by `sqrt(2)` and roughly halves "
        "the dB cost."
    )
    R.md()
    R.md("#### The number to budget")
    R.md()
    R.md(
        "The useful form of all of the above, indexed by the thing a "
        "caller actually knows — how many samples they can spare for the "
        "noise reference. Read off the row and add that much margin to "
        "the link budget."
    )
    R.md()
    brows = []
    for n in (8, 16, 32, 64, 100, 128, 256, 512, 1024):
        ne = n if n % 2 == 0 else n - 1
        cells = []
        for pf in (1e-2, 1e-3, 1e-6):
            eta = det_threshold_noncoherent(pf, ne // 2)
            db = float(
                10 * np.log10(det_threshold_f(pf, ne) / (eta * eta / ne))
            )
            cells.append(f"{db:.2f} dB")
            if n == 100 and pf == 1e-3:
                d.budget_100_1e3 = db
        brows.append([str(n), f"{np.sqrt(2.0 / n) * 100:.1f}%", *cells])
    R.table(
        [
            "samples in the noise estimate",
            "reference known to",
            "budget at pfa 1e-2",
            "1e-3",
            "1e-6",
        ],
        brows,
    )
    d.budget_rows = brows
    R.md(
        f"So: 100 samples of noise reference at `pfa = 1e-3` is "
        f"**{d.budget_100_1e3:.2f} dB** of extra margin, and a burst that "
        f"can only spare 16 pays {d.sens_db_16:.2f} dB. The penalty falls "
        f"faster than `1/sqrt(n)` at small `n` and approaches it from "
        f"above, so a fitted rule of thumb misleads exactly where the cost "
        f"is largest — read the row rather than scaling one."
    )
    R.md()
    R.md(
        "The tighter false-alarm budget is the expensive one: at "
        "`pfa = 1e-6` a 16-sample reference costs 6.15 dB against 2.27 dB "
        "at `pfa = 1e-2`, because the gate sits further into a tail whose "
        "shape is exactly what the estimate is uncertain about."
    )
    R.md()
    R.md(
        "**The comparator is derived, not fitted.** Under H0 a burst's `n` "
        "prompts give `sum Re^2 ~ s^2*chi2(n)` and `sum Im^2 ~ "
        "s^2*chi2(n)`, so `R^2 = n*F(n,n)`. A caller treating `sum Im^2/n` "
        "as exactly `s^2` believes `R^2 ~ chi2(n)` instead and gates at "
        "that quantile; `det_threshold_noncoherent(pfa, M)` solves "
        "`marcum_q(M,0,b) = pfa`, which is `P(chi2(2M) > b^2)`, so `2M = "
        "n` and the comparator is `M = n/2`. Pricing it at `(pfa, n)` "
        "gives 4.8x, which is equally plausible on sight — worth deriving "
        "rather than guessing."
    )
    R.md()
    R.md(
        "**Even `n` only, and the loop asserts it rather than relying on "
        "the sweep.** `n/2` is integer division and doppler cannot price a "
        "known-noise gate at odd degrees of freedom at all, so at odd `n` "
        "this returns the `chi2(n-1)` gate — the same value as `n-1` — and "
        "overstates the penalty by about a fifth (89x against a true 73.7x "
        "at n = 5). `det_threshold_f` has no such restriction, deliberately: "
        "a burst's prompt count is whatever the burst contained. Raw sweep: "
        "`data/fratio_penalty.csv`."
    )
    R.md()


def _sec_search_floor(d: Data) -> None:
    R.md("#### A search's floor, from its own other cells")
    R.md()
    R.md(
        "The same price where the reference is not the test's own twin: a "
        "search takes the largest of its cells over the mean of the others. "
        "`BerMeter.align()` does, over lags, with a guard of 3 either side "
        "of the peak. One correlation is 2 degrees of freedom where it is "
        "circular and 1 where it is real (BPSK), so the law is "
        "`F(d, d*N)` over `N` reference lags and the gate is "
        "`det_threshold_f_dof`. The rows are a whole search at 1e-6; "
        "`delivered` is what a gate that takes the floor as known gives."
    )
    R.md()
    rows, closed, over = [], [], {}
    for dof, kind in ((1, "BPSK"), (2, "QPSK, 8PSK")):
        for span in (7, 16, 64, 200):
            nl, n_ref = 2 * span + 1, 2 * span - 6
            cell = det_pfa_cell(1e-6, float(nl))
            known = det_q_inv(cell / 2) ** 2 if dof == 1 else -np.log(cell)
            gate = det_threshold_f_dof(cell, dof, dof * n_ref)
            lo, hi = cell, 0.5
            for _ in range(100):
                mid = float(np.sqrt(lo * hi))
                if det_threshold_f_dof(mid, dof, dof * n_ref) > known:
                    lo = mid
                else:
                    hi = mid
            got = 1.0 - (1.0 - lo) ** nl
            over[dof, span] = got / 1e-6
            rows.append(
                [
                    kind,
                    f"±{span}",
                    str(n_ref),
                    f"{known:.1f}",
                    f"{gate:.1f}",
                    f"{got:.1e}",
                    f"{10 * np.log10(gate / known):.2f} dB",
                ]
            )
            if dof == 2:
                exact = n_ref * (cell ** (-1.0 / n_ref) - 1.0)
                closed.append(abs(gate / exact - 1.0))
    R.table(
        [
            "symbols",
            "lags",
            "in the floor",
            "gate, floor known",
            "gate, F",
            "delivered, floor known",
            "sensitivity given up",
        ],
        rows,
    )
    d.search_over_16 = over[1, 16]
    d.search_over_200 = over[1, 200]
    d.f_dof_closed_worst = max(closed)
    d.f_dof_equal = all(
        det_threshold_f_dof(1e-3, n, n) == det_threshold_f(1e-3, n)
        for n in (1, 2, 15, 16, 64)
    )
    _marker_lengths(d)


def _marker_pass(
    m: int, span: int, length: int, trials: int, es_db: float | None
) -> int:
    """Records of random data that `BerMeter.align()` places, and rightly.

    Every trial is its own stretch of one long record, with its own marker
    and its own reference lags, so no two share a symbol.
    """
    rng = np.random.default_rng([3568, m, span, length])
    step = length + 2 * span + 1
    truth = rng.integers(0, m, step * trials).astype(np.uint8)
    rx = np.exp(2j * np.pi * truth / m)
    if es_db is not None:
        noise = rng.standard_normal((2, truth.size))
        rx += np.sqrt(0.5 * 10 ** (-es_db / 10)) * (noise[0] + 1j * noise[1])
    rx = rx.astype(np.complex64)
    met = BerMeter(m=m)
    met.set_truth(truth)
    good = 0
    for k in range(trials):
        met.align(
            rx, t0=k * step + span, n_marker=length, lag_span=span, pfa=1e-6
        )
        good += bool(met.align_ok and met.lag == 0)
    return good


def _shortest_marker(m: int, span: int, es_db: float | None) -> int:
    """The length 99 % of records pass at, by bisection."""
    lo, hi = 8, 4000
    while hi - lo > 1:
        mid = (lo + hi) // 2
        if _marker_pass(m, span, mid, MARKER_TRIALS, es_db) >= (
            0.99 * MARKER_TRIALS
        ):
            hi = mid
        else:
            lo = mid
    return hi


def _marker_lengths(d: Data) -> None:
    """The marker each search width needs, counted through the meter."""
    R.md(
        "**A narrow search needs a longer marker than its gate suggests.** A "
        "clean marker of `L` symbols stands `L` over its average floor, but "
        "each record's floor is an estimate of its own, and a rough one over "
        "few lags. These are the lengths, in symbols, at which about 99 in "
        "100 records of random data are placed by `BerMeter.align()` at 1e-6 "
        "(the guide includes this table from here; `validate.py --lengths` "
        "searches for them):"
    )
    R.md()
    R.md("<!-- --8<-- [start:marker-length] -->")
    R.md()
    R.table(
        ["lags searched", *(name for name, *_ in MARKER_COLUMNS)],
        [
            [f"±{span}", *(str(n) for n in lengths)]
            for span, lengths in MARKER_LENGTHS.items()
        ],
    )
    R.md("<!-- --8<-- [end:marker-length] -->")
    R.md()
    R.md(
        f"Counted over {MARKER_TRIALS} records each, and over {SHORT_TRIALS} "
        "at three quarters of the length, with 99 % intervals:"
    )
    R.md()
    rows = []
    for span, lengths in MARKER_LENGTHS.items():
        # zip(strict=True) is 3.10+; the floor is 3.9, so check by hand.
        assert len(lengths) == len(MARKER_COLUMNS), span
        for (name, m, es_db), n in zip(MARKER_COLUMNS, lengths):
            cells = []
            for length, trials in (
                (n, MARKER_TRIALS),
                (3 * n // 4, SHORT_TRIALS),
            ):
                k = _marker_pass(m, span, length, trials, es_db)
                lo, hi = wilson(k, trials, 0.99)
                cells.append((length, k / trials, lo, hi))
            d.marker.append((cells[0][2], cells[1][3]))
            rows.append(
                [f"±{span}", name]
                + [
                    f"{length}: {p:.3f} ({lo:.3f} to {hi:.3f})"
                    for length, p, lo, hi in cells
                ]
            )
    R.table(
        ["lags searched", "symbols", "placed", "placed at 3/4 of it"], rows
    )
    eight = [
        wilson(
            _marker_pass(8, span, lengths[-1], MARKER_TRIALS, None),
            MARKER_TRIALS,
            0.99,
        )[0]
        for span, lengths in MARKER_LENGTHS.items()
    ]
    d.marker_8psk = min(eight)
    R.md(
        "8PSK takes QPSK's lengths: the lower limit is at least "
        f"{d.marker_8psk:.3f} at every width."
    )
    R.md()


def _sec_inverses(d: Data) -> None:
    R.md("### 2.5 What inverts exactly, and what is a deliberate budget")
    R.md()
    worst = 0.0
    rows = []
    for dwell in (1, 4, 16, 64):
        for pd_min in (0.5, 0.9, 0.99):
            snr = det_snr(dwell, pd_min, 1e-6)
            back = det_pd(snr, dwell, det_threshold(1e-6))
            worst = max(worst, abs(back - pd_min))
            sp = det_snr_power(dwell, pd_min, 1e-6)
            rows.append(
                [
                    str(dwell),
                    f"{pd_min:g}",
                    f"{snr:.4f}",
                    f"{back - pd_min:+.1e}",
                    f"{abs(sp - snr * snr):.1e}",
                ]
            )
    R.table(
        [
            "dwell",
            "Pd asked",
            "snr returned",
            "Pd(snr) - asked",
            "power/amplitude gap",
        ],
        rows,
    )
    d.inverse_worst = worst
    R.md(
        f"`det_snr` inverts `det_pd` to **{worst:.1e}** across the grid, and "
        f"`det_snr_power` is its square to the same precision — a bisection "
        f"to 64 iterations, not a fit."
    )
    R.md()

    minimal = True
    for snr, pfa in ((0.5, 1e-6), (0.25, 1e-3)):
        m = det_dwell(snr, 0.9, pfa, 512)
        minimal &= m > 1 and det_pd(snr, m, det_threshold(pfa)) >= 0.9
        minimal &= det_pd(snr, m - 1, det_threshold(pfa)) < 0.9
        k = det_n_noncoh(snr, 16, 0.9, pfa, 256)
        if k > 1:
            minimal &= (
                det_pd_noncoherent(
                    snr, 16, k, det_threshold_noncoherent(pfa, k)
                )
                >= 0.9
            )
            minimal &= (
                det_pd_noncoherent(
                    snr, 16, k - 1, det_threshold_noncoherent(pfa, k - 1)
                )
                < 0.9
            )
        minimal &= det_dwell_power(snr * snr, 0.9, pfa, 512) == det_dwell(
            snr, 0.9, pfa, 512
        )
    d.minimal_ok = minimal
    R.md(
        "Every search helper returns the **minimum** value meeting the "
        "requirement: `det_dwell`, `det_n_noncoh` and `det_dwell_power` "
        "were each checked with the value one below, at its own threshold, "
        "failing. For `det_n_noncoh` that re-derivation is the whole claim "
        "— a fixed threshold would under-size every answer."
    )
    R.md()

    rows = []
    worst_gap = 0.0
    for p in (0.5, 0.9, 0.99):
        for target in (1e-3, 1e-6):
            n = det_verify_count(1 - p, target)
            budget = (1 - p) ** n
            exact = budget * p / (1 - budget) if budget < 1 else budget
            worst_gap = max(worst_gap, budget - exact)
            rows.append(
                [
                    f"{1 - p:g}",
                    f"{target:.0e}",
                    str(n),
                    f"{budget:.3e}",
                    f"{exact:.3e}",
                    f"{det_verify_delay(p, n):.1f}",
                ]
            )
    R.table(
        [
            "p_look",
            "target",
            "n",
            "budget p^n",
            "exact run rate",
            "E[looks]",
        ],
        rows,
    )
    d.verify_gap = worst_gap
    d.verify_conservative = worst_gap >= 0.0
    R.md(
        "`det_verify_count` sizes on `p^n`, which is deliberately above the "
        "exact consecutive-run rate `p^n(1-p)/(1-p^n)` — so it "
        "over-provisions the count rather than under-provisioning it. The "
        f"gap is at most {worst_gap:.1e} here, and `det_verify_delay` is "
        f"exact, which is the pair a caller uses: size with one, predict "
        f"the observed latency with the other."
    )
    R.md()


def _sec_marcum(d: Data) -> None:
    R.md("### 2.6 `marcum_q` across the envelope the header promises")
    R.md()
    R.md(
        "Every closed-form value pinned in the C test sits at `a <= 3`. The "
        "series is a Poisson-weighted sum whose window is centred on "
        "`k ~ a^2/2`, so the interesting question is at the far end. "
        "Measured against Monte-Carlo — external to the series in a way "
        "another closed form would not be: draw `Rice(a, 1)` and count."
    )
    R.md()
    rows = []
    worst = 0.0
    for i, (a, b) in enumerate(((8.0, 8.0), (12.0, 14.0), (15.0, 15.0))):
        r = _rng(500 + i)
        z = (a + r.standard_normal(N_DRAWS)) + 1j * r.standard_normal(N_DRAWS)
        mc = float(np.mean(np.abs(z) > b))
        q = marcum_q(1, a, b)
        se = _se(q, N_DRAWS)
        worst = max(worst, abs(mc - q) / se)
        rows.append(
            [
                f"{a:g}",
                f"{b:g}",
                f"{q:.6f}",
                f"{mc:.6f}",
                f"{abs(mc - q) / se:.1f}",
            ]
        )
    R.table(["a", "b", "marcum_q", "Monte-Carlo", "sigma"], rows)
    d.marcum_envelope_worst_sigma = worst
    R.md(
        f"Worst disagreement **{worst:.1f} sigma**. The term count is not "
        f"the fixed ~60 the header used to claim: the window half-width is "
        f"`12*sqrt(a^2/2 + 1) + 60`, so it is ~60 terms at `a = 0` and ~187 "
        f"at `a = 15` — corrected in the header as part of this "
        f"certification ({R.ref('marcum_convergence_claim')})."
    )
    R.md()


def _sec_identities(d: Data) -> None:
    R.md("### 2.8 The exact identities each family rests on")
    R.md()
    R.md(
        "Everything above is a frequency compared to a probability. These "
        "are the closed forms underneath, checked as identities rather than "
        "measured — a family whose inversion has drifted will still look "
        "self-consistent in a Monte-Carlo run against its own threshold."
    )
    R.md()

    rows = []
    worst_rt = worst_pw = 0.0
    for pfa in PFAS:
        eta = det_threshold(pfa)
        pwr = det_threshold_power(pfa)
        rt = abs(np.exp(-0.5 * eta * eta) - pfa) / pfa
        pw = max(abs(pwr + np.log(pfa)), abs(pwr - 0.5 * eta * eta))
        worst_rt = max(worst_rt, rt)
        worst_pw = max(worst_pw, pw)
        rows.append(
            [
                f"{pfa:.0e}",
                f"{eta:.6f}",
                f"{pwr:.6f}",
                f"{rt:.1e}",
                f"{pw:.1e}",
            ]
        )
    R.table(
        [
            "pfa",
            "det_threshold",
            "det_threshold_power",
            "rel. err of exp(-eta^2/2)",
            "|p + ln pfa|, |p - eta^2/2|",
        ],
        rows,
    )
    d.thr_roundtrip_worst = worst_rt
    d.power_thr_worst = worst_pw
    R.md(
        "The power threshold is the envelope threshold in power units — "
        "`p = -ln(pfa) = eta^2/2` — which is why the two families cannot "
        "disagree about Pd and why §2.2 finds them bit-identical."
    )
    R.md()

    d.q_inv_signed = (
        det_q_inv(0.5) == 0.0
        and det_q_inv(0.99) < 0.0
        and det_q_inv(1e-6) > det_q_inv(1e-3) > 0.0
    )
    R.md(
        f"`det_q_inv` is **signed**: `{det_q_inv(0.5):.1f}` at the median, "
        f"`{det_q_inv(0.99):+.4f}` above it, `{det_q_inv(5e-6):+.4f}` in the "
        f"far tail. That sign is load-bearing — `det_dwell_gauss` computes "
        f"`Q_inv(pfa) - Q_inv(pd)` and every caller's `pd` is above 0.5, so "
        f"the difference is a SUM of two tails. Clamping the negative "
        f"branch reads as defensive and halves every dwell it sizes."
    )
    R.md()

    mean, var, pd_req, pfa_req = 0.4, 0.5, 0.99, 1e-5
    base_n = det_dwell_gauss(mean, var, pd_req, pfa_req)
    base_t = det_threshold_gauss(mean, pd_req, pfa_req)
    d.gauss_scaling_ok = (
        abs(det_threshold_gauss(2 * mean, pd_req, pfa_req) - 2 * base_t)
        < 1e-12
        and det_dwell_gauss(2 * mean, var, pd_req, pfa_req)
        == int(np.ceil(base_n / 4))
        and det_dwell_gauss(mean, 2 * var, pd_req, pfa_req) == 2 * base_n
    )
    R.table(
        ["quantity", "at (mean, var)", "at 2x mean", "at 2x var"],
        [
            [
                "det_dwell_gauss",
                str(base_n),
                str(det_dwell_gauss(2 * mean, var, pd_req, pfa_req)),
                str(det_dwell_gauss(mean, 2 * var, pd_req, pfa_req)),
            ],
            [
                "det_threshold_gauss",
                f"{base_t:.4f}",
                f"{det_threshold_gauss(2 * mean, pd_req, pfa_req):.4f}",
                f"{base_t:.4f} (independent)",
            ],
        ],
    )
    R.md(
        "`n = var * ((Q_inv(pfa) - Q_inv(pd)) / mean)^2`, so the look count "
        "goes linearly in variance and inverse-square in mean; the "
        "threshold is where the two tails cross and does not depend on "
        "either the variance or the look count."
    )
    R.md()

    worst_ema = 0.0
    for snr_in, gain_db in ((0.0, 20.0), (10.0, 20.0), (3.0, 6.0)):
        a = det_ema_alpha(snr_in, snr_in + gain_db)
        got = 10 * np.log10((2.0 - a) / a)
        worst_ema = max(worst_ema, abs(got - gain_db))
    d.ema_worst = worst_ema
    R.md(
        f"`det_ema_alpha` delivers the variance reduction it was asked for "
        f"— `(2-alpha)/alpha` matches the requested gain to "
        f"{worst_ema:.1e} dB, and depends only on the gain, not on where "
        f"the input SNR sits."
    )
    R.md()

    worst_pdpfa = 0.0
    for pfa in PFAS:
        eta = det_threshold(pfa)
        worst_pdpfa = max(worst_pdpfa, abs(det_pd(0.0, 8, eta) - pfa) / pfa)
        for nc in (2, 4, 8):
            e = det_threshold_noncoherent(pfa, nc)
            worst_pdpfa = max(
                worst_pdpfa,
                abs(det_pd_noncoherent(0.0, 16, nc, e) - pfa) / pfa,
            )
    d.pd_is_pfa_worst = worst_pdpfa

    worst_q = 0.0
    for pfa in (1e-3, 1e-6):
        for dwell in (1, 4, 16):
            a = det_snr(dwell, 0.9, pfa)
            b = det_snr(4 * dwell, 0.9, pfa)
            worst_q = max(worst_q, abs(20 * np.log10(a / b) - 6.0206))
    d.quadruple_db_worst = worst_q
    d.marcum_special_ok = (
        marcum_q(1, 0.0, 0.0) == 1.0
        and marcum_q(3, 2.0, -1.0) == 1.0
        and abs(marcum_q(1, 0.0, 1.0) - np.exp(-0.5)) < 1e-12
    )
    R.md(
        f"Two more that hold across every family: a zero-SNR input detects "
        f"at exactly the false-alarm rate (worst relative error "
        f"{worst_pdpfa:.1e}), and a **quadrupling of coherent dwell is "
        f"{6.0206 - worst_q:.4f}-{6.0206 + worst_q:.4f} dB** of sensitivity "
        f"— the `sqrt(M)` non-centrality, with nothing else moving."
    )
    R.md()


def _sec_boundaries(d: Data) -> None:
    R.md("### 2.7 Every helper fails closed")
    R.md()
    R.md(
        "These size a detector once, at startup, from numbers a config file "
        "supplied — so nonsense must return, in bounded time, a value no "
        "caller can mistake for a design point. A probability outside its "
        "range gives `NaN` from a helper that returns a double (a threshold "
        "every comparison is false against: it never fires) and `-1` from "
        "one that returns a count. `0.0`, which three of them returned "
        "before #1513, fails *open*: every sample clears it. `det_snr` did "
        "not return at all."
    )
    R.md()
    nan = np.isnan
    checks = [
        ("det_threshold(1.5)", nan(det_threshold(1.5))),
        ("det_threshold(0.0)", nan(det_threshold(0.0))),
        ("det_threshold_power(1.5)", nan(det_threshold_power(1.5))),
        (
            "det_threshold_noncoherent(0.0, 4)",
            nan(det_threshold_noncoherent(0.0, 4)),
        ),
        ("det_threshold_f(0.0, 16)", nan(det_threshold_f(0.0, 16))),
        ("det_threshold_f(1e-3, 0)", nan(det_threshold_f(1e-3, 0))),
        ("det_q_inv(0.0)", nan(det_q_inv(0.0))),
        ("det_q_inv(1.0)", nan(det_q_inv(1.0))),
        (
            "det_threshold_gauss(0.0, .99, 1e-5)",
            nan(det_threshold_gauss(0.0, 0.99, 1e-5)),
        ),
        ("det_snr(8, 1.5, 1e-3)", nan(det_snr(8, 1.5, 1e-3))),
        ("det_snr(8, 0.9, 1.5)", nan(det_snr(8, 0.9, 1.5))),
        ("det_snr_power(8, 0.9, 0.0)", nan(det_snr_power(8, 0.9, 0.0))),
        ("det_dwell(pfa=1.5)", det_dwell(100.0, 0.9, 1.5, 64) == -1),
        (
            "det_dwell_power(pd_min=0.0)",
            det_dwell_power(100.0, 0.0, 1e-3, 64) == -1,
        ),
        (
            "det_n_noncoh(pfa=0.0)",
            det_n_noncoh(100.0, 1, 0.9, 0.0, 64) == -1,
        ),
        (
            "det_verify_count(p_look=1.5)",
            det_verify_count(1.5, 1e-6) == -1,
        ),
        ("det_verify_delay(p=1.5)", nan(det_verify_delay(1.5, 8))),
        (
            "det_dwell_gauss(mean=0)",
            det_dwell_gauss(0.0, 0.5, 0.99, 1e-5) == -1,
        ),
        (
            "det_dwell_gauss(var=0)",
            det_dwell_gauss(0.4, 0.0, 0.99, 1e-5) == -1,
        ),
        (
            "det_dwell_gauss(pd<=pfa)",
            det_dwell_gauss(0.4, 0.5, 1e-5, 0.99) == -1,
        ),
        ("det_dwell(unreachable)", det_dwell(0.001, 0.9, 1e-6, 10) == -1),
        (
            "det_n_noncoh(unreachable)",
            det_n_noncoh(1e-4, 1, 0.99, 1e-9, 4) == -1,
        ),
        ("det_verify_count(p_look=1)", det_verify_count(1.0, 0.5) > 2**30),
        ("det_verify_delay(p=0)", np.isinf(det_verify_delay(0.0, 3))),
        ("det_ema_alpha(no gain asked)", det_ema_alpha(10.0, 5.0) == 1.0),
    ]
    R.table(
        ["expression", "fails closed"],
        [[c, "yes" if ok else "**NO**"] for c, ok in checks],
    )
    d.fail_closed_ok = all(ok for _, ok in checks)
    R.md(
        "`-1` and `INT_MAX` both mean not-achievable and differ on purpose: "
        "one is a dwell a caller must not clamp, the other a count a caller "
        "may."
    )
    R.md()


# ── 3. review ─────────────────────────────────────────────────────────


def _sec_rate_interval(d: Data) -> None:
    """The coverage of `det_rate_interval`, computed and not sampled."""
    R.md("### 2.9 The interval on a rate over a fixed number of trials")
    R.md()
    R.md(
        "`det_rate_interval` is asked for 95 %. How often its interval holds "
        "the true rate is computed, not sampled: at each true rate from 0.01 "
        "to 0.99, the binomial weight of the counts whose interval holds it. "
        "Beside it is the usual approximation, `p ± 1.96 sqrt(p (1 - p) / "
        "n)` at the measured rate, which says a rate is exactly 0 when no "
        "trial succeeds."
    )
    R.md()
    rates = np.arange(1, 100) / 100
    rows, means, normals = [], [], []
    for n in (10, 20, 50, 200, 1000):
        k = np.arange(n + 1)
        lgam = np.array([math.lgamma(i + 1) for i in range(n + 1)])
        log_c = lgam[n] - lgam - lgam[::-1]
        pmf = np.exp(
            log_c
            + np.outer(np.log(rates), k)
            + np.outer(np.log1p(-rates), n - k)
        )
        got = [det_rate_interval(int(i), n) for i in k]
        lo = np.array([r.lo for r in got])
        hi = np.array([r.hi for r in got])
        half = 1.959964 * np.sqrt(k / n * (1 - k / n) / n)
        p = rates[:, None]
        cover = (pmf * ((lo <= p) & (p <= hi))).sum(axis=1)
        normal = (pmf * (np.abs(k / n - p) <= half)).sum(axis=1)
        means.append(float(cover.mean()))
        normals.append(float(normal.mean()))
        rows.append(
            [
                str(n),
                f"{cover.mean():.3f}",
                f"{cover.min():.3f}",
                f"{normal.mean():.3f}",
                f"{normal.min():.3f}",
            ]
        )
    d.rate_cover = (min(means), max(means))
    d.rate_cover_normal = min(normals)
    R.table(
        ["trials", "mean", "worst rate", "approximation, mean", "worst rate"],
        rows,
    )
    R.md(
        "The mean is what is certified. At a single rate the coverage of any "
        "interval on a count moves in steps, and near a rate of 0 or 1 it "
        "can be below what was asked, as the worst rate shows."
    )
    R.md()


def review(d: Data) -> None:
    R.md("## 3. Review — findings")
    R.md()
    R.find(
        "non_coherent_trio",
        "FIXED",
        "The non-coherent trio — `det_threshold_noncoherent`, "
        "`det_pd_noncoherent`, `det_n_noncoh` — had **zero** mentions in "
        "`native/tests/detection/test_detection_core.c`. The coverage "
        "existed, in "
        "`test_detection.py`, which is real evidence in the wrong language "
        "for an object whose header is the SSOT — and these three are what "
        "`correlator_core.c` sizes its entire (coherent depth, look count) "
        "split "
        "with (`search_mean_pd`, `search_commit_thresholds` and "
        "`search_ascend_n_noncoh` in `correlator_core.c`). Added in C: the "
        "exact "
        "reduction at one look, the threshold checked against `marcum_q` "
        "rather than a literal, growth with the look count, Pd = Pfa at "
        "zero SNR, and `det_n_noncoh`'s minimality at its own re-derived "
        "threshold. Sabotage-proven: forcing the coherent answer regardless "
        "of look count takes it red.",
    )
    R.find(
        "threshold_f_explained",
        "FIXED",
        f"`detection_core.h` explains why `det_threshold_f` exists with "
        f"one number — the chi-square gate realizing 41x the priced pfa at "
        f"n = 16 — and nothing re-derived it. The behaviour behind that is "
        f"not a finding: a threshold built on a reference estimated from "
        f"`n` samples inherits the estimate's uncertainty, and the library "
        f"already prices it correctly. What was missing was the arithmetic "
        f"executing anywhere, so the figure could drift from the code with "
        f"no gate noticing. Now re-derived in C ({d.f_ratio_16:.1f}x) and "
        f"reproduced by Monte-Carlo in the characterization subject "
        f"(41.1x). §2.4 also supplies what the ratio was standing in for "
        f"and what a caller actually needs: a budget table in dB indexed "
        f"by how many samples are available for the reference — "
        f"{d.sens_db_16:.2f} dB at 16, {d.budget_100_1e3:.2f} dB at 100. A "
        f"rate multiplier cannot be added to a link budget; that number "
        f"can. Sabotage-proven with a defect no existing literal could "
        f"see: perturbing `det_threshold_noncoherent` at `n_noncoh == 32` "
        f"only, which exactly two assertions catch, both new.",
    )
    R.find(
        "det_dwell_power_declared_twice",
        "FIXED",
        "`det_dwell_power` was declared **twice** in the header — once with "
        "its full doc comment at the end of the power section, once bare on "
        'the last line before the `extern "C"` close. Harmless to a '
        "compiler and not harmless to a reader or to `jm`'s declaration "
        "injection, which reads the header to decide what needs patching. "
        "The bare duplicate is removed.",
    )
    R.find(
        "marcum_convergence_claim",
        "FIXED",
        'The `marcum_q` doc claimed the series *"converges in ~60 terms '
        "for practical a, b <= 15\"*. The implementation's window "
        "half-width is `12*sqrt(u+1) + 60` with `u = a^2/2` — about 60 "
        "terms at `a = 0` and about **187** at `a = 15`, and the scaling is "
        "load-bearing rather than incidental: a fixed 60-wide window "
        "anchored at `k = 0` misses the Poisson mass entirely once `a` is "
        "large, which `marcum_q.c` already carries a comment about. The "
        "prose said the constant and called it the total. Corrected, and "
        "the envelope is now measured (§2.6) instead of asserted.",
    )
    R.find(
        "acq_core_states_twice_lines",
        "CONFIRMED",
        "`correlator_core.h` states twice (lines 2079 and 2205) that this "
        "module's "
        'non-coherent Pd model is *"non-monotonic and unreliable past a '
        'few hundred looks"*, and bounds its search at '
        "`DP_CORRELATOR_N_NONCOH_SAFETY_CEILING = 256` on that basis. Neither "
        "half "
        "reproduces: the threshold and Pd are monotone out to **1024** "
        "looks (§2.3), and Monte-Carlo agrees with the model to **0.2-0.6 "
        "sigma at 512** looks with H0 priced correctly there too. The "
        "ceiling may still be right for reasons of runtime or latency, but "
        "those are not the reasons the header gives, and non-coherent looks "
        "are where the wideband mode buys all of its margin. Left open "
        "because the ceiling is `acq`'s to move, not `detection`'s: "
        "[#997](https://github.com/doppler-dsp/doppler/issues/997).",
    )
    R.find(
        "det_threshold_det_inv_both",
        "BY DESIGN",
        "`det_threshold` and `det_q_inv` both take a probability and return "
        "a small number near 5, and at `pfa = 5e-6` they return 4.9409 and "
        "4.4172 — different laws, no type-level distinction, and an easy "
        "silent swap. Kept as two functions rather than one dispatching on "
        "a mode flag: the caller genuinely knows which law its statistic "
        "obeys, and a mode flag would move the same mistake one level out "
        "while making it harder to see at the call site. The defence is "
        "`docs/design/detection.md` §2, the header warning, and the fact "
        "that `det_q_inv` is signed — so a caller who clamps its negative "
        "branch, which reads as defensive, halves every dwell it sizes.",
    )
    R.find(
        "rrc_finite_block_variance",
        "CONFIRMED",
        "On the RRC key (matched filter, beta 0.35, 10 dB) the sizer "
        "understates Pfa at small B: 1.39e-3 at B = 33, interval "
        "[1.28, 1.51]e-3; the 95% upper bound is above 1.2 for B = 2 to 160 "
        "and about 1 from B = 320. Two causes contribute, and this report "
        "does not split them. (i) The block mean's variance at finite B, "
        "B Var = S(0) - (2/B) sum k gamma_k, sits above S(0) because the RRC "
        "lags are strongly negative (gamma_1/gamma_0 = -0.23); at the "
        "measured variance a Gaussian predicts 1.24 at B = 33. (ii) A "
        "heavier-than-Gaussian tail of the block mean at small B: the "
        "measured excess kurtosis is +0.08 at B = 33, and its first "
        "Edgeworth term alone gives 1.49 there. Skew is -0.004, which rules "
        "out asymmetry and nothing more. The sizer never sees the pulse, so "
        "it cannot refuse by pulse, and the fix needs the caller's pulse "
        "statistics. Open: "
        "[#3571](https://github.com/doppler-dsp/doppler/issues/3571).",
    )


# ── 4. limits ─────────────────────────────────────────────────────────


def limits(d: Data) -> None:
    R.md("## 4. Limits — the certified envelope")
    R.md()
    R.md(
        "Claims a caller may rely on. A failure here is a regression, not a "
        "new finding. Every one is asserted by "
        "`src/doppler/detection/tests/test_validation_limits.py`."
    )
    R.md()
    R.limit(
        d.h0_worst_sigma < 3.0,
        f"every family's threshold delivers its priced false-alarm rate "
        f"across pfa 1e-2..1e-4 (worst {d.h0_worst_sigma:.1f} sigma)",
    )
    R.limit(
        d.power_exact,
        f"the envelope and power families are the same detector exactly "
        f"(worst difference {d.power_worst:.1e} over 64 grid points)",
    )
    R.limit(
        d.noncoh_reduces,
        "the non-coherent helpers reduce to the coherent ones exactly at "
        "n_noncoh = 1",
    )
    R.limit(
        d.thr_growth_ok,
        "the non-coherent threshold grows strictly with the look count",
    )
    R.limit(
        d.bigrun_monotone_to == 1024,
        f"the non-coherent model stays monotone in threshold and Pd out to "
        f"{d.bigrun_monotone_to} looks — 4x the ceiling acq sizes against",
    )
    R.limit(
        abs(d.f_ratio_16 - 41.0) < 1.0,
        f"the chi-square gate realizes {d.f_ratio_16:.1f}x the priced pfa "
        f"at n=16 — the header's 41x, re-derived",
    )
    R.limit(
        d.f_ratio_monotone,
        "the estimated-noise penalty shrinks monotonically as the noise "
        "estimate hardens",
    )
    R.limit(
        abs(d.est_rel_16 - 0.3536) < 1e-3,
        f"the noise reference at n=16 is known to "
        f"{d.est_rel_16 * 100:.1f}% (1 sigma) — sqrt(2/n), the cause of "
        f"both prices",
    )
    R.limit(
        abs(d.sens_db_16 - 3.27) < 0.05,
        f"pricing an estimated reference correctly costs "
        f"{d.sens_db_16:.2f} dB of sensitivity at n=16",
    )
    R.limit(
        d.sens_db_halves,
        "doubling the prompts in the noise estimate roughly halves that dB "
        "cost, as sqrt(2/n) requires",
    )
    R.limit(
        abs(d.budget_100_1e3 - 0.97) < 0.05,
        f"a 100-sample noise reference at pfa=1e-3 costs "
        f"{d.budget_100_1e3:.2f} dB — the budget table a caller reads off",
    )
    R.limit(
        d.f_dof_closed_worst < 1e-9,
        f"det_threshold_f_dof is the F quantile: its closed form at d1 = 2 "
        f"to {d.f_dof_closed_worst:.1e}",
    )
    R.limit(
        d.f_dof_equal,
        "det_threshold_f is det_threshold_f_dof at equal degrees, exactly",
    )
    R.limit(
        200.0 < d.search_over_16 < 350.0 and 2.0 < d.search_over_200 < 2.5,
        f"a BPSK search asked for 1e-6 with its floor taken as known "
        f"delivers {d.search_over_16:.0f} times that at ±16 lags and "
        f"{d.search_over_200:.1f} times at ±200",
    )
    R.limit(
        min(lo for lo, _ in d.marker) > 0.98 and d.marker_8psk > 0.98,
        "`BerMeter.align()` places at least 98 % of records at the marker "
        "lengths stated, at every width",
    )
    R.limit(
        max(hi for _, hi in d.marker) < 0.98,
        "and at three quarters of those lengths it does not, so they are "
        "not longer than they need to be",
    )
    R.limit(
        d.inverse_worst < 1e-9,
        f"det_snr inverts det_pd to {d.inverse_worst:.1e} across 12 cells",
    )
    R.limit(
        d.minimal_ok,
        "det_dwell, det_n_noncoh and det_dwell_power each return the "
        "MINIMUM value meeting the requirement, at its own threshold",
    )
    R.limit(
        d.verify_conservative,
        f"det_verify_count is never below the exact consecutive-run rate "
        f"(worst margin {d.verify_gap:.1e})",
    )
    R.limit(
        d.marcum_envelope_worst_sigma < 3.0,
        f"marcum_q matches a Rice frequency across its stated a,b <= 15 "
        f"envelope (worst {d.marcum_envelope_worst_sigma:.1f} sigma)",
    )
    R.limit(
        d.fail_closed_ok,
        "every helper fails closed on out-of-range or unachievable input",
    )
    R.limit(
        d.thr_roundtrip_worst < 1e-12,
        f"det_threshold inverts Pfa = exp(-eta^2/2) exactly (worst relative "
        f"error {d.thr_roundtrip_worst:.1e})",
    )
    R.limit(
        d.power_thr_worst < 1e-12,
        f"det_threshold_power is -ln(pfa) and equals eta^2/2 (worst "
        f"{d.power_thr_worst:.1e})",
    )
    R.limit(
        d.q_inv_signed,
        "det_q_inv is signed: 0 at the median, negative above it, and "
        "monotone in the tail",
    )
    R.limit(
        d.gauss_scaling_ok,
        "det_dwell_gauss scales linearly in variance and inverse-square in "
        "mean; det_threshold_gauss scales in mean and ignores the variance",
    )
    R.limit(
        d.ema_worst < 1e-9,
        f"det_ema_alpha delivers the requested variance reduction (worst "
        f"{d.ema_worst:.1e} dB)",
    )
    R.limit(
        d.pd_is_pfa_worst < 1e-6,
        f"a zero-SNR input detects at exactly the false-alarm rate, in both "
        f"families (worst relative error {d.pd_is_pfa_worst:.1e})",
    )
    R.limit(
        d.quadruple_db_worst < 1e-3,
        f"a quadrupling of coherent dwell is 6.021 dB of sensitivity (worst "
        f"deviation {d.quadruple_db_worst:.1e} dB)",
    )
    R.limit(
        d.marcum_special_ok,
        "marcum_q's special cases hold: b <= 0 returns 1, and Q_1(0,b) is "
        "exp(-b^2/2)",
    )
    R.limit(
        d.rate_cover[0] >= 0.945 and d.rate_cover[1] <= 0.965,
        f"det_rate_interval's 95 % interval holds the true rate "
        f"{d.rate_cover[0]:.3f} to {d.rate_cover[1]:.3f} of the time, "
        f"averaged over rates 0.01 to 0.99, at 10 to 1000 trials (the normal "
        f"approximation: down to {d.rate_cover_normal:.3f})",
    )
    # The least: one shorter fails to detect or needs a higher threshold.
    R.limit(
        len(d.lock_len) == 6
        and all(
            n >= b
            and t <= 0.5
            and p >= 0.99
            and (n == b or det_ratio_threshold(1e-3, n - 1) > 0.5)
            for _, b, n, t, p in d.lock_len
        ),
        "det_ratio_lock_len gives the shortest block that both detects at "
        "`pd` and keeps its threshold at or under the level asked for",
    )


# ── build ─────────────────────────────────────────────────────────────


# ── 3. the two-sample lock sizer ──────────────────────────────────────
#
# `dp_det_size_onmid()` sizes a block-mean lock from a mean and an S(0), and
# the claim is that its Gaussian threshold delivers the target false-alarm
# and miss rates. The measurements come from two harnesses in
# native/validation/, whose raw stdout is committed under data/sizer_*.txt:
#
#   detection_onmid grid 1000000 1 2 3 4 8 12 16 28 33 48 63 80 100 126 160
#   detection_onmid moments 20000000
#   validate_symsync_lock grid 200 2000 1 2 4 8 16 33 64 100 133 160
#   validate_symsync_lock moments 200 200000
#   validate_symsync_lock wander 200 200000
#
# The I&D model has no feedback loop, so its grid pools blocks over one
# stream. The symsync loop wanders under noise, so its grid pools blocks over
# independent replicates, and its CI comes from the spread of the replicate
# ratios. A ratio is one-sided: only the upper 95% bound can break the 1.2
# limit, because a conservative sizer is not invalid.

SIZER_LIMIT = 1.2
_SIZER_ROW = re.compile(
    r"^\s*(\d+)\s+([+-]?[\d.]+)\s+([\d.e+-]+)\s+([\d.]+) \[([\d.]+),([\d.]+)\]"
    r"\s+([+-]?[\d.]+)\s+([\d.]+)\s+([\d.]+) \[([\d.]+),([\d.]+)\]"
)


def _sizer_grid(path: Path) -> dict[str, list[dict[str, float]]]:
    """Parse one grid's stdout into rows, keyed by H1 convention.

    The I&D grid has no convention header, so its rows land under ``iid``.
    """
    out: dict[str, list[dict[str, float]]] = {}
    conv = "iid"
    for line in path.read_text(encoding="utf-8").splitlines():
        if "TOTAL H1" in line:
            conv = "TOTAL"
        elif "PER-RAIL H1" in line:
            conv = "PER-RAIL"
        m = _SIZER_ROW.match(line)
        if m:
            out.setdefault(conv, []).append(
                {
                    "B": float(m.group(1)),
                    "pfa": float(m.group(4)),
                    "pfa_lo": float(m.group(5)),
                    "pfa_hi": float(m.group(6)),
                    "miss": float(m.group(9)),
                    "miss_lo": float(m.group(10)),
                    "miss_hi": float(m.group(11)),
                }
            )
    return out


def _sizer_moments(path: Path) -> dict[str, dict[str, str]]:
    """The moments block of ``validate_symsync_lock moments``, by name."""
    out: dict[str, dict[str, str]] = {}
    name = ""
    for line in path.read_text(encoding="utf-8").splitlines():
        if line.startswith("H0") or line.startswith("H1"):
            name = line.split("  ")[0].strip()
            out[name] = {}
        elif name and "mean of replicate means" in line:
            out[name]["mean"] = line.split("means")[1].strip()
        elif name and "short-lag" in line:
            out[name]["short"] = line.split(")")[-1].strip()
        elif name and "low-freq" in line:
            out[name]["low"] = line.split("means)")[-1].strip()
    return out


def _ratio(row: dict[str, float] | None, k: str, lo: str, hi: str) -> str:
    """One table cell: a point ratio and its 95% interval, or a dash."""
    if row is None:
        return "—"
    return f"{row[k]:.3f} [{row[lo]:.3f}, {row[hi]:.3f}]"


def _sec_sizer() -> None:
    iid = _sizer_grid(HERE / "data" / "sizer_iid_grid.txt")["iid"]
    sym = _sizer_grid(HERE / "data" / "sizer_symsync_grid.txt")
    mom = _sizer_moments(HERE / "data" / "sizer_symsync_moments.txt")
    wander = (HERE / "data" / "sizer_symsync_wander.txt").read_text(
        encoding="utf-8"
    )
    fit = re.search(r"S_short\s+([\d.]+)\s+sigma_w\^2\s+([\d.e-]+)", wander)
    assert fit is not None, "wander fit line missing from data/"
    # The table's own se column, for a weighted fit: unweighted OLS hides
    # how much the slope's sign depends on the short-B points.
    tab = np.array(
        [
            [float(m.group(1)), float(m.group(2)), float(m.group(3))]
            for m in re.finditer(
                r"^\s*(\d+)\s+([\d.]+)\s+([\d.]+)\s*$", wander, re.M
            )
        ]
    )
    x, y, e = tab[:, 0], tab[:, 1], tab[:, 2]
    X = np.vstack([np.ones_like(x), x]).T
    W = np.diag(1.0 / e**2)
    cov = np.linalg.inv(X.T @ W @ X)
    beta = cov @ X.T @ W @ y
    chi2 = float((((y - X @ beta) / e) ** 2).sum() / (len(x) - 2))

    R.md("## 3. The two-sample lock sizer — `dp_det_size_onmid`")
    R.md()
    R.md(
        "The sizer's Gaussian threshold must deliver the target Pfa "
        "(`10⁻³`) and miss (`1 − pd`) at every block length it can be asked "
        "for. Two models are measured: the I&D model, with the sizer's own "
        "mean and S(0) (`0.462`, `0.914`, `pd 0.99`), and symsync's key "
        "(`0.440`, `1.3426`, `pd 0.9`). Both are one-sided: the 95% upper "
        "bound is the limit, at `1.2`."
    )
    R.md()
    R.md(
        "The grids do not call the sizer. They measure the Gaussian tails "
        "directly, at `t0(B) = z(pfa)·√(S0/B)` for Pfa and "
        "`t1(B) = μ + z(pd)·√(S0/B)` for miss, with `z` from "
        "`dp_det_q_inv`. That is a bound on the sizer, not a run of it. "
        "The sizer's one threshold is `μ·z(pfa)/(z(pfa) − z(pd))`, which "
        "equals `t0(n*)` at the real-valued dwell `n*`, and `B = ⌈n*⌉ ≥ n*`. "
        "So `t0(B) ≤ threshold ≤ t1(B)` at every `B` the sizer returns, "
        "and the measured upper bounds on the tails at `t0(B)` and `t1(B)` "
        "bound the sizer's Pfa and miss from above."
    )
    R.md()
    R.md(
        "The table is printed by the harness commands in the header of "
        "this section. The I&D rows pool 10⁶ blocks over one stream; the "
        "symsync rows pool 2000 blocks over each of 200 independent "
        "replicates, and their CI is from the spread of the replicate "
        "ratios."
    )
    R.md()
    rows = []
    for r in iid:
        B = int(r["B"])
        srow = next((x for x in sym["TOTAL"] if int(x["B"]) == B), None)
        prow = next((x for x in sym["PER-RAIL"] if int(x["B"]) == B), None)
        rows.append(
            [
                str(B),
                _ratio(r, "pfa", "pfa_lo", "pfa_hi"),
                _ratio(r, "miss", "miss_lo", "miss_hi"),
                _ratio(srow, "pfa", "pfa_lo", "pfa_hi"),
                _ratio(srow, "miss", "miss_lo", "miss_hi"),
                _ratio(prow, "miss", "miss_lo", "miss_hi"),
            ]
        )
    R.table(
        [
            "B",
            "I&D Pfa ratio [95%]",
            "I&D miss ratio [95%]",
            "symsync Pfa ratio [95%]",
            "symsync miss, TOTAL [95%]",
            "symsync miss, PER-RAIL [95%]",
        ],
        rows,
    )
    R.md(
        "![Figure 2 — lock sizer validity: measured over target against "
        "B, both one-sided, with the 1.2 limit. Printed by "
        "`make validate-py VALIDATORS=src/doppler/detection/tests/"
        "validation/detection/validate.py`.](sizer_validity.png)"
    )
    R.md()
    R.md(
        "![Figure 1 — the block-mean PDF at B = 126: H0 noise only and H1 "
        "random data, against the analytic Gaussians (H0; H1 with its own "
        "S(0)/B; and the sizer's model with the H0 variance), with the "
        "threshold and the Pfa and Pd areas shaded. The sizer sizes Pd with "
        "the H0 variance, so it is conservative. Printed by "
        "`native/validation/detection_onmid hist 126 2000000`, then "
        "`make validate-py VALIDATORS=src/doppler/detection/tests/"
        "validation/detection/validate.py`.](sizer_pdf_B126.png)"
    )
    R.md()
    R.md(
        "![Figure 3 — the transition count of a gap block at B = 126: the "
        "exact two-state tail against Monte Carlo at Pe = 0.019 and at the "
        "ceiling 0.02378, with k = 19 and the design's alpha line marked "
        "(read from the design page). Printed by "
        "`native/validation/detection_onmid transition 126 5000000 0.019 "
        "0.02378`, then the same validator.](sizer_transition_B126.png)"
    )
    R.md()
    R.md("**Symsync's wander, measured.**")
    R.md()
    for name in ("H0 noise-only", "H1 TOTAL 10dB", "H1 PERRAIL 10dB"):
        if name in mom:
            R.md(
                f"- {name}: mean of replicate means {mom[name]['mean']}; "
                f"S(0) short-lag {mom[name]['short']}; low-frequency "
                f"{mom[name]['low']}."
            )
    R.md()
    R.md(
        "The B-line fit, `B·Var(block mean) = S_short + σ_w²·B`, has "
        f"intercept S_short {fit.group(1)} (weighted: {beta[0]:.4f} ± "
        f"{np.sqrt(cov[0, 0]):.4f}) and slope σ_w² {fit.group(2)} "
        f"(weighted: {beta[1]:.1e} ± {np.sqrt(cov[1, 1]):.1e}, "
        f"χ²/dof {chi2:.1f}, so the replicate errors are understated). "
        "The slope is not resolved at `B ≤ 160`. The low-frequency S(0) "
        "is not resolved on this grid; see the symsync issue."
    )
    R.md()

    # One-sided limits: every upper bound below the 1.2 line.
    iid_pfa_hi = max(r["pfa_hi"] for r in iid)
    iid_miss_hi = max(r["miss_hi"] for r in iid)
    sym_pfa_hi = max(r["pfa_hi"] for r in sym["TOTAL"])
    sym_miss_hi_t = max(r["miss_hi"] for r in sym["TOTAL"])
    sym_miss_hi_p = max(r["miss_hi"] for r in sym["PER-RAIL"])
    R.limit(
        iid_pfa_hi <= SIZER_LIMIT,
        f"the I&D Gaussian Pfa at t0(B) bounds the sizer's Pfa, one-sided: "
        f"every 95% upper bound for "
        f"B = {int(iid[0]['B'])}..{int(iid[-1]['B'])} is at most "
        f"{SIZER_LIMIT} × target (worst {iid_pfa_hi:.3f})",
    )
    R.limit(
        iid_miss_hi <= SIZER_LIMIT,
        f"the I&D Gaussian miss at t1(B) bounds the sizer's miss, one-sided: "
        f"every 95% upper bound is at most "
        f"{SIZER_LIMIT} × target (worst {iid_miss_hi:.3f})",
    )
    R.limit(
        sym_pfa_hi <= SIZER_LIMIT,
        f"symsync's key, Pfa one-sided: every 95% upper bound over the "
        f"replicate CI is at most {SIZER_LIMIT} × target (worst "
        f"{sym_pfa_hi:.3f}, B = 160)",
    )
    R.limit(
        sym_miss_hi_t <= SIZER_LIMIT,
        f"symsync's key, miss under TOTAL H1, one-sided: worst upper bound "
        f"{sym_miss_hi_t:.3f}",
    )
    R.limit(
        sym_miss_hi_p <= SIZER_LIMIT,
        f"symsync's key, miss under PER-RAIL H1, one-sided: worst upper "
        f"bound {sym_miss_hi_p:.3f}",
    )
    R.md()
    _sec_sizer_rrc()
    R.md()

    if R.write:
        _sizer_figure(
            iid, sym, _sizer_grid(HERE / "data" / "sizer_rrc_grid.txt")["iid"]
        )
        _sizer_pdf_figure()
        _sizer_transition_figure()


#: The RRC key's measured B = 33 Pfa-ratio band (the 95% interval), pinned so
#: that a change in the harness moves this limit visibly rather than silently.
RRC_B33_LO, RRC_B33_HI = 1.275, 1.505


def _gauss_ratio(
    B: int, var_b: float, s0: float, kurtosis: float | None = None
) -> float:
    """Pfa ratio of a block-mean threshold under a Gaussian at ``var_b``.

    The threshold is the sizer's ``z(pfa) sqrt(S0 / B)``, and the block mean
    is taken to have variance ``var_b / B`` (the measured ``B·Var``). With
    ``kurtosis``, the first Edgeworth term adds ``phi(z) (kappa4/24) He3(z)``
    to the Gaussian tail, which is the first correction for a symmetric but
    heavy-tailed mean.

    >>> round(_gauss_ratio(33, 0.5616, 0.5387), 2)
    1.24
    """
    from math import erfc, exp, pi, sqrt

    z = 3.0902323 * sqrt(s0 / var_b)
    tail = 0.5 * erfc(z / sqrt(2.0))
    if kurtosis is not None:
        tail += (
            exp(-z * z / 2.0)
            / sqrt(2.0 * pi)
            * kurtosis
            / 24.0
            * (z**3 - 3.0 * z)
        )
    return tail / 1e-3


def _sec_sizer_rrc() -> None:
    """The RRC key (matched filter, beta 0.35): moments, sizer, the t(B) grid.

    The statistic is the library's RRC pulse at 10 dB in the matched-filter
    convention the sizer's noise model states; the harness is
    native/validation/detection_rrc.c. Its moments and the sizer's own B and
    threshold come from the grid file's header, and the grid rows are the
    same t0(B) / t1(B) as the I&D key's. The limits here are pins on what was
    measured (see the two RRC limits below), not certifications: the measured
    bound is above 1.2 for B = 2 to 160, and that is stated in the finding
    `rrc_finite_block_variance`.
    """
    path = HERE / "data" / "sizer_rrc_grid.txt"
    text = path.read_text(encoding="utf-8")
    rows = _sizer_grid(path)["iid"]
    mean = re.search(r"# H1 mean ([\d.]+) \(se ([\d.]+)\)", text)
    s0 = re.search(r"# H0 S\(0\) (?:replicate )?([\d.]+) \(se ([\d.]+)", text)
    sizer = re.search(r"# sizer .*?\): B (\d+), threshold ([\d.]+)", text)
    assert mean and s0 and sizer, "RRC moments or sizer line missing"
    over = [int(r["B"]) for r in rows if r["pfa_hi"] > SIZER_LIMIT]
    worst = max(r["pfa_hi"] for r in rows)
    R.md(
        "### The RRC key — `β = 0.35`, matched filter, 10 dB\n\n"
        "Printed by `detection_rrc grid 400000 1 2 3 4 8 12 16 28 33 48 63 "
        "80 100 126 160` (`data/sizer_rrc_grid.txt`), and the tail by "
        "`detection_rrc grid 200000 320 640 1280` "
        "(`data/sizer_rrc_tail.txt`). "
        "The grid's RNG seeds depend on each B's position in that list, so "
        "a different list reproduces each B with different draws. "
        "`detection_rrc` is run on purpose and is not a CTest gate. "
        "RRC is a selectable pulse of `MpskReceiver` (β = 0.35, span 8 by "
        "default); its default pulse is the I&D one. The moments, measured by "
        "`detection_rrc` over 4 × 10⁶ symbols: H1 mean "
        f"`{mean.group(1)}` (se {mean.group(2)}), and H0 `S(0) = Σₖ γₖ` "
        f"`{s0.group(1)}` (se {s0.group(2)}). The sizer, fed those moments, "
        f"returns `B = {sizer.group(1)}` and threshold `{sizer.group(2)}`, "
        "the D9 pin."
    )
    R.md()
    b33 = next(r for r in rows if int(r["B"]) == 33)
    tail = _sizer_grid(HERE / "data" / "sizer_rrc_tail.txt")["iid"]
    R.limit(
        RRC_B33_LO <= b33["pfa"] <= RRC_B33_HI,
        f"the RRC key's Pfa ratio at B = 33 stays in its measured band "
        f"[{RRC_B33_LO}, {RRC_B33_HI}] ({R.ref('rrc_finite_block_variance')}"
        f", #3571). The band is pinned to the measured interval; it goes red "
        f"only when the data is regenerated, since detection_rrc is run on "
        f"purpose and is not a CTest gate",
    )
    R.limit(
        max(r["pfa_hi"] for r in tail) <= SIZER_LIMIT,
        f"the RRC key's Pfa, one-sided: every 95% upper bound for B = "
        f"{int(min(r['B'] for r in tail))}..{int(max(r['B'] for r in tail))}"
        f" is at most {SIZER_LIMIT} × target (worst "
        f"{max(r['pfa_hi'] for r in tail):.3f}); the bound is above that for "
        f"B = 2..160 ({R.ref('rrc_finite_block_variance')}, #3571)",
    )
    R.md(
        "The one-sided 95% upper bound on the Pfa ratio is above `1.2` at "
        f"{len(over)} of {len(rows)} grid points, from B = {min(over)} to "
        f"B = {max(over)}, and its worst value is `{worst:.2f}`. So the "
        "Gaussian sizing under-states Pfa for this pulse at every block "
        "length measured, not from a floor upward. The sizer's `S(0)/B` form "
        "also omits the finite-block term `2Σₖ k·γₖ/B²`, which accounts for "
        "part of the excess at small B (about 1.18 at B = 33); it does not "
        "account for all of it. The decision, whether the sizer refuses "
        "below some B for this pulse or takes the finite-block term, is open "
        "and is not in this table's limits."
    )
    R.md()
    table = []
    for r in rows:
        table.append(
            [
                str(int(r["B"])),
                _ratio(r, "pfa", "pfa_lo", "pfa_hi"),
                _ratio(r, "miss", "miss_lo", "miss_hi"),
            ]
        )
    R.table(["B", "RRC Pfa ratio [95%]", "RRC miss ratio [95%]"], table)
    R.md()
    R.md(
        "The two causes, from the variance check's own numbers. A "
        "Gaussian at the measured block variance `B·Var` "
        "(`data/sizer_rrc_varcheck.txt`) gives the second column. The "
        "third adds the first Edgeworth term from the measured excess "
        "kurtosis, at the B values the grid also measures (8, 16, 33 and "
        "160; the check prints 64 and 100 as well, but the grid has no "
        "row there). Each kurtosis carries the standard error the check "
        "prints beside it, `sqrt(24/n)`: 0.031 at B = 160, so the third "
        "column is only as precise as that. The B = 160 kurtosis, 0.088, "
        "is the noisiest point. Against the measured intervals, the two- "
        "term column falls inside them at B = 8 (2.45 in [2.31, 2.62]) "
        "and B = 16 (1.78 in [1.60, 1.86]), reaches the upper edge at B = "
        "33 (1.49 against [1.28, 1.51]), and lies above the interval at B "
        "= 160 (1.42 against [1.03, 1.24]), where the kurtosis is least "
        "precise. So the two causes together reproduce the small-B "
        "excess; neither alone does, and the split between them is not "
        "measured."
    )
    R.md()
    vc_text = (HERE / "data" / "sizer_rrc_varcheck.txt").read_text(
        encoding="utf-8"
    )
    varB = {
        int(m.group(1)): float(m.group(2))
        for m in re.finditer(
            r"^\s*(\d+)\s+([\d.]+)\s+[\d.]+\s+[\d.]+\s+[+-][\d.]+\s*$",
            vc_text,
            re.M,
        )
    }
    kurt = {
        int(m.group(1)): float(m.group(2))
        for m in re.finditer(
            r"block mean at B = (\d+): skewness [+-][\d.]+, excess kurtosis "
            r"([+-][\d.]+)",
            vc_text,
        )
    }
    S0 = float(s0.group(1))
    cmp_rows = []
    for r in rows:
        B = int(r["B"])
        if B not in varB or B not in (8, 16, 33, 48, 64, 160):
            continue
        g = _gauss_ratio(B, varB[B], S0)
        e = _gauss_ratio(B, varB[B], S0, kurt[B]) if B in kurt else None
        cmp_rows.append(
            [
                str(B),
                _ratio(r, "pfa", "pfa_lo", "pfa_hi"),
                f"{g:.2f}",
                "—" if e is None else f"{e:.2f}",
            ]
        )
    R.table(
        [
            "B",
            "RRC Pfa ratio [95%] (measured)",
            "Gaussian at measured variance",
            "+ first Edgeworth term",
        ],
        cmp_rows,
    )


def _sizer_figure(
    iid: list[dict[str, float]],
    sym: dict[str, list[dict[str, float]]],
    rrc: list[dict[str, float]],
) -> None:
    """Figure 2: measured over target against B, with the 1.2 line."""
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    fig, (ax_fa, ax_ms) = plt.subplots(1, 2, figsize=(10, 4), sharex=True)
    series = [
        (ax_fa, "I&D Pfa", iid, "pfa", "pfa_lo", "pfa_hi", "C0", "o"),
        (
            ax_fa,
            "symsync Pfa",
            sym["TOTAL"],
            "pfa",
            "pfa_lo",
            "pfa_hi",
            "C1",
            "s",
        ),
        (ax_fa, "RRC Pfa", rrc, "pfa", "pfa_lo", "pfa_hi", "C2", "D"),
        (ax_ms, "I&D miss", iid, "miss", "miss_lo", "miss_hi", "C0", "o"),
        (ax_ms, "RRC miss", rrc, "miss", "miss_lo", "miss_hi", "C2", "D"),
        (
            ax_ms,
            "symsync miss, TOTAL",
            sym["TOTAL"],
            "miss",
            "miss_lo",
            "miss_hi",
            "C1",
            "s",
        ),
        (
            ax_ms,
            "symsync miss, PER-RAIL",
            sym["PER-RAIL"],
            "miss",
            "miss_lo",
            "miss_hi",
            "C2",
            "^",
        ),
    ]
    for ax, label, rows, k, lo, hi, color, marker in series:
        x = [r["B"] for r in rows]
        y = [r[k] for r in rows]
        yerr = [
            [r[k] - r[lo] for r in rows],
            [r[hi] - r[k] for r in rows],
        ]
        ax.errorbar(
            x,
            y,
            yerr=yerr,
            fmt=marker + "-",
            color=color,
            capsize=2,
            label=label,
            markersize=4,
        )
    for ax, title in (
        (ax_fa, "false alarm: measured / target"),
        (ax_ms, "miss: measured / target"),
    ):
        ax.axhline(SIZER_LIMIT, color="k", ls="--", lw=1)
        ax.axhline(1.0, color="0.6", ls=":", lw=1)
        ax.set_xlabel("block length B (symbols)")
        ax.set_title(title)
        ax.set_ylim(0, 1.5)
        ax.legend(fontsize=8)
    ax_fa.set_ylabel("ratio, point with 95% CI")
    fig.suptitle("Lock sizer validity: the dashed line is the 1.2 limit")
    fig.tight_layout()
    fig.savefig(HERE / "sizer_validity.png", dpi=110)
    plt.close(fig)


DESIGN_PAGE = repo_root(__file__) / "docs" / "design" / "detection.md"


def _design_alpha() -> float:
    """The gap-block false-update target, read from the design page.

    The page states it once, as "The design's target is ``α = m×10⁻ᵉ``".
    Parsing that sentence keeps the figure's line and the design's target
    from drifting apart.
    """
    text = DESIGN_PAGE.read_text(encoding="utf-8")
    pat = r"design's target is\s+`α = ([\d.]+)×10⁻([⁰¹²³⁴⁵⁶⁷⁸⁹]+)`"
    m = re.search(pat, text)
    assert m is not None, "gap-block alpha not found in the design page"
    sup = str.maketrans("⁰¹²³⁴⁵⁶⁷⁸⁹", "0123456789")
    return float(m.group(1)) * 10.0 ** -int(m.group(2).translate(sup))


def _sizer_pdf_figure() -> None:
    """Figure 1: the block-mean PDF at B = 126 against the sizer's Gaussian."""
    import math

    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    lines = (HERE / "data" / "sizer_hist_B126.txt").read_text(encoding="utf-8")
    thr = float(re.search(r"threshold=([\d.]+)", lines).group(1))
    n = int(re.search(r"N=(\d+)", lines).group(1))
    rows = [
        (float(a), int(b), int(c))
        for a, b, c in re.findall(r"^(-?[\d.]+) (\d+) (\d+)$", lines, re.M)
    ]
    x = np.array([r[0] for r in rows]) + 0.005
    h0 = np.array([r[1] for r in rows]) / (n * 0.01)
    h1 = np.array([r[2] for r in rows]) / (n * 0.01)
    # The sizer's Gaussian: S(0)/B variance, the H0 S(0) it is sized with.
    sd = math.sqrt(0.914 / 126.0)

    def pdf(mu: float, v: np.ndarray) -> np.ndarray:
        return np.exp(-0.5 * ((v - mu) / sd) ** 2) / (
            sd * math.sqrt(2 * math.pi)
        )

    # H1's own variance, from the I&D moments record (S(0) of the random-data
    # statistic), the analytic curve that should overlay the histogram.
    mom = (HERE / "data" / "sizer_iid_moments.txt").read_text(encoding="utf-8")
    s1 = float(re.search(r"H1 random .*?S\(0\)\s+([\d.]+)", mom).group(1))
    sd1 = math.sqrt(s1 / 126.0)

    def pdf_sd(mu: float, sigma: float, v: np.ndarray) -> np.ndarray:
        return np.exp(-0.5 * ((v - mu) / sigma) ** 2) / (
            sigma * math.sqrt(2 * math.pi)
        )

    g0 = pdf(0.0, x)
    sizer_g1 = pdf(0.462, x)
    h1_g1 = pdf_sd(0.462, sd1, x)
    fig, (lin, log) = plt.subplots(1, 2, figsize=(10, 4))
    for ax in (lin, log):
        ax.step(x, h0, where="mid", color="C0", label="H0 noise only")
        ax.step(x, h1, where="mid", color="C1", label="H1 random data")
        ax.plot(x, g0, "C0--", lw=1, label="Gaussian, H0")
        ax.plot(
            x, sizer_g1, "C1:", lw=1.2, label="sizer's model (H0 variance)"
        )
        ax.plot(x, h1_g1, "C1-", lw=1.5, label="Gaussian, H1 (S(0) 0.696)")
        ax.axvline(thr, color="k", lw=1)
        keep = x > thr
        ax.fill_between(x[keep], g0[keep], color="C0", alpha=0.3)
        ax.fill_between(x[keep], sizer_g1[keep], color="C1", alpha=0.3)
        ax.set_xlim(-0.35, 0.95)
        ax.set_xlabel("block mean of the statistic, B = 126")
    lin.set_ylabel("density")
    lin.set_title("linear")
    log.set_yscale("log")
    log.set_ylim(1e-4, 10)
    log.set_title("log: the tail")
    log.set_ylabel("density (log)")
    lin.legend(fontsize=7)
    fig.suptitle(f"Block-mean PDF, B = 126; threshold {thr:.4f} (dark line)")
    fig.tight_layout()
    fig.savefig(HERE / "sizer_pdf_B126.png", dpi=110)
    plt.close(fig)


def _sizer_transition_figure() -> None:
    """Figure 3: the gap block's transition tail, exact against Monte Carlo."""
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    from doppler.detection import det_transition_tail

    B = 126
    lines = (HERE / "data" / "sizer_transition_B126.txt").read_text(
        encoding="utf-8"
    )
    n = int(re.search(r"N=(\d+)", lines).group(1))
    counts: dict[float, list[int]] = {}
    for m in re.finditer(r"^([\d.]+) (\d+) (\d+)$", lines, re.M):
        pe = float(m.group(1))
        counts.setdefault(pe, [0] * B)[int(m.group(2))] = int(m.group(3))
    fig, ax = plt.subplots(figsize=(7, 4.5))
    ks = np.arange(0, 61)
    for color, pe in zip(("C0", "C3"), sorted(counts)):
        exact = np.array([det_transition_tail(B, pe, int(k), 0) for k in ks])
        c = np.array(counts[pe])
        mc = np.array([c[int(k) :].sum() / n for k in ks])
        ax.plot(ks, exact, "-", color=color, label=f"exact, Pe = {pe:.5f}")
        ax.plot(
            ks, mc, "o", color=color, ms=4, label=f"Monte Carlo, Pe = {pe:.5f}"
        )
    ax.axvline(19, color="k", lw=1, ls=":")
    alpha = _design_alpha()
    ax.axhline(alpha, color="0.4", lw=1, ls="--")
    mant, expo = f"{alpha:.0e}".split("e")
    ax.text(
        0,
        alpha * 1.4,
        f"alpha = {mant} × 10$^{{{int(expo)}}}$",
        fontsize=8,
        color="0.3",
    )
    ax.text(20, 0.2, "k = 19", fontsize=8)
    ax.set_yscale("log")
    ax.set_ylim(1e-7, 1)
    ax.set_xlabel("transition threshold k (adjacent flips in a gap block)")
    ax.set_ylabel("P(N_c >= k), a gap block counted as data")
    ax.set_title("Transition count of a gap block, B = 126")
    ax.legend(fontsize=7)
    fig.tight_layout()
    fig.savefig(HERE / "sizer_transition_B126.png", dpi=110)
    plt.close(fig)


def build(write: bool = True) -> Report:
    global R
    R = Report(write=write)
    R.md("# detection — validation report")
    R.md()
    section_object()
    d = characterise()
    review(d)
    _sec_sizer()
    limits(d)
    R.executive(
        "detection",
        [
            "**Pick the family by the H0 law of the statistic you are "
            "thresholding, never by the nearest function.** At pfa = 5e-6 "
            "`det_threshold` returns 4.9409 and `det_q_inv` returns 4.4172 "
            "— both plausible, only one a sigma count, and nothing catches "
            f"the swap (§2.1, {R.ref('det_threshold_det_inv_both')}).",
            "**Coherent depth is free at the gate; non-coherent looks are "
            "not.** The non-coherent threshold grows with the look count, "
            "so `det_n_noncoh` re-derives it every iteration — sizing "
            "against a fixed threshold under-provisions every answer "
            "(§2.3).",
            f"**Estimating your own noise reference costs margin — budget "
            f"it.** {d.sens_db_16:.2f} dB at 16 samples, "
            f"{d.budget_100_1e3:.2f} dB at 100, at `pfa = 1e-3`, and more "
            f"at a tighter false-alarm budget. §2.4 has the table, indexed "
            f"by how many samples you can spare for the estimate. "
            f"`det_threshold_f` is what turns that uncertainty into a "
            f"threshold rather than a false-alarm surprise.",
            "**The non-coherent model does not break where the tree says "
            "it does.** It is monotone to 1024 looks and within 0.6 sigma "
            "of Monte-Carlo at 512, while `acq` bounds its search at 256 "
            "citing unreliability. Sensitivity may be sitting on the table "
            f"(§2.3, {R.ref('acq_core_states_twice_lines')} / #997).",
            "**These are design-time helpers and they fail closed** — `NaN` "
            "or `-1` for a probability out of range, `-1` for unachievable, "
            "`INT_MAX` for a look that can never compound, all in bounded "
            "time. A `NaN` threshold never fires; the `0.0` some returned "
            "before #1513 fired on every sample (§2.7).",
            "**On strongly anti-correlated terms the sizer understates Pfa "
            "at small B.** RRC 0.35 at B = 33 measures 1.39x the target, "
            f"and the cause is both the finite-block variance and a tail "
            f"heavier than Gaussian ({R.ref('rrc_finite_block_variance')}, "
            "#3571). The I&D pulse is unaffected.",
        ],
    )
    R.summary(
        "\n- Raw sweeps: `data/h0_rates.csv`, `data/fratio_penalty.csv`"
        "\n- The full Monte-Carlo envelope, at 10x these draw counts, is "
        "`make characterize` (subject `models`)"
    )
    R.emit(HERE / "results.md")
    return R


if __name__ == "__main__":
    if "--lengths" in sys.argv[1:]:
        for width in MARKER_LENGTHS:
            print(
                f"{width}:",
                tuple(
                    _shortest_marker(m, width, es_db)
                    for _, m, es_db in MARKER_COLUMNS
                ),
            )
        sys.exit(0)
    sys.exit(cli(build, HERE))
