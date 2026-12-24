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
base is old, it refuses. Proof is narrow on purpose: the reflog must record
that the branch was put on THE REF ITSELF -- ``branch: Created from
origin/main``, ``branch: Reset to origin/main`` (``checkout -B``), or a
rebase whose start checked out ``origin/main`` -- at a commit newer than
the merge base and older than HEAD. Then the commits between are main's,
not the branch's. A branch put on anything else (``switch pub``, ``switch
-c`` from HEAD or another branch, ``rebase -i HEAD~3``, ``pull --rebase``)
records a commit that may be its own, so it gets a note, never a refusal.
A branch fetched from a bundle, or a detached CI checkout, has no record;
there the count is the only signal. ``python3 scripts/_gitbase.py
branch-base`` is the same answer for a shell gate.

One rule decides: REFUSED only where the record names the ref compared
against (``origin/main``, or ``refs/remotes/origin/main``), at a commit
newer than the merge base and not HEAD itself.

=========================================  ==============================
How the branch got where it is             What the gate does
=========================================  ==============================
``switch -c f origin/main``                refused when the ref is older
``checkout -B f origin/main``              refused when the ref is older
``rebase origin/main``, ``--onto ...``     refused when the ref is older
``switch pub`` / ``worktree add d pub``    note only (put on its own commit)
``switch -c f`` from HEAD or a branch      note only (a stack is a note)
``rebase -i HEAD~N``                       note only (onto its own commit)
``pull --rebase``                          note only (records a bare SHA)
rebase onto main under another name        note only
``reset --hard``, ``merge``, ff, on main   count only (no record)
bundle fetch, detached / CI checkout       count only (no record)
=========================================  ==============================

"Note" prints what the record says and how to set the base; "count" is
the ``measured from ...`` line alone. Every gate prints that line.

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
    """`rel` as of revision `rev`; None if `rev` never had the file.

    Read as UTF-8, as the checkout's copy is: ``text=True`` alone decodes in
    the machine's own code page, and on Windows a line with a ``§`` then
    differs from the same line on disk.
    """
    show = subprocess.run(
        ["git", "show", f"{rev}:{rel}"],
        cwd=root,
        capture_output=True,
        encoding="utf-8",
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


#: What a gate measures from when nobody sets the base.
DEFAULT_REF = "origin/main"

#: The branch's reflog subjects that say where it was put. A creation or a
#: ``checkout -B`` names what it was put on; a finished rebase (plain,
#: ``-i``, ``pull --rebase``) names only a SHA, and the name is on HEAD's
#: matching ``(start): checkout <name>`` entry, whose commit is that SHA.
_PLACED = re.compile(r"^branch: (Created from|Reset to) (\S+)$")
_ONTO = re.compile(r"\(finish\): \S+ onto ([0-9a-f]{40})$")
_START = re.compile(r"\(start\): checkout (\S+)$")

#: The line every gate prints through :meth:`BranchBase.describe`, and the
#: note: a reader of a gate's output skips these to find its verdict.
MEASURED = "measured from "
NOTE = "note: "


def _git(root: Path, *args: str) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        ["git", *args], cwd=root, capture_output=True, text=True
    )


def _ancestor(root: Path, a: str, b: str) -> bool:
    return _git(root, "merge-base", "--is-ancestor", a, b).returncode == 0


def _reflog(root: Path, ref: str) -> list[tuple[str, str]]:
    out = _git(root, "reflog", "show", "--format=%H%x09%gs", ref).stdout
    pairs = (line.partition("\t") for line in out.splitlines())
    return [(sha, subject) for sha, _, subject in pairs]


@dataclass(frozen=True)
class Placement:
    """Where the checked-out branch's reflog says it was last put."""

    #: The commit it was put on.
    sha: str
    #: The name it was put on by, as recorded: ``origin/main``, ``HEAD``, a
    #: branch, or a SHA when only a SHA was recorded (``pull --rebase``).
    name: str
    #: ``created from``, ``reset to`` or ``rebased onto``.
    how: str

    def names(self, ref: str) -> bool:
        """Whether the record names ``ref`` itself, in any of its spellings."""
        return self.name in {ref, f"remotes/{ref}", f"refs/remotes/{ref}"}


