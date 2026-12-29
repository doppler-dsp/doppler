#!/usr/bin/env python3
"""Gate: a retired identifier stays retired.

A rename is not finished when the build goes green -- it is finished when the
old name appears nowhere. Those two are not the same event, and the gap
between them is where this repository has already been bitten:
`fec_` -> `ccsds_tm_` (doppler#828) renamed 30 symbols across 31 files, went
green, passed every gate, and left `FEC_CCSDS_ASM` and `FEC_CONV_K` behind --
in a public header, under the very prefix the rename existed to remove. The
PR body asserted one of them was already gone. A compiler cannot notice: both
names still compiled, because both still existed.

So the rule is data rather than vigilance. `scripts/.retired-names` lists the
patterns that must not reappear, one per line, with the replacement:

    <regex><TAB><what to use instead>

Every hand-written file in the scanned trees is checked. Generated trees are
excluded because they are regenerated from the sources that are checked --
gating both would report the same defect twice and make the fix order matter.

**This list only GROWS, and each row only ever goes to zero occurrences.**
Retiring a name means adding its row here in the same commit that renames it,
which is what makes the next rename's stragglers a failure rather than a
discovery months later.

Usage:  python3 scripts/check_retired_names.py
Exit 0 when no retired name occurs anywhere in the scanned trees.
"""

from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
RETIRED = Path(__file__).parent / ".retired-names"

# Hand-written trees. `docs/c-api` and `build` are generated from `native/`,
# and `.git` is not source.
SCAN_DIRS = (
    "native",
    # The jm manifests: hand-written, and a comment in one carried a retired
    # restore contract for months after the code had moved (#1894).
    "objects",
    # ... and since jm 0.114's fragment layout, every [module.X] table: 35
    # hand-written files that fell out of the scan the day they moved here.
    "modules",
    "examples",
    "example-projects",
    "src/doppler",
    "scripts",
    "changelog.d",
    "docs",
    ".github",
)
SCAN_FILES = (
    "Makefile",
    "CMakeLists.txt",
    "just-makeit.toml",
    "mkdocs.yml",
    "bootstrap.toml",
)
# `.venv`/`site-packages` are INSTALLED trees, not source: the downstream
# example syncs a virtualenv under `examples/`, and an installed copy of
# doppler's own stubs then carries every name this gate is asked about. That
# made a rename unfinishable on any machine that had built the example --
# six occurrences the committing repo does not contain and cannot fix --
# while a fresh CI checkout, which has no venv yet, passed. A gate whose
# verdict depends on what happens to be installed is not measuring the
# source. Everything here is either generated from `native/` or not ours.
SKIP_PARTS = frozenset(
    {
        "build",
        "docs/c-api",
        "__pycache__",
        ".git",
        ".venv",
        "site-packages",
        "node_modules",
    }
)
# Dated measurement records: the tree as it was measured, never edited to
# follow a rename (see main()).
RECORDS = (
    "docs/design/frame-description-measurements.md",
    # acq's measurements, by the names it had then (#2752 step 3.4b moved
    # it into the correlator): the records and the scripts they ran.
    "docs/design/acq-surface-measurements.md",
    "docs/design/async-dsss-receiver-measurements.md",
    # and the scripts two of its dated runs were read with.
    "docs/design/async-dsss-receiver-measurements/final-9ce208250/STATUS",
    "docs/design/async-dsss-receiver-measurements/final-9ce208250/read_ghosts.py",
    "docs/design/async-dsss-receiver-measurements/run-b-34cfdce9b/read_b.py",
    "docs/design/acq-surface-measurements/equiv-2825/sabotage.py",
    "docs/design/acq-surface-measurements/schedules-2831/sabotage.py",
)
# Rename codemods and their tests: each names every old identifier it
# rewrites (see main()).
RENAME_TOOLS = (
    "scripts/codemod_correlator_rename.py",
    "src/doppler/tests/test_codemod_correlator_rename.py",
    "scripts/prefix-names.txt",
    "src/doppler/tests/test_rename_prefix_gate.py",
    # The guide that shows a caller the second one.
    "docs/guide/c-names.md",
)

# `.cmake`: a hand-owned `<obj>_extra.cmake` names C functions in its
# compile definitions, and #2752 3.4b's rename left one stale there that
# no file this gate read could show.
# `.cpp`, `.hpp`: the C++ example project calls the C library by name.
SUFFIXES = frozenset(
    {
        ".c",
        ".h",
        ".cpp",
        ".hpp",
        ".py",
        ".md",
        ".txt",
        ".toml",
        ".yml",
        ".yaml",
        ".sh",
        ".pyi",
        ".cmake",
    }
)


