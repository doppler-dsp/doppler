"""syncword -- certification evidence.

Run directly to regenerate ``results.md``:

    uv run python src/doppler/detection/tests/validation/syncword/validate.py

``--check`` re-renders in memory and diffs against the committed bytes. Every
limit is asserted by ``src/doppler/detection/tests/test_validation_limits.py``.

C counts and Python renders: ``native/validation/syncword_verify.c`` runs the
searches, which Python is too slow for. No raw rows are committed: the same
command prints them again (``--check --emit``).
"""

from __future__ import annotations

import sys
from pathlib import Path

from doppler.tests._repo import build_dir, exe, repo_root
from doppler.tests._validation_common import Report, cli, harness_blocks

HERE = Path(__file__).resolve().parent
ROOT = repo_root(__file__)
HARNESS = exe(
    build_dir(__file__) / "native/validation/validate_syncword_verify"
)
MARKERS = [
    "166 random bits",
    "128 alternating, 16-bit word",
    "the same, 22 known header bits",
]

R = Report()


def characterise(d) -> None:
    R.md("## 2. Characterisation")
    R.md()
    R.md(
        "Each count is printed by `validate_syncword_verify --check --emit`, "
        "with its seeds in the source. Intervals are 99.9 %."
    )
    R.md()
    R.md("### 2.1 One place of random bits")
    R.md()
    R.table(
        ["marker bits", "errors allowed", "accepted", "interval", "`pfa()`"],
        [
            [
                f"{r['bits']:.0f}",
                f"{r['max_errors']:.0f}",
                f"{r['hits'] / r['trials']:.3e}",
                f"{r['lo']:.3e} to {r['hi']:.3e}",
                f"{r['said']:.3e}",
            ]
            for r in d["pfa"]
        ],
    )
    R.md("### 2.2 A whole search of random bits")
    R.md()
    R.table(
        [
            "marker bits",
            "places",
            "errors allowed",
            "found",
            "interval",
            "asked",
            "found, looser",
        ],
        [
            [
                f"{r['bits']:.0f}",
                f"{r['places']:.0f}",
                f"{r['max_errors']:.0f}",
                f"{r['found'] / r['trials']:.3f}",
                f"{r['lo']:.3f} to {r['hi']:.3f}",
                f"{r['budget']:g}",
                f"{r['loose_found'] / r['trials']:.3f} at "
                f"{r['loose_errors']:.0f}",
            ]
            for r in d["window"]
        ],
    )
    R.md(
        "The tolerance is a whole number of errors, and neighboring places "
        "share most of their bits, so a search comes in under what was asked. "
        "The same searches with a span of 128 found something as often, in "
        "every one."
    )
    R.md()
    R.md("### 2.3 Where a marker is found")
    R.md()
    R.md(
        "The marker follows 300 random bits and 275 zeros, half the time "
        "inverted, with independent bit errors. The tolerance is "
        "`max_errors_for()` at 1e-6 over the stream. The error rates are "
        "BPSK's at 10, 7 and 4 dB, and one far past use."
    )
    R.md()
    R.table(
        [
            "marker",
            "bit error rate",
            "trials",
            "missed",
            "wrong place, no span",
            "wrong place, span 128",
            "predicted",
        ],
        [
            [
                MARKERS[int(r["marker"])],
                f"{r['ber']:.2e}",
                f"{r['trials']:.0f}",
                f"{r['missed']:.0f}",
                f"{r['first_wrong']:.0f}",
                f"{r['span_wrong']:.0f}",
                f"{r['predicted']:.1e}",
            ]
            for r in d["place"]
        ],
    )
    often = _often(d)
    R.md(
        "The prediction sums, over every shift in both polarities, the chance "
        "that the shifted marker fits the received bits at least as well "
        "(`native/tests/dp_sync_test.h`). It is an upper bound. One row has "
        "enough wrong places to test it: "
        f"{often['span_wrong'] / often['trials']:.2e} counted "
        f"({often['lo']:.2e} to {often['hi']:.2e}), "
        f"{often['predicted']:.2e} predicted. Leaving out the inverted "
        f"polarity predicts {often['one_polarity']:.2e}, which is too low: "
        "an alternating run shifted by one bit is its own inverse."
    )
    R.md()


def _often(d) -> dict:
    """The one row whose wrong places are common enough to count."""
    (row,) = [r for r in d["place"] if r["one_polarity"] > 0]
    return {**row, "lo": row["span_lo"], "hi": row["span_hi"]}


def review() -> None:
    R.md("## 3. Review")
    R.md()
    R.find(
        "a_repeat_needs_a_span",
        "BY DESIGN",
        "**Without a span, a marker that repeats is always found early** "
        "(§2.3). The first acceptable place is all a live reader can act on "
        "at once, so it stays the default.",
    )
    R.find(
        "pfa_is_for_random_bits",
        "BY DESIGN",
        "`pfa()` and `max_errors_for()` price random bits. They say nothing "
        "of a marker's likeness to itself, which §2.3 counts and predicts.",
    )
    R.find(
        "errors_are_independent",
        "BY DESIGN",
        "The errors here are independent. A decoder's bursts, or a slip "
        "inside the marker, are not covered.",
    )


