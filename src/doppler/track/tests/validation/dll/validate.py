"""Dll: certification evidence for what it says of its time and its signal.

Run directly to regenerate ``results.md``:

    uv run python src/doppler/track/tests/validation/dll/validate.py

``--check`` re-renders in memory and diffs against the committed bytes. Every
limit is asserted by ``src/doppler/track/tests/test_validation_limits.py``.

C measures and Python renders: ``native/validation/dll_timing.c`` counts the
lock's decisions, follows the code's phase a sample at a time, and gives the
loop an echo and a known SNR. The rest of the Dll is https://github.com/doppler-dsp/doppler/issues/4135.
"""

from __future__ import annotations

import sys
from pathlib import Path

from doppler.tests._repo import build_dir, exe, repo_root
from doppler.tests._validation_common import Report, cli, harness_blocks

HERE = Path(__file__).resolve().parent
ROOT = repo_root(__file__)
HARNESS = exe(build_dir(__file__) / "native/validation/validate_dll_timing")
REST = "https://github.com/doppler-dsp/doppler/issues/4135"
SCOPE = (
    "**It covers `dp_dll_get_lock_interval()`, `dp_dll_get_code_wraps()`, "
    "`dp_dll_get_sample_snr()`, `dp_dll_get_lock_decisions()` and the probes "
    "`.early` and `.late` only. The rest of the Dll is not certified** "
    f"([#4135]({REST}))."
)

R = Report()

# What else `dll_core.h` promises, and the C test that holds it where one
# does. A name is a function of `test_dll_core.c`, a number a section of its
# main().
OPEN = [
    ("The code's phase and rate are found and followed", "sections 2 to 4"),
    (
        "The loop's jitter is the early-late law's at the `bn` asked for",
        "`validate_dll_jitter` (its shape), no test of the level",
    ),
    ("The code lock declares falsely at the `pfa` asked for", "**none**"),
    (
        "The code lock declares on a signal and stays down on noise",
        "sections 7 and 8",
    ),
    (
        "The noise tap stays clear of the prompt's lobe, on any draw",
        "**none**",
    ),
    (
        "The replica and the four taps are the code at their own phases",
        "`replica_word_matches_its_definition`, "
        "`_test_taps_are_exact_at_every_grid_point`, "
        "`replica_terms_follow_transitions`",
    ),
    (
        "The output is the same however the calls are cut",
        "`_test_correlate_is_one_answer_by_every_split`",
    ),
    (
        "`dp_dll_steps_max_out()` bounds a call",
        "`random_call_lengths_never_exceed_the_bound`",
    ),
    (
        "The output's level does not follow the input's, and its error is "
        "circular",
        "`output_level_is_input_level_free`, `output_error_is_circular`",
    ),
    (
        "A held loop keeps its held rate to a phase step, however long",
        "`a_hold_follows_its_rate_to_a_step`, `coast_reports_the_held_rate`",
    ),
    (
        "Until the first boundary of a hold the last steer still applies",
        "**none**",
    ),
    (
        "A phase put across the wrap closes no short period and joins no two",
        "section 8b",
    ),
    (
        "With the symbol period, looks and steers are one a symbol",
        "sections 6b and 6c",
    ),
    (
        "The rate aid reaches the code at the next boundary",
        "section 10 (while held)",
    ),
    (
        "`dp_dll_take_error()` counts and sums every steer",
        "section 9",
    ),
    (
        "`dp_dll_lookback_segments()` keeps the loss asked for",
        "section 8",
    ),
    (
        "The window sum, and its noise power",
        "`_test_window_sum_is_the_look_back`, "
        "`_test_window_noise_is_the_window_sums`",
    ),
    (
        "A setting out of range is refused and changes nothing",
        "`bad_floats_are_refused`, `refused_retune_changes_nothing`",
    ),
    (
        "`dp_dll_reset()` gives the state of a new Dll",
        "`reset_is_create`",
    ),
    (
        "A blob resumes bit for bit; a wrong one is refused and changes "
        "nothing",
        "`refused_blob_changes_nothing`, "
        "`forged_state_is_refused_or_recomputed`, "
        "`hold_then_retune_resumes_exact`",
    ),
    (
        "The per-steer telemetry is the steer's and moves nothing",
        "`steer_telemetry_reports_the_steer_and_moves_nothing`",
    ),
    (
        "A composer that skips the lock's calls leaves the lock down",
        "**none**",
    ),
]


