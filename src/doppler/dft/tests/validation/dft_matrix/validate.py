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
- **Independence**: the same frequency through another configuration (centre
  or count) agrees within the Decision 5 bound. The bits differ across
  configurations, and that is measured, not claimed. The same configuration
  gives the same bytes (§2.4).
- **Where measured**: the cross-configuration limit holds on every machine type
  whose full run is committed under `data/`, and the portable and
  `-march=native` builds of the x86 run agree bit for bit.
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

import math
import sys
from pathlib import Path

from doppler.dft.tests.validation.dft_matrix.record import MAX_SIDE
from doppler.tests._repo import build_dir, exe, repo_root
from doppler.tests._validation_common import (
    Report,
    cli,
    harness_blocks,
    parse_blocks,
)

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


#: The identity fields every committed full sweep must carry (the harness's
#: environment block; see native/validation/dft_matrix_certify.c). A sweep that
#: lacks one is unknown, and an unknown sweep is not a record.
IDENTITY = (
    "architecture",
    "logical_processors",
    "compiler",
    "flags",
    "cpu_model",
    "commit",
)


def _environment(name: str) -> dict[str, str]:
    """The environment block of one committed sweep, as a field dict."""
    return _blocks(DATA / name)["environment"][0]


def _identity_ok(env: dict[str, str]) -> bool:
    """True when every identity field is present and not ``unknown``."""
    return all(env.get(k, "unknown") not in ("", "unknown") for k in IDENTITY)


#: The plain name of an ARM implementer code, for the report prose only.
IMPLEMENTERS = {"0x51": "a Qualcomm core"}


def _machine_label(env: dict[str, str]) -> str:
    """A machine type's row label, read from its sweep's environment.

    An ARM cpu model that cpuinfo reports only as an implementer and part
    code is followed by the plain name of the core, so a reader need not
    decode the hex. The code stays in the data; this is prose only.
    """
    model = env.get("cpu_model", "unknown")
    words = model.split()
    plain = ""
    if len(words) >= 2 and words[0] == "implementer":
        plain = f" ({IMPLEMENTERS.get(words[1], 'unknown core')})"
    return (
        f"{env.get('architecture', 'unknown')}, "
        f"{env.get('logical_processors', 'unknown')} processors, "
        f"{model}{plain}, "
        f"{env.get('flags', 'unknown')} flags, "
        f"SIMD width {env.get('simd_width', 'unknown')}"
    )


def full_sweep_geometry() -> dict:
    """The record geometry figures, computed from the committed sweeps.

    This is the only place the record's geometry ratio is computed. The
    report quotes its result and computes nothing of its own.

    Returns
    -------
    dict
        ``builds``: each committed full sweep's worst ``ratio``, keyed by
        its file name; ``worst``: the largest of them; ``cases``: the
        geometry rows across the files; ``bad``: the bins above bound
        across them (a limit requires zero).
    """
    builds: dict[str, float] = {}
    cases = bad = 0
    for _, name in MACHINES:
        rows = _blocks(DATA / name)["geometry"]
        builds[name] = max(_f(r, "ratio") for r in rows)
        cases += len(rows)
        bad += sum(int(_f(r, "bad_bins")) for r in rows)
    return {
        "builds": builds,
        "worst": max(builds.values()),
        "cases": float(cases),
        "bad": float(bad),
    }


