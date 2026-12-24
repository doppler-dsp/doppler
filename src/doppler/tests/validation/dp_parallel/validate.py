"""Certification evidence for the worker-thread primitives.

`dp_parallel_for()` and `dp_pool_run()` live in
`native/inc/doppler/dp_parallel.h` and have no Python binding, so this
follows `docs/dev/contributing/validation.md`, "Certifying a component with
no binding": **the C harness `native/validation/dp_parallel_rod.c` measures;
this file renders and asserts.** It reads the harness's regression subset,
`--check --emit`, the run CTest also makes.

What is asserted is structural: which thread ran what, how often, and
whether the bytes are the serial loop's. The times in section 2.3 are
printed and never asserted, because they belong to the machine.

Run it directly to regenerate `results.md`:

    python src/doppler/tests/validation/dp_parallel/validate.py

or with `--check` to see whether the committed report is stale.
"""

from __future__ import annotations

import sys
from pathlib import Path

from doppler.tests._repo import build_dir, exe, repo_root
from doppler.tests._validation_common import Report, cli, harness_blocks

HERE = Path(__file__).resolve().parent
ROOT = repo_root(__file__)
HARNESS = exe(
    build_dir(__file__) / "native/validation/validate_dp_parallel_rod"
)

#: The calibrated work may miss its target by this factor either way. It is
#: wide because it is there to refuse a kernel that does not do its work, on
#: a runner that other jobs share.
BAND = 2.0

#: The 1 us point is printed only: at that length the clock's own step shows.
BAND_FROM_US = 10

R = Report()


def _int(row: dict, key: str) -> int:
    return int(row[key])


def characterise(d) -> None:
    R.md("## 2. Characterisation")
    R.md()
    R.md(
        "Every number comes from `native/validation/dp_parallel_rod.c` "
        "through the public header. An item is a chain of dependent "
        "multiply-adds whose result is stored and compared with the value "
        "the serial loop gives."
    )
    R.md()

    R.md("### 2.1 The structure, at every thread and item count")
    R.md()
    R.md(
        "Each row is 50 runs. *Wrong calls* counts indices not run exactly "
        "once, *wrong bytes* results unlike the serial loop's, and *late* "
        "bodies seen running after the run returned. *Most threads* is the "
        "largest number of distinct threads that ran an item in one run, and "
        "varies with scheduling; *allowed* is min(threads, n). *Off caller* "
        "counts the runs allowed one thread that used another than the "
        "caller's. `null_pool` is `dp_pool_run()` with no pool."
    )
    R.md()
    R.table(
        [
            "primitive",
            "threads",
            "n",
            "wrong calls",
            "wrong bytes",
            "late",
            "most threads",
            "allowed",
            "off caller",
        ],
        [
            [
                f"`{r['primitive']}`",
                f"{_int(r, 'threads')}",
                f"{_int(r, 'n')}",
                f"{_int(r, 'calls_wrong')}",
                f"{_int(r, 'bytes_wrong')}",
                f"{_int(r, 'late')}",
                f"{_int(r, 'workers_max')}",
                f"{_int(r, 'workers_allowed')}",
                f"{_int(r, 'off_caller')}",
            ]
            for r in d["structure"]
        ],
    )
    R.md()

    R.md("### 2.2 The work takes the time it was asked to")
    R.md()
    R.md(
        "The chain is fitted to one microsecond at start, then timed at four "
        "lengths. A compiler that deleted the work would read zero here, and "
        "every time below would be of nothing. A processor can change speed "
        "after that, so the serial loop is timed again before and after every "
        "cell: the chain is fitted again, or the cell measured again, when "
        "the work is more than 10% off what was asked."
    )
    R.md()
    R.table(
        ["asked (us)", "achieved (us)"],
        [
            [f"{r['target_us']:g}", f"{r['achieved_us']:.2f}"]
            for r in d["calibration"]
        ],
    )
    R.md()

    R.md("### 2.3 Times, for the machine that rendered this page")
    R.md()
    R.md(
        "Ten runs a cell, so these show the shape and settle nothing. *Work* "
        "is what an item took the serial loop and *asked* what it was fitted "
        "to; *held* is 1 if the two stayed within 10% before and after the "
        "cell. *Idle* is the pause before each run, and *speedup* the "
        "serial loop's median over this one's. That loop is listed as first "
        "timed; a cell whose clock had moved used a later timing of it. "
        "*Tail*, for the pool, runs "
        "from the last item finished to the return, and *slept* is the share "
        "of runs in which the caller went to sleep and had to be woken. A "
        "full measurement of your own machine is "
        "`validate_dp_parallel_rod --full`."
    )
    R.md()
    # How often the serial loop is timed again varies from run to run, and a
    # row that comes and goes would make the committed report stale.
    rows, serial = [], set()
    for r in d["cells"]:
        key = (_int(r, "n"), r["work_nominal_us"], r["gap_us"])
        if r["primitive"] == "serial":
            if key in serial:
                continue
            serial.add(key)
        rows.append(r)
    R.table(
        [
            "primitive",
            "threads",
            "n",
            "work (us)",
            "asked (us)",
            "held",
            "idle (us)",
            "least (us)",
            "median (us)",
            "speedup",
            "tail (us)",
            "slept",
        ],
        [
            [
                f"`{r['primitive']}`",
                f"{_int(r, 'threads')}",
                f"{_int(r, 'n')}",
                f"{r['work_us']:.2f}",
                f"{r['work_nominal_us']:g}",
                f"{_int(r, 'held')}",
                f"{r['gap_us']:g}",
                f"{r['least_us']:.2f}",
                f"{r['median_us']:.2f}",
                f"{r['speedup']:.2f}",
                *(
                    (f"{r['tail_us']:.2f}", f"{r['caller_slept']:.2f}")
                    if r["primitive"] == "pool"
                    else ("—", "—")
                ),
            ]
            for r in rows
        ],
    )
    R.md()


