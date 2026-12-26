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
  default run, on every machine, and reported as one count line. A machine
  sees only its own names, so "clean" here may be "dirty" on another
  machine, and failing on it would make one machine delete an entry that
  another still needs. Shrinking the list is an
  explicit act: ``--check-stale``, run where the names are known, fails on it.
  That mode refuses to run where the names are unknown (exit 2), so it cannot
  pass silently.

The names are the set :func:`bench_report.machine_names` derives at run time.
Nothing in that set is written here, and output masks every name: a path
such as ``docs/example-projects/<name>.md`` prints with the name cut to its
first three characters, so a failing report does not publish the name.

Published sets
--------------
A snapshot of a published set up to ``bench_report.LAST_SET_WITH_NODE``
keeps the ``node`` it was published with, and is exempt by that cutoff
(:func:`bench_report.keeps_node`), not by a line here. Every later set is
held to having none by ``bench_report.published_machine_problems``.

Prefix entries
--------------
An entry may end in one ``*``, which exempts the tracked files in its own
directory whose names begin with the text before it:
``native/validation/lock_trials/data/dttl20s/MANIFEST-*``. It never reaches a
subdirectory. The rule is refused, as a failure, for anything broader: a ``*``
anywhere but the end, a pattern with no directory part, a pattern ending in
``/``, and a directory fewer than three levels deep. A refused entry exempts
nothing.

A prefix entry is held to the same ratchet as a plain one. When no tracked
file it matches names a machine any more, it is reported stale.

The known cost of a prefix entry: a NEW file in that directory whose name
begins with the prefix is exempt as well, because the list cannot see it. The
one prefix entry in the list is for files whose names carry a machine, and
its reason is recorded beside it in ``.tracked-hostnames-exempt``.

Limit, stated rather than fixed: the verdict depends on the names the running
machine knows. A machine that knows only itself prints "not checked" and
passes, which is what CI does, so this gate's execution home is a developer
machine and the commit hook. A check that passes on a machine that cannot see
the names is not a check that the names are absent.

The names are the ones machines have TODAY. A machine that was renamed or
retired has left every ssh config and tailnet, so its old name is known
nowhere and passes here. Files that carry one are measurement records, which
stay as they were written; take an old name out of code by hand.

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


#: The shallowest directory a prefix entry may name. A pattern in a top-level
#: directory would reach most of the tree, so it is refused.
PREFIX_MIN_DIR_LEVELS = 3


def entry_error(entry: str) -> str | None:
    """Why *entry* may not be listed, or ``None`` when it may.

    A plain path has no ``*`` and is always allowed. A pattern is allowed only
    as ``<dir>/<name-prefix>*``: one ``*``, as the last character, after a
    directory part that is at least :data:`PREFIX_MIN_DIR_LEVELS` deep. Each
    refusal names its rule, so a refused entry says what to change.

    >>> entry_error("native/validation/lock_trials/data/dttl20s/MANIFEST-*")
    >>> entry_error("native/*") is not None
    True
    >>> entry_error("*") is not None
    True
    """
    if "*" not in entry:
        return None
    if entry.count("*") != 1 or not entry.endswith("*"):
        return "a * may appear once, as the last character"
    prefix = entry[:-1]
    if "/" not in prefix or prefix.endswith("/"):
        return "a pattern names a file-name prefix, not a whole directory"
    directory = prefix.rpartition("/")[0]
    if len(directory.split("/")) < PREFIX_MIN_DIR_LEVELS:
        return (
            f"the directory must be at least {PREFIX_MIN_DIR_LEVELS} levels "
            f"deep"
        )
    return None


