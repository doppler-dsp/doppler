"""Gate: every benchmark unit is in exactly one group, and the counts add up.

Runs inside `bench-coverage-check`, so `make lint` runs it. It checks
membership (`problems`) and each group's row counts (`label_counts`), and
runs no benchmark for either: every row a pull request measures has a line
in `benchmarks/labels.toml` or `.labels-exempt`, so those lines are the
rows. `make bench-labels-pr-check` holds the same counts to the rows a run
listed (`bench_groups.count_problems`, #3766). This one sees what no single
branch does: two branches that each raise a count from 489 to 491 merge
without a conflict, and the total is two short.

`wall_s` is a measured value from one recorded run, and is not read here.

The membership failures, each with the command that fixes it:

- a unit in no group   -> `make bench-groups-assign UNIT=<u> GROUP=<g>`
- a unit in two groups -> the same command keeps one
- a listed unit that no longer exists in the tree -> `make bench-groups`
  (regenerate from a record), since the entry is a leftover, not a choice
- a group with no machine label -> the same regenerate command

A count that is off is fixed by `make bench-groups-rows`, after the two
listing runs its message names. One label is not a row: that of a row the
branch removes, which `bench_report.label_problems` still asks for until a
release is published without the row. It says `retired = true`.

>>> import bench_groups as bg
>>> bg.membership({"group": {"a": {"c": ["x"], "py": []}}})
{'x': ['a']}
"""

from __future__ import annotations

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import bench_groups as bg
import bench_report as br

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


def labelled_rows(labels: dict, exempt: list[str]) -> list[str]:
    """The ids of the rows the tree measures, as its label files list them.

    A row is in one of the two files, never both (`label_problems`). A label
    marked ``retired`` belongs to a row that is gone from the tree.

    >>> labelled_rows({"c:x::a": {}, "c:x::b": {"retired": True}}, ["c:x::c"])
    ['c:x::a', 'c:x::c']
    """
    return [k for k, v in labels.items() if not v.get("retired")] + exempt


def label_counts(doc: dict, rows: list[str]) -> list[str]:
    """Each group's `rows` and `rows_c` against the labelled rows."""
    return [
        f"by the label files, {line}. A row this branch removes keeps its "
        f"label until the next release: mark that label `retired = true`"
        for suite, prefix in (("c", "c:"), ("python", "py:"))
        for line in bg.count_problems(
            doc, suite, [r for r in rows if r.startswith(prefix)]
        )
    ]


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
    root = Path(__file__).resolve().parent.parent
    exempt = root / br.LABELS_EXEMPT
    rows = labelled_rows(
        br.read_labels(str(root)),
        br.read_exempt(exempt.read_text("utf-8")) if exempt.exists() else [],
    )
    found = problems(doc, c, py) + label_counts(doc, rows)
    for line in found:
        print(f"bench-groups-check: {line}")
    if found:
        return 1
    n = len(c) + len(py)
    print(
        f"bench-groups-check: {n} benchmark units ({len(c)} C components, "
        f"{len(py)} Python files) each in exactly one of "
        f"{len(doc['group'])} groups, whose counts hold the {len(rows)} "
        "labelled rows"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
