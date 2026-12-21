"""Gate: every benchmark unit is in exactly one group, and no entry is stale.

Runs inside `bench-coverage-check`, so `make lint` runs it. It checks
MEMBERSHIP only: `rows`, `rows_c` and `wall_s` in `benchmarks/groups.toml`
are never read here. The counts are held elsewhere, before anything is
measured: `make bench-labels-pr-check` compares each group's `rows_c` and
Python rows with the rows its pull request run listed
(`bench_groups.count_problems`, #3766), and `make bench-groups-rows`
rewrites them. `wall_s` is a measured value from one recorded run.

The four failures, each with the command that fixes it:

- a unit in no group   -> `make bench-groups-assign UNIT=<u> GROUP=<g>`
- a unit in two groups -> the same command keeps one
- a listed unit that no longer exists in the tree -> `make bench-groups`
  (regenerate from a record), since the entry is a leftover, not a choice
- a group with no machine label -> the same regenerate command

>>> import bench_groups as bg
>>> bg.membership({"group": {"a": {"c": ["x"], "py": []}}})
{'x': ['a']}
"""

from __future__ import annotations

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import bench_groups as bg

ASSIGN = "make bench-groups-assign UNIT={unit} GROUP={group}"
REGEN = "make bench-groups RECORD=build/bench-runs/v<ver>-timing.json"


def problems(doc: dict, c: set[str], py: set[str]) -> list[str]:
    """Every membership failure in `doc` against the tree's units.

    `c` and `py` are the tree's units (`bench_groups.c_units` and
    `python_units`); the function is pure so the sabotage tests can hand it
    a doctored tree instead of editing one.
    """
    out: list[str] = []
    tree = c | set(py)
    where = bg.membership(doc)
    for unit in sorted(tree):
        groups = where.get(unit, [])
        if not groups:
            out.append(
                f"bench '{unit}' is in no group. Assign it: "
                + ASSIGN.format(unit=unit, group="<group>")
            )
        elif len(groups) > 1:
            keep = groups[0]
            out.append(
                f"bench '{unit}' is in groups {', '.join(groups)}. Keep one: "
                + ASSIGN.format(unit=unit, group=keep)
            )
    for unit in sorted(set(where) - tree):
        out.append(
            f"groups.toml lists '{unit}', which is not a bench in the tree "
            f"(in {', '.join(where[unit])}). Regenerate: {REGEN}"
        )
    for name, g in sorted(doc.get("group", {}).items()):
        if not str(g.get("machine", "")).strip():
            out.append(
                f"group '{name}' has no machine label. Regenerate: {REGEN}"
            )
    return out


def main() -> int:
    doc = bg.load()
    if not doc["group"]:
        print(
            f"bench-groups-check: {bg.GROUPS.name} is missing or empty. "
            f"Create it: {REGEN}"
        )
        return 1
    c = set(bg.c_units())
    py = set(bg.python_units())
    found = problems(doc, c, py)
    for line in found:
        print(f"bench-groups-check: {line}")
    if found:
        return 1
    n = len(c) + len(py)
    print(
        f"bench-groups-check: {n} benchmark units ({len(c)} C components, "
        f"{len(py)} Python files) each in exactly one of "
        f"{len(doc['group'])} groups"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
