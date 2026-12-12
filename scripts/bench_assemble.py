#!/usr/bin/env python3
"""Assemble a distributed release set from its groups' fragments (#3668).

Each box runs `make bench-interleaved VERSION=<ver> GROUP=<g>` and writes the
published shape restricted to the rows its group owns: the four files,
`portable.json`, `portable-c.json`, `native.json` and `native-c.json`, under
`build/bench-runs/v<ver>/<g>/`. This script reads those directories and
writes the four files to `benchmarks/published/v<ver>/`. It concatenates the
`benchmarks` arrays and merges the meta; it converts no value.

Rows are classified by `bench_report.row_id` and owned by `bench_select.owns`,
the one predicate a group run selects with, so a fragment and its group
cannot disagree about a row.

It refuses, before writing anything, a set that could not be one release,
and names each refusal:

- a fragment that is not a fragment (a file missing, not JSON, or its meta
  missing `group`, `machine`, `commit` or `toolchain`);
- a fragment whose four files disagree on `group`, `machine`, `commit` or
  `toolchain`;
- a mixed commit: the fragments measured different commits;
- a missing group: a group `groups.toml` lists has no fragment;
- a doubled group: two fragments claim the same group;
- an unknown group: a fragment claims a group `groups.toml` does not list;
- an undeclared toolchain difference, or a value outside the list the
  declaration in `benchmarks/machines.toml` allows;
- a `[toolchain.<key>]` table in `benchmarks/machines.toml` with no `values`
  or no `reason`;
- a foreign row: a fragment holds a row its group does not own;
- a hostname in any fragment document;
- a fragment that names no interpreter;
- a set whose groups measured different interpreters (`python` is never
  declared, so no declaration can allow it);
- a fragment with no `machine_info` in its `portable.json`;
- no fragments directory: `build/bench-runs/v<ver>/` does not exist;
- a published set that already exists: a release is never rewritten.

Usage:  python3 scripts/bench_assemble.py <ver> [--runs DIR] [--out DIR]
        python3 scripts/bench_assemble.py --check-published
Exit 0 when the set is written (or the published sets are clean); 2 on a
refusal, naming each one.
"""

from __future__ import annotations

import argparse
import json
import socket
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import bench_groups as bg
import bench_report as br
import bench_select as bs

ROOT = bg.ROOT
RUNS = ROOT / "build" / "bench-runs"
PUBLISHED = ROOT / "benchmarks" / "published"
MACHINES = ROOT / "benchmarks" / "machines.toml"
#: The four files a set publishes.
FILES = ("portable.json", "portable-c.json", "native.json", "native-c.json")
#: The builds a set measures; each has a Python file and a C file.
BUILDS = ("portable", "native")
#: The published-set method a distributed run stamps (#3668).
METHOD = 2
#: The `doppler_meta` keys every file of a fragment must carry.
FRAGMENT_KEYS = ("group", "machine", "commit", "toolchain")


def load_declared(path: Path = MACHINES) -> tuple[dict, list[str]]:
    """The declared toolchain differences and their refusals about the file.

    A declaration is `[toolchain.<key>]` with a `values` list (the values the
    key may take) and a `reason`. A declaration with no reason, or with no
    values, is refused: the file says which differences are allowed and why,
    and a bare key says nothing.

    >>> import tempfile
    >>> p = Path(tempfile.mkdtemp()) / "machines.toml"
    >>> _ = p.write_text(
    ...     '[toolchain.kernel]\\nvalues = ["7.3.7", "7.3.8"]\\n'
    ...     'reason = "M2 agrees"\\n'
    ... )
    >>> load_declared(p)
    ({'kernel': {'values': ['7.3.7', '7.3.8'], 'reason': 'M2 agrees'}}, [])
    """
    if not path.exists():
        return {}, []
    with path.open("rb") as fh:
        doc = bg.tomllib.load(fh)
    declared: dict = {}
    problems: list[str] = []
    for key, entry in doc.get("toolchain", {}).items():
        values = entry.get("values") or []
        reason = str(entry.get("reason", "")).strip()
        if not values:
            problems.append(
                f"benchmarks/machines.toml: toolchain.{key} lists no values; "
                "name the values the difference is allowed to take"
            )
        if not reason:
            problems.append(
                f"benchmarks/machines.toml: toolchain.{key} declares no "
                "reason; say why the difference is allowed"
            )
        if values and reason:
            declared[key] = {"values": list(values), "reason": reason}
    return declared, problems


def _suite(name: str) -> str:
    """The suite a published file holds: `c` for `*-c.json`, else `python`."""
    return "c" if name.endswith("-c.json") else "python"


