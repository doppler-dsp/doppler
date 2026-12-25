"""ber_meter -- certification evidence.

Run directly to regenerate ``results.md``:

    uv run python src/doppler/ber/tests/validation/ber_meter/validate.py

``--check`` re-renders in memory and diffs against the committed bytes. Every
limit is asserted by ``src/doppler/ber/tests/test_validation_limits.py``.

Every stream here is ideal: symbols at one a sample with white noise at a
known Es/N0 and nothing else, so what `BerMeter` should say of it is known.
"""

from __future__ import annotations

import sys
from pathlib import Path

import numpy as np

from doppler.ber import (
    BerMeter,
    ber_confidence,
    ber_evm_ideal_db,
    ber_theory_ser,
)
from doppler.tests._validation_common import Report, cli, wilson

HERE = Path(__file__).resolve().parent
R = Report()

NAMES = {2: "BPSK", 4: "QPSK", 8: "8PSK"}
#: Whole-search false-alarm rate, high enough to count.
PFA = 1e-2
#: How many streams each rate is counted over.
UNRELATED = 1500
STREAMS = 100
#: Streams a row for the verdicts, which are far from their limits.
RESUMED = 50
VERDICTS = 40
#: An error rate near 1e-3 and one near 1e-2 for each constellation, and
#: 415.1's 4 dB.
LOSS_POINTS = ((2, 4.0), (2, 6.8), (4, 7.3), (4, 10.3), (8, 12.5), (8, 15.6))
#: Stop counts and true rates the interval is checked at.
STOPS = (1, 3, 10, 200)
RATES = (1e-3, 1e-2, 0.3)
#: Received lengths, in symbols; 457 is the least the defaults take.
LENGTHS = (457, 600, 1000, 4000)
VERDICT_POINTS = (
    (2, 0.0),
    (2, 4.0),
    (4, 4.0),
    (4, 7.0),
    (4, 10.0),
    (8, 9.0),
    (8, 12.0),
    (8, 15.0),
)
#: Where the noise is as wide as the sectors, and a spin cannot be seen.
BLIND = {(2, 0.0), (4, 4.0), (4, 7.0), (8, 9.0), (8, 12.0)}


def stream(rng, m, esn0_db, truth, spin=0.0):
    """`truth` as ideal m-PSK at `esn0_db`, turning `spin` rad a symbol."""
    ang = 2.0 * np.pi * truth / m + (np.pi / m if m > 2 else 0.0)
    w = rng.normal(size=(2, truth.size)) * 10 ** (-esn0_db / 20) / 2**0.5
    return (
        np.exp(1j * (ang + spin * np.arange(truth.size))) + w[0] + 1j * w[1]
    ).astype(np.complex64)


def symbols(rng, m, n):
    return rng.integers(0, m, size=n).astype(np.uint8)


def false_alignments():
    """Of streams that never carried the truth, the share measured anyway."""
    rng = np.random.default_rng(41101)
    rows = []
    for m in NAMES:
        met = BerMeter(m=m)
        for _ in range(UNRELATED):
            met.set_truth(symbols(rng, m, 700))
            rep = met.measure(
                stream(rng, m, 10.0, symbols(rng, m, 700)),
                n_marker=128,
                lag_span=50,
                pfa=PFA,
            )
        assert rep.measured + rep.refused == UNRELATED
        lo, hi = wilson(rep.measured, UNRELATED, 0.999)
        rows.append((m, rep.measured, lo, hi))
    return rows


def ideal_loss():
    """The loss reported for a stream that has none."""
    rng = np.random.default_rng(41102)
    rows = []
    for m, es in LOSS_POINTS:
        met = BerMeter(m=m, target_errors=400, conf=0.999)
        while not met.enough:
            truth = symbols(rng, m, 50000)
            met.set_truth(truth)
            rep = met.measure(stream(rng, m, es, truth), esn0_db=es)
        rows.append(
            (
                m,
                es,
                rep,
                met.verdict,
                float(ber_theory_ser(m, 10 ** (es / 10))),
            )
        )
    return rows


def interval_coverage():
    """How often the 99 % interval holds the true rate, stopping at r."""
    rng = np.random.default_rng(41103)
    met = BerMeter(m=2, conf=0.99)
    rows, top = [], 0.0
    for p in RATES:
        for r in STOPS:
            n = r + rng.negative_binomial(r, p, size=4000)
            iv = [met.interval(r, int(k)) for k in n]
            hit = sum(i.lo <= p <= i.hi for i in iv)
            top = max(top, *(i.hi for i in iv))
            lo, hi = wilson(hit, n.size, 0.999)
            rows.append((p, r, hit / n.size, lo, hi))
    return rows, top


