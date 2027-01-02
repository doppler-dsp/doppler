"""Certification evidence for the live values, `dp_live`.

`dp_live` and the two calls that fill it from `AsyncDsssReceiver` and
`AsyncDsssPool` have no Python binding, so this follows
`docs/dev/contributing/validation.md`, "Certifying a component with no
binding": **the C harness `native/validation/dp_live_cost.c` measures; this
file renders and asserts.** It reads the harness's regression subset,
`--check --emit`, the run CTest also makes.

The times are printed and never asserted, because they belong to the machine.

Run it directly to regenerate `results.md`:

    python src/doppler/tests/validation/dp_live/validate.py

or with `--check` to see whether the committed report is stale.
"""

from __future__ import annotations

import sys
from pathlib import Path

from doppler.tests._repo import build_dir, exe, repo_root
from doppler.tests._validation_common import Report, cli, harness_blocks

HERE = Path(__file__).resolve().parent
ROOT = repo_root(__file__)
HARNESS = exe(build_dir(__file__) / "native/validation/validate_dp_live_cost")

#: A code phase further off than half a chip names another chip.
CHIPS = 0.5

#: The Doppler's limit is the C test's, for the same links at 10 dB Es/N0.
HZ = 15.0

R = Report()
CORE = "`test_dp_live_core.c`"
RX = "`test_dp_live_async_dsss.c`"


def _int(row: dict, key: str) -> int:
    return int(row[key])


def characterise(d) -> None:
    R.md("## 2. Characterisation")
    R.md()
    R.md(
        "Every number comes from `native/validation/dp_live_cost.c`. The "
        "signals are CCSDS 415.1-B-1 links at 2.2 GHz and 10 dB Es/N0, with "
        "frames of 16 octets: one for a pool of one receiver, and ten, "
        "290 Hz apart, for a pool of ten. This is its `--check` run; the "
        "cost table of the design page is its full run, with frames of 256 "
        "octets."
    )
    R.md()
    told, half = d["told"][0], d["half"][0]

    R.md("### 2.1 What a message says, against the scene")
    R.md()
    R.md(
        "A message is made after every push. *Looks* counts the receivers it "
        "showed as locked, each compared with the signal it holds. *Chips* "
        "and *Hz* are the largest errors of `code_phase` and `doppler`, and "
        "*wrong* counts frames that signal never sent. *Listed* and *wrong* "
        "behind it are the same for every good frame in the lists of frames, "
        "at each look again."
    )
    R.md()
    R.table(
        ["looks", "chips", "Hz", "frames", "wrong", "listed", "wrong "],
        [
            [
                f"{_int(told, 'looks')}",
                f"{told['chips']:.3f}",
                f"{told['hz']:.2f}",
                f"{_int(told, 'frames')}",
                f"{_int(told, 'wrong')}",
                f"{_int(told, 'rows')}",
                f"{_int(told, 'wrong_rows')}",
            ]
        ],
    )
    R.md()

    R.md("### 2.2 A writer and a reader at full speed")
    R.md()
    R.md(
        "One thread writes messages of changing length to the file without a "
        "pause, and another reads it through a mapping of its own. *Read* "
        "varies from run to run. Of those, *torn* had parts of two messages, "
        "and *back* were older than the one before. *Last* is 1 when the "
        "last message could be read at the end."
    )
    R.md()
    R.table(
        ["sent", "read", "torn", "back", "last"],
        [
            [
                f"{_int(half, k)}"
                for k in ("sent", "read", "torn", "back", "last")
            ]
        ],
    )
    R.md()

    R.md("### 2.3 Times, for the machine that rendered this page")
    R.md()
    R.md(
        "*Push* is the pool's own time, and *live* that of setting the values "
        "and sending them if it is time to, both the median. *Share* is the "
        "sum of the second over that of the first. *Twin* is how much longer "
        "those pushes took than the same pool's with no live view, in turn "
        "with them: what the machine alone makes of a difference. *Differ* "
        "counts pushes whose symbols were unlike those of that other pool. "
        "`validate_dp_live_cost` prints the full table for your machine."
    )
    R.md()
    R.table(
        [
            "receivers",
            "samples",
            "pushes",
            "differ",
            "push (us)",
            "live (us)",
            "share",
            "twin",
        ],
        [
            [
                f"{_int(r, 'receivers')}",
                f"{_int(r, 'push')}",
                f"{_int(r, 'pushes')}",
                f"{_int(r, 'differ')}",
                f"{r['push_us']:.1f}",
                f"{r['live_us']:.2f}",
                f"{r['share_pct']:.2f} %",
                f"{r['twin_pct']:+.1f} %",
            ]
            for r in d["cost"]
        ],
    )
    R.md()