def read_fragment(gdir: Path) -> tuple[dict | None, list[str]]:
    """One group's four files, or the reasons they are not a fragment.

    >>> import tempfile
    >>> read_fragment(Path(tempfile.mkdtemp()))[0] is None
    True
    """
    files: dict[str, dict] = {}
    problems: list[str] = []
    for name in FILES:
        path = gdir / name
        if not path.exists():
            problems.append(
                f"{gdir.name}/{name} is missing; a fragment holds all four "
                "files"
            )
            continue
        try:
            doc = json.loads(path.read_text(encoding="utf-8"))
        except (OSError, json.JSONDecodeError) as exc:
            problems.append(f"{gdir.name}/{name} is not JSON: {exc}")
            continue
        meta = doc.get("doppler_meta") if isinstance(doc, dict) else None
        if not isinstance(meta, dict):
            problems.append(
                f"{gdir.name}/{name} has no doppler_meta: not a fragment"
            )
            continue
        absent = [k for k in FRAGMENT_KEYS if k not in meta]
        if absent:
            problems.append(
                f"{gdir.name}/{name} doppler_meta has no "
                f"{', '.join(absent)}: not a fragment"
            )
            continue
        files[name] = doc
    if problems:
        return None, problems
    first = files[FILES[0]]["doppler_meta"]
    for name in FILES[1:]:
        meta = files[name]["doppler_meta"]
        for key in FRAGMENT_KEYS:
            if meta[key] != first[key]:
                problems.append(
                    f"{gdir.name}: {name} disagrees with {FILES[0]} on "
                    f"{key} ({meta[key]!r} against {first[key]!r})"
                )
    if "machine_info" not in files[FILES[0]]:
        problems.append(f"{gdir.name}/{FILES[0]} has no machine_info")
    return (files if not problems else None), problems


def read_fragments(runs: Path, ver: str) -> tuple[dict, list[str]]:
    """Every group directory's fragment, keyed by directory name, and the
    refusals about the directories themselves.

    >>> read_fragments(Path("/nonexistent"), "v0.90.0")[0]
    {}
    """
    base = runs / ver
    if not base.is_dir():
        return {}, [f"no fragments: {base} does not exist"]
    frags: dict = {}
    problems: list[str] = []
    for gdir in sorted(p for p in base.iterdir() if p.is_dir()):
        files, bad = read_fragment(gdir)
        problems += bad
        if files is not None:
            frags[gdir.name] = files
    return frags, problems


def _meta(frag: dict) -> dict:
    """The meta of a fragment; its four files agree on it (`read_fragment`)."""
    return frag[FILES[0]]["doppler_meta"]


def _owned(suite: str, row: dict, group: str, groups: dict, renames) -> bool:
    """Whether `group` owns one published row, by `bench_select.owns`.

    The row's id is `bench_report.row_id`'s, the form `groups.toml`'s units
    are matched against; `owns` takes the group's units as the keep set.
    """
    spec = groups["group"][group]
    c, py = set(spec.get("c", [])), set(spec.get("py", []))
    rid = br.row_id(suite, row)
    return bs.owns(rid, c | py, "", c, py, renames)


#: Toolchain keys no declaration may waive. The interpreter is one per set: a
#: mix of CPythons is not one measurement, so no machines.toml entry can allow
#: it.
NEVER_DECLARED = frozenset({"python"})


