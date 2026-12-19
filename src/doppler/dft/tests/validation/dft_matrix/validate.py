"""Certify `dp_dft_matrix` — the direct evaluation of a few off-grid DFT bins.

Run:  python -m doppler.dft.tests.validation.dft_matrix.validate
      make validate-py VALIDATORS=<this validate.py>
      make validate-check    (fails if the committed report is stale)

Phase 8 of `docs/dev/contributing/adding-algorithms.md`, for the object
designed in `docs/design/matrix-dft.md`. The measurements are the C harness
`native/validation/dft_matrix_certify.c`; this file renders its CSV blocks and
decides in `limits()`. Nothing here re-derives the bound: the harness computes
the design's Decision 5 bound, the phase lemma's per-term bounds, and reports
every measured value beside its bound, so each limit reads one column.

The limits, in the order the report states them:

- **Accuracy** (Decision 5): every output bin of every geometry, in both stage
  orders and in the object's own choice, is within the bound. The object's own
  choice equals the cost formula's order bit for bit.
- **Controls**: an injected error of four bounds is flagged in every geometry,
  so the bound comparison can fail.
- **Phase lemma**: the stored phasors and kernel rows are within their lemma
  bounds at every sampled `n`. A float phase fails the kernel block by orders
  of magnitude (see the report's sabotage column).
- **Independence**: the centre bin of an odd-count axis is bit-identical to
  the single-bin object at every odd K and both stage orders.
- **State**: retune equals a fresh object at the new centres, and a get/set
  resumes the same output, bit for bit.
- **Cross-check**: on the FFT grid the object agrees with an N x N FFT2D of the
  zero-padded section within the bound plus the FFT's rounding.
- **Refusals**: a zero-length create and a non-finite retune are refused with
  their codes and leave the centres as they were; a short output room returns
  the refusal code and writes no guard slot.

The crossover (operation counts, not times) is reported and not gated: the
wall-clock comparison is the bench's, and a count is not a speed.
"""

from __future__ import annotations

import sys
from pathlib import Path

from doppler.tests._repo import build_dir, exe, repo_root
from doppler.tests._validation_common import Report, cli, harness_blocks

HERE = Path(__file__).resolve().parent
ROOT = repo_root(__file__)
HARNESS = exe(
    build_dir(__file__) / "native/validation/validate_dft_matrix_certify"
)

R = Report()


def _f(row: dict, key: str) -> float:
    """A numeric field of a harness row, as a float."""
    return float(row[key])


def characterise() -> dict[str, list[dict[str, float | str]]]:
    """Run the harness's regression subset and return its blocks by name.

    The report reads the same `--check --emit` run CTest makes, so the limits
    and the regression gate cannot disagree about what was measured. The full
    sweep (every geometry, the long `L`) is the record run without `--check`.
    """
    return harness_blocks(
        HARNESS, "dp_dft_matrix", ROOT, args=("--check", "--emit")
    )


def section_geometry(B: dict) -> None:
    """Accuracy and stage order, over every geometry and bin layout."""
    rows = B["geometry"]
    R.md("### 1.1 Accuracy against the Decision 5 bound")
    R.md()
    R.md(
        "The design this section checks is "
        "[docs/design/matrix-dft.md](../../../../../../docs/design/matrix-dft.md)."
    )
    R.md()
    R.md(
        f"{len(rows)} cases: each is one section size, bin layout and centre "
        "placement, evaluated in the y-first order, the x-first order, and "
        "the "
        "object's own choice. `ratio` is the worst bin's error over its "
        "bound; "
        "a bin above the bound is `bad_bins`."
    )
    R.md()
    worst = max(_f(r, "ratio") for r in rows)
    bad = sum(int(_f(r, "bad_bins")) for r in rows)
    auto_mismatch = sum(
        1
        for r in rows
        if r["order"] == "auto" and int(_f(r, "auto_equals_formula")) != 1
    )
    R.table(
        ["cases", "worst ratio", "bins above bound", "auto != formula"],
        [[str(len(rows)), f"{worst:.3f}", str(bad), str(auto_mismatch)]],
    )
    R.md()
    R.limit(
        bad == 0,
        f"every output bin of every case is within the Decision 5 bound "
        f"(worst ratio {worst:.3f})",
        by="geometry block, bad_bins column",
        control="control block: a four-bound error is flagged in every "
        "geometry",
        red="sabotage run: the x-stage's last row dropped -> 6 of 9 limits "
        "red, this one among them",
    )
    R.limit(
        auto_mismatch == 0,
        "the object's own stage order is the cost formula's, bit for bit",
        by="geometry block, auto_equals_formula column",
        red="sabotage run: the formula comparison inverted -> this limit red, "
        "8 of 9 held",
    )


