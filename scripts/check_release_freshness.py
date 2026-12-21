#!/usr/bin/env python3
"""Refuse a tag whose gallery plots or published benchmarks are stale.

`docs/dev/release.md` §2 and §2b both say "regenerate if it changed since the
last release", and nothing checked either. Guidance without a gate is the
thing this repo keeps re-learning: the comparison links were asked for by
hand until three releases shipped without them (#996), and `changelog.d/`
fragments sat unassembled until `changelog-assembled-check` was given an
execution home.

Both checks are DIFF-based, never regenerate-and-compare. A gallery PNG is
not guaranteed byte-stable across a regeneration, so a gate that re-rendered
and diffed would flap -- and a flapping gate is worse than no gate, because
it gets disabled and takes the real signal with it.

Home: a `tag-release` prerequisite, like `changelog-assembled-check`, and for
the same reason. `lint` is the wrong place -- a feature branch legitimately
changes a gallery script without re-rendering its plot, so it would be red on
every PR and get deleted. The one moment the question means anything is the
irreversible one.

Usage
-----
``make release-freshness-check VERSION=x.y.z`` -- the only supported entry
point. The gallery scripts are passed IN from the Makefile's
``GALLERY_SCRIPTS`` rather than restated here: a second list is one that can
disagree with the first.
"""

from __future__ import annotations

import argparse
import difflib
import json
import pathlib
import re
import subprocess
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
# The one reader of which PNG a gallery script writes; `make gallery` moves
# exactly what it derives, so this gate asks about exactly those files.
from check_gallery_scripts import plots

# The one declaration of every line that states the release version, which
# `make bump-version` rewrites; read here so a release commit's own bump is
# recognised by the same pattern that wrote it (#3813).
from version_sites import mask_version

ROOT = pathlib.Path(__file__).resolve().parent.parent

#: Paths whose movement makes a published benchmark snapshot stale. Derived
#: from how a regression is actually attributed: #1342 pinned a 3x on
#: wfm_writer by observing that "since v0.48.0 only native/src/wfm_writer and
#: native/src/cvt moved". The C kernels are what the published numbers
#: measure, so they are what invalidates them.
PERF_PATHS = ("native/src", "native/inc")

#: The files whose movement makes a threads measurement stale: the surface the
#: rod exercises (the pool and its public wait-and-wake helpers) and whatever
#: sets the flags it is built with. The root CMakeLists.txt is named because it
#: sets the global flags the validation build inherits; ``code_changed`` keeps
#: a prose edit to it, and the release commit's own version bump, from
#: counting.
THREADS_PATHS = (
    "native/inc/doppler/dp_parallel.h",
    "native/inc/doppler/dp_thread.h",
    "native/validation/dp_parallel_rod.c",
    "native/validation/CMakeLists.txt",
    "CMakeLists.txt",
)

#: The run the threads guide publishes for every release: the first machine of
#: docs/guide/threads-measurements/record.py. Its stamp names the commit.
THREADS_RECORD = "docs/guide/threads-measurements/native-x86.json"

#: Where a release's measured numbers live, one directory per version.
SNAPSHOTS = "benchmarks/published"

#: Regenerated plots land here.
ASSETS = "docs/assets"

#: A release may WAIVE an item here, one file per version. OUTSIDE docs/:
#: every page under docs/ appears in the site nav (each section's .nav.yml
#: ends in a glob), and a per-release record would add nav churn for
#: something no reader browses to. The gate is
#: path-granular by design (see `code_changed` for the one narrowing it
#: already makes), so it cannot see that a change is confined to a platform
#: this release does not measure -- v0.55.0's `dp_complex.h` edit lives
#: entirely inside `#ifdef _WIN32`, and its gallery script gained a
#: Windows-only early return that re-renders byte-identically.
#:
#: A waiver is NOT a bypass: it names one item, carries a reason, is
#: committed beside the release, and is PRINTED by the gate, so a skipped
#: check appears in the release log rather than vanishing. An unused waiver
#: fails too -- a file that outlives its reason would silently widen.
WAIVERS = "release-waivers"

#: `- gallery: <path> -- <reason>` / `- benchmarks: <path> -- <reason>` /
#: `- threads: record -- <reason>`
WAIVER_RE = re.compile(
    r"^-\s*(gallery|benchmarks|threads)\s*:\s*(\S+)\s*(?:--|\u2014)\s*(\S.*)$"
)

#: Any line that STARTS a waiver, reason or not. One that does not also
#: match WAIVER_RE is refused by name (#2608): left to fall through, its
#: continuation lines were glued onto the previous entry's reason.
WAIVER_HEAD_RE = re.compile(r"^-\s*(gallery|benchmarks|threads)\s*:\s*(\S+)")