def review(d) -> None:
    R.md("## 3. Review")
    R.md()
    R.find(
        "woke_every_helper",
        "FIXED",
        "A pool run woke every helper and waited for each, whatever `n` was "
        "(#2696). It now signals min(n - 1, helpers) of them, and no longer "
        "waits for one that had not started. Results never showed it: with "
        "the broadcast restored every structural check here still passes, "
        "so the C test counts the signals instead.",
    )
    R.find(
        "header_claims_untested",
        "FIXED",
        "Reading the header against its test found claims nothing asserted: "
        "a refused thread or allocation still completes the range, helpers "
        "are created once and joined, and `max_threads <= 0` means every "
        "usable core. `test_dp_parallel_faults.c` was written for them. "
        "Several sentences were wrong and are corrected, among them that "
        "one online core always means a serial run.",
    )
    R.find(
        "degrade_paths_in_c",
        "C-ONLY",
        "The refused thread and the refused allocation are asserted in "
        "`test_dp_parallel_faults.c` and not here: the harness uses the "
        "public header only, and nothing public makes either call fail.",
    )
    R.find(
        "not_reentrant",
        "BY DESIGN",
        "One run at a time per pool, and no run while it is destroyed. That "
        "is the caller's duty, stated in the header and not detected.",
    )
    R.find(
        "times_not_asserted",
        "BY DESIGN",
        "No time is a limit. A shared runner's times say nothing about the "
        "library, so the timing tables are printed and the decisions are "
        "made from full runs on machines that are doing nothing else.",
    )