def refusals():
    """How often a good burst is refused, by its length and Es/N0."""
    rng = np.random.default_rng(41104)
    rows = []
    for m, es in ((2, -2.0), (2, 0.0), (4, 4.0), (8, 9.0)):
        cells = []
        for n in LENGTHS:
            met = BerMeter(m=m)
            for _ in range(STREAMS):
                truth = symbols(rng, m, n)
                met.set_truth(truth)
                rep = met.measure(stream(rng, m, es, truth))
            cells.append(rep.refused)
        rows.append((m, es, cells))
    return rows


def verdicts():
    """Verdicts against an ideal stream, and against one that spins."""
    rng = np.random.default_rng(41105)
    rows = []
    for m, es in VERDICT_POINTS:
        for n in (600, 1000, 5500):
            wrong = seen = 0
            evm, snr = [], []
            for _ in range(VERDICTS):
                truth = symbols(rng, m, n)
                met = BerMeter(m=m, target_errors=1)
                met.set_truth(truth)
                rep = met.measure(stream(rng, m, es, truth), esn0_db=es)
                evm.append(rep.evm_db)
                snr.append(rep.snr_db)
                wrong += met.verdict not in ("ok", "few_errors", "refused")
                # A turn of the constellation every 1,500 symbols: slow enough
                # to align on, and over the scored part it is no carrier.
                met.reset()
                met.measure(stream(rng, m, es, truth, 2 * np.pi / 1500))
                seen += met.verdict not in ("ok", "few_errors")
            pull = np.nanmean(evm) - ber_evm_ideal_db(es)
            sd = np.nanstd(evm), np.nanstd(snr)
            rows.append((m, es, n - 456, wrong, seen, pull, *sd))
    return rows


def tails():
    """Verdicts on a stream with noise after its last known symbol.

    The receiver that runs on when the signal has ended. Returns, for each
    order, how many reports are not the one the stream gives without its
    tail.
    """
    rng = np.random.default_rng(41108)
    out = []
    for m, es in ((2, 6.0), (4, 10.0), (8, 16.0)):
        for n in (1000, 3000):
            moved = 0
            for _ in range(VERDICTS):
                truth = symbols(rng, m, 5000)
                rx = stream(rng, m, es, truth)
                w = rng.normal(size=(2, n)) * 10 ** (-es / 20) / 2**0.5
                tail = (w[0] + 1j * w[1]).astype(np.complex64)
                said = []
                for y in (rx, np.concatenate([rx, tail])):
                    met = BerMeter(m=m, target_errors=1)
                    met.set_truth(truth)
                    said.append((repr(met.measure(y, es)), met.verdict))
                moved += said[0] != said[1] or said[1][1] not in (
                    "ok",
                    "few_errors",
                )
            out.append((m, es, n, moved))
    return out


def tail_table(d: dict) -> None:
    R.md("### 2.8 Noise after the last known symbol changes nothing")
    R.md()
    d["tails"] = tails()
    R.table(
        ["", "Es/N0", "tail", "reports that changed"],
        [
            [NAMES[m], f"{es:.0f} dB", f"{n} symbols", f"{k} of {VERDICTS}"]
            for m, es, n, k in d["tails"]
        ],
    )
    R.md(
        "A stream of 5,000 known symbols, measured alone and with only noise "
        "after it, as from a receiver that runs on when the signal has ended."
    )
    R.md()


def resumed():
    """Meters saved after one burst and restored into a new one.

    Both score a second burst on the alignment of the first, then measure a
    third. Returns, for each order, how many of the streams ended in the same
    report, how many did in a new meter that was NOT restored, and how many
    symbols restored meters scored with no truth or with one symbol changed.
    """
    rng = np.random.default_rng(41107)
    out = []
    for m, es in ((2, 4.0), (4, 10.0), (8, 16.0)):
        same = bare = wrong = 0
        for _ in range(RESUMED):
            truth = symbols(rng, m, 2000)
            rx = [stream(rng, m, es, truth) for _ in range(3)]
            whole, fresh, other = (BerMeter(m=m) for _ in range(3))
            for meter in (whole, fresh, other):
                meter.set_truth(truth)
            whole.measure(rx[0], es)
            blob = whole.get_state()
            fresh.set_state(blob)
            changed = truth.copy()
            changed[-1] = (changed[-1] + 1) % m
            for t in (None, changed):
                lost = BerMeter(m=m)
                lost.set_state(blob)
                had = lost.symbols
                if t is not None:
                    lost.set_truth(t)
                lost.score(rx[1])
                wrong += lost.symbols - had
                wrong += lost.align_refusal != "wrong_truth"
            said = []
            for meter in (whole, fresh, other):
                if meter.align_ok:
                    meter.score(rx[1])
                said.append(repr(meter.measure(rx[2], es)))
            same += said[1] == said[0]
            bare += said[2] == said[0]
        out.append((m, same, bare, wrong))
    return out


