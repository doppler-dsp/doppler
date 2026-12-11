"""`make bench GROUP=<name>` and `make bench ROW='<row id>'`: run a subset.

With neither, this is `jm bench $(BENCH_ARGS)` unchanged. With one, it is
ONE `jm bench` call, and the output says what ran:

- **C** narrows exactly: jm's positional component filter runs only the
  named components' binaries.
- **Python** narrows to its files: each file is a positional `.py` argument,
  and jm runs those files and no others (just-buildit/just-makeit#3047, the
  file filter).
- **A C row** runs its whole component binary (jm has no row filter yet,
  doppler-dsp/doppler#3680), and reports only that row. A Python row
  likewise runs its whole file and reports only that row.

A mixed selection (C and Python units) is one jm run with the components and
the files as positional arguments: jm narrows C to the components and the
Python pass to the files, so the same argv serves `make bench` and bench-ab.

The count check: a GROUP run measures the group's rows, and the count must
equal `rows` in `benchmarks/groups.toml`. A difference means the tree moved
since the record, and the message names the regenerate command. A ROW run
asserts exactly one row.

>>> row_units("c:wfm_reader::blue seek", {"wfm_reader"}, set())
(['wfm_reader'], [])
>>> row_units(
...     "py:wfm_reader::test_seek",
...     set(),
...     {"src/doppler/wfm/benchmarks/bench_wfm_reader.py"},
... )
([], ['src/doppler/wfm/benchmarks/bench_wfm_reader.py'])
>>> jm_args([], ["src/x/bench_y.py"])
['src/x/bench_y.py']
>>> jm_args(["wfm_reader"], ["src/x/bench_y.py"])
['wfm_reader', 'src/x/bench_y.py']
>>> jm_args(["wfm_reader"], [])
['--c-only', 'wfm_reader']
>>> is_python_only(["src/x/bench_y.py"])
True
>>> is_python_only(["wfm_reader", "src/x/bench_y.py"])
False
"""

from __future__ import annotations

import argparse
import datetime
import json
import os
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import bench_groups as bg
import bench_report as br

ISSUE = "just-buildit/just-makeit#3047"
#: The row filter jm does not have: a ROW runs its whole file until it does.
ROW_ISSUE = "doppler-dsp/doppler#3680"
REGEN = "make bench-groups RECORD=build/bench-runs/v<ver>-timing.json"
HISTORY = bg.ROOT / "benchmarks" / "history"


def row_units(
    row: str, c: set[str], py: set[str]
) -> tuple[list[str], list[str]]:
    """The C components and Python files that must run to produce one row."""
    owner = bg.row_owner(row, c, py)
    if owner is None:
        return [], []
    return ([owner], []) if owner in c else ([], [owner])


def jm_args(c_run: list[str], py_run: list[str]) -> list[str]:
    """The jm arguments that run a selection, as one `jm bench` call.

    jm reads a positional `.py` as a file and anything else as a component
    (`_cli.py`, `bench`). So the components and the files are both
    positional: a mixed selection narrows C to the components and the Python
    pass to the files. C only: `--c-only`, so no Python pass runs. Python
    only: the files alone, and jm runs no C side because none is named.
    """
    if c_run:
        if py_run:
            return [*c_run, *py_run]
        return ["--c-only", *c_run]
    return list(py_run)


#: jm's `bench` flags that take a value in the next token. Those values are
#: not component names, so `is_python_only` must skip them.
_VALUE_FLAGS = frozenset(
    {"--tag", "--threshold", "--baseline", "--allow", "--timeout"}
)


def is_python_only(args: list[str]) -> bool:
    """Whether `jm bench <args>` runs no C side, so it writes no C snapshot.

    True for `--python-only` and for file arguments with no component named
    (jm's file filter runs no C side unless a component is also named). A
    value flag's value is not a component. `bench_interleaved` reads this to
    pair a Python snapshot with no C twin.

    >>> is_python_only(["--python-only"])
    True
    >>> is_python_only(["--tag", "x", "src/x/bench_y.py"])
    True
    >>> is_python_only(["--c-only", "wfm_reader"])
    False
    >>> is_python_only([])
    False
    """
    if "--python-only" in args:
        return True
    if "--c-only" in args:
        return False
    names: list[str] = []
    skip = False
    for a in args:
        if skip:
            skip = False
        elif a in _VALUE_FLAGS:
            skip = True
        elif not a.startswith("-"):
            names.append(a)
    return bool(names) and all(n.endswith(".py") for n in names)


