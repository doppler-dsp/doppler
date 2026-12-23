"""Certify `async_dsss_receiver` -- one continuous asynchronous DSSS receiver.

Run:  make validate-py VALIDATORS=<this file>   (this report)
      make validate-async-receiver-sweep        (re-run the full sweeps into
                                                 data/, then this)
      make validate          (regenerates every report)
      make validate-check    (fails if the committed report is stale)

**C measures; Python renders and asserts.** Every number here is one of four C
harnesses': `async_dsss_receiver_lock.c` (symbol lock through a dropout, at the
415.1-B-1 point, `native/tests/dp_s415_test.h`), `async_dsss_receiver_ber.c`
(the error rate against the BPSK bound, at the same point) and
`async_dsss_receiver_loss.c` (where that loss goes, stage by stage), which
still runs at the retired 3.069 Mcps point
(`native/validation/async_dsss_receiver_common.h`) until it moves; the fourth,
`async_dsss_receiver_refine.c`, runs the receiver on noise alone (section 2.4).
The first three drive the shipped continuous-DSSS synth (`wfm_synth`) with the
harness's own data bits, the shipped `awgn` sized from C/N0, the receiver in
the specification configuration. This file parses their CSV blocks,
characterises, reviews and asserts the limits through the same `Report` every
other certified object uses -- the `conv` shape.

**Two runs, two roles.** The limits are asserted on each harness's regression
subset, `--check --emit`, re-run on every push (about 3 s and 8 s, and 6 s of
noise), so the evidence and the gate are one run and cannot disagree. The full
sweeps are committed and rendered: `data/sweep.txt` -- twenty settled dropout
draws a carrier at 10 and 4 dB -- in section 2.5, `data/ber_sweep.txt` -- the
error rate at both carriers, 4 to 7 dB, 200 errors a point -- in section 2.6,
`data/noise_search.txt` -- three hours of noise through the receiver's own
search -- in section 2.4, `data/loss_sweep.txt` -- the loss by stage at 5 and 8
dB -- in section 2.7, and `data/pullin_windows.txt` -- the errors in the
demodulator's timing pull-in after each hand-over -- in section 2.8. The loss
harness asserts its own gates in ctest (`--check`); this report renders its
sweep and asserts nothing on it. The findings and the executive summary quote
them, computed from those files, never typed. `make
validate-async-receiver-sweep` refreshes them all on purpose, and `make
validate-async-receiver-noise` the noise alone.

**Scope: BPSK.** The receiver accepts m = 2 or 4; the owner scoped this
certification to BPSK (2026-10-19), and the test library spreads BPSK only,
so m = 4 and 8 are not certified here.

**Three kinds of row.** A claim with a source (a header sentence, a bound,
a specification row) is asserted. A claim with a source the receiver does
not meet is a gap, with its issue. A measurement whose requirement nobody
has set yet is printed with its interval, citing the decision it waits on
(doppler#3157), and not asserted: no threshold is fitted to the run it would
gate.
"""

from __future__ import annotations

import csv
import statistics
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from typing import Union

from doppler.tests._repo import build_dir, exe, repo_root
from doppler.tests._validation_common import (
    Report,
    cli,
    parse_blocks,
    wilson,
)

HERE = Path(__file__).resolve().parent
DATA = HERE / "data"
SWEEP = DATA / "sweep.txt"
BER_SWEEP = DATA / "ber_sweep.txt"
LOSS_SWEEP = DATA / "loss_sweep.txt"
# Where and on what the full sweeps ran: `--sweep` writes it, the report
# names it, so a regenerated report carries its machine and commit.
SWEEP_PROVENANCE = DATA / "sweep_provenance.txt"
PULLIN_WINDOWS = DATA / "pullin_windows.txt"
ROOT = repo_root(__file__)
HARNESS = exe(
    build_dir(__file__) / "native/validation/validate_async_dsss_receiver_lock"
)
BER_HARNESS = exe(
    build_dir(__file__) / "native/validation/validate_async_dsss_receiver_ber"
)
LOSS_HARNESS = exe(
    build_dir(__file__) / "native/validation/validate_async_dsss_receiver_loss"
)
PULLIN_HARNESS = exe(
    build_dir(__file__)
    / "native/validation/validate_async_dsss_receiver_pullin"
)
REFINE_HARNESS = exe(
    build_dir(__file__)
    / "native/validation/validate_async_dsss_receiver_refine"
)
#: Section 2.4's gated run: false seeds given by hand, one after another.
NOISE_ARGS = ["--check", "--noise-only", "--emit"]
#: And its other side: a real signal at the 4 dB floor, given by hand.
SIGNAL_ARGS = ["--check", "--signal-rates", "--emit"]
#: Section 2.4's committed runs, and the machine and commit they ran on.
NOISE_DWELLS = 96_000
NOISE_RATES = DATA / "noise_rates.txt"
NOISE_SEARCH = DATA / "noise_search.txt"
SIGNAL_DWELLS = 2_000
SIGNAL_RATES = DATA / "signal_rates.txt"
#: What the fine hand-over is designed to miss of real signals:
#: 1 - ASYNC_DSSS_RX_FINE_P_HO (async_dsss_receiver_core.h). The harness
#: holds the run to the header's own constant; this only prints it.
FINE_MISS = 0.01
NOISE_PROVENANCE = DATA / "noise_search_provenance.txt"
#: Section 2.8's run, one per carrier: 16 static draws of 3 s at 10 dB, the
#: symbol errors in each 25-symbol window from the hand-over.
PULLIN_ARGS = [
    "--esn0", "10", "--rate", "0", "--draws", "16", "--secs", "3",
    "--windows", "25",
]  # fmt: skip

R = Report()

#: Spelled with Union, not `|`: a module-level alias is evaluated at import,
#: and the floor Python (3.9) has no `|` between types.
Rows = list[dict[str, Union[float, str]]]
Blocks = dict[str, Rows]

#: Columns kept as text: the dropout's per-length hold profile is a bit
#: string, which float() would read as a 60-digit number.
_TEXT = {"held"}


def _run(args: list[str], harness: Path = HARNESS) -> str:
    """Run a harness; its stdout, or a hard failure that says why.

    A missing binary, or a run whose own assertions failed, is a failure
    rather than a skip: this report has no measurement of its own, and a
    skipped or half-run one is indistinguishable from a passing one in a
    log. `make build` builds both.
    """
    if not harness.exists():
        raise SystemExit(
            f"async_dsss_receiver: {harness.relative_to(ROOT)} is not built "
            f"-- run `make build` first. Every number in this report is the "
            f"C harnesses'."
        )
    run = subprocess.run(
        [str(harness), *args], capture_output=True, text=True, check=False
    )
    if run.returncode != 0:
        raise SystemExit(
            f"async_dsss_receiver: `{harness.name} {' '.join(args)}` failed "
            f"(exit {run.returncode}):\n{run.stderr[-2000:]}"
        )
    return run.stdout


