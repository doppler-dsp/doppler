"""Certification evidence for the console inside a program, `console`.

`dp_console_start()`, `_wait()` and `_stop()` have no Python binding, so this
follows `docs/dev/contributing/validation.md`, "Certifying a component with no
binding": **the C harness `native/validation/console_cost.c` measures; this
file renders and asserts.** It reads the harness's regression subset,
`--check --emit`, the run CTest also makes. The harness makes a terminal of
its own, so nothing is drawn in yours.

The times are printed and never asserted, because they belong to the machine.

Run it directly to regenerate `results.md`:

    python src/doppler/tests/validation/console/validate.py

or with `--check` to see whether the committed report is stale.
"""

from __future__ import annotations

import sys
from pathlib import Path

from doppler.tests._repo import build_dir, exe, repo_root
from doppler.tests._validation_common import Report, cli, harness_blocks

HERE = Path(__file__).resolve().parent
ROOT = repo_root(__file__)
HARNESS = exe(build_dir(__file__) / "native/validation/validate_console_cost")

#: Bytes a second that only a drawn screen sends, as in the harness: the
#: panels' eight rows of 78 columns, once. Taking the terminal and giving it
#: back sends far less.
DRAWN = 8 * 78

#: The header says about 1 s, and a loaded machine adds to that.
STOP_S = 2.0

R = Report()
CORE = "`test_console_core.c`"
VIEW = "`test_console_view.c`"
TERM = "`test_console_term.c`"
PRE = "`test_console_presets.c`"


def _int(row: dict, key: str) -> int:
    return int(row[key])


def characterise(d) -> None:
    R.md("## 2. Characterisation")
    R.md()
    R.md(
        "Every number comes from `native/validation/console_cost.c`. Pools "
        "of one and of ten receivers each hold CCSDS 415.1-B-1 links at "
        "2.2 GHz and 10 dB Es/N0, pushed at real time. This is its "
        "`--check` run, with frames of 16 octets; the table of the design "
        "page is its full run, with frames of 256 octets."
    )
    R.md()
    R.md("### 2.1 A push with a screen and without")
    R.md()
    R.md(
        "*Push* is a push with its live values, in microseconds. *Bytes* is "
        "what the terminal was sent in a second. The times are those of the "
        "machine that rendered this page."
    )
    R.md()
    R.table(
        ["receivers", "screen", "pushes", "median", "99 %", "worst", "bytes"],
        [
            [
                f"{_int(r, 'receivers')}",
                "yes" if _int(r, "screen") else "no",
                f"{_int(r, 'pushes')}",
                f"{r['median_us']:.1f}",
                f"{r['p99_us']:.1f}",
                f"{r['worst_us']:.1f}",
                f"{_int(r, 'bytes')}",
            ]
            for r in d["screen"]
        ],
    )
    R.md()
    R.md("### 2.2 A terminal that takes no output")
    R.md()
    R.md(
        "For three seconds nobody takes what the terminal is sent, while the "
        "program sets 20 kB of values and sends them, again and again. "
        "*Worst* is the longest of those in ms, and *stop* what "
        "`dp_console_stop()` then took in s. *Gave up* is 1 when it said so "
        "with `DP_ERR_TIMEOUT`, and *second* when another screen could be "
        "started meanwhile."
    )
    R.md()
    stuck = d["stuck"][0]
    R.table(
        ["sends", "worst", "stop", "gave up", "second"],
        [
            [
                f"{_int(stuck, 'sends')}",
                f"{stuck['worst_ms']:.2f}",
                f"{stuck['stop_s']:.2f}",
                f"{_int(stuck, 'gave_up')}",
                f"{_int(stuck, 'second')}",
            ]
        ],
    )
    R.md()


def review(d) -> None:
    R.md("## 3. Review")
    R.md()
    R.find(
        "pushes_held_to_real_time",
        "FIXED",
        "The first version of the measurement pushed as fast as it could. "
        "Half a second of signal then took one receiver 12 ms, and the "
        "screen was down again before it was ever drawn. The pushes are now "
        "held to real time, and a limit asks that the screen was drawn.",
    )
    R.find(
        "a_closed_terminal_ends_nothing",
        "BY DESIGN",
        "With the library's handler in place a closed terminal doesn't end a "
        "program that doesn't look at the stop flag: it runs on until "
        "SIGTERM has come twice. Its signal may come twice for one closing, "
        "so ending the program on the second one cut off programs that were "
        "closing their files.",
    )
    R.find(
        "console_times_not_asserted",
        "BY DESIGN",
        "No time is a limit: a shared runner's times say nothing about the "
        "library. The full runs are on the design page.",
    )
    R.find(
        "a_kill_leaves_the_screen",
        "BY DESIGN",
        "No program can catch SIGKILL. The screen stays as it was, and "
        "`reset` brings the terminal back.",
    )


