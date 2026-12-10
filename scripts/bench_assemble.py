#!/usr/bin/env python3
"""Assemble a distributed release set from its groups' fragments (#3668).

Each box runs `make bench-interleaved VERSION=<ver> GROUP=<g>` and writes the
published shape restricted to the rows its group owns, one directory per
group under `build/bench-runs/<ver>/<g>/`. This script reads those
directories and writes the four published files to
`benchmarks/published/<ver>/`. It concatenates the `benchmarks` arrays and
merges the meta; it converts no value.

It refuses, before writing anything, a set that could not be one release:

- a mixed commit: the fragments measured different commits;
- a missing group: a group `groups.toml` lists has no fragment;
- a doubled group: two fragments claim the same group;
- an unknown group: a fragment claims a group `groups.toml` does not list;
- an undeclared toolchain difference: two groups measured on machines whose
  toolchain differs in a key `benchmarks/machines.toml` does not declare,
  or declares without a reason;
- a foreign row: a fragment holds a row its group does not own.

Usage:  python3 scripts/bench_assemble.py <ver> [--runs DIR] [--out DIR]
Exit 0 when the set is written; 2 on a refusal, naming each one.
"""

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import bench_groups as bg

ROOT = bg.ROOT
RUNS = ROOT / "build" / "bench-runs"
PUBLISHED = ROOT / "benchmarks" / "published"
MACHINES = ROOT / "benchmarks" / "machines.toml"
#: The four files a set publishes, and the suite each holds.
FILES = (
    "portable.json",
    "portable-c.json",
    "native.json",
    "native-c.json",
)
#: The published-set method a distributed run stamps (#3668).
METHOD = 2


def load_declared(path: Path = MACHINES) -> tuple[dict, list[str]]:
    """The declared toolchain differences, and the refusals about the file.

    A declaration is `[toolchain.<key>]` with a `reason`. A key declared with
    no reason is refused: the file says why a difference is allowed, and a
    bare key says nothing.

    >>> import tempfile
    >>> p = Path(tempfile.mkdtemp()) / "machines.toml"
    >>> _ = p.write_text('[toolchain.kernel]\\nreason = "M2 agrees"\\n')
    >>> load_declared(p)
    ({'kernel': 'M2 agrees'}, [])
    """
    if not path.exists():
        return {}, []
    import tomllib

    with path.open("rb") as fh:
        doc = tomllib.load(fh)
    declared, problems = {}, []
    for key, entry in doc.get("toolchain", {}).items():
        reason = str(entry.get("reason", "")).strip()
        if not reason:
            problems.append(
                f"benchmarks/machines.toml: toolchain.{key} declares no "
                "reason; say why the difference is allowed"
            )
        else:
            declared[key] = reason
    return declared, problems


def read_fragments(runs: Path, ver: str) -> dict[str, dict[str, dict]]:
    """Every group directory's four files, read, keyed by directory name.

    >>> read_fragments(Path("/nonexistent"), "v0.90.0")
    {}
    """
    base = runs / ver
    out: dict[str, dict[str, dict]] = {}
    if not base.is_dir():
        return out
    for gdir in sorted(p for p in base.iterdir() if p.is_dir()):
        out[gdir.name] = {
            name: json.loads((gdir / name).read_text(encoding="utf-8"))
            for name in FILES
            if (gdir / name).exists()
        }
    return out


def _meta(frag: dict) -> dict:
    """The meta of any file in one fragment; a fragment shares one."""
    return next(iter(frag.values()))["doppler_meta"]


def check(
    frags: dict[str, dict[str, dict]],
    groups: dict,
    declared: dict,
) -> list[str]:
    """Every refusal the fragments earn, each with its message. Empty = ok.

    `groups` is the parsed `groups.toml`. Messages name the directory and
    the group so the fix is one command, not a search.

    >>> check({}, {"group": {"a": {"c": [], "py": []}}}, {})
    ['group a has no fragment in build/bench-runs/<ver>/; groups.toml lists a']
    """
    problems: list[str] = []
    listed = sorted(groups.get("group", {}))

    # One group, one fragment: a doubled group is two boxes claiming it.
    by_group: dict[str, list[str]] = {}
    for dirname, files in frags.items():
        if not files:
            problems.append(f"{dirname}: no published files in this fragment")
            continue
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
                f"group {g} has no fragment in build/bench-runs/<ver>/; "
                "groups.toml lists " + ", ".join(listed)
            )

    # One commit: a set is one measurement of one tree.
    commits = {d: _meta(f)["commit"] for d, f in frags.items() if f}
    if len(set(commits.values())) > 1:
        pairs = ", ".join(
            f"{d} measured {c}" for d, c in sorted(commits.items())
        )
        problems.append(f"{pairs}: one release set measures one commit")

    # Toolchain: a difference between two groups is refused unless declared.
    tools = {d: _meta(f)["toolchain"] for d, f in frags.items() if f}
    names = sorted(tools)
    for i, a in enumerate(names):
        for b in names[i + 1 :]:
            for key in sorted(set(tools[a]) | set(tools[b])):
                va, vb = tools[a].get(key), tools[b].get(key)
                if va != vb and key not in declared:
                    problems.append(
                        f"{a} {key} {va} differs from {b} {key} {vb}; "
                        f"declare {key} in benchmarks/machines.toml with a "
                        "reason, or re-measure"
                    )

    # Ownership: a fragment holds only the rows its group owns.
    for d, files in frags.items():
        if not files:
            continue
        g = _meta(files)["group"]
        if g not in listed:
            continue
        spec = groups["group"][g]
        c, py = set(spec.get("c", [])), set(spec.get("py", []))
        for name in FILES:
            for row in files.get(name, {}).get("benchmarks", []):
                suite = "c" if name.endswith("-c.json") else "py"
                rid = _row_id(suite, row.get("name", ""))
                if rid and bg.row_owner(rid, c, py) is None:
                    problems.append(
                        f"{d}/{name} holds row {rid}, which group {g} does "
                        "not own"
                    )
    return problems