def _git(*args: str, cwd: pathlib.Path) -> str:
    return subprocess.run(
        ["git", *args], cwd=cwd, capture_output=True, text=True, check=False
    ).stdout.strip()


def last_tag(cwd: pathlib.Path) -> str:
    """The most recent tag, or "" when the repo has none yet."""
    return _git("describe", "--tags", "--abbrev=0", cwd=cwd)


def changed_since(ref: str, cwd: pathlib.Path) -> list[str]:
    """Paths that moved between *ref* and HEAD."""
    if not ref:
        return []
    out = _git("diff", "--name-only", f"{ref}..HEAD", cwd=cwd)
    return [line for line in out.splitlines() if line]


def stale_gallery(
    changed: list[str],
    scripts: list[str],
    cwd: pathlib.Path,
    given: dict[str, str] | None = None,
) -> list[str]:
    """Gallery scripts that moved while their own plot did not.

    The plot committed beside a script IS the documentation -- a gallery page
    ``--8<--`` includes regions of the script and shows the PNG next to it --
    so a script that changed without its plot being re-rendered publishes a
    picture of code that no longer exists.

    Per script (#2609): a change to ANY file under ``docs/assets/`` used to
    clear every script, so one re-rendered PNG answered for scripts that
    were never run. A script's plots are what ``check_gallery_scripts``
    derives from its source -- the same list ``make gallery`` moves -- or,
    for a subject whose plot path ``make gallery`` hands it on argv, the
    path in *given*. A re-render that came out byte-identical leaves no
    diff, so it needs a waiver saying so; the gate cannot tell it from a
    script nobody ran.
    """
    given = given or {}
    moved = set(changed)
    stale = []
    for s in scripts:
        if s not in moved:
            continue
        if s in given:
            mine = [given[s]]
        else:
            path = cwd / s
            names = plots(path) if path.is_file() else []
            mine = [f"{ASSETS}/{n}" for n in names]
        if not any(p in moved for p in mine):
            stale.append(s)
    return stale


def _is_comment(path: str, line: str) -> bool:
    """Is *line* (stripped) a comment, in *path*'s language?

    Conservative on purpose: a line this cannot classify counts as CODE, so a
    miss can only ask for benchmarks that were not needed -- never skip ones
    that were. In C that means only the unambiguous shapes: `*p = 1;` is code,
    `* the delay line` is a comment only because of the space.
    """
    if path.endswith(("CMakeLists.txt", ".cmake")):
        return line.startswith("#")
    if path.endswith((".c", ".h")):
        return line.startswith(("//", "/*", "*/", "* ")) or line == "*"
    return False


def _text_at(rev: str, path: str, cwd: pathlib.Path) -> str:
    """*path* as of *rev*, or "" where it does not exist there."""
    r = subprocess.run(
        ["git", "show", f"{rev}:{path}"],
        cwd=cwd,
        capture_output=True,
        text=True,
        check=False,
    )
    return r.stdout if r.returncode == 0 else ""


def code_changed(path: str, ref: str, cwd: pathlib.Path) -> bool:
    """Did *path* change anything but comments, blank lines and the version?

    v0.51.1's tag was refused for two CMakeLists.txt files whose only edit
    was a rewritten comment -- a 66-minute benchmark run demanded for prose.
    A path is still the first filter (a CMake flag can move performance);
    this only lets a diff that provably cannot through.

    The release version is the other such edit. ``make release-pr`` bumps
    ``project(doppler VERSION …)`` in the root CMakeLists.txt, a threads
    path, so the release commit itself made every threads record stale at
    the tag, whatever was measured (#3813). Both revisions are compared
    after ``version_sites.mask_version``, which finds each version site's
    line the way ``make bump-version`` does (its pattern, its table, exactly
    one line) and masks only the literal. Any other difference, on that
    line or elsewhere, is still a change.
    """
    before = mask_version(path, _text_at(ref, path, cwd)).splitlines()
    after = mask_version(path, _text_at("HEAD", path, cwd)).splitlines()
    sm = difflib.SequenceMatcher(a=before, b=after, autojunk=False)
    for op, i1, i2, j1, j2 in sm.get_opcodes():
        if op == "equal":
            continue
        for raw in before[i1:i2] + after[j1:j2]:
            line = raw.strip()
            if line and not _is_comment(path, line):
                return True
    return False


def _ok(*args: str, cwd: pathlib.Path) -> bool:
    """Does ``git <args>`` exit 0?

    ``_git`` keeps only stdout, which cannot tell an ancestor from a
    non-ancestor, so ancestry asks git for the exit code.
    """
    return (
        subprocess.run(
            ["git", *args], cwd=cwd, capture_output=True, check=False
        ).returncode
        == 0
    )


