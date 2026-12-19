#!/usr/bin/env python3
"""Refuse a tracked file that names a machine this checkout knows.

The commit-message leg (check_commit_hostnames.py) stops a name entering
history in a message. This leg stops one entering the tree in a file. Files
that already carry a name are listed, by path, in
``scripts/.tracked-hostnames-exempt``.
That list is a ratchet: it may only shrink.

Three outcomes
--------------
- A tracked text file names a machine and is not listed: a new name. Fail,
  wherever the names are known.
- A listed path that is not tracked any more: stale. Fail, on every machine,
  because git alone can see it.
- A listed file no longer names one ("clean now"). This is advisory in the
  default run, on every machine. A machine sees only its own names, so "clean"
  here may be "dirty" on another machine, and failing on it would make one
  machine delete an entry that another still needs. Shrinking the list is an
  explicit act: ``--check-stale``, run where the names are known, fails on it.
  That mode refuses to run where the names are unknown (exit 2), so it cannot
  pass silently.

The names are the set :func:`bench_report.machine_names` derives at run time.
Nothing in that set is written here, and output masks every name: a path
such as ``docs/example-projects/<name>.md`` prints with the name cut to its
first three characters, so a failing report does not publish the name.

In CI the set holds only the runner's own name, and the runner's name is not a
developer's machine. So the check says it is not checking and exits 0 when the
derived set has nothing beyond the host's own name. That is the intent: CI
cannot know the names a developer's machine knows. The local run is the one
that can refuse them, and the commit leg says the same.

>>> import subprocess, sys
>>> subprocess.run(
...     [sys.executable, __file__, "--help"], capture_output=True
... ).returncode
0
"""

from __future__ import annotations

import argparse
import pathlib
import re
import subprocess
import sys

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

import bench_report as br  # noqa: E402

EXEMPT = pathlib.Path(__file__).resolve().parent / ".tracked-hostnames-exempt"


def tracked_files(repo: pathlib.Path) -> list[str]:
    """Every tracked path in *repo*, as the index holds it."""
    out = subprocess.run(
        ["git", "-C", str(repo), "ls-files", "-z"],
        capture_output=True,
        text=True,
        check=True,
    ).stdout
    return [p for p in out.split("\0") if p]


def read_exempt(path: pathlib.Path) -> set[str]:
    """The listed paths: one per line, comments and blanks skipped."""
    if not path.exists():
        return set()
    out = set()
    for line in path.read_text(encoding="utf-8").splitlines():
        line = line.strip()
        if line and not line.startswith("#"):
            out.add(line)
    return out


def masked(text: str, names) -> str:
    """*text* with every name cut to its first three characters."""
    for name in sorted(names, key=len, reverse=True):
        text = re.sub(
            r"(?i)" + re.escape(name),
            name[:3] + "…",
            text,
        )
    return text


def file_hits(repo: pathlib.Path, path: str, names) -> bool:
    """Whether the tracked file at *path* names a machine in *names*.

    Binary files (anything that does not decode as UTF-8) cannot carry a name
    the way a text file does, so they are not read.
    """
    full = repo / path
    if not full.is_file():
        return False
    try:
        text = full.read_text(encoding="utf-8")
    except (UnicodeDecodeError, OSError):
        return False
    return bool(br.name_hits(text, names))


def check(
    repo: pathlib.Path,
    exempt_path: pathlib.Path,
    names,
    check_stale: bool = False,
) -> int:
    """Run the leg; return the exit status and print what it found.

    *check_stale* turns "clean now" from advisory into a failure. It needs the
    names, so on a machine that cannot see them it returns 2 rather than
    passing, and the caller is told why.
    """
    known = len(names) > 1
    listed = read_exempt(exempt_path)
    tracked = set(tracked_files(repo))
    if check_stale and not known:
        print(
            "check_tracked_hostnames: --check-stale cannot run here -- the "
            "derived name set holds nothing beyond this host, so a 'clean "
            "now' verdict would be a guess. Run it where the names are known."
        )
        return 2
    try:
        self_rel = exempt_path.resolve().relative_to(repo.resolve()).as_posix()
    except ValueError:
        self_rel = exempt_path.name
    hit = (
        {p for p in tracked if p != self_rel and file_hits(repo, p, names)}
        if known
        else set()
    )

    failures: list[str] = []
    advisory: list[str] = []
    if known:
        for path in sorted(hit - listed):
            failures.append(
                f"new name in an unlisted file: {masked(path, names)}"
            )
    for path in sorted(listed - tracked):
        failures.append(
            f"stale entry (no longer tracked): {masked(path, names)}; remove "
            f"it from {exempt_path.name}"
        )
    if known:
        for path in sorted((listed & tracked) - hit):
            line = (
                f"stale entry (clean now): {masked(path, names)}; remove it "
                f"from {exempt_path.name}"
            )
            (failures if check_stale else advisory).append(line)
    for line in advisory:
        print(f"check_tracked_hostnames: advisory: {line}")
    if not known:
        print(
            "check_tracked_hostnames: not checked for new names -- the "
            "derived name set holds nothing beyond this host, so this run "
            "cannot know "
            "a developer's machine names. The local run does."
        )
    if failures:
        for line in failures:
            print(f"check_tracked_hostnames: {line}")
        print(
            f"check_tracked_hostnames: {len(failures)} problem(s); the list "
            "only shrinks, so clean the file or remove its entry"
        )
        return 1
    if known:
        print(
            f"check_tracked_hostnames: OK -- {len(hit)} listed file(s) still "
            "carry a name, none new; "
            f"{len(advisory)} clean-now entr(y/ies) advisory"
        )
    return 0


def main(argv: list[str] | None = None) -> int:
    """Parse the arguments and run the leg on the checkout."""
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument(
        "--repo",
        type=pathlib.Path,
        default=HERE.parent,
        help="the checkout to scan (default: this script's repository)",
    )
    ap.add_argument(
        "--exempt",
        type=pathlib.Path,
        default=EXEMPT,
        help="the shrink-only list of paths (default: the repository's)",
    )
    ap.add_argument(
        "--tailscale-cmd",
        default="tailscale",
        help="the tailscale command to ask for peer names; a test names a "
        "binary that does not exist, so the source is absent",
    )
    ap.add_argument(
        "--check-stale",
        action="store_true",
        help="also fail on 'clean now' entries. Run where the names are "
        "known: on a machine that cannot see them this exits 2",
    )
    a = ap.parse_args(argv)
    names = br.machine_names(repo=a.repo, tailscale_cmd=a.tailscale_cmd)
    return check(a.repo, a.exempt, names, check_stale=a.check_stale)


if __name__ == "__main__":
    raise SystemExit(main())