def _blocks(
    out: str,
    source: str,
    names: tuple[str, ...] = ("dropout",),
) -> Blocks:
    # The shared strict reader (#3801): a row whose field count differs from
    # its header is refused rather than zipped into a misnamed row, as the
    # lock harness's failing-case line once was, into data/ramp.csv. Read
    # as text, then typed here, so `held` stays a bit string.
    blocks = {
        name: [{k: _num(k, v) for k, v in row.items()} for row in rows]
        for name, rows in parse_blocks(out, source, numeric=False).items()
    }
    for name in names:
        if not blocks.get(name):
            raise SystemExit(
                f"async_dsss_receiver: {source} has no `# {name}` block"
            )
    return blocks


#: The error-rate harness's blocks: one row an Es/N0, one row a burst.
BER_BLOCKS = ("ber", "burst")


def _num(k: str, v: str) -> float | str:
    if k in _TEXT:
        return v
    try:
        return float(v)
    except ValueError:
        return v


def _sweep() -> Blocks:
    if not SWEEP.exists():
        raise SystemExit(
            "async_dsss_receiver: data/sweep.txt is missing -- run this "
            "validator with --sweep"
        )
    return _blocks(SWEEP.read_text(encoding="utf-8"), "data/sweep.txt")


def _ber_sweep() -> Blocks:
    if not BER_SWEEP.exists():
        raise SystemExit(
            "async_dsss_receiver: data/ber_sweep.txt is missing -- run this "
            "validator with --sweep"
        )
    return _blocks(
        BER_SWEEP.read_text(encoding="utf-8"),
        "data/ber_sweep.txt",
        BER_BLOCKS,
    )


def _loss_sweep() -> Blocks:
    if not LOSS_SWEEP.exists():
        raise SystemExit(
            "async_dsss_receiver: data/loss_sweep.txt is missing -- run this "
            "validator with --sweep"
        )
    return _blocks(
        LOSS_SWEEP.read_text(encoding="utf-8"),
        "data/loss_sweep.txt",
        ("loss",),
    )


def _noise_data(path: Path, block: str) -> Rows:
    name = f"data/{path.name}"
    if not path.exists():
        raise SystemExit(
            f"async_dsss_receiver: {name} is missing -- run "
            f"`make validate-async-receiver-noise`"
        )
    return _blocks(path.read_text(encoding="utf-8"), name, (block,))[block]


def section_noise(ns: Rows, nr: Rows, sr: Rows) -> None:
    """Section 2.4: what a false detection does to the receiver."""
    R.md("### 2.4 False detections: noise alone")
    R.md()
    R.md(
        "The search declares on noise now and then. Each false detection is "
        "a seed: the refine works on it for one dwell and, when neither of "
        "its estimators confirms a signal, refuses it, and the receiver "
        "searches again (#3791). Two runs on noise alone, at the design "
        "C/N0's reference. The first is the receiver's own search, so it "
        "says how often a false detection comes "
        "(`validate_async_dsss_receiver_refine --search-noise`, "
        "`data/noise_search.txt`):"
    )
    R.md()

    def row(tag: str, rs: Rows) -> list[str]:
        t = sum(float(r["secs"]) for r in rs)
        n = int(sum(float(r["seeds"]) - float(r["open"]) for r in rs))
        no = int(sum(float(r["refused"]) for r in rs))
        k = n - no
        return [
            tag,
            f"{t:,.0f} s",
            f"{n}",
            f"one in {t / n:.0f} s" if n else "none",
            f"{no}",
            f"{k}",
            f"{wilson(k, n)[1]:.2%}" if n else "",
        ]

    R.table(
        [
            "carrier",
            "noise",
            "false seeds",
            "how often",
            "refused",
            "reached tracking",
            "at most (95%)",
        ],
        [
            row(f"{fc:.1f} GHz", [r for r in ns if float(r["fc_ghz"]) == fc])
            for fc in sorted({float(r["fc_ghz"]) for r in ns})
        ]
        + [row("both", ns)],
    )
    R.md()
    R.md(
        "The second gives the receiver false seeds one after another, at "
        "drawn code phases and Dopplers, so it can measure how often one "
        f"gets through (`--noise-only --rates --dwells {NOISE_DWELLS}`, "
        "`data/noise_rates.txt`):"
    )
    R.md()

    def rate(k: float, n: float) -> str:
        lo, hi = wilson(int(k), int(n))
        return f"{int(k)}: {k / n:.3%} ({lo:.3%} to {hi:.3%})"

    R.table(
        [
            "carrier",
            "false seeds",
            "refused",
            "handed over by the data template",
            "handed over by the fine check",
            "on the seed alone",
            "mean dwell",
        ],
        [
            [
                f"{float(r['fc_ghz']):.1f} GHz",
                f"{int(r['dwells']):,}",
                f"{int(r['refused']):,}",
                rate(float(r["data"]), float(r["dwells"])),
                rate(float(r["fine"]), float(r["dwells"])),
                f"{int(r['seed'])}",
                f"{float(r['mean_s']):.3f} s",
            ]
            for r in nr
        ],
    )
    R.md()
    R.md(
        "The same check can refuse a real signal. The third run seeds the "
        "receiver on an emitter at the design point, 4 dB, with the seed's "
        "Doppler error drawn across one search row, static and on the "
        "Doppler ramp the receiver is built for "
        f"(`--signal-rates --dwells {SIGNAL_DWELLS}`, "
        "`data/signal_rates.txt`):"
    )
    R.md()
    R.table(
        [
            "carrier",
            "ramp",
            "real seeds",
            "handed over by the fine check",
            "by the data template",
            "refused",
        ],
        [
            [
                f"{float(r['fc_ghz']):.1f} GHz",
                "static"
                if float(r["rate_hz_s"]) == 0
                else f"±{float(r['rate_hz_s']):.0f} Hz/s",
                f"{int(r['dwells']):,}",
                f"{int(r['fine']):,}",
                f"{int(r['data']):,}",
                rate(float(r["refused"]), float(r["dwells"])),
            ]
            for r in sr
        ],
    )
    R.md()
    sk = sum(int(r["refused"]) for r in sr)
    sn = sum(int(r["dwells"]) for r in sr)
    R.md(
        "**What this settles.** A false detection costs the receiver the "
        "refine's dwell and the wait for the next block boundary, unless one "
        "of the two checks passes on noise. One that passes is tracked until "
        "the release rule lets it go. Each check is designed to pass noise "
        "on 0.100% of false seeds. "
        "The rates are printed and not asserted: the fine check's threshold "
        "counts fewer cells than it searches, and deriving that count is "
        f"#3293. Of {sn:,} real signals at the design C/N0, {sk} were "
        f"refused: at most {wilson(sk, sn)[1]:.2%} (95%), against the "
        f"{FINE_MISS:.0%} the fine hand-over is designed to miss (section "
        "4). One that is refused waits for the search to find it again."
    )
    R.md()
    R.md(
        "**What it does not.** How often a signal weaker than the design "
        "C/N0 is refused is not measured. Whether the lock flags declare on "
        "noise "
        "while such a hand-over is tracked is not measured: their false-lock "
        "limit needs the lock budget, which waits on the owner "
        "(doppler#3143, doppler#3157). A receiver built with `refine` false, "
        "or at a configuration with no fine hand-over (m = 4), tracks its "
        "seed unconfirmed. And this noise is white: a self-jammer or another "
        "code's sidelobe is not in it."
    )
    R.md()


