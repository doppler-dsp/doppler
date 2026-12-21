"""The benchmark units, and the groups they are assigned to.

A **unit** is what a group owns: a C component (its name is the positional
filter `jm bench --c-only` takes) or a Python bench file (its repo path).
Every gate and runner reads ONE inventory, built here, so they cannot
disagree about what exists:

- **C units** are the `bench_<component>_core` CMake targets declared in the
  tree (`check_bench_coverage.cmake_targets`, the scan the coverage gate
  uses). That is exactly the set jm's `runnable_comps` returns for a built
  tree: 114 on main 8a72c5f92, including module-declared components that have
  no `bench_*.c` file. `NOT_IN_FULL_PASS` names the one declared target a full
  pass does not run.
- **Python units** are the files jm launches. jm's collection pattern
  (`python_files=test_*.py bench_*.py`, `just_makeit._bench`) selects the
  candidates under `src/`; a candidate is a bench file when it calls the
  pytest-benchmark fixture, the coverage gate's `_py_records` test. On the
  tree of main 8a72c5f92 that is 106 files (526 candidates, of which every
  `bench_*.py` holds a benchmark and no `test_*.py` does).

Membership is decided by these names alone. The gate never imports a
benchmark module, so it does not need a built extension; jm's own collection
does import them, and that is the one place the two could disagree (a file
that fails to import is listed by the coverage rule and not by jm's).

Groups live in `benchmarks/groups.toml`. Each group is one box's share of
the suite, named by a neutral machine label (`box-a`, ...). Where a label
meets a real machine is a run-time argument, recorded in the result's
`doppler_meta`, never a hostname in a tracked file.

>>> row_owner("c:wfm_reader::blue seek", {"wfm_reader"}, set())
'wfm_reader'
>>> row_owner(
...     "py:wfm_reader::test_bench_seek",
...     set(),
...     {"src/doppler/wfm/benchmarks/bench_wfm_reader.py"},
... )
'src/doppler/wfm/benchmarks/bench_wfm_reader.py'
>>> row_owner("c:nope::row", {"wfm_reader"}, set()) is None
True
>>> text = dumps({"meta": {"s": "x"}, "group": {"a": {"c": ["q"]}}})
>>> text.splitlines()[:2]
['[meta]', 's = "x"']
"""

from __future__ import annotations

import fnmatch
import json
import sys
from pathlib import Path

if sys.version_info >= (3, 11):
    import tomllib
else:  # pragma: no cover - Python 3.10 only
    import tomli as tomllib


ROOT = Path(__file__).resolve().parent.parent
GROUPS = ROOT / "benchmarks" / "groups.toml"
PINS = ROOT / "benchmarks" / "group_pins.toml"

# The one place the two sides of a row id are read. `c:<component>::<row>`
# and `py:<stem>::<test>`, the names bench_report.row_id writes.
_C_PREFIX = "c:"
_PY_PREFIX = "py:"


def _jm_python_patterns() -> list[str]:
    """jm's own Python bench-file pattern, read from its collection constant.

    `_PYTHON_BENCH_FILES` is `python_files=test_*.py bench_*.py`; the value
    after the `=` is the list pytest matches file names against.
    """
    from just_makeit._bench import _PYTHON_BENCH_FILES

    return _PYTHON_BENCH_FILES.split("=", 1)[1].split()


def python_units(root: Path = ROOT) -> list[str]:
    """Repo-relative paths of the Python bench files, in jm's rule.

    Sorted, so a diff of groups.toml is stable. Imports the coverage gate's
    AST check rather than copying it.

    Each file is named by its BASENAME everywhere a row or a cost is matched
    to it (`row_owner`, the balancer's `costs`), so two files with one
    basename would make ownership depend on set order. That is refused here,
    by name, rather than resolved silently.
    """
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    try:
        from check_bench_coverage import _py_records
    finally:
        sys.path.pop(0)
    pats = _jm_python_patterns()
    out = []
    for p in (root / "src").rglob("*.py"):
        if any(fnmatch.fnmatch(p.name, q) for q in pats) and _py_records(p):
            out.append(p.relative_to(root).as_posix())
    by_name: dict[str, list[str]] = {}
    for path in out:
        by_name.setdefault(Path(path).name, []).append(path)
    dupes = {n: ps for n, ps in by_name.items() if len(ps) > 1}
    if dupes:
        name, paths = sorted(dupes.items())[0]
        raise SystemExit(
            f"bench_groups: two bench files are named {name}: "
            f"{', '.join(paths)}. Rows and costs are matched by basename, so "
            "rename one (the pair is refused, not resolved by set order)"
        )
    return sorted(out)


#: A C bench target that a full `make bench` does NOT run, and why. Declared,
#: not skipped silently: the gate knows it exists and refuses to group it.
NOT_IN_FULL_PASS = {
    "stream": "make bench-stream: needs a live NATS broker, so jm's full "
    "pass does not run it",
}


def c_units(root: Path = ROOT) -> list[str]:
    """The C components a full `make bench` runs, read from the source tree.

    One per `bench_<component>_core` CMake target declared anywhere in the
    tree (`check_bench_coverage.cmake_targets`: jm's generated CMakeLists and
    the hand-written ones alike). On 8a72c5f92 that is 114, the same set as
    jm's own `runnable_comps` on a built tree (checked by a test against the
    recorded set), and it needs no build, so the gate can read it in lint.

    The 23 that the coverage gate's `bench_*.c` rule does not see are the
    16 module-declared components (gh-1034: a module with free functions
    gets a jm-generated benchmark and target, and no `bench_*.c` file) and
    the 7 hand-written targets jm finds by scan (buffer, ccsds_tm, conv,
    resamp, rs, timing, wfm_compose). `NOT_IN_FULL_PASS` names the one target
    that is declared but not run by the full pass.
    """
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    try:
        import check_bench_coverage as cbc
    finally:
        sys.path.pop(0)
    names = set()
    for t in cbc.cmake_targets():
        if t.startswith("bench_") and t.endswith("_core"):
            names.add(t[len("bench_") : -len("_core")])
    return sorted(names)