def placement(root: Path) -> Placement | None:
    """Where the checked-out branch was last created, reset or rebased.

    Newest reflog entry first, so a rebase supersedes the creation it
    follows. None on a detached HEAD (a CI merge checkout) or a branch whose
    reflog records none of these, such as one fetched from a bundle.
    """
    name = _git(root, "symbolic-ref", "--quiet", "HEAD")
    if name.returncode != 0:
        return None
    for sha, subject in _reflog(root, name.stdout.strip()):
        m = _ONTO.search(subject)
        if m:
            onto = m[1]
            started = (
                s[1]
                for h, subj in _reflog(root, "HEAD")
                if h == onto and (s := _START.search(subj))
            )
            return Placement(onto, next(started, onto), "rebased onto")
        p = _PLACED.match(subject)
        if p:
            return Placement(sha, p[2], p[1].lower())
    return None


class StaleBaseError(Exception):
    """The ref is older than the commit this branch was put on.

    Raised, not returned, so no gate can judge main's commits as the
    branch's by reading past it.
    """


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
    #: How the user set the base, when it is not :data:`DEFAULT_REF`.
    set_by: str | None = None
    #: What the reflog says that does not prove the ref old, if anything.
    note: str | None = None

    def describe(self) -> str:
        """One line naming the base, for a gate to print."""
        by = (
            f" (set by {self.set_by}, not {DEFAULT_REF})"
            if self.set_by
            else ""
        )
        return (
            f"{MEASURED}{self.ref} = {self.tip[:9]} ({self.date}){by}, "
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
        The branch's reflog shows it was put on ``ref`` itself, at a commit
        newer than the merge base and older than HEAD, so ``base..HEAD``
        holds commits that are main's, not the branch's.
    """
    mb = _git(root, "merge-base", "HEAD", ref)
    if mb.returncode != 0 or not mb.stdout.strip():
        raise BaseUnreadableError(ref)
    base = mb.stdout.strip()
    tip = _git(root, "rev-parse", f"{ref}^{{commit}}").stdout.strip()
    date = _git(root, "log", "-1", "--format=%cs", tip).stdout.strip()
    head = _git(root, "rev-parse", "HEAD").stdout.strip()
    put = placement(root)
    note = None
    if (
        put
        and put.sha not in (base, head)
        and _ancestor(root, base, put.sha)
        and _ancestor(root, put.sha, head)
    ):
        extra = _git(root, "rev-list", "--count", f"{base}..{put.sha}")
        n_extra = extra.stdout.strip()
        if put.names(ref):
            when = _git(root, "log", "-1", "--format=%cs", put.sha)
            raise StaleBaseError(
                f"{ref} = {tip[:9]} ({date}) is behind {put.sha[:9]} "
                f"({when.stdout.strip()}), where this branch was {put.how} "
                f"{put.name}: the {n_extra} commit(s) between them would be "
                f"judged as this branch's. Fetch, or set "
                f"{var}={put.sha[:12]}."
            )
        note = (
            f"{NOTE}this branch was {put.how} {put.name} = {put.sha[:9]}, "
            f"{n_extra} commit(s) past the merge base; if they are not "
            f"this branch's, fetch or set {var}={put.sha[:12]}"
        )
    n = _git(root, "rev-list", "--count", f"{base}..HEAD").stdout.strip()
    set_by = var if ref != DEFAULT_REF else None
    return BranchBase(ref, tip, date, base, int(n or 0), set_by, note)


def gate_lines(text: str, gate: str) -> list[str]:
    """A gate's own lines in ``text``, without the base lines it printed.

    :meth:`BranchBase.describe` and the note are evidence of WHAT was
    measured; a reader after the verdict (check_spine) skips them.
    """
    mine = f"{gate}: "
    return [
        line
        for line in text.splitlines()
        if mine in line
        and not line.split(mine, 1)[1].startswith((MEASURED, NOTE))
    ]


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
    if found.note:
        print(f"{a.gate}: {found.note}", file=sys.stderr)
    print(found.base)
    return 0


if __name__ == "__main__":
    sys.exit(main())
