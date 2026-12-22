"""A tracked file as the merge base had it: the one place that asks git.

A RATCHET -- a baseline that may only shrink -- has to know what the baseline
was before this branch touched it, and that is a question for git: read the
file at the merge base with the target branch and compare. Five gate scripts
each wrote that `git merge-base` + `git show` pair for themselves
(doppler#1838), and the copies had drifted on what the answers MEAN. This is
the read, once: :func:`resolve_base` (the merge base as a revision, for a
caller that needs several files at it), :func:`show_at` (one file at a
revision) and :func:`show_at_base` (the two together).

"Could git tell me?" has three answers, and they are not interchangeable:

- **not a git repository** -- :func:`in_git_repo` is False. A gate's own test
  harness runs against a synthetic tree with no history, which has nothing to
  have raised anything in.
- **a repository whose ref will not resolve** -- :class:`BaseUnreadableError`.
  This is the shallow clone: the baseline exists and could not be read.
- **a ref that resolves but never had the file** -- :func:`show_at` returns
  None. The file is new on this branch, so there is no earlier state to have
  grown from.

What a caller DOES with each is policy, and it stays the caller's. The
ratchets that guard a number (`check_alloc_helpers`, `check_warnings`,
`check_tests_ssot`) fail closed on an unreadable ref, because a ratchet that
cannot read its baseline has not been checked. `check_validation_times` and
`gen_jm_pin` treat it as "nothing to compare": a gate that fires on a clone's
shape teaches people to ignore it. `test_base_ref_reads.py` pins both.

The commits of THIS branch
--------------------------
A gate that judges what the branch did -- its commit messages, the files it
changed -- reads ``merge-base(HEAD, ref)..HEAD``. When the clone's ``ref`` is
older than the main the branch actually sits on, that range also holds
main's newer commits, and the gate judges them as the branch's: a bare
``Refs #N`` passed because main's own ``Closes`` lines were in range (#3912).
Lint is offline, so it cannot fetch to find out. :func:`branch_base` does two
things instead. It says what it measured from -- the ref, its commit and
date, and how many commits that makes the branch's -- so a one-commit branch
reported as nine is visible. And where the branch's own reflog PROVES the
base is old, it refuses: the reflog records the commit the branch was
created on (``branch: Created from ...``) or last rebased onto (``rebase
(finish): ... onto <sha>``), and when that commit is newer than the merge
base, the commits between them are not this branch's. A branch fetched from
a bundle, or a detached CI checkout, has no such record; there the count is
the only signal. ``python3 scripts/_gitbase.py branch-base`` is the same
answer for a shell gate.

>>> in_git_repo(__import__("pathlib").Path("/"))
False
"""

from __future__ import annotations

import argparse
import re
import subprocess
import sys
from dataclasses import dataclass
from pathlib import Path
from typing import TYPE_CHECKING, TypeVar

if TYPE_CHECKING:
    from collections.abc import Callable, Iterable

T = TypeVar("T")


class BaseUnreadableError(Exception):
    """The ref cannot be resolved in a repository that has one.

    Raised rather than returned so no caller can read it as "unchanged".
    """


def in_git_repo(root: Path) -> bool:
    """Is `root` inside a git work tree at all?"""
    return (
        subprocess.run(
            ["git", "rev-parse", "--git-dir"],
            cwd=root,
            capture_output=True,
            text=True,
        ).returncode
        == 0
    )


def resolve_base(root: Path, ref: str) -> str:
    """The merge base of HEAD and `ref`, as a commit SHA.

    The merge base rather than `ref` itself, so a branch that is behind the
    target is compared with where it BRANCHED, not with commits it has not
    pulled in: a gate whose verdict changes when you rebase is measuring the
    gap to `main`, and git already reports that. When no merge base exists
    (unrelated histories, a shallow clone that fetched only a tip) `ref` is
    returned as given, which is the only comparison left; it is a SHA, a
    branch or a tag, whatever the caller passed, and is usable wherever git
    takes a revision.

    Returned as a revision so a caller that needs more than one file at the
    base -- `git ls-tree`, `git diff`, several `git show` -- resolves it once.

    Raises
    ------
    BaseUnreadableError
        Neither a merge base nor `ref` itself resolves to a commit --
        typically a shallow clone that never fetched the target. Fetch it:
        ``git fetch --no-tags --depth=1 origin
        +refs/heads/main:refs/remotes/origin/main``.
    """
    mb = subprocess.run(
        ["git", "merge-base", "HEAD", ref],
        cwd=root,
        capture_output=True,
        text=True,
    )
    if mb.returncode == 0 and mb.stdout.strip():
        return mb.stdout.strip()
    if (
        subprocess.run(
            ["git", "rev-parse", "--verify", "--quiet", f"{ref}^{{commit}}"],
            cwd=root,
            capture_output=True,
            text=True,
        ).returncode
        != 0
    ):
        raise BaseUnreadableError(ref)
    return ref