def limits(d) -> None:
    R.md("## 4. Limits")
    R.md()
    R.md("Claims a caller may rely on, asserted by this run.")
    R.md()

    st = d["structure"]
    runs = sum(_int(r, "runs") for r in st)
    R.limit(
        bool(st) and all(_int(r, "calls_wrong") == 0 for r in st),
        f"every index runs exactly once, in all {runs} runs of "
        f"{len(st)} configurations",
        by="`test_dp_parallel.c`",
        red="the pool's cursor starts at 1; the serial run starts at 1",
    )
    R.limit(
        bool(st) and all(_int(r, "bytes_wrong") == 0 for r in st),
        "the results are the serial loop's, bit for bit",
        by="`test_dp_parallel.c`",
        control="each result is set to the complement of the right one "
        "before every run",
        red="the pool's cursor starts at 1",
    )
    R.limit(
        bool(st) and all(_int(r, "late") == 0 for r in st),
        "no item is still running when a run returns",
        by="`test_dp_parallel.c`",
        red="the pool returns without waiting for its helpers",
    )
    R.limit(
        bool(st)
        and all(
            _int(r, "workers_max") <= _int(r, "workers_allowed") for r in st
        ),
        "a run uses no more threads than min(threads, n), the caller included",
        by="`test_dp_parallel.c`, `test_dp_parallel_faults.c`",
        red="`dp_parallel_for` resolves one thread too many",
    )
    R.limit(
        any(_int(r, "workers_max") > 1 for r in st),
        "helpers did run items, so the zeros above are not a serial run's",
    )
    one = [r for r in st if _int(r, "workers_allowed") == 1]
    R.limit(
        {r["primitive"] for r in one} == {"parallel_for", "pool", "null_pool"}
        and all(_int(r, "off_caller") == 0 for r in one),
        "one item, one thread or no pool runs on the calling thread",
        by="`test_dp_parallel_faults.c`",
        red="`dp_parallel_for` resolves one thread too many",
    )
    cal = [r for r in d["calibration"] if r["target_us"] >= BAND_FROM_US]
    R.limit(
        bool(cal)
        and all(
            1 / BAND < r["achieved_us"] / r["target_us"] < BAND for r in cal
        ),
        f"the calibrated work takes its time within a factor of {BAND:g}",
        red="the work's loop is emptied",
    )
    # Whether a cell's work held is the machine's doing and no limit (#4027);
    # that the flag tells the truth is the harness's. The printed work is
    # rounded, hence the last digit of slack.
    held = [
        r
        for r in d["cells"]
        if _int(r, "held") == 1 and r["work_nominal_us"] >= BAND_FROM_US
    ]
    R.limit(
        bool(d["cells"])
        and all(
            abs(r["work_us"] / r["work_nominal_us"] - 1) <= 0.101 for r in held
        ),
        "every cell said to have held its work kept it within 10% of what "
        "was asked",
        red="every cell is marked held, and the fit is 64 times too large "
        "and never redone",
    )
    R.limit(
        bool(d["cells"]) and all(_int(r, "calls_ok") == 1 for r in d["cells"]),
        "every timed cell ran every item it was timed for",
        red="the timed item skips index 0",
    )


def not_covered() -> None:
    R.md("### What this report does not cover")
    R.md()
    R.md(
        "- **A refused thread and a refused allocation.** "
        "`test_dp_parallel_faults.c` makes each call fail and checks that "
        "every item still runs. The harness behind this report cannot "
        f"({R.ref('degrade_paths_in_c')}).\n"
        "- **How many helpers a run wakes**, and that it does not wait for "
        "one that never started. Results do not show either, so the same "
        "test counts the signals and mutes them.\n"
        "- **Any time.** Section 2.3 is printed and not asserted "
        f"({R.ref('times_not_asserted')}).\n"
        "- **A second run on a busy pool.** The caller must not "
        f"({R.ref('not_reentrant')})."
    )
    R.md()