def row_owner(row: str, c: set[str], py: set[str]) -> str | None:
    """The unit that owns one row id, or None when no unit does.

    A C row is owned by its component; a Python row by the bench file whose
    stem is its `py:` stem (`py:wfm_reader::...` -> `.../bench_wfm_reader.py`).
    """
    if row.startswith(_C_PREFIX):
        comp = row[len(_C_PREFIX) :].split("::", 1)[0]
        return comp if comp in c else None
    if row.startswith(_PY_PREFIX):
        stem = row[len(_PY_PREFIX) :].split("::", 1)[0]
        for path in py:
            if Path(path).name == f"bench_{stem}.py":
                return path
    return None


#: How a pull request rewrites the generated row counts from its own rows,
#: with no timing record: both suites listed untimed, then the counts.
ROWS_FIX = (
    "make bench-run-check, then make test-python BENCH_ROWS=1, then "
    "make bench-groups-rows"
)


def suite_count(group: dict, suite: str) -> int | None:
    """The rows *group* holds in one suite (``c`` or ``python``), or None.

    ``rows`` counts the group's whole share and ``rows_c`` its C rows, both
    generated from one listing; the Python rows are the difference. A pull
    request's CI measures each suite in its own job, so each job checks its
    own count (#3766).

    >>> (
    ...     suite_count({"rows": 10, "rows_c": 7}, "c"),
    ...     suite_count({"rows": 10, "rows_c": 7}, "python"),
    ... )
    (7, 3)
    >>> suite_count({"rows": 10}, "c") is None
    True
    """
    if "rows" not in group or "rows_c" not in group:
        return None
    c = int(group["rows_c"])
    return c if suite == "c" else int(group["rows"]) - c


def count_problems(doc: dict, suite: str, rows: list[str]) -> list[str]:
    """Why one suite's rows, as a run listed them, disagree with the counts.

    *rows* holds every row id the run recorded, a row recorded twice
    counted twice, as a group run and the balancer count them. Each is
    owned by its unit (`row_owner`), and each group's total in *suite* is
    held to `suite_count`. A row no unit owns is the membership gate's
    (`check_bench_groups.py`), not this one's.

    A stale count used to be found only when a group run had built and
    measured a whole pass (`bench_select.rows_problem`): v0.91.0's set was
    refused at the end of pass 1 on two boxes (#3766). The pull request
    that adds the rows is where the count can still be fixed.
    """
    c = {u for g in doc["group"].values() for u in g.get("c", [])}
    py = {u for g in doc["group"].values() for u in g.get("py", [])}
    unit_group = {
        u: name
        for name, g in doc["group"].items()
        for u in g.get("c", []) + g.get("py", [])
    }
    got: dict[str, int] = {}
    for rid in rows:
        owner = row_owner(rid, c, py)
        if owner is not None:
            name = unit_group[owner]
            got[name] = got.get(name, 0) + 1
    bad = []
    for name, g in sorted(doc["group"].items()):
        want = suite_count(g, suite)
        if want is None:
            bad.append(
                f"group {name} has no rows/rows_c count; rewrite them: "
                f"{ROWS_FIX}"
            )
        elif got.get(name, 0) != want:
            bad.append(
                f"group {name} holds {got.get(name, 0)} {suite} rows; "
                f"groups.toml says {want}. Rewrite the counts: {ROWS_FIX}"
            )
    return bad


def load(path: Path | None = None) -> dict:
    """The parsed groups file, or an empty one when it does not exist yet.

    Read at call time (`path` defaults to `GROUPS` when called), so a test can
    point it at a temporary file.
    """
    path = path or GROUPS
    if not path.exists():
        return {"meta": {}, "group": {}}
    with path.open("rb") as fh:
        doc = tomllib.load(fh)
    doc.setdefault("meta", {})
    doc.setdefault("group", {})
    return doc


def _value(v) -> str:
    if isinstance(v, bool):
        return "true" if v else "false"
    if isinstance(v, (int, float)):
        return repr(v)
    if isinstance(v, str):
        return json.dumps(v)
    if isinstance(v, list):
        return "[" + ", ".join(_value(x) for x in v) + "]"
    raise TypeError(f"no TOML form for {v!r}")


def dumps(doc: dict) -> str:
    """Serialize the groups schema: `[meta]`, then one `[group.<name>]` each.

    Only the shapes this file uses (strings, numbers, bools, lists of
    strings), written in a fixed key order so regenerating an unchanged
    input is byte-identical.
    """
    lines: list[str] = []
    meta = doc.get("meta", {})
    if meta:
        lines.append("[meta]")
        lines += [f"{k} = {_value(meta[k])}" for k in sorted(meta)]
        lines.append("")
    for name in sorted(doc.get("group", {})):
        g = doc["group"][name]
        lines.append(f"[group.{name}]")
        lines += [f"{k} = {_value(g[k])}" for k in sorted(g)]
        lines.append("")
    return "\n".join(lines).rstrip("\n") + "\n" if lines else ""


def membership(doc: dict) -> dict[str, list[str]]:
    """unit -> the groups that list it, for every unit any group lists."""
    where: dict[str, list[str]] = {}
    for name, g in doc.get("group", {}).items():
        for unit in list(g.get("c", [])) + list(g.get("py", [])):
            where.setdefault(unit, []).append(name)
    return where