def review(d) -> None:
    R.md("## 3. Review")
    R.md()
    R.find(
        "cost_of_every_value",
        "FIXED",
        "The first version set every value after every push. At one code "
        "period a push that took 7 to 14 % of ten receivers' time. Now a "
        "push takes only the C/N0 reading, the frame counts and a frame that "
        "has ended, and the rest is set when a message is due.",
    )
    R.find(
        "mean_over_a_search",
        "FIXED",
        "A missing C/N0 reading made the whole interval's mean `null`. A "
        "program faster than real time can search and lock within one "
        "message, and then showed a locked receiver with no C/N0. The mean "
        "now starts afresh after a missing reading.",
    )
    R.find(
        "dp_live_times_not_asserted",
        "BY DESIGN",
        "No time is a limit: a shared runner's times say nothing about the "
        "library. The full runs are on the design page.",
    )
    R.find(
        "an_old_message_stays",
        "BY DESIGN",
        "The file keeps the last message after its program has ended or was "
        "killed. Its time is in the message's header, so a viewer can tell.",
    )


def limits(d) -> None:
    R.md("## 4. Limits")
    R.md()
    R.md("Claims a caller may rely on, asserted by this run.")
    R.md()
    told, half, cost = d["told"][0], d["half"][0], d["cost"]
    R.limit(
        {_int(r, "receivers") for r in cost} == {1, 10}
        and all(
            _int(r, "pushes") > 0 and _int(r, "differ") == 0 for r in cost
        ),
        "showing a pool's values changes no symbol it gives out",
        red="the pool it is compared with is fed silence",
    )
    R.limit(
        _int(told, "looks") > 0 and told["chips"] < CHIPS,
        f"the code phase shown is within {CHIPS:g} chip of the signal's",
        by=RX,
        red="the code phase forgets the samples",
    )
    R.limit(
        _int(told, "looks") > 0 and told["hz"] < HZ,
        f"the Doppler shown is within {HZ:g} Hz of the signal's",
        by=RX,
        red="20 Hz are added to what is shown",
    )
    R.limit(
        _int(told, "frames") > 0 and _int(told, "wrong") == 0,
        "a frame shown is one that receiver's signal sent",
        by=RX,
        red="it is looked for among the next signal's",
    )
    R.limit(
        _int(told, "rows") > 0 and _int(told, "wrong_rows") == 0,
        "a good frame in the list is one that receiver's signal sent",
        by=CORE,
        red="its bits are taken from one octet further on",
    )
    R.limit(
        _int(half, "read") > 0 and _int(half, "torn") == 0,
        "a reader never gets a half-written message",
        by=CORE,
        control="a word changed with the counter left as it was",
        red="the reader does not look at the counter again",
    )
    R.limit(
        _int(half, "back") == 0 and _int(half, "last") == 1,
        "messages come in order, and the last one stays readable",
        by=CORE,
        red="each message is left half written",
    )