#: The loss harness's stages, in the order they compose, and what each adds.
LOSS_STAGES = (
    ("S0", "the ideal despread: exact carrier, code and symbol edges"),
    ("S1", "ideal sums over the receiver's K partials a code period"),
    ("S1d", "the shipped Dll at K, held at truth"),
    ("S2", "+ the shipped RateConverter, at oracle timing"),
    ("S3", "+ the shipped MpskReceiver, the receiver's parameters"),
    ("S4", "the whole receiver: its search, refine and hand-over"),
)


def section_loss(lsw: Blocks) -> None:
    rows = lsw["loss"]
    k_rx = int(next(r["k"] for r in rows if r["stage"] == "S1d"))
    es_pts = sorted({float(r["esn0_db"]) for r in rows})

    def at(es: float, stage: str, k: int | None = None) -> dict:
        for r in rows:
            if (
                float(r["esn0_db"]) == es
                and r["stage"] == stage
                and (k is None or int(r["k"]) == k)
            ):
                return r
        raise SystemExit(f"async_dsss_receiver: no {stage} row at {es} dB")

    R.md("### 2.7 Where the loss goes (`data/loss_sweep.txt`)")
    R.md()
    R.md(
        "`native/validation/async_dsss_receiver_loss.c`, at the retired "
        "3.069 Mcps point (two samples a chip, 2,700 sym/s) and not at "
        "415.1-B-1, whose split is not measured yet (doppler#3156). The "
        "stimulus is at known truth (the synth's carrier, its chips from "
        "sample 0, its symbol edges): more and more of the shipped chain, "
        "each stage scored as a BER-equivalent loss, the Es/N0 the bound "
        "needs for the stage's rate subtracted from the Es/N0 applied. "
        "Every stage but S4 is scored on the same symbols and noise, so a "
        "step between stages carries less counting noise than either loss. "
        "S4 is the whole receiver on the same bursts, scored over its own "
        "settled window, like section 2.6."
    )
    R.md()
    head = ["stage"]
    for es in es_pts:
        head += [f"loss at {es:.0f} dB", "step"]
    body = []
    for stage, what in LOSS_STAGES:
        line = [f"{stage}: {what}"]
        for es in es_pts:
            r = at(es, stage, k_rx if stage == "S1" else None)
            prev = {
                "S0": None,
                "S1": "S0",
                "S1d": "S1",
                "S2": "S1d",
                "S3": "S2",
                "S4": "S3",
            }[stage]
            loss = float(r["loss_db"])
            if prev is None:
                step = ""
            else:
                p = at(es, prev, k_rx if prev == "S1" else None)
                step = f"{loss - float(p['loss_db']):+.2f} dB"
            n_bad = int(r["unsettled"])
            line += [
                f"{loss:.2f} dB ({int(r['errors']):,} errors)"
                + (f", {n_bad} burst(s) not settled" if n_bad else ""),
                step,
            ]
        body.append(line)
    R.table(head, body)
    R.md()
    ks = sorted({int(r["k"]) for r in rows if r["stage"] == "S1"})
    R.md(
        "The cut alone, against K: ideal sums at known timing, the same "
        "bursts. A partial that straddles a symbol edge carries both symbols, "
        f"and the receiver runs at K = {k_rx}."
    )
    R.md()
    R.table(
        ["K a code period"] + [f"S1 loss at {es:.0f} dB" for es in es_pts],
        [
            [f"{k}" + (" (the receiver)" if k == k_rx else "")]
            + [f"{float(at(es, 'S1', k)['loss_db']):.2f} dB" for es in es_pts]
            for k in ks
        ],
    )
    R.md()


def _pullin_windows() -> dict[str, dict[str, list[list[int]]]]:
    """The `# windows` rows of `data/pullin_windows.txt`, by bank and carrier.

    `--sweep` writes it: one `# bank <name>: <the command, commit and
    box>` line, then one row per draw of
    `validate_async_dsss_receiver_pullin --windows` at both carriers:
    `# windows fc <GHz> ... w <W>: e0 e1 ...`, the symbol errors in
    consecutive windows of W symbols from the hand-over.
    Returns ``{bank: {carrier: [draw's window counts, ...]}}``.
    """
    if not PULLIN_WINDOWS.exists():
        raise SystemExit(
            "async_dsss_receiver: data/pullin_windows.txt is missing -- "
            "see section 2.8 for the command that writes it"
        )
    out: dict[str, dict[str, list[list[int]]]] = {}
    bank = ""
    for line in PULLIN_WINDOWS.read_text(encoding="utf-8").splitlines():
        if line.startswith("# bank "):
            bank = line[len("# bank ") :].split(":", 1)[0]
            out[bank] = {}
        elif line.startswith("# windows "):
            head, counts = line.split(":", 1)
            fc = head.split()[3]
            out[bank].setdefault(fc, []).append(
                [int(c) for c in counts.split()]
            )
    return out


def section_pullin(pw: dict[str, dict[str, list[list[int]]]]) -> None:
    W = 25  # the run's --windows
    R.md(
        "### 2.8 Errors while the timing pulls in (`data/pullin_windows.txt`)"
    )
    R.md()
    R.md(
        "`native/validation/async_dsss_receiver_pullin.c --windows 25` at "
        "10 dB, static, 16 draws of 3 s a carrier: the demodulator's symbol "
        f"errors in each window of {W} symbols from the hand-over, summed "
        "over the draws that aligned. Sections 2.5 and 2.6 score from the "
        "settled point, hundreds of symbols later, so these errors are in "
        "neither."
    )
    R.md()
    rows = []
    for _bank, by_fc in pw.items():
        for fc, draws in sorted(by_fc.items()):
            n = max(len(d) for d in draws)
            tot = [sum(d[k] for d in draws if k < len(d)) for k in range(n)]
            last = max((k for k in range(n) if tot[k]), default=-1)
            rows.append(
                [
                    f"{fc} GHz",
                    f"{len(draws)}",
                    " ".join(str(t) for t in tot[: last + 2]),
                    f"{sum(tot)}",
                    f"{(last + 1) * W}",
                ]
            )
    R.table(
        [
            "carrier",
            "draws",
            f"errors a {W}-symbol window, summed",
            "errors",
            "last error by symbol",
        ],
        rows,
    )
    R.md()
    R.md(
        "The demodulator pulls its timing in after every hand-over, and the "
        "errors it makes doing so are not in the pooled rate: "
        + " and ".join(
            f"{r[3]} over {r[1]} draws at {r[0]}, the last by symbol {r[4]}"
            for r in rows
        )
        + ". A feedforward timing estimate at the hand-over is the design "
        "meant to remove the transient (`docs/design/ratesync-timing.md` "
        "section 9.3)."
    )
    R.md()


def _write_csv(d: Blocks) -> None:
    DATA.mkdir(exist_ok=True)
    for name, rows in d.items():
        if not rows:
            continue
        with (DATA / f"{name}.csv").open("w", newline="") as fh:
            w = csv.DictWriter(fh, fieldnames=list(rows[0]))
            w.writeheader()
            w.writerows(rows)


