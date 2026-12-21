"""Write `benchmarks/groups.toml` from one recorded pass, and assign a unit.

The balancing rule is longest-processing-time (LPT) with declared pins:

1. Every unit's cost is its measured wall time in a real pass's timing
   record (`build/bench-runs/v<ver>-timing.json`, #3657): `c_binaries_s` for
   a C component, `py_files_s` for a Python file, the mean over the record's
   passes that timed it. A unit the record never timed is an error, not a
   guess.
2. A unit in `benchmarks/group_pins.toml` goes to the machine the pin names,
   with the reason the pin states. A pin with `exclusive = true` owns its
   machine: nothing else is packed there (the threaded rows need the full
   pinned set to themselves).
3. The remaining units, largest cost first, each go to the least-loaded
   free machine (ties by label). History is not an input: a clean break
   with a bridge table is the publication's shape, not this rule's.

`rows` and `wall_s` are written as generated fields, with the record and
snapshots they came from named in `[meta]`. The lint gate reads membership
only (`scripts/check_bench_groups.py`).

>>> pack({"a": 5.0, "b": 3.0, "c": 3.0, "d": 1.0}, ["m1", "m2"], {}, set())
{'m1': ['a', 'd'], 'm2': ['b', 'c']}
>>> pack({"x": 1.0, "t": 9.0}, ["m1", "m2"], {"t": "m2"}, {"m2"})
{'m1': ['x'], 'm2': ['t']}
"""

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

if sys.version_info >= (3, 11):
    import tomllib
else:  # pragma: no cover - Python 3.10 only
    import tomli as tomllib


sys.path.insert(0, str(Path(__file__).resolve().parent))

import bench_groups as bg

PINS_DEFAULT = bg.PINS


def _c_component(key: str) -> str:
    """The component a `c_binaries_s` key names: `bench_<comp>_core`."""
    name = key.removeprefix("bench_")
    return name.removesuffix("_core")


def costs(record: dict, c: set[str], py: set[str]) -> dict[str, float]:
    """Mean measured seconds per unit, over the passes that timed it.

    A C binary's time is charged to its component; a Python file's to its
    path (matched by basename, since the record keys files by name).
    """
    passes = record.get("passes", [])
    if not passes:
        raise SystemExit("balance: the record has no passes to balance from")
    py_by_name = {Path(p).name: p for p in py}
    tot: dict[str, float] = {}
    # A re-run pass holds only the units it re-ran (#3685), so a unit is
    # averaged over the passes that timed it, not over every pass.
    seen: dict[str, int] = {}
    for p in passes:
        ran: set[str] = set()
        for key, secs in p.get("c_binaries_s", {}).items():
            comp = _c_component(key)
            if comp in c:
                tot[comp] = tot.get(comp, 0.0) + float(secs)
                ran.add(comp)
        for key, secs in p.get("py_files_s", {}).items():
            name = Path(key).name
            if name in py_by_name:
                unit = py_by_name[name]
                tot[unit] = tot.get(unit, 0.0) + float(secs)
                ran.add(unit)
        for unit in ran:
            seen[unit] = seen.get(unit, 0) + 1
    return {u: v / seen[u] for u, v in tot.items()}


def pack(
    cost: dict[str, float],
    machines: list[str],
    pins: dict[str, str],
    exclusive: set[str],
) -> dict[str, list[str]]:
    """LPT over the free units, after the pins are placed.

    `pins` maps a unit to its machine; `exclusive` names the machines that
    take only their pinned units. Returns machine -> units, each list sorted.
    """
    load = dict.fromkeys(machines, 0.0)
    out: dict[str, list[str]] = {m: [] for m in machines}
    for unit, m in sorted(pins.items()):
        out[m].append(unit)
        load[m] += cost[unit]
    free = sorted(
        (u for u in cost if u not in pins), key=lambda u: (-cost[u], u)
    )
    open_m = [m for m in machines if m not in exclusive]
    for unit in free:
        m = min(open_m, key=lambda x: (load[x], x))
        out[m].append(unit)
        load[m] += cost[unit]
    return {m: sorted(us) for m, us in out.items()}