def glob_matches(entry: str, tracked) -> set[str]:
    """The tracked paths a prefix entry exempts.

    Only files directly in the entry's directory whose names begin with the
    prefix's name part. A file in a subdirectory is never matched, so the
    entry cannot reach a tree beneath it.

    >>> glob_matches("d/x/y/MANIFEST-*", {"d/x/y/MANIFEST-1", "d/x/y/sub/M"})
    {'d/x/y/MANIFEST-1'}
    """
    directory, _, name_prefix = (entry[:-1]).rpartition("/")
    out = set()
    for path in tracked:
        d, _, name = path.rpartition("/")
        if d == directory and name.startswith(name_prefix):
            out.add(path)
    return out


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
    # A published set up to LAST_SET_WITH_NODE keeps the node it was
    # published with: exempt by that one cutoff, not by a line per file.
    hit = (
        {
            p
            for p in tracked
            if p != self_rel
            and not br.keeps_node(p)
            and file_hits(repo, p, names)
        }
        if known
        else set()
    )
    exact = {e for e in listed if "*" not in e}
    globs = {e for e in listed if "*" in e}

    failures: list[str] = []
    advisory: list[str] = []
    for entry in sorted(globs):
        why = entry_error(entry)
        if why is not None:
            failures.append(
                f"refused exempt pattern: {masked(entry, names)} ({why}); "
                f"it exempts nothing"
            )
    matched = {
        e: glob_matches(e, tracked) for e in globs if entry_error(e) is None
    }
    covered = exact | set().union(*matched.values()) if matched else exact
    if known:
        for path in sorted(hit - covered):
            failures.append(
                f"new name in an unlisted file: {masked(path, names)}"
            )
    for path in sorted(exact - tracked):
        failures.append(
            f"stale entry (no longer tracked): {masked(path, names)}; remove "
            f"it from {exempt_path.name}"
        )
    for entry, found in sorted(matched.items()):
        if not found:
            shown = masked(entry, names)
            failures.append(
                f"stale entry (matches no tracked file): {shown}; remove it "
                f"from {exempt_path.name}"
            )
    if known:
        for path in sorted((exact & tracked) - hit):
            line = (
                f"stale entry (clean now): {masked(path, names)}; remove it "
                f"from {exempt_path.name}"
            )
            (failures if check_stale else advisory).append(line)
        for entry, found in sorted(matched.items()):
            if found and not (found & hit):
                line = (
                    f"stale entry (clean now): {masked(entry, names)}; remove "
                    f"it from {exempt_path.name}"
                )
                (failures if check_stale else advisory).append(line)
    # One line, not one per entry: on a machine that knows fewer names than
    # the list was taken from, nearly every entry reads clean, and a line
    # each was hundreds of lines of noise on every lint run (#3776). The
    # per-entry list is what --check-stale prints, where it is a verdict.
    if advisory:
        print(
            f"check_tracked_hostnames: advisory: {len(advisory)} listed "
            "entr(y/ies) name no machine this host knows; another machine "
            "may still need them. List them with --check-stale where every "
            "name is known."
        )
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


#: Code that reads this machine's hostname, by the kind of file it is in.
#: A tracked file is never given a hostname (#3858): a validator that stamps
#: its sweep with one publishes the name, and the leg above cannot see it
#: when the name is one only the sweep machine knows, or one since retired.
#: So the read itself is refused, on every machine, CI included. A call is
#: matched, not a mention: C's ``gethostname`` needs an argument, so a comment
#: saying why it is not used passes.
HOSTNAME_READS: dict[tuple[str, ...], re.Pattern[str]] = {
    (".py",): re.compile(
        r"\bplatform\.node\(\)|\bsocket\.gethostname\(\)|\.nodename\b"
        r"|\bplatform\.uname\(\)\.node\b|(?<![.\w])gethostname\(\)"
    ),
    (".c", ".h", ".cpp", ".hpp"): re.compile(
        r"\bgethostname\s*\(\s*[A-Za-z_&]|\bGetComputerName[AW]?\s*\("
        r"|\buname\s*\(\s*&"
    ),
    (".sh", ".bash", ".mk", "Makefile"): re.compile(
        r"\$\(\s*hostname\b|`hostname\b|\buname\s+-[a-z]*n|\bhostnamectl\b"
        r"|\$\{?HOSTNAME\b|\$\(shell\s+hostname\b"
    ),
    (".ps1",): re.compile(
        r"\$env:COMPUTERNAME\b|\[Environment\]::MachineName"
    ),
}