def threads_record_problems(
    stamp: str, last: str, cwd: pathlib.Path
) -> list[str]:
    """Why a threads record measured at *stamp* does not describe this release.

    Returns one line per failed condition, each naming it by letter, and an
    empty list when the record is fresh. The check fires on EVERY tag, unlike
    ``stale_benchmarks``, on purpose: the requirement is that the threads
    numbers are measured every release, so a record can never be carried
    forward by the absence of a diff. The three conditions, all required:

    (a) *stamp* is a commit in HEAD's history. ``run_stamp`` stamps the commit
        it ran at, so a stamp elsewhere means the record came from another
        branch.
    (b) *last* is an ancestor of *stamp*, or equal to it. This is the
        measured-every-release condition: a record stamped two releases ago
        passes (c) whenever nothing moved, and only (b) refuses it. With no
        tag yet (*last* is empty) (b) is vacuous.
    (c) No path in ``THREADS_PATHS`` changed between *stamp* and HEAD, by
        ``code_changed``'s comment-only filter. The record files themselves
        are not in that list, so re-recording cannot trip it.

    Ancestry alone would be wrong here: ``run_stamp`` stamps HEAD before the
    record is committed, so on a release one commit past the tag the stamp can
    equal the tag. That case passes, because the release commit moved no
    threads path. A threads path that did move fails (c), which is the case
    the gate exists for.

    """
    problems: list[str] = []
    if not stamp or not _ok(
        "merge-base", "--is-ancestor", stamp, "HEAD", cwd=cwd
    ):
        problems.append(
            "(a) the record's stamp is not a commit in HEAD's history"
        )
        return problems
    if last and not _ok("merge-base", "--is-ancestor", last, stamp, cwd=cwd):
        problems.append(
            f"(b) the record was measured before the last tag {last}, so it "
            "is not from this release's window"
        )
    out = _git(
        "diff", "--name-only", f"{stamp}..HEAD", "--", *THREADS_PATHS, cwd=cwd
    )
    moved = [p for p in out.splitlines() if p and code_changed(p, stamp, cwd)]
    if moved:
        problems.append(
            "(c) code the threads rod exercises moved after it was measured: "
            + ", ".join(moved)
        )
    if problems:
        problems.append(
            "  fix: run `make threads-record` on the bench machine, commit "
            "the record, then tag"
        )
    return problems


def threads_stamp(cwd: pathlib.Path) -> str | None:
    """The commit the threads record was measured at.

    None when the tree has no rod, so there is nothing to measure. An empty
    string, which no history holds, when it has one and the record is absent:
    a missing record is stale, not exempt.
    """
    if not (cwd / "native/validation/dp_parallel_rod.c").is_file():
        return None
    path = cwd / THREADS_RECORD
    if not path.is_file():
        return ""
    doc = json.loads(path.read_text(encoding="utf-8"))
    return str(doc["stamp"]["commit"])


def stale_benchmarks(
    changed: list[str], version: str, cwd: pathlib.Path
) -> list[str]:
    """Perf-relevant paths that moved with no snapshot for *version*.

    Returns the moved paths when the release has no published numbers, else
    an empty list. The snapshot is measured by hand on a representative
    machine (release.md §2b) precisely because CI runners are not, so this
    can only check that it EXISTS -- not that it is right.
    """
    ref = last_tag(cwd)
    moved = [
        c
        for c in changed
        if c.startswith(PERF_PATHS) and code_changed(c, ref, cwd)
    ]
    if not moved:
        return []
    if (cwd / SNAPSHOTS / f"v{version}").is_dir():
        return []
    return moved


def waivers(
    version: str, cwd: pathlib.Path
) -> tuple[dict[tuple[str, str], str], list[str]]:
    """``({(kind, path): reason}, [refused lines])`` declared for *version*.

    A waiver line without a reason on the SAME line waives nothing and is
    refused by name, so the file cannot waive anything by accident and the
    gate cannot print a reason that belongs to another entry (#2608).
    """
    path = cwd / WAIVERS / f"v{version}.md"
    if not path.is_file():
        return {}, []
    out: dict[tuple[str, str], str] = {}
    refused: list[str] = []
    key: tuple[str, str] | None = None
    for raw in path.read_text(encoding="utf-8").splitlines():
        m = WAIVER_RE.match(raw.strip())
        if m:
            key = (m.group(1), m.group(2))
            out[key] = m.group(3).strip()
            continue
        head = WAIVER_HEAD_RE.match(raw.strip())
        if head:
            # A waiver with no reason on its line: whatever follows is its
            # continuation, not the previous entry's, so drop the key.
            key = None
            refused.append(f"{head.group(1)}: {head.group(2)}")
            continue
        # A wrapped reason: mdformat reflows this file like any other
        # markdown, so a reason longer than the line width arrives as
        # indented continuations. Without joining them the gate would print
        # the first few words and call that the record.
        if key and raw[:1].isspace() and raw.strip():
            out[key] = f"{out[key]} {raw.strip()}"
        elif not raw.strip():
            key = None
    return out, refused