def _plot_ber(rows: Rows) -> None:
    """The committed sweep's error rate, with its 99% interval, against the
    BPSK bound -- the bound drawn by the library's own `ber_theory_ber`."""
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    import numpy as np

    from doppler.ber import ber_theory_ber

    es_all = [float(r["esn0_db"]) for r in rows]
    grid = np.linspace(min(es_all) - 0.5, max(es_all) + 0.5, 81)
    fig, ax = plt.subplots(figsize=(6.0, 4.0))
    ax.semilogy(
        grid,
        [ber_theory_ber(2, 10.0 ** (g / 10.0)) for g in grid],
        "k--",
        lw=1,
        label="BPSK bound, Q(sqrt(2 Es/N0))",
    )
    for fc in sorted({r["fc_ghz"] for r in rows}):
        at = [r for r in rows if r["fc_ghz"] == fc]
        es = np.array([float(r["esn0_db"]) for r in at])
        p = np.array([float(r["ber"]) for r in at])
        lo = np.array([float(r["ber_lo"]) for r in at])
        hi = np.array([float(r["ber_hi"]) for r in at])
        ax.errorbar(
            es,
            p,
            yerr=[p - lo, hi - p],
            fmt="o-",
            capsize=3,
            label=f"{float(fc):.1f} GHz, 99% interval",
        )
    ax.set_xlabel("Es/N0 (dB)")
    ax.set_ylabel("bit error rate")
    ax.set_title("AsyncDsssReceiver error rate against the bound, 415.1-B-1")
    ax.grid(alpha=0.3, which="both")
    ax.legend()
    fig.tight_layout()
    fig.savefig(HERE / "ber.png", dpi=110)
    plt.close(fig)


# -- summaries of the committed sweep, the numbers the prose quotes ------


def _slip_issue(r: dict[str, float | str], bursts: Rows) -> str:
    """The issue a cell's slips cite, by the kind the harness classified
    each slipped burst as (`slip_kind`): 1, the lag moved, a timing slip,
    is #3132's mechanism; 2, the phase flipped, and 3, no alignment at the
    end, are the carrier's pi slip, #3178."""
    kinds = {
        int(b["slip_kind"])
        for b in bursts
        if float(b["fc_ghz"]) == float(r["fc_ghz"])
        and float(b["esn0_db"]) == float(r["esn0_db"])
        and int(b["slipped"])
    }
    issues = []
    if 1 in kinds:
        issues.append("#3132 (timing)")
    if kinds & {2, 3}:
        issues.append("#3178 (carrier pi)")
    return ", ".join(issues) or "unclassified"


def _es(rows: Rows) -> list[float]:
    return sorted({float(r["esn0_db"]) for r in rows}, reverse=True)


def _at(rows: Rows, es: float) -> Rows:
    return [r for r in rows if float(r["esn0_db"]) == es]


def _span(xs: list[float], unit: str = "dB") -> str:
    return f"{min(xs):+.2f} to {max(xs):+.2f} {unit}"


def section_object() -> None:
    R.md("## 1. The object — one continuous asynchronous DSSS receiver")
    R.md()
    R.md(
        "The design is [`docs/design/async-dsss-receiver.md`]"
        "(../../../../../../docs/design/async-dsss-receiver.md); the "
        "contract is the header, `native/inc/doppler/async_dsss_receiver/"
        "async_dsss_receiver_core.h`. The parallel design it serves is "
        "[`docs/design/async-dsss-receiver.md`]"
        "(../../../../../../docs/design/async-dsss-receiver.md)."
    )
    R.md()
    R.md(
        "**Operating point: the 415.1-B-1 point** "
        "(`native/tests/dp_s415_test.h`, the design page's "
        "specification): a 1,023-chip Gold code at F_fwd x 31/(221 x 96) "
        "chips a second over 2.2 to 2.8 GHz, 3,000 sym/s with a 275-symbol "
        "code-only window opening every 1,000-symbol frame, 11 MSa/s, "
        "+/-1,500 Hz, a 4 dB Es/N0 floor; the receiver as built, its design "
        "C/N0 the true one. The dropout (section 2.3) and the error rate "
        "(section 2.6) run there. The loss harness (section 2.7) still runs "
        "at the retired 3.069 Mcps point, two samples a chip and 2,700 "
        "sym/s, until it moves. **BPSK only**: m = 4 and 8 are accepted by "
        "the object and not certified here (the owner's scope, 2026-10-19)."
    )
    R.md()
    R.md(
        "The header's lock and lifecycle claims, each pinned in "
        "`native/tests/async_dsss_receiver/test_async_dsss_receiver_core.c` "
        "and each seen to "
        "fail under a sabotage of the code it guards, the order "
        "`docs/dev/contributing/validation.md` requires:"
    )
    R.md()
    R.table(
        ["claim (header)", "C test"],
        [
            [
                "symbol lock: an EMA of cos 2phi over 30 symbols; 30 above "
                "0.5 declare, 15 below 0.3 drop",
                "`_test_symbol_lock_detector_symbol_by_symbol`",
            ],
            [
                "both flags down for longer than `lost_confirm_s` -> lost; "
                "not a sample early, not a call late",
                "`_test_lost_after_switch_off`",
            ],
            [
                "the plain clock restarts when a flag comes back",
                "`_test_plain_clock_restarts_on_a_flag`",
            ],
            [
                "one flag down is a degrade, not a release",
                "`_test_one_flag_down_is_a_degrade`",
            ],
            [
                "with the fine hand-over on, a seed neither estimator "
                "confirms is refused, not tracked, and counted in "
                "`refused_hits` (section 4)",
                "`_test_fine_hands_over`, "
                "`_test_a_false_seed_leaves_the_receiver_free`",
            ],
            [
                "a real signal at the design C/N0 is refused no more often "
                "than 1 - `ASYNC_DSSS_RX_FINE_P_HO`",
                "the design: `_test_fine_design`; the receiver: "
                "`validate_async_dsss_receiver_refine --signal-rates` "
                "(section 4)",
            ],
            [
                "it leaves the receiver searching, where the next detection "
                "or seed is taken",
                "`_test_a_false_seed_leaves_the_receiver_free`",
            ],
            [
                "the search restarts at the sample tracking would have "
                "started at, its first dwell at the next block boundary, and "
                "from there it is the search any receiver on that stream runs",
                "`_test_a_declined_seed_searches_as_new` (against a receiver "
                "created at that boundary, bit for bit), "
                "`_test_a_declined_seed_is_chunk_invariant`",
            ],
            [
                "a user on the air beside the false seed, or later, is found "
                "by that search",
                "`_test_a_false_seed_leaves_the_receiver_free`: at 2.2 GHz "
                "and 4 dB Es/N0, on the air from the start or from 0.3 s, "
                "one draw each, both locks up within 1.2 s of 0.3 s",
            ],
            [
                "with no fine hand-over (`m` other than 2) the seed is "
                "tracked without being confirmed",
                "`_test_fine_hands_over` (its M = 4 row)",
            ],
            [
                "a hand-off that never locks is released, on time",
                "`_test_a_handoff_that_never_locks_is_released`",
            ],
            [
                "`reacquire` releases on symbol lock alone, back to searching",
                "`_test_reacquire_is_symbol_lock_alone`, "
                "`_test_reacquire_after_switch_off`",
            ],
            [
                "a refined Doppler at or past fs/2 is refused at the "
                "hand-over, and not left readable",
                "`_test_handover_holds_the_refined_doppler_to_the_domain`",
            ],
            [
                "steps() never writes past `max_out`; what does not fit is "
                "held and delivered by the next call, in order: a starved "
                "caller's stream is a sized caller's, symbol for symbol",
                "`_test_output_capacity`",
            ],
            [
                "a call takes its input only when nothing stays held and its "
                "symbols fit; held, a call of no room takes nothing "
                "(`consumed` 0) and keeps the hold",
                "`_test_output_capacity`",
            ],
            [
                "held symbols ride the blob at one size per object, and a "
                "held count past the store is refused",
                "`_test_held_symbols_round_trip`",
            ],
            [
                "decodes at the Es/N0 floor (the 3.069 Mcps point's claim: "
                "BER under 5% at 4, 5, 6, 8 and 10 dB, no Doppler)",
                "`_test_awgn_esn0_floor`",
            ],
            [
                "at 5 dB on a 500 Hz/s ramp, the same point, it reaches "
                "tracking with a finite Doppler (whether it decodes there is "
                "not asserted)",
                "`_test_spec_combined_scenario_at_spec_floor`",
            ],
            [
                "`differential` acts in a demap this object does not offer: "
                "steps()' symbols are the same either way (`@param "
                "differential`, #2471)",
                "`_test_differential_does_not_change_the_symbols`",
            ],
        ],
    )
    R.md()


