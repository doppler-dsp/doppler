"""Part three of the correlator's report: `acq`, the shared DSSS
acquisition engine, through both front doors.

Not run on its own. `validate.py` in this folder renders the one report for
the one object (#2752 step 3.5,
docs/design/archive/correlator-step3.md section 7): the map
flavors, then the 2-D detector (`detector.py`), then this search, then the
burst front door (`burst_door.py`), numbered on from each other, with one
executive summary, one findings list and one limits table. `attach()` hands
this module the report it writes into.

One engine, two mode-fixed constructors. `BurstAcquisition` searches a
repeated preamble with coherent depth; `Acquisition` searches a continuous,
data-modulated stream and always window-tiles instead, because a multi-epoch
coherent axis aliases the data's own transitions across the whole Doppler
axis. The split is structural rather than a per-call knob, and that is the
first thing this report measures.

Everything the engine decides — coherent depth, look count, threshold — is
**derived at construction** from `(cn0_dbhz, pfa, pd, doppler_uncertainty)`.
So most of the certified envelope is about that derivation being visible,
self-consistent, and honest about what it could not achieve
(`underpowered`), rather than about a stream of samples.

The correlation surface itself is `Corr2D`'s and is certified separately;
the CFAR statistics are `detection`'s. Neither is re-derived here.
"""

from __future__ import annotations

import subprocess
from dataclasses import dataclass, field
from pathlib import Path

import numpy as np

from doppler.acquire.tests._acq_pfa import (
    PFA_RATIO_RATCHET,
    pfa_sigma,
    realized_pfa,
)
from doppler.acquire.tests._preamble import code_preamble
from doppler.correlation import Correlator
from doppler.tests._repo import build_dir, exe, repo_root
from doppler.tests._validation_common import Report
from doppler.wfm import PN, mls_poly

HERE = Path(__file__).resolve().parent
ROOT = repo_root(__file__)
#: The template Monte-Carlo (§2.28, §2.29) is C's: one trial loop, one set
#: of templates and one band-limited delay, in the harness. This report
#: renders its rows and decides in limits().
TEMPLATE_PD = exe(
    build_dir(__file__) / "native/validation/validate_acq_template_pd"
)
R = Report()


def attach(report: Report) -> None:
    """Write into `report`, the correlator report's, from here on."""
    global R
    R = report


SF = 31
SPC = 4
CHIP_RATE = 1.0e6
SEED = 20260824


def _code() -> np.ndarray:
    return np.asarray(
        PN(poly=mls_poly(5), seed=1, length=5).generate(SF)
    ).astype(np.uint8)


def _nrz(code: np.ndarray) -> np.ndarray:
    """The chips as the continuous search's reference: 0 -> +1, 1 -> -1.

    ``Acquisition`` took the 0/1 chips; ``Correlator(framing="continuous")``
    takes them as NRZ samples (#2752 step 4c), the mapping it applied.
    """
    return np.where(code & 1, -1, 1).astype(np.complex64)


def _epoch(code: np.ndarray, roll: int = 0) -> np.ndarray:
    s0 = np.repeat(np.where(code & 1, -1.0, 1.0), SPC)
    return np.roll(s0, roll).astype(np.complex64)


def _burst(code: np.ndarray, n_ep: int, roll: int = 0) -> np.ndarray:
    return np.tile(_epoch(code, roll), n_ep).astype(np.complex64)


def _noise(n: int, tag: int, sigma: float) -> np.ndarray:
    r = np.random.default_rng(SEED + tag)
    return (
        sigma * (r.standard_normal(n) + 1j * r.standard_normal(n)) / np.sqrt(2)
    ).astype(np.complex64)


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


@dataclass
class Data:
    """Everything §3 and §4 read, measured once in §2."""

    mode_rows: list[list[str]] = field(default_factory=list)
    mode_order: bool = False
    ref_worst: float = 0.0
    ref_rows: list[list[str]] = field(default_factory=list)
    cut_same: bool = False
    continuous_always_tiles: bool = False
    burst_uses_coherent: bool = False
    span_rows: list[list[str]] = field(default_factory=list)
    span_formula_ok: bool = False
    tiling_covers: bool = False
    anchor_rows: list[list[str]] = field(default_factory=list)
    anchors_distinct: bool = False
    anchor_stride_ok: bool = False
    localise_rows: list[list[str]] = field(default_factory=list)
    localise_exact: bool = False
    cn0_rows: list[list[str]] = field(default_factory=list)
    cn0_worst_db: float = 0.0
    thresh_rows: list[list[str]] = field(default_factory=list)
    thresh_rises_with_cells: bool = False
    underpowered_honest: bool = False
    raw_rows: list[list[str]] = field(default_factory=list)
    raw_rejects: bool = False
    raw_keeps_grid: bool = False
    reset_drains: bool = False
    state_exact: bool = False
    pfa_hat: float = 0.0
    pfa_ratio: float = 0.0
    pfa_sigma: float = 0.0
    pfa_within_ratchet: bool = False
    pd_measured: float = 0.0
    pd_model: float = 0.0
    pd_trials: int = 0
    pd_model_conservative: bool = False
    pd_model_close: bool = False
    tmpl_meta: list[str] = field(default_factory=list)
    tmpl_rows: list[dict[str, str]] = field(default_factory=list)
    drift_meta: list[str] = field(default_factory=list)
    drift_rows: list[dict[str, str]] = field(default_factory=list)


# ── 1. the object ─────────────────────────────────────────────────────


def section_object() -> None:
    R.md(
        "### 1.4 Part three: Acquisition — one engine, two mode-fixed "
        "front doors"
    )
    R.md()
    R.md(
        "`acq` jointly estimates a code phase and a Doppler bin and declares "
        "a detection when a CFAR statistic crosses an automatically sized "
        "threshold. The two constructors are not a convenience: a coherent "
        "slow-time axis can only ever resolve within one native span, and "
        "for a data-modulated stream a multi-epoch coherent axis aliases the "
        "data's transitions across the whole Doppler axis — a structural "
        "mislock rather than a graceful loss. So burst and continuous are "
        "fixed at construction."
    )
    R.md()
    R.table(
        ["page", "owns"],
        [
            [
                "[`docs/design/acq-surface.md`]"
                "(../../../../../../docs/design/acq-surface.md)",
                "the architecture, the aliasing argument, and what is open",
            ],
            [
                "parts one and two of this report (§2.1 to §2.18)",
                "the correlation surface — not re-derived here",
            ],
            [
                "[`detection`'s report](../../../../detection/tests/"
                "validation/detection/results.md)",
                "the Pd/threshold sizing this engine calls — not re-derived",
            ],
            [
                "`native/inc/doppler/correlator/correlator_core.h`",
                "the contract — the SSOT this report audits",
            ],
        ],
    )
    R.md("### 1.5 Acquisition's claim inventory")
    R.md()
    R.md(
        "Step 1 of `docs/dev/contributing/validation.md`. The C test is "
        "`test_correlator_search.c` (already substantial). Two claims had "
        "**zero mentions in either language**, and both are the kind that "
        "fail quietly."
    )
    R.md()
    R.table(
        ["header claim", "pinned where", "here"],
        [
            [
                "`samples_consumed` is a PER-HIT anchor; one push spanning "
                "several epochs emits several offsets",
                "**was nothing, in C or Python**",
                "§2.21",
            ],
            [
                "`noise_mode` selects the CFAR reference "
                "(mean/median/min/max)",
                "**was nothing, in C or Python** — only the default ran",
                "§2.26",
            ],
            [
                "burst picks the smallest coherent depth meeting `pd`",
                "C, at both ends of the range",
                "§2.19",
            ],
            [
                "continuous ALWAYS window-tiles, even inside one span",
                "C",
                "§2.19",
            ],
            [
                "a coherent axis resolves only within `chip_rate/(2*sf)`",
                "C",
                "§2.20",
            ],
            [
                "tiling covers the requested uncertainty on both sides",
                "C, with a coverage sweep",
                "§2.20",
            ],
            [
                "`cn0_dbhz_est` inverts the sizing relationship",
                "C, against injected AWGN",
                "§2.25",
            ],
            [
                "a tighter uncertainty lowers the per-cell threshold",
                "C partially — measured as a relationship here",
                "§2.22",
            ],
            [
                "`configure_search_raw` bounds-checks and keeps the prior "
                "grid on failure",
                "C",
                "§2.27",
            ],
            [
                "`reset` drains the ring and the accumulator",
                "C + Python",
                "§2.27",
            ],
            ["the state triplet round-trips", "C + Python", "§2.27"],
            [
                "`acq_create_burst_template` searches any repeated preamble "
                "by its samples; the zone and the delay straddle come from "
                "its own correlation",
                "C, against closed forms (chirp, Zadoff-Chu, QPSK, RRC)",
                "§2.28",
            ],
            [
                "`pd_predicted` holds for a template as for a code",
                "**was nothing** — the inputs were pinned, never the "
                "output over noise",
                "§2.28",
            ],
            [
                "`doppler_rate` caps the burst depth at "
                "`f_epoch/sqrt(2*rate)`",
                "C, both constructors, sabotage-proven",
                "§2.29",
            ],
        ],
    )