def accuracy_figures(rows: list[dict]) -> dict[str, float]:
    """The reported accuracy figures of one set of geometry rows.

    Parameters
    ----------
    rows : list of dict
        Geometry rows, each with ``max_err``, ``peak``, ``rms_err``,
        ``rms_out`` and ``bound``.

    Returns
    -------
    dict
        ``db_below_peak``: the smallest, over the rows, of how far the worst
        bin's error sits below the largest output, in dB (a row with no error
        at all is skipped); ``rms_ratio``: the largest ``rms_err / rms_out``;
        ``rms_over``: the rows whose ``rms_err`` exceeds their ``bound``.

    >>> r = {
    ...     "max_err": 1e-6,
    ...     "peak": 1.0,
    ...     "rms_err": 1e-7,
    ...     "rms_out": 0.5,
    ...     "bound": 1e-5,
    ... }
    >>> f = accuracy_figures([r])
    >>> round(f["db_below_peak"], 1), f["rms_ratio"], f["rms_over"]
    (120.0, 2e-07, 0)
    """
    db = [
        20.0 * math.log10(_f(r, "peak") / _f(r, "max_err"))
        for r in rows
        if _f(r, "max_err") > 0.0 and _f(r, "peak") > 0.0
    ]
    return {
        "db_below_peak": min(db) if db else math.inf,
        "rms_ratio": max(_f(r, "rms_err") / _f(r, "rms_out") for r in rows),
        "rms_over": sum(1 for r in rows if _f(r, "rms_err") > _f(r, "bound")),
    }