def build(write: bool = True) -> Report:
    d = harness_blocks(HARNESS, "dp_live", ROOT, ("--check", "--emit"))

    R.md("# The live values — certification evidence")
    R.md()
    R.md("## 1. The object")
    R.md()
    R.md(
        "`dp_live` (`dp_live_core`) puts a running program's values where "
        "another program can read them, five times a second. "
        "`dp_async_dsss_receiver_live()` and `dp_async_dsss_pool_live()` set "
        "those of `AsyncDsssReceiver` and `AsyncDsssPool`."
    )
    R.md()
    R.md("Design and API, not restated here:")
    R.md()
    R.md(
        "- `native/inc/doppler/dp_live/dp_live_core.h` and "
        "`native/inc/doppler/dp_live/dp_live_async_dsss.h` — the SSOT for "
        "every claim below\n"
        "- [A live view](../../../../../docs/design/live-view.md) — what is "
        "shown, how it gets there, and the full measurements\n"
        "- `native/tests/dp_live/` — the C pins\n"
        "- `native/validation/dp_live_cost.c` — the runs below"
    )
    R.md()
    R.md("### Claim coverage — the headers' prose claims")
    R.md()
    R.md(
        "*Pin* is the C test that asserts the claim; *red under* a break of "
        "the code that turned it red; *here* the section that measures it."
    )
    R.md()
    R.table(
        ["#", "claim in the header", "pin", "red under", "here"],
        [
            [f"C{i + 1}", *row]
            for i, row in enumerate(
                [
                    [
                        "a reader never gets part of a message, also when "
                        "the writer was killed",
                        CORE,
                        "the counter is not looked at again; a half-written "
                        "message is read",
                        "§2.2",
                    ],
                    [
                        "one message in each period, and none with values "
                        "from the one before",
                        CORE,
                        "every call sends; a late due is sent",
                        "—",
                    ],
                    [
                        "a mean is of the readings since the last message, "
                        "and starts afresh after a missing one",
                        CORE,
                        "the sum is kept; the sum is kept after none",
                        "—",
                    ],
                    [
                        "names in any order reach their own value; a group "
                        "and the message's own words are refused",
                        CORE,
                        "the next value is taken without its name",
                        "—",
                    ],
                    [
                        "a frame's fields, at the length it says it has; "
                        "one of another length is refused",
                        CORE,
                        "the length field is not followed; the length is "
                        "not compared",
                        "—",
                    ],
                    [
                        "a message over the limit is not sent and not cut",
                        CORE,
                        "the limit is not held",
                        "—",
                    ],
                    [
                        "one program writes to a place; the second goes on "
                        "in memory and says so",
                        CORE,
                        "the place is not locked",
                        "—",
                    ],
                    [
                        "a file that is something else, or of another "
                        "release, is left as it is",
                        CORE,
                        "its mark is not read; its layout is not read",
                        "—",
                    ],
                    [
                        "the file is this user's own",
                        CORE,
                        "a directory others can write to is used",
                        "—",
                    ],
                    [
                        "a receiver's values are the receiver's, `null` "
                        "when there is none",
                        RX,
                        "the Doppler is shown while nothing is held",
                        "§2.1",
                    ],
                    [
                        "the frame counts and the last frame are right in "
                        "the last message with no message made due, after "
                        "`end()` too",
                        RX,
                        "the counts are set only when a message is due; a "
                        "frame that ends with the signal is not shown",
                        "—",
                    ],
                    [
                        "the newest 16 frames, good and bad, are listed in "
                        "the order they were sent, and all are counted",
                        CORE,
                        "a late bad frame goes on top; the numbers after it "
                        "stay",
                        "§2.1",
                    ],
                    [
                        "the lists of all receivers together take half of a "
                        "message at most, and each keeps its newest frame",
                        CORE,
                        "the common limit is not held",
                        "—",
                    ],
                    [
                        "a frame that ends with no symbol beside it is listed",
                        RX,
                        "a receiver without a symbol is passed over",
                        "—",
                    ],
                    [
                        "`code_phase` is the same for any length of a push",
                        RX,
                        "it forgets the samples",
                        "§2.1",
                    ],
                    [
                        "no frame and no C/N0 reading is missed between "
                        "two messages",
                        RX,
                        "a push that is not due takes none",
                        "—",
                    ],
                ]
            )
        ],
    )
    R.md()
    R.md("### What this report does not cover")
    R.md()
    R.md(
        "- **Any time.** Section 2.3 is printed and not asserted "
        f"({R.ref('dp_live_times_not_asserted')}).\n"
        "- **Windows' own file calls**, other than by the C tests, which run "
        "there too. The breaks above were made on Linux.\n"
        "- **Another machine.** The values stay on this one in this version."
    )
    R.md()
    characterise(d)
    review(d)
    limits(d)

    R.executive(
        "The live values",
        [
            "**What a screen is shown is what the receiver holds.** Code "
            "phase, Doppler and frames were compared with the signals sent.",
            "**A reader never gets half a message**, and never holds the "
            "receiver up.",
            "**Showing the values changes no output.** The pool's symbols are "
            "the same with and without.",
            "**What it costs is a question for your machine**: "
            "`validate_dp_live_cost` answers it, and no time here is a "
            f"promise ({R.ref('dp_live_times_not_asserted')}).",
            "**The last message outlives its program**, so look at its time "
            f"({R.ref('an_old_message_stays')}).",
        ],
    )
    R.summary(
        "\n- The runs behind §2 are `validate_dp_live_cost --check --emit`; "
        "the pins are in `native/tests/dp_live/`."
    )
    if write:
        R.emit(HERE / "results.md")
    return R


if __name__ == "__main__":
    sys.exit(cli(build, HERE))