def apply_waivers(
    kind: str, items: list[str], declared: dict[tuple[str, str], str]
) -> tuple[list[str], list[tuple[str, str]]]:
    """Split *items* into (still stale, waived) for one *kind*."""
    stale, waived = [], []
    for item in items:
        reason = declared.get((kind, item))
        if reason is None:
            stale.append(item)
        else:
            waived.append((item, reason))
    return stale, waived


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--version", required=True, metavar="X.Y.Z")
    ap.add_argument(
        "--repo",
        default=str(ROOT),
        help="repo root (a test points this at its fixture)",
    )
    ap.add_argument(
        "--plot",
        action="append",
        default=[],
        metavar="SCRIPT=PNG",
        help="a script whose plot path `make gallery` passes on argv "
        "(the characterization), so its source cannot name it",
    )
    ap.add_argument(
        "scripts", nargs="*", help="the Makefile's GALLERY_SCRIPTS"
    )
    args = ap.parse_args(argv)

    cwd = pathlib.Path(args.repo)
    ref = last_tag(cwd)
    if not ref:
        print("release-freshness: no tag yet — nothing to compare against")
        return 0
    changed = changed_since(ref, cwd)

    rc = 0
    declared, refused = waivers(args.version, cwd)
    used: set[tuple[str, str]] = set()
    if refused:
        rc = 1
        for item in refused:
            print(
                f"release-freshness: waiver for {item} has no reason on its "
                "line -- put the first words of the reason after `--` on the "
                "same line"
            )

    given = dict(p.split("=", 1) for p in args.plot)
    gal = stale_gallery(changed, args.scripts, cwd, given)
    gal, waived_gal = apply_waivers("gallery", gal, declared)
    for item, reason in waived_gal:
        used.add(("gallery", item))
        print(f"release-freshness: WAIVED gallery {item} — {reason}")
    if gal:
        rc = 1
        print(
            f"release-freshness: {len(gal)} gallery script(s) changed since "
            f"{ref}, and their own plot under {ASSETS}/ did not:"
        )
        for s in gal:
            print(f"    {s}")
        print(
            "  The committed PNG is what the gallery page shows beside the\n"
            "  script it includes, so this would publish a picture of code\n"
            "  that no longer exists. Run `make gallery`, commit\n"
            "  docs/assets. A plot that re-rendered byte-identically leaves\n"
            "  no diff: waive it in release-waivers/ and say so."
        )

    bench = stale_benchmarks(changed, args.version, cwd)
    bench, waived_bench = apply_waivers("benchmarks", bench, declared)
    for item, reason in waived_bench:
        used.add(("benchmarks", item))
        print(f"release-freshness: WAIVED benchmarks {item} — {reason}")
    if bench:
        rc = 1
        print(
            f"release-freshness: perf-relevant code changed since {ref} and "
            f"{SNAPSHOTS}/v{args.version}/ does not exist "
            f"({len(bench)} path(s), e.g. {bench[0]})."
        )
        print(
            "  Refresh the benchmarks exactly as docs/dev/release.md §2b\n"
            "  lists (the one copy of those steps). Skipping is only\n"
            "  correct when no perf-relevant code moved — it did."
        )

    stamp = threads_stamp(cwd)
    old = [] if stamp is None else threads_record_problems(stamp, ref, cwd)
    if old and ("threads", "record") in declared:
        used.add(("threads", "record"))
        reason = declared["threads", "record"]
        print(f"release-freshness: WAIVED threads record — {reason}")
    elif old:
        rc = 1
        print(
            f"release-freshness: {THREADS_RECORD} (measured at "
            f"{stamp or 'no commit: the file is missing'}) does not describe "
            "this release:"
        )
        for line in old:
            print(f"    {line}")

    unused = sorted(set(declared) - used)
    if unused:
        rc = 1
        print(
            f"release-freshness: {len(unused)} waiver(s) in "
            f"{WAIVERS}/v{args.version}.md match nothing stale:"
        )
        for kind, item in unused:
            print(f"    {kind}: {item}")
        print(
            "  A waiver outliving its reason is how one silently widens\n"
            "  into a blanket skip. Delete the line, or name what is stale."
        )

    if rc == 0:
        print(
            f"release-freshness: OK — gallery, {SNAPSHOTS}/v{args.version} "
            f"and the threads record are current as of {ref}"
        )
    return rc


if __name__ == "__main__":
    raise SystemExit(main())