def resume_table(d: dict) -> None:
    R.md("### 2.7 A restored meter goes on where the saved one was")
    R.md()
    R.table(
        [
            "",
            "streams",
            "same report",
            "same without the restore",
            "scored against the wrong truth",
        ],
        [
            [NAMES[m], f"{RESUMED}", f"{same}", f"{bare}", f"{wrong}"]
            for m, same, bare, wrong in d["resumed"]
        ],
    )
    R.md(
        "Saved after one burst, given its truth again, then a second burst "
        "scored on the restored alignment and a third measured. The last "
        "column is two more meters a stream, one with no truth and one with "
        "its last symbol changed: symbols scored, plus one for each that did "
        "not say `wrong_truth`."
    )
    R.md()


def characterise() -> dict:
    d = {
        "false": false_alignments(),
        "loss": ideal_loss(),
        "refused": refusals(),
        "verdicts": verdicts(),
        "resumed": resumed(),
    }
    d["cover"], d["top"] = interval_coverage()
    R.md("## 2. Characterisation")
    R.md()
    R.md("### 2.1 Unrelated symbols are refused, at the rate asked for")
    R.md()
    R.table(
        ["", "measured", "of", "rate, 99.9 %", "asked for"],
        [
            [
                NAMES[m],
                f"{k}",
                f"{UNRELATED}",
                f"{lo:.4f} to {hi:.4f}",
                f"{PFA:g}",
            ]
            for m, k, lo, hi in d["false"]
        ],
    )
    R.md(
        "The default is 1e-6, which cannot be counted, so 1e-2 is asked for "
        "here. The marker is 128 symbols over 50 lags either side."
    )
    R.md()
    R.md("### 2.2 The loss of a stream that has none")
    R.md()
    R.table(
        ["", "Es/N0", "errors", "rate", "theory", "loss, 99.9 %", "verdict"],
        [
            [
                NAMES[m],
                f"{es:.1f} dB",
                f"{r.errors}",
                f"{r.ser:.2e}",
                f"{th:.2e}",
                f"{r.loss_db:+.2f} dB ({r.loss_lo:+.2f} to {r.loss_hi:+.2f})",
                v,
            ]
            for m, es, r, v, th in d["loss"]
        ],
    )
    R.md("### 2.3 The interval holds the rate as often as it says")
    R.md()
    R.table(
        ["true rate", "stopped at", "held by the 99 % interval", "99.9 %"],
        [
            [f"{p:g}", f"{r}", f"{c:.4f}", f"{lo:.4f} to {hi:.4f}"]
            for p, r, c, lo, hi in d["cover"]
        ],
    )
    R.md(
        f"The highest upper limit in all of them is {d['top']:.3f}. At a rate "
        "of 0.3 the interval is wider than it needs to be, because it treats "
        "errors as rare."
    )
    R.md()
    R.md("### 2.4 How often a good burst is refused")
    R.md()
    R.table(
        ["", "Es/N0", *(f"{n} symbols" for n in LENGTHS)],
        [
            [
                NAMES[m],
                f"{es:.0f} dB",
                *(f"{100 * k / STREAMS:.1f} %" for k in c),
            ]
            for m, es, c in d["refused"]
        ],
    )
    R.md(
        f"Refused of {STREAMS} ideal bursts each, with every argument left "
        "out. Only what follows symbol 456 is scored."
    )
    R.md()
    R.md("### 2.5 What the cross-checks cost, and what they catch")
    R.md()
    R.table(
        [
            "",
            "Es/N0",
            "scored",
            "ideal, called wrong",
            "spinning, caught",
            "EVM less the ideal's",
            "spread of the EVM",
            "spread of the blind Es/N0",
        ],
        [
            [
                NAMES[m],
                f"{es:.0f} dB",
                f"{n}",
                f"{100 * w / VERDICTS:.1f} %",
                f"{100 * s / VERDICTS:.1f} %",
                f"{pull:+.2f} dB",
                f"{sd_evm:.2f} dB",
                f"{sd_snr:.2f} dB"
                if np.isfinite(sd_snr)
                else "not always read",
            ]
            for m, es, n, w, s, pull, sd_evm, sd_snr in d["verdicts"]
        ],
    )
    R.md(
        f"{VERDICTS} streams a row. The ideal ones are given their Es/N0. The "
        "spinning ones turn once every 1,500 symbols and are given none. "
        "`few_errors` is not counted as wrong. The limits are 2 dB on the "
        "EVM, either way, and 3 dB on the blind Es/N0. They are for 544 "
        "scored symbols or more, and the last three columns are where "
        "they come from."
    )
    R.md()
    sensitivity(d)
    resume_table(d)
    tail_table(d)
    return d