def rows(
    path: Path = RETIRED,
) -> list[tuple[re.Pattern[str], str, str]]:
    """Parse `.retired-names` into (compiled, raw pattern, replacement).

    `path` defaults to this repo's list; `check_retired_symbols.py` reads
    the same rows through here, pointed at a seeded tree in its tests.
    """
    out: list[tuple[re.Pattern[str], str, str]] = []
    for n, line in enumerate(path.read_text().splitlines(), 1):
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        if "\t" not in line:
            print(
                f"{path.name}:{n}: expected '<regex>\\t<replacement>'",
                file=sys.stderr,
            )
            sys.exit(2)
        pat, repl = line.split("\t", 1)
        out.append((re.compile(pat), pat, repl.strip()))
    return out


def _files() -> list[Path]:
    seen: list[Path] = []
    for name in SCAN_FILES:
        p = ROOT / name
        if p.is_file():
            seen.append(p)
    for d in SCAN_DIRS:
        base = ROOT / d
        if not base.is_dir():
            continue
        for p in base.rglob("*"):
            if not p.is_file() or p.suffix not in SUFFIXES:
                continue
            if _skipped(p.relative_to(ROOT).as_posix()):
                continue
            seen.append(p)
    return seen


def _skipped(rel: str) -> bool:
    """True when the repo-relative POSIX path *rel* is not ours to scan.

    Whole components, never a string prefix: `.github/...` starts with
    `.git`, and a bare startswith() skipped every workflow file -- found the
    day `.github` was added to SCAN_DIRS and a sabotaged workflow still
    passed. Multi-component entries (`docs/c-api`) match as a leading run.
    """
    parts = rel.split("/")
    for skip in SKIP_PARTS:
        sp = skip.split("/")
        if len(sp) == 1:
            if skip in parts:
                return True
        elif parts[: len(sp)] == sp:
            return True
    return False


def main() -> int:
    declared = rows()
    if not declared:
        print("retired-names: no retired names declared")
        return 0

    # This file necessarily contains every retired name, in the prose that
    # explains why. So does its data file.
    exempt = {RETIRED.resolve(), Path(__file__).resolve()}

    # ...and so does the changelog entry that ANNOUNCES a retirement. Naming
    # the old identifier is the entry's whole job: someone upgrading greps
    # their own tree for `next_pow2` and has to land on the note that says
    # what replaced it. Narrow on purpose -- `changelog.d` holds release
    # prose and nothing that compiles or imports, so a name surviving here
    # cannot be a call site. The FULL CHANGELOG.md is assembled from these
    # and is likewise prose.
    exempt_dirs = (ROOT / "changelog.d",)
    # ...and a DATED MEASUREMENT RECORD, for the same reason: it states what
    # the tree held on the day it was measured, and editing it to satisfy a
    # later rename would rewrite the evidence. Named file by file, so a
    # design page that describes the present is still held to the rule.
    exempt |= {(ROOT / rel).resolve() for rel in RECORDS}
    # ...and a RENAME TOOL with its test: the codemod's table IS the list of
    # old names, so it cannot do its job without them. Named file by file.
    exempt |= {(ROOT / rel).resolve() for rel in RENAME_TOOLS}

    hits: list[str] = []
    for path in _files():
        rp = path.resolve()
        if rp in exempt or any(d in rp.parents for d in exempt_dirs):
            continue
        try:
            text = path.read_text(encoding="utf-8")
        except (UnicodeDecodeError, OSError):
            continue
        for compiled, pat, repl in declared:
            for n, line in enumerate(text.splitlines(), 1):
                if compiled.search(line):
                    rel = path.relative_to(ROOT).as_posix()
                    hits.append(f"  {rel}:{n}: {pat} -> use {repl}")

    if hits:
        print(f"retired-names: {len(hits)} occurrence(s) of a retired name.")
        print("\n".join(sorted(hits)))
        print(
            "\nA rename is finished when the old name appears NOWHERE. Fix"
            " the\noccurrences above; do not add a row to"
            f" {RETIRED.name} for them."
        )
        return 1

    print(
        f"retired-names: OK — {len(declared)} retired pattern(s),"
        " 0 occurrences"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