def section_geometry(B: dict) -> None:
    """Accuracy and stage order, over every geometry and bin layout."""
    rows = B["geometry"]
    record = full_sweep_geometry()
    R.md("### 1.1 Accuracy against the Decision 5 bound")
    R.md()
    R.md(
        "The design this section checks is "
        "[docs/design/matrix-dft.md](../../../../../../docs/design/matrix-dft.md)."
    )
    R.md()
    R.md(
        f"Each case is one section size, bin layout and centre placement, "
        "evaluated in the y-first order, the x-first order, and the object's "
        "own choice. `ratio` is the worst bin's error over its bound; a bin "
        "above the bound is `bad_bins`. The first row is this run's "
        f"regression subset ({len(rows)} cases, `--check`). The record row is "
        "the committed full sweeps, computed by `full_sweep_geometry`."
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
        [
            "row set",
            "cases",
            "worst ratio",
            "bins above bound",
            "auto != formula",
        ],
        [
            [
                "regression subset, this run",
                str(len(rows)),
                f"{worst:.3f}",
                str(bad),
                str(auto_mismatch),
            ],
            [
                "record: committed full sweeps",
                str(int(record["cases"])),
                f"{record['worst']:.3f}",
                str(int(record["bad"])),
                "not in the record",
            ],
        ],
    )
    R.md()
    R.limit(
        bad == 0 and record["bad"] == 0,
        f"every output bin of every case is within the Decision 5 bound "
        f"(record worst ratio {record['worst']:.3f} over "
        f"{int(record['cases'])} rows of the committed full sweeps; "
        f"regression subset worst {worst:.3f})",
        by="geometry block of this run and of each committed full sweep, "
        "bad_bins column",
        control="control block: a four-bound error is flagged in every "
        "geometry",
        red="sabotage run: the x-stage's last row dropped -> 6 of 9 limits "
        "red, this one among them",
    )
    R.md(
        "The error as a reader sees it, per build: how far the worst bin's "
        "error sits below the largest output, and the worst ratio of the "
        "RMS error to the RMS output. These are reported figures; the gate "
        "under them is that no case's RMS error exceeds its bound. Every "
        "error is measured against a long-double direct sum, whose "
        "precision is its significand: 64 bits on x86, 113 on aarch64 Linux "
        "(binary128), stated per row."
    )
    R.md()
    live_env = B["environment"][0]
    fig_rows = [
        [
            "regression subset, this run",
            str(int(_f(live_env, "simd_width"))),
            str(int(_f(live_env, "oracle_mant_dig"))),
            accuracy_figures(rows),
        ]
    ]
    for label, name in MACHINES:
        env = _environment(name)
        fig_rows.append(
            [
                label,
                env["simd_width"],
                env["oracle_mant_dig"],
                accuracy_figures(_blocks(DATA / name)["geometry"]),
            ]
        )
    R.table(
        [
            "build",
            "SIMD width",
            "oracle significand bits",
            "worst error below peak (dB)",
            "worst rms_err / rms_out",
        ],
        [
            [b, w, m, f"{f['db_below_peak']:.1f}", f"{f['rms_ratio']:.3e}"]
            for b, w, m, f in fig_rows
        ],
    )
    R.md()
    rms_over = sum(int(f["rms_over"]) for *_, f in fig_rows)
    R.limit(
        rms_over == 0,
        "no case's RMS error exceeds its Decision 5 bound, in this run or "
        "in any committed full sweep",
        by="geometry block, rms_err and bound columns, this run and "
        "data/*-full.csv",
        red="sabotage run: one committed rms_err set above its bound -> "
        "this limit red",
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
        "## 2. Phase, independence, state and refusals\n\n"
        "### 2.1 Phase lemma: the stored tables against the exact phase"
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
    R.md(
        "What the reference is independent of: each kernel row's offset comes "
        "from the bin grid's definition (bin `m` at `m - (K - 1)/2`, row `p` "
        "the `p`-th smallest positive offset), not from the `pair_offset` the "
        "object uses; the exact phase is formed in long double with a "
        "long-double pi; and an odd and an even `K` are both measured, so the "
        "even count's half-bin offsets are on the check. What it still shares "
        "with the code: the stored tables are read through "
        "`dft_matrix_private.h`, so the row layout (cosine rows, then sine "
        "rows, pair `p` at row `p - 1`) is the object's own, and the phasor's "
        "reference reduces its phase with `floorl`, a different reduction "
        "from the object's `rint` but the same definition of the phase."
    )
    R.md()
    R.table(
        ["site", "L", "K", "fc", "samples", "max error", "worst ratio", "bad"],
        [
            [
                r["site"],
                str(r["L"]),
                str(r["K"]),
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
        red="sabotage run: one other-configuration output nudged by "
        "1e-3 -> this limit red",
    )


DATA = HERE / "data"

#: The full harness runs committed for each machine type, with the label a
#: reader places them by. The two x86 files are the portable and the
#: ``-march=native`` builds of one run, kept so the report can check that
#: they agree bit for bit.
MACHINES = [
    ("aarch64 Linux (WSL2)", "aarch64-linux-full.csv"),
    ("x86_64 Linux, 20 threads, portable", "x86_64-linux-portable-full.csv"),
    (
        "x86_64 Linux, 20 threads, -march=native",
        "x86_64-linux-native-full.csv",
    ),
]


def _blocks(path: Path) -> dict[str, list[dict[str, str]]]:
    """The named blocks of one committed harness CSV, every field a string.

    Read by the one block reader, `parse_blocks`, so a committed sweep and a
    live run are parsed alike: a row whose field count differs from its
    header is refused, not zipped.

    >>> from pathlib import Path
    >>> import tempfile
    >>> with tempfile.TemporaryDirectory() as d:
    ...     p = Path(d) / "x.csv"
    ...     _ = p.write_text("# b\\na,b\\n1,2\\n", encoding="utf-8")
    ...     _blocks(p)["b"]
    [{'a': '1', 'b': '2'}]
    """
    return parse_blocks(  # type: ignore[return-value]
        path.read_text(encoding="utf-8"), path.name, numeric=False
    )


#: The fields of a geometry row that name its case; the rest are measured.
CASE_KEY = ("ly", "lx", "R", "C", "centre", "order")


def _raw_geometry(text: str) -> tuple[list[str], list[tuple[str, ...]]]:
    """A sweep's geometry header and the case key of each row, read loosely.

    Not `parse_blocks`: that reader refuses a row whose field count differs
    from its header, and a sweep recorded under an older header is exactly
    what the coverage check must describe, not crash on. Only the first six
    fields of a row are its key, and they have kept their places.

    >>> head, rows = _raw_geometry(
    ...     "# x\na\n1\n\n# geometry\nly,lx,R,C,centre,order,m\n"
    ...     "6,1,9,2,off,y,0.1\n\n# phase\ns\n"
    ... )
    >>> len(head), rows
    (7, [('6', '1', '9', '2', 'off', 'y')])
    """
    lines = text.split("# geometry\n", 1)[1].splitlines()
    rows = []
    for line in lines[1:]:
        if not line or line.startswith("#"):
            break
        rows.append(tuple(line.split(",")[: len(CASE_KEY)]))
    return lines[0].split(","), rows


def _key(row: dict) -> tuple[str, ...]:
    """A harness row's case key as strings: a numeric field read as 6.0
    becomes ``"6"``, so a live row and a committed one compare alike."""
    return tuple(
        str(int(row[k])) if isinstance(row[k], float) else str(row[k])
        for k in CASE_KEY
    )


def record_coverage() -> dict[str, dict]:
    """Whether each committed sweep covers the harness's grid of today.

    The harness, run with ``--grid --max-side=MAX_SIDE`` (the cap
    record.py records under), lists the geometry block's columns and every
    case key a full sweep measures. A committed sweep covers the grid when
    its geometry header is exactly those columns and its rows are exactly
    those cases. Without this a sweep recorded before the grid or the bound
    changed renders as the record: the identity limit asks only that a
    sweep name its commit, not that the commit be today's harness.

    Returns
    -------
    dict
        Per file name: ``rows`` and ``columns`` (its counts), ``missing``
        and ``extra`` (cases), ``columns_ok`` and ``ok``; and under the key
        ``""`` the grid itself, ``cases`` and ``columns``.
    """
    grid = harness_blocks(
        HARNESS,
        "dp_dft_matrix",
        ROOT,
        args=("--grid", f"--max-side={MAX_SIDE}"),
    )
    columns = [str(r["name"]) for r in grid["geometry_columns"]]
    cases = {_key(r) for r in grid["geometry_cases"]}
    out: dict[str, dict] = {"": {"cases": len(cases), "columns": columns}}
    for _, name in MACHINES:
        header, rows = _raw_geometry((DATA / name).read_text(encoding="utf-8"))
        have = set(rows)
        columns_ok = header == columns
        out[name] = {
            "rows": len(rows),
            "columns": len(header),
            "missing": len(cases - have),
            "extra": len(have - cases) + (len(rows) - len(have)),
            "columns_ok": columns_ok,
            "ok": columns_ok and have == cases and len(rows) == len(have),
        }
    return out


def section_record_coverage() -> bool:
    """The committed sweeps against the harness's grid: one limit.

    Returns whether every sweep covers it. When one does not, the sections
    that read the committed sweeps are not rendered, because what they would
    quote is a record of a harness that no longer exists.
    """
    cov = record_coverage()
    grid = cov.pop("")
    R.md("### 1.0 The committed sweeps cover today's harness")
    R.md()
    R.md(
        f"The harness's full grid at `--max-side={MAX_SIDE}` is "
        f"{grid['cases']} cases with {len(grid['columns'])} geometry "
        f"columns (`validate_dft_matrix_certify --grid`). Each committed "
        f"sweep must be exactly that grid under exactly those columns."
    )
    R.md()
    R.table(
        ["sweep", "rows", "columns", "missing cases", "extra cases", "covers"],
        [
            [
                name,
                str(c["rows"]),
                str(c["columns"]),
                str(c["missing"]),
                str(c["extra"]),
                "yes" if c["ok"] else "**no**",
            ]
            for name, c in cov.items()
        ],
    )
    R.md()
    ok = all(c["ok"] for c in cov.values())
    R.limit(
        ok,
        f"every committed full sweep covers the harness's current grid: "
        f"{grid['cases']} cases and {len(grid['columns'])} columns, no case "
        f"missing or extra",
        by="geometry block of data/*-full.csv against the harness's --grid",
        red="the sweeps committed before the bound's correction: 378 rows "
        "under 12 columns each -> this limit red",
    )
    R.md()
    if not ok:
        R.md(
            "The committed sweeps do not cover today's harness, so the "
            "sections that quote them are not rendered. Re-record them with "
            "`record.py` (see its docstring)."
        )
        R.md()
    return ok


def section_where_measured(B: dict) -> None:
    """The cross-configuration claim, measured on each machine type.

    These rows are the committed full runs under ``data/``, not this run.
    They say where the claim was measured and by what figures. Re-run the
    harness on a machine and replace its file to refresh a row.
    """
    R.md("### 2.3 Where measured, by machine type")
    R.md()
    R.md(
        "Each row is one committed full harness run (`validate_dft_matrix_"
        "certify --emit`, not `--check`), labelled by the environment block "
        "it carries, read from `data/`. They are not re-measured by this run, "
        "so they can go stale. "
        "The bit-identical counts differ by machine and are a figure, not a "
        "limit. The bound is the limit. The off-grid count of 2500 includes "
        "the 100 single-bin comparisons (K2 = 1), which are bit-identical on "
        "every machine."
    )
    R.md()
    table = []
    geo = full_sweep_geometry()["builds"]
    worst_all = 0.0
    all_ok = True
    repeat_ok = True
    blocks = {}
    for _, name in MACHINES:
        b = _blocks(DATA / name)
        blocks[name] = b
        label = _machine_label(_environment(name))
        off = b["independence"]
        dy = b["independence_dyadic"]
        comps = sum(int(r["comparisons"]) for r in off)
        bit = sum(int(r["bit_equal"]) for r in off)
        worst = max(float(r["worst_ratio"]) for r in off)
        bad = sum(int(r["bad"]) for r in off)
        dcomps = sum(int(r["comparisons"]) for r in dy)
        dbit = sum(int(r["bit_equal"]) for r in dy)
        dworst = max(float(r["worst_ratio"]) for r in dy)
        phase_worst = max(float(r["max_ratio"]) for r in b["phase"])
        phase_bad = sum(int(r["bad"]) for r in b["phase"])
        repeat = next(
            int(r["mismatched_outputs"])
            for r in b["retune_state"]
            if r["check"] == "repeat_after_other_call"
        )
        all_ok &= bad == 0 and worst < 1.0 and comps == 2500 and phase_bad == 0
        repeat_ok &= repeat == 0
        worst_all = max(worst_all, worst)
        table.append(
            [
                label,
                f"{bit} of {comps}",
                f"{worst:.3f}",
                f"{dbit} of {dcomps}",
                f"{dworst:.3f}",
                f"{phase_worst:.3f}",
                str(repeat),
                f"{geo[name]:.3f}",
            ]
        )
    R.table(
        [
            "machine type",
            "off-grid bit-identical",
            "off-grid worst ratio",
            "dyadic bit-identical (diagnostic)",
            "dyadic worst ratio",
            "phase worst ratio",
            "repeat mismatches",
            "geometry worst ratio",
        ],
        table,
    )
    R.md()
    R.limit(
        all(_identity_ok(_environment(n)) for _, n in MACHINES),
        "every committed full sweep names its machine by its own environment "
        "block: architecture, logical processors, compiler, flags, cpu model "
        "and commit, none unknown",
        by="environment block of each data/*-full.csv",
        red="sabotage run: one sweep's cpu model set to unknown -> "
        "this limit red",
    )
    R.md()
    R.md(
        "The raw runs behind every row, for re-deriving the table: "
        "`data/aarch64-linux-full.csv`, `data/x86_64-linux-portable-full.csv` "
        "and `data/x86_64-linux-native-full.csv`. Each names the commit it "
        "was measured at, which a rebase replaces, so the hash is a note and "
        "not a link; the coverage limit in §1.0, not the hash, is what ties "
        "a sweep to today's harness."
    )
    R.md()

    R.limit(
        all_ok,
        f"cross-configuration: on every machine type measured, every bin of "
        f"every request agrees with the same frequency through another "
        f"configuration within the decision-5 bound (2500 of 2500 "
        f"comparisons each; worst ratio {worst_all:.3f} over all types)",
        by="data/*.csv, independence block, worst_ratio and bad columns",
        control="the bad column counts a bin over the bound; a wrong bin "
        "position makes it non-zero",
        red="sabotaged: one committed bad count set to 1 turns it red, and "
        "the run exits 2",
    )
    R.limit(
        repeat_ok,
        "limit (i) on every machine type: the repeat after another call "
        "gives the same bytes",
        by="data/*.csv, retune_state block",
        red="sabotaged: a committed repeat count set to 1 turns it red (rc 2)",
    )


def section_state(B: dict) -> None:
    """Retune and checkpoint resume are exact."""
    rows = {r["check"]: r for r in B["retune_state"] if "check" in r}
    R.md("### 2.4 Retune and state")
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
        red="sabotage run: one committed repeat mismatch added -> "
        "this limit red",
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
    R.md("### 2.5 Cross-check against the FFT2D on the grid")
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
    R.md("### 2.6 Refusals")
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
    R.md("### 2.7 Crossover, by operation count (reported, not gated)")
    R.md()
    R.md(
        "These are operation counts from the object's and the FFT's cost "
        "formulas. Nothing in this table was timed, on any SIMD width, "
        "so it says nothing about speed on the width-16 native build."
    )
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


def review() -> None:
    """The review's findings, with verdicts: what the validation found."""
    R.md("## 3. Review")
    R.md()
    R.md("Findings, with verdicts. Limits are section 4.")
    R.md()
    R.find(
        "stride_changed_bits",
        "FIXED",
        "With one column (Lx = 1) the output bytes depended on the input "
        "row stride: the compiler versions the mix loop by stride and, "
        "under -ffast-math, contracted each copy into a different "
        "multiply-add. The mix now spells out its fused multiply-add "
        "wherever the target has one, so every copy rounds alike; "
        "test_stride_lx1_is_bit_exact holds it over 2000 random cases.",
    )
    R.find(
        "finite_spacing_gave_nan",
        "FIXED",
        "A finite spacing could be accepted and still put NaN into the "
        "kernel: at L = 1 a spacing of 1e307 over 22 bins left 16 bins NaN, "
        "because the check mirrored a product the compiler may regroup. "
        "Centres and spacings are now refused past DBL_MAX / 8 over their "
        "span, a comparison that cannot overflow; the core tests hold it.",
    )
    R.find(
        "floor_phase_reduction",
        "FIXED",
        "The phasor reduced its phase with floor, which is inexact for a "
        "phase just below zero (a centre of -1e-20 rounded to a whole "
        "cycle). It reduces with rint, exact by Sterbenz's lemma; "
        "test_phasor_reduction_is_exact holds it.",
    )
    R.find(
        "bound_missing_terms",
        "FIXED",
        "The Decision 5 bound left out the scalar tail's extra adds, the "
        "complex mix, the final rounding and two sqrt(2) factors; the "
        "record's worst ratio under it was 0.127. The bound now carries "
        "every term, each with its reason on the design page (§1.1).",
    )
    R.find(
        "stale_sweeps_rendered",
        "FIXED",
        "The committed sweeps were recorded on an older grid and header, "
        "378 rows under 12 columns, and still rendered as the record. The "
        "coverage limit (§1.0) now refuses a sweep that is not today's "
        "grid under today's columns.",
    )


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
    if not section_record_coverage():
        return R
    section_geometry(B)
    section_control(B)
    section_phase(B)
    section_independence(B)
    section_where_measured(B)
    section_state(B)
    section_fft(B)
    section_refusals(B)
    section_crossover(B)
    review()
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
            "**The same frequency through another configuration agrees "
            "within the bound, not bit for bit**; the same configuration "
            "gives the same bytes (§2.2, §2.3, §2.4).",
        ],
    )
    R.emit(HERE / "results.md")
    return R


if __name__ == "__main__":
    sys.exit(cli(build, HERE))
