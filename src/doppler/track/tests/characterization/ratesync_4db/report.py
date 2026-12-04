"""The report of one saved 4 dB sweep: `report.md` and its figures.

It reads a folder `characterize.py` made and nothing about any run that
isn't in it. `check_sweep()` has to hold the folder first; a folder whose
records disagree is not rendered. The timing verdict is the harness's, from
`verdict.csv`. No figure here has a limit of its own.

Run it from a built checkout, with the interpreter named: left to itself,
`uv` can pick one that has no wheel for a dependency.

    export UV_PYTHON=3.14
    make build && make pyext
    make report-ratesync-4db SWEEP=<folder>

It writes into a new `report/` inside the folder, and refuses one that
exists.
"""

from __future__ import annotations

import json
import sys
from pathlib import Path

from doppler.ber import BerMeter, ber_esn0_db_for_ser
from doppler.examples._extra import require
from doppler.track.tests.characterization.ratesync_4db.characterize import (
    DETECTORS,
    check_sweep,
    read_csv,
)

#: The two-sided confidence of the loss's interval. The timing limit and
#: bound are not here: they are read from `verdict.csv`.
CONF = 0.95

#: What every reader has to know before a number.
LABELS = """\
**Read these first.**

- Every verdict against 0.0159 symbol is **against the provisional timing
    reference**.
- Every 4 dB result is for **random data only, and unchanging symbols are an
    open limit**.
- Timing is scored **after the planned settling time; not proven settled**.
- "No slips" says the symbols' recorded places step by one from the first
    valid output. It can't see what the record doesn't hold: a first valid
    place more than half a symbol out starts the count on the wrong symbol
    (the end of each run is checked against its data for that), and a place is
    only as good as the readout.
- The derivative ("ML") detector is **not certified**, and nothing here says
    it is at 4 dB. **No claim is made about its loop bandwidth**
    ([#3525](https://github.com/doppler-dsp/doppler/issues/3525)): it is
    compared with Gardner only at the same `bn` setting.
"""

THRESHOLD = """\
## The start threshold

Each run starts from the built-in estimator: 128-symbol attempts until an
estimate's quality is 0.100306 or more. Its model-only false-start rate is
1.0116 alpha_d by importance sampling (seed 0x15A10003, 95% CI 1.0043 to
1.0189); the [#3371](https://github.com/doppler-dsp/doppler/issues/3371)
noise test has not run. It holds only under these three conditions:

1. 8 samples a symbol, the rectangle pulse and 128 symbols. Any other needs
    its own threshold.
2. The noise at RateSync's input is white circular complex Gaussian. Here it
    is added after the front end's average and decimation.
3. alpha_d is a false-start probability per 128-symbol block, not per run.
"""

FINDING = """\
## Finding: the jitter limit alone can't see a loop that is too slow

In development, with the derivative detector's scale halved (a sabotage, not
a configuration), the loop gain halved and the jitter fell: the short check's
rms went from 0.01581 to 0.01306 symbol and its verdict from UNDECIDED to
PASS. Doubled, it rose to 0.02146 and failed. A limit on jitter rewards a
narrower loop, and the delivered bandwidth isn't measured
([#3525](https://github.com/doppler-dsp/doppler/issues/3525)). The halved
scale is caught by `test_derivative_scale_is_the_tables` and
`test_derivative_settles_reduced`, not by these runs. A jitter limit needs a
bandwidth or settling partner.
"""

WHERE = """\
## What runs where

The C harness (`native/validation/timing_loop_noise.c`) judges every run.
`ctest` runs its short check and the four C tests of its parts on every pull
request. Under ThreadSanitizer only the four C tests run: the short check is
labelled `sweep`, which sanitizer runs skip. RateSync's start from the
estimator runs under ThreadSanitizer in
`test_derivative_started_by_the_estimator` and `test_lifecycle`. The 300
signals run only on purpose, `make validate-ratesync-4db-sweep`; this report
is made from their saved folder.
"""


