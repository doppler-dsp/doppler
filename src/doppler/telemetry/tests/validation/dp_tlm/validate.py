"""Telemetry's clock -- certification evidence.

Run directly to regenerate ``results.md`` and the CSVs:

    uv run python src/doppler/telemetry/tests/validation/dp_tlm/validate.py

``--check`` re-renders in memory and diffs against the committed bytes. Every
limit is asserted by ``src/doppler/telemetry/tests/test_validation_limits.py``.

C measures and Python renders: an event is placed by an object's own C, so
``native/validation/dp_tlm_clock.c`` is a small instrumented object, and the
samples it reports are held against integer arithmetic.
"""

from __future__ import annotations

import csv
import sys
from pathlib import Path

from doppler.telemetry.tests import _placed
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
        "The harness's object has an event every 2,753 input samples, a "
        "period that divides none of the blocks below, and reports each one "
        "on the sample that brought it."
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
        "An error of 0 is a record on the very sample that brought the event. "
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
            "wrong",
            "wrong, object not told",
        ],
        [
            [
                f"{r['every']:,.0f}",
                f"{r['events']:.0f}",
                f"{r['wrong']:.0f}",
                f"{r['untold_wrong']:.0f}",
            ]
            for r in d["jumps"]
        ],
    )
    R.md(
        "The caller gives the index once after each gap, and the object "
        "counts on from it over the blocks that follow. *Not told* is the "
        "same object without that call: its count runs on over the gap."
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


def measure_parts() -> list[dict]:
    """Where each instrumented object says its events were."""
    rows = []
    for name, (signal, make) in _placed.OBJECTS.items():
        x = signal()
        recs, push = _placed.run(make, x, 1)
        off = _placed.lateness(recs, push)
        differ, coarse = 0, 0
        for size in (1_000, 4_096, "random", _placed.N):
            got, began = _placed.run(make, x, size)
            differ += not _placed.same(name, got, recs)
            block = _placed.lateness(got, began)
            coarse = max(coarse, int(abs(block).max()))
        rows.append(
            {
                "part": name,
                "records": int(recs.size),
                "worst": int(abs(off).max()),
                "differ": differ,
                "block_worst": coarse,
            }
        )
    return rows


def characterise_parts(rows) -> None:
    R.md()
    R.md("### 2.5 The objects that place their events")
    R.md()
    R.table(
        [
            "object",
            "records",
            "worst error, samples",
            "of four other cuts, differ",
            "worst error by the block's index",
        ],
        [
            [
                r["part"],
                f"{r['records']:,}",
                str(r["worst"]),
                str(r["differ"]),
                f"{r['block_worst']:,}",
            ]
            for r in rows
        ],
    )
    R.md(
        f"Each object runs on {_placed.N:,} samples of a signal it is made "
        "for, one sample at a time. The push after which a record is there "
        "is the sample its event was observed on. "
        "The same signal is then cut into blocks of 1,000, of "
        "4,096, of random sizes and into one, and the records compared byte "
        "for byte. The `Despreader`'s values are compared to 0.001: its "
        "carrier mix moves its last bits with the cut."
    )


def characterise_cost() -> None:
    R.md()
    R.md("### 2.6 What watching costs")
    R.md()
    R.table(
        [
            "object",
            "samples a symbol",
            "unwatched before",
            "unwatched",
            "every event",
            "every 10th",
            "cadence of 10,000",
        ],
        [
            ["`SymbolSync`", "4", "177.5", "178.7", "138.7", "169.4", "174.9"],
            ["`SymbolSync`", "8", "336.0", "332.6", "261.9", "315.1", "326.5"],
            ["`RateSync`", "4", "66.8", "64.6", "55.6", "62.5", "62.4"],
            ["`MpskReceiver`", "8", "41.7", "42.0", "37.7", "40.5", "40.6"],
            [
                "`MpskReceiverR`, real input",
                "16",
                "65.4",
                "64.6",
                "59.2",
                "63.6",
                "64.2",
            ],
            [
                "`Costas`",
                "124",
                "773.8",
                "1125.5",
                "1040.3",
                "1091.1",
                "1108.2",
            ],
            ["`Dll`", "124", "622.9", "620.7", "593.1", "609.5", "614.3"],
            [
                "`Despreader`",
                "124",
                "184.6",
                "184.6",
                "180.2",
                "184.0",
                "184.9",
            ],
            [
                "`AsyncDsssReceiver`, 415.1-B-1 at 2.2 GHz",
                "3,667",
                "—",
                "576.7",
                "522.8",
                "547.4",
                "537.0",
            ],
            [
                "`AsyncDsssReceiver`, 415.1-B-1 at 2.8 GHz",
                "3,667",
                "—",
                "565.3",
                "506.3",
                "532.3",
                "520.1",
            ],
        ],
    )
    R.md(
        "Input MSa/s, quoted and not measured by this run: a time depends on "
        "the machine. One x86-64 machine's, with every probe attached and the "
        "records read after each block of 65,536, the better of two runs. "
        "`validate_dp_tlm_cost` prints them, from "
        "`native/validation/dp_tlm_cost.c`. *Before* is the same program "
        "built against `ccd16e046`, which gave a record its block's index; "
        "the receiver has none."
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
        "observed_not_sent",
        "BY DESIGN",
        "**A record says when its event was observed, not when it was "
        "sent.** Behind a decimation a symbol is there up to one decimation "
        "less one input after its strobe, always the same way for the same "
        "input, whatever the blocks. A pipeline's delay is the caller's to "
        "take off.",
    )
    R.find(
        "the_object_places_the_event",
        "BY DESIGN",
        "Telemetry carries the place an object gives it. §2.5 measures the "
        "objects that give one; the others report on their block.",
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
            "on the sample that brought the event, and the cut leaves no "
            "trace",
        )
    R.limit(
        all(
            r["block_worst"] > 100
            and (r["cut"] == "whole" or r["block_differ"] > 0)
            for r in d["placing"]
            if r["cut"] != "one sample"
        ),
        "the measurement can tell: the block's own index fails both",
    )
    for r in d["jumps"]:
        R.limit(
            r["events"] > 100 and r["wrong"] == 0 and r["untold_wrong"] > 0,
            f"samples lost every {r['every']:,.0f}: every event has its own "
            "stretch's numbering, given once at the gap",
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
    for r in d["parts"]:
        R.limit(
            r["records"] > 100
            and r["worst"] == 0
            and r["differ"] == 0
            and r["block_worst"] > 100,
            f"{r['part']}: a record is on the sample that brought it, in any "
            "blocks",
        )


def build(write: bool = True) -> Report:
    d = harness_blocks(HARNESS, "dp_tlm", ROOT, ("--check", "--emit"))
    d["parts"] = measure_parts()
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
                "a record's `n` is the input sample its event was observed "
                "on, at any input index",
                "§2.1",
            ],
            ["C2", "`n` does not depend on the blocks", "§2.1"],
            ["C3", "an index given once numbers every block after it", "§2.2"],
            [
                "C4",
                "one write of an event's values is an emit for each",
                "C test",
            ],
            ["C5", "one decimation keeps the same events", "§2.3, C test"],
            [
                "C6",
                "a probe whose enable has no event yet reports at the "
                "block's index",
                "C test",
            ],
            ["C7", "a second attach starts the events over", "C test"],
            [
                "C8",
                "a part on its owner's enable reports at the owner's sample",
                "§2.5's C tests",
            ],
            ["C9", "`dp_tlm_hold()` enlarges a lossless ring", "C test"],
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
            [
                "C15",
                "in the headers of `Dll`, `Costas`, `CarrierNda`, "
                "`RateSync`, "
                "`SymbolSync`, `MpskReceiver`, `Correlator`, "
                "`CarrierAcquisition` and `Despreader`: a record's `n` is "
                "the input sample of its event, whatever the blocks",
                "§2.5, each one's C test",
            ],
            [
                "C16",
                "a part an owner runs writes its events on the samples the "
                "owner gave its block, in order or by a map "
                "(`dp_tlm_event_block()`)",
                "C test",
            ],
            [
                "C17",
                "one context holds an `AsyncDsssPool` of 16 receivers with "
                "every probe (`DP_TLM_MAX_PROBES`, `DP_TLM_MAX_ENABLES`)",
                "C test, `_test_telemetry_the_largest_pool_fits`",
            ],
        ],
    )
    characterise(d)
    characterise_parts(d["parts"])
    characterise_cost()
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
            "`native/validation/dp_tlm_clock.c`'s, and those of the objects "
            "`tests/_placed.py`'s."
        ),
        takeaways=[
            "**A record says on which input sample its event was "
            "observed**, however the input was cut into blocks (§2.1).",
            "**Lost samples do not move other events** (§2.2): one index "
            "after the gap is enough.",
            "**Probes of different events share the rows of one cadence**, "
            "and each cell is what its sampler says of the window (§2.4).",
            "**Nine objects place their own events**, on the sample and in "
            "any blocks (§2.5).",
            "**A probe on the block enable is only as fine as its block** "
            f"({R.ref('block_probes_are_coarse')}).",
        ],
    )
    R.summary(
        "\n- Measurements: `data/placing.csv`, `data/jumps.csv`, "
        "`data/thinning.csv`, `data/cadence.csv`, `data/parts.csv`"
    )
    if write:
        R.emit(HERE / "results.md")
    return R


if __name__ == "__main__":
    sys.exit(cli(build, HERE))