def characterise(
    d: Blocks, sw: Blocks, bsw: Blocks, ns: Rows, nr: Rows, sr: Rows
) -> None:
    R.md("## 2. Characterisation")
    R.md()
    R.md(
        "Section 2.3 is the `--check` run; 2.4 to 2.7 are the committed "
        "full sweeps. 2.1 and 2.2 say where the 3.069 Mcps rows went."
    )
    R.md()

    R.md("### 2.1 Arrival: measured at the use case's cells")
    R.md()
    R.md(
        "How soon a new signal is acquired is measured where the use case "
        "is: the pull-in validator's cells "
        "(`native/validation/async_dsss_receiver_pullin.c`), at the "
        "415.1-B-1 point with the ruled dynamics. 415.1-B-1 section 7.4.1's "
        "acquisition requirement -- PN lock, the receiver's code lock, at "
        "probability 0.9 within 20 s -- is asserted there in every cell of "
        "the receiver as built. This harness's 3.069 Mcps arrival rows "
        "retired with that point. How soon the receiver must be DECODING "
        "after arrival is a requirement nobody has set (doppler#3157)."
    )
    R.md()

    R.md("### 2.2 Quality: retired with the 3.069 Mcps point")
    R.md()
    R.md(
        "The EVM rows, and the band they were held to, retired with the "
        "3.069 Mcps point: the band was two lines fitted to the full "
        "sweep's own draws, a threshold derived from the run it gated. Its "
        "successor, an error rate within an allowed loss of the BPSK bound "
        "at the floor, waits on that loss (doppler#3157); the error rate "
        "itself is section 2.6."
    )
    R.md()

    R.md("### 2.3 Dropout: symbol lock when the signal goes (415.1-B-1)")
    R.md()
    R.md(
        "A draw settled in tracking with symbol lock held at the 415.1-B-1 "
        "point, then cut at a random sample, mid-data (the symbols either "
        "side are data, none in a frame's code-only window); the noise runs "
        "on. `held` is the longest dropout lock rode out; the re-lock times "
        "are from the signal's return. **Printed, not asserted**: how soon a "
        "receiver must drop symbol lock once its signal is gone has no "
        "specification row, and waits on the owner (doppler#3157)."
    )
    R.md()
    R.table(
        [
            "carrier",
            "Es/N0",
            "lock falls, gone for good",
            "longest dropout held",
            "back after 50 ms out",
            "back after 200 ms out",
        ],
        [
            [
                f"{r['fc_ghz']:.1f} GHz",
                f"{r['esn0_db']:.0f} dB",
                f"{r['drop_ms']:.1f} ms",
                f"{r['hold_ms']:.1f} ms",
                f"{r['back_50_ms']:.1f} ms",
                f"{r['back_200_ms']:.1f} ms",
            ]
            for r in d["dropout"]
            if r["settled"]
        ],
    )
    R.md()

    section_noise(ns, nr, sr)

    R.md("### 2.5 The full sweep (`data/sweep.txt`)")
    R.md()
    R.md(
        "The dropout over more draws, committed and rendered, never re-run "
        "on a push: up to twenty settled draws a carrier and Es/N0, at 10 "
        "and 4 dB, from at most forty tried. Printed, not asserted "
        "(doppler#3157)."
    )
    R.md()
    rows = []
    for fc in sorted({float(r["fc_ghz"]) for r in sw["dropout"]}):
        for es in _es(sw["dropout"]):
            dr = [
                r for r in _at(sw["dropout"], es) if float(r["fc_ghz"]) == fc
            ]
            ok = [r for r in dr if r["settled"]]
            drops = [float(r["drop_ms"]) for r in ok if r["drop_ms"] >= 0]
            rows.append(
                [
                    f"{fc:.1f} GHz",
                    f"{es:.0f} dB",
                    f"{len(ok)} of {len(dr)}",
                    (
                        f"{statistics.median(drops):.1f} / {max(drops):.1f} ms"
                        if drops
                        else "--"
                    ),
                    f"{sum(1 for r in ok if r['drop_ms'] < 0)}",
                ]
            )
    R.table(
        [
            "carrier",
            "Es/N0",
            "draws settled",
            "lock falls after a loss, median / worst",
            "held through the watch",
        ],
        rows,
    )
    R.md()

    ber = bsw["ber"]
    bursts = bsw["burst"]
    conf = 100.0 * float(ber[0]["conf"])
    R.md("### 2.6 Error rate against the BPSK bound (`data/ber_sweep.txt`)")
    R.md()
    R.md(
        "`native/validation/async_dsss_receiver_ber.c`, at 415.1-B-1: the "
        "point's receiver on the 415.1 scene, one emitter at 2.2 or 2.8 GHz, "
        "bursts of 6 s from the signal's first sample, the carrier offset "
        "uniform over +/-1,500 Hz, the harness's own i.i.d. bits in the "
        "1,000-symbol frame with its code-only window. Every symbol "
        "the receiver emits is kept. The measurement is "
        "`native/tests/dp_ber_test.h`'s. The window starts at the latest of "
        "the receiver's five lock flags' sustained symbols (symbol, code, "
        "carrier, demodulator carrier and sync, from its status record; "
        "`dp_ber_lock_all()`), inside the lock allocation: the design page's "
        "section 4.12, 'The error-rate window'. The demodulator's analytic "
        "settle budget is a check only, on hand-overs inside the carrier "
        "loop's no-slip edge (`early_lock`). The lag and the BPSK phase "
        "are detected against a marker of truth past that, and a second "
        "detection at the burst's end must agree (a burst that slipped is "
        "counted, never folded in). Bursts run until 200 errors (inverse "
        f"binomial sampling), so the {conf:.0f}% interval is exact. The "
        "**loss** is the Es/N0 the bound needs for the measured rate, "
        "subtracted from the Es/N0 applied, **over the bursts that settled**: "
        "a burst with no settled window is not scored, and is counted on its "
        "own (below). A burst whose end alignment differs from its start's "
        "SLIPPED: it is counted, and kept out of the rate, so **every BER "
        "below is over the bursts that did not slip**, and the slip rate it "
        "excludes sits beside it with its interval. A link works only with "
        "no slip and its end in sync (the owner's rule), so a cell that "
        "slipped is a gap, not a verdict, whatever its rate reads. The bound "
        "is asserted: no rate's interval lies wholly below it. The loss is "
        "printed: the allowed loss is the owner's to set (doppler#3157). Of "
        "it, the Dll replica's correlation loss rho^2/kappa is derived from "
        "the code's transitions (the design page, section 3.6; #3134); the "
        "remainder is unattributed until the stage split runs at this point "
        "(doppler#3156)."
    )
    R.md()
    R.table(
        [
            "carrier",
            "Es/N0",
            "slipped (interval)",
            "BER, unslipped bursts",
            f"{conf:.0f}% interval",
            "bound",
            f"loss ({conf:.0f}% interval)",
            "of which derived",
            "bursts settled",
            "symbols",
            "EVM loss",
            "M2M4",
        ],
        [
            [
                f"{float(r['fc_ghz']):.1f} GHz",
                f"{float(r['esn0_db']):.0f} dB",
                f"{int(r['slipped'])} of "
                f"{int(r['bursts']) - int(r['unsettled'])} "
                f"({float(r['slip_lo']):.2f} to {float(r['slip_hi']):.2f})"
                + (
                    f" — GAP, {_slip_issue(r, bursts)}"
                    if int(r["slipped"])
                    else ""
                ),
                f"{float(r['ber']):.2e}",
                f"{float(r['ber_lo']):.2e} to {float(r['ber_hi']):.2e}",
                f"{float(r['theory']):.2e}",
                f"{float(r['loss_db']):.2f} dB "
                f"({float(r['loss_lo_db']):.2f} to "
                f"{float(r['loss_hi_db']):.2f})",
                f"{float(r['replica_loss_db']):.2f} dB (replica), "
                "remainder unattributed",
                f"{int(r['bursts']) - int(r['unsettled'])} of "
                f"{int(r['bursts'])}",
                f"{int(r['symbols']):,}",
                f"{float(r['evm_db']) - float(r['evm_ideal_db']):+.2f} dB",
                f"{float(r['m2m4_db']):.2f} dB",
            ]
            for r in ber
        ],
    )
    R.md()
    R.md("![BER against the bound](ber.png)")
    R.md()
    n_unset = sum(1 for r in bursts if not r["settled"])
    # A burst that never tracked has no hand-over (NaN): the harness's floor
    # fails it, so none reaches this list.
    unset = [
        abs(float(r["handover_err_hz"]))
        for r in bursts
        if not r["settled"] and r["handover_err_hz"] == r["handover_err_hz"]
    ]
    kept = [abs(float(r["handover_err_hz"])) for r in bursts if r["settled"]]
    slips = sum(int(r["slipped"]) for r in ber)
    pullin = float(ber[0]["pullin_hz"])
    past = [e for e in kept if e > pullin]
    far = [e for e in kept if unset and e >= min(unset)]
    counts = ", ".join(
        f"{int(r['unsettled'])} at {float(r['fc_ghz']):.1f} GHz "
        f"{float(r['esn0_db']):.0f} dB"
        for r in ber
        if int(r["unsettled"])
    )
    R.md(
        f"The loss is over {len(kept)} of the {len(bursts)} bursts: the ones "
        f"that settled. "
        + (
            "None slipped."
            if slips == 0
            else f"{slips} slipped: printed, not yet classified."
        )
        + f" {n_unset} had no settled window and are not scored: symbol lock "
        f"was not sustained, or came too late in the burst to leave one "
        f"({R.ref('handoff_can_miss_the_carrier')})"
        + (f": {counts}." if counts else ".")
        + " The 3.069 Mcps point's ratchet on that count retired with it; a "
        "415.1 one is set from a committed sweep, never from the run it "
        "would gate, so the count is printed."
        + (
            f" Each was handed over {min(unset):.0f} to {max(unset):.0f} Hz "
            f"off its carrier (the refine's carrier against the truth), but "
            f"no line in Hz separates them from the bursts that settled: "
            f"{len(past)} of the {len(kept)} that settled were handed over "
            f"past {pullin:.0f} Hz and {len(far)} past {min(unset):.0f} Hz, "
            f"up to {max(kept):.0f} Hz. Where the searching path's pull-in "
            f"ends is #2409's question. The harness keeps one floor: inside "
            f"{pullin:.0f} Hz, the pre-despread loop's reliable pull-in "
            f"(twice `ASYNC_DSSS_RX_CARRIER_PULLIN_HZ`), the hand-over cannot "
            f"be why "
            f"a burst did not settle, and none did "
            f"({sum(int(r['unsettled_inside']) for r in ber)})."
            if unset
            else ""
        )
        + " The EVM is `dp_ber_report()`'s cross-check over the same windows, "
        "and its loss is over that meter's ideal (`dp_ber_evm_ideal_db()`). "
        "The blind M2M4 reads "
        + _span([float(r["m2m4_db"]) - float(r["esn0_db"]) for r in ber])
        + f" from the applied Es/N0 ({R.ref('evm_agrees_with_error_rate')})."
    )
    R.md()