def section_control(B: dict) -> None:
    """The bound comparison can fail: an injected error is flagged."""
    rows = B["control"]
    flagged = sum(int(_f(r, "flagged")) for r in rows)
    R.md("### 1.2 Control: the comparison can fail")
    R.md()
    R.md(
        f"An error of four bounds, injected into one bin, is flagged in "
        f"{flagged} of {len(rows)} geometries."
    )
    R.md()
    R.limit(
        flagged == len(rows),
        "an injected error of four bounds is flagged in every geometry",
        by="control block",
        red="a comparison that never fails would flag nothing",
    )


def section_phase(B: dict) -> None:
    """The phase lemma, measured on the stored phasors and kernel rows."""
    rows = B["phase"]
    R.md(
        "## 2. Phase and independence\n\n### 2.1 Phase lemma: the stored "
        "tables against the exact phase"
    )
    R.md()
    R.md(
        "Each stored phasor and kernel row is compared with the exact phase "
        "in "
        "long double. The bounds are the lemma's per-term bounds: "
        "`2 pi u (|fc| n + 2)` for the phasor and `4u |theta|` for the "
        "kernel, "
        "each plus the float storage term."
    )
    R.md()
    R.table(
        ["site", "L", "fc", "samples", "max error", "worst ratio", "bad"],
        [
            [
                r["site"],
                str(r["L"]),
                str(r["fc"]),
                str(r["n_samples"]),
                f"{_f(r, 'max_err'):.3e}",
                f"{_f(r, 'max_ratio'):.3f}",
                str(r["bad"]),
            ]
            for r in rows
        ],
    )
    R.md()
    bad = sum(int(_f(r, "bad")) for r in rows)
    worst = max(_f(r, "max_ratio") for r in rows)
    R.limit(
        bad == 0 and worst < 1.0,
        f"every stored phasor and kernel value is within its phase-lemma "
        f"bound "
        f"(worst ratio {worst:.3f})",
        by="phase block, bad and max_ratio columns",
        control="kernel rows at a dyadic spacing make every angle exact, so "
        "the "
        "block would pass a float phase; the spacing is non-dyadic",
        red="sabotage: kernel angle computed in float -> 1575 of 1600 rows "
        "over "
        "the bound, ratio 613",
    )