# ── 2. characterisation ───────────────────────────────────────────────


def characterise() -> Data:
    d = Data()
    _sec_modes(d)
    _sec_span(d)
    _sec_anchor(d)
    _sec_threshold(d)
    _sec_realized_pfa(d)
    _sec_measured_pd(d)
    _sec_cn0(d)
    _sec_noisemode(d)
    _sec_lifecycle(d)
    _template_harness(d)
    _sec_templates(d)
    _sec_drift(d)
    return d


def _template_harness(d: Data) -> None:
    """Run the template Monte-Carlo and parse its two CSV blocks.

    A missing binary is a hard failure rather than a skip: a skipped
    measurement is indistinguishable from a passing one in a log, and
    §2.28-§2.29 come from nowhere else. `make build` builds it, and CI
    builds before it runs any Python.
    """
    if not TEMPLATE_PD.exists():
        raise SystemExit(
            f"acq: {TEMPLATE_PD.relative_to(ROOT)} is not built — run "
            f"`make build` first. §2.28-§2.29 are its measurements."
        )
    out = subprocess.run(
        [str(TEMPLATE_PD), "--emit"],
        capture_output=True,
        text=True,
        check=True,
    ).stdout
    block: list[dict[str, str]] = []
    header: list[str] = []
    for line in out.splitlines():
        if line.startswith("# pd "):
            d.tmpl_meta, block, header = line[5:].split(","), d.tmpl_rows, []
        elif line.startswith("# drift "):
            d.drift_meta, block, header = line[8:].split(","), d.drift_rows, []
        elif not header:
            header = line.split(",")
        else:
            block.append(dict(zip(header, line.split(","))))


def _pd_verdict(r: dict[str, str]) -> tuple[bool, float]:
    """(never optimistic, measured - predicted): §2.24's two bounds read."""
    pred, meas, se = float(r["pred"]), float(r["meas"]), float(r["se"])
    return meas >= pred - 2.0 * se, meas - pred


def _sec_templates(d: Data) -> None:
    """Does `pd_predicted` hold for a preamble that is not a code?"""
    D, trials, pfa = d.tmpl_meta
    R.md("### 2.28 Any repeated preamble: the Pd a template delivers")
    R.md()
    R.md(
        "`acq_create_burst_template()` searches a preamble by its samples "
        "(doppler#1470). What a code knows analytically -- the peak zone, "
        "the delay straddle -- comes from the template's own correlation, "
        "and `test_correlator_search.c` pins those inputs against closed "
        "forms. "
        "This measures the OUTPUT: §2.24's method, one frame of "
        f"D = {D} repetitions per trial with the grid pinned, Doppler "
        "uniform over the span, a continuous band-limited delay, AWGN from "
        f"the shipped `awgn`, pfa {pfa}, {trials} trials a row. Each "
        "template runs at the C/N0 where the engine itself predicts 0.3, "
        "0.6 and 0.9, so a wrong slope shows. The code runs through the "
        "same harness as the control and lands on §2.24, so any gap in the "
        "other rows is the engine's; it then runs at the same three design "
        "points, because §2.24's one point is 0.65 and the constructors "
        "default to pd = 0.9. Measured by "
        "`native/validation/acq_template_pd.c`; `|delay err|` is the mean "
        "distance of the reported delay from the injected one, in samples."
    )
    R.md()
    rows = []
    for r in d.tmpl_rows:
        ok, gap = _pd_verdict(r)
        rows.append(
            [
                r["preamble"],
                f"{float(r['cn0']):.2f}",
                f"{float(r['pred']):.3f}",
                f"{float(r['meas']):.3f}",
                f"{float(r['se']):.3f}",
                f"{gap:+.3f}",
                f"{float(r['delay_err']):.2f}",
                "yes" if ok else "**no**",
            ]
        )
    R.table(
        [
            "preamble",
            "C/N0",
            "`pd_predicted`",
            "measured",
            "+/- (1 sigma)",
            "gap",
            "|delay err|",
            "never optimistic?",
        ],
        rows,
    )
    R.md()
    R.md(
        "Every row is conservative, the side the model is built to err "
        "on. The code's margin thins toward the default: +0.09 and +0.10 "
        "at 0.3 and 0.6, +0.03 at 0.9. So the 0.9 row is the one that "
        "would see a model whose slope is wrong at the top, and the spot "
        "check asserts it: a sabotage that made the model 0.08 optimistic "
        "at 0.9 for the code alone (0.02 at 0.65) turned that row red and "
        "left the 0.65 control green. Its resolution is that margin plus "
        "2 sigma, about 0.05: a uniform +0.04 is absorbed, because the "
        "harness finds the design point through the model it tests. QPSK "
        "and Zadoff-Chu are conservative by ~0.04, the SHAPED QPSK by "
        "0.05-0.10, the chirp by up to ~0.12 -- a chirp's correlation peak "
        "slides along its delay-Doppler ridge (~0.3 samples) instead of "
        "shrinking, so the zero-delay rotation loss the model charges "
        "overstates it. The shaped QPSK was OPTIMISTIC by 0.02-0.03 until "
        "the model priced the CFAR reference the gate divides by "
        f"({R.ref('shaped_pd_optimistic')}, "
        "doppler#1483, doppler#1501). "
        "Zadoff-Chu's delay error is whole samples at 0.9 because its "
        "Doppler sensitivity moves the peak: the capture's refine, not the "
        "detector, owns the exact start."
    )
    R.md()


