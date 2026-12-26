#!/usr/bin/env python3
"""A `docs/x.md §N` citation must name a section that is really there.

Prose across this tree cites design sections by number in the hundreds, and
nothing checked any of them. Renumbering a document, or citing from memory,
leaves a reference that reads authoritative and points at the wrong argument
— the reader who follows it concludes the claim is unsupported.

That is not hypothetical. `carrier_nda_core.h` cited `docs/design/mpsk.md`
§2.3 three times: for the one-AGC-per-receiver argument, for the
squaring-loss measurement, and for the lock statistic's H0 variance. §2.3 is
"The invariant" — rate-keyed constants — and contains none of them. All
three were in the document, in §3.2 and §4.2. doppler#795 was filed on the
strength of the middle one, reporting that the `~6 dB Es/N0` floor "has no
measurement behind it that I can find anywhere in the tree"; it has a
measured table, six rows by three columns, in §3.2.

## The two halves, and why the second one is what matters

Checking that §N EXISTS catches a renumber or a deletion. It would NOT have
caught the case above, because §2.3 exists — it is simply about something
else.

So a citation may also name the section's TITLE, and when it does, the title
is checked against the heading. `§3.2, "The NDA discriminator + lock signal"`
is self-verifying: get the number wrong and the gate says so. Titles are
optional by design — requiring all 92 at once would be a mechanical edit
nobody reviews — and every one added is coverage that cannot regress.

## The three shapes a citation is written in

The first version of this gate recognised one shape — a `docs/…md` path with
`§N` directly after it — and reported "OK, 135 citations resolve" while a
third as many again sat unexamined beside them. That is the worse failure of
the two: a gate that names a number the reader trusts, over a set it chose.
`async-dsss-receiver.md` was split and its §12 moved to the companion
measurements page; the citations that broke were found by grep, not here.

So all three are recognised now, and a citation is a `(document, §number)`
pair however it is spelled:

1. **Path first** — ``docs/design/mpsk.md §3.2``, or ``… section 3.2``, and
   the number may be on the next line of a comment (``mpsk.md`` then
   `` * §3.2``): the async receiver's headers and validators spell it both
   ways, and the first version saw neither.
2. **A continuation** — ``…mpsk.md §3.4 and §3.5``, ``§7.1, §8``,
   ``§8.2/§8.3``. The second number inherits the first's document, and
   only across a joiner (`,` `;` `/` `and`), never across plain prose, so a
   page's own ``§4.1 and §4.2`` self-reference stays unclaimed.
3. **A markdown link** — ``[design §9.5](../design/mpsk.md)``, where the
   path comes *after* the number and is usually relative to the citing file.

Relative targets resolve against the citing file, which is what lets
``docs/design/*.md`` cite each other by bare filename — the spelling those
pages actually use.

## Which files are scanned

Every text file git tracks. The list this replaced named seven directories;
`native/benchmarks` and `native/examples` were not among them, so a benchmark
citing a section that had since moved was checked by nobody — found by
sabotaging a real citation and watching the gate stay green, which is the
only way an inclusion list's gaps ever are found. The suffix list that
followed (`.h .c .md .py`) was the same mistake one level down:
`native/validation/CMakeLists.txt` cited seven sections of a page that no
longer had them, and nothing read it. What counts as ours is already
recorded, once, by git, and a released claim in `CHANGELOG.md` cites a
section like any other.

## What it cannot check

A number that resolves is not a fact that survives. When an entry is cut
down and keeps its heading, every citation of it still resolves, while the
number it was cited FOR (a cost, a table row) may be gone from under it.
Only a reader who follows the citation sees that; a title, where one is
given, narrows it, and a cut that removes a cited number should search for
its citers (`git grep "§12.14"`) before it lands. Nor are these read:

- a range's upper end: ``§12.22-12.24`` checks §12.22 only;
- a continuation without its own mark: ``§12.15, 12.16`` checks §12.15;
- the step form: ``§12 step 7`` is read as §12, the step ignored;
- a lettered section: ``§12.3a`` is read as §12.3;
- a bare ``§N`` outside ``docs/``, or ``section N`` anywhere, with no page and
  no ``design`` before it, which in a file that names its page once is
  shorthand, and in any other is unanchored: name the page.

## A bare section mark on a docs page (doppler#3993)

On a page of ``docs/`` a reader follows a link, so a ``§N`` in its prose is
one: ``[§4.4](#44-the-detector)`` for this page, ``[§2.2](peer.md#22-...)``
for another. A bare one is refused, whether or not this page has that
section. A number that is on no heading here is refused too, because that is
what a removed or renumbered section leaves behind, and passing it would make
the rule go quiet just when a reference breaks.

It passes when the text beside it names the document (:func:`_named`): a
standard (``415.1-B-1 §7.4.1``, ``C23 §6.3``), a file (``loop-filter.md
§11``), a link to another page, or ``§4.2 of`` one of these. Beside means
next to it: "the record's runs (§4.2)" names nothing a gate can follow, and is
refused. Not read: a fence, a code span, a generated region, a page that says
it is GENERATED, ``docs/c-api`` and ``archive/``.

## A citation that names no page

``design §12.22`` and ``design section 12.22`` claim a design page without
saying which, so no gate can check them, and the async receiver's split
moved its §12 to another page while ~50 of them still said "design". They
are refused unless the file is in `scripts/.doc-section-bare-exempt`, a
ratchet of the ones that already existed: a file's count may only fall, and
a count that has fallen must be lowered in the list. Name the page —
``docs/design/<page>.md §N`` — and the citation is checked like the rest.
"""