def review(sw: Blocks, bsw: Blocks) -> None:
    R.md("## 3. Review — findings, with verdicts")
    R.md()
    R.find(
        "steps_max_out_not_a_bound",
        "FIXED",
        "`steps_max_out(x_len)` is the call's bound: the symbols held plus "
        "the most a call of `x_len` samples can produce, by the chain's "
        "structure (the code loop's own bound, the converter's fixed rate, "
        "one symbol per demodulator input, one hand-over a call). What does "
        "not fit `out` is held and delivered first by the next call, and a "
        "call takes its input only when its symbols fit (#2469). Until "
        "then `steps_max_out()` returned 0, and a call that completed a "
        "carried code period at more than one symbol a period dropped what "
        "did not fit `out` silently.",
    )
    R.find(
        "differential_is_inert",
        "GAP",
        "`differential` is inert here: it reaches MpskReceiver's `bits()` "
        "demap, and this object returns soft symbols only "
        "(`_test_differential_does_not_change_the_symbols`). Remove it or "
        "add `bits()`: #2471.",
    )
    unset = sum(1 for r in bsw["burst"] if not r["settled"])
    R.find(
        "handoff_can_miss_the_carrier",
        "CONFIRMED",
        f"A first hand-off can land off the carrier and never pull in. With "
        f"`reacquire` off (the binding's default, and the error-rate "
        f"harness's), {unset} of the {len(bsw['burst'])} bursts of the "
        f"415.1 error-rate sweep never settled (section 2.6): the "
        f"refine handed over outside the carrier loops' pull-in, code lock "
        f"came up and symbol lock never did. `reacquire` recovers a missed "
        f"hand-off by searching again. The hand-off accuracy is #2409; "
        f"`reacquire` as the default is #3092.",
    )
    R.find(
        "carrier_lock_flag_toggles",
        "GAP",
        "The pre-despread carrier loop's lock flag (`car.locked`) uses the "
        "Costas default rule, which is sized against noise only: its "
        "thresholds were never sized for a miss rate under signal. At "
        "415.1-B-1, 2.8 GHz and 4 dB, the signal's own metric sits on the "
        "declare threshold and the flag toggles in the data with the loop on "
        "frequency, which breaks the owner's rule that a working link shows "
        "no lock toggle in the data. The receiver never calls "
        "`dp_costas_configure_lock()`. #3176 carries the measurement and the "
        "closed-form statistic its sizing needs.",
    )
    R.find(
        "lock_and_release_c_only",
        "C-ONLY",
        "The lock detector's hysteresis, the release clock's edges and the "
        "hand-over domain are certified symbol by symbol and sample by "
        "sample in the C tests of section 1; the binding exposes only the "
        "flags, which section 2 reads.",
    )
    ber = bsw["ber"]
    loss = [float(r["loss_db"]) for r in ber]
    gap = [float(r["m2m4_db"]) - float(r["esn0_db"]) for r in ber]
    evm = [float(r["evm_db"]) - float(r["evm_ideal_db"]) for r in ber]
    agree = float(ber[0]["m2m4_agree_db"])
    bursts = bsw["burst"]
    n_set = sum(1 for r in bursts if r["settled"])
    R.find(
        "evm_agrees_with_error_rate",
        "FIXED",
        f"Over the {n_set} of {len(bursts)} bursts that settled, the error "
        f"rate sits {min(loss):.2f} to {max(loss):.2f} dB from the BPSK "
        f"bound (section 2.6), and the EVM over the same windows reads "
        f"{min(evm):+.2f} to {max(evm):+.2f} dB over its ideal. Until "
        f"#2495 the two disagreed: the Dll divided each code period's "
        f"partials by that period's own signal-plus-noise magnitude, which "
        f"compressed the in-phase error, so the EVM read near its ideal and "
        f"the blind M2M4 2.4 to 2.8 dB above the applied Es/N0 while the "
        f"error rate sat 0.9 dB from the bound. The Dll divides by a slowly "
        f"tracked level now, its error circular, and the blind M2M4 reads "
        f"{min(gap):+.2f} to {max(gap):+.2f} dB from the applied Es/N0, "
        f"inside `dp_ber_report()`'s {agree:.1f} dB "
        f"(`DP_BER_M2M4_AGREE_DB`) at every point. Where the loss goes, "
        f"stage by stage, is section 2.7: the cut into four partials a code "
        f"period, the demodulator's loops and the front end's tracking.",
    )