def row_counts(
    snapshots: Path, c: set[str], py: set[str]
) -> tuple[dict[str, int], int, list[str]]:
    """Rows per unit in the portable snapshots of one recorded set.

    Returns ``(counts, total, unowned)``: the per-unit counts, the number of
    rows the full pass recorded, and the row ids no unit owns. Counted with
    bench_report.row_id, the names the published page keys its rows by.
    The caller asserts ``sum(counts) == total`` and ``unowned == []``: a row
    no group owns would leave the published set without saying so.
    """
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    try:
        from bench_report import row_id
    finally:
        sys.path.pop(0)
    counts: dict[str, int] = {}
    total = 0
    unowned: list[str] = []
    for fname, suite in (
        ("portable.json", "python"),
        ("portable-c.json", "c"),
    ):
        path = snapshots / fname
        if not path.exists():
            continue
        for bench in json.loads(path.read_text(encoding="utf-8"))[
            "benchmarks"
        ]:
            rid = row_id(suite, bench)
            total += 1
            owner = bg.row_owner(rid, c, py)
            if owner is None:
                unowned.append(rid)
            else:
                counts[owner] = counts.get(owner, 0) + 1
    return counts, total, unowned


def load_pins(path: Path) -> tuple[dict[str, str], set[str], dict[str, str]]:
    """The pins table: unit -> machine, the exclusive machines, the reasons.

    Each `[[pin]]` needs `unit`, `machine` and `reason`; a missing reason is
    refused, because a pin without one is a preference nobody can review.
    """
    if not path.exists():
        return {}, set(), {}
    doc = tomllib.loads(path.read_text(encoding="utf-8"))
    pins: dict[str, str] = {}
    excl: set[str] = set()
    reasons: dict[str, str] = {}
    for p in doc.get("pin", []):
        for k in ("unit", "machine", "reason"):
            if not str(p.get(k, "")).strip():
                raise SystemExit(f"balance: a pin has no {k}: {p}")
        pins[p["unit"]] = p["machine"]
        reasons[p["unit"]] = p["reason"]
        if p.get("exclusive"):
            excl.add(p["machine"])
    return pins, excl, reasons


def build(
    record_path: Path,
    snapshots: Path,
    pins_path: Path,
    machines: list[str],
) -> dict:
    """The complete groups document for one record and its snapshots."""
    record = json.loads(record_path.read_text(encoding="utf-8"))
    c = set(bg.c_units())
    py = set(bg.python_units())
    cost = costs(record, c, py)
    missing = sorted((c | py) - set(cost))
    if missing:
        raise SystemExit(
            "balance: no measured time in the record for "
            + ", ".join(missing)
            + "; the record must cover the whole tree (one full pass)"
        )
    pins, excl, reasons = load_pins(pins_path)
    for unit in pins:
        if unit not in cost:
            raise SystemExit(
                f"balance: pinned unit '{unit}' is not in the tree"
            )
    rows, total, unowned = row_counts(snapshots, c, py)
    if unowned:
        raise SystemExit(
            f"balance: {len(unowned)} recorded rows have no owning unit "
            f"(first: {unowned[0]}); the tree and the record disagree"
        )
    placed = pack(cost, machines, pins, excl)
    grouped = sum(rows.get(u, 0) for us in placed.values() for u in us)
    if grouped != total:
        raise SystemExit(
            f"balance: the groups hold {grouped} rows and the full pass "
            f"recorded {total}; a row would leave the published set"
        )
    groups: dict[str, dict] = {}
    for m in machines:
        us = placed[m]
        groups[m] = {
            "machine": m,
            "exclusive": m in excl,
            "c": sorted(u for u in us if u in c),
            "py": sorted(u for u in us if u in py),
            "rows": sum(rows.get(u, 0) for u in us),
            "rows_c": sum(rows.get(u, 0) for u in us if u in c),
            "wall_s": round(sum(cost[u] for u in us), 1),
        }
    return {
        "meta": _meta(record_path, snapshots, record),
        "group": groups,
        "pinned_reasons": reasons,
    }


def _meta(record_path: Path, snapshots: Path, record: dict) -> dict:
    """The `[meta]` table: the record and snapshots a generated file came from.

    The paths are written relative to the repository root, so a file made
    from a record in `build/` reads the same on every checkout.
    """
    return {
        "source_record": str(record_path.relative_to(bg.ROOT)),
        "source_snapshots": str(snapshots.relative_to(bg.ROOT)),
        "source_commit": record.get("commit", ""),
        "balanced_by": "scripts/balance_bench_groups.py",
    }


