"""Telemetry's clock -- certification evidence.

Run directly to regenerate ``results.md`` and the CSVs:

    uv run python src/doppler/telemetry/tests/validation/dp_tlm/validate.py

``--check`` re-renders in memory and diffs against the committed bytes. Every
limit is asserted by ``src/doppler/telemetry/tests/test_validation_limits.py``.

C measures and Python renders: an event is placed by an object's own C, so
``native/validation/dp_tlm_clock.c`` is a small instrumented object, and the
places it reports are held against integer arithmetic.
"""

from __future__ import annotations

import csv
import sys
from pathlib import Path

from doppler.tests._repo import build_dir, exe, repo_root
from doppler.tests._validation_common import Report, cli, harness_blocks

HERE = Path(__file__).resolve().parent
ROOT = repo_root(__file__)
HARNESS = exe(build_dir(__file__) / "native/validation/validate_dp_tlm_clock")

R = Report()


def _start(row) -> str:
    return "0" if row["base"] == 0 else "2^37 + 12345"


def _cut(row) -> str:
    cut = row["cut"]
    return cut if isinstance(cut, str) else f"{cut:,.0f}"


def characterise(d) -> None:
    R.md("## 2. Characterisation")
    R.md()
    R.md(
        "The harness's object has an event every 2,750 and a bit input "
        "samples, known exactly in 1/2^32 of a sample. It reports each one "
        "6,000 samples later, as a receiver reports a symbol that its "
        "filters held, through a part that runs at half the input's rate."
    )
    R.md()
    R.md("### 2.1 One input, cut into blocks five ways")
    R.md()
    R.table(
        [
            "blocks",
            "input starts at",
            "every",
            "events",
            "worst error, samples",
            "by the block's index",
            "records that differ",
        ],
        [
            [
                _cut(r),
                _start(r),
                f"{r['decim']:.0f}",
                f"{r['events']:.0f}",
                f"{r['worst']:.0f}",
                f"{r['block_worst']:,.0f}",
                f"{r['differ']:.0f}",
            ]
            for r in d["placing"]
        ],
    )
    R.md(
        "An error of 0 is a record on the very sample that holds the event. "
        "The last column compares records byte for byte with the uncut run's. "
        "*By the block's index* is the same event reported on the block "
        "enable, which says only which block reported it."
    )
    R.md()
    R.md("### 2.2 Samples lost on the way in")
    R.md()
    R.table(
        [
            "777 lost every",
            "events",
            "jumps behind",
            "unplaced",
            "placed wrong",
            "wrong by the block's own numbering",
        ],
        [
            [
                f"{r['every']:,.0f}",
                f"{r['events']:.0f}",
                f"{r['behind']:.0f}",
                f"{r['unplaced']:.0f}",
                f"{r['wrong']:.0f}",
                f"{r['naive_wrong']:.0f}",
            ]
            for r in d["jumps"]
        ],
    )
    R.md(
        "*Jumps behind* is how many whole gaps lie between an event and its "
        "report. The count keeps the last 64 stretches of input."
    )
    R.md()
    R.md("### 2.3 Two probes, one silent now and then, both every 8th")
    R.md()
    t = d["thinning"][0]
    R.table(
        ["counts", "records kept", "of events the other probe kept too"],
        [
            [
                "the events",
                f"{t['kept']:.0f}",
                f"{t['shared']:.0f}",
            ],
            [
                "its own reports",
                f"{t['own_kept']:.0f}",
                f"{t['own_shared']:.0f}",
            ],
        ],
    )

    R.md()
    R.md("### 2.4 A cadence of 10,000 samples")
    R.md()
    rows = d["cadence"]
    R.table(
        ["event", "sampler", "windows", "empty", "wrong, any of five cuts"],
        [
            [
                f"every {'2,750' if r['event'] == 'epoch' else '3,701'}",
                str(r["sampler"]),
                f"{r['windows']:.0f}",
                f"{r['empty']:.0f}",
                f"{sum(q['wrong'] for q in _alike(rows, r)):.0f}",
            ]
            for r in rows
            if r["cut"] == "whole"
        ],
    )
    R.md(
        "Each window's record is held against the same figure worked out from "
        "a probe beside it that keeps every event. The second event is "
        "silent for a quarter of the run, which leaves its windows empty."
    )


def _alike(rows, r) -> list:
    """The same event and sampler, over every way the input was cut."""
    return [
        q
        for q in rows
        if (q["event"], q["sampler"]) == (r["event"], r["sampler"])
    ]


def review() -> None:
    R.md("## 3. Review")
    R.md()
    R.find(
        "block_probes_are_coarse",
        "BY DESIGN",
        "**A probe on the block enable says only which block it was reported "
        "in** (§2.1). It is for a value nothing places finer.",
    )
    R.find(
        "old_events_lose_their_place",
        "BY DESIGN",
        "**An event from before the last 64 stretches is unplaced** (§2.2). "
        "The list is fixed so that nothing allocates inside a call.",
    )
    R.find(
        "the_object_places_the_event",
        "BY DESIGN",
        "Telemetry carries the place an object gives it. Whether a receiver "
        "gives the right one is measured in that receiver's own report.",
    )