def build(write: bool = True) -> Report:
    d = harness_blocks(HARNESS, "dp_parallel", ROOT, ("--check", "--emit"))

    R.md("# The worker-thread primitives — certification evidence")
    R.md()
    R.md("## 1. The object")
    R.md()
    R.md(
        "`dp_parallel_for()` runs `body(i)` for every `i` below `n` on "
        "threads it creates and joins; `dp_pool_run()` does the same on "
        "helpers that stay parked between runs. Both return only when every "
        "item is done, and the caller is one of the workers."
    )
    R.md()
    R.md("Design and API, not restated here:")
    R.md()
    R.md(
        "- `native/inc/doppler/dp_parallel.h` — the SSOT for every claim "
        "below\n"
        "- [Worker threads](../../../../../docs/design/dp-parallel.md) — why "
        "two primitives, what they cost, and when a split is worth it\n"
        "- `native/tests/test_dp_parallel.c` and "
        "`native/tests/test_dp_parallel_faults.c` — the C pins\n"
        "- `native/validation/dp_parallel_rod.c` — the runs below"
    )
    R.md()
    R.md("### Claim coverage — the header's prose claims")
    R.md()
    R.md(
        "*Pin* is the C test that asserts the claim; *red under* a break of "
        "the code that turned it red; *here* the section that measures it. "
        f"This inventory is what found {R.ref('header_claims_untested')}."
    )
    R.md()
    t, f = "`test_dp_parallel.c`", "`test_dp_parallel_faults.c`"
    R.table(
        ["#", "claim in the header", "pin", "red under", "here"],
        [
            [
                "C1",
                "every index runs once, by one worker",
                t,
                "cursor starts at 1",
                "§2.1",
            ],
            [
                "C2",
                "returns only when all `n` are done",
                t,
                "no wait for the helpers",
                "§2.1",
            ],
            [
                "C3",
                "the serial loop's bytes, when an item writes only its own",
                t,
                "cursor starts at 1",
                "§2.1",
            ],
            [
                "C4",
                "at most min(threads, n) workers, the caller one of them",
                f"{t}, {f}",
                "the resolver ignores its cap; the caller does not drain",
                "§2.1",
            ],
            [
                "C5",
                "`n` = 0 runs nothing; one item, one thread or a NULL pool "
                "stays on the caller",
                f,
                "a serial run one short",
                "§2.1",
            ],
            [
                "C6",
                "`max_threads <= 0` is every usable core",
                f,
                "the resolver answers 1 for 0",
                "—",
            ],
            [
                "C7",
                "a refused thread leaves fewer workers and loses no item",
                f,
                "the refusal goes unnoticed",
                "—",
            ],
            [
                "C8",
                "a refused allocation runs the range on the caller",
                f,
                "the refusal goes unchecked (the test crashes)",
                "—",
            ],
            [
                "C9",
                "helpers are created once, reused, and joined at destroy",
                f,
                "destroy skips a join",
                "—",
            ],
            [
                "C10",
                "a run signals min(n - 1, helpers) helpers and no other",
                f,
                "a broadcast in place of the signals",
                "—",
            ],
            [
                "C11",
                "a run never waits for a helper that had not started",
                f,
                "the slots are not released (the test hangs, and times out)",
                "—",
            ],
            [
                "C12",
                "`dp_pool_threads()` is the workers granted, and 1 for NULL",
                f,
                "it answers 0 for NULL",
                "—",
            ],
            [
                "C13",
                "a pool is not reentrant",
                f"the caller's duty ({R.ref('not_reentrant')})",
                "—",
                "—",
            ],
        ],
    )
    R.md()

    not_covered()
    characterise(d)
    review(d)
    limits(d)

    R.executive(
        "The worker-thread primitives",
        [
            "**A parallel run gives the serial loop's bytes.** Every index "
            "runs once, at every thread and item count tried, as long as an "
            "item writes only what belongs to it.",
            "**Nothing outlives the call.** When a run returns, no item is "
            "still running, so a caller may free what the items used.",
            "**It uses no more threads than it was given or has items for**, "
            "the calling thread included, and a run of one worker never "
            "leaves the calling thread.",
            "**Losing a thread costs speed and not results** "
            f"({R.ref('degrade_paths_in_c')}).",
            "**Whether a split pays is a question for your machine**: "
            "`validate_dp_parallel_rod` answers it, and no time here is a "
            f"promise ({R.ref('times_not_asserted')}).",
        ],
    )
    R.summary(
        "\n- The runs behind §2 are `validate_dp_parallel_rod --check "
        "--emit`; the pins are `native/tests/test_dp_parallel.c` and "
        "`native/tests/test_dp_parallel_faults.c`."
    )
    if write:
        R.emit(HERE / "results.md")
    return R


if __name__ == "__main__":
    sys.exit(cli(build, HERE))
