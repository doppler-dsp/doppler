"""A telemetry capture and its table -- certification evidence.

Run directly to regenerate ``results.md`` and the CSV:

    uv run python \\
        src/doppler/telemetry/tests/validation/dp_tlm_capture/validate.py

``--check`` re-renders in memory and diffs against the committed bytes. Every
limit is asserted by ``src/doppler/telemetry/tests/test_validation_limits.py``.

Seeded events go into a capture. The table it should write is worked out here
from the events alone, by the header's rules, and never from the capture.
"""

from __future__ import annotations

import csv
import sys
import tempfile
from pathlib import Path

import numpy as np

from doppler.telemetry import Capture, MemoryCapture, Telemetry
from doppler.tests._validation_common import Report, cli
from doppler.wfm import SampleClock

HERE = Path(__file__).resolve().parent
R = Report()

#: One block of input; a block is where an event of these probes is.
BLOCK = 64
#: The cadence, which no block length divides: windows end inside blocks.
EVERY = 1000
#: Blocks of input. A staging buffer holds eight blocks' bound, so both runs
#: hand buffers over, the long one thousands of times.
RUNS = {"short": 400, "long": 120_000}
SEEDS = (1, 2, 3, 4)


def _events(seed: int, blocks: int) -> list[tuple[int, str, float]]:
    """Events as (sample, probe, value), in the order they are reported.

    ``rx.state`` is silent for the middle third, as a lost signal's is, and
    ``rx.hit`` reports twice in some blocks.
    """
    rng = np.random.default_rng(seed)
    pick = rng.random((blocks, 3))
    value = rng.normal(size=(blocks, 4)) * 10.0 ** rng.integers(
        -30, 30, size=(blocks, 4)
    )
    out = []
    for b in range(blocks):
        n = b * BLOCK
        if pick[b, 0] < 0.2 and not blocks // 3 < b < 2 * blocks // 3:
            out.append((n, "rx.state", float(value[b, 0])))
        if pick[b, 1] < 0.02:
            out.append((n, "rx.err", float(value[b, 1])))
        if pick[b, 2] < 0.05:
            out.append((n, "rx.hit", float(value[b, 2])))
        if pick[b, 2] < 0.01:
            out.append((n, "rx.hit", float(value[b, 3])))
    return out


def _capture(events, blocks: int, path: Path | None):
    """The events through a real capture, closed."""
    tlm = Telemetry(1 << 12)
    ids = {p: tlm.probe(p) for p in ("rx.state", "rx.err", "rx.hit")}
    tlm.set_cadence("rx.state", EVERY)
    tlm.set_cadence("rx.err", EVERY, "min,max")
    if path is None:
        cap = MemoryCapture(tlm, BLOCK, None)
    else:
        cap = Capture(tlm, BLOCK, path, None)
    k = 0
    for b in range(blocks):
        tlm.set_now(b * BLOCK)
        while k < len(events) and events[k][0] == b * BLOCK:
            tlm.emit(ids[events[k][1]], events[k][2])
            k += 1
    cap.close()
    return cap