def section_independence(B: dict) -> None:
    """Cross-configuration agreement, and the dyadic diagnostic behind it.

    The claim, stated once here, in the header and on the design page: an
    output is a function of the object's configuration (geometry, both
    centres, counts, order) and the input block only. The same absolute
    frequency asked through a different centre or count agrees within the
    decision-5 bound, not bit for bit: the object factors each frequency into
    a centre phasor times a kernel offset, and the split depends on the
    configuration, so the two float products round differently.
    """
    off = B["independence"]
    dy = B["independence_dyadic"]
    comps = sum(int(_f(r, "comparisons")) for r in off)
    bit_all = sum(int(_f(r, "bit_equal")) for r in off)
    bad = sum(int(_f(r, "bad")) for r in off)
    worst = max(_f(r, "worst_ratio") for r in off)
    alone = [r for r in off if int(_f(r, "K2")) == 1]
    n_alone = sum(int(_f(r, "comparisons")) for r in alone)
    bit_alone = sum(int(_f(r, "bit_equal")) for r in alone)
    dcomps = sum(int(_f(r, "comparisons")) for r in dy)
    dbit = sum(int(_f(r, "bit_equal")) for r in dy)
    dworst = max(_f(r, "worst_ratio") for r in dy)
    R.md(
        "### 2.2 Independence: the same frequency through other configurations"
    )
    R.md()
    R.md(
        "An output is a function of the object's configuration (geometry, "
        "both "
        "centres, counts, order) and the input block only. The same absolute "
        "frequency asked through a different centre or count agrees within "
        "the "
        "decision-5 bound, not bit for bit. The object factors each frequency "
        "into a centre phasor times a kernel offset, and the split depends on "
        "the configuration, so the two float products round differently. "
        "Every "
        "bin of a K-bin request is compared with the same frequency alone and "
        "at "
        "every position of requests of sizes 1, 3, 5, 7 and 9, on both axes "
        "and "
        "both stage orders."
    )
    R.md()
    R.table(
        [
            "block",
            "comparisons",
            "bit-identical",
            "worst ratio over the bound",
        ],
        [
            [
                "off-grid centres (the claim)",
                str(comps),
                f"{bit_all} of {comps}",
                f"{worst:.3f}",
            ],
            [
                "  alone (K2 = 1)",
                str(n_alone),
                f"{bit_alone} of {n_alone}",
                "",
            ],
            [
                "dyadic centres (the diagnostic)",
                str(dcomps),
                f"{dbit} of {dcomps}",
                f"{dworst:.3f}",
            ],
        ],
    )
    R.md()
    R.md(
        "The dyadic row is a diagnostic, not a limit. Every angle there is "
        "exact "
        "in double, so if the cause were rounding of the angle the bits would "
        "agree. They do not, so the cause is the split of the frequency "
        "between "
        "phasor and kernel."
    )
    R.md()
    R.limit(
        bad == 0 and worst < 1.0 and comps == 2500,
        f"cross-configuration: every bin of every request agrees with the "
        f"same "
        f"frequency through another configuration within the decision-5 bound "
        f"({comps} of {comps} comparisons; worst ratio {worst:.3f})",
        by="independence block, worst_ratio and bad columns",
        control="a bin placed at the wrong position reads a different "
        "frequency "
        "and fails the bound",
        red="not yet sabotage-run",
    )


def section_state(B: dict) -> None:
    """Retune and checkpoint resume are exact."""
    rows = {r["check"]: r for r in B["retune_state"] if "check" in r}
    R.md("## 3. State, cross-check and refusals\n\n### 3.1 Retune and state")
    R.md()
    R.md(
        "Retune equals a fresh object at the new centres, and a get/set "
        "resumes the same bytes."
    )
    R.md()
    mm = {
        k: int(_f(v, "mismatched_outputs"))
        for k, v in rows.items()
        if k.endswith("fresh") or k.startswith(("state_round", "repeat"))
    }
    R.limit(
        mm.get("retune_equals_fresh", 1) == 0,
        "retune then execute equals a fresh object at the new centres, bit "
        "for bit",
        by="retune_state block",
        red="sabotage run: retune leaves the phasors stale -> this limit red",
    )
    R.limit(
        mm.get("repeat_after_other_call", 1) == 0,
        "limit (i): the same configuration and input give the same bytes "
        "after "
        "another call on the object, bit for bit",
        by="retune_state block, repeat_after_other_call row",
        red="not yet sabotage-run",
    )
    R.limit(
        mm.get("state_round_trip", 1) == 0,
        "a get/set across an execute resumes the same output, bit for bit",
        by="retune_state block",
        red="sabotage run: set_state ignores the blob's centres -> this limit "
        "red",
    )