from __future__ import annotations

import argparse
import contextlib
import pathlib
import re
import subprocess
import sys

from _docs_pages import pages, prose, unquoted
from _gitbase import (
    BaseUnreadableError,
    in_git_repo,
    resolve_base,
    show_at,
)

ROOT = pathlib.Path(__file__).resolve().parent.parent

#: `docs/design/mpsk.md` §3.2, "Optional title"  — backticks optional, the
#: section a bare number or dotted, `§` or the word `section`, and a comment
#: leader allowed between them (a path that ends one line of a C comment and
#: a `§` that starts the next).
_CITE = re.compile(
    r"(?P<doc>docs/[\w./-]+\.md)`?(?:\s|\*|#|//)*"
    r"(?:§|\b(?i:sections?)\b)(?:\s|\*|#|//)*(?P<sec>\d+(?:\.\d+)*)"
    r"(?P<title>\s*,\s*[\"“]([^\"”]{3,90})[\"”])?"
)

#: `design §12.22`, `design section 12.22`: a design page, unnamed.
_BARE = re.compile(
    r"\b(?i:design)(?:\s|\*|#|//)+(?:§|(?i:sections?)\b)(?:\s|\*|#|//)*"
    r"(?P<sec>\d+(?:\.\d+)*)"
)

#: A standard: a family and its number, or a number only a standard has.
_STANDARD = re.compile(
    r"(?:\b(?:CCSDS|ETSI|IEEE|ISO|ANSI|NIST|VITA|RFC|TS|TR|ITU(?:-[RT])?)"
    r"(?:\s+[\w./-]*\d[\w./-]*)?|\bSigMF|\bC(?:89|99|11|17|23)"
    r"|\b\d{3}\.\d+-[A-Z]-\d+[\w.]*|\b802\.\d+\w*)$"
)

#: A file name; the kinds whose own sections are numbered, a page or a test;
#: and the end of a link to another page (an anchor here, or an issue, is no
#: document).
_FILE = re.compile(r"[\w/-]+\.(?:md|h|c|py|toml|txt|rst|pdf)$")
_NUMBERED_FILE = re.compile(r"(?:[\w/-]+\.md|\btest_\w+\.(?:c|py))$")
_LINK_END = re.compile(
    r"\]\((?!#)(?![^)\s]*/(?:issues|pull|discussions|commit)/)[^)\s]+\)$"
)

#: `… of the [design](x.md)`, `… of viterbi.md`, `… of 415.1-B-1`, and a
#: path in brackets after the mark: `§2.3 (`src/…/validation/x/`)`.
_OF = re.compile(
    r"\s+\(`?(?:[\w./-]+\.md\b|(?:docs|src|native)/)"
    r"|\s+(?:of|in)\s+(?:the\s+)?(?:\[[^\][]*\]\((?!#)"
    r"|`?[\w./-]+\.(?:md|h|c|py)\b|(?:CCSDS\s+)?\d{3}\.\d+-[A-Z]-\d"
    r"|(?:RFC|TS|TR|IEEE)\s+\d|C(?:89|99|11|17|23)\b)"
)

#: What joins two marks into one citation: `§3 and §4`, `§3-§5`, `§3/§4`.
_JOIN = re.compile(r"\s*(?:[,;/–—-]|,?\s*\b(?:and|or|to)\b)?\s*")

