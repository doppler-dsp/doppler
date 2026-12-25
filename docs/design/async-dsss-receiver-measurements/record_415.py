"""The receiver at the 415.1-B-1 point: its runs, rendered from their data.

The pull-in validator (``native/validation/async_dsss_receiver_pullin.c``)
with ``--emit`` prints four sections a run is kept as:

- ``pullin``: one row a draw -- the hand-over, the lock times, the flags'
  changes over the data, the error rate, and the loops' stress against
  the truth beside the design's baselines
  (docs/design/async-dsss-receiver.md §4.8, "The carrier loop's
  bandwidth": its two stresses);
- ``hist``: per cell, the bin counts of every decision's statistic (lock
  statistics on data blocks; each search and refine test over its
  threshold) and of the loops' errors, computed in C over the cell's
  draws (``dp_hist_t``, ``native/tests/dp_stats_test.h``);
- ``rule``: the five lock rules each cell's flags were decided by;
- ``transition``: every change of the symbol- and code-lock flags after
  each was sustained, with what it is attributed by: the flag's statistic
  at the change against its rule, the carrier loop's stress over the
  second before (largest error, rms, steps past the fold) and the code
  loop's largest error, and the symbols' EVM over +/-0.5 s around it.

Nothing here computes a statistic of the receiver: a figure draws the
counts the run binned, a table counts the rows it printed, and a trace
is the capture plotter (``scripts/plot_capture.py``) on a capture the
validator wrote, its reference lines read from the capture's rules file
and the run's own baseline columns.

Usage (development, until the record run is taken)::

    python record_415.py shape DIR OUT FC ESN0 RATE
    python record_415.py handover DIR OUT
    python record_415.py bn DIR [DIR ...] OUT.md
    python record_415.py lifecycle OUT

``lifecycle`` runs the lock validator's lifecycle stories (a receiver
through a signal's whole life, both carriers, 4 and 10 dB) and draws them on
the code epoch into ``OUT``, every probe the receiver has: LIFE_PAGES draws
it or LIFE_NOT_DRAWN says why not.

``DIR`` holds the shard outputs ``s*.csv`` of one slice of the sweep;
``OUT`` receives the cell's figures and its attribution table.
"""

from __future__ import annotations

import csv
import io
import json
import re
import subprocess
import sys
from collections import Counter, defaultdict
from pathlib import Path
from typing import Any

DATA = Path(__file__).resolve().parent
ROOT = DATA.parents[2]
VALIDATOR = (
    ROOT / "build/native/validation/validate_async_dsss_receiver_pullin"
)

#: A cell: carrier GHz, Es/N0 dB, ramp magnitude Hz/s, carrier window.
Cell = tuple[str, str, str]
#: A run's sections, by name, each its rows.
Data = dict[str, list[dict[str, str]]]
#: One section's rows.
Rows = list[dict[str, str]]

#: The lock statistics drawn against their rules, in the receiver's order:
#: (the histogram's quantity, its rule in the ``rule`` section).
LOCK_STATS = (
    ("sym.lock", "sym"),
    ("car.lock", "car"),
    ("code.lock", "code"),
    ("demod.lock", "demod"),
    ("demod.sync.lock", "demod_sync"),
)
#: The tests drawn over their own thresholds (1 is the decision).
TESTS = ("acq.stat/gate", "ref.stat/thr")
#: Per cell, the share of settled tracking blocks off the emitter's code
#: (the rows' own ``off_code_frac``), stated on every figure of the cell.
OFF_SHARE: dict[Cell, str] = {}
#: The carrier detector's fold, degrees of carrier phase
#: (docs/design/async-dsss-receiver.md §4.8).
FOLD_DEG = 90.0
#: The excursion levels short of the fold a change's second before is read
#: against (the validator's PI_EXC_DEG; its rows' ``exc<N>_win_frac``).
EXC_DEG = (30, 45, 60)


def csv_blocks(text: str) -> dict[str, list[dict[str, str]]]:
    """The validator's ``--emit`` output: ``# <name>`` then a CSV block."""
    out: dict[str, list[dict[str, str]]] = {}
    for chunk in text.split("# ")[1:]:
        name, _, body = chunk.partition("\n")
        out[name.strip()] = list(csv.DictReader(io.StringIO(body)))
    return out


def merge_shards(texts: list[str]) -> dict[str, list[dict[str, str]]]:
    """The shards of one run as one: rows concatenated, a cell's bin
    counts summed across shards, a cell's rules taken once (every shard of
    a cell runs the same configuration, so they agree; a disagreement is
    refused)."""
    rows: dict[str, list[dict[str, str]]] = defaultdict(list)
    hist: dict[tuple[str, ...], int] = Counter()
    rules: dict[tuple[str, ...], dict[str, str]] = {}
    for text in texts:
        b = csv_blocks(text)
        rows["pullin"] += b.get("pullin", [])
        rows["transition"] += b.get("transition", [])
        for r in b.get("hist", []):
            key = tuple(r[k] for k in r if k != "count")
            hist[key] += int(r["count"])
        for r in b.get("rule", []):
            key = (*cell_of(r), r["rule"])
            if key in rules and rules[key] != r:
                raise SystemExit(f"shards disagree on the rule {key}")
            rules[key] = r
    hist_rows = [
        dict(
            zip(
                (
                    "fc_ghz",
                    "esn0_db",
                    "rate_hz_s",
                    "draws",
                    "quantity",
                    "lo",
                    "hi",
                ),
                k,
            ),
            count=str(n),
        )
        for k, n in hist.items()
    ]
    return {**rows, "hist": hist_rows, "rule": list(rules.values())}


def cell_of(r: dict[str, str]) -> Cell:
    """A row's cell, the rate as its magnitude (a draw's sign is its
    seed's)."""
    return (
        f"{float(r['fc_ghz']):.1f}",
        f"{float(r['esn0_db']):.1f}",
        f"{abs(float(r['rate_hz_s'])):.0f}",
    )


def cell_label(cell: Cell, n: int, false: int = 0) -> str:
    """What every figure states: its cell, its draws (and the false locks
    left out of it), the front end."""
    fc, es, rate = cell
    dyn = "static" if float(rate) == 0 else f"+/-{rate} Hz/s"
    fl = f" ({false} false lock(s) apart)" if false else ""
    if OFF_SHARE.get(cell):
        fl += f"; {OFF_SHARE[cell]} of tracking off the emitter's code, apart"
    return (
        f"{fc} GHz, {es} dB Es/N0, {dyn}; {n} draws{fl}; "
        "front end spc 4, C/N0 at the antenna"
    )


def hist_of(
    data: Data, cell: Cell, quantity: str
) -> tuple[list[float], list[int], int, int]:
    """A cell's bins of one quantity ON the emitter -- blocks whose code is
    within half a chip of the truth, of draws that are not false locks; a
    receiver elsewhere tracks something else, another population, its
    share stated beside the figure: edges, counts, under, over."""
    rows = [
        r
        for r in data["hist"]
        if cell_of(r) == cell
        and r["quantity"] == quantity
        and r["draws"] == "on"
    ]
    inner = sorted(
        (r for r in rows if r["lo"] != "-inf" and r["hi"] != "inf"),
        key=lambda r: float(r["lo"]),
    )
    under = sum(int(r["count"]) for r in rows if r["lo"] == "-inf")
    over = sum(int(r["count"]) for r in rows if r["hi"] == "inf")
    edges = [float(r["lo"]) for r in inner] + [float(inner[-1]["hi"])]
    return edges, [int(r["count"]) for r in inner], under, over


def rule_of(data: Data, cell: Cell, name: str) -> dict[str, str]:
    """A cell's lock rule by name."""
    for r in data["rule"]:
        if cell_of(r) == cell and r["rule"] == name:
            return r
    raise SystemExit(f"no rule {name} for {cell}")


def _bars(
    ax: Any, edges: list[float], counts: list[int], color: str = "C0"
) -> None:
    ax.stairs(counts, edges, fill=True, color=color, alpha=0.6)


def fig_stats(data: Data, cell: Cell, n: int, out: Path, nfl: int = 0) -> None:
    """Every decision's statistic against its rule (lock statistics, data
    blocks from 1 s after the hand-over) or its own threshold (each test),
    log counts so the tail that makes a toggle shows."""
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    names = [q for q, _ in LOCK_STATS] + list(TESTS)
    fig, axes = plt.subplots(2, 4, figsize=(13, 5.6))
    for ax, q in zip(axes.flat, names):
        edges, counts, under, over = hist_of(data, cell, q)
        total = sum(counts) + under + over
        _bars(ax, edges, counts)
        ax.set_yscale("log")
        if q in dict(LOCK_STATS):
            r = rule_of(data, cell, dict(LOCK_STATS)[q])
            up, down = float(r["up_thresh"]), float(r["down_thresh"])
            ax.axvline(up, color="C2", ls="--", lw=1, label=f"up {up:g}")
            ax.axvline(down, color="C3", ls=":", lw=1, label=f"down {down:g}")
            below = sum(
                c for c, lo in zip(counts, edges) if lo + 1e-12 < down
            ) + (under if edges[0] < down else 0)
            ax.set_title(
                f"{q}: {total} values, {below} under down",
                fontsize=8,
            )
        else:
            ax.axvline(1.0, color="C3", ls="--", lw=1, label="threshold")
            over_thr = sum(c for c, lo in zip(counts, edges) if lo >= 1.0)
            note = (
                " (the squared test decides first)"
                if q == "ref.stat/thr" and total == 0
                else ""
            )
            ax.set_title(
                f"{q}: {total} tests, {over_thr + over} over{note}",
                fontsize=8,
            )
        ax.legend(fontsize=6)
        ax.tick_params(labelsize=7)
    fig.suptitle(
        "Test statistics against their thresholds (lock statistics: data "
        "blocks only, the 275-symbol code-only windows excluded) -- "
        + cell_label(cell, n, nfl),
        fontsize=9,
    )
    fig.tight_layout()
    fig.savefig(out, dpi=110)
    plt.close(fig)