def limits(d) -> None:
    R.md("## 4. Limits")
    R.md()
    R.md("Claims a caller may rely on, asserted by this run.")
    R.md()
    for r in d["placing"]:
        R.limit(
            r["events"] > 100
            and r["worst"] == 0
            and r["differ"] == 0
            and r["dropped"] == 0,
            f"blocks {_cut(r)}, from {_start(r)}, every {r['decim']:.0f}: "
            "on the sample that holds the event, and the cut leaves no trace",
        )
    R.limit(
        all(r["block_worst"] > 100 for r in d["placing"])
        and all(r["block_differ"] > 0 for r in d["placing"][1:5]),
        "the measurement can tell: the block's own index fails both",
    )
    for r in d["jumps"]:
        kept = r["behind"] < 64
        R.limit(
            r["wrong"] == 0
            and r["naive_wrong"] > 0
            and r["unplaced"] == (0 if kept else r["events"]),
            f"samples lost every {r['every']:,.0f}: "
            + (
                "every event keeps its own sample's numbering"
                if kept
                else "an event behind more jumps than are kept is unplaced"
            ),
        )
    t = d["thinning"][0]
    R.limit(
        t["shared"] == t["kept"] > 100 and t["own_shared"] < t["own_kept"] / 2,
        "probes of one enable at one decimation keep the same events",
    )
    rows = d["cadence"]
    for r in rows:
        if r["cut"] != "whole":
            continue
        same = _alike(rows, r)
        R.limit(
            len(same) == 5
            and r["windows"] > 100
            and all(
                q["wrong"] == 0
                and q["dropped"] == 0
                and q["windows"] == r["windows"]
                for q in same
            )
            and (r["empty"] > 10) == (r["event"] == "symbol"),
            f"a cadence, {r['event']}s, {r['sampler']}: each window is what "
            "its events say, in any blocks, and one without events is empty",
        )


def build(write: bool = True) -> Report:
    d = harness_blocks(HARNESS, "dp_tlm", ROOT, ("--check", "--emit"))
    R.md("# Telemetry — certification evidence")
    R.md()
    R.md("## 1. The object")
    R.md()
    R.md(
        "`dp_tlm`, its `Telemetry` class and the enables its probes report "
        "on. Design and API, not restated here:"
    )
    R.md()
    R.md(
        "- `native/inc/doppler/dp_tlm/dp_tlm_core.h` — every claim below\n"
        "- `native/tests/dp_tlm/test_dp_tlm_core.c` — the C tests\n"
        "- [Telemetry](../../../../../../docs/design/telemetry.md) — why it "
        "is this way\n"
        "- `native/validation/dp_tlm_clock.c` — the measurements below"
    )
    R.md()
    R.md(
        "This report certifies where a record says its event was. The ring, "
        "the registry and the drop counts are held by the C tests alone."
    )
    R.md()
    R.table(
        ["#", "claim in the header", "held by"],
        [
            [
                "C1",
                "a record's `n` is the input sample that holds the event, "
                "at any input index",
                "§2.1",
            ],
            ["C2", "the place does not depend on the blocks", "§2.1"],
            ["C3", "a jump in the input moves no other event", "§2.2"],
            ["C4", "an event too old to place is unplaced", "§2.2, C test"],
            ["C5", "one decimation keeps the same events", "§2.3, C test"],
            [
                "C6",
                "carries run in order; an unplaced event skips them",
                "C test",
            ],
            ["C7", "a second attach replaces the carries", "C test"],
            [
                "C8",
                "an event before the caller's sample 0 is unplaced",
                "C test",
            ],
            ["C9", "`dp_tlm_hold()` enlarges a lossless ring", "§2.1, C test"],
            [
                "C10",
                "on a cadence each record is at a multiple, whatever the "
                "event, and says what its sampler promises",
                "§2.4, C test",
            ],
            [
                "C11",
                "a jump over many multiples writes one record, a jump back "
                "drops the open window",
                "C test",
            ],
            [
                "C12",
                "`dp_tlm_flush()` writes what the input has reached, no more",
                "C test",
            ],
            ["C13", "an event is stamped through its own block", "C test"],
            [
                "C14",
                "an object's own event can be named and placed (an AGC's)",
                "C test",
            ],
        ],
    )
    characterise(d)
    if write:
        (HERE / "data").mkdir(exist_ok=True)
        for name, rows in d.items():
            with (HERE / "data" / f"{name}.csv").open("w", newline="") as fh:
                w = csv.DictWriter(fh, fieldnames=list(rows[0]))
                w.writeheader()
                w.writerows(rows)
    review()
    limits(d)
    R.executive(
        "Telemetry",
        source=(
            "Generated by `validate.py` in this folder. The measurements are "
            "`native/validation/dp_tlm_clock.c`'s."
        ),
        takeaways=[
            "**A record says where its event was, not when it was "
            "reported**, to the input sample, however the input was cut into "
            "blocks (§2.1).",
            "**Lost samples do not move other events** (§2.2). An event "
            "behind more than the last 64 stretches says it has no place.",
            "**Probes of different events share the rows of one cadence**, "
            "and each cell is what its sampler says of the window (§2.4).",
            "**A probe on the block enable is only as fine as its block** "
            f"({R.ref('block_probes_are_coarse')}).",
        ],
    )
    R.summary(
        "\n- Measurements: `data/placing.csv`, `data/jumps.csv`, "
        "`data/thinning.csv`, `data/cadence.csv`"
    )
    if write:
        R.emit(HERE / "results.md")
    return R


if __name__ == "__main__":
    sys.exit(cli(build, HERE))