#: The tracked files allowed to read it, each with the reason it writes no
#: hostname into a tracked file. Shrink-only like the exempt list: an entry
#: whose file no longer reads one, or is not tracked, is a failure.
HOSTNAME_READS_ALLOWED: dict[str, str] = {
    "scripts/bench_report.py": (
        "machine_names() starts the deny set from this host's own name"
    ),
    "native/benchmarks/jm_bench.h": (
        "just-makeit's harness puts the node in a raw benchmark snapshot; "
        "bench_report.publishable() strips it before a set is published"
    ),
    "examples/downstream-jm/native/benchmarks/jm_bench.h": (
        "the same harness, vendored into the example; its output is not "
        "tracked"
    ),
    "src/doppler/tests/test_commit_hostnames_gate.py": (
        "reads it to test the commit leg; writes nothing tracked"
    ),
    "src/doppler/tests/test_tracked_hostnames_gate.py": (
        "reads it to test the file leg; writes nothing tracked"
    ),
}


def _reads_kind(path: str) -> re.Pattern[str] | None:
    """The pattern for *path*'s kind of file, or ``None`` to skip it."""
    name = path.rsplit("/", 1)[-1]
    for kinds, pattern in HOSTNAME_READS.items():
        if name in kinds or name.endswith(tuple(k for k in kinds if "." in k)):
            return pattern
    return None


def hostname_reads(
    repo: pathlib.Path,
    tracked: list[str],
    allowed: dict[str, str] | None = None,
) -> list[str]:
    r"""Every problem with tracked code that reads the hostname.

    A read in a file not in *allowed* (default
    :data:`HOSTNAME_READS_ALLOWED`) is one problem per line, ``path:line``;
    an allowed file that no longer reads it, or is not tracked, is a stale
    allowance. Needs no machine names, so it runs the same everywhere.

    >>> import tempfile
    >>> d = pathlib.Path(tempfile.mkdtemp())
    >>> _ = (d / "a.sh").write_text("echo $(host" + "name)\n")
    >>> _ = (d / "b.c").write_text("/* gethost" + "name() is POSIX */\n")
    >>> hostname_reads(d, ["a.sh", "b.c"], allowed={})
    ['reads the hostname: a.sh:1']
    """
    allowed = HOSTNAME_READS_ALLOWED if allowed is None else allowed
    problems: list[str] = []
    reading: set[str] = set()
    for path in tracked:
        pattern = _reads_kind(path)
        if pattern is None:
            continue
        try:
            text = (repo / path).read_text(encoding="utf-8")
        except (OSError, UnicodeDecodeError):
            continue
        for n, line in enumerate(text.splitlines(), 1):
            if pattern.search(line):
                reading.add(path)
                if path not in allowed:
                    problems.append(f"reads the hostname: {path}:{n}")
    tracked_set = set(tracked)
    for path in sorted(allowed):
        if path not in tracked_set:
            problems.append(f"stale allowance (not tracked): {path}")
        elif path not in reading:
            problems.append(
                f"stale allowance (no longer reads the hostname): {path}"
            )
    return problems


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
    rc = check(a.repo, a.exempt, names, check_stale=a.check_stale)
    # This file holds the patterns as text, so it is not scanned by them.
    try:
        own = pathlib.Path(__file__).resolve().relative_to(a.repo.resolve())
    except ValueError:
        own = None
    # The allowances name this repository's files, so they apply to it
    # alone; another checkout (a test's) is held to none.
    home = a.repo.resolve() == HERE.parent.resolve()
    reads = hostname_reads(
        a.repo,
        [
            p
            for p in tracked_files(a.repo)
            if own is None or p != own.as_posix()
        ],
        allowed=None if home else {},
    )
    for line in reads:
        print(f"check_tracked_hostnames: {line}")
    if reads:
        print(
            f"check_tracked_hostnames: {len(reads)} hostname read(s); "
            "describe the machine by bench_levels.cpu_model() instead, or "
            "list the "
            "reader in HOSTNAME_READS_ALLOWED with why it writes no tracked "
            "file"
        )
        return max(rc, 1)
    return rc


if __name__ == "__main__":
    raise SystemExit(main())