#: Any markdown link, label and target; a mark inside its label is linked.
_ANY_LINK = re.compile(
    r"\[(?:[^\][]|\[[^\][]*\])*\](?:\([^)\s]*\)|\[[^\][]*\])"
)

#: What a page made by a generator says of itself: its text is fixed there.
_GENERATED_PAGE = re.compile(r"<!--\s*GENERATED by\b")

#: How many refused marks one page prints.
_SHOWN = 20

#: The ratchet of unnamed citations that predate the rule: `<count> <path>`.
#: A page of `docs/` counts its bare marks here too.
BARE_EXEMPT = pathlib.Path("scripts/.doc-section-bare-exempt")

#: The continuation: a second number sharing the first citation's document.
#: A JOINER is required — `,` `;` `/` or the word "and" — so that a page's
#: own `§4.1 and §4.2` self-reference, which names no document, is not
#: swept up, and so that two unrelated sentences never chain. The class
#: admits `*` and `#` because a C block comment and a markdown blockquote
#: both put a leader at the head of a wrapped line.
_TAIL = re.compile(
    r"(?P<sep>[\s,;/*#]*(?:and[\s,;/*#]*)?)§\s*(?P<sec>\d+(?:\.\d+)*)"
)

#: How far a continuation may reach. Long enough for `, ` and a wrapped
#: line's comment leader; far too short to cross a paragraph.
_TAIL_SPAN = 24

#: `[design §9.5](../design/mpsk.md)` — the number is in the link LABEL and
#: the path follows it, usually relative to the citing file. A label may
#: carry more than one (`[…'s §8.2/§8.3](x.md)`), so the numbers are pulled
#: from the label separately.
#:
#: The label holds no `[`: a half-open interval's `[-2^-53, 0)` earlier on
#: the page otherwise opened a label that ran, across paragraphs, to a
#: later `§N` and some unrelated link's `](x.md)`, and the gate read that
#: link's page as the cited one (#3276). The real link opens with its own
#: `[`, so excluding it is what ends the run. A line break stays allowed: a
#: label wrapped over two lines is still one link.
_LINK = re.compile(
    r"\[(?P<label>[^\][]*§[^\][]*)\]\((?P<doc>[^)\s]+?\.md)(?:#[^)\s]*)?\)"
)

#: A bare `§N` inside a link label.
_SEC = re.compile(r"§\s*(?P<sec>\d+(?:\.\d+)*)")

#: `### 3.2 The NDA discriminator + lock signal (canonical definition)`
_HEAD = re.compile(
    r"^#{1,6}\s+(?P<sec>\d+(?:\.\d+)*)\.?\s+(?P<name>.+?)\s*$", re.M
)

#: A Python file that names this script holds citations as SPECIMENS rather
#: than as claims: this script's own docstring, whose worked examples cite
#: sections that are deliberately wrong, and the test that seeds one of every
#: shape to prove the gate goes red. Derived rather than listed, so a second
#: such test is covered the moment it exists — and this file is covered by
#: the line below, which contains the mark it defines.
#:
#: Restricted to `.py` deliberately. A documentation page is free to name
#: this gate and to cite sections in the same breath, and must not be able
#: to silence itself by doing so.
SPECIMEN_MARK = "check_doc_sections"


def _norm(text: str) -> str:
    """Collapse a citation title to one line, comment leaders removed.

    A title long enough to be worth quoting wraps, and in a C header every
    continuation line starts with ` * `. Comparing the raw capture then fails
    on whitespace rather than on the thing being checked — which would make
    the gate unusable in exactly the files that cite most.
    """
    return (
        " ".join(re.sub(r"\n\s*[*#]?\s*", " ", text).split()).strip().lower()
    )


def resolve(
    doc: str, citing: pathlib.Path, root: pathlib.Path
) -> pathlib.Path:
    """The document a citation names, as a path on disk.

    A `docs/…` spelling is repository-relative, which is how a C header or
    the changelog names a page. Anything else is relative to the file doing
    the citing — the spelling `docs/design/*.md` pages use for each other,
    and the reason the markdown-link shape needs resolving at all rather
    than a prefix match. The exception is a `changelog.d/` fragment, which is
    read from the root `CHANGELOG.md` it is assembled into.
    """
    if doc.startswith("docs/"):
        return root / doc
    # A changelog fragment is read where `changelog-assemble` puts it, in the
    # root CHANGELOG.md, so its links resolve from there (#2571).
    home = citing.parent
    if citing.resolve().is_relative_to((root / "changelog.d").resolve()):
        home = root
    return (home / doc).resolve()