def _exact(r) -> bool:
    """Whether every look must be there: no boundary to lose sight of."""
    return r["data"] == "turning over" or r["period"] == 0


def characterise(d) -> None:
    R.md("## 2. Characterisation")
    R.md()
    R.md("### 2.1 How often the code lock decides")
    R.md()
    R.md(
        "Samples between two changes of the lock statistic, counted, for a "
        "63-chip code at 4 samples a chip and 10 looks a decision. The "
        "period is the data symbol's, in partials of a quarter code; 0 is "
        "without it. The last column is what the correlation window would "
        "suggest: it is shorter than the symbol, and wrong."
    )
    R.md()
    R.table(
        [
            "segments",
            "period",
            "data",
            "decisions",
            "counted",
            "`lock_interval`",
            "by the window",
        ],
        [
            [
                f"{int(r['segments'])}",
                f"{r['period']:g}",
                f"{r['data']}",
                f"{int(r['decisions'])}",
                f"{r['counted']:.1f}",
                f"{r['said']:.1f}",
                f"{r['by_window']:.1f}" if r["by_window"] else "",
            ]
            for r in d["lock_interval"]
        ],
    )
    R.md(
        "On noise the loop's choice of the symbol boundary moves about and a "
        "look is skipped now and then, so the decisions come a little "
        "further apart than said, never closer."
    )
    R.md()
    R.md("### 2.2 Where the code starts over")
    R.md()
    R.md(
        "The truth is a second Dll given the same samples one at a time: a "
        "wrap is the sample in which `dp_dll_get_code_phase()` falls. The "
        "code runs 0.2 % fast on noise, so the wrap slides through the "
        "calls, and some calls of a period hold none or two."
    )
    R.md()
    R.table(
        [
            "call",
            "calls",
            "wraps",
            "said",
            "calls with none",
            "with two",
            "outside its sample by",
            "off, if counted in whole periods",
        ],
        [
            [
                f"{r['call']}",
                f"{int(r['calls'])}",
                f"{int(r['wraps'])}",
                f"{int(r['said'])}",
                f"{int(r['none'])}",
                f"{int(r['two'])}",
                f"{r['worst']:.2f}",
                f"{r['by_period']:.0f}",
            ]
            for r in d["code_wraps"]
        ],
    )
    R.md("The last two columns are samples, the worst of the run.")
    R.md()
    R.md("### 2.3 The correlation beside the prompt")
    R.md()
    R.md(
        "The means of `.early` and `.late` once settled, on a 1,023-chip Gold "
        "code at 3.42 samples a chip without noise: alone, and with an echo "
        "of half its amplitude half a chip late. The last column is `.e`, "
        "which a tracking loop holds at 0 with the echo there. *Theory* is "
        "from the code's own correlation: one chip apart this one has "
        "-65/1023, so a clean one reads 0.54, where a code with none there "
        "reads 0.57."
    )
    R.md()
    R.table(
        [
            "echo",
            "loop",
            "window",
            "`.early`",
            "theory",
            "`.late`",
            "theory",
            "`.e`",
        ],
        [
            [
                f"{r['echo']}",
                f"{r['loop']}",
                f"{r['window']}",
                f"{r['early']:.3f}",
                f"{r['want_early']:.3f}",
                f"{r['late']:.3f}",
                f"{r['want_late']:.3f}",
                f"{r['e'] + 0.0:.3f}",
            ]
            for r in d["beside"]
        ],
    )
    R.md("### 2.4 The signal's SNR, from the lock statistic")
    R.md()
    R.md(
        "`dp_dll_get_sample_snr()` times a period's samples, the mean over "
        "the decisions, against the SNR given. *Within* is four of the "
        "mean's deviations by the header's spread, and 4 %; on noise with "
        "the symbol aid, 0.2 more. The next column is the same with the "
        "noise left in the prompt. The last two count the values that "
        "changed, and what `dp_dll_get_lock_decisions()` says."
    )
    R.md()
    R.table(
        [
            "window",
            "a period's SNR",
            "read",
            "within",
            "noise left in",
            "values",
            "said",
        ],
        [
            [
                f"{r['window']}",
                f"{r['snr']:g}",
                f"{r['read']:.3f}",
                f"{r['by']:.3f}",
                f"{r['without']:.3f}",
                f"{int(r['decisions'])}",
                f"{int(r['said'])}",
            ]
            for r in d["sample_snr"]
        ],
    )