#: What was seen in the counted sweep's figure. It is about that one result,
#: so only a report of the sweep made on this commit says it.
COUNTED = "0217a3b6c8414d25b7e1abc3e57b9753d5101f1d"
OBSERVED = """\
## Observation

Seen in the figure, not claimed: the derivative's per-signal rms spreads
widest near 0 ppm (about 0.013 to 0.021) and narrows toward +-1 ppm;
Gardner's doesn't. Cause not established
([#3530](https://github.com/doppler-dsp/doppler/issues/3530)).
"""


def loss(rows: list[dict[str, str]]) -> dict[str, float]:
    """Return a detector's decision-error loss over its runs.

    The errors and symbols are summed over the runs, as the error instrument
    counted them. The loss is the delivered Es/N0 at the scored symbols
    (their mean over the runs) less the Es/N0 an ideal coherent BPSK receiver
    would need for that error rate; its interval is the error count's.

    Parameters
    ----------
    rows : list of dict
        One detector's rows of `runs.csv`.

    Returns
    -------
    dict
        ``errors``, ``symbols``, ``rate``, ``esn0_db``, ``loss_db``,
        ``low_db`` and ``high_db``; NaN where no Es/N0 gives the rate.

    Examples
    --------
    >>> row = {"ber_errors": "2500", "ber_symbols": "100000"}
    >>> got = loss([{**row, "esn0_scored_db": "4.0"}])
    >>> got["rate"], round(got["loss_db"], 2)
    (0.025, 1.17)
    """
    errors = sum(int(r["ber_errors"]) for r in rows)
    symbols = sum(int(r["ber_symbols"]) for r in rows)
    esn0 = sum(float(r["esn0_scored_db"]) for r in rows) / len(rows)
    meter = BerMeter(m=2, conf=CONF)
    iv = meter.interval(errors, symbols)
    rate = errors / symbols
    return {
        "errors": errors,
        "symbols": symbols,
        "rate": rate,
        "esn0_db": esn0,
        "loss_db": esn0 - ber_esn0_db_for_ser(2, rate),
        # a higher error rate is a larger loss
        "low_db": esn0 - ber_esn0_db_for_ser(2, iv.lo),
        "high_db": esn0 - ber_esn0_db_for_ser(2, iv.hi),
    }