def show_at(root: Path, rev: str, rel: str) -> str | None:
    """`rel` as of revision `rev`; None if `rev` never had the file."""
    show = subprocess.run(
        ["git", "show", f"{rev}:{rel}"],
        cwd=root,
        capture_output=True,
        text=True,
    )
    return show.stdout if show.returncode == 0 else None


def ls_tree_at(root: Path, rev: str, prefix: str) -> list[str]:
    """Every tracked path under `prefix` at revision `rev`, repo-relative.

    Empty when `rev` had nothing there. A caller that needs the set of files
    at the base (a header that was deleted, not just edited) asks here
    rather than spelling `git ls-tree` itself.
    """
    out = subprocess.run(
        ["git", "ls-tree", "-r", "--name-only", rev, "--", prefix],
        cwd=root,
        capture_output=True,
        text=True,
    )
    return out.stdout.splitlines() if out.returncode == 0 else []


def show_at_base(root: Path, ref: str, rel: str) -> str | None:
    """`rel` as of the merge base of HEAD and `ref`; None if absent there.

    Raises
    ------
    BaseUnreadableError
        See :func:`resolve_base`.
    """
    return show_at(root, resolve_base(root, ref), rel)


def added_since_base(
    root: Path,
    ref: str,
    rel: str,
    entries: Iterable[T],
    parse: Callable[[str], Iterable[T]],
    *,
    since: str,
) -> list[T]:
    """The ``entries`` a shrink-only list has GAINED since the merge base.

    The ratchet question, answered once: which of ``entries`` (the list as
    it is now) did ``rel`` not hold at the merge base with ``ref``?
    ``parse`` turns the file's text into its entries.

    **Absent at the base means EMPTY.** A list that is missing at the base,
    whether deleted, renamed or never committed, has held nothing, so every
    entry is added. Reading "absent" as "new, skip the check" turned the
    ratchet off for any branch that moved the list (#1976 review).

    The one exception is the change that introduces the ratchet itself:
    the gate's own file (``since``) AND the list are both absent at the
    base, so there is no baseline yet and nothing counts as added. That
    lets the PR that brings a gate also bring its first list. Both, not
    the gate alone: otherwise renaming the gate (``git mv``, then point
    ``since`` at the new name) would make its file "absent at the base"
    and switch the ratchet off for a list that is right there.

    Raises
    ------
    BaseUnreadableError
        See :func:`resolve_base`. A ratchet that cannot read its baseline
        has not been checked, so callers fail closed.
    """
    then = show_at_base(root, ref, rel)
    if then is None and show_at_base(root, ref, since) is None:
        return []
    before = set(parse(then)) if then is not None else set()
    return [e for e in entries if e not in before]


class StaleBaseError(Exception):
    """The ref is older than the commit this branch was put on.

    Raised, not returned, so no gate can judge main's commits as the
    branch's by reading past it.
    """


#: A reflog subject that records where the branch was put: a finished
#: rebase (plain, ``-i`` or ``pull --rebase``) names the commit it went onto.
_ONTO = re.compile(r"\(finish\): \S+ onto ([0-9a-f]{40})$")


def _git(root: Path, *args: str) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        ["git", *args], cwd=root, capture_output=True, text=True
    )


def _ancestor(root: Path, a: str, b: str) -> bool:
    return _git(root, "merge-base", "--is-ancestor", a, b).returncode == 0