def jm_argv(extra: list[str]) -> list[str]:
    """The jm command, as the Makefile spells it (`$(UV) run just-makeit`)."""
    prefix = os.environ.get("BENCH_JM", "uv run just-makeit").split()
    return [*prefix, "bench", *extra]


def caller_tag(extra: list[str]) -> str | None:
    """The `--tag` value in a caller's jm arguments, or None if it names none.

    >>> caller_tag(["--tag", "pass2"])
    'pass2'
    >>> caller_tag(["--c-only", "fir"]) is None
    True
    >>> caller_tag(["--tag", "a", "--tag", "b"])
    'b'
    """
    tag = None
    for i, tok in enumerate(extra[:-1]):
        if tok == "--tag":
            tag = extra[i + 1]
    return tag


def snapshot_rows(tag: str) -> list[tuple[str, dict]]:
    """The (row id, benchmark) pairs jm wrote under `tag`.

    jm writes `<tag>-c.json` for the C side and `<tag>.json` for Python; a
    run that had only one side writes only that file.
    """
    out: list[tuple[str, dict]] = []
    for suite, name in (("c", f"{tag}-c.json"), ("py", f"{tag}.json")):
        path = HISTORY / name
        if path.exists():
            for b in json.loads(path.read_text(encoding="utf-8"))[
                "benchmarks"
            ]:
                out.append((br.row_id(suite, b), b))
    return out


def owns(
    rid: str,
    keep: set[str],
    row: str,
    c: set[str],
    py: set[str],
    renames: dict,
) -> bool:
    """Whether a row is in the selection: the one predicate both `run` and
    bench-ab's `select_samples` call.

    The row's owner must be kept. A ROW selection also names one row, and
    only that row is in it: a sibling row of the same unit is not, even
    though the unit runs. Both ids are read on their canonical form (`canon`),
    so a row A measured under a renamed family matches the row now named.

    >>> owns("c:wfm_reader::a", {"wfm_reader"}, "", {"wfm_reader"}, set(), {})
    True
    >>> owns(
    ...     "c:wfm_reader::b",
    ...     {"wfm_reader"},
    ...     "c:wfm_reader::a",
    ...     {"wfm_reader"},
    ...     set(),
    ...     {},
    ... )
    False
    >>> owns(
    ...     "c:old::a",
    ...     {"wfm_reader"},
    ...     "c:wfm_reader::a",
    ...     {"wfm_reader"},
    ...     set(),
    ...     {"c:old": "c:wfm_reader"},
    ... )
    True
    """
    now = br.canon(rid, renames)
    if bg.row_owner(now, c, py) not in keep:
        return False
    return not row or now == br.canon(row, renames)


def rows_problem(doc: dict, group: str, measured: int) -> str | None:
    """Why a GROUP run's row count is wrong, or None when it matches.

    `rows` in groups.toml is a generated count from one recorded set. A
    different count means the tree moved since that record; the message
    names the command that regenerates it.
    """
    want = doc["group"][group].get("rows")
    if want is None:
        return f"group {group} has no rows count; regenerate: {REGEN}"
    if int(want) != measured:
        return (
            f"group {group} produced {measured} rows; groups.toml says "
            f"{want}. The tree moved since the record. Regenerate: {REGEN}"
        )
    return None


def selection(
    group: str, row: str, doc: dict
) -> tuple[list[str], list[str], str] | None:
    """(C components, Python files, label) for a GROUP or ROW, or None.

    Shared by `run` and bench-ab (`selection_keep`), so the two cannot pick
    different units for one selection.
    """
    if group:
        g = doc["group"].get(group)
        if g is None:
            print(
                f"bench-select: no group '{group}'. Groups: "
                f"{', '.join(sorted(doc['group'])) or '(none; regenerate)'}"
            )
            return None
        return list(g.get("c", [])), list(g.get("py", [])), f"GROUP={group}"
    c_run, py_run = row_units(row, set(bg.c_units()), set(bg.python_units()))
    if not c_run and not py_run:
        print(f"bench-select: no bench in the tree owns row '{row}'")
        return None
    return c_run, py_run, f"ROW={row}"