def assemble(
    frags: dict[str, dict[str, dict]], groups: dict
) -> dict[str, dict]:
    """The four published documents, concatenated and merged.

    Groups are taken in `groups.toml` order. The top-level `machine_info` is
    the first group's (the page reads each group's machine from
    `doppler_meta.groups`); `doppler_meta` takes the first group's record
    minus the per-group keys, adds `method` and `groups`.
    """
    order = [g for g in sorted(groups.get("group", {})) if g in _groups(frags)]
    by_name = {_meta(frags[d])["group"]: d for d in frags if frags[d]}
    first = frags[by_name[order[0]]]
    meta = {
        k: v
        for k, v in _meta(first).items()
        if k not in ("group", "machine", "toolchain")
    }
    meta["method"] = METHOD
    meta["groups"] = {
        g: {
            "machine": _meta(frags[by_name[g]])["machine"],
            "commit": _meta(frags[by_name[g]])["commit"],
            "toolchain": _meta(frags[by_name[g]])["toolchain"],
        }
        for g in order
    }
    out: dict[str, dict] = {}
    for name in FILES:
        doc = dict(first[name])
        doc["benchmarks"] = [
            row
            for g in order
            for row in frags[by_name[g]][name].get("benchmarks", [])
        ]
        doc["doppler_meta"] = meta
        out[name] = doc
    return out


def _row_id(suite: str, name: str) -> str:
    """A published row's id in `bench_groups`' form (`c:` or `py:` prefix).

    `suite` is `c` for a `*-c.json` file's rows and `py` for the rest.

    >>> _row_id("c", "HalfbandDecimator::execute[block=1024]")
    'c:HalfbandDecimator::execute[block=1024]'
    >>> _row_id("py", "bench_acc_cf64::test_bench_steps[1024]")
    'py:bench_acc_cf64::test_bench_steps[1024]'
    """
    return f"{'c' if suite == 'c' else 'py'}:{name}"


def check_published(root: Path = ROOT) -> list[str]:
    """Every method-2 published set's rows against its own groups record.

    Each row a set holds belongs to a group in `doppler_meta.groups`, and
    each group's row count in the portable file equals `rows` in the
    `groups.toml` that commit recorded. A set not stamped method 2 is
    skipped: those predate the distributed run and are not held to it.

    The count is read from the commit's own `groups.toml`
    (`git show <commit>:benchmarks/groups.toml`), so a tree that moved since
    the record is named, not silently passed.
    """
    import subprocess

    problems: list[str] = []
    for path in sorted((root / "benchmarks" / "published").glob("*/*.json")):
        if path.name != "portable.json":
            continue
        doc = json.loads(path.read_text(encoding="utf-8"))
        extra = path.with_name("portable-c.json")
        c_rows = (
            json.loads(extra.read_text(encoding="utf-8")).get("benchmarks", [])
            if extra.exists()
            else []
        )
        meta = doc.get("doppler_meta", {})
        if meta.get("method") != METHOD:
            continue
        where = path.parent.name
        groups_meta = meta.get("groups", {})
        commit = meta.get("commit", "")
        shown = subprocess.run(
            [
                "git",
                "-C",
                str(root),
                "show",
                f"{commit}:benchmarks/groups.toml",
            ],
            capture_output=True,
            text=True,
        )
        if shown.returncode != 0:
            problems.append(
                f"{where}: commit {commit} has no benchmarks/groups.toml to "
                "read the row counts from"
            )
            continue
        import tomllib

        at = tomllib.loads(shown.stdout).get("group", {})
        counts = dict.fromkeys(groups_meta, 0)
        rows = [("py", r) for r in doc.get("benchmarks", [])]
        rows += [("c", r) for r in c_rows]
        for suite, row in rows:
            rid = _row_id(suite, row.get("name", ""))
            owner = None
            for g in groups_meta:
                spec = at.get(g, {})
                if bg.row_owner(
                    rid, set(spec.get("c", [])), set(spec.get("py", []))
                ):
                    owner = g
                    break
            if owner is None:
                problems.append(
                    f"{where}: row {row.get('name')} is owned by no group "
                    "in doppler_meta.groups"
                )
            else:
                counts[owner] += 1
        for g, n in sorted(counts.items()):
            want = at.get(g, {}).get("rows")
            if want is not None and n != want:
                problems.append(
                    f"{where}: group {g} holds {n} rows; groups.toml at "
                    f"{commit} says {want}"
                )
    return problems


def _groups(frags: dict[str, dict[str, dict]]) -> set[str]:
    return {_meta(f)["group"] for f in frags.values() if f}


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
    frags = read_fragments(a.runs, ver)
    problems += check(frags, groups, declared)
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
