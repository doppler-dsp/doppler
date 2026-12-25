#!/usr/bin/env python3
"""Refuse a new saved run under ``docs/design/*-measurements/``.

Evidence is a committed command, its seeds, and a claim it can turn red
(docs/dev/contributing/adding-algorithms.md, "Four places evidence lives").
A folder of one commit's output is none of them: nothing goes red when the
library stops printing it (doppler#4112).

A file under ``docs/design/<page>-measurements/`` is accepted when

- a script **in its own folder** is run by the Makefile as
  ``<script> measure``, which takes the data again, and as
  ``<script> --check`` in ``DOCS_CHECK_PRE_CMDS``, which ``make lint`` runs;
  or
- it is listed in ``scripts/.measurement-files``, the files there before the
  rule. The list only shrinks: an entry the merge base did not have fails,
  and so does an entry whose file is gone.

Its own folder and not one above, because a run folder dropped beside a
record script is exactly what the rule refuses. The gate reads what the
Makefile runs, not what a script does: that ``measure`` really takes the
data again is for the reviewer.
"""

from __future__ import annotations

import argparse
import posixpath
import re
import subprocess
import sys
from pathlib import Path

from _gitbase import BaseUnreadableError, added_since_base, in_git_repo

ROOT = Path(__file__).resolve().parent.parent
LIST = "scripts/.measurement-files"
SELF = "scripts/check_evidence.py"
CHECKS = "DOCS_CHECK_PRE_CMDS"
FOLDER = re.compile(r"^docs/design/[^/]+-measurements/")


def entries(text: str) -> list[str]:
    """The paths a list holds, one a line; ``#`` lines and blanks out."""
    lines = (raw.strip() for raw in text.splitlines())
    return [line for line in lines if line and not line.startswith("#")]


def committed(root: Path) -> set[str]:
    """Every measurement file git tracks or would add."""
    out = subprocess.run(
        ["git", "ls-files", "-z", "-co", "--exclude-standard", "docs/design"],
        cwd=root,
        capture_output=True,
        encoding="utf-8",
        check=True,
    ).stdout
    return {
        path
        for path in out.split("\0")
        if FOLDER.match(path) and (root / path).is_file()
    }


def kept_folders(makefile: str) -> set[str]:
    """Folders with a script the Makefile both measures and checks with.

    >>> mk = '''
    ... define DOCS_CHECK_PRE_CMDS
    ... python docs/design/a-measurements/r.py --check
    ... endef
    ... a:
    ... \\tpython docs/design/a-measurements/r.py \\\\
    ... \\t    measure
    ... '''
    >>> kept_folders(mk)
    {'docs/design/a-measurements'}
    >>> kept_folders(mk.replace("measure\\n", "--write\\n"))
    set()
    """
    text = "\n".join(
        line
        for line in re.sub(r"\\\n\s*", " ", makefile).splitlines()
        if not line.lstrip("\t @-").startswith("#")
    )
    block = re.search(rf"^define {CHECKS}$(.*?)^endef$", text, re.M | re.S)
    script = r"(docs/design/[^/\s]+-measurements/\S+)"
    checked = set(
        re.findall(rf"{script} +--check\b", block[1] if block else "")
    )
    measured = set(re.findall(rf"^\t.*?{script} +measure\b", text, re.M))
    return {posixpath.dirname(path) for path in checked & measured}


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--base", default="origin/main")
    # --root is for this gate's own test, which builds throwaway repositories.
    ap.add_argument("--root", type=Path, default=ROOT)
    args = ap.parse_args()
    root = args.root
    if not in_git_repo(root):
        print(f"evidence-check: {root} is not a git checkout")
        return 1

    listing = root / LIST
    listed = entries(
        listing.read_text(encoding="utf-8") if listing.exists() else ""
    )
    try:
        added = added_since_base(
            root, args.base, LIST, listed, entries, since=SELF
        )
    except BaseUnreadableError:
        print(
            f"evidence-check: cannot read {LIST} at the merge base with "
            f"{args.base}.\n  Fetch the base."
        )
        return 1

    files = committed(root)
    kept = kept_folders((root / "Makefile").read_text(encoding="utf-8"))
    new = sorted(
        path
        for path in files - set(listed)
        if posixpath.dirname(path) not in kept
    )
    problems = [
        f"{LIST}: {path} was ADDED -- the list may only shrink"
        for path in added
    ]
    problems += [
        f"{LIST}: {path} is gone -- take its line out"
        for path in sorted(set(listed) - files)
    ]
    problems += [
        f"{path}: saved output with no make target that both takes it "
        "again and checks it"
        for path in new
    ]
    if problems:
        print("evidence-check: FAIL")
        for problem in problems:
            print(f"  {problem}")
        print(
            "  Evidence is a command that runs. Commit the harness, its "
            "seeds and a --check\n  that can go red, quote the number with "
            "the command and the commit, and leave\n  the run's files in "
            "build/. See docs/dev/contributing/adding-algorithms.md,\n"
            '  "Four places evidence lives".'
        )
        return 1
    print(
        f"evidence-check: OK -- {len(files)} measurement file(s), "
        f"{len(listed)} listed from before the rule"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