def _sec_drift(d: Data) -> None:
    """Does a Doppler rate keep the prediction honest?"""
    name, reps, rate, trials = d.drift_meta
    R.md("### 2.29 A Doppler rate caps the coherent depth")
    R.md()
    R.md(
        "A Doppler rate moves the carrier during a block and smears it "
        "across slow-time rows, a loss the Pd model does not carry. The "
        "burst constructors take `doppler_rate` (doppler#1482) and cap the "
        "depth at `f_epoch/sqrt(2*rate)` -- the drift rule the continuous "
        "engine already applies to its block depth. Measured on "
        f"{reps} repetitions of {name} at 1 MS/s (`f_epoch` = 7874 Hz) "
        f"under a {float(rate) / 1e6:.1f} MHz/s ramp, sized by the engine "
        f"at a C/N0 where it alone wants a deep block, {trials} trials a "
        "row. The ramp-free row is the control."
    )
    R.md()
    rows = []
    for r in d.drift_rows:
        ok, gap = _pd_verdict(r)
        rows.append(
            [
                r["row"],
                r["depth"],
                f"{float(r['pred']):.3f}",
                f"{float(r['meas']):.3f}",
                f"{float(r['se']):.3f}",
                f"{gap:+.3f}",
                "yes" if ok else "**no**",
            ]
        )
    R.table(
        [
            "engine",
            "D",
            "`pd_predicted`",
            "measured",
            "+/- (1 sigma)",
            "gap",
            "never optimistic?",
        ],
        rows,
    )
    R.md()
    R.md(
        "Not told the rate, the engine is sized at the depth the Pd target "
        "alone picks and promises a Pd the ramp takes away. Told it, the "
        "depth is capped, the engine reports `underpowered`, and it "
        "predicts the Pd it delivers. A caller learns at construction that "
        "this link cannot be closed coherently, instead of from a quiet "
        "stream."
    )
    R.md()


def _sec_modes(d: Data) -> None:
    R.md("### 2.19 The two front doors choose different machinery")
    R.md()
    code = _code()
    rows = []
    for name, obj in (
        (
            "burst, strong signal",
            Correlator(
                code_preamble(code, SPC),
                reps=8,
                framing="burst",
                sample_rate=CHIP_RATE * SPC,
                cn0_dbhz=70.0,
            ),
        ),
        (
            "burst, weak signal",
            Correlator(
                code_preamble(code, SPC),
                reps=8,
                framing="burst",
                sample_rate=CHIP_RATE * SPC,
                cn0_dbhz=30.0,
            ),
        ),
        (
            "continuous, no uncertainty",
            Correlator(
                _nrz(code),
                framing="continuous",
                sample_rate=SPC * CHIP_RATE,
                chip_rate=CHIP_RATE,
                symbol_rate=2000.0,
                cn0_dbhz=70.0,
                doppler_uncertainty=0.0,
            ),
        ),
        (
            "continuous, wide uncertainty",
            Correlator(
                _nrz(code),
                framing="continuous",
                sample_rate=SPC * CHIP_RATE,
                chip_rate=CHIP_RATE,
                symbol_rate=2000.0,
                cn0_dbhz=70.0,
                doppler_uncertainty=40e3,
            ),
        ),
    ):
        rows.append(
            [
                name,
                str(obj.doppler_bins),
                str(obj.n_noncoh),
                f"{obj.doppler_res_hz:.1f}",
            ]
        )
    R.table(
        ["configuration", "doppler_bins", "n_noncoh", "doppler_res_hz"], rows
    )
    d.mode_rows = rows
    strong = Correlator(
        code_preamble(code, SPC),
        reps=8,
        framing="burst",
        sample_rate=CHIP_RATE * SPC,
        cn0_dbhz=70.0,
    )
    weak = Correlator(
        code_preamble(code, SPC),
        reps=8,
        framing="burst",
        sample_rate=CHIP_RATE * SPC,
        cn0_dbhz=30.0,
    )
    d.burst_uses_coherent = strong.doppler_bins < weak.doppler_bins
    cont = Correlator(
        _nrz(code),
        framing="continuous",
        sample_rate=SPC * CHIP_RATE,
        chip_rate=CHIP_RATE,
        symbol_rate=2000.0,
        cn0_dbhz=70.0,
        doppler_uncertainty=0.0,
    )
    d.continuous_always_tiles = cont.doppler_bins == 1
    R.md(
        f"**Burst spends its budget on coherent depth**: a strong signal "
        f"needs {strong.doppler_bins} bin(s) where a weak one exhausts to "
        f"{weak.doppler_bins}. **Continuous never does** — even with no "
        f"uncertainty prior at all it reports "
        f"`doppler_bins = {cont.doppler_bins}` and buys its margin from "
        f"non-coherent looks instead. That is the aliasing footgun closed "
        f"structurally rather than priced as a tunable loss."
    )
    R.md()


def _sec_span(d: Data) -> None:
    R.md("### 2.20 The native span, and what tiling is for")
    R.md()
    span = CHIP_RATE / (2.0 * SF)
    code = _code()
    rows, csv = [], []
    ok = True
    for mult in (0.5, 0.95, 2.0, 4.0):
        unc = mult * span
        a = Correlator(
            code_preamble(code, SPC),
            reps=8,
            framing="burst",
            sample_rate=CHIP_RATE * SPC,
            cn0_dbhz=60.0,
            doppler_uncertainty=unc,
        )
        # The searched reach is doppler_bins * doppler_res_hz / 2, and it has
        # no accessor. doppler_span_hz is the NATIVE span -- a constant of the
        # geometry that does not move when tiling engages, which is documented
        # and still easy to read as coverage. See finding
        # `searched_doppler_unreported`.
        reach = a.doppler_bins * a.doppler_res_hz / 2.0
        ok &= reach >= unc - 1e-6
        rows.append(
            [
                f"{mult:g} x span",
                f"{unc:.0f}",
                str(a.doppler_bins),
                f"{a.doppler_span_hz:.0f}",
                f"{reach:.0f}",
            ]
        )
        csv.append([mult, unc, a.doppler_bins, a.doppler_span_hz, reach])
    R.table(
        [
            "requested uncertainty",
            "Hz",
            "doppler_bins",
            "doppler_span_hz",
            "searched reach (derived)",
        ],
        rows,
    )
    _csv(
        HERE / "data" / "span.csv",
        "mult,unc_hz,bins,native_span_hz,reach_hz",
        csv,
    )
    d.span_rows = rows
    d.tiling_covers = ok
    d.span_formula_ok = abs(span - CHIP_RATE / (2.0 * SF)) < 1e-9
    R.md(
        f"The native span is `chip_rate/(2*sf)` = **{span:.0f} Hz** for this "
        f"geometry. Beyond it, coherent depth cannot help — more depth "
        f"subdivides the same fixed range more finely — so the engine tiles "
        f"the requested uncertainty with parallel frequency windows instead. "
        f"The reach covers the request in every row, which is the contract "
        f"that matters: an uncovered corner of the uncertainty is a signal "
        f"the engine cannot see and does not say so. Raw sweep: "
        f"`data/span.csv`."
    )
    R.md()


def _sec_anchor(d: Data) -> None:
    R.md("### 2.21 `samples_consumed` is a per-HIT anchor")
    R.md()
    R.md(
        "Documented as *\"the raw sample offset this detection's epoch ended "
        "at ... instead of reusing one message-level timestamp for every "
        'hit"*, and pinned by nothing in either language. The failure it '
        "guards against is quiet: stamping every hit from one call with the "
        "same offset still detects in the right place, and only a caller "
        "correlating hits to wall-clock would notice."
    )
    R.md()
    code = _code()
    a = Correlator(
        code_preamble(code, SPC),
        reps=4,
        framing="burst",
        sample_rate=CHIP_RATE * SPC,
        cn0_dbhz=60.0,
    )
    a.configure_search_raw(doppler_bins=4, n_noncoh=1)
    hits = a.push(_burst(code, 24))
    anchors = [int(h["samples_consumed"]) for h in hits]
    rows = [[str(i), str(v)] for i, v in enumerate(anchors[:6])]
    R.table(["hit", "samples_consumed"], rows)
    d.anchor_rows = rows
    d.anchors_distinct = len(set(anchors)) == len(anchors) and all(
        b > a_ for a_, b in zip(anchors, anchors[1:])
    )
    strides = {b - a_ for a_, b in zip(anchors, anchors[1:])}
    d.anchor_stride_ok = len(strides) == 1 and len(anchors) >= 2
    R.md(
        f"{len(anchors)} hits from **one** push, every anchor distinct and "
        f"strictly increasing, with a single stride of "
        f"{next(iter(strides)) if strides else 0} samples — one dump's worth "
        f"of input. A caller can therefore timestamp each detection "
        f"independently."
    )
    R.md()
    R.md("#### and the peak lands where the code phase was rolled")
    R.md()
    rows = []
    ok = True
    for roll in (0, 5, 17, SF * SPC - 3):
        b = Correlator(
            code_preamble(code, SPC),
            reps=4,
            framing="burst",
            sample_rate=CHIP_RATE * SPC,
            cn0_dbhz=60.0,
        )
        b.configure_search_raw(doppler_bins=4, n_noncoh=1)
        h = b.push(_burst(code, 8, roll))
        got = int(h[0]["col"]) if len(h) else -1
        ok &= got == roll
        rows.append([str(roll), str(got), "yes" if got == roll else "**NO**"])
    R.table(["code phase injected", "code_phase reported", "match"], rows)
    d.localise_rows = rows
    d.localise_exact = ok
    R.md(
        "Exact at four phases including the wrap-around shoulder — the code "
        "phase is a sample index into the epoch, not a chip index, which is "
        "the detail a caller integrating with a despreader has to get right."
    )
    R.md()