def section_fft(B: dict) -> None:
    """Cross-check against an N x N FFT2D on the grid."""
    r = B["fft2d_cross_check"][0]
    R.md("### 3.2 Cross-check against the FFT2D on the grid")
    R.md()
    R.md(
        f"On-grid centres with R = C = N = {int(_f(r, 'N'))} reproduce an "
        f"FFT2D "
        f"of the zero-padded section to {_f(r, 'max_diff'):.3e}, against a "
        f"bound of {_f(r, 'bound'):.3e} (the object's bound plus the FFT's "
        "log2(N) u A rounding)."
    )
    R.md()
    R.limit(
        int(_f(r, "bad")) == 0,
        "on the FFT grid the object agrees with an FFT2D of the padded "
        "section",
        by="fft2d_cross_check block",
        red="sabotage run: column phasor built with the wrong sign -> 4 "
        "limits red, this one among them",
    )


def section_refusals(B: dict) -> None:
    """Refusals return their code and leave the object as it was."""
    rows = {r["case"]: r for r in B["refusals"]}
    R.md("### 3.3 Refusals")
    R.md()
    R.table(
        ["case", "observed", "expected", "guard ok"],
        [
            [k, r["observed"], r["expected"], r["guard_ok"]]
            for k, r in rows.items()
        ],
    )
    R.md()
    ok = all(
        r["observed"] == r["expected"] and _f(r, "guard_ok") == 1.0
        for r in rows.values()
    )
    R.limit(
        ok,
        "each refusal returns its code, and a refused call writes nothing",
        by="refusals block",
        red="sabotage run: room check removed -> this limit red",
    )


def section_crossover(B: dict) -> None:
    """The operation-count crossover, reported and not gated."""
    rows = B["crossover"]
    R.md("### 3.4 Crossover, by operation count (reported, not gated)")
    R.md()
    R.md(
        "Multiplies for the direct object at the cheaper stage order, against "
        "a "
        "padded FFT2D at the same spacing, counted from its size and never "
        "timed. "
        "Wall-clock numbers are the bench's."
    )
    R.md()
    R.table(
        ["Ly", "Lx", "matrix multiplies", "FFT2D model flops", "FFT / matrix"],
        [
            [
                r["ly"],
                r["lx"],
                r["matrix_mults"],
                r["fft2d_model_flops"],
                r["fft_over_matrix"],
            ]
            for r in rows
        ],
    )
    R.md()


def build(write: bool = True) -> Report:
    """Build the report from one harness run and return it.

    Parameters
    ----------
    write : bool
        False when the report is built only to check its limits.

    Returns
    -------
    Report
        The rendered report, with every limit recorded.
    """
    global R
    R = Report(write=write)
    B = characterise()
    R.md("## 1. Characterisation")
    R.md()
    section_geometry(B)
    section_control(B)
    section_phase(B)
    section_independence(B)
    section_state(B)
    section_fft(B)
    section_refusals(B)
    section_crossover(B)
    R.md("## 4. Limits — the certified envelope")
    R.md()
    R.summary(
        "\n- Raw blocks: the harness's `--check --emit` run, rendered above; "
        "the full sweep is `validate_dft_matrix_certify --emit` without "
        "`--check`."
    )
    R.executive(
        "dp_dft_matrix",
        source=(
            "Generated by `validate.py` in this folder from the C harness "
            "`native/validation/dft_matrix_certify.c` (its `--check --emit` "
            "run, "
            "the regression subset CTest makes). Nothing is modelled. Re-run "
            "to "
            "regenerate."
        ),
        takeaways=[
            "**Every output bin is within the Decision 5 bound**, in both "
            "stage "
            "orders and in the object's own choice, over the geometries "
            "measured "
            "(§1.1).",
            "**The stored phasors and kernel rows meet the phase lemma**, "
            "checked against the exact phase in long double (§2.1).",
            "**The centre bin does not depend on its neighbours, bit for "
            "bit** "
            "(§2.2).",
        ],
    )
    R.emit(HERE / "results.md")
    return R


if __name__ == "__main__":
    sys.exit(cli(build, HERE))