def citations(
    text: str, citing: pathlib.Path
) -> list[tuple[str, str, str | None, int]]:
    """Every `(document, section, title, offset)` this file claims.

    Offsets are of the `§` itself, and are what deduplicates the shapes:
    a link label that also happens to match the path-first form is one
    citation, counted once, not two.
    """
    out: dict[int, tuple[str, str, str | None, int]] = {}

    for m in _CITE.finditer(text):
        doc = m.group("doc")
        out[m.start("sec")] = (doc, m.group("sec"), m.group(4), m.start())
        # The continuation run: each number inherits `doc`, and each is the
        # anchor for the next, so `§1, §2, §3` resolves all three.
        pos = m.end("title") if m.group("title") else m.end("sec")
        while (tail := _TAIL.match(text, pos)) is not None:
            sep = tail.group("sep")
            if len(sep) > _TAIL_SPAN or not re.search(r"[,;/]|and", sep):
                break
            out[tail.start("sec")] = (
                doc,
                tail.group("sec"),
                None,
                tail.start(),
            )
            pos = tail.end("sec")

    for m in _LINK.finditer(text):
        doc = m.group("doc")
        if "://" in doc:
            continue
        base = m.start("label")
        for s in _SEC.finditer(m.group("label")):
            out[base + s.start("sec")] = (
                doc,
                s.group("sec"),
                None,
                base + s.start(),
            )

    return [out[k] for k in sorted(out)]


def headings(doc: pathlib.Path) -> dict[str, str]:
    if not doc.is_file():
        return {}
    return {
        m.group("sec"): m.group("name")
        for m in _HEAD.finditer(doc.read_text(encoding="utf-8"))
    }


def source_files(root: pathlib.Path) -> list[pathlib.Path]:
    """Every file of ours that could carry a citation.

    What counts as "ours" is asked of git rather than listed here. The list
    this replaced named seven directories, and `native/benchmarks` and
    `native/examples` were not among them — so a benchmark citing a section
    that had since moved to another page was never checked. That was found
    by sabotaging a real citation and watching the gate stay green, which is
    the only way an inclusion list's gaps ever are found.

    A tree that is not a git checkout — the seeded one the gate's own test
    builds — is walked instead.
    """
    try:
        out = subprocess.run(
            ["git", "-C", str(root), "ls-files", "-z"],
            capture_output=True,
            check=True,
        ).stdout.decode("utf-8", "replace")
        names = [n for n in out.split("\0") if n]
    except (OSError, subprocess.CalledProcessError, UnicodeError):
        names = []
    paths = [root / n for n in names] if names else list(root.rglob("*"))
    return [p for p in paths if p.is_file()]


def _claimed(text: str) -> set[int]:
    """Offsets of every `§N` number a link label already ties to a page."""
    return {
        m.start("label") + s.start("sec")
        for m in _LINK.finditer(text)
        for s in _SEC.finditer(m.group("label"))
    }


def bare(text: str, claimed: set[int]) -> list[int]:
    """Offsets of the `design §N` citations that name no page.

    A number some other shape already claimed is not bare: the label of
    `[design §3.2](widget.md)` names its page in the link.
    """
    return [
        m.start()
        for m in _BARE.finditer(text)
        if m.start("sec") not in claimed
    ]


def _named(text: str, start: int, end: int) -> bool:
    """Does the text beside a run of marks name the document it cites?

    ``start`` and ``end`` bound the run. Before it, a possessive, a closing
    backtick and a comma may stand between the name and the mark, and an
    opening bracket after a page, a test or a link: "45 dB-Hz (§4.2)", "C23
    (§3)" and "`widget_core.c` (§8)" do not say whose section it is.
    """
    before = re.sub(r"\s+", " ", text[max(0, start - 200) : start]).rstrip()
    opened = before.endswith("(")
    before = before.rstrip("( ")
    apart = opened or before.endswith(",")
    before = re.sub(r"[`*_]*(?:['’]s)?[`*_]*,?$", "", before)
    if (_NUMBERED_FILE if apart else _FILE).search(before):
        return True
    if _LINK_END.search(before):
        return True
    if not opened and _STANDARD.search(before):
        return True
    return _OF.match(text, end) is not None