def check(
    frags: dict[str, dict],
    groups: dict,
    declared: dict,
    renames: dict,
    hostname: str,
) -> list[str]:
    """Every refusal the fragments earn, each with its message. Empty = ok.

    `groups` is the parsed `groups.toml`; `renames` the tree's rename table.

    >>> groups = {"group": {"a": {"c": [], "py": []}}}
    >>> problems = check({}, groups, {}, {}, "box-7")
    >>> problems[0].split(";")[0]
    'group a has no fragment in build/bench-runs/v<ver>/'
    """
    problems: list[str] = []
    listed = sorted(groups.get("group", {}))

    # One group, one fragment: a doubled group is two boxes claiming it.
    by_group: dict[str, list[str]] = {}
    for dirname, files in frags.items():
        by_group.setdefault(_meta(files)["group"], []).append(dirname)
    for g, dirs in sorted(by_group.items()):
        if len(dirs) > 1:
            problems.append(
                f"group {g} is in two fragments ({', '.join(dirs)}): one "
                "measurement per group"
            )
        if g not in listed:
            problems.append(
                f"fragment {dirs[0]} claims group {g}, which groups.toml "
                "does not list"
            )
    for g in listed:
        if g not in by_group:
            problems.append(
                f"group {g} has no fragment in build/bench-runs/v<ver>/; "
                "groups.toml lists " + ", ".join(listed)
            )

    # One commit: a set is one measurement of one tree.
    commits = {d: _meta(f)["commit"] for d, f in frags.items()}
    if len(set(commits.values())) > 1:
        pairs = ", ".join(
            f"{d} measured {c}" for d, c in sorted(commits.items())
        )
        problems.append(f"{pairs}: one release set measures one commit")

    # Toolchain: a key that differs between groups must be declared, and
    # every value must be one the declaration allows.
    tools = {d: _meta(f)["toolchain"] for d, f in frags.items()}
    # A fragment that does not name its interpreter cannot say what measured
    # it, so it is refused even when every fragment lacks the key alike.
    for key in sorted(NEVER_DECLARED):
        for d, t in sorted(tools.items()):
            if key not in t:
                problems.append(
                    f"{d} toolchain has no {key}: a fragment names the "
                    f"{key} it measured with"
                )
    for key in sorted({k for t in tools.values() for k in t}):
        values = {d: t.get(key) for d, t in sorted(tools.items())}
        if len({repr(v) for v in values.values()}) <= 1:
            continue
        if key in NEVER_DECLARED:
            shown = ", ".join(f"{d} {key} {v}" for d, v in values.items())
            problems.append(
                f"toolchain {key} differs between groups ({shown}): one "
                f"{key} per set, and {key} cannot be declared away"
            )
            continue
        if key not in declared:
            shown = ", ".join(f"{d} {key} {v}" for d, v in values.items())
            problems.append(
                f"toolchain {key} differs between groups ({shown}); declare "
                f"{key} in benchmarks/machines.toml with its values and a "
                "reason, or re-measure"
            )
            continue
        allowed = declared[key]["values"]
        for d, v in values.items():
            if v not in allowed:
                problems.append(
                    f"{d} {key} {v} is outside the values "
                    f"benchmarks/machines.toml allows for {key}: "
                    f"{', '.join(map(str, allowed))}"
                )

    # Ownership: a fragment holds only the rows its group owns.
    for d, files in sorted(frags.items()):
        g = _meta(files)["group"]
        if g not in listed:
            continue
        for name in FILES:
            for row in files[name].get("benchmarks", []):
                if not _owned(_suite(name), row, g, groups, renames):
                    problems.append(
                        f"{d}/{name} holds row {row.get('name')}, which group "
                        f"{g} does not own"
                    )

    # A hostname in any fragment document, at any depth.
    for d, files in sorted(frags.items()):
        for name in FILES:
            for p in br.hostname_problems(files[name], hostname):
                problems.append(f"{d}/{name} {p}")
    return problems


def assemble(frags: dict[str, dict], groups: dict) -> dict[str, dict]:
    """The four published documents, concatenated and merged.

    Groups are taken in name order, which is the order `groups.toml` lists
    them. The top-level `machine_info` is the first group's, as a published
    set has always carried one; every group's own `machine_info` is kept
    under `doppler_meta.groups[g]`, with its label, commit and toolchain.

    >>> assemble({}, {"group": {}})
    {}
    """
    if not frags:
        return {}
    by_group = {_meta(f)["group"]: f for f in frags.values()}
    order = [g for g in sorted(groups.get("group", {})) if g in by_group]
    first = by_group[order[0]]
    # `rerun` is each group's own (per file, #3685): it lives under the group.
    meta = {
        k: v
        for k, v in _meta(first).items()
        if k not in (*FRAGMENT_KEYS, "rerun")
    }
    # The set is one measurement of one tree (check() refuses a mix), so the
    # set's commit is the first group's, kept at the top level where the
    # commit readers look (#3693). Each group keeps its own under groups too.
    meta["commit"] = _meta(first)["commit"]
    meta["method"] = METHOD
    meta["groups"] = {
        g: {
            "machine": _meta(by_group[g])["machine"],
            "commit": _meta(by_group[g])["commit"],
            "toolchain": _meta(by_group[g])["toolchain"],
            "machine_info": by_group[g][FILES[0]]["machine_info"],
            "rerun": {
                name: by_group[g][name]["doppler_meta"].get("rerun")
                for name in FILES
            },
        }
        for g in order
    }
    out: dict[str, dict] = {}
    for name in FILES:
        doc = dict(first[name])
        doc["benchmarks"] = [
            row
            for g in order
            for row in by_group[g][name].get("benchmarks", [])
        ]
        # Each file carries only its own re-run record under each group, so a
        # reader of portable.json does not see the other three files' records.
        doc["doppler_meta"] = {
            **meta,
            "groups": {
                g: {**gm, "rerun": gm["rerun"][name]}
                for g, gm in meta["groups"].items()
            },
        }
        out[name] = doc
    return out


def refuse_existing(out: Path, ver: str) -> list[str]:
    """A refusal when a set is already published for `ver`: never rewritten.

    >>> refuse_existing(Path("/nonexistent"), "v0.90.0")
    []
    """
    dst = out / ver
    if dst.is_dir() and any(dst.iterdir()):
        return [
            f"benchmarks/published/{ver}/ already holds a set; a published "
            "set is never rewritten. Measure the next version."
        ]
    return []