def _sec_threshold(d: Data) -> None:
    R.md("### 2.22 The threshold is a function of the cell count")
    R.md()
    R.md(
        "The per-cell false-alarm rate is the system rate divided across "
        "every searched cell, so a search that grows also raises the bar on "
        "each cell. That is the price of coverage, and it is why a tighter "
        "uncertainty prior makes a **more sensitive** detector rather than "
        "merely a faster one."
    )
    R.md()
    code = _code()
    span = CHIP_RATE / (2.0 * SF)
    rows, csv = [], []
    etas = []
    for mult in (0.25, 0.5, 1.0, 2.0, 4.0):
        a = Correlator(
            code_preamble(code, SPC),
            reps=8,
            framing="burst",
            sample_rate=CHIP_RATE * SPC,
            cn0_dbhz=45.0,
            doppler_uncertainty=mult * span,
        )
        etas.append(a.eta)
        rows.append(
            [
                f"{mult:g} x span",
                str(a.doppler_bins),
                f"{a.pfa_cell:.3e}",
                f"{a.eta:.4f}",
                str(bool(a.underpowered)),
            ]
        )
        csv.append([mult, a.doppler_bins, a.pfa_cell, a.eta])
    R.table(
        [
            "uncertainty",
            "doppler_bins",
            "pfa per cell",
            "threshold eta",
            "underpowered",
        ],
        rows,
    )
    _csv(HERE / "data" / "threshold.csv", "mult,bins,pfa_cell,eta", csv)
    d.thresh_rows = rows
    d.thresh_rises_with_cells = etas[-1] >= etas[0]
    R.md(
        f"The threshold rises from {etas[0]:.3f} to {etas[-1]:.3f} across a "
        f"16x range of uncertainty. A caller who can bound the Doppler "
        f"tighter is buying sensitivity, not just runtime. No engine here "
        f"meets `pd` at 45 dB-Hz with eight repetitions (`underpowered`), so "
        f"`doppler_bins` is the sizer's best-effort depth -- the one with the "
        f"most burst Pd above that depth's own false-alarm floor -- and "
        f"re-pricing a gate can reorder that ranking: the tiled rows moved "
        f"from D = 1 to D = 7 inside each tile when the gate began counting "
        f"the interpolated rows (doppler#2218)."
    )
    R.md()
    weak = Correlator(
        code_preamble(code, SPC),
        reps=2,
        framing="burst",
        sample_rate=CHIP_RATE * SPC,
        cn0_dbhz=10.0,
    )
    strong = Correlator(
        code_preamble(code, SPC),
        reps=8,
        framing="burst",
        sample_rate=CHIP_RATE * SPC,
        cn0_dbhz=70.0,
    )
    d.underpowered_honest = bool(weak.underpowered) and not bool(
        strong.underpowered
    )
    R.md(
        f"**The engine says when it could not meet the request.** At "
        f"`cn0_dbhz = 10` with two repetitions `underpowered` is "
        f"{bool(weak.underpowered)}, and at 70 dB-Hz with eight it is "
        f"{bool(strong.underpowered)}. The flag is the difference between a "
        f"detector that is configured for the link and one that merely "
        f"constructed."
    )
    R.md()


def _sec_measured_pd(d: Data) -> None:
    """Does `pd_predicted` describe the Pd a caller gets over the prior?"""
    R.md("### 2.24 The Pd it delivers, against the Pd it predicts")
    R.md()
    R.md(
        "`pd_predicted` is the AVERAGE Pd over the straddle priors -- Doppler "
        "uniform across the searched band, code phase uniform across a "
        "sample. Nothing measured that average until doppler#1183: the model "
        "read 0.47 at this design point where the engine delivered 0.72, and "
        "the gap had two causes the report could not see. The full-band "
        "search never looked at its outermost native bin at an even depth "
        "(1/D of the prior undetectable, a Pd CEILING no C/N0 lifts), and "
        "the model derated scalloping over a native bin while the peak "
        "search samples an interpolated one. Measured here the way the model "
        "is defined: one preamble frame per trial, Doppler uniform over "
        "+/-span, code phase uniform in quarter-sample steps, AWGN at the "
        "design C/N0."
    )
    R.md()
    cn0, D, trials = 50.0, 8, 300
    a = Correlator(
        code_preamble(_code(), SPC),
        reps=D,
        framing="burst",
        sample_rate=CHIP_RATE * SPC,
        cn0_dbhz=cn0,
        pfa=1e-3,
    )
    a.configure_search_raw(D, 1)
    code = _code()
    fs = CHIP_RATE * SPC
    nx = code.size * SPC
    n = D * nx
    span = CHIP_RATE / (2.0 * code.size)
    snr = float(np.sqrt(10.0 ** (cn0 / 10.0) / fs))
    sigma_q = 1.0 / (snr * np.sqrt(2.0))
    OS = 4
    pre_os = np.tile(np.repeat(np.where(code & 1, -1.0, 1.0), SPC * OS), D)
    rng = np.random.default_rng(1183)
    k = np.arange(n)
    hits = 0
    for _ in range(trials):
        f = rng.uniform(-span, span)
        off = int(rng.integers(0, nx * OS))
        sig = np.roll(pre_os, off)[::OS] * np.exp(2j * np.pi * f / fs * k)
        noise = sigma_q * (
            rng.standard_normal(n) + 1j * rng.standard_normal(n)
        )
        a.reset()
        hits += len(a.push((sig + noise).astype(np.complex64))) > 0
    d.pd_measured = hits / trials
    d.pd_model = float(a.pd_predicted)
    d.pd_trials = trials
    se = float(
        np.sqrt(max(d.pd_measured * (1 - d.pd_measured), 1e-9) / trials)
    )
    d.pd_model_conservative = d.pd_measured >= d.pd_model - 2.0 * se
    d.pd_model_close = d.pd_measured - d.pd_model <= 0.15
    R.table(
        [
            "design point",
            "`pd_predicted`",
            "measured",
            "+/- (1 sigma)",
            "trials",
        ],
        [
            [
                f"D={D}, {cn0:.0f} dB-Hz, full span",
                f"{d.pd_model:.3f}",
                f"{d.pd_measured:.3f}",
                f"{se:.3f}",
                str(trials),
            ]
        ],
    )
    R.md()
    R.md(
        f"The model is conservative by {d.pd_measured - d.pd_model:+.3f}. "
        f"What remains is the H1 face of {R.ref('pfa_over_delivered')}'s "
        "mechanism: the detector takes "
        "the maximum over an interpolated surface, and the Marcum form "
        "credits the on-grid cell only. That is the right side to err on "
        "for sizing; on H0 the same maximum is priced since doppler#2218."
    )
    R.md()