def limits(d: Blocks, sw: Blocks, noise: Rows, signal: Rows) -> None:
    R.md("## 4. Limits — claims a caller may rely on")
    R.md()
    R.md(
        "The 3.069 Mcps point's arrival, EVM, dropout and false-lock limits "
        "retired with it (the owner's ruling). Their successors: "
        "acquisition is asserted on the pull-in validator's cells "
        "(415.1-B-1 section 7.4.1); the dropout time, the allowed loss and "
        "the decoding time wait on the owner, and their rows are printed "
        "(doppler#3157); what a false detection does is asserted below, and "
        "the lock flags on noise wait on the lock budget (doppler#3143). "
        "The error rate below is at 415.1-B-1, held to the BPSK bound; its "
        "allowed loss is doppler#3157's, so section 2.6 prints it."
    )
    R.md()
    # Noise alone: false seeds given one after another, so the gate has
    # hundreds of them in seconds where the search makes one a minute.
    refused = [r for r in noise if int(r["ho_src"]) == 0]
    n = len(noise)
    R.limit(
        n >= 300
        and len(refused) > 0
        and all(int(r["ho_src"]) != 1 for r in noise),
        f"[2.8 GHz, noise alone] of {n} false seeds none is tracked on the "
        f"seed alone: an estimator hands it over or the receiver refuses it",
    )
    for r in signal:
        k, m = int(r["refused"]), int(r["dwells"])
        R.limit(
            m >= 300 and wilson(k, m)[0] <= FINE_MISS,
            f"[{float(r['fc_ghz']):.1f} GHz {float(r['esn0_db']):.0f} dB] of "
            f"{m} seeds on a real signal {k} are refused: not shown to "
            f"exceed the {FINE_MISS:.0%} the fine hand-over is designed to "
            f"miss (at most {wilson(k, m)[1]:.2%}, 95%; section 2.4 has the "
            f"larger run)",
        )
    # The error rate at 415.1: what the harness asserts, read from the row
    # it asserted -- valid, not below the bound, and no burst handed over
    # inside the reliable pull-in left unsettled.
    for r in d["ber"]:
        tag = f"[{float(r['fc_ghz']):.1f} GHz {float(r['esn0_db']):.0f} dB]"
        R.limit(
            bool(r["ok"]),
            f"{tag} the error rate is a result: settled, aligned, "
            f"{int(r['errors'])} errors, and its EVM, M2M4 and theory "
            f"cross-checks agree",
        )
        R.limit(
            float(r["ber_hi"]) >= float(r["theory"]),
            f"{tag} the error rate is not below the BPSK bound (its "
            f"interval's upper limit, {float(r['ber_hi']):.2e}, reaches "
            f"{float(r['theory']):.2e})",
        )
        R.limit(
            int(r["slipped"]) == 0,
            f"{tag} no burst slipped: each ends aligned as it started (a "
            f"link works only with no slip and its end in sync, the owner's "
            f"rule)",
        )
        R.limit(
            int(r["handed_inside"]) == int(r["bursts"])
            and int(r["unsettled_inside"]) == 0,
            f"{tag} every one of {int(r['bursts'])} bursts is handed over "
            f"inside the carrier loop's reliable pull-in, "
            f"{float(r['pullin_hz']):.0f} Hz, and none fails to settle",
        )


def _takeaways(sw: Blocks, bsw: Blocks) -> list[str]:
    loss = [float(r["loss_db"]) for r in bsw["ber"]]
    es = [float(r["esn0_db"]) for r in bsw["ber"]]
    replica = float(bsw["ber"][0]["replica_loss_db"])
    bursts = bsw["burst"]
    n_set = sum(1 for r in bursts if r["settled"])
    dr = [r for r in sw["dropout"] if r["settled"]]
    drops = [float(r["drop_ms"]) for r in dr if r["drop_ms"] >= 0]
    return [
        f"**The error rate sits {min(loss):.2f} to {max(loss):.2f} dB from "
        f"the BPSK bound at 415.1-B-1, once settled** ({min(es):.0f} to "
        f"{max(es):.0f} dB, both carriers, {n_set} of {len(bursts)} bursts "
        f"settled; 2.6). {replica:.2f} dB of it is the Dll replica's "
        f"correlation loss, derived (#3134); the allowed loss is "
        f"doppler#3157's. "
        + (
            f"The other {len(bursts) - n_set} never settled "
            f"({R.ref('handoff_can_miss_the_carrier')})."
            if n_set < len(bursts)
            else "Every burst settled."
        ),
        f"**Turn `reacquire` on.** A first hand-off can miss the carrier "
        f"and, without it, never recover "
        f"({R.ref('handoff_can_miss_the_carrier')}, #2409, #3092).",
        f"**A signal that leaves drops symbol lock in "
        f"{statistics.median(drops):.0f} ms** at the 415.1-B-1 point "
        f"(median of {len(drops)} settled draws, worst {max(drops):.0f} ms; "
        f"2.5). Printed, not asserted: the requirement is not set "
        f"(doppler#3157).",
    ]