def fig_stress(
    data: Data, cell: Cell, rows: Rows, out: Path, nfl: int = 0
) -> None:
    """The loops' stress: the carrier's and the code's true error, pooled
    over the cell's draws from 1 s after the hand-over, against the
    design's baselines (the ramp's lag and the jitter, from the run's own
    columns) and the detector's fold; the demod's own detector outputs
    beside them (no truth); and the hand-over transient per draw against
    0.49 * 2 pi df T / (1.886 bn)."""
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    def col(k: str) -> list[float]:
        return [float(r[k]) for r in rows if r[k] != "nan"]

    lag = col("base_lag_deg")[0]
    sd = col("base_sd_deg")[0]
    fig, axes = plt.subplots(1, 5, figsize=(16, 3.4))
    edges, counts, under, over = hist_of(data, cell, "car.err_deg")
    _bars(axes[0], edges, counts)
    axes[0].set_yscale("log")
    # The run's own per-draw means and sds, the mean signed with the
    # draw's ramp as the histogram is (C bins the error x sign(ramp)).
    sgn = [-1.0 if float(r["rate_hz_s"]) < 0 else 1.0 for r in rows]
    means = [
        s * float(r["car_mean_deg"])
        for s, r in zip(sgn, rows)
        if r["car_mean_deg"] != "nan"
    ]
    sds = col("car_sd_deg")
    m = sum(means) / len(means)
    msd = sorted(sds)[len(sds) // 2]
    for x, ls, c, lab in (
        (lag, "--", "C3", f"design |lag| {lag:.2f} (noise-free)"),
        (-lag, "--", "C3", None),
        (sd, ":", "C3", f"design sd {sd:.1f}"),
        (-sd, ":", "C3", None),
        (m, "-", "k", f"measured mean {m:+.2f}"),
        (m + msd, ":", "k", f"measured sd {msd:.1f} (median draw)"),
        (m - msd, ":", "k", None),
        (FOLD_DEG, "-", "C3", "fold"),
        (-FOLD_DEG, "-", "C3", None),
    ):
        axes[0].axvline(x, color=c, ls=ls, lw=0.8, label=lab)
    axes[0].set_title(
        f"carrier error x sign(ramp), deg: {sum(counts)} blocks", fontsize=8
    )
    axes[0].legend(fontsize=6)
    edges, counts, under, over = hist_of(data, cell, "code.err_chip")
    _bars(axes[1], edges, counts)
    axes[1].set_yscale("log")
    axes[1].set_title(
        f"code error, chip: {sum(counts)} blocks, {under + over} past +/-0.5",
        fontsize=8,
    )
    for k, q in ((2, "demod.car.e"), (3, "demod.sync.e")):
        edges, counts, under, over = hist_of(data, cell, q)
        _bars(axes[k], edges, counts)
        axes[k].set_yscale("log")
        axes[k].set_title(f"{q} (detector output, no truth)", fontsize=8)
    # The hand-over's 0.5 s against the same draw's steady 0.5 s: at the
    # floor the jitter's own peak is several sigma, so the transient shows
    # only as the excess over it. The design's step peak, per draw, is the
    # marker's color.
    pk = [
        (
            float(r["steady_peak_deg"]),
            float(r["ho_peak_deg"]),
            float(r["base_ho_deg"]),
        )
        for r in rows
        if r["ho_peak_deg"] != "nan" and r["steady_peak_deg"] != "nan"
    ]
    sc = axes[4].scatter(
        [s for s, _, _ in pk],
        [h for _, h, _ in pk],
        c=[b for _, _, b in pk],
        s=12,
        cmap="viridis",
    )
    fig.colorbar(sc, ax=axes[4]).set_label("design step peak, deg", fontsize=7)
    hi = FOLD_DEG * 1.05
    axes[4].plot([0, hi], [0, hi], color="0.5", lw=0.8, label="no excess")
    axes[4].axhline(FOLD_DEG, color="C3", lw=0.8, label="fold")
    axes[4].set_xlabel("steady peak (0.5 s from 1 s after), deg", fontsize=7)
    axes[4].set_ylabel("hand-over peak (its first 0.5 s), deg", fontsize=7)
    axes[4].set_title("hand-over transient, per draw", fontsize=8)
    axes[4].legend(fontsize=6)
    for ax in axes:
        ax.tick_params(labelsize=7)
    fig.suptitle(
        "Loop stress -- " + cell_label(cell, len(rows), nfl), fontsize=9
    )
    fig.tight_layout()
    fig.savefig(out, dpi=110)
    plt.close(fig)


def fig_times(rows: Rows, cell: Cell, out: Path) -> None:
    """Per draw: time to sustained symbol lock, time to the first change
    of each flag, and the hand-over's error."""
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    def col(k: str) -> list[float]:
        return [float(r[k]) for r in rows if r[k] != "nan"]

    fig, axes = plt.subplots(1, 3, figsize=(12, 3.0))
    axes[0].hist(col("t_sym_s"), bins=20)
    axes[0].set_title(
        f"time to sustained symbol lock, s ({len(col('t_sym_s'))} of "
        f"{len(rows)} draws)",
        fontsize=8,
    )
    axes[1].hist(
        [col("sym_tog1_s"), col("code_tog1_s")],
        bins=20,
        label=["symbol lock", "code lock"],
    )
    axes[1].set_title("time to the first change after it, s", fontsize=8)
    axes[1].legend(fontsize=6)
    axes[2].hist([abs(v) for v in col("ho_err_hz")], bins=20)
    axes[2].set_title("|hand-over error|, Hz", fontsize=8)
    for ax in axes:
        ax.tick_params(labelsize=7)
    fig.suptitle("Distributions -- " + cell_label(cell, len(rows)), fontsize=9)
    fig.tight_layout()
    fig.savefig(out, dpi=110)
    plt.close(fig)


def attribution(trans: Rows, cell: Cell) -> list[list[str]]:
    """The cell's changes, pooled over its draws, by what preceded them:
    a crossing of the carrier detector's fold in the second before, or
    none (the statistic's tail on a loop that did not cross); with the
    median largest carrier error, and the symbols' EVM around the change
    against the draw's own. A change on a block off the emitter (or of a
    false lock) is counted apart. The share is read against the rows'
    ``cross_win_frac``: how often the second before ANY settled block
    holds a crossing (``baseline()``)."""
    rows = []
    groups = defaultdict(list)
    for t in trans:
        if cell_of(t) != cell:
            continue
        if t["false_lock"] != "0" or t["on_code"] != "1":
            groups[(t["flag"], "any", "off the emitter")].append(t)
            continue
        slip = int(t["car_slips"]) > 0
        groups[
            (
                t["flag"],
                "up" if t["up"] == "1" else "down",
                "a fold crossing in the second before"
                if slip
                else "no crossing",
            )
        ].append(t)

    def med(v: list[float]) -> float:
        v = sorted(x for x in v if x == x)
        return v[len(v) // 2] if v else float("nan")

    def coasted(ts: Rows, k: str) -> float:
        return sum(t.get(k) == "1" for t in ts) / len(ts)

    def past(ts: Rows, x: float, k: str = "car_max_deg") -> float:
        return sum(float(t.get(k, "nan")) > x for t in ts) / len(ts)

    total = sum(len(v) for v in groups.values())
    for (flag, way, slip), ts in sorted(groups.items()):
        evm = [float(t["evm_db"]) - float(t["draw_evm_db"]) for t in ts]
        rows.append(
            [
                flag,
                way,
                slip,
                f"{len(ts)} of {total}",
                f"{med([float(t['car_max_deg']) for t in ts]):.0f}",
                f"{med([float(t['car_rms_deg']) for t in ts]):.1f}",
                f"{med([float(t['code_max_chip']) for t in ts]):.3f}",
                f"{med(evm):+.2f}",
                *(f"{past(ts, x):.0%}" for x in EXC_DEG),
                *(f"{past(ts, x, 'car_max_mem_deg'):.0%}" for x in EXC_DEG),
                f"{coasted(ts, 'coast_mem'):.0%}",
                f"{coasted(ts, 'coast_1s'):.0%}",
            ]
        )
    return rows


def baseline(rows: Rows, col: str = "cross_win_frac") -> str:
    """The share of settled on-emitter blocks whose second before holds a
    fold crossing (or, by ``col``, a carrier error past an excursion
    level), pooled over the draws (each draw's share, weighted equally:
    the draws are the same length)."""
    v = [float(r[col]) for r in rows if r.get(col, "nan") != "nan"]
    return f"{sum(v) / len(v):.1%}" if v else "n/a"


def baselines(rows: Rows) -> str:
    """The sentence every attribution table is read against."""
    exc = ", ".join(
        f"past {x} deg {baseline(rows, f'exc{x}_win_frac')}" for x in EXC_DEG
    )
    mem = ", ".join(
        f"past {x} deg {baseline(rows, f'exc{x}_mem_frac')}" for x in EXC_DEG
    )
    ms = 1e3 * float(rows[0].get("lock_mem_s", "nan"))
    return (
        "At a settled block on the emitter, the second before holds a fold "
        f"crossing {baseline(rows)} of the time, and a carrier error {exc}; "
        f"the symbol-lock statistic's memory before it ({ms:.0f} ms, 1 / "
        f"lock_alpha symbols) holds a carrier error {mem}, and a coasting "
        f"block {baseline(rows, 'coast_mem_frac')}: the rates a change's "
        "shares are read against."
    )


ATTR_HEAD = (
    "flag",
    "change",
    "carrier loop, 1 s before",
    "changes",
    "largest carrier error, deg (median)",
    "carrier rms, deg (median)",
    "largest code error, chip (median)",
    "EVM around it less the draw's, dB (median)",
    *(f"share with carrier error past {x} deg, 1 s before" for x in EXC_DEG),
    *(
        f"share past {x} deg within the lock statistic's memory before"
        for x in EXC_DEG
    ),
    "share coasting at it or within the lock statistic's memory before",
    "share coasting at it or in the second before",
)


def trace(
    cell: Cell,
    trans: Rows,
    out_dir: Path,
    held: bool = False,
    bn: float | None = None,
) -> Path:
    """A capture of the cell's first failing draw around its first change,
    drawn by the capture plotter: the loops' true errors with the fold and
    the baselines, the lock statistics with their rules (the receiver's
    and the demodulator's), the demodulator's carrier detector, the flags,
    the code-only windows shaded. ``held``: the first change of symbol lock
    with no fold crossing in the second before -- the pre-despread loop
    held, so the change is the demodulator's or its statistic's."""
    fc, es, rate = cell
    order = sorted(
        (
            t
            for t in trans
            if cell_of(t) == cell
            and t["false_lock"] == "0"
            and t["on_code"] == "1"
        ),
        key=lambda t: (int(t["seed"]), float(t["t_s"])),
    )
    held_ones = [
        t for t in order if t["flag"] == "sym" and int(t["car_slips"]) == 0
    ]
    # A cell with no change draws seed 1 over the same 4 s window a
    # change would get, so every cell has its trace.
    first = (held_ones if held else order)[:1] or order[:1]
    seed = int(first[0]["seed"]) if first else 1
    t0 = float(first[0]["t_s"]) if first else 17.0
    cap_dir = ROOT / "build/pullin-captures"
    cap_dir.mkdir(parents=True, exist_ok=True)
    frm, to = max(t0 - 3.0, 0.0), t0 + 1.0
    run = subprocess.run(
        [
            str(VALIDATOR),
            "--telemetry",
            str(cap_dir),
            "--draw",
            f"{fc},{es},{rate},{seed}",
            "--from",
            f"{frm}",
            "--to",
            f"{to}",
            "--emit",
            *(["--bn-carrier", f"{bn:g}"] if bn is not None else []),
        ],
        capture_output=True,
        text=True,
    )
    if run.returncode:
        sys.stderr.write(run.stderr + run.stdout)
        raise SystemExit("the capture run failed")
    stem = (
        f"pullin_{float(fc):.1f}GHz_{float(es):.0f}dB_{float(rate):.0f}Hzs_"
        f"s{seed}" + (f"_bn{bn:g}" if bn is not None else "")
    )
    tlm = cap_dir / f"{stem}.tlm"
    rules = {
        r["rule"]: r
        for r in csv.DictReader(
            (cap_dir / f"{stem}.rules.csv").open(encoding="utf-8")
        )
    }
    row = csv_blocks(run.stdout)["pullin"][0]
    lag, sd = float(row["base_lag_deg"]), float(row["base_sd_deg"])
    lines = [
        f"err.car_deg={FOLD_DEG}:fold",
        f"err.car_deg={-FOLD_DEG}",
        f"err.car_deg={lag + sd:.2f}:lag + sd",
        f"err.car_deg={-lag - sd:.2f}",
        "err.code_chip=0.5:half the spacing",
        "err.code_chip=-0.5",
    ]
    for probe, name in (
        ("rx.sym.lock", "sym"),
        ("rx.car.lock", "car"),
        ("rx.code.lock", "code"),
        ("rx.demod.lock", "demod"),
        ("rx.demod.sync.lock", "demod_sync"),
    ):
        lines += [
            f"{probe}={rules[name]['up_thresh']}:up",
            f"{probe}={rules[name]['down_thresh']}:down",
        ]
    sys.path.insert(0, str(ROOT / "scripts"))
    import plot_capture

    png = out_dir / f"trace-{stem}.png"
    args = [
        str(tlm),
        "--time",
        "--shade",
        "truth.data",
        "--xlim",
        f"{frm},{to}",
        "-o",
        str(png),
        "err.car_deg",
        "err.code_chip",
        "rx.car.lock",
        "rx.sym.lock",
        "rx.code.lock",
        "rx.demod.lock",
        "rx.demod.sync.lock",
        "rx.demod.car.e",
        "rx.sym.locked",
        "rx.code.locked",
        "rx.had_lock",
        "rx.coast",
        "rx.hold",
        "rx.release",
        "rx.state",
        "rx.ho_src",
        "rx.handover_hz",
        "rx.refused",
        "--mark",
        "rx.state",
        "--names",
        "rx.state=" + ",".join(f"{k}:{v}" for k, v in STATES.items()),
        "--names",
        "rx.ho_src=" + ",".join(f"{k}:{v}" for k, v in SOURCES.items()),
        "--line",
        "rx.release=1:released",
    ]
    for ln in lines:
        args += ["--line", ln]
    if plot_capture.main(args):
        raise SystemExit("the plot failed")
    return png


HEADER = (
    ROOT / "native/inc/doppler/async_dsss_receiver/async_dsss_receiver_core.h"
)


def header_codes(pattern: str) -> dict[int, str]:
    """A coded value's names, read from the receiver's header (one
    declaration): ``pattern`` matches a name and its value. A pattern the
    header no longer matches is refused: the report would print bare codes."""
    text = HEADER.read_text(encoding="utf-8")
    codes = {
        int(v): n.lower().replace("_", " ")
        for n, v in re.findall(pattern, text)
    }
    if not codes:
        raise SystemExit(f"{HEADER.name} has no name matching {pattern!r}")
    return codes


#: The lifecycle (dp_async_dsss_rx_state_t) and the hand-over's sources
#: (DP_ASYNC_DSSS_RX_HO_*), by value.
STATES = header_codes(r"\n  DP_ASYNC_DSSS_RX_([A-Z]+)\s*=\s*(\d)")
SOURCES = header_codes(r"#define DP_ASYNC_DSSS_RX_HO_([A-Z]+) (\d)")
#: The hand-over's sources as the rows carry them (a value's string).
HO_SRC = {str(k): v for k, v in SOURCES.items() if k}


def _pct(v: list[float]) -> tuple[float, float, float]:
    """Median, 90th percentile and worst of |v| (nearest rank)."""
    a = sorted(abs(x) for x in v)
    return (
        a[len(a) // 2],
        a[min(len(a) - 1, int(0.9 * len(a)))],
        a[-1],
    )


def on_code(r: dict[str, str]) -> bool:
    """A seed on the emitter's code: within half a chip of it. One past it
    is the search taking something else (a sidelobe, a noise peak), a
    different population, counted apart."""
    return (
        r["seed_code_chip"] != "nan" and abs(float(r["seed_code_chip"])) <= 0.5
    )


def fig_handover(rows: Rows, cell: Cell, out: Path) -> None:
    """How close acquisition brings the receiver before any loop sees it:
    the search's own seed (Doppler, code phase) and the refine's
    hand-over (Doppler by source, the code loop's starting error), the
    hand-over's age, and its Doppler error beside the ramp's drift over
    that age; each against what it is read by, from the run's own
    columns."""
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    def col(k: str, rs: Rows = rows) -> list[float]:
        return [float(r[k]) for r in rs if r[k] != "nan"]

    b = {k: float(rows[0][k]) for k in rows[0] if k.startswith("base_")}
    every = rows
    rows = [r for r in every if on_code(r)]
    off = len(every) - len(rows)
    row, pull = b["base_row_hz"], b["base_pullin_hz"]
    half_s, half_sp = b["base_half_sample_chip"], b["base_half_spacing_chip"]
    fig, axes = plt.subplots(2, 3, figsize=(15, 6.4))

    def lines(ax: Any, xs: list[tuple[float, str, str, str]]) -> None:
        for x, ls, c, lab in xs:
            ax.axvline(x, color=c, ls=ls, lw=0.9, label=lab)
            ax.axvline(-x, color=c, ls=ls, lw=0.9)

    dop = [
        (row / 2, "--", "C3", f"half the search row {row / 2:.1f}"),
        (row / 4, ":", "C3", f"its 2x interpolation {row / 4:.1f}"),
        (pull, "-", "C2", f"carrier pull-in {pull:.0f}"),
    ]
    chips = [
        (half_s, "--", "C3", f"half a search sample {half_s:.3f}"),
        (half_sp, ":", "C2", f"half the Dll spacing {half_sp:.3f}"),
    ]
    ax = axes[0, 0]
    ax.hist(col("seed_err_hz"), bins=30)
    lines(ax, dop)
    ax.set_title("the search's seed: Doppler error, Hz", fontsize=8)
    ax = axes[0, 1]
    ax.hist(col("seed_code_chip"), bins=30)
    lines(ax, chips)
    ax.set_title("the search's seed: code-phase error, chip", fontsize=8)
    ax = axes[0, 2]
    srcs = sorted({r["ho_src"] for r in rows if r["ho_src"] in HO_SRC})
    n = len(col("ho_err_hz"))
    ax.hist(
        [
            col("ho_err_hz", [r for r in rows if r["ho_src"] == k])
            for k in srcs
        ],
        bins=30,
        stacked=True,
        label=[
            f"{HO_SRC[k]}: "
            f"{sum(r['ho_src'] == k for r in rows) / max(n, 1):.0%}"
            for k in srcs
        ],
    )
    lines(ax, dop[2:])
    ax.set_title(
        f"the hand-over: Doppler error by source, Hz (1/(4T) = "
        f"{b['base_unamb_hz']:.0f}, off the axis)",
        fontsize=8,
    )
    ax = axes[1, 0]
    ax.hist(col("ho_code_chip"), bins=30)
    lines(ax, chips)
    ax.set_title(
        "the code loop's start: code error at the first block after the "
        "hand-over, chip",
        fontsize=8,
    )
    ax = axes[1, 1]
    ax.hist([1e3 * v for v in col("ho_age_s")], bins=30)
    ax.set_title("the hand-over's age (seed to hand-over), ms", fontsize=8)
    ax = axes[1, 2]
    pairs = [
        (float(r["rate_hz_s"]) * float(r["ho_age_s"]), float(r["ho_err_hz"]))
        for r in rows
        if r["ho_age_s"] != "nan" and r["ho_err_hz"] != "nan"
    ]
    ax.scatter([d for d, _ in pairs], [e for _, e in pairs], s=8)
    if any(d for d, _ in pairs):
        lo = min(d for d, _ in pairs)
        hi = max(d for d, _ in pairs)
        ax.plot([lo, hi], [-lo, -hi], color="C3", lw=0.8, label="-drift")
        ax.plot(
            [lo, hi], [-lo / 2, -hi / 2], "C3:", lw=0.8, label="-drift / 2"
        )
    ax.set_xlabel("the ramp's drift over the age, Hz", fontsize=7)
    ax.set_ylabel("hand-over Doppler error, Hz", fontsize=7)
    ax.set_title("the hand-over's error beside the drift", fontsize=8)
    for a in axes.flat:
        a.tick_params(labelsize=7)
        if a.get_legend_handles_labels()[0]:
            a.legend(fontsize=6)
    fig.suptitle(
        "Acquisition to hand-over, search-seeded -- "
        + cell_label(cell, len(rows))
        + f"; {off} seed(s) off the emitter's code (> 0.5 chip) apart",
        fontsize=9,
    )
    fig.tight_layout()
    fig.savefig(out, dpi=110)
    plt.close(fig)


def handover(argv: list[str]) -> int:
    """Every cell's acquisition-to-hand-over set, from a development run's
    shards: per cell a figure, and one table of median / 90th percentile /
    worst."""
    d, out = Path(argv[0]), Path(argv[1])
    data = merge_shards(
        [p.read_text(encoding="utf-8") for p in sorted(d.glob("s*.csv"))]
    )
    out.mkdir(parents=True, exist_ok=True)
    # A cell and an arm: the arm is the carrier bandwidth the rows ran at
    # (`bn_car`, read from the built receiver), so the guideline arm and
    # the comparison arm of one cell are two rows of the table.
    arms = sorted({(cell_of(r), r["bn_car"]) for r in data["pullin"]})
    tab = []
    for c, bn in arms:
        rows = [
            r for r in data["pullin"] if cell_of(r) == c and r["bn_car"] == bn
        ]
        fc, es, rate = c
        fig_handover(
            rows, c, out / f"handover_{fc}GHz_{es}dB_{rate}Hzs_bn{bn}.png"
        )

        every = rows
        rows = [r for r in every if on_code(r)]

        def stat(k: str, fmt: str, rs: Rows = rows) -> str:
            v = [float(r[k]) for r in rs if r[k] != "nan"]
            return " / ".join(fmt.format(x) for x in _pct(v)) if v else "n/a"

        n = len(rows)
        pull = float(rows[0]["base_pullin_hz"])
        past = sum(
            r["ho_err_hz"] != "nan" and abs(float(r["ho_err_hz"])) > pull
            for r in rows
        )
        shares = ", ".join(
            f"{HO_SRC[k]} {sum(r['ho_src'] == k for r in rows) / n:.0%}"
            for k in sorted(HO_SRC)
            if any(r["ho_src"] == k for r in rows)
        )
        # The pull-in, over every draw of the arm: the hand-over error
        # against the arm's own bound, how many fell outside it, and of
        # those how many the loop pulled in anyway (the rows' pulled_in);
        # the carrier flag's sustained time where it was, "never" counted.
        bound = float(every[0]["base_pullin_hz"])
        outside = [
            r
            for r in every
            if r["ho_err_hz"] != "nan" and abs(float(r["ho_err_hz"])) > bound
        ]
        t_car = [float(r["t_car_s"]) for r in every if r["t_car_s"] != "nan"]
        never = len(every) - len(t_car)
        # The pull-in's own time, from the truth (t_pull_s), counted from
        # the hand-over (t_track_s).
        t_pull = [
            float(r["t_pull_s"]) - float(r["t_track_s"])
            for r in every
            if r["t_pull_s"] != "nan" and r["t_track_s"] != "nan"
        ]
        never_pull = len(every) - len(t_pull)
        # Each flag by C1's corrected count (this record's §4.11): never
        # sustained, sustained and changed over the data after it,
        # sustained and clean.
        flags = []
        for name, t_key, tog_key in (
            ("sym", "t_sym_s", "sym_tog"),
            ("code", "t_code_s", "code_tog"),
            ("car", "t_car_s", "car_tog"),
            ("demod", "t_demod_s", "demod_tog"),
            ("sync", "t_sync_s", "sync_tog"),
        ):
            nev = sum(r[t_key] == "nan" for r in every)
            chg = sum(r[t_key] != "nan" and int(r[tog_key]) > 0 for r in every)
            flags.append(f"{name} {nev}/{chg}/{len(every) - nev - chg}")
        # C17's criterion from the rows' own columns: works as printed,
        # and all five flags sustained (t_car_s, t_demod_s and t_sync_s,
        # beside the symbol's and code's it already required). Equal to
        # "works" on rows the fixed harness printed.
        works_c17 = sum(
            r["works"] == "1"
            and all(
                r[k] != "nan" for k in ("t_car_s", "t_demod_s", "t_sync_s")
            )
            for r in every
        )
        tab.append(
            [
                f"{fc} GHz {es} dB "
                + ("static" if float(rate) == 0 else f"+/-{rate} Hz/s")
                + f", bn {bn}",
                stat("ho_err_hz", "{:.1f}", every),
                f"{len(outside)} of {len(every)} (> {bound:.1f} Hz)",
                f"{sum(r['pulled_in'] == '1' for r in outside)} of "
                f"{len(outside)}",
                (
                    " / ".join(f"{x:.2f}" for x in _pct(t_car))
                    if t_car
                    else "n/a"
                )
                + f"; never {never}",
                (
                    " / ".join(f"{x:.2f}" for x in _pct(t_pull))
                    if t_pull
                    else "n/a"
                )
                + f"; never {never_pull}",
                ", ".join(flags),
                f"{sum(int(r['car_slips']) > 0 for r in every)} / "
                f"{sum(r['slipped'] == '1' for r in every)}",
                f"{sum(r['works'] == '1' for r in every)} of {len(every)}",
                f"{works_c17} of {len(every)}",
                f"{n} (+{len(every) - n} off code)",
                stat("seed_err_hz", "{:.1f}"),
                stat("seed_code_chip", "{:.3f}"),
                stat("ho_err_hz", "{:.1f}"),
                f"{past} of {n} (> {pull:.0f} Hz)",
                shares,
                stat("ho_code_chip", "{:.3f}"),
                stat("ho_age_s", "{:.3f}"),
            ]
        )
    sys.path.insert(0, str(DATA.parent))
    from _record_blocks import table

    (out / "handover.md").write_text(
        "Acquisition to hand-over, search-seeded (the shipped search on the "
        "scene, from cold), against the channel's truth; each |error| as "
        "median / 90th percentile / worst over the seeds on the emitter's "
        "code (within half a chip; the rest are counted apart); front end "
        "spc 4, C/N0 at the antenna.\n\n"
        + table(
            (
                "cell, arm",
                "hand-over error, every draw, Hz",
                "outside DP_ASYNC_DSSS_RX_CARRIER_PULLIN_HZ",
                "of those, pulled in",
                "carrier lock, s",
                "pulled in after the hand-over, s",
                "flags: never / changed / clean",
                "carrier slips / data slipped",
                "works, as printed",
                "works, every flag sustained (C17)",
                "draws",
                "seed Doppler, Hz",
                "seed code, chip",
                "hand-over Doppler, Hz",
                "past the carrier pull-in",
                "hand-over source",
                "code loop's start, chip",
                "age, s",
            ),
            tab,
        )
        + "\n",
        encoding="utf-8",
    )
    return 0


def loop_snr_db(sd_deg: float) -> float:
    """The carrier loop's SNR on the squared phase, the quantity that
    slips: 1 / (4 var), var the phase error's variance in rad^2."""
    import math

    var = math.radians(sd_deg) ** 2
    return 10.0 * math.log10(1.0 / (4.0 * var))


def bn_cells(d: Path) -> tuple[Data, dict[Cell, Rows]]:
    """A run's sections and its rows by cell."""
    data = merge_shards(
        [p.read_text(encoding="utf-8") for p in sorted(d.glob("s*.csv"))]
    )
    by: dict[Cell, Rows] = defaultdict(list)
    for r in data["pullin"]:
        by[cell_of(r)].append(r)
    return data, by


def fold_cell(ok: Rows) -> str:
    """Fold crossings over the draws that reached symbol lock, then in
    parentheses those of the draws that never did. A draw that never
    locked and was not called false (seed 8 at 2.2 GHz, a data-template
    hand-over 403 Hz off) spins its carrier for the whole run, and its
    count would swamp the cell, so it is shown apart.

    >>> fold_cell(
    ...     [
    ...         {"car_slips": "2", "t_sym_s": "0.3"},
    ...         {"car_slips": "5000", "t_sym_s": "nan"},
    ...     ]
    ... )
    '2 (+5000 never locked)'
    >>> fold_cell([{"car_slips": "0", "t_sym_s": "0.3"}])
    '0'
    """
    locked = sum(int(r["car_slips"]) for r in ok if r["t_sym_s"] != "nan")
    never = [r for r in ok if r["t_sym_s"] == "nan"]
    spun = sum(int(r["car_slips"]) for r in never)
    return f"{locked}" + (f" (+{spun} never locked)" if never else "")


def bn_row(data: Data, cell: Cell, rows: Rows) -> list[str]:
    """One cell at one bandwidth: the columns the comparison reads."""
    import statistics as st

    ok = [r for r in rows if r["false_lock"] == "0"]
    n = len(rows)
    pull = float(rows[0]["base_pullin_hz"])
    outside = [
        r
        for r in rows
        if r["ho_err_hz"] != "nan" and abs(float(r["ho_err_hz"])) > pull
    ]

    def med(k: str, rs: Rows) -> float:
        v = [float(r[k]) for r in rs if r[k] != "nan"]
        return st.median(v) if v else float("nan")

    sgn = [
        (-1.0 if float(r["rate_hz_s"]) < 0 else 1.0) * float(r["car_mean_deg"])
        for r in ok
        if r["car_mean_deg"] != "nan"
    ]
    sd = med("car_sd_deg", ok)
    base = float(rows[0]["base_sd_deg"])
    edges, counts, under, _ = hist_of(data, cell, "car.lock")
    down = float(rule_of(data, cell, "car")["down_thresh"])
    tot = sum(counts) + under
    below = sum(k for k, lo in zip(counts, edges) if lo + 1e-12 < down) + under
    trans = [
        t
        for t in data["transition"]
        if cell_of(t) == cell
        and t["flag"] == "sym"
        and t["up"] == "0"
        and t["false_lock"] == "0"
        and t["on_code"] == "1"
    ]

    def share(x: int) -> str:
        if not trans:
            return "-"
        k = sum(float(t.get("car_max_mem_deg", "nan")) > x for t in trans)
        return f"{k / len(trans):.0%}"

    coast = sum(t.get("coast_mem") == "1" for t in trans)
    t_sym = [float(r["t_sym_s"]) for r in rows if r["t_sym_s"] != "nan"]
    return [
        f"{float(rows[0]['bn_car']):g}"
        + (
            f" o3{rows[0]['acq']}"
            if rows[0].get("loop_order", "2") == "3"
            else ""
        ),
        f"{sum(r['works'] == '1' for r in rows)}/{n}",
        str(n - len(ok)),
        f"{len(outside)} ({sum(r['works'] == '1' for r in outside)} work)",
        f"{med('t_sym_s', rows):.2f} / "
        + (f"{max(t_sym):.2f}" if t_sym else "n/a")
        + f" ({sum(r['t_sym_s'] == 'nan' for r in rows)} never)",
        (f"{sum(sgn) / len(sgn):+.2f}" if sgn else "n/a")
        + f" / {float(rows[0]['base_lag_deg']):.2f}",
        f"{sd:.1f} / {base:.1f}",
        f"{loop_snr_db(sd):.1f} / {loop_snr_db(base):.1f}",
        fold_cell(ok),
        f"{below / tot:.1%}" if tot else "n/a",
        f"{sum(int(r['sym_tog']) for r in ok) / max(len(ok), 1):.1f}",
        f"{sum(int(r['code_tog']) for r in ok) / max(len(ok), 1):.2f}",
        f"{len(trans)}: {share(45)} / {share(60)} "
        f"(base {baseline(ok, 'exc45_mem_frac')} / "
        f"{baseline(ok, 'exc60_mem_frac')})",
        f"{coast} (base {baseline(ok, 'coast_mem_frac')})",
    ]


def bn(argv: list[str]) -> int:
    """Cells side by side at two carrier-loop bandwidths: each DIR one
    run (its rows' bn_car say which), OUT the table."""
    out = Path(argv[-1])
    runs = [bn_cells(Path(a)) for a in argv[:-1]]
    cells = sorted(set().union(*(set(b) for _, b in runs)))
    sys.path.insert(0, str(DATA.parent))
    from _record_blocks import table

    body = []
    for c in cells:
        for data, by in runs:
            if c in by:
                fc, es, _ = c
                body.append([f"{fc} {es} dB", *bn_row(data, c, by[c])])
    head = (
        "cell",
        "bn",
        "works",
        "false locks",
        "hand-over past the pull-in",
        "t to sustained sym lock, s (median / worst)",
        "carrier mean x sign(ramp) / design lag, deg",
        "carrier sd measured / design, deg (median draw)",
        "loop SNR measured / design, dB (1/(4 var))",
        "fold crossings",
        "car.lock under down",
        "sym-lock changes / draw",
        "code-lock changes / draw",
        "sym drops: past 45 / 60 deg in 10 ms before",
        "sym drops coasting (10 ms)",
    )
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(
        "Carrier-loop bandwidth, side by side (development data; "
        "false locks and blocks off the emitter apart where stated).\n\n"
        "Loop SNR: the design figure is the loop bandwidth for the phase "
        "at the detector instant (2 Bn, dp_state_filter_loop_bandwidth). "
        "The measured carrier error reads rx.phase.car at each call's first "
        "sample, a uniform point of the update, between that instant and "
        "the phase after the kp e step (the sum costas_jitter holds its "
        "jitter to: 0.982 of 2 Bn at bn 0.01, 0.931 at 0.04, "
        "docs/design/costas.md section 1). So a measured loop SNR may sit "
        "0 to 0.08 dB above the design column at bn 0.01 and 0 to 0.31 dB "
        "at 0.04 for that alone.\n\n"
        + table(head, body)
        + "\n"
        + sizing_note(cells),
        encoding="utf-8",
    )
    return 0


def sizing_note(cells: list[Cell]) -> str:
    """The label every table with a 2.8 GHz 10 dB cell carries until the
    code-lock sizing fix lands: those misses are that, not the carrier.

    >>> sizing_note([("2.8", "10.0", "0")])[:12]
    '\\n2.8 GHz 10 '
    >>> sizing_note([("2.2", "10.0", "0")])
    ''
    """
    if not any(c[0] == "2.8" and float(c[1]) == 10.0 for c in cells):
        return ""
    return (
        "\n2.8 GHz 10 dB: the draws that do not work are the code-lock "
        "sizing (the Dll's look count from the antenna C/N0, not the "
        "despread one), a separate fix, the same at every carrier-loop "
        "bandwidth here; they are not the carrier loop.\n"
    )


def lag(argv: list[str]) -> int:
    """Per cell, the carrier error window's end against the
    update that uses it (the run's ``lag.epoch_T`` bins, code periods)
    and the share of updates whose code-period window was the natural
    one (``win_natural_frac``): DIR [DIR ...] OUT.json, the bins kept so
    a model can be evaluated over them."""
    out = Path(argv[-1])
    res = []
    for a in argv[:-1]:
        data, by = bn_cells(Path(a))
        for c, rows in sorted(by.items()):
            edges, counts, _, _ = hist_of(data, c, "lag.epoch_T")
            tot = sum(counts)
            nat = [
                float(r["win_natural_frac"])
                for r in rows
                if r.get("win_natural_frac", "nan") != "nan"
            ]
            res.append(
                {
                    "cell": list(c),
                    "bn": float(rows[0]["bn_car"]),
                    "edges": edges,
                    "counts": counts,
                    "updates": tot,
                    "mean_T": sum(
                        (lo + hi) / 2 * k
                        for lo, hi, k in zip(edges, edges[1:], counts)
                    )
                    / tot
                    if tot
                    else None,
                    "natural_share": sum(nat) / len(nat) if nat else None,
                }
            )
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps(res, indent=1), encoding="utf-8")
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    fig, ax = plt.subplots(figsize=(8, 3.6))
    for r in res:
        if not r["updates"]:
            continue
        c = r["cell"]
        ax.stairs(
            [k / r["updates"] for k in r["counts"]],
            r["edges"],
            lw=0.8,
            label=f"{c[0]} GHz {c[1]} dB bn {r['bn']:g}: "
            f"{r['updates']} updates, natural {r['natural_share']:.0%}",
        )
    ax.set_xlabel(
        "the Dll epoch's end before the carrier update, code periods "
        "(plus the chunks the look-back borrowed)",
        fontsize=7,
    )
    ax.set_ylabel("fraction of updates", fontsize=7)
    ax.set_title(
        "Carrier error window against its update, static, settled "
        "tracking; front end spc 4",
        fontsize=8,
    )
    ax.legend(fontsize=4.5, ncol=2)
    ax.tick_params(labelsize=7)
    fig.tight_layout()
    fig.savefig(out.with_suffix(".png"), dpi=110)
    plt.close(fig)
    return 0


def shape(argv: list[str]) -> int:
    """One cell's full set, from a development run's shards."""
    d, out = Path(argv[0]), Path(argv[1])
    fc, es, rate = argv[2:5]
    cell = (
        f"{float(fc):.1f}",
        f"{float(es):.1f}",
        f"{abs(float(rate)):.0f}",
    )
    data = merge_shards(
        [p.read_text(encoding="utf-8") for p in sorted(d.glob("s*.csv"))]
    )
    every = [r for r in data["pullin"] if cell_of(r) == cell]
    rows = [r for r in every if r["false_lock"] == "0"]
    nfl = len(every) - len(rows)
    offs = [
        float(r["off_code_frac"]) for r in rows if r["off_code_frac"] != "nan"
    ]
    if offs and sum(offs):
        OFF_SHARE[cell] = f"{sum(offs) / len(offs):.1%}"
    out.mkdir(parents=True, exist_ok=True)
    fig_stats(data, cell, len(rows), out / "stats.png", nfl)
    fig_stress(data, cell, rows, out / "stress.png", nfl)
    fig_times(every, cell, out / "times.png")
    tab = attribution(data["transition"], cell)
    sys.path.insert(0, str(DATA.parent))
    from _record_blocks import table

    (out / "attribution.md").write_text(
        "Changes after sustained lock, "
        + cell_label(cell, len(rows), nfl)
        + ". "
        + baselines(rows)
        + "\n\n"
        + table(ATTR_HEAD, tab)
        + "\n",
        encoding="utf-8",
    )
    built = float(
        re.search(
            r"#define DP_ASYNC_DSSS_RX_BN_CARRIER ([0-9.]+)",
            HEADER.read_text(encoding="utf-8"),
        ).group(1)
    )
    ran = float(every[0].get("bn_car", built))
    trace(
        cell,
        data["transition"],
        out,
        held=True,
        bn=None if abs(ran - built) < 1e-12 else ran,
    )
    print(json.dumps({"draws": len(rows), "changes": len(data["transition"])}))
    return 0


#: The transfer frame: 1,000 symbols at 3,000 symbols a second, the first
#: 275 of them the code-only window (the emitter's own scene numbers).
FRAME_SYM = 1000
SYM_RATE = 3000.0


def acq_draw(row: dict[str, str], trans: Rows, secs: float) -> dict:
    """One draw scored the owner's way (11-17): acquisition ends at the
    last lock change before the link stays up.

    The flags are the receiver's symbol and code locks, both down until
    their first lock: the row's ``t_sym_s`` and ``t_code_s`` (NaN: never).
    The transition section holds only the changes after a flag's first
    lock, so the two together are the whole history. ``t_acq_s`` is the
    last change of either after which both are up to the end of the draw,
    or None when that never
    happens (never acquired, or still toggling at the end). ``frames_out``
    counts the transfer frames, from the signal's arrival at t = 0 to
    ``t_acq_s``, holding any instant with either flag down; frames start
    at ``(1000 k - frame_off) / 3000`` s.

    >>> r = {
    ...     "false_lock": "0",
    ...     "frame_off": "0",
    ...     "works": "0",
    ...     "t_code_s": "0.10",
    ...     "t_sym_s": "0.20",
    ... }
    >>> tr = [
    ...     {"flag": "sym", "up": "0", "t_s": "0.30"},
    ...     {"flag": "sym", "up": "1", "t_s": "0.70"},
    ... ]
    >>> s = acq_draw(r, tr, 60.0)
    >>> s["t_acq_s"], s["frames_out"], s["verdict"]
    (0.7, 3, 'works after acquisition')
    """
    first = [
        (float(row[k]), f, True)
        for k, f in (("t_sym_s", "sym"), ("t_code_s", "code"))
        if row.get(k, "nan") != "nan"
    ]
    ev = sorted(
        first + [(float(x["t_s"]), x["flag"], x["up"] == "1") for x in trans]
    )
    state = {"sym": False, "code": False}
    down_spans: list[tuple[float, float]] = []
    t_prev, both_prev = 0.0, False
    last_change = 0.0
    for t_s, flag, up in ev:
        if not both_prev:
            down_spans.append((t_prev, t_s))
        state[flag] = up
        last_change = t_s
        t_prev, both_prev = t_s, all(state.values())
    up_at_end = both_prev
    if not up_at_end:
        down_spans.append((t_prev, secs))
    t_acq = last_change if up_at_end and ev else None
    # The other three lock indicators (owner: no lock indicator toggles in
    # the data once acquired; rows from before they were recorded have
    # none of these columns and score on the two flags alone).
    for k in ("car", "demod", "sync"):
        if f"{k}_up_end" not in row:
            continue
        if row[f"{k}_up_end"] != "1":
            t_acq = None
        elif t_acq is not None and row[f"{k}_last_s"] != "nan":
            t_acq = max(t_acq, float(row[f"{k}_last_s"]))
    off = float(row["frame_off"])
    frame_s = FRAME_SYM / SYM_RATE
    end = t_acq if t_acq is not None else secs
    frames = set()
    for a, b in down_spans:
        if b <= a or a >= end:
            continue
        k0 = int((a * SYM_RATE + off) // FRAME_SYM)
        k1 = int(((min(b, end) - 1e-12) * SYM_RATE + off) // FRAME_SYM)
        frames.update(range(k0, k1 + 1))
    if row["false_lock"] != "0":
        verdict = "false lock"
    elif row.get("slipped") == "1":
        # A slip delivers wrong data whatever the flags say: it fails
        # both scores, and "slipped while locked" counts the ones no flag
        # saw (owner's rule: a link works when its data is good).
        verdict = "slipped while locked" if t_acq is not None else "slipped"
    elif row.get("end_unsynced") == "1":
        verdict = "end unsynced"
    elif t_acq is None:
        verdict = "never acquired or still toggling"
    elif row["works"] == "1":
        verdict = "works (strict)"
    else:
        verdict = "works after acquisition"
    return {
        "t_acq_s": t_acq,
        "acq_frames": None if t_acq is None else t_acq / frame_s,
        "frames_out": len(frames),
        "held_s": None if t_acq is None else secs - t_acq,
        "verdict": verdict,
    }


def acq(argv: list[str]) -> int:
    """Cells scored the owner's way, DIR... OUT.md [--secs S]: per cell
    the strict count beside works after acquisition, false locks, never
    acquired or still toggling, the acquisition time in frames and the
    frames with any symbol out of lock (median, 90th percentile, worst,
    and the sorted list), and the shortest stretch held. No allowance:
    the distribution is printed for the owner to judge."""
    import statistics as st

    secs = 60.0
    if "--secs" in argv:
        i = argv.index("--secs")
        secs = float(argv[i + 1])
        argv = argv[:i] + argv[i + 2 :]
    out = Path(argv[-1])
    body = []
    for a in argv[:-1]:
        data, by = bn_cells(Path(a))
        for c, rows in sorted(by.items()):
            sc = []
            for r in rows:
                tr = [
                    x
                    for x in data["transition"]
                    if cell_of(x) == c
                    and x["seed"] == r["seed"]
                    and x["flag"] in ("sym", "code")
                ]
                sc.append(acq_draw(r, tr, secs))
            n = len(sc)
            strict = sum(s["verdict"] == "works (strict)" for s in sc)
            after = sum(
                s["verdict"] in ("works (strict)", "works after acquisition")
                for s in sc
            )
            fl = sum(s["verdict"] == "false lock" for s in sc)
            slw = sum(s["verdict"] == "slipped while locked" for s in sc)
            sl = slw + sum(s["verdict"] == "slipped" for s in sc)
            uns = sum(s["verdict"] == "end unsynced" for s in sc)
            # Draws in which each lock indicator changed over the data, so
            # one detector toggling everywhere reads as one detector.
            flags = ("sym", "code", "car", "demod", "sync")
            tog = " / ".join(
                str(sum(int(r.get(f"{f}_tog", "0") or 0) > 0 for r in rows))
                if f"{f}_tog" in rows[0]
                else "-"
                for f in flags
            )
            never = sum(
                s["verdict"] == "never acquired or still toggling" for s in sc
            )
            okf = sorted(
                s["acq_frames"]
                for s in sc
                if s["verdict"]
                in ("works (strict)", "works after acquisition")
            )
            fo = sorted(
                s["frames_out"]
                for s in sc
                if s["verdict"]
                in ("works (strict)", "works after acquisition")
            )
            held = [
                s["held_s"]
                for s in sc
                if s["verdict"]
                in ("works (strict)", "works after acquisition")
            ]

            def q(v: list[float], f: float) -> str:
                if not v:
                    return "-"
                return f"{v[min(len(v) - 1, int(f * len(v)))]:.2f}"

            r0 = rows[0]
            label = f"{c[0]} {c[1]} dB {c[2]} Hz/s"
            design = (
                f"o3{r0.get('acq', '-')}"
                + ("s" if r0.get("seed_rate") == "1" else "")
                if r0.get("loop_order") == "3"
                else "o2"
            )
            body.append(
                [
                    label,
                    f"{float(r0['bn_car']):g} {design}",
                    f"{strict}/{n}",
                    f"{after}/{n}",
                    str(fl),
                    f"{sl} ({slw})",
                    str(uns),
                    tog,
                    str(never),
                    (
                        f"{st.median(okf):.2f} / {q(okf, 0.9)} / {okf[-1]:.2f}"
                        if okf
                        else "-"
                    ),
                    (
                        f"{st.median(fo):g} / {q(fo, 0.9)} / {fo[-1]}"
                        if fo
                        else "-"
                    ),
                    f"{min(held):.1f}" if held else "-",
                    " ".join(f"{v:.1f}" for v in okf),
                ]
            )
    sys.path.insert(0, str(DATA.parent))
    from _record_blocks import table

    head = (
        "cell",
        "bn, design",
        "works (strict)",
        "works after acquisition",
        "false locks",
        "slipped (while locked)",
        "end unsynced (#3131)",
        "draws toggling: sym / code / car / demod / sync",
        "never acquired or still toggling",
        "acquisition, frames (median / 90th / worst)",
        "frames with a symbol out of lock (median / 90th / worst)",
        "shortest stretch held, s",
        "acquisition, frames, every working draw",
    )
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(
        "Scored the owner's way (11-17): acquisition ends at the last lock "
        "change before both flags stay up to the end of the draw "
        f"({secs:g} s). A transfer frame is 1,000 symbols, 333 ms. False "
        "locks, slips (a different alignment at a synced end) and draws "
        "still toggling at the end fail under both scores; so does an end "
        "the meter could not sync (#3131). No allowance is applied.\n\n"
        + table(head, body)
        + "\n"
        + sizing_note(
            sorted(
                {
                    cell_of(r)
                    for d in argv[:-1]
                    for r in bn_cells(Path(d))[0]["pullin"]
                }
            )
        ),
        encoding="utf-8",
    )
    return 0


#: The lock validator, whose ``--telemetry`` runs the lifecycle stories.
LOCK_VALIDATOR = VALIDATOR.with_name("validate_async_dsss_receiver_lock")
#: Its flags, on one strip, in the order a signal raises them.
LIFE_FLAGS = (
    "rx.acq.hit",
    "rx.code.locked",
    "rx.car.locked",
    "rx.demod.car.locked",
    "rx.demod.sync.locked",
    "rx.sym.locked",
    "rx.had_lock",
    "rx.coast",
    "rx.hold",
)
#: The page every story gets.
LIFE_OVERVIEW = (
    "rx.state",
    "rx.acq.fill",
    "rx.ref_fine.fill",
    "err.code_chip",
    "rx.car.freq",
    "err.car_deg",
    "rx.sym.lock",
    "rx.demod.sym.i",
)
#: One story's other pages, a stage each: with LIFE_OVERVIEW, every probe
#: there is to draw.
LIFE_PAGES = {
    "search": (
        "rx.state",
        "rx.acq.fill",
        "rx.acq.stat",
        "rx.acq.gate",
        "rx.acq.noise",
        "rx.acq.peak",
        "rx.acq.row",
        "rx.acq.col",
        "rx.acq.n_peaks",
        "rx.acq.n_held",
        "rx.acq.conc",
        "rx.refused",
        "rx.handover_hz",
        "rx.ho_src",
        "rx.cn0",
    ),
    "code": (
        "err.code_chip",
        "rx.code.e",
        "rx.code.rate",
        "rx.code.nco",
        "rx.code.lock",
        "rx.code.prompt_amp",
        "rx.code.offset_pwr",
        "rx.code.steer.e",
        "rx.code.steer.prop",
        "rx.code.steer.integ",
        "rx.code.steer.ctrl",
        "rx.code.steer.aid",
    ),
    "carrier": (
        "err.car_deg",
        "err.car_unwrapped",
        "err.demod_car_deg",
        "truth.hz",
        "rx.car.freq",
        "rx.car.nco",
        "rx.car.e",
        "rx.car.lock",
        "rx.demod.car.e",
        "rx.demod.car.freq",
        "rx.demod.car.nco",
        "rx.demod.lock",
    ),
    "symbols": (
        "rx.demod.sym.i",
        "rx.demod.sym.q",
        "rx.sym.lock",
        "rx.sym.num",
        "rx.sym.den",
        "rx.demod.sync.e",
        "rx.demod.sync.ctrl",
        "rx.demod.sync.rate",
        "rx.demod.sync.mu",
        "rx.demod.sync.lock",
        "rx.demod.sync.prop",
        "rx.demod.sync.integ",
        "rx.demod.agc.gain_db",
        "rx.demod.agc.level_db",
        "rx.release",
        "truth.data",
    ),
}
LIFE_PAGES_OF = "lifecycle-4db"
#: What no page draws, and why.
LIFE_NOT_DRAWN = {
    "rx.epoch.n": "the axis itself",
    "rx.epoch.t": "the axis itself",
    "rx.sym.t": "places the symbols on the axis",
    "stim.on": "the grey",
    "rx.ref_fine.i": "one of the sums refine.png is made from",
    "rx.ref_fine.q": "one of the sums refine.png is made from",
    "rx.ref_fine.hz": "one record a seed: on refine.png",
    "rx.ref_fine.snr_db": "one record a seed: on refine.png",
    "rx.ref_fine.thr_db": "one record a seed: on refine.png",
    "rx.ref_fine.n": "one record a seed: on refine.png",
    "rx.phase.car": "a phase that wraps; err.car_deg is it against the truth",
    "truth.car": "a phase that wraps; err.car_deg is the receiver against it",
    "rx.phase.code": "a phase that wraps; err.code_chip is it against the "
    "truth",
    "truth.code": "a phase that wraps; err.code_chip is the receiver "
    "against it",
}


def life_undrawn(probes: set[str]) -> None:
    """Refuse a capture with a probe no page draws and no line excuses, or
    a page or a line that names a probe the capture has not."""
    drawn = {*LIFE_FLAGS, *LIFE_OVERVIEW}.union(*LIFE_PAGES.values())
    listed = drawn | LIFE_NOT_DRAWN.keys()
    if both := drawn & LIFE_NOT_DRAWN.keys():
        raise SystemExit(f"drawn, and listed as not drawn: {sorted(both)}")
    if probes != listed:
        raise SystemExit(
            f"neither drawn nor listed: {sorted(probes - listed)}; not in "
            f"the capture: {sorted(listed - probes)}"
        )


def life_page(tlm: Path, probes: tuple[str, ...], png: Path) -> None:
    """One page of a story, by the capture plotter, on the code epoch."""
    sys.path.insert(0, str(ROOT / "scripts"))
    import plot_capture

    # The carrier loop reports in cycles a sample.
    fs = json.loads(Path(f"{tlm}-meta").read_text("utf-8"))["fs"]
    args = [str(tlm), "--epoch", "--shade", "stim.on", "--mark", "rx.state"]
    args += ["--flags", ",".join(LIFE_FLAGS), "--panel-in", "1.25"]
    for probe, names in (("rx.state", STATES), ("rx.ho_src", SOURCES)):
        if probe in probes:
            text = ",".join(f"{k}:{v}" for k, v in names.items())
            args += ["--names", f"{probe}={text}"]
    for probe in ("rx.car.freq", "rx.car.nco"):
        if probe in probes:
            args += ["--scale", f"{probe}={fs:g}:Hz"]
    for probe in ("rx.code.e", "rx.car.e", "rx.demod.car.e"):
        if probe in probes:
            args += ["--mean", f"{probe}=32"]
    if plot_capture.main([*args, "-o", str(png), *probes]):
        raise SystemExit("the plot failed")


def refine_sums(tlm: Path) -> dict[str, Any]:
    """The refine of a story: its sums, each at its epoch, and the estimate
    the receiver made of them."""
    import numpy as np

    sys.path.insert(0, str(ROOT / "scripts"))
    import plot_capture

    series = plot_capture.read_capture(tlm)
    fs = float(json.loads(Path(f"{tlm}-meta").read_text("utf-8"))["fs"])
    xs, _, to_ms = plot_capture._epoch_axis(tlm, fs)
    x = np.asarray(xs["rx.ref_fine.i"])
    one = {
        k: float(series[f"rx.ref_fine.{k}"][0])
        for k in ("hz", "snr_db", "thr_db", "n")
    }
    z = series["rx.ref_fine.i"] + 1j * series["rx.ref_fine.q"]
    n = int(one["n"])
    per = round(1.0 / float(np.median(np.diff(x))))
    # The nominal period, from the axis itself.
    period = float(to_ms(x[-1]) - to_ms(x[0])) / 1e3 / (x[-1] - x[0])
    return {
        "x": x[-n:],
        "z2": z[-n:] ** 2,
        "per": per,
        "dt": period / per,
        **one,
    }


def fig_refine(tlms: list[tuple[str, Path]], out: Path) -> list[list[str]]:
    """What the refine sees in its dwell, a column a carrier.

    The sums are the receiver's records and the curves are made of them
    here, squared: added up with the estimate taken out; the peak
    ``PolynomialPhaseEstimator``, which the refine runs, reads in the sums
    so far; and the spectrum it reads it from. The peak must end on the
    number the receiver recorded."""
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    import numpy as np

    from doppler.estimation import PolynomialPhaseEstimator
    from doppler.spectral import kaiser_beta_for_sidelobe, kaiser_window

    def spec(z2: Any, dt: float) -> tuple[Any, Any]:
        # The estimator's own window and padding (ppe_core.c).
        m = len(z2)
        win = np.empty(m, dtype=np.float32)
        kaiser_window(win, kaiser_beta_for_sidelobe(50.0))
        pad = 4 * (1 << int(np.ceil(np.log2(m))))
        db = 20 * np.log10(np.abs(np.fft.fft(z2 * win, pad)))
        # Half: the squared tone is at twice the carrier's offset.
        return np.fft.fftfreq(pad, dt) / 2, db - db.mean()

    rows = []
    fig, axes = plt.subplots(3, len(tlms), figsize=(13, 10), sharey="row")
    for col, (label, tlm) in zip(axes.T, tlms):
        d = refine_sums(tlm)
        z2, x, per = d["z2"], d["x"], d["per"]
        hz, db = spec(z2, d["dt"])
        grow = [*range(20 * per, len(z2), 5 * per), len(z2)]
        ppe = PolynomialPhaseEstimator(max_len=len(z2))
        seen = z2.astype(np.complex64)
        peak = [ppe.estimate(seen[:m]).snr_db for m in grow]
        if abs(peak[-1] - d["snr_db"]) > 0.1:
            raise SystemExit(
                f"{tlm.name}: the sums give {peak[-1]:.2f} dB, the "
                f"receiver recorded {d['snr_db']:.2f}"
            )
        t = np.arange(len(z2)) * d["dt"]
        level = np.sqrt(np.mean(np.abs(z2) ** 2))
        for off, color, name in (
            (0.0, "C0", "the estimate taken out"),
            (25.0, "0.6", "25 Hz beside it"),
        ):
            turn = np.exp(-4j * np.pi * (d["hz"] + off) * t)
            total = np.abs(np.cumsum(z2 * turn)) / level
            col[0].plot(x, total, color=color, label=name)
        epochs = len(z2) // per
        col[0].set_title(
            f"{label}: {len(z2):,} sums over {epochs} epochs, "
            f"{1e3 * epochs * per * d['dt']:.0f} ms",
            fontsize=10,
        )
        col[1].plot([x[m - 1] for m in grow], peak)
        order = np.argsort(hz)
        col[2].plot(hz[order], db[order], lw=0.9)
        for ax, at in ((col[1], x[-1]), (col[2], d["hz"])):
            ax.axhline(d["thr_db"], color="C3", ls="--", lw=0.9)
            ax.plot([at], [d["snr_db"]], "o", color="C1", zorder=5)
        for ax in col[:2]:
            ax.set_xlabel("code epoch")
        col[2].set_xlim(-100, 100)
        col[2].set_ylim(-20, d["snr_db"] + 5)
        col[2].set_xlabel("carrier left after the search's estimate, Hz")
        rows.append(
            [
                label,
                f"{len(z2):,}",
                f"{per}",
                f"{epochs}",
                f"{d['hz']:+.1f}",
                f"{d['snr_db']:.1f}",
                f"{d['thr_db']:.1f}",
            ]
        )
    axes[0, 0].set_ylabel("squared sums added up")
    axes[0, 0].legend(loc="upper left", fontsize=8, frameon=False)
    axes[1, 0].set_ylabel("peak over the mean dB,\nfrom the sums so far")
    axes[2, 0].set_ylabel(
        "squared spectrum at the\ndecision, over its mean dB"
    )
    for ax in axes.flat:
        ax.grid(alpha=0.3)
    fig.text(
        0.01,
        0.005,
        "Orange: the receiver's own estimate. Dashed: the threshold it was "
        "checked against. The curves are made here from its recorded sums.",
        fontsize=8,
        color="0.35",
    )
    fig.tight_layout(rect=(0, 0.02, 1, 1))
    fig.savefig(out, dpi=110)
    plt.close(fig)
    return rows


def lifecycle(argv: list[str]) -> int:
    """The lifecycle stories, run, checked for a probe left out, drawn."""
    out = Path(argv[0])
    out.mkdir(parents=True, exist_ok=True)
    caps = ROOT / "build/lifecycle-415"
    caps.mkdir(parents=True, exist_ok=True)
    run = subprocess.run(
        [str(LOCK_VALIDATOR), "--telemetry", str(caps), "--emit"],
        capture_output=True,
        text=True,
    )
    if run.returncode:
        sys.stderr.write(run.stderr + run.stdout)
        raise SystemExit("the lifecycle run failed")
    (out / "stories.csv").write_text(run.stdout, encoding="utf-8")
    stories = csv_blocks(run.stdout)["story"]
    for s in stories:
        tlm = caps / f"{s['name']}.tlm"
        meta = json.loads(Path(f"{tlm}-meta").read_text("utf-8"))
        life_undrawn(set(meta["probes"]))
        life_page(tlm, LIFE_OVERVIEW, out / f"{s['name']}.png")
    for page, probes in LIFE_PAGES.items():
        tlm = caps / f"{LIFE_PAGES_OF}.tlm"
        life_page(tlm, probes, out / f"{LIFE_PAGES_OF}-{page}.png")
    rows = fig_refine(
        [
            ("2.2 GHz, 4 dB", caps / "lifecycle-4db-lo.tlm"),
            ("2.8 GHz, 4 dB", caps / "lifecycle-4db.tlm"),
        ],
        out / "refine.png",
    )
    head = ["capture", "sums", "an epoch", "epochs", "estimate, Hz"]
    head += ["peak, dB", "threshold, dB"]
    with (out / "refine.csv").open("w", newline="", encoding="utf-8") as f:
        csv.writer(f, lineterminator="\n").writerows([head, *rows])
    return 0


if __name__ == "__main__":
    if len(sys.argv) > 1 and sys.argv[1] == "lifecycle":
        sys.exit(lifecycle(sys.argv[2:]))
    if len(sys.argv) > 1 and sys.argv[1] == "shape":
        sys.exit(shape(sys.argv[2:]))
    if len(sys.argv) > 1 and sys.argv[1] == "lag":
        sys.exit(lag(sys.argv[2:]))
    if len(sys.argv) > 1 and sys.argv[1] == "bn":
        sys.exit(bn(sys.argv[2:]))
    if len(sys.argv) > 1 and sys.argv[1] == "acq":
        sys.exit(acq(sys.argv[2:]))
    if len(sys.argv) > 1 and sys.argv[1] == "handover":
        sys.exit(handover(sys.argv[2:]))
    sys.exit(__doc__)