def review() -> None:
    R.md("## 3. Review")
    R.md()
    R.find(
        "interval_is_nominal",
        "BY DESIGN",
        "**`lock_interval` is the nominal spacing.** With the symbol period "
        "on, noise skips a look now and then (§2.1), so a lock sized with it "
        "is slower than said by up to 3 %, not faster.",
    )
    R.find(
        "wraps_are_a_straight_line",
        "BY DESIGN",
        "A wrap is placed on a straight line from the phase at the call's "
        "start to the phase at its end. A loop that steers within the call "
        "is off by what the steer moved. The loop here is narrow and its "
        "code 0.2 % fast (§2.2); a faster code's first call, in which the "
        "aid takes hold, is further off.",
    )
    R.md("### 3.1 What this report does not cover")
    R.md()
    R.md(
        "Every other promise of `dll_core.h`, with the C test that holds it "
        "where there is one. No limit of this report holds any of them "
        f"([#4135]({REST}))."
    )
    R.md()
    R.table(["promise", "held by, in `test_dll_core.c`"], [*map(list, OPEN)])


def limits(d) -> None:
    R.md("## 4. Limits")
    R.md()
    R.md("Claims a caller may rely on, asserted by this run.")
    R.md()
    rows = d["lock_interval"]
    off = {
        kind: [r["counted"] / r["said"] - 1 for r in rows if _exact(r) == kind]
        for kind in (True, False)
    }
    by = "`_test_lock_interval_is_the_looks`"
    red = "the window for the symbol in `dp_dll_get_lock_interval()`"
    R.limit(
        max(map(abs, off[True])) < 1e-3,
        "the code lock decides as often as `lock_interval` says, to 0.1 %, "
        "without the symbol period or on data that turns over every symbol",
        by,
        "the interval by the window, a quarter short or more",
        red,
    )
    R.limit(
        min(off[False]) > -1e-3 and max(off[False]) < 0.03,
        "on random data or noise with the symbol period on, no sooner than "
        "that and at most 3 % later",
        by,
        "the interval by the window, a quarter short or more",
        red,
    )
    wraps = d["code_wraps"]
    by = "`_test_code_wraps_are_where_the_phase_falls`"
    R.limit(
        all(r["wraps"] == r["said"] > 0 for r in wraps),
        "`dp_dll_get_code_wraps()` gives as many wraps as the phase falls, "
        "for calls of a period, several, under one and of drawn lengths",
        by,
        "calls of a period that hold none or two",
        "the advance left folded into one period",
    )
    R.limit(
        max(r["worst"] for r in wraps) < 0.05
        and min(r["by_period"] for r in wraps) > 1,
        "each wrap is placed in the sample it fell in, to 0.05 of a sample, "
        "for a code 0.2 % fast",
        by,
        "wraps at whole periods from the call's start",
        "the phase at the call's start taken as 0",
    )

    beside = d["beside"]
    by = "`test_early_and_late`"
    red = "the two probes exchanged, or not over the prompt"

    def near(echo: str) -> bool:
        rows = [r for r in beside if r["echo"] == echo]
        return bool(rows) and all(
            abs(r[k] - r[f"want_{k}"]) < 0.03
            for r in rows
            for k in ("early", "late")
        )

    clean = beside[0]["want_early"]
    echoed = [r for r in beside if r["echo"] == "yes"]
    R.limit(
        near("none") and all(r["late"] - clean > 0.03 for r in echoed),
        "`.early` and `.late` both read what the code's own correlation "
        "gives on a clean signal at lock, 0.54 on the 415.1-B-1 Gold code, "
        "to 0.03",
        by,
        "the code with an echo",
        red,
    )
    R.limit(
        near("yes") and all(r["apart"] > 0.06 for r in echoed),
        "an echo of half the amplitude half a chip late raises both while "
        "the loop tracks and splits them while it is held, to 0.03 of theory",
        by,
        "the clean code's two values",
        red,
    )
    snr = d["sample_snr"]
    by = "`test_sample_snr`"
    R.limit(
        all(abs(r["read"] - r["snr"]) < r["by"] for r in snr)
        and all(abs(r["without"] - r["snr"]) > r["by"] for r in snr),
        "`dp_dll_get_sample_snr()` is the signal's SNR in a sample, by the "
        "spread the header gives and 4 %, at 10 and 0 dB a period and on "
        "noise",
        by,
        "the statistic with the noise left in the prompt",
        "the `- 1`, or what the replica costs, left out",
    )
    R.limit(
        all(r["decisions"] == r["said"] > 0 for r in snr),
        "`dp_dll_get_lock_decisions()` moves once for each new value",
        "this run",
    )