def _records(events, blocks: int) -> dict[str, list[tuple[int, float]]]:
    """What each column has a record of, by the header's rules."""
    end = (blocks - 1) * BLOCK
    out: dict[str, list[tuple[int, float]]] = {
        "rx.state": [],
        "rx.err": [],  # asked for its min and max only: no record of its own
        "rx.hit": [],
        "rx.err.min": [],
        "rx.err.max": [],
    }
    windows: dict[tuple[str, int], list[float]] = {}
    for n, probe, v in events:
        v = float(np.float32(v))
        if probe == "rx.hit":
            out[probe].append((n, v))
        else:
            due = -(-n // EVERY) * EVERY
            windows.setdefault((probe, due), []).append(v)
    for (probe, due), vs in windows.items():
        if due > end:
            continue  # a multiple the input never reached
        if probe == "rx.state":
            out[probe].append((due, vs[-1]))
        else:
            out["rx.err.min"].append((due, min(vs)))
            out["rx.err.max"].append((due, max(vs)))
    return out


def _table(records, held=("rx.state",)) -> list[list[float | None]]:
    """The rows those records make; ``held`` columns keep their value."""
    at: dict[int, dict[str, list[float]]] = {}
    for probe, recs in records.items():
        for n, v in recs:
            at.setdefault(n, {}).setdefault(probe, []).append(v)
    last: dict[str, float] = {}
    rows = []
    for n in sorted(at):
        for k in range(max(len(v) for v in at[n].values())):
            row: list[float | None] = [float(n)]
            for probe in records:
                have = at[n].get(probe, [])
                if k < len(have):
                    last[probe] = have[k]
                    row.append(have[k])
                else:
                    row.append(last.get(probe) if probe in held else None)
            rows.append(row)
    return rows


def _read(path: Path) -> tuple[list[str], list[list[float | None]]]:
    """A written table: its header, and each cell as the float it names."""
    with path.open(newline="", encoding="utf-8") as fh:
        head, *body = list(csv.reader(fh))
    rows: list[list[float | None]] = []
    for r in body:
        cells = [float(np.float32(c)) if c else None for c in r[1:]]
        rows.append([float(int(r[0])), *cells])
    return head, rows


def _wrong(got, want) -> int:
    """Rows that differ, a missing or an extra one counted."""
    return abs(len(got) - len(want)) + sum(g != w for g, w in zip(got, want))


def _refused(path: Path) -> bool:
    try:
        MemoryCapture.load(path)
    except ValueError:
        return True
    return False


def measure(tmp: Path) -> list[dict]:
    out = []
    for run, blocks in RUNS.items():
        for seed in SEEDS if run == "short" else SEEDS[:1]:
            events = _events(seed, blocks)
            records = _records(events, blocks)
            path = tmp / f"{run}{seed}.tlm"
            mem = _capture(events, blocks, None)
            filed = _capture(events, blocks, path)
            back = MemoryCapture.load(path)
            text = []
            for name, cap in (("m", mem), ("f", filed), ("b", back)):
                csv_path = tmp / f"{name}.csv"
                lost = cap.write_csv(csv_path)
                text.append((lost, csv_path.read_bytes()))
            head, got = _read(tmp / "m.csv")
            want = _table(records)
            total = sum(map(len, records.values()))
            a, b = mem.records(mem.count), back.records(back.count)
            out.append(
                {
                    "run": run,
                    "seed": seed,
                    "events": len(events),
                    "records": total,
                    "missing": total - mem.count,
                    "dropped": mem.dropped + filed.dropped,
                    "rows": len(want),
                    "wrong": _wrong(got, want)
                    + (head != ["sample", *records]),
                    "wrong_if_filled": _wrong(
                        got, _table(records, tuple(records))
                    ),
                    "wrong_if_empty": _wrong(got, _table(records, ())),
                    "file_differs": int(text[1] != text[0]),
                    "back_differs": int(text[2] != text[0]),
                    "loaded_differs": int(a.tobytes() != b.tobytes()),
                }
            )
    return out


def early(tmp: Path) -> dict:
    """A table asked for before and after the capture is closed."""
    tlm = Telemetry(1 << 8)
    pid = tlm.probe("rx.hit")
    cap = MemoryCapture(tlm, BLOCK, None)
    tlm.set_now(0)
    tlm.emit(pid, 1.0)
    out = {"open_refused": 0, "closed_refused": 0}
    for key in out:
        try:
            cap.write_csv(tmp / "early.csv")
        except ValueError:
            out[key] = 1
        cap.close()
    return out


def flags(tmp: Path) -> dict:
    """A flag written on its changes, back over its metric's samples."""
    rng = np.random.default_rng(4309)
    count = 20_000
    at = np.cumsum(rng.integers(1, 3 * BLOCK, count))
    # A walk, so that the flag stays for a while on either side.
    metric = np.cumsum(rng.normal(size=count)).astype(np.float32)
    flag = (metric > 0).astype(np.float32)
    tlm = Telemetry(1 << 12)
    a, b = tlm.probe("rx.lock"), tlm.probe("rx.locked")
    tlm.set_cadence("rx.locked", 1, "change")
    with MemoryCapture(tlm, 3 * BLOCK, None) as cap:
        for n, m, f in zip(at.tolist(), metric.tolist(), flag.tolist()):
            tlm.set_now(n)
            tlm.emit(a, m)
            tlm.emit(b, f)
    alone = cap.read_dict()["rx.locked"]
    rows = cap.read_dict(at="rx.lock", index=True)
    path = tmp / "flags.csv"
    cap.write_csv(path)
    text = list(csv.DictReader(path.open(encoding="utf-8")))
    cells = np.array([r["rx.locked"] or "nan" for r in text], np.float32)
    want = [(at, metric), (at, flag)]
    got = [rows["rx.lock"], rows["rx.locked"]]
    return {
        "events": count,
        "changes": int((np.diff(flag) != 0).sum()),
        "written": len(alone),
        "wrong_at": sum(
            int((g[0] != w[0]).sum() + (g[1] != w[1]).sum())
            for g, w in zip(got, want)
        ),
        "wrong_cells": abs(len(cells) - count)
        + int((cells[:count] != flag[: len(cells)]).sum()),
    }


def seconds(tmp: Path) -> dict:
    """Samples drawn over a day at 12 MSa/s, back from the seconds alone."""
    fs = 12e6
    day = int(86400 * fs)
    rng = np.random.default_rng(4164)
    at = np.unique(np.r_[0, 1, day - 1, day, rng.integers(0, day, 2000)])
    tlm = Telemetry(1 << 12)
    a = tlm.probe("rx.a")
    with MemoryCapture(tlm, 1, SampleClock(fs)) as cap:
        for n in at.tolist():
            tlm.set_now(n)
            tlm.emit(a, 1.0)
    path = tmp / "day.csv"
    cap.write_csv(path, seconds=True)
    rows = list(csv.DictReader(path.open(encoding="utf-8")))
    text = np.array([float(r["seconds"]) for r in rows])
    array = cap.read_dict(seconds=True)["rx.a"][0]
    short = np.array([float(f"{t:.9g}") for t in text])
    out = {"samples": len(at)}
    for key, t in (("table", text), ("array", array), ("short", short)):
        out[key] = int((np.round(t * fs).astype(np.int64) != at).sum())
    return out


def damage(tmp: Path) -> dict:
    """A filed capture cut at every byte, and one with bytes to spare."""
    blocks = 400
    path = tmp / "whole.tlm"
    _capture(_events(1, blocks), blocks, path)
    meta = Path(f"{path}-meta").read_bytes()
    raw = path.read_bytes()
    cut = tmp / "cut.tlm"
    side = Path(f"{cut}-meta")
    side.write_bytes(meta)
    out = {"bytes": len(raw), "cuts": len(raw), "refused": 0, "longer": 0}
    for k in range(len(raw)):
        cut.write_bytes(raw[:k])
        out["refused"] += _refused(cut)
    for extra in (1, 16):
        cut.write_bytes(raw + bytes(extra))
        out["longer"] += _refused(cut)
    cut.write_bytes(raw)
    out["whole_refused"] = int(_refused(cut))
    side.write_bytes(b"{}")
    out["other_sidecar_refused"] = int(_refused(cut))
    return out


def build(write: bool = True) -> Report:
    with tempfile.TemporaryDirectory() as d:
        rows = measure(Path(d))
        dmg = damage(Path(d))
        soon = early(Path(d))
        day = seconds(Path(d))
        flag = flags(Path(d))
    R.md("# Telemetry capture — certification evidence")
    R.md()
    R.md("## 1. The object")
    R.md()
    R.md(
        "`dp_tlm_capture`, its `Capture` and `MemoryCapture` classes. Design "
        "and API, not restated here:"
    )
    R.md()
    R.md(
        "- `native/inc/doppler/dp_tlm_capture/dp_tlm_capture_core.h` — every "
        "claim below\n"
        "- `native/tests/dp_tlm_capture/test_dp_tlm_capture_core.c` — the C "
        "tests\n"
        "- [Telemetry](../../../../../../docs/design/telemetry.md) — why it "
        "is this way"
    )
    R.md()
    R.md(
        "This report certifies what a closed capture holds, what it writes "
        "as a table and what a file gives back. Blocks that break the "
        "contract, a failing disk and the writer thread are held by the C "
        "tests alone."
    )
    R.md()
    R.table(
        ["#", "claim in the header", "held by"],
        [
            ["C1", "every record is kept", "§2.1"],
            [
                "C2",
                "closing writes the complete windows of a cadence, and no "
                "other",
                "§2.1, C test",
            ],
            ["C3", "a row for each sample with a record, rising", "§2.1"],
            [
                "C4",
                "a cell is empty without a record, and only `last` on a "
                "cadence holds its value",
                "§2.1, C test",
            ],
            [
                "C5",
                "a second record at one sample has a second row",
                "§2.1, C test",
            ],
            ["C6", "a value reads back to the same float", "§2.1, C test"],
            ["C7", "a file gives back what was captured", "§2.1, C test"],
            ["C8", "a file that is not whole is refused", "§2.2, C test"],
            ["C9", "a table is refused while it is open", "§4, C test"],
            [
                "C10",
                "an event without a place is counted, not a row or pair",
                "C test",
            ],
            [
                "C11",
                "names, enables and delays come back, and names are quoted",
                "C test",
            ],
            [
                "C12",
                "a sample comes back from its `seconds`",
                "§2.3, C test",
            ],
            [
                "C13",
                "with `at` every probe has one value for each record of that "
                "probe, a flag its latest",
                "§2.4, C test",
            ],
        ],
    )
    R.md("## 2. Characterisation")
    R.md()
    R.md("### 2.1 The table, against one worked out from the events")
    R.md()
    R.md(
        f"Blocks of {BLOCK} samples and a cadence of {EVERY:,}. One probe "
        "samples `last` and is silent for the middle third; one has a `min` "
        "and a `max`, and its own column is there and empty; one is on no "
        "cadence and reports twice at times. "
        "Values span sixty decades."
    )
    R.md()
    R.table(
        [
            "run",
            "seed",
            "events",
            "records",
            "missing",
            "rows",
            "wrong",
            "wrong if all held",
            "wrong if none held",
        ],
        [
            [
                r["run"],
                str(r["seed"]),
                f"{r['events']:,}",
                f"{r['records']:,}",
                str(r["missing"]),
                f"{r['rows']:,}",
                str(r["wrong"]),
                f"{r['wrong_if_filled']:,}",
                f"{r['wrong_if_empty']:,}",
            ]
            for r in rows
        ],
    )
    R.md(
        "The last two columns are the same comparison against a table with "
        "the wrong rule for empty cells: they show that it can tell."
    )
    R.md()
    R.md("### 2.2 A file with bytes missing")
    R.md()
    R.table(
        ["file", "tried", "refused"],
        [
            ["cut at each byte", str(dmg["cuts"]), str(dmg["refused"])],
            ["1 and 16 bytes too long", "2", str(dmg["longer"])],
            [
                "whole, sidecar without probes",
                "1",
                str(dmg["other_sidecar_refused"]),
            ],
            ["whole", "1", str(dmg["whole_refused"])],
        ],
    )
    R.md("### 2.3 The sample, back from its seconds")
    R.md()
    R.md(
        f"{day['samples']:,} samples over a day at 12 MSa/s, its first and "
        "last among them. A sample is wrong if `round(seconds * fs)` is "
        "another. The last row is the table's column cut to the nine digits "
        "a value has."
    )
    R.md()
    R.table(
        ["seconds from", "wrong"],
        [
            ["`write_csv(seconds=True)`", str(day["table"])],
            ["`read_dict(seconds=True)`", str(day["array"])],
            ["nine digits", f"{day['short']:,}"],
        ],
    )
    if write:
        (HERE / "data").mkdir(exist_ok=True)
        with (HERE / "data" / "table.csv").open("w", newline="") as fh:
            w = csv.DictWriter(fh, fieldnames=list(rows[0]))
            w.writeheader()
            w.writerows(rows)
    R.md("### 2.4 A flag over its metric")
    R.md()
    R.table(
        [
            "events",
            "changes of the flag",
            "records of it",
            "wrong, read `at` its metric",
            "wrong cells in the table",
        ],
        [[f"{v:,}" for v in flag.values()]],
    )
    R.md(
        "The metric has a record at every event, the flag one at its first "
        "value, one for each change and one at the end. Values and samples "
        "are held against the events."
    )
    R.md()
    R.md("## 3. Review")
    R.md()
    R.find(
        "held_after_release",
        "BY DESIGN",
        "**A held value stays in its column after a signal is gone** (§2.1). "
        "The object's state or lock probe is the column that tells.",
    )
    R.md("## 4. Limits")
    R.md()
    R.md("Claims a caller may rely on, asserted by this run.")
    R.md()
    for r in rows:
        who = f"{r['run']} run, seed {r['seed']}"
        R.limit(
            r["records"] > 30 and r["missing"] == 0 and r["dropped"] == 0,
            f"{who}: no record is missing",
        )
        R.limit(
            r["wrong"] == 0
            and r["wrong_if_filled"] > 0
            and r["wrong_if_empty"] > 0,
            f"{who}: every row and cell is what the events say",
        )
        R.limit(
            r["file_differs"] == r["back_differs"] == r["loaded_differs"] == 0,
            f"{who}: memory, the file and the file read back agree",
        )
    R.limit(
        dmg["cuts"] > 100 and dmg["refused"] == dmg["cuts"],
        "a file cut at any byte is refused",
    )
    R.limit(dmg["longer"] == 2, "a file with bytes too many is refused")
    R.limit(
        dmg["other_sidecar_refused"] == 1,
        "a sidecar without probes is refused",
    )
    R.limit(dmg["whole_refused"] == 0, "the same file, whole, is taken")
    R.limit(
        soon["open_refused"] == 1 and soon["closed_refused"] == 0,
        "a table is refused while the capture is open, and written once it "
        "is closed",
    )
    R.limit(
        day["table"] == day["array"] == 0 and day["short"] > 0,
        "over a day at 12 MSa/s, `round(seconds * fs)` is the sample again, "
        "from the table and from the arrays",
    )
    R.limit(
        flag["written"] == flag["changes"] + 2 < flag["events"] / 10
        and flag["wrong_at"] == flag["wrong_cells"] == 0,
        "a flag written on its changes alone is back over its metric, with "
        "`at` and in the table",
    )
    R.executive(
        "Telemetry capture",
        source="Generated by `validate.py` in this folder.",
        takeaways=[
            "**Nothing captured is lost**, in memory or in a file, and a "
            "file read back is the same capture (§2.1).",
            "**The table is what the events say**, cell by cell, and a value "
            "reads back to the same float (§2.1).",
            "**A held value outlives its signal** "
            f"({R.ref('held_after_release')}).",
        ],
    )
    R.summary("\n- Measurements: `data/table.csv`")
    if write:
        R.emit(HERE / "results.md")
    return R


if __name__ == "__main__":
    sys.exit(cli(build, HERE))
