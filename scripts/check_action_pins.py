#!/usr/bin/env python3
"""Gate: every GitHub action is pinned by commit, its version in a comment.

``uses: owner/action@v7`` runs whatever ``v7`` points at when the job starts.
A tag can be moved and a branch moves by design, so the code that runs can
change with no commit here. The one that mattered most was
``pypa/gh-action-pypi-publish@release/v1``: a branch, in the job that holds
the right to publish to PyPI (doppler#4152). A commit id cannot move.

Every ``uses:`` in ``.github/`` and in any ``action.yml`` is one of:

- ``owner/repo[/path]@<40 hex digits>  # vX.Y.Z``: the commit, and the exact
  release it is. The version is the LAST thing on the line, because that is
  what dependabot rewrites with the commit: it updates a comment only when
  the comment ends with the old version, and a stale one says a version that
  does not run;
- ``./path``: this repository's own, at the same commit as the workflow;
- ``docker://image@sha256:<64 hex digits>``: an image by digest.

Anything else fails: a tag, a branch, a short id, no ref at all, a commit
with no version comment, a comment naming only a major version.

What it cannot see: that the commit IS the version its comment names, or that
it belongs to the action's repository. Both need the network, which a lint
does not use. Resolve a new pin through the API::

    gh api repos/OWNER/REPO/commits/vX.Y.Z -q .sha

A vendored workflow is held to the same rule. Pin it in canonical and
re-vendor: an edit here is refused as drift.

Usage:  python3 scripts/check_action_pins.py [--root DIR]
Exit 0 when every action is pinned; 1 naming each one that is not, and when
no ``uses:`` was found at all, since then nothing was checked.
"""

from __future__ import annotations

import argparse
import re
import subprocess
import sys
from pathlib import Path

import yaml

ROOT = Path(__file__).resolve().parent.parent

_COMMIT = re.compile(r"[\w.-]+/[\w./-]+@[0-9a-f]{40}")
_DIGEST = re.compile(r"docker://[^@\s]+@sha256:[0-9a-f]{64}")
#: What follows a commit on its line: the exact release, and nothing after.
_VERSION = re.compile(r"\s+#\s*v\d+\.\d+\.\d+\s*")


def _files(root: Path) -> list[str]:
    """Tracked workflows and action definitions, less ``vendor/``; every
    such file under ``root`` when it is not a checkout."""
    if (root / ".git").exists():
        out = subprocess.run(
            ["git", "-C", str(root), "ls-files", "-z"],
            capture_output=True,
            text=True,
            check=True,
        ).stdout
        paths = [p for p in out.split("\0") if p]
    else:
        paths = [
            f.relative_to(root).as_posix()
            for f in root.rglob("*")
            if f.is_file()
        ]
    return sorted(
        p
        for p in paths
        if p.endswith((".yml", ".yaml"))
        and not p.startswith("vendor/")
        and (
            p.startswith(".github/")
            or p.rsplit("/", 1)[-1] in ("action.yml", "action.yaml")
        )
    )


def _uses(node: yaml.Node | None) -> list[yaml.ScalarNode]:
    """The value of every ``uses`` key under ``node``.

    Read from the parsed tree, not by a line pattern, so quotes, flow style
    and any spacing are seen, and a comment or a ``run:`` script that
    mentions ``uses:`` is not.
    """
    found: list[yaml.ScalarNode] = []
    if isinstance(node, yaml.MappingNode):
        for key, value in node.value:
            if key.value == "uses" and isinstance(value, yaml.ScalarNode):
                found.append(value)
            found += _uses(value)
    elif isinstance(node, yaml.SequenceNode):
        for item in node.value:
            found += _uses(item)
    return found


def problem(ref: str, rest: str) -> str | None:
    """What is wrong with ``ref``, given the ``rest`` of its line."""
    if ref.startswith("./") or _DIGEST.fullmatch(ref):
        return None
    if not _COMMIT.fullmatch(ref):
        return "not pinned by a full commit id"
    if not _VERSION.fullmatch(rest):
        return "the line does not end with its version, `# vX.Y.Z`"
    return None


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--root", type=Path, default=ROOT)
    root = ap.parse_args().root.resolve()

    bad: list[str] = []
    seen = 0
    for rel in _files(root):
        text = (root / rel).read_text(encoding="utf-8")
        lines = text.splitlines()
        for node in _uses(yaml.compose(text, Loader=yaml.SafeLoader)):
            seen += 1
            # A block scalar's end mark is past its last line, and past the
            # file's when it ends the file; its value never ends in a comment.
            end = node.end_mark
            rest = "" if node.style in ("|", ">") else lines[end.line]
            rest = rest[end.column :]
            why = problem(node.value, rest)
            if why:
                line = node.start_mark.line + 1
                bad.append(f"{rel}:{line}: {node.value}: {why}")
    if seen == 0:
        print("check_action_pins: no `uses:` found -- nothing was checked")
        return 1
    for b in bad:
        print(f"check_action_pins: {b}")
    if bad:
        print(
            "\n  Pin an action by commit, its exact release in a comment "
            "(doppler#4152):\n"
            "    uses: owner/action@<40 hex digits>  # vX.Y.Z\n"
            "  gh api repos/OWNER/ACTION/commits/vX.Y.Z -q .sha"
        )
        return 1
    print(
        f"check_action_pins: OK -- {seen} `uses:`, every action pinned by "
        "commit with its version"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