def declared_base(root: Path) -> str | None:
    """The commit the checked-out branch was last created on or rebased onto.

    Read from the branch's own reflog, newest entry first; a rebase
    supersedes the creation it follows. None on a detached HEAD (a CI merge
    checkout) or a branch whose reflog records neither, such as one fetched
    from a bundle.
    """
    name = _git(root, "symbolic-ref", "--quiet", "HEAD")
    if name.returncode != 0:
        return None
    log = _git(
        root, "reflog", "show", "--format=%H%x09%gs", name.stdout.strip()
    )
    for line in log.stdout.splitlines():
        sha, _, subject = line.partition("\t")
        m = _ONTO.search(subject)
        if m:
            return m[1]
        if subject.startswith("branch: Created from "):
            return sha
    return None


@dataclass(frozen=True)
class BranchBase:
    """What a gate measures this branch from, and what that makes it hold."""

    ref: str
    #: The ref's own commit, and its committer date.
    tip: str
    date: str
    #: ``merge-base(HEAD, ref)``: the range is ``base..HEAD``.
    base: str
    #: How many commits that range holds.
    commits: int

    def describe(self) -> str:
        """One line naming the base, for a gate to print."""
        return (
            f"measured from {self.ref} = {self.tip[:9]} ({self.date}), "
            f"{self.commits} commit(s) on this branch"
        )


def branch_base(root: Path, ref: str, var: str = "the base") -> BranchBase:
    """The range a gate judges as this branch's, refusing a provably old ref.

    Parameters
    ----------
    root : Path
        The checkout.
    ref : str
        What the branch is measured from, usually ``origin/main``.
    var : str
        How the caller's user sets the base, named in the refusal.

    Raises
    ------
    BaseUnreadableError
        No merge base with ``ref``: fetch it.
    StaleBaseError
        The branch's reflog shows it was put on a commit newer than the
        merge base, so ``base..HEAD`` holds commits that are not its own.
    """
    mb = _git(root, "merge-base", "HEAD", ref)
    if mb.returncode != 0 or not mb.stdout.strip():
        raise BaseUnreadableError(ref)
    base = mb.stdout.strip()
    tip = _git(root, "rev-parse", f"{ref}^{{commit}}").stdout.strip()
    date = _git(root, "log", "-1", "--format=%cs", tip).stdout.strip()
    put_on = declared_base(root)
    if (
        put_on
        and put_on != base
        and _ancestor(root, base, put_on)
        and _ancestor(root, put_on, "HEAD")
    ):
        extra = _git(root, "rev-list", "--count", f"{base}..{put_on}")
        when = _git(root, "log", "-1", "--format=%cs", put_on).stdout.strip()
        raise StaleBaseError(
            f"{ref} = {tip[:9]} ({date}) is behind the commit this branch "
            f"was created on or rebased onto, {put_on[:9]} ({when}): the "
            f"{extra.stdout.strip()} commit(s) between them would be judged "
            f"as this branch's. Fetch, or set {var}={put_on[:12]}."
        )
    n = _git(root, "rev-list", "--count", f"{base}..HEAD").stdout.strip()
    return BranchBase(ref, tip, date, base, int(n or 0))


def main(argv: list[str] | None = None) -> int:
    """``branch-base``: print the base SHA for a shell gate, or refuse.

    The base goes to stdout, so ``base=$(...)`` takes it; the line naming
    it, or the refusal, goes to stderr, where the user reads it. Exit 1:
    no merge base. Exit 2: the ref is provably behind the branch.
    """
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    bb = sub.add_parser("branch-base")
    bb.add_argument("--gate", required=True, help="the name to print")
    bb.add_argument("--var", default="the base", help="how to set the base")
    bb.add_argument("ref")
    a = ap.parse_args(argv)
    try:
        found = branch_base(Path.cwd(), a.ref, a.var)
    except BaseUnreadableError:
        print(
            f"{a.gate}: no merge base with {a.ref} --\n"
            f"  fetch it (CI needs fetch-depth: 0) or set {a.var}.",
            file=sys.stderr,
        )
        return 1
    except StaleBaseError as e:
        print(f"{a.gate}: FAIL -- {e}", file=sys.stderr)
        return 2
    print(f"{a.gate}: {found.describe()}", file=sys.stderr)
    print(found.base)
    return 0


if __name__ == "__main__":
    sys.exit(main())