def limits(d) -> None:
    R.md("## 4. Limits")
    R.md()
    R.md("Claims a caller may rely on, asserted by this run.")
    R.md()
    rows = d["screen"]
    up = [r for r in rows if _int(r, "screen")]
    down = [r for r in rows if not _int(r, "screen")]
    R.limit(
        {_int(r, "receivers") for r in up} == {1, 10}
        and all(_int(r, "bytes") > DRAWN for r in up),
        "the screen of one receiver and of ten is drawn while they run",
        by=CORE,
        red="the thread draws nothing",
    )
    R.limit(
        len(down) == 2 and all(_int(r, "bytes") == 0 for r in down),
        "nothing is sent to the terminal once dp_console_stop() is back",
        by=CORE,
        red="the thread is not told to stop",
    )
    stuck = d["stuck"][0]
    R.limit(
        _int(stuck, "sends") > 0
        and stuck["worst_ms"] < stuck["stop_s"] * 1000.0 / 2.0,
        "a terminal that takes no output holds no send up",
        by=CORE,
        red="what makes a send due takes 0.6 s",
    )
    R.limit(
        _int(stuck, "gave_up") == 1,
        "dp_console_stop() says so when it could not give the terminal back",
        by=CORE,
        red="it returns DP_OK in every case",
    )
    R.limit(
        stuck["stop_s"] < STOP_S,
        f"and is back within {STOP_S:g} s",
        by=CORE,
        red="its limit is 3 s",
    )
    R.limit(
        _int(stuck, "second") == 0,
        "a program shows one screen at a time",
        by=CORE,
        red="the one that is shown is not looked for",
    )
    R.limit(
        all(_int(r, "held") == 1 for r in rows),
        "the receivers hold their signals with a screen up and without",
        red="the blocks with a screen are silence",
    )


def build(write: bool = True) -> Report:
    d = harness_blocks(HARNESS, "console", ROOT, ("--check", "--emit"))

    R.md("# The console inside a program — certification evidence")
    R.md()
    R.md("## 1. The object")
    R.md()
    R.md(
        "`console` (`console_core`) shows a program's live values in its own "
        "terminal: `dp_console_start()`, `dp_console_wait()` and "
        "`dp_console_stop()`."
    )
    R.md()
    R.md("Design and API, not restated here:")
    R.md()
    R.md(
        "- `native/inc/doppler/console/console_core.h` — the SSOT for every "
        "claim below\n"
        "- [A live view](../../../../../docs/design/live-view.md) — what is "
        "shown, and the full measurements\n"
        "- `native/tests/console/` — the C pins\n"
        "- `native/validation/console_cost.c` — the runs below"
    )
    R.md()
    R.md("### Claim coverage — the header's prose claims")
    R.md()
    R.md(
        "*Pin* is the C test that asserts the claim; *red under* a break of "
        "the code that turned it red; *here* the section that measures it."
    )
    R.md()
    claims = [
        [
            "`q` and one Ctrl+C ask the program to stop",
            CORE,
            "q does nothing; no handler is asked for",
            "—",
        ],
        [
            "a closed terminal asks it to stop too, once, though its signal "
            "comes twice",
            CORE,
            "its signal is left out; the second one ends the program",
            "—",
        ],
        [
            "what the program prints is kept and printed by the stop, in "
            "order, and the file is gone then",
            CORE,
            "it goes over the screen; it is not printed; the file stays; "
            "text in a buffer is lost",
            "—",
        ],
        [
            "what can't be printed stays in its file",
            CORE,
            "the file goes unprinted",
            "—",
        ],
        [
            "the last line names the file once something has come",
            CORE,
            "it isn't named",
            "—",
        ],
        [
            "a call to exit() gives the terminal back",
            CORE,
            "nothing is done at exit()",
            "—",
        ],
        [
            "a stop takes about 1 s at most, and says so with its return "
            "value",
            CORE,
            "the limit gives DP_OK",
            "§2.2",
        ],
        [
            "one screen in a program, and another after its end",
            CORE,
            "a second one starts; none starts after the end",
            "—",
        ],
        [
            "dp_console_wait() waits for the user, or returns at once after "
            "a stop",
            CORE,
            "it returns at once",
            "—",
        ],
        [
            "the arrow keys choose, and Enter shows one alone",
            CORE,
            "down goes past the end; Enter does nothing",
            "—",
        ],
        [
            "a mistake in a screen file is a sentence, and nothing starts",
            VIEW,
            "any number of digits is taken; a layout may have panels",
            "—",
        ],
        [
            "a text from the program can't drive the terminal",
            VIEW,
            "its control characters are kept",
            "—",
        ],
        [
            "only rows that changed are sent",
            TERM,
            "every row is sent each time",
            "§2.1",
        ],
        [
            "every name in a preset is one its receivers send",
            PRE,
            "a name, a field, a group or a color nobody sends",
            "—",
        ],
    ]
    R.table(
        ["#", "claim", "pin", "red under", "here"],
        [[f"C{i + 1}", *row] for i, row in enumerate(claims)],
    )
    R.md()
    R.md("### What this report does not cover")
    R.md()
    R.md(
        "- **Any time.** Section 2 prints them and asserts none "
        f"({R.ref('console_times_not_asserted')}).\n"
        "- **How a given terminal draws it.** The tests read what it is "
        "sent.\n"
        "- **The breaks on Windows.** The same tests run there; the code "
        "was broken on Linux."
    )
    R.md()
    characterise(d)
    review(d)
    limits(d)

    R.executive(
        "The console inside a program",
        [
            "**A receiver does not wait for its screen**, not even when the "
            "terminal takes no output.",
            "**The terminal comes back as it was** at every end but a kill "
            f"({R.ref('a_kill_leaves_the_screen')}).",
            "**What the program prints is not lost**: it is printed when the "
            "screen is gone.",
            "**What it costs is a question for your machine**: "
            "`validate_console_cost` answers it, and no time here is a "
            f"promise ({R.ref('console_times_not_asserted')}).",
        ],
    )
    R.summary(
        "\n- The runs behind §2 are `validate_console_cost --check --emit`; "
        "the pins are in `native/tests/console/`."
    )
    if write:
        R.emit(HERE / "results.md")
    return R


if __name__ == "__main__":
    sys.exit(cli(build, HERE))
