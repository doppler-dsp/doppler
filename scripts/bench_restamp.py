#!/usr/bin/env python3
"""Restamp a published benchmark set onto main's tree-identical commit.

A set is measured at some commit, and `doppler_meta.commit` records it.
When that commit lives on a release branch that is then squash- or
rebase-merged, main receives the same CONTENT under a different SHA, and
the stamp names a commit a reader cannot check out.
`make bench-commits-check` refuses that (#1322). This is the fix: the
numbers were measured on a tree, and the commit on main with exactly that
tree is the honest provenance for them.

For each `benchmarks/published/v<VERSION>/*.json`:

1. Resolve `doppler_meta.commit`. If the object is not local, fetch
   `commit_info.id`: pytest-benchmark's record of the literal checkout,
   the full SHA the abbreviation was cut from.
2. Take its tree and list the commits on `--base` with the same tree.
   Exactly one is required. Zero means the measured content never landed
   as-is, and two means the answer is ambiguous; both are refused, naming
   what was found.
3. Rewrite ONLY the commit stamps of the old commit, at the same
   abbreviation length: `doppler_meta.commit`, and
   `doppler_meta.groups.<g>.commit` where a group carries the same stamp
   (an assembled set has one per group, #3693). The file is edited as
   text, and the number of matches must equal the number of stamps; the
   result is parsed back and must differ from the original in exactly
   those fields. `commit_info.id` stays as it was: it records what was
   actually checked out, and the two disagreeing is the trace of a
   restamp, as in #1321.

A stamp already on `--base` is left alone, so a second run changes
nothing. Nothing is written unless every file in the set can be restamped.

Usage:  python3 scripts/bench_restamp.py VERSION [--base REF] [--root DIR]
"""

from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path

# The gate's own reads: what a commit resolves to and whether main has it.
# One home, so the restamp cannot disagree with the gate it exists to pass.
from check_bench_commits import PUBLISHED, SHA, git, resolve, verdict

ROOT = Path(__file__).resolve().parent.parent


class RestampError(Exception):
    """A file in the set cannot be restamped; nothing is written."""


def _target(root: Path, name: str, data: dict, base: str) -> str | None:
    """The abbreviated commit to stamp, or None when already on base."""
    old = data["doppler_meta"]["commit"]
    if not SHA.fullmatch(old):
        raise RestampError(f"{name}: {old!r} is not a commit SHA")
    sha = resolve(root, old)
    full = data.get("commit_info", {}).get("id", "")
    if sha is None and full.startswith(old):
        git(root, "fetch", "-q", "origin", full)
        sha = resolve(root, old)
    if sha is None:
        raise RestampError(
            f"{name}: {old} is not in this repository and could not be "
            f"fetched (commit_info.id {full or 'absent'})"
        )
    if verdict(root, sha, base) is None:
        return None
    tree = git(root, "rev-parse", f"{sha}^{{tree}}").stdout.strip()
    log = git(root, "log", "--format=%H %T", base).stdout.split("\n")
    matches = [h for h, _, t in (ln.partition(" ") for ln in log) if t == tree]
    if len(matches) != 1:
        found = ", ".join(m[:12] for m in matches) or "none"
        stale = (
            f"; if {base} is behind, fetch it first (`git fetch origin`)"
            if not matches
            else ""
        )
        raise RestampError(
            f"{name}: {old} has tree {tree[:12]}, and {len(matches)} "
            f"commit(s) on {base} have it ({found}); restamping needs "
            f"exactly one{stale}"
        )
    new = matches[0][: len(old)]
    if resolve(root, new) != matches[0]:
        raise RestampError(
            f"{name}: {new} is ambiguous at {len(old)} characters"
        )
    return new


def _stamps(name: str, meta: dict, old: str) -> list[dict]:
    """The objects in ``doppler_meta`` that stamp ``old``: the set's own
    commit, and each group's (#3693). An assembled set keeps its one
    measurement's commit at both places, so all of them are restamped
    together.

    A group that names any other commit is refused here, before anything
    is written: restamping only the top level would leave a set that
    ``check_published`` in ``bench_assemble`` refuses. The restamp reads a
    published file, not assembler output, so it must not trust that the
    file was assembled.

    >>> m = {"commit": "a", "groups": {"g": {"commit": "a"}}}
    >>> len(_stamps("set.json", m, "a"))
    2
    """
    found = [meta]
    for group_name, group in meta.get("groups", {}).items():
        got = group.get("commit") if isinstance(group, dict) else None
        if got != old:
            raise RestampError(
                f"{name}: group {group_name} measured {got}, and the set's "
                f"commit is {old}; restamping would leave the set refused, "
                f"so no file is written"
            )
        found.append(group)
    return found


def _rewrite(name: str, text: str, old: str, new: str) -> str:
    """``text`` with every commit stamp of ``old`` changed to ``new``,
    and nothing else.

    The text edit is checked against the parsed structure: the number of
    ``"commit": "<old>"`` spellings in the file must equal the number of
    stamps ``_stamps`` finds, so a stray match elsewhere refuses, and the
    result must parse to the original with exactly those stamps changed.
    """
    want = json.loads(text)
    stamps = _stamps(name, want["doppler_meta"], old)
    count = len(stamps)
    for s in stamps:
        s["commit"] = new
    pat = re.compile(r'("commit"\s*:\s*")' + re.escape(old) + '"')
    hits = len(pat.findall(text))
    if hits != count:
        raise RestampError(
            f'{name}: "commit": "{old}" appears {hits} times but the set '
            f"stamps it {count} time(s); refusing to guess which to rewrite"
        )
    out = pat.sub(lambda m: m.group(1) + new + '"', text)
    if json.loads(out) != want:
        raise RestampError(
            f"{name}: the edit changed more than the commit stamps"
        )
    return out


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("version", help="X.Y.Z, as the release directory names it")
    ap.add_argument("--base", default="origin/main")
    # --root exists for this script's own test, which builds a throwaway
    # repository whose main has 0, 1 or 2 commits with the measured tree.
    ap.add_argument("--root", type=Path, default=ROOT)
    args = ap.parse_args()
    root = args.root
    if resolve(root, args.base) is None:
        print(
            f"bench-restamp: base ref {args.base} not found -- fetch it "
            "(`git fetch origin`) before restamping onto it"
        )
        return 1
    d = root / PUBLISHED / f"v{args.version.removeprefix('v')}"
    files = sorted(d.glob("*.json"))
    if not files:
        print(f"bench-restamp: no published set at {d}")
        return 1

    edits: dict[Path, tuple[str, str, str]] = {}
    try:
        for path in files:
            text = path.read_text(encoding="utf-8")
            data = json.loads(text)
            new = _target(root, path.name, data, args.base)
            if new is not None:
                old = data["doppler_meta"]["commit"]
                edits[path] = (old, new, _rewrite(path.name, text, old, new))
    except RestampError as e:
        print(f"bench-restamp: refused, nothing written -- {e}")
        return 1

    for path, (old, new, out) in edits.items():
        path.write_text(out, encoding="utf-8")
        print(f"bench-restamp: {d.name}/{path.name}: {old} -> {new}")
    if not edits:
        print(f"bench-restamp: {d.name} already names commits on {args.base}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