def _quartiles(values: list[float]) -> str:
    v = sorted(values)
    mid = (v[(len(v) - 1) // 2] + v[len(v) // 2]) / 2
    return f"{v[0]:.5f} | {mid:.5f} | {v[-1]:.5f}"


def pooled_rms(rows: list[dict[str, str]]) -> float:
    """Return the rms over signals, as the verdict takes it.

    Examples
    --------
    >>> round(pooled_rms([{"rms": "0.01"}, {"rms": "0.02"}]), 5)
    0.01581
    """
    return (sum(float(r["rms"]) ** 2 for r in rows) / len(rows)) ** 0.5


def result(v: dict[str, str], by: dict[str, list[dict[str, str]]]) -> str:
    """Return the result in words, from the saved rows and verdict alone.

    Parameters
    ----------
    v : dict
        `verdict.csv`'s row.
    by : dict
        Each detector's rows of `runs.csv`.

    Returns
    -------
    str
        The report's first section.
    """
    rms, lo, hi, b, limit = (
        float(v[k]) for k in ("rms", "lo95", "hi95", "b", "limit")
    )
    verdict_ = v["verdict"]
    claim = "is met" if verdict_ == "PASS" else "is not met"
    where = ""
    if lo > limit:
        where = f" **Both bounds are above {limit:g}.**"
        if verdict_ == "UNDECIDED":
            where += (
                f" The verdict is UNDECIDED rather than FAIL only because "
                f"of B: the lower bound less B is {lo - b:.5f}."
            )
    out = [
        "## Result",
        "",
        f"**The {limit:g} symbol claim {claim}** at Es/N0 4 dB. Derivative "
        f"detector: rms {rms:.5f} symbol over {v['n']} signals, one-sided "
        f"95% bounds {lo:.5f} to {hi:.5f}; verdict **{verdict_}**, against "
        f"the provisional timing reference, B {b:g}.{where}",
        "",
        f"Gardner on the same signals at the same `bn`: rms "
        f"{pooled_rms(by['gardner']):.5f} symbol (no verdict).",
        "",
        "| detector | rms, symbols | decision-error loss, dB (95%) | held | "
        "slips | outputs out of tracking | latest valid, inputs (limit) |",
        "| --- | --- | --- | --- | --- | --- | --- |",
    ]
    for d, r in by.items():
        g = loss(r)
        late = max(r, key=lambda x: int(x["valid_in"]))
        out += [
            f"| {d} | {pooled_rms(r):.5f} | {g['loss_db']:.4f} "
            f"({g['low_db']:.4f} to {g['high_db']:.4f}) | "
            f"{sum(x['held'] == '1' for x in r)} of {len(r)} | "
            f"{sum(int(x['slips']) for x in r)} | "
            f"{sum(int(x['lost']) for x in r)} | "
            f"{late['valid_in']} ({late['within']}) |"
        ]
    out += [
        "",
        "Random data only; unchanging symbols are an open limit. Timing is "
        "scored after the planned settling time, not proven settled. A "
        "count of no slips can't see what the record doesn't hold (below). "
        "The loss has no limit.",
        "",
    ]
    return "\n".join(out)


def text(folder: Path) -> str:
    """Return `report.md`'s text for a folder `check_sweep()` holds."""
    build = json.loads((folder / "build.json").read_text(encoding="utf-8"))
    rows = read_csv(folder / "runs.csv")
    status = read_csv(folder / "status.csv")
    v = read_csv(folder / "verdict.csv")[0]
    main = build["test"] == "main"
    by = {d: [r for r in rows if r["detector"] == d] for d in DETECTORS}
    out = ["# RateSync's timing at Es/N0 4 dB", ""]
    if not main:
        out += [
            "**A DEVELOPMENT folder, not the result:** short signals with "
            "their own seeds, made to hold this report's code.",
            "",
        ]
    out += [result(v, by)]
    out += [
        "_The Result section was added after the counted result was seen. It "
        "only restates `runs.csv` and `verdict.csv`; the tables, labels and "
        "figure below are made as they were at the sweep's commit._",
        "",
    ]
    out += [LABELS]
    out += [
        f"{build['signals']} signals of {build['nsym']} symbols, each run "
        f"once a detector, on commit `{build['commit'][:12]}` "
        f"({build['machine']}, {build['compiler']}). Averaged rectangle, 8 "
        "samples a symbol, `m` 8, `bn` 0.005, clock error uniform within "
        "+-1 ppm, started by the estimator.",
        "",
        "## Failed runs",
        "",
    ]
    failed = [s for s in status if s["failure"]]
    if failed:
        out += ["| run | exit status | why |", "| --- | --- | --- |"]
        out += [
            f"| {s['id']} | {s['exit_status']} | {s['failure']} |"
            for s in failed
        ]
    else:
        out += [f"None of the {len(status)} runs failed."]
    out += [
        "",
        "## Timing verdict (derivative)",
        "",
        f"**{v['verdict']}**, against the provisional timing reference: rms "
        f"{float(v['rms']):.5f} symbol over {v['n']} signals, offset "
        f"included, one-sided 95% bounds {float(v['lo95']):.5f} to "
        f"{float(v['hi95']):.5f}; B {float(v['b']):g}, limit "
        f"{float(v['limit']):g}. PASS is upper + B <= limit, FAIL is lower "
        f"- B > limit. Symbols whose readout isn't held: {v['unknown']}.",
        "",
        "## Timing error per signal, symbols rms",
        "",
        "Gardner has no verdict; it is on the same signals at the same `bn`.",
        "",
        "| detector | least | median | most | signals over the limit |",
        "| --- | --- | --- | --- | --- |",
    ]
    for d, r in by.items():
        rms = [float(x["rms"]) for x in r]
        over = sum(x > float(v["limit"]) for x in rms)
        out += [f"| {d} | {_quartiles(rms)} | {over} of {len(rms)} |"]
    out += [
        "",
        "![per-signal rms](rms.png)",
        "",
        "## Start, slips and lock",
        "",
        "| detector | held | slips | outputs out of tracking | symbols "
        "missing | latest valid, inputs (limit) | level at 4 dB |",
        "| --- | --- | --- | --- | --- | --- | --- |",
    ]
    for d, r in by.items():
        late = max(r, key=lambda x: int(x["valid_in"]))
        out += [
            f"| {d} | {sum(x['held'] == '1' for x in r)} of {len(r)} | "
            f"{sum(int(x['slips']) for x in r)} | "
            f"{sum(int(x['lost']) for x in r)} | "
            f"{sum(int(x['missing']) for x in r)} | "
            f"{late['valid_in']} ({late['within']}) | "
            f"{sum(x['at_4db'] == '1' for x in r)} of {len(r)} |"
        ]
    out += [
        "",
        "(What a count of no slips can't see is said at the top.)",
        "",
        "## Decision-error loss",
        "",
        "No limit. Errors are counted by the error instrument "
        "(`dp_ber_measure()`), which aligns by correlation. The loss is the "
        "Es/N0 delivered at the scored symbols, as the level check measured "
        "it, less the Es/N0 an ideal coherent BPSK receiver needs for the "
        f"same error rate; the interval is the error count's, {CONF:.0%} "
        "two-sided, and takes the errors as independent.",
        "",
        "| detector | errors / symbols | error rate | delivered Es/N0, dB | "
        "loss, dB | interval, dB |",
        "| --- | --- | --- | --- | --- | --- |",
    ]
    for d, r in by.items():
        g = loss(r)
        out += [
            f"| {d} | {g['errors']} / {g['symbols']} | {g['rate']:.5f} | "
            f"{g['esn0_db']:.4f} | {g['loss_db']:.4f} | "
            f"{g['low_db']:.4f} to {g['high_db']:.4f} |"
        ]
    if main and build["commit"] == COUNTED:
        out += ["", OBSERVED.rstrip()]
    out += ["", THRESHOLD, FINDING, WHERE]
    return "\n".join(out)


def figures(folder: Path, out: Path) -> None:
    """Draw `rms.png`: each detector's per-signal rms, against clock error."""
    require("matplotlib")
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    rows = read_csv(folder / "runs.csv")
    limit = float(read_csv(folder / "verdict.csv")[0]["limit"])
    fig, (left, right) = plt.subplots(1, 2, figsize=(11, 4.2))
    top = max(max(float(r["rms"]) for r in rows), limit) * 1.1
    for d in DETECTORS:
        r = [x for x in rows if x["detector"] == d]
        rms = [float(x["rms"]) for x in r]
        left.hist(rms, bins=30, range=(0.0, top), alpha=0.6, label=d)
        right.plot([float(x["ppm"]) for x in r], rms, ".", ms=4, label=d)
    left.axvline(limit, color="k", lw=0.8)
    left.set_xlabel("timing error, symbols rms")
    left.set_ylabel("signals")
    right.axhline(limit, color="k", lw=0.8)
    right.set_xlabel("clock error, ppm")
    right.set_ylabel("timing error, symbols rms")
    right.set_ylim(0.0, top)
    left.legend()
    fig.suptitle(
        "per signal; black: the limit on the rms over all signals "
        "(provisional timing reference)"
    )
    fig.tight_layout()
    fig.savefig(out / "rms.png", dpi=110)


def report(folder: Path) -> int:
    """Check a folder and write its report; 2 when it can't be made."""
    bad = check_sweep(folder)
    if bad:
        print(f"{folder}: the saved records don't agree, no report")
        for b in bad:
            print(f"  {b}")
        return 2
    out = folder / "report"
    try:
        out.mkdir()
    except FileExistsError:
        print(f"{out} exists: a report is never written over")
        return 2
    figures(folder, out)
    (out / "report.md").write_text(text(folder), encoding="utf-8")
    print(out / "report.md")
    return 0


if __name__ == "__main__":
    if len(sys.argv) != 2:
        print("usage: report.py <sweep folder>")
        sys.exit(2)
    sys.exit(report(Path(sys.argv[1]).resolve()))