def bare_marks(text: str) -> list[int]:
    """Offsets of a docs page's ``§N`` that no link and no name ties down.

    >>> bare_marks("The gain (§3.2) and [§4](#4-noise).")
    [10]
    >>> bare_marks("Within 20 s (415.1-B-1 §7.4.1), and loop-filter.md §11.")
    []
    """
    if _GENERATED_PAGE.search(text):
        return []
    seen = prose(text)
    links = [m.span() for m in _ANY_LINK.finditer(text)]
    runs: list[list[re.Match[str]]] = []
    for m in _SEC.finditer(seen):
        if any(a <= m.start() < b for a, b in links):
            continue
        last = runs[-1][-1].end() if runs else 0
        if (
            runs
            and "\n\n" not in seen[last : m.start()]
            and _JOIN.fullmatch(seen, last, m.start())
        ):
            runs[-1].append(m)
        else:
            runs.append([m])
    return [
        m.start()
        for run in runs
        if not _named(text, run[0].start(), run[-1].end())
        for m in run
    ]


def _write_this(text: str, at: int, heads: dict[str, str]) -> str:
    """What to write in place of the bare mark at ``at``."""
    m = _SEC.match(text, at)
    assert m is not None
    sec = m.group("sec")
    if sec not in heads:
        return (
            f"§{sec}: this page has no such section; link the page that has "
            f"it, [§{sec}](<page>.md#<anchor>), or name the standard before it"
        )
    anchor = "<anchor>"
    # The site's own function. The environment that builds the docs has it;
    # one that does not still gets the finding.
    with contextlib.suppress(ImportError):
        from markdown.extensions.toc import slugify

        anchor = slugify(f"{sec} {heads[sec]}", "-")
    return (
        f"§{sec}: write [§{sec}](#{anchor}), or, if another page's section is "
        f"meant, [§{sec}](<page>.md#<anchor>)"
    )


def _refused(
    root: pathlib.Path, rel: str, text: str, hits: list[int], then: str | None
) -> list[str]:
    """One line for each mark in ``hits``; only new lines' when known.

    ``then`` is the page at the base. A page may hold a hundred listed
    marks, and the one just added is what the author has to find.
    """
    lines = text.splitlines()
    old = set(then.splitlines()) if then is not None else set()
    number = {at: text.count("\n", 0, at) for at in hits}
    new = [at for at in hits if lines[number[at]] not in old] or hits
    heads = headings(root / rel)
    out = [
        f"{rel}:{number[at] + 1}: {_write_this(text, at, heads)}"
        for at in new[:_SHOWN]
    ]
    if len(new) > _SHOWN:
        out.append(f"... and {len(new) - _SHOWN} more")
    return out


def grown(root: pathlib.Path, base: str, allowed: dict[str, int]) -> list[str]:
    """Entries of the list that rose, or are new, since the merge base.

    A list an author may raise is no ratchet, so a page that is new, renamed
    or split starts at zero: its marks are linked in the move. The one
    exception is the change that brings the docs rule, whose base has no
    ``bare_marks`` in this script: its first counts are the baseline.

    Raises
    ------
    BaseUnreadableError
        ``base`` does not resolve. The caller fails closed.
    """
    rev = resolve_base(root, base)
    script = show_at(root, rev, "scripts/check_doc_sections.py")
    if script is not None and "def bare_marks(" not in script:
        return []
    was = _counts(show_at(root, rev, BARE_EXEMPT.as_posix()) or "")
    return [
        f"  {BARE_EXEMPT}: {rel} went from {was.get(rel, 0)} to {n}; the "
        f"list only shrinks, and a new or renamed page starts at zero. Link "
        f"the references instead"
        for rel, n in sorted(allowed.items())
        if n > was.get(rel, 0)
    ]


def exempt(root: pathlib.Path) -> dict[str, int]:
    """The ratchet: each listed file's allowed count of unnamed citations."""
    path = root / BARE_EXEMPT
    return _counts(path.read_text(encoding="utf-8")) if path.is_file() else {}