def refresh(
    doc: dict,
    record: dict,
    c: set[str],
    py: set[str],
    rows: dict[str, int],
    total: int,
    unowned: list[str],
    meta: dict,
) -> dict:
    """Recompute the generated fields of `doc` for its own membership.

    The membership is not an input to be chosen: every unit the tree has
    must already sit in exactly one group, and the function changes nothing
    but `rows`, `wall_s` and `[meta]`. A row change therefore refreshes
    without moving another unit, where a full regenerate (LPT, history-free)
    would reshuffle the fleet. Every refusal raises before `doc` is touched,
    so a refused refresh leaves the file as it was.

    Parameters
    ----------
    doc : dict
        The loaded groups document, `{"group": {...}}`.
    record : dict
        The timing record the times come from.
    c, py : set of str
        The tree's C components and Python bench paths.
    rows : dict of str to int
        Rows per unit, from `row_counts` over the record's snapshots.
    total : int
        Rows the full pass recorded.
    unowned : list of str
        Recorded row ids that no unit owns; any one refuses the refresh.
    meta : dict
        The `[meta]` table to write, from `_meta`.

    Returns
    -------
    dict
        The same document with refreshed `rows` and `wall_s` per group.

    Examples
    --------
    >>> doc = {"group": {"m1": {"c": ["a"], "py": []}}}
    >>> rec = {"passes": [{"c_binaries_s": {"bench_a_core": 2.0}}]}
    >>> out = refresh(doc, rec, {"a"}, set(), {"a": 4}, 4, [], {})
    >>> out["group"]["m1"]["rows"], out["group"]["m1"]["wall_s"]
    (4, 2.0)
    """
    tree = c | py
    seen: dict[str, list[str]] = {}
    for name, g in doc["group"].items():
        for u in g.get("c", []) + g.get("py", []):
            seen.setdefault(u, []).append(name)
    twice = sorted(u for u, gs in seen.items() if len(gs) > 1)
    if twice:
        raise SystemExit(
            f"balance: {twice[0]} is in two groups "
            f"({', '.join(seen[twice[0]])}); keep one entry"
        )
    absent = sorted(tree - set(seen))
    if absent:
        raise SystemExit(
            f"balance: {len(absent)} unit(s) in the tree are in no group "
            f"(first: {absent[0]}); place it with make bench-groups-assign "
            f"UNIT={absent[0]} GROUP=<machine>, then refresh"
        )
    stale = sorted(set(seen) - tree)
    if stale:
        raise SystemExit(
            f"balance: a group lists {stale[0]}, which the tree no longer "
            "has; a refresh keeps membership, so remove it from "
            "benchmarks/groups.toml by hand or regenerate in full"
        )
    cost = costs(record, c, py)
    missing = sorted(tree - set(cost))
    if missing:
        raise SystemExit(
            "balance: no measured time in the record for "
            + ", ".join(missing)
            + "; the record must cover the whole tree (one full pass)"
        )
    if unowned:
        raise SystemExit(
            f"balance: {len(unowned)} recorded rows have no owning unit "
            f"(first: {unowned[0]}); the tree and the record disagree"
        )
    grouped = sum(rows.get(u, 0) for u in tree)
    if grouped != total:
        raise SystemExit(
            f"balance: the groups hold {grouped} rows and the full pass "
            f"recorded {total}; a row would leave the published set"
        )
    for g in doc["group"].values():
        us = g.get("c", []) + g.get("py", [])
        g["rows"] = sum(rows.get(u, 0) for u in us)
        g["rows_c"] = sum(rows.get(u, 0) for u in g.get("c", []))
        g["wall_s"] = round(sum(cost[u] for u in us), 1)
    doc["meta"] = meta
    return doc