def limits(d) -> None:
    R.md("## 4. Limits")
    R.md()
    R.md("Claims a caller may rely on, asserted by this run.")
    R.md()
    for r in d["pfa"]:
        n = f"{r['bits']:.0f} bits"
        R.limit(
            r["lo"] <= r["said"] <= r["hi"],
            f"{n}: one random place is accepted as often as `pfa()` says",
        )
        R.limit(
            r["said"] / 2 < r["lo"],
            f"{n}: the rate for one polarity alone is seen to be too low",
        )
    for r in d["window"]:
        n = f"{r['bits']:.0f} bits over {r['places']:.0f} places"
        R.limit(
            r["found"] > 0 and r["lo"] < r["budget"],
            f"{n}: `max_errors_for()` keeps the false-frame rate asked for",
        )
        R.limit(
            r["loose_lo"] > r["budget"],
            f"{n}: a looser tolerance does not",
        )
        R.limit(
            r["span_found"] == r["found"],
            f"{n}: a span changes no search's answer",
        )
    for k, name in enumerate(MARKERS):
        rows = [r for r in d["place"] if r["marker"] == k]
        R.limit(
            all(r["missed"] == 0 and r["polarity_wrong"] == 0 for r in rows),
            f"{name}: found every time, in the polarity sent",
        )
        R.limit(
            all(r["span_lo"] <= r["predicted"] for r in rows)
            and all(r["span_wrong"] == 0 for r in rows if r["ber"] < 0.02),
            f"{name}: with a span, at its own place at every error rate in "
            "use, and never wrong more often than predicted",
        )
        early = [r["first_wrong"] / r["trials"] for r in rows]
        R.limit(
            set(early) == ({1.0} if k else {0.0}),
            f"{name}: without a span, "
            + ("always a repeat, too early" if k else "its own place too"),
        )
    often = _often(d)
    R.limit(
        often["one_polarity"] < often["lo"]
        and often["predicted"] <= often["hi"],
        "where wrong places are common enough to count, they are as common "
        "as predicted, and more than one polarity gives",
    )


def build(write: bool = True) -> Report:
    d = harness_blocks(HARNESS, "syncword", ROOT, ("--check", "--emit"))
    R.md("# syncword — certification evidence")
    R.md()
    R.md("## 1. The object")
    R.md()
    R.md(
        "`SyncFinder`: a known pattern found in a stream of bits, in either "
        "polarity, and the arithmetic for its tolerance. Not restated here:"
    )
    R.md()
    R.md(
        "- `native/inc/doppler/syncword/syncword_core.h` and "
        "`native/inc/doppler/dp_syncword.h` — every claim below\n"
        "- [`docs/design/api-taxonomy.md`]"
        "(../../../../../../docs/design/api-taxonomy.md) — where it belongs\n"
        "- `native/tests/syncword/test_syncword_core.c` — the C tests\n"
        "- `native/validation/syncword_verify.c` — the counts below"
    )
    R.md()
    R.table(
        ["#", "claim in the header", "held by"],
        [
            ["C1", "`pfa()` is one random place's false-hit rate", "§2.1"],
            ["C2", "`max_errors_for()` keeps the rate over a window", "§2.2"],
            ["C3", "...and is the largest tolerance that does", "C test §8"],
            ["C4", "a span never changes whether a marker is found", "§2.2"],
            ["C5", "with one, the place with the fewest errors", "§2.3"],
            ["C6", "...the earliest on a tie", "C test §9"],
            ["C7", "without one, the first acceptable place", "C test §5"],
            ["C8", "the polarity is reported", "§2.3"],
            ["C9", "the marker is copied; an empty one refused", "C test"],
        ],
    )
    characterise(d)
    review()
    limits(d)
    often = _often(d)
    known = next(
        r["predicted"]
        for r in d["place"]
        if r["marker"] == 2 and r["ber"] == 1.25e-2
    )
    R.executive(
        "syncword",
        source=(
            "Generated by `validate.py` in this folder. The counts are "
            "`native/validation/syncword_verify.c`'s."
        ),
        takeaways=[
            "**Size the tolerance with `max_errors_for()`** for the bits you "
            "search; the false-frame rate asked for is kept (§2.2).",
            "**Give a marker that repeats a `span`** of its repeating part. "
            "Without one it was found early every time (§2.3).",
            "**Put every bit you know in the marker.** With 22 header bits "
            "after an alternating run and a start word, a wrong repeat is "
            f"predicted {known:.1e} of the time at 4 dB (§2.3).",
            "**That prediction was tested where it can be counted**, at a 5 % "
            f"bit error rate: {often['span_wrong']:.0f} in "
            f"{often['trials']:.0f}, against "
            f"{often['predicted'] * often['trials']:.0f} predicted.",
        ],
    )
    R.summary()
    if write:
        R.emit(HERE / "results.md")
    return R


if __name__ == "__main__":
    sys.exit(cli(build, HERE))