def build(write: bool = True) -> Report:
    global R
    R = Report(write=write)
    d = harness_blocks(HARNESS, "dll", ROOT, ("--check", "--emit"))
    R.md("## 1. The object")
    R.md()
    R.md(
        "The code loop of every DSSS receiver here. This report covers what "
        "it says about its own time, which a receiver sizes its locks and "
        "draws its telemetry with, and what it says of its signal:"
    )
    R.md()
    R.md(
        "- `native/inc/doppler/dll/dll_core.h`: the claims\n"
        "- `native/tests/dll/test_dll_core.c`: the C tests\n"
        "- `native/validation/dll_timing.c`: the counts below\n"
        "- [The async DSSS receiver]"
        "(../../../../../../docs/design/async-dsss-receiver.md): who uses "
        "them"
    )
    R.md()
    characterise(d)
    review()
    limits(d)
    over = [
        r["said"] / r["by_window"] - 1
        for r in d["lock_interval"]
        if r["by_window"]
    ]
    R.executive(
        "Dll: its lock interval, its code wraps and its signal",
        source=(
            f"{SCOPE} Generated by `validate.py` in this folder; the counts "
            "are `native/validation/dll_timing.c`'s, on real loops."
        ),
        scope=SCOPE,
        takeaways=[
            "**Size the code lock with `lock_interval`, not with "
            "`symbol_window`.** The window is shorter than the symbol a look "
            "comes in, and a lock sized by it takes "
            f"{min(over):.0%} to {max(over):.0%} longer than planned "
            "(§2.1).",
            "**On noise the lock decides up to 3 % less often than said** "
            f"(§2.1, {R.ref('interval_is_nominal')}).",
            "**A call can finish no code period, or two.** Read the count "
            "from `dp_dll_get_code_wraps()`; do not assume one (§2.2).",
            "**An echo shows in `.early` and `.late`, not in `.e`**: both "
            "rise above their clean 0.54 while the loop holds `.e` at 0 "
            "(§2.3).",
        ],
    )
    R.summary()
    if write:
        R.emit(HERE / "results.md")
    return R


if __name__ == "__main__":
    sys.exit(cli(build, HERE))