def listed_counts(
    rows_files: list[Path], c: set[str], py: set[str]
) -> tuple[dict[str, int], int, list[str]]:
    """`row_counts` over the rows an untimed run listed, not a snapshot.

    The rows files are what `make bench-run-check` (C) and `make
    test-python BENCH_ROWS=1` (Python) write: every row each suite records,
    named as a snapshot names it (`bench_report.jm_qualified`). Counted the
    same way, a row recorded twice counted twice, so a pull request can
    rewrite the counts without the full-pass timing record `refresh`
    needs (#3766). Both suites are required: the counts cover both.
    """
    import bench_report as br

    counts: dict[str, int] = {}
    total = 0
    unowned: list[str] = []
    suites = set()
    for f in rows_files:
        suite, benches = br.read_pr_rows(str(f))
        suites.add(suite)
        for raw in benches:
            rid = br.row_id(suite, br.jm_qualified(suite, raw))
            total += 1
            owner = bg.row_owner(rid, c, py)
            if owner is None:
                unowned.append(rid)
            else:
                counts[owner] = counts.get(owner, 0) + 1
    missing = sorted(set(br.PR_ROW_SUITES) - suites)
    if missing:
        raise SystemExit(
            f"balance: no {', '.join(missing)} rows file; the counts cover "
            f"both suites ({bg.ROWS_FIX})"
        )
    return counts, total, unowned


def recount(
    doc: dict, rows: dict[str, int], total: int, unowned: list[str]
) -> dict:
    """Rewrite `rows` and `rows_c` from listed counts; keep everything else.

    `wall_s` stays, and so does `[meta]`, whose record it still came from
    (#3766). Nothing records the commit the counts were listed at: nothing
    read it, and a recount that changes no count leaves the file as it
    was. Membership is not touched, and a row no group owns refuses the
    rewrite, as `refresh` refuses it.

    >>> doc = {
    ...     "meta": {},
    ...     "group": {
    ...         "m": {
    ...             "c": ["fir"],
    ...             "py": ["p/b.py"],
    ...             "rows": 1,
    ...             "rows_c": 1,
    ...             "wall_s": 2.0,
    ...         }
    ...     },
    ... }
    >>> out = recount(doc, {"fir": 3, "p/b.py": 2}, 5, [])
    >>> out["group"]["m"]["rows"], out["group"]["m"]["rows_c"]
    (5, 3)
    >>> out["meta"], out["group"]["m"]["wall_s"]
    ({}, 2.0)
    """
    if unowned:
        raise SystemExit(
            f"balance: {len(unowned)} listed rows have no owning unit "
            f"(first: {unowned[0]}); place the unit with make "
            "bench-groups-assign first"
        )
    # A narrowed run (TEST_PATHS=, or a tree built for one BUILD_TARGET)
    # leaves a rows file that lists some units and not others, and counting
    # it would rewrite every group short at exit 0. Every grouped unit a
    # full pass runs emits rows (check_bench_coverage holds that), so a unit
    # the listing never names means the listing is not a full one.
    unlisted = sorted(
        u
        for g in doc["group"].values()
        for u in g.get("c", []) + g.get("py", [])
        if u not in rows and u not in bg.NOT_IN_FULL_PASS
    )
    if unlisted:
        raise SystemExit(
            f"balance: {len(unlisted)} grouped units have no row in the "
            f"listing (first: {unlisted[0]}), so it is not a full one; "
            f"list both suites whole, with no TEST_PATHS ({bg.ROWS_FIX})"
        )
    grouped = 0
    for g in doc["group"].values():
        g["rows"] = sum(
            rows.get(u, 0) for u in g.get("c", []) + g.get("py", [])
        )
        g["rows_c"] = sum(rows.get(u, 0) for u in g.get("c", []))
        grouped += g["rows"]
    if grouped != total:
        raise SystemExit(
            f"balance: the groups hold {grouped} rows and the listing has "
            f"{total}; a row would leave the published set"
        )
    return doc