def _counts(text: str) -> dict[str, int]:
    """``{path: count}`` of the list's text."""
    out: dict[str, int] = {}
    for line in text.splitlines():
        line = line.split("#", 1)[0].strip()
        if line:
            n, name = line.split(None, 1)
            out[name] = int(n)
    return out


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument(
        "--root",
        type=pathlib.Path,
        default=ROOT,
        help="tree to scan; the gate's own test points this at a seeded one, "
        "so that it is proven to go red rather than observed to be green",
    )
    ap.add_argument(
        "--base",
        default="",
        help="also refuse a list entry that rose since the merge base with "
        "this ref; without it only the counts are held (a shallow checkout "
        "has no base to read)",
    )
    args = ap.parse_args(argv)
    root = args.root.resolve()

    cache: dict[pathlib.Path, dict[str, str]] = {}
    bad: list[str] = []
    n_cites = n_titled = 0

    files = source_files(root)
    if not files:
        print(
            "check_doc_sections: FAIL — no files to scan; the scan matched "
            "nothing, so it did not run, so it has not passed"
        )
        return 1

    allowed = exempt(root)
    n_bare: dict[str, list[str]] = {}
    docs = set(pages(root)) if (root / "docs").is_dir() else set()
    rev = ""
    if args.base and in_git_repo(root):
        try:
            bad += grown(root, args.base, allowed)
            rev = resolve_base(root, args.base)
        except BaseUnreadableError:
            bad.append(
                f"  cannot resolve {args.base}; whether {BARE_EXEMPT} grew "
                "is unchecked"
            )
    for f in sorted(set(files)):
        try:
            text = f.read_text(encoding="utf-8")
        except (OSError, UnicodeDecodeError):
            continue
        if f.suffix == ".md":
            text = unquoted(text)
        if f.suffix == ".py" and SPECIMEN_MARK in text:
            continue
        if f.relative_to(root) == BARE_EXEMPT:
            continue
        cites = citations(text, f)
        rel = f.relative_to(root).as_posix()
        hits = bare(text, _claimed(text))
        if f in docs:
            hits = bare_marks(text)
            if len(hits) > allowed.get(rel, 0):
                then = show_at(root, rev, rel) if rev else None
                bad.append(
                    f"  {rel}: {len(hits)} bare section reference(s), "
                    f"{allowed.get(rel, 0)} allowed by {BARE_EXEMPT}. A "
                    "reference on a docs page is a link:\n      "
                    + "\n      ".join(_refused(root, rel, text, hits, then))
                )
            n_bare[rel] = [""] * min(len(hits), allowed.get(rel, 0))
        elif hits:
            n_bare[rel] = [
                f"{rel}:{text.count(chr(10), 0, at) + 1}" for at in hits
            ]
        for name, sec, title, at in cites:
            doc = resolve(name, f, root)
            line = text.count("\n", 0, at) + 1
            where = f"{f.relative_to(root).as_posix()}:{line}"
            if doc not in cache:
                cache[doc] = headings(doc)
            heads = cache[doc]
            if not heads:
                bad.append(
                    f"  {where}: cites {name}, which has no "
                    f"numbered sections (or does not exist)"
                )
                continue
            n_cites += 1
            if sec not in heads:
                near = ", ".join(sorted(heads)[:6])
                bad.append(
                    f"  {where}: {name} has no §{sec}  (it has {near}, …)"
                )
                continue
            if title:
                n_titled += 1
                want = _norm(title)
                got = heads[sec]
                if want not in _norm(got):
                    bad.append(
                        f'  {where}: §{sec} is "{got}",\n'
                        f'      not "{want}" — the number or '
                        f"the title is "
                        f"wrong, and a reader who follows it lands on the "
                        f"wrong argument"
                    )

    for rel, where in sorted(n_bare.items()):
        ok = allowed.get(rel, 0)
        if len(where) > ok:
            bad.append(
                f"  {rel}: {len(where)} citation(s) say `design §N` without "
                f"naming the page ({ok} allowed by {BARE_EXEMPT}); name it, "
                f"docs/design/<page>.md §N:\n      " + "\n      ".join(where)
            )
    for rel, ok in sorted(allowed.items()):
        have = len(n_bare.get(rel, []))
        if have < ok:
            bad.append(
                f"  {BARE_EXEMPT}: {rel} is allowed {ok} unnamed "
                f"citation(s) and has {have}; lower its entry (the list "
                f"only shrinks)"
            )

    if bad:
        print("check_doc_sections: a citation points somewhere it should not.")
        print(
            "  Prose that cites a section by number is a claim like any "
            "other.\n"
        )
        print("\n".join(bad))
        return 1
    print(
        f"check_doc_sections: OK — {n_cites} section citation(s) resolve, "
        f"{n_titled} of them title-checked"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