def selection_keep(
    group: str, row: str, doc: dict
) -> tuple[set[str], str] | None:
    """The units a selection owns, and its label; None when it names none."""
    sel = selection(group, row, doc)
    if sel is None:
        return None
    c_run, py_run, label = sel
    return set(c_run) | set(py_run), label


def run(args: argparse.Namespace, extra: list[str]) -> int:
    doc = bg.load()
    sel = selection(args.group, args.row, doc)
    if sel is None:
        return 2
    c_run, py_run, label = sel
    # An empty selection would reach jm with no positional filter, and jm
    # runs the whole suite: a group with no rows must not measure everything.
    if not c_run and not py_run:
        print(f"bench-select: {label} selects no rows; nothing to run")
        return 2
    c_all, py_all = set(bg.c_units()), set(bg.python_units())
    keep = set(c_run) | set(py_run)

    if c_run:
        print(
            f"bench-select: {label}: C components {', '.join(c_run)} "
            "(positional filter; exact)"
        )
    if py_run:
        print(
            f"bench-select: {label}: {len(py_run)} Python file(s) run, by "
            f"jm's file filter ({ISSUE})"
        )
    # One tag per run. A caller that passed `--tag` (bench-interleaved names
    # each pass) owns it, and this launcher does not add a second: jm keeps
    # the last `--tag`, so a second one would write the snapshot under a name
    # nothing reads.
    tag = caller_tag(extra) or "select-" + (
        datetime.datetime.now(datetime.timezone.utc).strftime("%Y%m%dT%H%M%S")
    )
    launch = list(extra) if caller_tag(extra) else [*extra, "--tag", tag]
    rc = subprocess.call(jm_argv([*jm_args(c_run, py_run), *launch]))
    if rc:
        return rc

    renames = br.read_renames(str(bg.ROOT))
    picked = [
        (rid, b)
        for rid, b in snapshot_rows(tag)
        if owns(rid, keep, args.row, c_all, py_all, renames)
    ]
    if args.row:
        if len(picked) != 1:
            print(
                f"bench-select: ROW={args.row} produced {len(picked)} rows, "
                "expected exactly 1"
            )
            return 1
        print(
            f"bench-select: ROW={args.row} is one row of its "
            f"{'component binary' if c_run else 'file'}; the whole "
            f"{'component' if c_run else 'Python file'} ran (no row filter "
            f"yet, {ROW_ISSUE})"
        )
    for rid, b in sorted(picked, key=lambda x: x[0]):
        print(f"  {rid}  min {b['stats']['min'] * 1e6:.3f} us")
    if args.group:
        problem = rows_problem(doc, args.group, len(picked))
        if problem:
            print(f"bench-select: {problem}")
            return 1
    print(f"bench-select: {len(picked)} rows reported for {label}")
    return 0


def jm_args_for(args: argparse.Namespace) -> list[str] | None:
    """The one `BENCH_ARGS` that runs a selection, for bench-ab's pass loop.

    Every selection is one jm run (`jm_args`), so this is never None for a
    GROUP or ROW that exists; None means the selection is empty or unknown.
    """
    doc = bg.load()
    if args.group:
        g = doc["group"].get(args.group)
        if g is None:
            return None
        c_run, py_run = list(g.get("c", [])), list(g.get("py", []))
    else:
        c_run, py_run = row_units(
            args.row, set(bg.c_units()), set(bg.python_units())
        )
    if not c_run and not py_run:
        return None
    return jm_args(c_run, py_run)


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--group", default="")
    ap.add_argument("--row", default="")
    ap.add_argument(
        "--print-args",
        action="store_true",
        help="print the BENCH_ARGS that run the selection (bench-ab)",
    )
    ap.add_argument("extra", nargs=argparse.REMAINDER)
    a = ap.parse_args(argv)
    extra = a.extra[1:] if a.extra[:1] == ["--"] else a.extra
    if a.group and a.row:
        ap.error("GROUP= and ROW= are one selection; give one")
    if a.print_args:
        got = jm_args_for(a)
        if got is None:
            print(
                f"bench-select: no selection for GROUP={a.group!r} "
                f"ROW={a.row!r}",
                file=sys.stderr,
            )
            return 2
        print(" ".join(got))
        return 0
    if not a.group and not a.row:
        return subprocess.call(jm_argv(extra))
    return run(a, extra)


if __name__ == "__main__":
    raise SystemExit(main())