def assign(doc: dict, unit: str, group: str) -> dict:
    """Move `unit` into `group`, out of every other group (one entry each).

    A new group is created with the label as its machine. The generated
    `rows` and `wall_s` of the groups touched are kept as they were; a
    regenerate refreshes them.
    """
    for _name, g in doc["group"].items():
        for key in ("c", "py"):
            if unit in g.get(key, []):
                g[key] = [u for u in g[key] if u != unit]
    g = doc["group"].setdefault(
        group, {"machine": group, "exclusive": False, "c": [], "py": []}
    )
    key = "py" if unit.endswith(".py") else "c"
    g.setdefault(key, [])
    g[key] = sorted(set(g[key]) | {unit})
    return doc


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--record", type=Path, help="timing record (-timing.json)")
    ap.add_argument(
        "--snapshots", type=Path, help="the recorded set's directory"
    )
    ap.add_argument("--pins", type=Path, default=PINS_DEFAULT)
    ap.add_argument("--out", type=Path, default=bg.GROUPS)
    ap.add_argument(
        "--machines",
        nargs="+",
        default=["box-a", "box-b", "box-c"],
        help="neutral machine labels, one per box",
    )
    ap.add_argument(
        "--keep",
        action="store_true",
        help="refresh rows, wall_s and [meta] for the committed membership "
        "(refuses, changing nothing, on any membership change)",
    )
    ap.add_argument(
        "--assign",
        nargs=2,
        metavar=("UNIT", "GROUP"),
        help="move one unit into a group (the gate's fix)",
    )
    ap.add_argument(
        "--rows-from",
        nargs="+",
        type=Path,
        metavar="ROWS",
        help="rewrite rows and rows_c from these rows files (an untimed "
        "listing of both suites); wall_s and membership are kept",
    )
    a = ap.parse_args(argv)
    if a.rows_from:
        c = {u for g in bg.load(a.out)["group"].values() for u in g["c"]}
        py = {u for g in bg.load(a.out)["group"].values() for u in g["py"]}
        rows, total, unowned = listed_counts(a.rows_from, c, py)
        doc = recount(bg.load(a.out), rows, total, unowned)
        reasons = load_pins(a.pins.resolve())[2]
        a.out.write_text(bg.dumps(doc) + _pin_notes(reasons), encoding="utf-8")
        print(f"rewrote the row counts in {a.out.name} from the listing")
        return 0
    if a.assign:
        unit, group = a.assign
        pins, _excl, reasons = load_pins(PINS_DEFAULT)
        if unit in pins:
            print(
                f"bench-groups-assign: '{unit}' is pinned to {pins[unit]} in "
                f"{PINS_DEFAULT.relative_to(bg.ROOT)}; a pin is a declared "
                "placement, so change it there (then regenerate), not here"
            )
            return 2
        doc = assign(bg.load(a.out), unit, group)
        # dumps cannot write comments, so the pin notes are written back
        # here; without them the file would lose the reasons for its pins.
        a.out.write_text(bg.dumps(doc) + _pin_notes(reasons), encoding="utf-8")
        print(f"assigned {unit} to {group} in {a.out.name}")
        return 0
    if a.keep:
        if not (a.record and a.snapshots):
            ap.error("--record and --snapshots are required to refresh")
        record_path = a.record.resolve()
        snap = a.snapshots.resolve()
        record = json.loads(record_path.read_text(encoding="utf-8"))
        c, py = set(bg.c_units()), set(bg.python_units())
        rows, total, unowned = row_counts(snap, c, py)
        doc = refresh(
            bg.load(a.out),
            record,
            c,
            py,
            rows,
            total,
            unowned,
            _meta(record_path, snap, record),
        )
        reasons = load_pins(a.pins.resolve())[2]
        a.out.write_text(bg.dumps(doc) + _pin_notes(reasons), encoding="utf-8")
        print(f"refreshed {a.out} from {doc['meta']['source_record']}")
        return 0
    if not (a.record and a.snapshots):
        ap.error("--record and --snapshots are required to balance")
    doc = build(
        a.record.resolve(), a.snapshots.resolve(), a.pins.resolve(), a.machines
    )
    reasons = doc.pop("pinned_reasons")
    a.out.write_text(bg.dumps(doc) + _pin_notes(reasons), encoding="utf-8")
    print(f"wrote {a.out} from {doc['meta']['source_record']}")
    return 0


def _pin_notes(reasons: dict[str, str]) -> str:
    """The pins' reasons as comments, so the file says why a unit is where."""
    if not reasons:
        return ""
    lines = ["", "# Pinned by benchmarks/group_pins.toml:"]
    lines += [f"#   {u}: {r}" for u, r in sorted(reasons.items())]
    return "\n".join(lines) + "\n"


if __name__ == "__main__":
    raise SystemExit(main())