def _sec_cn0(d: Data) -> None:
    R.md("### 2.25 The reported C/N0 tracks the injected one")
    R.md()
    R.md(
        "`cn0_dbhz_est` inverts the same C/N0 <-> per-sample-SNR "
        "relationship the engine sizes itself with, which makes it "
        "comparable to the `cn0_dbhz` a caller passed in — unlike a raw "
        "per-sample or coherently-integrated ratio, which would scale with "
        "`spc` and the depth."
    )
    R.md()
    code = _code()
    rows, csv = [], []
    worst = 0.0
    n = 16 * SF * SPC
    for tag, cn0 in enumerate((55.0, 60.0, 65.0)):
        # amplitude for the target C/N0 at this sample rate
        fs = CHIP_RATE * SPC
        sigma = float(np.sqrt(fs / (10 ** (cn0 / 10.0))))
        x = (_burst(code, 16) + _noise(n, 30 + tag, sigma)).astype(
            np.complex64
        )
        a = Correlator(
            code_preamble(code, SPC),
            reps=8,
            framing="burst",
            sample_rate=CHIP_RATE * SPC,
            cn0_dbhz=cn0,
        )
        a.configure_search_raw(doppler_bins=8, n_noncoh=1)
        h = a.push(x)
        est = float(h[0]["cn0_dbhz_est"]) if len(h) else float("nan")
        err = abs(est - cn0)
        worst = max(worst, err)
        rows.append([f"{cn0:.0f}", f"{est:.2f}", f"{err:.2f}"])
        csv.append([cn0, est, err])
    R.table(["injected C/N0 (dB-Hz)", "reported", "error (dB)"], rows)
    _csv(HERE / "data" / "cn0.csv", "injected,reported,err_db", csv)
    d.cn0_rows = rows
    d.cn0_worst_db = worst
    R.md(
        f"Worst **{worst:.2f} dB** over three levels. The header is explicit "
        f"that this saturates once the true C/N0 exceeds what the code and "
        f"geometry can resolve — the estimate is then reading the code's own "
        f"autocorrelation sidelobes rather than the noise, which is a real "
        f"ceiling and not a fault. Raw sweep: `data/cn0.csv`."
    )
    R.md()


#: A narrow search's reference bound, `correlator_core.h`: 65 roundings.
REF_BOUND = 65.0 * 2.0**-24