def build(write: bool = True) -> Report:
    global R
    R = Report(write=write)
    R.md("# AsyncDsssReceiver — validation report")
    R.md()
    section_object()
    d = _blocks(_run(["--check", "--emit"]), "the --check run")
    d.update(
        _blocks(
            _run(["--check", "--emit"], BER_HARNESS),
            "the error-rate --check run",
            BER_BLOCKS,
        )
    )
    noise = _blocks(
        _run(NOISE_ARGS, REFINE_HARNESS), "the noise run", ("noise",)
    )["noise"]
    ns = _noise_data(NOISE_SEARCH, "search_noise")
    nr = _noise_data(NOISE_RATES, "noise_rates")
    sr = _noise_data(SIGNAL_RATES, "signal_rates")
    signal = _blocks(
        _run(SIGNAL_ARGS, REFINE_HARNESS), "the signal run", ("signal_rates",)
    )["signal_rates"]
    sw = _sweep()
    bsw = _ber_sweep()
    lsw = _loss_sweep()
    if write:
        _write_csv(d)
        _plot_ber(bsw["ber"])
    characterise(d, sw, bsw, ns, nr, sr)
    section_loss(lsw)
    section_pullin(_pullin_windows())
    review(sw, bsw)
    limits(d, sw, noise, signal)
    R.executive("AsyncDsssReceiver", _takeaways(sw, bsw))
    R.summary(
        "\n- Raw run: `data/dropout.csv`, `data/ramp.csv`, "
        "`data/code_lock.csv` and `data/code_lock_terms.csv` (the lock "
        "harness; the last two are the code lock's statistic against the "
        "detection model and its signal and noise terms, #3134), "
        "`data/ber.csv`, `data/burst.csv` and `data/spec.csv` "
        "(the error-rate harness) -- the two harnesses' `--check --emit` "
        "blocks; "
        "`data/sweep.txt`, `data/ber_sweep.txt` and `data/loss_sweep.txt` "
        "-- the three harnesses' full sweeps; `data/window_comparison.txt` "
        "-- the error-rate harness's `--window-comparison`, both carrier "
        "windows paired at the 4 dB floor, the measurement the owner's "
        "decision on the code-period window rests on (measured with the "
        "Gardner timing detector, before DTTL); "
        "`data/pullin_windows.txt` -- the pull-in harness's `--windows 25` "
        "on the bank as built; "
        "`data/noise_search.txt`, `data/noise_rates.txt` and "
        "`data/signal_rates.txt` -- the refine harness's `--search-noise`, "
        "`--noise-only --rates` and `--signal-rates`, run on "
        + NOISE_PROVENANCE.read_text(encoding="utf-8").strip()
        + ". "
        + (
            "The full sweeps ran on "
            + SWEEP_PROVENANCE.read_text(encoding="utf-8").strip()
            + " (`data/sweep_provenance.txt`)."
            if SWEEP_PROVENANCE.exists()
            else ""
        )
    )
    R.emit(HERE / "results.md")
    return R


def _here() -> str:
    """The machine and commit a committed run is stamped with.

    The machine by its CPU model, the string the record stamps and the
    benchmark labels use, never its hostname: the files are tracked (#3858).
    """
    sys.path.insert(0, str(ROOT / "scripts"))
    from bench_levels import cpu_model

    sha = subprocess.run(
        ["git", "rev-parse", "--short=9", "HEAD"],
        capture_output=True,
        text=True,
        cwd=HERE,
    ).stdout.strip()
    return f"{cpu_model()} at {sha}"


def _sweep_noise() -> None:
    # Five runs of one core each, side by side; the two carriers' rows are
    # one block.
    rates = ["--noise-only", "--rates", "--emit", "--dwells"]
    jobs = [["--search-noise", "--emit"]] + [
        [*rates, str(NOISE_DWELLS), "--fc", fc] for fc in ("2.2", "2.8")
    ]
    sig = ["--signal-rates", "--emit", "--dwells", str(SIGNAL_DWELLS)]
    jobs += [[*sig, "--fc", fc] for fc in ("2.2", "2.8")]
    with ThreadPoolExecutor(len(jobs)) as pool:
        found, lo, hi, slo, shi = pool.map(
            lambda a: _run(a, REFINE_HARNESS), jobs
        )
    NOISE_SEARCH.write_text(found, encoding="utf-8")
    NOISE_RATES.write_text(
        lo + "".join(hi.splitlines(keepends=True)[2:]), encoding="utf-8"
    )
    SIGNAL_RATES.write_text(
        slo + "".join(shi.splitlines(keepends=True)[2:]), encoding="utf-8"
    )
    NOISE_PROVENANCE.write_text(_here() + "\n", encoding="utf-8")


def _run_sweeps() -> None:
    """Run every harness's full sweep into data/, with its provenance."""
    DATA.mkdir(exist_ok=True)
    # Side by side: each harness is one process, and none reads a clock.
    with ThreadPoolExecutor(3) as pool:
        sweeps = {
            path: pool.submit(_run, ["--emit"], harness)
            for path, harness in (
                (SWEEP, HARNESS),
                (BER_SWEEP, BER_HARNESS),
                (LOSS_SWEEP, LOSS_HARNESS),
            )
        }
        _sweep_noise()
    # Every result first, then the files and their stamp: a harness that
    # fails leaves no new sweep under the old provenance. A block that ends
    # in a blank line is cut to one newline, as the lint hook wants it.
    texts = {
        path: sweep.result().rstrip("\n") + "\n"
        for path, sweep in sweeps.items()
    }
    machine, _, sha = _here().rpartition(" at ")
    # Section 2.8's file: the harness's `# windows` rows for both
    # carriers, under the one `# bank` line _pullin_windows() keys on.
    rows = [
        line
        for fc in ("2.2", "2.8")
        for line in _run(
            ["--fc", fc, *PULLIN_ARGS], PULLIN_HARNESS
        ).splitlines()
        if line.startswith("# windows ")
    ]
    texts[PULLIN_WINDOWS] = (
        "# bank coverage: validate_async_dsss_receiver_pullin --fc "
        f"{{2.2,2.8}} {' '.join(PULLIN_ARGS)}, at {sha} on "
        f"{machine}\n" + "\n".join(rows) + "\n"
    )
    texts[SWEEP_PROVENANCE] = f"{machine} at {sha}\n"
    for path, text in texts.items():
        path.write_text(text, encoding="utf-8")


if __name__ == "__main__":
    if "--sweep-noise" in sys.argv:
        sys.argv.remove("--sweep-noise")
        _sweep_noise()
    if "--sweep" in sys.argv:
        sys.argv.remove("--sweep")
        _run_sweeps()
    sys.exit(cli(build, HERE))