def sensitivity(d: dict) -> None:
    """How far under theory a rate is before it is called impossible.

    The upper limit for one error more than was counted, at 1e-6: the check
    itself is C, and test_ber_meter_core.c holds it to these edges.
    """
    R.md("### 2.6 How far under the theory a rate has to be")
    R.md()
    d["under"] = [
        (r, 1 - r / (1e6 * ber_confidence(r + 1, 10**6, 1 - 2e-6).hi))
        for r in (10, 100, 1000)
    ]
    R.table(
        ["errors counted", "called `beats_theory` from"],
        [[f"{r}", f"{100 * u:.0f} % under"] for r, u in d["under"]],
    )
    R.md(
        "On independent errors this is wrong once in a million reports. For "
        "errors in pairs the count varies more, and it is wrong up to once in "
        "about 1,000."
    )
    R.md()


def review() -> None:
    R.md("## 3. Review")
    R.md()
    R.find(
        "limits_were_against_minus_esn0",
        "FIXED",
        "The test helper this came from held the EVM against -Es/N0. An ideal "
        "BPSK stream at 4 dB reads 1.2 dB better than that, so every long one "
        "was called impossible, and an ideal QPSK stream at 7 dB was called "
        "scattered. The reference is now `ber_evm_ideal_db()` (§2.5).",
    )
    R.find(
        "an_interval_is_not_a_check",
        "FIXED",
        "The same helper called a rate impossible when the report's own 99 % "
        "interval lay under the theory. For a stream with no fault that is 1 "
        "report in 200, and up to 3 in 200 on short bursts. The check now has "
        "its own rate, 1 in a million (§2.6).",
    )
    R.find(
        "spin_is_not_seen_at_low_esn0",
        "BY DESIGN",
        "**`ok` does not prove a steady constellation where the noise is as "
        "wide as a sector**: a spinning one is missed at BPSK up to 0 dB, "
        "QPSK up to 7 dB and 8PSK up to 12 dB (§2.5). Its error rate is near "
        "chance there, which is what to look at.",
    )
    R.find(
        "pull_in_is_scored",
        "BY DESIGN",
        "Nothing here sees a receiver that is still settling. `start` leaves "
        "it out, and the header says what to pass.",
    )