def _committed(root: Path, commit: str, path: str) -> str | None:
    """A file as one commit holds it, or None when git cannot show it."""
    shown = subprocess.run(
        ["git", "-C", str(root), "show", f"{commit}:{path}"],
        capture_output=True,
        text=True,
    )
    return shown.stdout if shown.returncode == 0 else None


def check_published(root: Path = ROOT) -> list[str]:
    """Every method-2 published set held to its own groups record.

    Each set's rows, both builds and both suites, are each owned by one
    group in `doppler_meta.groups`, by `bench_select.owns`. Each group's row
    count per build equals `rows` in the `groups.toml` that set's commit
    recorded. A set not stamped method 2 is skipped: those predate the
    distributed run and are not held to it.

    Every method-2 document is checked for a hostname KEY at any depth
    (`hostname=""`: the key test only). The value test is not run here: it
    needs the name of the machine that measured the set, and the lint runs
    on a CI runner or a dev box whose name is no evidence about the set (a
    kernel release or a path can contain it). The value test runs in
    `check()` at assemble time, and in the writer in PR 3, where the
    measuring machine knows its own name.

    The counts come from `git show <commit>:benchmarks/groups.toml`, so a
    tree that moved since the record is named, not silently passed.
    """
    renames = br.read_renames(str(root))
    hostname = ""
    problems: list[str] = []
    for path in sorted(
        (root / "benchmarks" / "published").glob("*/portable.json")
    ):
        where = path.parent.name
        docs = {
            name: json.loads(path.with_name(name).read_text(encoding="utf-8"))
            for name in FILES
            if path.with_name(name).exists()
        }
        meta = docs.get(FILES[0], {}).get("doppler_meta", {})
        if meta.get("method") != METHOD:
            continue
        commit = meta.get("commit", "")
        for g, gm in meta.get("groups", {}).items():
            if gm.get("commit") != commit:
                problems.append(
                    f"{where}: group {g} measured {gm.get('commit')}, and "
                    f"the set's commit is {commit}"
                )
        raw = _committed(root, commit, "benchmarks/groups.toml")
        if raw is None:
            problems.append(
                f"{where}: commit {commit} has no benchmarks/groups.toml to "
                "read the row counts from"
            )
            continue
        at = bg.tomllib.loads(raw)
        for name, doc in docs.items():
            for p in br.hostname_problems(doc, hostname):
                problems.append(f"{where}/{name} {p}")
        for build in BUILDS:
            counts = dict.fromkeys(meta.get("groups", {}), 0)
            for suffix in ("", "-c"):
                name = f"{build}{suffix}.json"
                for row in docs.get(name, {}).get("benchmarks", []):
                    owners = [
                        g
                        for g in counts
                        if g in at.get("group", {})
                        and _owned(_suite(name), row, g, at, renames)
                    ]
                    if not owners:
                        problems.append(
                            f"{where}/{name}: row {row.get('name')} is owned "
                            "by no group in doppler_meta.groups"
                        )
                    for g in owners:
                        counts[g] += 1
            for g, n in sorted(counts.items()):
                want = at.get("group", {}).get(g, {}).get("rows")
                if want is not None and n != want:
                    problems.append(
                        f"{where}: {build} group {g} holds {n} rows; "
                        f"groups.toml at {commit} says {want}"
                    )
    return problems


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("version", nargs="?")
    ap.add_argument(
        "--check-published",
        action="store_true",
        help="lint: the method-2 published sets hold their groups' rows",
    )
    ap.add_argument("--runs", type=Path, default=RUNS)
    ap.add_argument("--out", type=Path, default=PUBLISHED)
    a = ap.parse_args(argv)
    if a.check_published:
        problems = check_published(ROOT)
        for p in problems:
            print(f"bench-assemble: {p}")
        return 2 if problems else 0
    if not a.version:
        ap.error("a version is required unless --check-published is given")
    ver = "v" + a.version.lstrip("v")

    groups = bg.load()
    declared, problems = load_declared()
    frags, bad = read_fragments(a.runs, ver)
    problems += bad
    problems += refuse_existing(a.out, ver)
    problems += check(
        frags,
        groups,
        declared,
        br.read_renames(str(ROOT)),
        socket.gethostname(),
    )
    if problems:
        print("bench-assemble: refusing to publish")
        for p in problems:
            print(f"  - {p}")
        return 2
    docs = assemble(frags, groups)
    dst = a.out / ver
    dst.mkdir(parents=True, exist_ok=True)
    for name, doc in docs.items():
        with (dst / name).open("w", encoding="utf-8") as fh:
            json.dump(doc, fh, indent=1)
            fh.write("\n")
    print(f"published {ver} from {len(frags)} groups")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
