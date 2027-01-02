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
    R.md()
    R.md("### 2.5 The first value on or after a multiple, and a state")
    R.md()
    R.table(
        [
            "blocks",
            "event",
            "events",
            "worked out",
            "records on `next`",
            "wrong",
            "records of the state",
            "wrong",
        ],
        [
            [
                _cut(r),
                f"every {'2,750' if r['event'] == 'epoch' else '3,701'}",
                f"{r['events']:,.0f}",
                f"{r['worked_out']:,.0f}",
                f"{r['next']:,.0f}",
                f"{r['next_wrong']:.0f}",
                f"{r['state']:.0f}",
                f"{r['state_wrong']:.0f}",
            ]
            for r in d["asked"]
        ],
    )
    R.md(
        "The same two events, and an object that asks before each one whether "
        "it is wanted (`dp_tlm_event_due()`) and passes NaN where it is not. "
        "Both probes are held against a second context that has every event. "
        "A state has a record for each change and one on the last sample."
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
    R.md("### 2.6 The objects that place their events")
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


def measure_flags() -> list[dict]:
    """What each object's flags wrote, against the same at every event."""
    return [
        {
            "object": name,
            "flag": flag.removeprefix("p."),
            "events": int(every.size),
            "records": int(got.size),
            "wrong": _placed.flags_wrong(got, every),
        }
        for name, (signal, make) in _placed.FLAGGED.items()
        for flag, (got, every) in _placed.flags(make, signal()).items()
    ]


def characterise_flags(rows) -> None:
    R.md()
    R.md(
        "The flags and states of these objects, and of an "
        "`AsyncDsssReceiver` over its parts, as attached and with their "
        "decimation set to 1:"
    )
    R.md()
    R.table(
        ["object", "flag", "events", "records as attached", "wrong"],
        [
            [
                r["object"],
                f"`{r['flag']}`",
                f"{r['events']:,}",
                str(r["records"]),
                str(r["wrong"]),
            ]
            for r in rows
        ],
    )
    R.md(
        "As attached a flag has its first value and each change, on the "
        "sample it has at every event."
    )


def measure_values() -> list[dict]:
    """A value put on change, beside others on next."""
    rows = []
    for name, (signal, make) in _placed.FLAGGED.items():
        values, due, wrong = _placed.values_on_change(make, signal())
        rows.append(
            {"object": name, "values": values, "records": due, "wrong": wrong}
        )
    return rows


def characterise_values(rows) -> None:
    R.md()
    R.md(
        "Their other values, every second one put on `change` with the rest "
        "on `next`, a row each 1,000 samples, and then the other way around, "
        "against the same at every event:"
    )
    R.md()
    R.table(
        ["object", "values", "records to be written", "wrong"],
        [
            [
                r["object"],
                str(r["values"]),
                f"{r['records']:,}",
                str(r["wrong"]),
            ]
            for r in rows
        ],
    )


def measure_drops() -> list[dict]:
    """What a ring that nobody reads counts as dropped."""
    rows = []
    for name, (signal, make) in _placed.FLAGGED.items():
        every, kept, dropped = _placed.drops(make, signal())
        rows.append(
            {
                "object": name,
                "changes": every,
                "records": kept,
                "dropped": dropped,
            }
        )
    return rows


def characterise_drops(rows) -> None:
    R.md()
    R.md(
        "All of their values put on `change`, into a ring of 64 records that "
        "nobody reads. A change that finds no room is tried again at each "
        "event, and is one drop:"
    )
    R.md()
    R.table(
        ["object", "changes", "records in the ring", "dropped"],
        [
            [
                r["object"],
                f"{r['changes']:,}",
                str(r["records"]),
                f"{r['dropped']:,}",
            ]
            for r in rows
        ],
    )


def characterise_cost() -> None:
    R.md()
    R.md("### 2.7 What watching costs")
    R.md()
    R.table(
        [
            "object",
            "every event",
            "`last`, 10,000",
            "`next`, 10,000",
            "`next`, 1.1 M",
        ],
        [
            [
                "`SymbolSync`, 4 a symbol",
                "18.4 to 21.6",
                "3.8 to 8.4",
                "0.0 to 0.1",
                "0.0 to 0.1",
            ],
            [
                "`SymbolSync`, 8 a symbol",
                "12.8 to 21.6",
                "3.2 to 5.8",
                "0.1 to 0.2",
                "0.0",
            ],
            [
                "`RateSync`",
                "19.1 to 22.5",
                "3.8 to 5.2",
                "0.0 to 0.5",
                "0.0 to 0.1",
            ],
            [
                "`MpskReceiver`",
                "12.2 to 14.9",
                "4.2 to 9.4",
                "0.1 to 0.8",
                "0.0 to 0.7",
            ],
            [
                "`MpskReceiverR`, real input",
                "11.3 to 13.6",
                "2.4 to 7.0",
                "0.2 to 0.5",
                "0.1 to 0.2",
            ],
            [
                "`Costas`",
                "5.5 to 10.2",
                "2.2 to 5.0",
                "0.5 to 0.9",
                "0.0 to 0.1",
            ],
            ["`Dll`", "6.0 to 7.2", "2.5 to 3.2", "0.6 to 0.7", "0.0 to 0.1"],
            [
                "`Despreader`",
                "3.2 to 4.2",
                "1.3 to 2.1",
                "0.5 to 0.8",
                "0.0 to 0.1",
            ],
            [
                "`AsyncDsssReceiver`, 415.1-B-1 at 2.2 GHz",
                "8.1 to 11.4",
                "7.0 to 10.9",
                "5.2 to 7.1",
                "1.8 to 2.6",
            ],
            [
                "`AsyncDsssReceiver`, 415.1-B-1 at 2.8 GHz",
                "9.2 to 12.6",
                "8.0 to 12.1",
                "5.4 to 7.3",
                "2.0 to 3.0",
            ],
            [
                "`AsyncDsssPool`, one receiver, 415.1-B-1 at 2.8 GHz",
                "9.5 to 12.8",
                "8.0 to 11.8",
                "5.6 to 7.8",
                "2.0 to 3.1",
            ],
            [
                "the same, four receivers on one worker",
                "8.9 to 12.2",
                "7.4 to 11.2",
                "5.0 to 6.8",
                "2.1 to 3.3",
            ],
            [
                "the same, four receivers on four workers",
                "10.8 to 14.2",
                "8.3 to 11.6",
                "6.2 to 8.1",
                "2.4 to 3.2",
            ],
        ],
    )
    R.md(
        "Percent fewer input samples a second, quoted and not measured by "
        "this run: a time depends on the machine. Every probe is attached "
        "and the records are read after each block of 65,536. The ranges "
        "are over GCC and Clang, portable and native, on an AMD Ryzen AI 9 "
        "465, a core for each worker; those of the pools are also over three "
        "machines. Each figure is the median of eight links with the "
        "library's parts in another order. On `next` at 1.1 M samples the "
        "limit is 3.2 for a receiver and 3.3 for a pool, whatever its size "
        "and its number of workers. "
        "`build/native/validation/validate_dp_tlm_cost` prints the figures "
        "of a build, from `native/validation/dp_tlm_cost.c`."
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
        "Telemetry carries the place an object gives it. §2.6 measures the "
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
    for r in d["asked"]:
        R.limit(
            r["next"] > 100
            and r["next_wrong"] == 0
            and r["worked_out"] == r["next"] < r["events"] / 2
            and r["dropped"] == 0,
            f"blocks {_cut(r)}, {r['event']}s: `next` is the first value on "
            "or after each multiple, and no other event is worked out",
        )
        R.limit(
            r["state"] > 10 and r["state_wrong"] == 0,
            f"blocks {_cut(r)}, {r['event']}s: a state has a record for each "
            "change, on its sample, and one at the end",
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
    for name in _placed.FLAGGED:
        rows = [r for r in d["flags"] if r["object"] == name]
        R.limit(
            len(rows) > 0
            and all(r["wrong"] == 0 and r["records"] > 0 for r in rows)
            and max(r["records"] for r in rows) > 1
            and sum(r["records"] for r in rows)
            < sum(r["events"] for r in rows) / 2,
            f"{name}: a flag is recorded at its first value and at each "
            "change, not at every event",
        )
    for r in d["values"]:
        R.limit(
            r["values"] > 0 and r["records"] > 100 and r["wrong"] == 0,
            f"{r['object']}: a value put on `change` has a record for each "
            "change, also while the others are on `next`",
        )
    for r in d["drops"]:
        R.limit(
            r["dropped"] > 100 and r["records"] + r["dropped"] == r["changes"],
            f"{r['object']}: a change that finds no room is one drop, however "
            "often it is tried again",
        )


def build(write: bool = True) -> Report:
    d = harness_blocks(HARNESS, "dp_tlm", ROOT, ("--check", "--emit"))
    d["parts"] = measure_parts()
    d["flags"] = measure_flags()
    d["values"] = measure_values()
    d["drops"] = measure_drops()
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
        "This report certifies where a record says its event was, and "
        "what a full ring drops. The rest of the ring and the registry are "
        "held by the C tests alone."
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
                "§2.6's C tests",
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
                "§2.6, each one's C test",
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
            [
                "C18",
                "`next` records the first value on or after each multiple, "
                "and `dp_tlm_event_due()` says before an event that nobody "
                "wants it",
                "§2.5, C test",
            ],
            [
                "C19",
                "a probe registered by `dp_tlm_probe_state()` has a record "
                "when it changes, whatever its decimation, and at a flush",
                "§2.5, C test",
            ],
            [
                "C20",
                "in the headers of `Dll`, `Costas`, `CarrierNda`, "
                "`RateSync`, `SymbolSync`, `MpskReceiver`, `Despreader` and "
                "`AsyncDsssReceiver`: a flag is recorded when it changes, "
                "not at every event",
                "§2.6, Python test",
            ],
            [
                "C21",
                "a value other than a state, put on `change`, makes every "
                "event due, so that none of its changes is lost",
                "§2.6, each object's C test",
            ],
            [
                "C22",
                "a change that finds the ring full is one drop, however "
                "often it is tried again, and the probe is written at the "
                "next event that finds room, or at a flush",
                "§2.6, C test, `full_ring()`",
            ],
        ],
    )
    characterise(d)
    characterise_parts(d["parts"])
    characterise_flags(d["flags"])
    characterise_values(d["values"])
    characterise_drops(d["drops"])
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
            "**Telemetry on `next` has nothing worked out that nobody reads, "
            "and a state's record says when it changed** (§2.5).",
            "**Nine objects place their own events**, on the sample and in "
            "any blocks (§2.6).",
            "**A probe on the block enable is only as fine as its block** "
            f"({R.ref('block_probes_are_coarse')}).",
        ],
    )
    R.summary(
        "\n- Measurements: `data/placing.csv`, `data/jumps.csv`, "
        "`data/thinning.csv`, `data/cadence.csv`, "
        "`data/asked.csv`, `data/parts.csv`, `data/flags.csv`, "
        "`data/values.csv`, `data/drops.csv`"
    )
    if write:
        R.emit(HERE / "results.md")
    return R


if __name__ == "__main__":
    sys.exit(cli(build, HERE))