def limits(d) -> None:
    R.md("## 4. Limits")
    R.md()
    R.md("Claims a caller may rely on, asserted by this run.")
    R.md()
    for m, k, lo, _ in d["false"]:
        R.limit(
            k > 0 and lo <= PFA,
            f"{NAMES[m]}: unrelated symbols are measured no more often than "
            "the false-alarm rate asked for",
        )
    for m, es, r, v, _th in d["loss"]:
        R.limit(
            r.loss_lo < 0.0 < r.loss_hi and r.loss_hi - r.loss_lo < 1.0,
            f"{NAMES[m]} at {es} dB: an ideal stream loses 0 dB, within an "
            "interval under 1 dB wide",
        )
        R.limit(
            r.ok == 1 and v == "ok",
            f"{NAMES[m]} at {es} dB: and its verdict is ok",
        )
    for p, r, _, _, hi in d["cover"]:
        R.limit(
            hi >= 0.99,
            f"rate {p:g}, stopped at {r}: the 99 % interval holds it",
        )
    R.limit(d["top"] <= 1.0, "no upper limit is above 1")
    for m, es, c in d["refused"]:
        if es >= 0.0:
            R.limit(
                c[-1] == 0 and c[-2] == 0,
                f"{NAMES[m]} at {es:.0f} dB: no good burst of 1,000 symbols "
                "or more is refused",
            )
    for (r, u), said in zip(d["under"], (0.71, 0.36, 0.14)):
        R.limit(
            abs(u - said) < 0.005,
            f"{r} errors: impossible from {100 * said:.0f} % under the theory",
        )
    for m, same, bare, wrong in d["resumed"]:
        R.limit(
            wrong == 0,
            f"{NAMES[m]}: nothing is scored with no truth, or another than "
            "the alignment came from",
        )
        R.limit(
            same == RESUMED and bare == 0,
            f"{NAMES[m]}: a restored meter reports what the saved one does",
        )
    for m, es, n, k in d["tails"]:
        R.limit(
            k == 0,
            f"{NAMES[m]} at {es:.0f} dB: {n} symbols of noise after the last "
            "known one leave the report as it was",
        )
    for m, es, n, w, s, pull, sd_evm, sd_snr in d["verdicts"]:
        if n < 500:
            continue
        at = f"{NAMES[m]} at {es:.0f} dB, {n} symbols"
        if es > 0.0:
            R.limit(w == 0, f"{at}: no ideal stream is called wrong")
            R.limit(
                abs(pull) + 4 * sd_evm < 2.0 and 4 * sd_snr < 3.0,
                f"{at}: both limits are four spreads or more away",
            )
        if n > 5000 and (m, es) not in BLIND:
            R.limit(s == VERDICTS, f"{at}: every spinning stream is caught")


def build(write: bool = True) -> Report:
    R.md("# BerMeter — certification evidence")
    R.md()
    R.md("## 1. The object")
    R.md()
    R.md(
        "An error rate with its interval, its loss against theory and a "
        "verdict on whether to believe it. Design and API, not restated here:"
    )
    R.md()
    R.md(
        "- `native/inc/doppler/ber_meter/ber_meter_core.h` and "
        "`native/inc/doppler/ber/ber_core.h` — every claim below\n"
        "- `native/tests/ber_meter/test_ber_meter_core.c`, "
        "`native/tests/ber/test_ber_core.c` and `native/tests/test_dp_ber.c` "
        "— the C tests\n"
        "- [The error-rate tools]"
        "(../../../../../../docs/design/error-rate-tools.md) — why it has "
        "these parts\n"
        "- [Measuring an Error Rate]"
        "(../../../../../../docs/guide/error-rates.md) — how to use it"
    )
    R.md()
    R.table(
        ["#", "claim in the header", "held by"],
        [
            ["C1", "symbols that do not match are refused, at `pfa`", "§2.1"],
            ["C2", "the loss of an ideal stream is 0 dB", "§2.2"],
            ["C3", "`ser_lo` to `ser_hi` holds the rate at `conf`", "§2.3"],
            ["C4", "no limit is above 1", "§2.3"],
            ["C5", "the score starts at symbol 456, or `too_short`", "C test"],
            ["C6", "an ideal stream is not called wrong", "§2.2, §2.5"],
            ["C7", "each verdict is given for its own fault", "C test"],
            ["C8", "a refused burst stays in the report", "C test"],
            ["C9", "a refusal names the check that refused", "C test"],
            ["C10", "`marker_place()` finds what can align", "C test"],
            ["C11", "a blob restores the whole report", "C test"],
            ["C12", "how far under theory is impossible", "§2.6, C test"],
            ["C13", "only known symbols are in a reading", "§2.8, C test"],
            ["C14", "contents that cannot be are refused", "C test"],
        ],
    )
    d = characterise()
    review()
    limits(d)
    R.executive(
        "ber_meter",
        source="Generated by `validate.py` in this folder, on ideal streams.",
        takeaways=[
            "**An ideal stream reads as one**: 0 dB lost, and a verdict of "
            "`ok`, at 4 dB and up (§2.2).",
            "**Symbols that are not the truth are refused** at the "
            "false-alarm rate asked for (§2.1).",
            "**Good bursts of 1,000 symbols are not refused** at 0 dB and up; "
            "shorter ones sometimes are (§2.4).",
            "**A constellation that spins is caught**, given enough symbols "
            f"and Es/N0 (§2.5, {R.ref('spin_is_not_seen_at_low_esn0')}).",
        ],
    )
    R.summary("")
    if write:
        R.emit(HERE / "results.md")
    return R


if __name__ == "__main__":
    sys.exit(cli(build, HERE))
