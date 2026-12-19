#!/usr/bin/env python3
"""Refuse a commit message that names a machine this checkout knows.

A commit message is published the moment it is pushed, so the name of a
developer's machine written into one is a leak that no later commit can take
back. This is how it happened: a branch's messages named two of the owner's
machines, and the branch had to be rewritten and force-pushed.

The names are the set :func:`bench_report.machine_names` derives at run time:
this machine's own name, the ``Host`` aliases and ``HostName`` values in
``~/.ssh/config``, and tailscale peers. Nothing in the set is written to the
repository, so a list of names here cannot leak them.

Two modes, one rule
-------------------
``make lint-commit-hostnames`` (the default) scans every commit from the
merge base with ``origin/main`` to HEAD. It is the leg that matters: builders
run ``make lint`` before they say a branch is ready, and it needs no hook
installed. ``--message FILE`` scans one message, which the commit-msg hook
calls as the early warning, before the commit exists.

In CI the set is only the runner's own name, so a check run there passes.
That is the intent, not a gap: CI cannot know the names a developer's machine
knows, and the local run is the one that can refuse them.

Output
------
A match prints the commit, and the first three characters of the name, never
the name. A failing report therefore does not itself publish the set.

>>> import subprocess
>>> import sys
>>> subprocess.run(
...     [sys.executable, __file__, "--help"], capture_output=True
... ).returncode
0
"""

from __future__ import annotations

import argparse
import pathlib
import subprocess
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import bench_report as br
from _identity import placeholder_email

#: The branch point every commit of a PR is measured from.
BASE = "origin/main"


def _git(*args: str, cwd: pathlib.Path) -> subprocess.CompletedProcess:
    return subprocess.run(
        ["git", *args], cwd=cwd, capture_output=True, text=True, check=False
    )


def _range_log(cwd: pathlib.Path, fmt: str) -> list[list[str]] | None:
    """One list of fields per commit from the merge base to HEAD, split on
    the separators *fmt* writes. None when there is no ``origin/main`` to
    measure from (a checkout with no remote), so the caller can say so
    instead of passing silently.
    """
    mb = _git("merge-base", BASE, "HEAD", cwd=cwd)
    if mb.returncode != 0:
        return None
    log = _git(
        "log", f"--format={fmt}\x1e", f"{mb.stdout.strip()}..HEAD", cwd=cwd
    )
    out = []
    for rec in log.stdout.split("\x1e"):
        if rec.strip():
            out.append(rec.lstrip("\n").split("\x1f"))
    return out


def range_messages(cwd: pathlib.Path) -> list[tuple[str, str]] | None:
    """``(sha, message)`` for each commit from the merge base to HEAD.

    None when there is no ``origin/main`` to measure from; see
    :func:`_range_log`.
    """
    rows = _range_log(cwd, "%H%x1f%B")
    if rows is None:
        return None
    return [(sha.strip(), body) for sha, body in rows]


def range_placeholders(cwd: pathlib.Path) -> list[str] | None:
    """One problem line per commit in the range whose author or committer
    carries a placeholder identity, or None when there is no base.

    The rule is :func:`_identity.placeholder_email`, the one ``make train``
    also applies. The address itself is not printed: the line names the
    commit and the role only.

    >>> range_placeholders(pathlib.Path("/nonexistent")) is None
    True
    """
    rows = _range_log(cwd, "%H%x1f%ae%x1f%ce")
    if rows is None:
        return None
    problems = []
    for sha, author, committer in rows:
        for role, email in (("authored", author), ("committed", committer)):
            if placeholder_email(email.strip()):
                problems.append(
                    f"{sha[:9]} is {role} by a placeholder identity (the "
                    "email's domain has no dot): amend it with "
                    "`git commit --amend --reset-author`, or rebase to fix"
                )
                break
    return problems


def report(label: str, text: str, names: frozenset) -> list[str]:
    """The lines a message that names a known machine produces, or none."""
    hits = br.name_hits(text, names)
    if not hits:
        return []
    return [
        f"{label}: the message names a machine this checkout knows "
        f"(begins {hits[0][:3]!r}). Describe the machine by its type, "
        "for example 'an 18-core aarch64 box under WSL2'."
    ]


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument(
        "--repo",
        default=str(pathlib.Path(__file__).resolve().parent.parent),
        help="repository to scan (a test points this at its fixture)",
    )
    ap.add_argument(
        "--message",
        metavar="FILE",
        help="scan one message file (the commit-msg hook's argument) "
        "instead of the branch's commits",
    )
    ap.add_argument(
        "--tailscale-cmd",
        default="tailscale",
        help="the tailscale command to ask for peer names; a test names a "
        "binary that does not exist, so the source is absent",
    )
    args = ap.parse_args(argv)

    cwd = pathlib.Path(args.repo)
    names = br.machine_names(repo=cwd, tailscale_cmd=args.tailscale_cmd)
    problems: list[str] = []

    if args.message:
        msg = pathlib.Path(args.message)
        if not msg.is_file():
            # Only the commit-msg hook has a message to read. A run from a
            # shell has none, and saying so beats a traceback or a pass.
            print(
                f"check_commit_hostnames: no message file at {msg}; this "
                "form runs from the commit-msg hook"
            )
            return 2
        text = msg.read_text(encoding="utf-8")
        # Git's own comment lines are not part of the commit.
        text = "\n".join(
            line for line in text.splitlines() if not line.startswith("#")
        )
        problems += report("this message", text, names)
    else:
        commits = range_messages(cwd)
        if commits is None:
            print(
                f"check_commit_hostnames: no {BASE} to measure from; "
                "nothing scanned"
            )
            return 0
        for sha, body in commits:
            problems += report(sha[:9], body, names)
        problems += range_placeholders(cwd) or []

    if problems:
        for p in problems:
            print(f"check_commit_hostnames: {p}")
        print(
            "  Reword with `git commit --amend` (the last commit) or "
            "`git rebase -i` (earlier ones) before pushing. A pushed message "
            "cannot be taken back without a force-push."
        )
        return 1
    print("check_commit_hostnames: OK -- no message names a known machine")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