def section_narrow(d: Data) -> None:
    """A deep search of one tile: its reference, and how its stream is cut."""
    R.md("### 2.34 A narrow search: its reference, and one answer however fed")
    R.md()
    R.md(
        "A coherent search of one tile decides its surface a strip of "
        "delays at a time and transforms each epoch as it arrives "
        "([design](../../../../../../docs/design/acq-surface.md"
        "#182-cadence-state-and-the-carrier)). `noise_est` is compared with "
        "the mean "
        "magnitude of `surface_complex()`, taken here in double, and the "
        "same stream is given whole, an epoch a push and 1,000 samples a "
        "push, on one thread and on three."
    )
    R.md()
    chips = np.random.default_rng(SEED + 34).integers(0, 2, 512)
    same = True
    # Each depth at a design C/N0 it meets in one look.
    for depth, cn0 in ((40, 50.0), (200, 40.0)):
        amp = 1.5 * np.sqrt(10.0 ** (cn0 / 10.0) / 6.0e6)
        worst = 0.0
        epoch = np.repeat(np.where(chips & 1, -1.0, 1.0), 2)
        # The first engine takes the block whole and is the reference.
        runs: list[tuple[bytes, float]] = []
        d_bins = 0
        for threads in (1, 3):
            for step in (0, epoch.size, 1000):
                a = Correlator(
                    _nrz(chips.astype(np.uint8)),
                    framing="continuous",
                    sample_rate=6.0e6,
                    chip_rate=3.0e6,
                    cn0_dbhz=cn0,
                    code_only_epochs=depth,
                )
                a.set_threads(threads)
                d_bins = int(a.surface_rows)
                n = int(a.doppler_bins) * epoch.size
                x = amp * np.tile(np.roll(epoch, 300), n // epoch.size)
                x = (x + _noise(n, 340 + depth, 1.0)).astype(np.complex64)
                hits = [
                    a.push(x[k : k + (step or n)])
                    for k in range(0, n, step or n)
                ]
                h = np.concatenate(hits)
                z = np.empty(a.surface_rows * a.lag_bins, dtype=np.complex64)
                got = a.surface_complex(z)
                same = same and len(h) > 0 and got == z.size
                same = same and int(a.n_noncoh) == 1
                mean = float(np.mean(np.abs(z.astype(np.complex128))))
                noise = float(h[0]["noise_est"]) if len(h) else 0.0
                worst = max(worst, abs(noise / mean - 1.0))
                runs.append((h.tobytes(), noise))
        same = same and all(r == runs[0] for r in runs)
        d.ref_worst = max(d.ref_worst, worst)
        d.ref_rows.append([str(d_bins), "1024", f"{worst:.1e}"])
    d.cut_same = same
    R.table(
        ["surface rows", "delays", "reference against the mean"], d.ref_rows
    )
    R.md(
        f"The bound is {REF_BOUND:.1e}, relative. All six runs of each row "
        f"{'give' if same else 'DO NOT give'} the same hits, every field."
    )
    R.md()


def _sec_noisemode(d: Data) -> None:
    R.md("### 2.26 The CFAR reference is a choice, worth ~15 dB")
    R.md()
    R.md(
        "`noise_mode` picks how the reference cells are aggregated, and it "
        "had zero mentions in `test_correlator_search.c` and zero in "
        "`test_acq.py` — "
        "only the default was ever exercised. It is the denominator of the "
        "gating statistic, so the choice moves the engine's whole "
        "sensitivity."
    )
    R.md()
    code = _code()
    n = 16 * SF * SPC
    x = (_burst(code, 16) + _noise(n, 77, 0.6)).astype(np.complex64)
    rows = []
    stats = {}
    for mode in ("mean", "median", "min", "max"):
        a = Correlator(
            code_preamble(code, SPC),
            reps=8,
            framing="burst",
            sample_rate=CHIP_RATE * SPC,
            cn0_dbhz=55.0,
            noise_mode=mode,
        )
        a.configure_search_raw(doppler_bins=8, n_noncoh=1)
        h = a.push(x)
        if len(h):
            stat, noise = float(h[0]["test_stat"]), float(h[0]["noise_est"])
            stats[mode] = stat
            rows.append([mode, str(len(h)), f"{noise:.4f}", f"{stat:.2f}"])
        else:
            rows.append([mode, "0", "—", "no detection"])
    R.table(["noise_mode", "hits", "noise_est", "test_stat"], rows)
    d.mode_rows = d.mode_rows + rows
    # The ordering test_correlator_search.c pins (its noise-mode block),
    # relation for
    # relation: min divides by the smallest reference cell, so it is
    # strictly above mean and median; max is at or below mean. A pair is
    # compared only when both modes detected, since an aggressive enough
    # reference may legitimately suppress detection -- and mean and min
    # must both detect, or the comparison is vacuous.
    have = stats.keys()
    d.mode_order = (
        "mean" in have
        and "min" in have
        and stats["min"] > stats["mean"]
        and ("median" not in have or stats["min"] > stats["median"])
        and ("max" not in have or stats["max"] <= stats["mean"])
    )
    R.md(
        "Dividing by the smallest reference cell is a far more optimistic "
        "detector than dividing by the largest, so `min` produces the "
        "biggest statistic and `max` the smallest — and at a given signal "
        "level `max` can legitimately suppress detection entirely. That is "
        "the point of offering the choice, and it is now asserted as an "
        "ordering rather than left to the default."
    )
    R.md()


def _sec_lifecycle(d: Data) -> None:
    R.md("### 2.27 configure_search_raw, reset and the state triplet")
    R.md()
    code = _code()
    a = Correlator(
        code_preamble(code, SPC),
        reps=8,
        framing="burst",
        sample_rate=CHIP_RATE * SPC,
        cn0_dbhz=60.0,
    )
    before = (a.doppler_bins, a.n_noncoh)
    rows = []
    bad = 0
    for db, nc in ((0, 1), (9, 1), (4, 0)):
        # The C entry point returns -1; the binding turns that into a
        # ValueError and returns None on success, so "refused" is the
        # exception rather than the return value. Worth stating: a caller
        # porting C code that checks `rc != 0` would find every call
        # succeeding, because None is falsy in a different way.
        try:
            a.configure_search_raw(doppler_bins=db, n_noncoh=nc)
            refused = False
        except (ValueError, MemoryError, TypeError):
            refused = True
        bad += int(refused)
        rows.append(
            [f"({db}, {nc})", "refused" if refused else "**ACCEPTED**"]
        )
    d.raw_rejects = bad == 3
    d.raw_keeps_grid = (a.doppler_bins, a.n_noncoh) == before
    rows.append(
        [
            "grid after the refusals",
            f"({a.doppler_bins}, {a.n_noncoh}) — unchanged"
            if d.raw_keeps_grid
            else "**MOVED**",
        ]
    )
    a.configure_search_raw(doppler_bins=4, n_noncoh=2)
    rows.append([" (4, 2) — in range", f"({a.doppler_bins}, {a.n_noncoh})"])
    R.table(["configure_search_raw(doppler_bins, n_noncoh)", "result"], rows)
    d.raw_rows = rows
    R.md(
        "Out-of-range arguments are refused **and the engine keeps its prior "
        "grid** — the failure mode that matters, because a partially "
        "reconfigured search would produce detections against a threshold "
        "ladder derived for a different cell count."
    )
    R.md()
    b = Correlator(
        code_preamble(code, SPC),
        reps=4,
        framing="burst",
        sample_rate=CHIP_RATE * SPC,
        cn0_dbhz=60.0,
    )
    b.configure_search_raw(doppler_bins=4, n_noncoh=1)
    b.push(_burst(code, 3)[: SF * SPC // 2])
    b.reset()
    fresh = Correlator(
        code_preamble(code, SPC),
        reps=4,
        framing="burst",
        sample_rate=CHIP_RATE * SPC,
        cn0_dbhz=60.0,
    )
    fresh.configure_search_raw(doppler_bins=4, n_noncoh=1)
    x = _burst(code, 8)
    d.reset_drains = [h.tolist()[:2] for h in b.push(x)] == [
        h.tolist()[:2] for h in fresh.push(x)
    ]
    s = Correlator(
        code_preamble(code, SPC),
        reps=4,
        framing="burst",
        sample_rate=CHIP_RATE * SPC,
        cn0_dbhz=60.0,
    )
    s.configure_search_raw(doppler_bins=4, n_noncoh=1)
    # A prefix that is not a whole number of epochs: the code then sits
    # 100 samples into the resumed frames, so a fresh instance (no
    # state) reads another code phase and the comparison can fail.
    s.push(_burst(code, 2)[:100])
    blob = s.get_state()
    t = Correlator(
        code_preamble(code, SPC),
        reps=4,
        framing="burst",
        sample_rate=CHIP_RATE * SPC,
        cn0_dbhz=60.0,
    )
    t.configure_search_raw(doppler_bins=4, n_noncoh=1)
    t.set_state(blob)
    # Every field of every hit, the statistics included (as the map's and
    # the detector's resume limits compare their whole output), and at
    # least one hit: two empty lists would agree vacuously.
    # The first nine fields: the tuple push() returned before #2752.
    hs = [h.tolist()[:9] for h in s.push(x)]
    ht = [h.tolist()[:9] for h in t.push(x)]
    d.state_exact = len(hs) >= 1 and hs == ht
    R.md(
        f"A reset mid-frame leaves the engine behaving like a fresh one "
        f"(**{d.reset_drains}**), and a mid-stream state blob resumes into a "
        f"fresh instance (**{d.state_exact}**)."
    )
    R.md()


def _sec_realized_pfa(d: Data) -> None:
    """Does the detector deliver the false-alarm rate it was asked for?"""
    R.md("### 2.23 The rate it delivers, against the rate it was asked for")
    R.md()
    R.md(
        "Every claim above is about how the threshold is DERIVED. This one "
        "asks the only question a caller actually cares about: push pure "
        "noise, count hits, compare against the configured `pfa`. The CFAR "
        "statistic is scale-invariant, so one number characterises it."
    )
    R.md()

    def _engine() -> Correlator:
        a = Correlator(
            code_preamble(_code(), SPC),
            reps=8,
            framing="burst",
            sample_rate=CHIP_RATE * SPC,
            cn0_dbhz=45.0,
        )
        a.configure_search_raw(doppler_bins=8, n_noncoh=1)
        return a

    target = 1e-3
    e0 = _engine()
    frame = e0.code_bins * e0.doppler_bins
    # 60,000 frames: enough that the ratchet below passes an on-target
    # detector (about 0.1% false red) and refuses the native pricing in about
    # 98 runs of 100 (see PFA_RATIO_RATCHET; the exact guard is the C pin).
    n = 60000
    d.pfa_hat = realized_pfa(_engine, frame, n, seed=5)
    d.pfa_ratio = d.pfa_hat / target
    d.pfa_sigma = pfa_sigma(d.pfa_hat, target, n)
    d.pfa_within_ratchet = d.pfa_ratio <= PFA_RATIO_RATCHET
    R.table(
        ["target pfa", "realized", "ratio", "sigma", "frames"],
        [
            [
                f"{target:.0e}",
                f"{d.pfa_hat:.2e}",
                f"{d.pfa_ratio:.2f}x",
                f"{d.pfa_sigma:+.1f}",
                str(n),
            ]
        ],
    )
    R.md(
        f"The detector delivers **{d.pfa_ratio:.2f}x** the false-alarm rate "
        f"it was configured for ({d.pfa_sigma:+.1f} sigma over {n} noise "
        f"frames). This run is deliberately cheap enough for "
        f"`make validate-check`, so read it as a ratchet check rather than "
        f"as the estimate: at a 1e-3 target, {n} frames give ~{n * 1e-3:.0f} "
        f"expected hits and a Poisson spread near "
        f"+/-{(n * 1e-3) ** 0.5 / (n * 1e-3):.2f} on the ratio. The gate "
        f"is priced over every row of the Doppler-interpolated surface its "
        f"maximum ranges over ({R.ref('pfa_over_delivered')}, fixed by "
        "doppler#2218); priced over the "
        f"native rows it delivered ~1.8x. The count treats each "
        f"interpolated row as a fresh look, which it nearly is in the tail, "
        f"so the bound is conservative by a few percent (doppler#1064 holds "
        f"the measured refinement). Ratcheted at {PFA_RATIO_RATCHET}x below."
    )
    R.md()


# ── 3. review ─────────────────────────────────────────────────────────


def review(d: Data) -> None:
    R.find(
        "samples_consumed_unpinned",
        "FIXED",
        "**`samples_consumed` was pinned by nothing, in either language.** "
        "It is documented as a per-HIT anchor precisely so a caller does "
        "not reuse one message-level timestamp across every detection in a "
        "push, and the failure it guards against is silent: stamping every "
        "hit with the same offset still detects in the right place, and "
        "only a caller correlating detections to wall-clock would ever see "
        "it. Now measured over a push spanning many epochs — every anchor "
        "distinct, strictly increasing, one dump's stride apart (§2.21). "
        "Sabotage-proven by stamping a constant, which takes it red.",
    )
    R.find(
        "noise_mode_zero_mentions_test",
        "FIXED",
        "**`noise_mode` had zero mentions in `test_correlator_search.c` and "
        "zero in "
        "`test_acq.py`** — only the default was ever exercised, on an "
        "engine whose constructor offers four. `noise_est` is the "
        "denominator of the gating statistic, so the choice moves the "
        "engine's sensitivity by more than an order of magnitude: on one "
        "burst the statistic spans ~15 dB across the four, and `max` can "
        "legitimately suppress detection entirely. Now asserted as an "
        "ordering — a property of the aggregation rather than of the draw. "
        "Sabotage-proven by discarding the configured mode at "
        "construction.",
    )
    R.find(
        "auto_sizer_short_push_empty",
        "CONFIRMED",
        "**The auto-sizer's `n_noncoh` makes a short push silently produce "
        "nothing**, and it cost an hour here. At `cn0_dbhz = 55` with a "
        "7-chip code the engine picks `n_noncoh = 4`, so one dump needs "
        "four frames — and a push sized in epochs returns zero hits in "
        'every noise mode. Read cold that says "the modes are broken" '
        'rather than "the dwell never completed". The engine exposes '
        "`n_noncoh` so a caller *can* compute the requirement, and "
        "`underpowered` flags an unmeetable request, but neither says how "
        "many samples a dump needs. The C test's own localization section "
        "already carries a comment warning about this, which is the "
        "clearest evidence it is a real trap. Left open as a usability gap "
        "rather than fixed here: "
        "[#999](https://github.com/doppler-dsp/doppler/issues/999).",
    )
    R.find(
        "searched_doppler_unreported",
        "GAP",
        "**No property reports the SEARCHED Doppler reach, and "
        "`doppler_span_hz` reads as though it does.** That field is the "
        "NATIVE half-range `chip_rate/(2*sf)` — documented correctly, and a "
        "constant of the geometry that does not move when window-tiling "
        "engages. At 4x the native span the engine really searches +/-80 "
        "kHz while `doppler_span_hz` still reports 16 kHz. The reach is "
        "`doppler_bins * doppler_res_hz / 2` and a caller must know that "
        "expression to answer the first question they have: is my "
        "uncertainty covered? Evidence that this is a trap rather than a "
        "nit — this report's own coverage limit was written against "
        "`doppler_span_hz`, with the header open, and failed at 2x span; "
        "the correct behaviour looked like a coverage bug for several "
        "minutes. The coverage itself is right and already swept in "
        "`test_correlator_search.c`. Filed as "
        "[#998](https://github.com/doppler-dsp/doppler/issues/998).",
    )
    R.find(
        "continuous_search_thin_python",
        "GAP",
        "**`Acquisition`, the continuous search, has one limit of its own "
        "in this report.** Continuous mode window-tiles with no prior "
        "(§2.19); everything else this part measures through the Python "
        "face runs the burst door. The continuous engine's runtime "
        "behaviour (the tiled search, the carrier coupling, threads, the "
        "peak list) is pinned in `test_correlator_search.c`, "
        "`test_acq_continuous.py` and the async DSSS receiver's reports, "
        "not here, so this report on its own overstates what it certifies "
        "for that front door. Left open: "
        "[#2923](https://github.com/doppler-dsp/doppler/issues/2923).",
    )
    R.find(
        "separate_burst_constructor",
        "BY DESIGN",
        "`BurstAcquisition` and `Acquisition` are separate constructors "
        "rather than a mode flag, and the report measures the consequence "
        "(§2.19): with no uncertainty prior at all, continuous still reports "
        "`doppler_bins = 1` and buys margin from non-coherent looks. That "
        "reads like a missed optimisation and is the opposite — a coherent "
        "multi-epoch axis aliases a data-modulated stream's own transitions "
        "across the whole Doppler axis, which is a structural mislock. "
        "Closing the footgun at the constructor rather than pricing it as a "
        "tunable loss is the design decision, and `docs/design/"
        "acq-surface.md` §9 carries the argument.",
    )
    R.find(
        "cn0_dbhz_est_saturates_once",
        "BY DESIGN",
        "`cn0_dbhz_est` saturates once the true C/N0 exceeds what the code "
        "and geometry can resolve, because the CFAR reference cells then "
        "contain the code's own autocorrelation sidelobes rather than "
        "receiver noise. The header states this and §2.25 measures inside "
        "the linear region deliberately. Worth a caller's attention: the "
        "estimate is a floor on the true C/N0 at high signal levels, not a "
        "measurement of it.",
    )

    R.find(
        "pfa_over_delivered",
        "FIXED",
        "**The detector delivered ~1.8x the false-alarm rate it was "
        "configured for; it now delivers the configured rate.** "
        "`acq_commit_thresholds()` sized `pfa_cell` from the NATIVE cell "
        "count `searched_bins * code_bins`, while the gate's maximum runs "
        "over the Doppler-INTERPOLATED surface. Zero-padding adds no new "
        "*information*, but a maximum over a finer sampling of the same "
        "band-limited process is stochastically larger: interpolation finds "
        "noise peaks that used to fall between bins, the scalloping-loss win "
        "of #1002 (~3.9 dB -> ~0.9 dB) applied to H0. The 0.89 'conservative "
        "native model' once quoted beside it was doppler#1183 (an even depth "
        "never searched its outermost bin), not cell correlation: with the "
        "band searched to its edge the native maximum is on target, and the "
        "delivered ratio was the interpolation factor alone (1.86-1.93x at "
        "1e-3 on the burst engine, doppler#2218). doppler#2218 prices the "
        "gate over the cells the maximum ranges over (`acq_band_cells`: "
        "every searched row of the interpolated surface, times "
        "`code_bins`), at all three sites that price one. That is a "
        "never-exceed bound: an interpolated row is correlated with its "
        "native neighbours, so the count is conservative by what that "
        "correlation is worth (0.95-0.97x measured at 1e-3, 1e6 dwells a "
        "row), about 0.015 dB of sensitivity. The measured per-geometry "
        "`N_eff` that would recover it is doppler#1064's open refinement. "
        "\u00a72.23 re-measures the delivered rate.",
    )

    # ── 4. limits ─────────────────────────────────────────────────────────
    R.find(
        "shaped_pd_optimistic",
        "FIXED",
        "**A shaped template's `pd_predicted` was optimistic.** QPSK "
        "through a 5-tap low-pass delivered 0.02-0.03 less Pd than it "
        "predicted, at up to 3 sigma of 3000 trials. The cause was not "
        "the straddle but the noise reference: the gate divides by the "
        "mean magnitude of the surface, peak included, and a template's "
        "correlation energy OFF its peak lands in those cells. Shaping "
        "spreads that energy; a code's sidelobes do the same, far more "
        "(a 7-chip code at D = 1 delivered 0.23 against a predicted 0.92). "
        "The model now prices the finite, self-inflated reference "
        "(doppler#1501), and the shaped rows are conservative by "
        "0.05-0.10 (§2.28). The ratchet this finding carried is now the "
        "same bound every template keeps (doppler#1483).",
    )
    R.find(
        "burst_sizer_ignored_doppler_rate",
        "FIXED",
        "**The burst sizer ignored a Doppler rate.** It picked the "
        "coherent depth up to `reps` whatever the platform was doing, so "
        "a long preamble under acceleration was sized on a Pd the drift "
        "takes away: 0.92 promised, 0.65 delivered in §2.29. The burst "
        "constructors now take `doppler_rate` and cap the depth by the "
        "drift rule the continuous engine already used, from one helper "
        "(doppler#1482). Sabotage-proven in `test_correlator_search.c` and in "
        "the "
        "harness's spot check.",
    )


def limits(d: Data) -> None:
    R.limit(
        d.anchors_distinct,
        "every hit from one push carries a distinct, strictly increasing "
        "samples_consumed",
    )
    R.limit(
        d.anchor_stride_ok,
        "...spaced by exactly one dump's worth of input, so a caller can "
        "timestamp each detection independently",
    )
    R.limit(
        d.localise_exact,
        "the reported code phase equals the injected one at four phases "
        "including the wrap-around shoulder",
    )
    R.limit(
        d.continuous_always_tiles,
        "continuous mode window-tiles even with no uncertainty prior "
        "(doppler_bins == 1) — the aliasing footgun closed structurally",
    )
    R.limit(
        d.burst_uses_coherent,
        "burst mode spends its budget on coherent depth: a weak signal uses "
        "more Doppler bins than a strong one",
    )
    R.limit(
        d.tiling_covers,
        "the searched reach (doppler_bins * doppler_res_hz / 2) covers "
        "the requested uncertainty at 0.5x, 0.95x, 2x and 4x the native "
        "span",
    )
    R.limit(
        d.span_formula_ok,
        "the native span is chip_rate/(2*sf), as documented",
    )
    R.limit(
        d.pfa_within_ratchet,
        "the realized false-alarm rate stays inside its ratchet against "
        "the configured target -- a RATCHET on a 60,000-frame run, whose "
        "Poisson spread is ~+/-0.13: on target since doppler#2218 "
        f"({R.ref('pfa_over_delivered')}), "
        "and it may only shrink",
    )
    R.limit(
        d.pd_model_conservative and d.pd_model_close,
        f"`pd_predicted` describes the Pd delivered over the uniform prior: "
        f"measured {d.pd_measured:.2f} against {d.pd_model:.2f} predicted at "
        f"D=8, 50 dB-Hz -- never optimistic (within 2 sigma of "
        f"{d.pd_trials} trials), never more than 0.15 pessimistic "
        "(\u00a72.24)",
    )
    R.limit(
        d.thresh_rises_with_cells,
        "the per-cell threshold rises with the searched cell count — a "
        "tighter uncertainty prior buys sensitivity, not just runtime",
    )
    R.limit(
        d.underpowered_honest,
        "`underpowered` is set when the link cannot meet the requested pd "
        "and clear when it can",
    )
    R.limit(
        d.cn0_worst_db < 3.0,
        f"cn0_dbhz_est tracks an injected C/N0 to {d.cn0_worst_db:.2f} dB "
        f"across three levels inside the linear region",
    )
    R.limit(
        d.raw_rejects,
        "configure_search_raw refuses all three out-of-range argument "
        "combinations",
    )
    R.limit(
        d.raw_keeps_grid,
        "...and the engine keeps its prior grid, so a refused "
        "reconfiguration cannot leave the threshold ladder mismatched",
    )
    R.limit(
        d.reset_drains,
        "a reset mid-frame leaves the engine behaving like a fresh one",
    )
    R.limit(
        d.state_exact,
        "a mid-stream state blob resumes into a fresh instance: every field "
        "of every hit identical, the statistics included",
    )
    R.limit(
        d.mode_order,
        "the CFAR reference orders the statistic as the C pin does: min "
        "strictly above mean and median, max at or below mean, with mean and "
        "min both detecting",
    )
    ctl = [r for r in d.tmpl_rows if "(ctl)" in r["preamble"]]
    code = [r for r in d.tmpl_rows if r["preamble"] == "code 31 x4"]
    held = [
        r
        for r in d.tmpl_rows
        if r["preamble"].split()[0] not in ("code",)
        and "shaped" not in r["preamble"]
    ]
    shaped = [r for r in d.tmpl_rows if "shaped" in r["preamble"]]
    R.limit(
        len(ctl) == 1
        and all(ok and gap <= 0.15 for ok, gap in map(_pd_verdict, ctl)),
        "the template harness reproduces §2.24 on the code: its control "
        "row is never optimistic and within 0.15, so a gap in a template "
        "row is the engine's (§2.28)",
    )
    R.limit(
        len(code) == 3
        and all(ok and gap <= 0.15 for ok, gap in map(_pd_verdict, code)),
        "`pd_predicted` holds for the code at Pd 0.3, 0.6 and 0.9 -- the "
        "constructors' default pd, where the model's margin is thinnest: "
        "never optimistic (2 sigma), never more than 0.15 pessimistic "
        "(§2.28)",
    )
    R.limit(
        len(held) == 9
        and all(ok and gap <= 0.15 for ok, gap in map(_pd_verdict, held)),
        "`pd_predicted` holds for a Zadoff-Chu, a chirp and a QPSK "
        "preamble at Pd 0.3, 0.6 and 0.9: never optimistic (2 sigma), "
        "never more than 0.15 pessimistic (§2.28)",
    )
    R.limit(
        len(shaped) == 3
        and all(ok and gap <= 0.15 for ok, gap in map(_pd_verdict, shaped)),
        "a shaped QPSK preamble keeps the same bounds: never optimistic (2 "
        "sigma), never more than 0.15 pessimistic -- it was a ratchet at "
        "0.05 optimistic until the model priced the CFAR reference "
        f"({R.ref('shaped_pd_optimistic')}, "
        "doppler#1483, doppler#1501)",
    )
    by = {r["row"]: r for r in d.drift_rows}
    told = by.get("ramp (rate given)")
    blind = by.get("ramp (rate not given)")
    still = by.get("no ramp (control)")
    R.limit(
        0.0 <= d.ref_worst <= REF_BOUND and len(d.ref_rows) == 2,
        "a narrow search's reference is the mean of its surface within "
        "65 roundings, 3.9e-6 relative, at two depths (§2.34)",
    )
    R.limit(
        d.cut_same,
        "...and its hits are identical, every field, given the block whole, "
        "an epoch a push or 1,000 samples a push, on one thread and on "
        "three (§2.34)",
    )
    R.limit(
        bool(told and blind and still)
        and _pd_verdict(still)[0]
        and _pd_verdict(told)[0]
        and int(told["depth"]) < int(blind["depth"]),
        "given a Doppler rate, the burst engine caps its depth and "
        "predicts the Pd it delivers under that ramp (§2.29)",
    )


# ── build ─────────────────────────────────────────────────────────────


def executive_bullets() -> list[str]:
    """This part's lines of the one executive summary."""
    return [
        "**Time-stamp each hit from its own anchor.** One push spanning "
        "several epochs emits several detections, each with its own "
        "`samples_consumed` — reusing one message-level timestamp for "
        "all of them is the mistake the field exists to prevent, and it "
        "was pinned by nothing until now (§2.21, "
        f"{R.ref('samples_consumed_unpinned')}).",
        "**Size the push against `n_noncoh`, not against epochs.** The "
        "auto-sizer routinely picks a look count above 1, so one dump "
        "needs several frames and a short push returns nothing at all — "
        "which reads as a broken detector rather than an incomplete "
        f"dwell ({R.ref('auto_sizer_short_push_empty')}, #999).",
        "**Any repeated preamble works; give a long one its Doppler "
        "rate.** The code, Zadoff-Chu, chirp, QPSK and a shaped QPSK "
        "all meet `pd_predicted` at 0.3, 0.6 and the default 0.9. The "
        "margin is thinnest at 0.9, +0.03 for the code (§2.28, "
        f"{R.ref('shaped_pd_optimistic')}). "
        "Without `doppler_rate` a long preamble is sized at a depth the "
        "drift takes away, 0.91 promised and 0.84 delivered (§2.29, "
        f"{R.ref('burst_sizer_ignored_doppler_rate')}).",
    ]
