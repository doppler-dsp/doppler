#!/usr/bin/env python3
"""Refuse a new saved run in a ``*-measurements/`` folder under ``docs/``.

Evidence is a committed command, its seeds, and a claim it can turn red
(docs/dev/contributing/adding-algorithms.md, "Four places evidence lives").
A folder of one commit's output is none of them: nothing goes red when the
library stops printing it (doppler#4112).

A file under ``docs/**/<page>-measurements/`` is accepted when

- it is a script the Makefile runs both ways: ``<script> measure`` in a
  recipe, which takes the data again, and ``<script> --check`` in
  ``DOCS_CHECK_PRE_CMDS``, which ``make lint`` runs; or
- such a script **in its own folder** names it, in a string of its code; or
- it is listed in ``scripts/.measurement-files``, the files there before the
  rule. The list only shrinks: an entry the merge base did not have fails,
  and so does an entry whose file is gone.

**Run** means that the command starts the line, as
``$(UV) run python <script> measure``, and that its failure is make's. An
``echo`` of it is not a run, nor is one behind a ``#`` or a ``-``, or one
with more on its line than ``--check``, or than ``measure`` and its plain
arguments (``|| true``, ``; true``, ``| tee log``).

**Named** means a string that is the file's name, or a path that ends in it.
A name in a comment or a sentence does not count, and neither does one put
together at run time: such a script lists its files.

Its own folder and not one above, because a run folder dropped beside a
record script is exactly what the rule refuses.

What it cannot see is for the reviewer: that ``measure`` really takes the
data again and writes the files it names, that a listed file was not replaced
by a new run's output, and a run saved in a folder of another name. It reads
the Makefile's text and not what make makes of it, so a ``measure`` in a
``define`` that nothing calls counts as run, and so does a ``--check`` inside
an ``ifdef`` that is never set.
"""

from __future__ import annotations

import argparse
import ast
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
FOLDER = re.compile(r"^docs/(?:[^/]+/)*[^/]+-measurements/")
#: A command that runs a script of such a folder, from the start of a line.
RUN = r"(?:(?:\$\(UV\)|uv) run )?python3? +(docs/\S+-measurements/\S+\.py)"
#: The rest of its line: plain arguments, and no shell that could go on after
#: it fails or take its exit code.
ARGS = r"(?:[ \t]+[^\s;|&#]+)*[ \t]*"


def entries(text: str) -> list[str]:
    """The paths a list holds, one a line; ``#`` lines and blanks out."""
    lines = (raw.strip() for raw in text.splitlines())
    return [line for line in lines if line and not line.startswith("#")]


def committed(root: Path) -> set[str]:
    """Every measurement file git tracks or would add."""
    out = subprocess.run(
        ["git", "ls-files", "-z", "-co", "--exclude-standard", "docs"],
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


def run_scripts(makefile: str) -> set[str]:
    """The scripts the Makefile both measures and checks with.

    >>> mk = '''
    ... define DOCS_CHECK_PRE_CMDS
    ... $(UV) run python docs/design/a-measurements/r.py --check
    ... endef
    ... a:
    ... \\t@$(UV) run python docs/design/a-measurements/r.py \\\\
    ... \\t    measure
    ... '''
    >>> run_scripts(mk)
    {'docs/design/a-measurements/r.py'}
    >>> run_scripts(mk.replace("measure\\n", "--write\\n"))
    set()
    >>> run_scripts(mk.replace("@$(UV)", "@echo $(UV)"))
    set()
    >>> run_scripts(mk.replace("measure", "measure || true"))
    set()
    """
    text = re.sub(r"\\\n\s*", " ", makefile)
    block = re.search(rf"^define {CHECKS}$(.*?)^endef$", text, re.M | re.S)
    checks = block[1] if block else ""
    checked = re.findall(rf"^[ \t]*[@+]*{RUN} +--check[ \t]*$", checks, re.M)
    measured = re.findall(rf"^\t[@+]*{RUN} +measure{ARGS}$", text, re.M)
    return set(checked) & set(measured)


def names(source: str) -> set[str]:
    """The file names in a script's strings.

    >>> sorted(names("# a.csv\\nx = D / 'b.csv', 'out/c.csv', 'not d.csv'"))
    ['b.csv', 'c.csv', 'not d.csv']
    """
    return {
        node.value.rpartition("/")[2]
        for node in ast.walk(ast.parse(source))
        if isinstance(node, ast.Constant) and isinstance(node.value, str)
    }


def accounted(root: Path, makefile: str) -> set[str]:
    """Every path a script the Makefile runs answers for, itself included."""
    out = set()
    for script in run_scripts(makefile):
        path = root / script
        if path.is_file():
            folder = posixpath.dirname(script)
            found = names(path.read_text(encoding="utf-8"))
            out |= {script} | {f"{folder}/{name}" for name in found}
    return out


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
    makefile = (root / "Makefile").read_text(encoding="utf-8")
    new = sorted(files - set(listed) - accounted(root, makefile))
    problems = [
        f"{LIST}: {path} was ADDED -- the list may only shrink"
        for path in added
    ]
    problems += [
        f"{LIST}: {path} is gone -- take its line out"
        for path in sorted(set(listed) - files)
    ]
    problems += [
        f"{path}: saved output, and no script beside it that make both "
        "measures and checks with names it"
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
