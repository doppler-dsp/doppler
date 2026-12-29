#!/usr/bin/env python3
"""The lifecycle, object by object: which of the card's phases are present.

``docs/dev/contributing/adding-algorithms.md`` opens with a card: its
principles and a table of phases every object goes through. Each phase has
a gate or a named artifact, and no gate shows, for the objects a branch
touches, which phases are there. Two pull requests were cleared on green CI
with phases 6, 8, 9 and 10 incomplete (doppler#3140). This is that view,
and the gate on a new gap.

How it works
------------
**The page is the declaration.** The phase numbers and names are read from
the table between ``<!-- spine-card:start -->`` and ``<!-- spine-card:end
-->``. ``CHECKERS`` holds one function per phase and ``REVIEW_ONLY`` the
phases no file can answer, each with its reason. A phase on the card that
is in neither, or a name in either that the card does not list, fails the
run: one declaration, checked in both directions.

**The objects are derived.** They are the components of the jm manifest
(``just_makeit.components(load_manifest(root))``). A header directory with
no manifest (``mpsk``, ``conv``, ``rs``, ``util``: function primitives) and
a ``kind = "handle"`` module are not components and have no table here;
that rule is printed with every run. The objects a branch touches are the
paths of ``git diff --name-only <base>...HEAD`` mapped by ``touched()``.

**A row is answered by the gate that owns it.** Each checker calls the
script that already decides the question and adds a check only where
nothing does:

========== ==================== =========================================
phase      item                 answered by
========== ==================== =========================================
Why        design-page          added here: a ``docs/design/`` page names
                                the object (``_mentioned_tokens`` of
                                ``check_user_docs.py`` reads the page)
Declare    manifest, module     the jm manifest itself
Implement  header, source       added here: the two files exist
Pin        c-test               ``owner()`` of ``check_bench_coverage.py``
                                over ``native/tests/**/test_*.c``
Bind       class, fragment      ``public_classes()`` of
                                ``check_user_docs.py``; the fragment file
Instrument state                ``check_serializable.py`` and its two
                                lists
Explore    sweep                added here: ``native/validation/<obj>_*.c``
                                or a characterization subject, attributed
                                by ``owner()``
Certify    report, log-row      the globs and markers of
                                ``gen_validation_log.py``
User story guide, py-example,   ``gaps()`` of ``check_user_docs.py`` and
           gallery              its ratchet, ``docs/.user-docs-exempt``
User story c-example            added here (doppler#3137): a
                                ``native/examples/*.c`` includes the
                                object's header, or the umbrella header and
                                calls the object
User story c-bench, py-bench    ``owner()`` over ``native/benchmarks``;
                                ``names_used()`` of ``check_user_docs.py``
                                over the module's ``bench_*.py``
Land       changelog,           ``make changelog-check`` and
           issue-link           ``scripts/issue-link-check.sh``, run and
                                read
========== ==================== =========================================

**Five states.** An item is *present*, *unchanged* (below), *missing*,
*skipped* or *not applicable*, and a row takes the worst of its items. Not
applicable is a rule, stated in the evidence cell: an object with no example
has no gallery decision to make, and Land is a fact about a branch, so an
object the branch does not touch has none.

**A gap is held, declared, or refused.** A missing item passes when one of
these is true, and fails the run otherwise:

- the gate that owns it already lists it (``docs/.user-docs-exempt``,
  ``scripts/.serializable-ignore``);
- ``scripts/.spine-gaps`` lists it, one ``<object> <phase>/<item>:
  <reason>`` a line;
- for Land only, a ``Spine-skip:`` trailer in one of the branch's own
  commits names the phase and the object.

``scripts/.spine-gaps`` only shrinks: a line whose gap is closed fails as
stale, and a line the merge base did not hold fails as added, unless a
``Spine-skip:`` trailer of the branch declares that phase for that object.
The trailer is the declaration and the line is its record. Both are
needed, because a trailer is read from ``git log <base>..HEAD`` and that
range is empty once the branch merges: the line is what keeps the declared
gap passing on ``main`` and on every later branch, and it carries the
issue number that says who owns it.

The trailer's form, one a line::

    Spine-skip: <phase> <object>: <reason> (#<issue>)

``<phase>`` is the card's name or number. The reason and the issue are
mandatory, and a line that starts ``Spine-skip:`` and does not parse is an
error, never ignored. Only the branch's OWN commits are read:
``issue-link-check.sh`` refuses a branch whose commit is a base commit
under a new hash, and when it does, no trailer of that branch counts.

**A new object lands with its report, design page and guide**
(doppler#3990). For an object the merge base did not have, a gap in
``ARRIVES`` fails, and no ``Spine-skip``, ``scripts/.spine-gaps`` line or
``docs/.user-docs-exempt`` line excuses it. Every other row stays as above: a
sweep may still be declared and recorded. An object with no public Python
class owes no guide page.

An object is new when no manifest file at the merge base declares it
(:func:`arrivals`). It is a rename, and not new, only if another object left
the manifests on this branch and git pairs the two manifests, or the two
public headers, as a rename. So a copy of a manifest is new, and two objects
that swap names in one branch may read as new. A renamed object's gaps move
with it by a ``Spine-skip``, as before.

A new object may be certified in a report that has a shared name (``rs``,
``conv``), and nothing declares which objects such a report covers. Until one
does (doppler#3989), a report that this branch adds or changes and that names
the object (:func:`shared_report`) lifts the refusal, and the gap is declared
and recorded as any other. Naming is not certifying: the reviewer checks that
the report measures the object.

**A change answers for what describes it.** Whether a page or a report
exists says nothing about whether it is still true. Two triggers ask four
rows for a file changed in the same branch (doppler#3974). Both come from
``changed_c()``, which reads a C file's code and the words of its comments
apart, so commenting a line out is a change of code; white space, reflowed
comments and ``#include`` lines are no change.

========== ================= ==========================================
row        asked when        satisfied by a change to
========== ================= ==========================================
Why        the contract      a ``docs/design/`` page that names it
User story the contract      a ``docs/guide/`` page that names its class
Explore    the code          its validator or record in
                             ``native/validation/``, or its
                             characterization
Certify    the code, or a    its ``results.md`` or the data beside it
           claim (below)
========== ================= ==========================================

*The contract* is the object's public header, in code or in words: in
doppler the header's comments are part of it. *The code* is its C source or
a header of its own, in code only: a faster kernel moves performance and
touches no header, and a comment moves none. A validator's script and a
figure are not a report's data.

Each fails when the branch left it alone. A benchmark is shown as
*unchanged* when the contract changed, and does not fail. A trailer says
what was left alone is still true::

    Spine-same: <phase> <object>: <reason>

The reason is mandatory. For Explore and Certify it is evidence, so it is
the committed command that was run (a make target or a validator) and the
commit it ran at; the gate asks for that and does not parse it, and the
reviewer reads it. One line for Certify answers Explore too, because one
run is the evidence for both. There is no issue and no
``scripts/.spine-gaps`` line, because nothing is owed. A trailer for a row
the branch gave no cause to ask is an error. Work owed later is a
``Spine-skip``, which names the issue and covers the row. A missing page or
report is a gap as before, and is not asked for twice.

**A new claim is not excused by a held gap** (doppler#3979). A claim is a
sentence in a public header that a caller can rely on and a test could show
false: a value or a bound, what is returned or refused, ownership, thread
safety, an order, a default; a signature or a constant too. The gate does not
read English. :func:`claims` drops what structure alone can tell is none, and
whatever is left of the header's change counts:

- ``@code`` blocks, issue links, URLs, and an ``@see`` up to the next blank
  line or command, so a promise written straight under one is not seen;
- the comment of a field or a ``static`` function that starts "Internal", and
  the comments inside a struct whose own comment says all its fields are
  internal. The declaration still counts, and so does the comment of a public
  function, however it starts.

A counted change asks Certify, whether the object's report is there, and was
left alone, or is a held gap. It asks for the design page and the guide page
where the object has none and a list holds that. Any other held gap (a C
example, a figure, a benchmark, a sweep) stays held. A change that promises
nothing new says so::

    Spine-same: Certify <object>: no new claim, <why>

The words "no new claim" open the reason, with why after them, and the gate
reads that much: a line that names the command run for a code change says
nothing about the header, so it does not answer (doppler#4004). Any one line
that has them does, and a second line for the run may stand beside it.

That one line answers the missing pages too. A page that exists and was left
alone keeps its own line: whether it is still true is another question.

A claim that is new, the same for several objects and measured once, is
certified in one report for all of them. Each object's line says where::

    Spine-same: Certify <object>: certified in <report>, <the limit's name>

``<report>`` is the report's directory (``dp_tlm``), and the limit's name is
its claim as section 4 of the report has it. The gate accepts the line only if
the branch changes that ``results.md``, the report names the object
(:func:`names_object`), section 4 holds that limit and the limit names the
object too, and says which is missing (:func:`certified_in`): a limit about
another object certifies nothing here. The limit has to be new on the branch:
one the base already had measured the object as it was. It answers Certify and
nothing else: the claim is new, so a missing page is still owed, and Explore
keeps its own line for the code. A held missing report stays held.

Any other claim that IS new has no such line: it brings a C test seen to fail
and a limit in the report. Until that is ready the sentence stays out of the
header: a ``Spine-skip`` does not answer a row asked for a claim, though it
answers every other row as before. The gate cannot tell the two apart, so the
reviewer judges the sentence.

**What this does not see.** A promise made only in an example, or only in a
comment that says it is internal, asks for nothing. Rewording that keeps the
promise, and a note on how the code works, are asked for a line they do not
owe. A gap declared on the same branch as the claim passes, by its
``Spine-skip`` and its line in ``scripts/.spine-gaps``: that is how a new
object lands without its sweep, and the rule above is about gaps ``main``
already held. A change of behavior that leaves the public
header as it was, comments included, asks for no page, only for evidence.
Asking for pages on every change to a ``.c`` file stopped 15 of the 16
merges that had one, and 12 of those needed no page.

Nor whether a claim was validated. Explore characterizes: sweeps, trials
and timings say how the object behaves. Certify validates: a changed claim
needs a C test seen to fail and a limit in section 4 of the report
(``docs/dev/contributing/validation.md``). Regenerated data changes the
report's files, so it passes here, and it certifies nothing.

A core that is no object (``resamp``) counts as the object that wraps it:
the one whose state type is a typedef of the core's (``typedef
dp_resamp_state_t dp_Resampler_state_t;``). An object that holds a core in a
struct of its own (``doppler_channel``) does not wrap it. The core's
evidence is the object's too: ``validation/resamp/results.md`` is
``Resampler``'s report, so a ``scripts/.spine-gaps`` line that says it has
none is stale (doppler#3979). A C file that maps to no object is listed in
the report.

Whether the edit to the page is the right one stays with review.

**The principles have one source.** ``CLAUDE.md`` carries a copy of the
card's principles between ``<!-- spine-principles:start -->`` and
``<!-- spine-principles:end -->``. A copy that differs from the page fails,
as does a ``CLAUDE.md`` without the markers; ``--fix`` rewrites the copy
from the page, and ``make format`` runs it (``docs-relink``).

Output
------
The card's principles, then one Markdown table per touched object (every
object with ``--all``), on stdout: valid Markdown, so CI appends it to the
job summary (``--summary FILE``) and an author pastes it at the top of a
pull request. Failures go to stderr. Exit 0 when every gap is held or
declared, 1 otherwise.

Usage
-----
    python scripts/check_spine.py [--root DIR] [--base REF] [--all]
                                  [--summary FILE] GALLERY...
    python scripts/check_spine.py --fix
"""

from __future__ import annotations

import argparse
import ast
import os
import re
import subprocess
import sys
from pathlib import Path
from typing import TYPE_CHECKING, NamedTuple

sys.path.insert(0, str(Path(__file__).resolve().parent))
from _c_source import live_code, strip_comments
from _gitbase import (
    BaseUnreadableError,
    added_since_base,
    gate_lines,
    in_git_repo,
    resolve_base,
)
from _layout import C_PREFIX, HEADER_ROOT, PKG
from _pydocs import kinds
from check_bench_coverage import owner
from check_serializable import _is_serializable, _load_list
from check_user_docs import (
    EXEMPT as USER_DOCS_EXEMPT,
)
from check_user_docs import (
    _mentioned_tokens,
    example_names,
    mentioned_in,
    names_used,
    parse_entries,
)
from check_user_docs import (
    gaps as user_docs_gaps,
)
from gen_validation_log import BLOB, END_MARKER, GLOBS, START_MARKER

if TYPE_CHECKING:
    from collections.abc import Callable, Iterable

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
PAGE = "docs/dev/contributing/adding-algorithms.md"
RATCHET = "scripts/.spine-gaps"
SELF = "scripts/check_spine.py"
CARD_START = "<!-- spine-card:start -->"
CARD_END = "<!-- spine-card:end -->"
PRINCIPLES_LEAD = "**The principles.**"
PHASES_LEAD = "**The phases.**"
#: The copy of the principles every session loads, and its markers.
COPY = "CLAUDE.md"
COPY_START = "<!-- spine-principles:start -->"
COPY_END = "<!-- spine-principles:end -->"
STATELESS = "scripts/.serializable-stateless"
STATE_IGNORE = "scripts/.serializable-ignore"
VALIDATION_LOG = "docs/dev/contributing/validation-log.md"
ISSUE_LINK = HERE / "issue-link-check.sh"

#: One card row: ``| 4 | **Pin** | ... | proven by |``.
CARD_ROW_RE = re.compile(r"^\|\s*(\d+)\s*\|\s*\*\*(.+?)\*\*\s*\|(.*)\|\s*$")
#: ``<object> <phase>/<item>: <reason>`` -- the shape of
#: ``docs/.user-docs-exempt``, with the rule split into phase and item.
ENTRY_RE = re.compile(r"^(\S+)\s+([a-z-]+)/([a-z-]+):\s*(\S.*)$")
#: A well-formed trailer. The phase may be two words ("User story"), so the
#: object is the last token before the first colon after the keyword.
SKIP_RE = re.compile(
    r"^Spine-skip:\s*(?P<phase>\S.*?)\s+(?P<object>\S+):\s*"
    r"(?P<reason>\S.*?)\s*\(#(?P<issue>\d+)\)\s*$"
)
#: The same, for a page that is still true: a reason, and no issue.
SAME_RE = re.compile(
    r"^Spine-same:\s*(?P<phase>\S.*?)\s+(?P<object>\S+):\s*(?P<reason>\S.*)$"
)
#: Each trailer: its form, and the form as a failure spells it.
TRAILERS = {
    "Spine-skip": (SKIP_RE, "<phase> <object>: <reason> (#<issue>)"),
    "Spine-same": (SAME_RE, "<phase> <object>: <reason>"),
}
#: The phases a change answers for, by slug: to the contract, and to the code.
PAGES = ("why", "user-story")
EVIDENCE = ("explore", "certify")
CURRENT = (*PAGES, *EVIDENCE)
#: What each evidence row asks for: one characterizes, the other validates.
TODO = {
    "explore": "re-run the characterization and commit what it shows",
    "certify": (
        "a changed claim needs a C test seen to fail and a limit in the "
        "report's section 4 (docs/dev/contributing/validation.md); new data "
        "alone certifies nothing"
    ),
}
#: The held gaps a new claim is not excused by, and what brings each.
CLAIMED = {
    ("why", "design-page"): "a design page",
    ("user-story", "guide"): "a guide page",
    ("certify", "report"): "a report",
}
#: What an object that is new on the branch owes at once: the one list. The
#: item, and what it is called.
ARRIVES = {
    ("why", "design-page"): "design page",
    ("certify", "report"): "validation report",
    ("user-story", "guide"): "guide page",
}
#: Said wherever a claim is asked for: the gate reads structure, not English.
NEW_CLAIM = (
    "this gate cannot tell a new claim from a reworded one. A new claim "
    "brings a C test seen to fail and a limit in the report's section 4 "
    "(docs/dev/contributing/validation.md), and has no Spine-same line, but "
    "where one report measures it for several objects: `certified in "
    "<report>, <the limit's name>`; "
    "until that evidence is ready, leave the sentence out of the header. A "
    "Spine-skip does not answer it, nor does a Spine-same whose reason does "
    "not start with 'no new claim' and then say why"
)
#: What is shown when left alone, and does not fail.
SHOWN = ("benchmark",)
#: In a report's directory, what makes the report and is not its data.
NOT_DATA = (".py", ".png")
#: A C file as tokens: a literal is one, so the space inside it counts.
TOKEN_RE = re.compile(r'"(?:\\.|[^"\\\n])*"|\w+|\S')
INCLUDE_LINE_RE = re.compile(r"^\s*#\s*include\b.*$", re.M)
#: A comment's own marks: its opening, its closing, and the star that leads
#: each line of a block. Dropped so that a reflowed comment is unchanged.
COMMENT_MARK_RE = re.compile(r"/\*+!?|\*+/|//+|^\s*\*+(?=\s|$)", re.M)
#: One comment, where :func:`_comments` has found that one starts.
COMMENT_RE = re.compile(r"/\*.*?\*/|//[^\n]*", re.S)
#: How the reason of a line that answers a possible new claim starts: the
#: words, then why.
NONE_NEW_RE = re.compile(r"no new claim\b\W+\w", re.I)
#: How the reason of a line for a claim measured in one report for several
#: objects starts, and the whole of it.
CERTIFIED_IN = "certified in"
CERTIFIED_RE = re.compile(
    rf"{CERTIFIED_IN}\s+(?P<report>[^\s,]+),\s*(?P<limit>\S.*)$", re.I
)
#: Section 4 of a report, whatever its heading says after "Limits", and a
#: limit in it: the verdict, then the claim.
LIMITS_RE = re.compile(r"^## 4\. Limits\b[^\n]*$(.*?)(?=^## |\Z)", re.M | re.S)
LIMIT_RE = re.compile(r"^\| PASS \| (.*?) \|", re.M)
#: The backslash that carries a macro on to its next line.
CONTINUED_RE = re.compile(r"\\(?=[ \t]*$)", re.M)
#: What a comment holds that is no claim: an example, a cross-reference up
#: to the next blank line or command, an issue, a URL.
NO_CLAIM_RE = re.compile(
    r"[@\\]code\b.*?[@\\]endcode"
    r"|[@\\](?:see|sa)\b.*?(?=\n[ \t]*\*?[ \t]*(?:\n|[@\\]\w)|\*/|\Z)"
    r"|https?://[^\s)]+|[\w./-]*#\d+\b",
    re.S,
)
#: A comment that opens by saying it is internal.
SAYS_INTERNAL_RE = re.compile(
    r"/[*/]+!?<?\s*(?:[@\\]brief\s+)?internal\b", re.I
)
#: A struct's comment that says it of every field.
ALL_INTERNAL_RE = re.compile(r"\ball fields\b[^.;]*\binternal\b", re.I)
#: The text before a brace, when what it opens is a list of fields.
STRUCT_RE = re.compile(r"\b(?:struct|union)(?:\s+\w+)?\s*$")
#: Where objects are declared, and the line that opens one.
MANIFESTS = ("just-makeit.toml", "objects")
DECLARES_RE = r"^\[[A-Za-z0-9_]+\]"
#: A header that is not an object's contract.
INTERNAL = ("_private.h", "_impl.h")
INCLUDE_RE = re.compile(
    rf'^\s*#\s*include\s*[<"]{re.escape(PKG)}/([^/">]+)/', re.M
)
UMBRELLA_RE = re.compile(
    rf'^\s*#\s*include\s*[<"]{re.escape(PKG)}/{re.escape(PKG)}\.h[">]', re.M
)

PRESENT, MISSING, SKIPPED, NA = "present", "missing", "skipped", "n/a"
UNCHANGED = "unchanged"

#: What closes each gap, printed with the failure.
FIX = {
    "why/design-page": "write docs/design/<algo>.md and name the object's "
    "class or header in backticks",
    "declare/manifest": "declare it in objects/<obj>.toml",
    "declare/module": "list it in its modules/<mod>.toml `objects`",
    "implement/header": "write the header",
    "implement/source": "write the implementation",
    "pin/c-test": "write native/tests/<obj>/test_<obj>_core.c",
    "bind/class": "export its class from the package's __all__ "
    "(make jm-apply)",
    "bind/fragment": "render its binding (make jm-apply)",
    "instrument/state": 'set serializable = "true" and write the triplet, '
    f"or list it in {STATELESS} with the reason",
    "explore/sweep": "write native/validation/<obj>_*.c, or a "
    "characterization subject named for it",
    "certify/report": "certify it, in tests/validation/<obj>/results.md of "
    "its module: docs/dev/contributing/validation.md",
    "certify/log-row": "make docs-relink",
    "user-story/guide": "name its class in backticks in a docs/guide/ page",
    "user-story/py-example": "use its class in a src/doppler/examples/ script",
    "user-story/gallery": "add its example to GALLERY_SCRIPTS, or give the "
    "reason in src/doppler/examples/.no-figure",
    "user-story/c-example": "write a native/examples/*.c that includes its "
    "header",
    "user-story/c-bench": "fill in native/benchmarks/<obj>/bench_<obj>_core.c",
    "user-story/py-bench": "use its class in a bench_*.py of its module",
    "land/changelog": "add changelog.d/<section>/<slug>.md",
    "land/issue-link": "add `Closes #N` or `No-issue:` to a commit",
}


class Item(NamedTuple):
    """One artifact a phase owes, and what was found.

    ``held`` names the list of the OWNING gate when that gate already
    carries this gap (``docs/.user-docs-exempt``), so the gap is not
    recorded a second time in ``scripts/.spine-gaps``.
    """

    name: str
    state: str
    evidence: str
    held: str = ""


class Phase(NamedTuple):
    """One row of the card."""

    number: int
    name: str
    proven_by: str

    @property
    def slug(self) -> str:
        """The name as a ratchet key spells it: ``user-story``."""
        return self.name.lower().replace(" ", "-")


class Skip(NamedTuple):
    """One parsed trailer; ``issue`` is empty for a ``Spine-same``."""

    phase: str
    obj: str
    reason: str
    issue: str


class Tree(NamedTuple):
    """Everything the checkers read, gathered once for all objects."""

    root: Path
    manifest: dict[str, object]
    objects: list[str]
    names: set[str]
    module: dict[str, str]
    package: dict[str, str]
    classes: dict[str, dict[str, str]]
    user_gaps: set[tuple[str, str]]
    user_held: set[tuple[str, str]]
    examples: dict[str, set[str]]
    design: dict[str, set[str]]
    c_examples: dict[str, set[str]]
    c_tests: dict[str, list[str]]
    c_benches: dict[str, list[str]]
    py_benches: dict[str, dict[str, set[str]]]
    sweeps: dict[str, list[str]]
    reports: dict[str, str]
    log: str
    stateless: set[str]
    state_ignore: set[str]
    land: dict[str, Item]
    guide: dict[str, set[str]]
    wraps: dict[str, str]
    changed: set[str]
    was: dict[str, str]
    touched: set[str]
    contract: set[str]
    code: set[str]
    claimed: set[str]
    unmapped: list[str]


def _read(path: Path) -> str:
    return path.read_text(encoding="utf-8") if path.is_file() else ""


def read_card(root: Path) -> tuple[list[str], list[Phase]]:
    """The card's principles, verbatim, and its phases.

    The principles are the lines from the one starting ``**The
    principles.**`` up to, and not including, the one starting ``**The
    phases.**``, so what is printed above a report is the page's text and
    never a second copy of it.

    Raises
    ------
    SystemExit
        The page, either marker or the table is absent: there is no
        declaration to check anything against.
    """
    text = _read(root / PAGE)
    if CARD_START not in text or CARD_END not in text:
        raise SystemExit(f"spine-check: {PAGE} has no spine-card markers")
    card = text.split(CARD_START, 1)[1].split(CARD_END, 1)[0]
    lines = card.strip("\n").splitlines()
    principles: list[str] = []
    inside = False
    for line in lines:
        if line.startswith(PHASES_LEAD):
            break
        inside = inside or line.startswith(PRINCIPLES_LEAD)
        if inside:
            principles.append(line)
    phases = []
    for line in lines:
        m = CARD_ROW_RE.match(line)
        if m:
            proven = m[3].split("|")[-1].strip()
            phases.append(Phase(int(m[1]), m[2].strip(), proven))
    if not phases:
        raise SystemExit(f"spine-check: {PAGE}: the card has no phase rows")
    return "\n".join(principles).strip("\n").splitlines(), phases


def _copy_parts(text: str) -> tuple[str, str, str] | None:
    """``(before, copy, after)`` around the copy's markers, or None."""
    if COPY_START not in text or COPY_END not in text:
        return None
    before, rest = text.split(COPY_START, 1)
    copy, after = rest.split(COPY_END, 1)
    return before, copy, after


def copy_errors(
    root: Path, principles: list[str], *, markers_optional: bool = False
) -> list[str]:
    """Is ``CLAUDE.md``'s copy of the principles the page's text?

    ``CLAUDE.md`` at the root carries the principles between
    ``<!-- spine-principles:start -->`` and ``<!-- spine-principles:end
    -->`` so every session reads them. The lifecycle page is the source.
    The two are compared with leading and trailing blank lines stripped;
    a difference fails, and so does a ``CLAUDE.md`` with no markers,
    unless ``markers_optional``. A tree with no ``CLAUDE.md`` has no copy
    to hold.
    """
    path = root / COPY
    if not path.is_file():
        return []
    parts = _copy_parts(_read(path))
    if parts is None:
        if markers_optional:
            return []
        return [
            f"{COPY}: no {COPY_START} ... {COPY_END} markers; add them and "
            "run `make format`"
        ]
    if parts[1].strip("\n") != "\n".join(principles).strip("\n"):
        return [
            f"{COPY}: its copy of the principles differs from {PAGE}; "
            "run `make format` (the page is the source)"
        ]
    return []


def fix_copy(root: Path, principles: list[str]) -> bool:
    """Rewrite ``CLAUDE.md``'s copy from the page; True if it changed.

    Only the text between the markers is replaced. A file with no markers
    is left alone: where the copy goes is an author's decision, and
    ``copy_errors`` is what reports it.
    """
    path = root / COPY
    parts = _copy_parts(_read(path))
    if parts is None:
        return False
    body = "\n".join(principles).strip("\n")
    text = f"{parts[0]}{COPY_START}\n\n{body}\n\n{COPY_END}{parts[2]}"
    if text == _read(path):
        return False
    path.write_text(text, encoding="utf-8")
    return True


def _norm(name: str) -> str:
    return name.replace("_", "").lower()


def _private_bound(
    root: Path,
    manifest: dict[str, object],
    objects: Iterable[str],
    package: dict[str, str],
) -> dict[str, str]:
    """``{dotted: bare}`` for the bound classes no ``__all__`` lists.

    ``__all__`` is a package's public list, and a name that starts with an
    underscore is never in it (just-makeit gh-2607). An object whose
    ``class_name`` is such a name (``_SynthEngine``) is bound all the same
    when its package's ``__init__.py`` imports it by name, which is the
    line jm writes for it. The import is read from the source, so a
    private class nothing imports is still missing.
    """
    found: dict[str, str] = {}
    for obj in objects:
        table = manifest.get(obj)
        name = table.get("class_name") if isinstance(table, dict) else None
        pkg = package.get(obj, "")
        if not (isinstance(name, str) and name.startswith("_") and pkg):
            continue
        init = root / "src" / PKG / pkg / "__init__.py"
        if not init.is_file():
            continue
        imported = {
            alias.asname or alias.name
            for node in ast.walk(ast.parse(init.read_text(encoding="utf-8")))
            if isinstance(node, ast.ImportFrom)
            for alias in node.names
        }
        if name in imported:
            found[f"{PKG}.{pkg}.{name}"] = name
    return found


def _classes(
    manifest: dict[str, object], obj: str, pkg: str, exported: dict[str, str]
) -> dict[str, str]:
    """``{dotted: bare}`` for the exported classes this object renders as.

    Its ``class_name`` and each view's, as the manifest declares them, or,
    when it declares none, the class of its package whose name is the
    object's with the underscores dropped (``acc_f32`` is ``AccF32``).
    Only classes its own package exports count, so a neighbour's class of
    the same name is not this object's. A class whose name starts with an
    underscore (``_SynthEngine``) is imported by its package and not in
    ``__all__`` (:func:`_private_bound`): it is bound, and owes no user
    story of its own.
    """
    table = manifest.get(obj)
    declared: set[str] = set()
    if isinstance(table, dict):
        if isinstance(table.get("class_name"), str):
            declared.add(table["class_name"])
        for view in table.get("views") or []:
            if isinstance(view, dict) and view.get("class_name"):
                declared.add(str(view["class_name"]))
    return {
        dotted: bare
        for dotted, bare in exported.items()
        if dotted == f"{PKG}.{pkg}.{bare}"
        and (bare in declared or (not declared and _norm(bare) == _norm(obj)))
    }


def _example_objects(text: str, names: set[str]) -> set[str]:
    """The objects one C example shows.

    Those whose header it includes. An example that includes the umbrella
    header names no object there, so it shows the ones it calls: the owner,
    by longest name, of each ``dp_<obj>_...(`` in its code. A comment, a
    string or an ``#if 0`` block that names one calls nothing.
    """
    shown = set(INCLUDE_RE.findall(text))
    if UMBRELLA_RE.search(text):
        prefix = f"{C_PREFIX}_" if C_PREFIX else ""
        for call in re.findall(rf"\b({prefix}\w+)\s*\(", live_code(text)):
            # dp_tlm_create: `dp_tlm` is an object whose name has the prefix.
            who = owner(call, names) or owner(call[len(prefix) :], names)
            if who:
                shown.add(who)
    return shown


def _by_owner(
    paths: Iterable[tuple[str, str]],
    names: set[str],
    wraps: dict[str, str] | None = None,
) -> dict[str, list[str]]:
    """``{owner: [rel, ...]}`` for ``(stem, rel)`` pairs, by longest name.

    With ``wraps`` (:func:`wrappers`), a file named for a wrapped core is
    its object's, listed after the files named for the object itself.
    """
    wraps = wraps or {}
    out: dict[str, list[str]] = {}
    cores: list[tuple[str, str]] = []
    for stem, rel in paths:
        who = owner(stem, names | set(wraps))
        if who in wraps:
            cores.append((wraps[who], rel))
        elif who:
            out.setdefault(who, []).append(rel)
    for obj, rel in cores:
        out.setdefault(obj, []).append(rel)
    return out


def wrappers(root: Path, objects: list[str]) -> dict[str, str]:
    """``{core: object}`` for each core that is no object but is wrapped.

    An object wraps a core when its state type IS the core's, by a typedef
    in its public header: ``typedef dp_resamp_state_t dp_Resampler_state_t;``.
    ``depends_on`` cannot say this: ``doppler_channel`` lists ``resamp``
    and nothing else, and holds one inside a struct of its own.
    """
    out: dict[str, str] = {}
    prefix = f"{C_PREFIX}_" if C_PREFIX else ""
    for obj in objects:
        m = re.search(
            rf"^\s*typedef\s+(\w+)_state_t\s+{prefix}{obj}_state_t\s*;",
            _read(root / HEADER_ROOT / obj / f"{obj}_core.h"),
            re.M,
        )
        core = m[1].removeprefix(prefix) if m else ""
        if core and core not in objects:
            out[core] = obj
    return out


def touched(
    paths: Iterable[str],
    objects: list[str],
    names: set[str],
    wraps: dict[str, str],
) -> set:
    """The objects a set of changed paths belongs to.

    A path under ``native/`` or ``src/`` belongs to the object one of its
    directories is named for (``native/inc/doppler/<obj>/``,
    ``native/src/<obj>/``, ``native/tests/<obj>/``,
    ``native/benchmarks/<obj>/``, ``src/doppler/<mod>/tests/validation/
    <obj>/``), else to the object its filename is attributed to by
    ``owner()`` once a ``test_``, ``bench_`` or ``<mod>_ext_`` prefix is
    taken off (``native/validation/<obj>_*.c``, ``<mod>_ext_<obj>.c``,
    ``bench_<obj>.py``). ``objects/<obj>.toml`` belongs to its object.
    A path that is no object's but is a wrapped core's belongs to the
    object that wraps it (:func:`wrappers`): any file under ``native/``, and
    the core's own report directory under ``src/``.
    A module's own files (``modules/<mod>.toml``, ``__init__.py``) name no
    one object and touch none.
    """
    objs = set(objects)
    out: set[str] = set()
    for rel in paths:
        parts = rel.split("/")
        stem = parts[-1].rsplit(".", 1)[0]
        if parts[0] == "objects" and len(parts) == 2:
            out |= {stem} & objs
            continue
        if parts[0] not in ("native", "src"):
            continue
        dirs = [p for p in parts[:-1] if p in objs]
        if dirs:
            out.add(dirs[-1])
            continue
        stem = re.sub(r"^(?:test_|bench_|.*?_ext_)", "", stem)
        who = owner(stem, names)
        if who in objs:
            out.add(who)
        elif "_ext" not in parts[-1]:
            dirs = [p for p in parts[:-1] if p in wraps]
            named = owner(stem, set(wraps)) if parts[0] == "native" else ""
            core = named or (dirs[-1] if dirs else "")
            out |= {wraps[core]} if core else set()
    return out


def code_and_words(text: str) -> tuple[list[str], list[str]]:
    """A C file as its code and the words of its comments, for comparison.

    ``#include`` lines, comment marks and white space are in neither, so a
    reformat and a comment reflowed with the same words compare equal. The
    two are kept apart, so commenting a line out changes both.

    >>> a = code_and_words("/** Holds\\n *  the seed. */\\nint f (void);")
    >>> a
    (['int', 'f', '(', 'void', ')', ';'], ['Holds', 'the', 'seed.'])
    >>> a == code_and_words("/** Holds the seed. */\\nint f(void);")
    True
    >>> code_and_words("// int f (void);")
    ([], ['int', 'f', '(void);'])
    """
    code = strip_comments(text)
    # The stripper blanks in place, so the two are one length (and
    # zip(strict=True) is 3.10+, over the 3.9 floor): what differs is
    # comment.
    words = "".join(
        a if a != b or a == "\n" else " " for a, b in zip(text, code)
    )
    return (
        TOKEN_RE.findall(INCLUDE_LINE_RE.sub("", code)),
        COMMENT_MARK_RE.sub("", words).split(),
    )


def _declared(root: Path, rev: str) -> set[str]:
    """Every name a manifest file declares at ``rev``.

    Read from git and not through just-makeit, which reads a checked-out
    tree. ``[project]`` is among them and is no object, which is harmless:
    it is there at both ends.
    """
    found = subprocess.run(
        ["git", "grep", "-hE", DECLARES_RE, rev, "--", *MANIFESTS],
        cwd=root,
        capture_output=True,
        text=True,
        check=False,
    ).stdout
    return {ln[1 : ln.index("]")] for ln in found.splitlines()}


def arrivals(root: Path, rev: str, objects: Iterable[str]) -> set[str]:
    """The ``objects`` that are new since ``rev``, renamed ones left out.

    A rename needs both halves: an object that is gone, and git pairing its
    manifest or its public header with the new one's. The first half is what
    makes a copied manifest new, however alike the two are.
    """
    was = _declared(root, rev)
    new = set(objects) - was
    gone = was - _declared(root, "HEAD")
    if not (new and gone):
        return new
    pairs = subprocess.run(
        [
            "git",
            "diff",
            "-M",
            "--diff-filter=R",
            "--name-status",
            f"{rev}..HEAD",
            "--",
            "objects",
            HEADER_ROOT,
        ],
        cwd=root,
        capture_output=True,
        text=True,
        check=False,
    ).stdout

    def named(rel: str) -> str:
        path = Path(rel)
        return path.stem if path.suffix == ".toml" else path.parent.name

    for line in pairs.splitlines():
        _score, old, now = line.split("\t")
        if named(old) in gone:
            new.discard(named(now))
    return new


def _comments(text: str, code: str) -> list[tuple[int, int]]:
    """The span of each comment; ``code`` is ``text`` with them blanked."""
    spans = []
    at = 0
    while (at := text.find("/", at)) >= 0:
        m = COMMENT_RE.match(text, at) if code[at] != "/" else None
        if m:
            spans.append(m.span())
        at = m.end() if m else at + 1
    return spans


def _structs(text: str, code: str) -> list[tuple[int, int, bool]]:
    """Each struct or union body, and whether all of it is internal.

    The third value is True when the comment above the struct says all its
    fields are internal (``ALL_INTERNAL_RE``).
    """
    bodies = []
    stack: list[tuple[int, bool, bool]] = []
    for m in re.finditer(r"[{}]", code):
        if m[0] == "}":
            if stack:
                start, fields, internal = stack.pop()
                if fields:
                    bodies.append((start, m.start(), internal))
            continue
        since = max(code.rfind(c, 0, m.start()) for c in ";{}") + 1
        lead = " ".join(
            COMMENT_MARK_RE.sub("", text[since : m.start()]).split()
        )
        fields = bool(STRUCT_RE.search(code[since : m.start()]))
        stack.append(
            (m.end(), fields, bool(fields and ALL_INTERNAL_RE.search(lead)))
        )
    return bodies


def claims(text: str) -> tuple[list[str], list[str]]:
    """A public header without what structure alone can tell is no claim.

    The code and the words of :func:`code_and_words`, less the examples,
    cross-references and internal comments the module docstring lists. Two
    versions that compare equal here promise the same thing; two that
    differ may still, and only a reader can say.

    >>> a = "/** Holds. @code f (); @endcode (#12) */\\nint f (void);"
    >>> claims(a)
    (['int', 'f', '(', 'void', ')', ';'], ['Holds'])
    >>> claims("struct s { /** Internal: a cache. */ int n; };")[1]
    []
    >>> claims("/** Internal: call it once. */ int f (void);")[1]
    ['Internal:', 'call', 'it', 'once']
    """
    # In a macro each line ends in a backslash. It is layout: left in, a
    # blank line is not blank and `static` is not the next word.
    text = CONTINUED_RE.sub(" ", text)
    code = strip_comments(text)
    structs = _structs(text, code)
    out = []
    at = 0
    for start, end in _comments(text, code):
        said = text[start:end]
        within = [internal for a, b, internal in structs if a <= start < b]
        internal = any(within)
        if SAYS_INTERNAL_RE.match(said):
            after = code[end:].split(None, 1)[:1]
            internal = internal or bool(within) or after == ["static"]
        out += [text[at:start], " "]
        if not internal:
            body = NO_CLAIM_RE.sub(" ", said[2:].removesuffix("*/"))
            out += [f"/*{body}*/"]
        at = end
    tokens, words = code_and_words("".join([*out, text[at:]]))
    # A bullet, and the brackets and full stop an issue link stood in, say
    # nothing. A sign or a square bracket does (-3 dB, [0, 1]) and is kept.
    bare = (w.lstrip("(").rstrip(".,;)") for w in words)
    return tokens, [w for w in bare if w.strip("-*")]


def _at(root: Path, rev: str, rel: str) -> str:
    """A file as ``rev`` has it, or empty."""
    return subprocess.run(
        ["git", "show", f"{rev}:{rel}"],
        cwd=root,
        capture_output=True,
        text=True,
        check=False,
    ).stdout


def changed_c(
    root: Path, rev: str, paths: Iterable[str]
) -> tuple[set[str], set[str], set[str]]:
    """The C files that say something else than at ``rev``.

    Three sets: the public headers whose code or words differ, the sources
    and headers whose code does, and the public headers that may claim
    something new (:func:`claims`). A binding (``<mod>_ext_<obj>.c``) is in
    none: it wraps the object and computes nothing.
    """
    contract: set[str] = set()
    code: set[str] = set()
    claimed: set[str] = set()
    for rel in paths:
        header = rel.startswith(f"{HEADER_ROOT}/") and rel.endswith(".h")
        source = rel.startswith("native/src/") and rel.endswith((".c", ".h"))
        if not (header or source) or "_ext" in rel.rsplit("/", 1)[-1]:
            continue
        old = _at(root, rev, rel)
        new = _read(root / rel)
        was, now = code_and_words(old), code_and_words(new)
        if was[0] != now[0]:
            code.add(rel)
        if header and not rel.endswith(INTERNAL) and was != now:
            contract.add(rel)
            if claims(old) != claims(new):
                claimed.add(rel)
    return contract, code, claimed


def _run(cmd: list[str], root: Path, **env: str) -> tuple[int, str]:
    """Run a gate at ``root``; its exit code and last line of output.

    The ``make`` variables of an outer run are dropped, so a gate started
    from ``make lint`` reads its own arguments and not the outer command
    line's flags.
    """
    keep = {
        k: v
        for k, v in os.environ.items()
        if k not in ("MAKEFLAGS", "MFLAGS", "MAKELEVEL")
    }
    try:
        done = subprocess.run(
            cmd,
            cwd=root,
            env={**keep, **env},
            capture_output=True,
            text=True,
            check=False,
        )
    except OSError as e:
        return 127, str(e)
    lines = [s for s in (done.stdout + done.stderr).splitlines() if s.strip()]
    return done.returncode, "\n".join(lines)


def land_gates(root: Path, base: str) -> tuple[dict[str, Item], bool]:
    """Ask the two Land gates about this branch; is the branch its own?

    ``scripts/issue-link-check.sh`` and ``make changelog-check`` are run at
    ``root`` against ``base`` and their verdicts read: exit 0 is present,
    and the gate's own closing line is the evidence. The second value is
    False when ``issue-link-check`` reports a base commit under a new
    hash, in which case the branch's declarations are not its own.
    """
    out: dict[str, Item] = {}
    rc, text = _run(["sh", str(ISSUE_LINK)], root, ISSUE_BASE=base)
    own = "is a base commit" not in text
    said = gate_lines(text, "issue-link-check")
    line = said[0] if said else "issue-link-check.sh: no verdict line"
    out["issue-link"] = Item(
        "issue-link", PRESENT if rc == 0 else MISSING, line.strip()
    )
    if (root / "Makefile").is_file():
        asks = ["changelog-check", f"CHANGELOG_BASE={base}"]
        rc, text = _run(
            ["make", "-s", "--no-print-directory", *asks],
            root,
        )
        said = gate_lines(text, "changelog-check")
        line = said[-1] if said else "make changelog-check: no verdict line"
        out["changelog"] = Item(
            "changelog", PRESENT if rc == 0 else MISSING, line.strip()
        )
    else:
        out["changelog"] = Item(
            "changelog", NA, "no Makefile at the root to ask"
        )
    return out, own


def survey(
    root: Path,
    gallery: set[str],
    land: dict[str, Item],
    changed: set[str],
    contract: set[str],
    code: set[str],
    claimed: set[str],
) -> Tree:
    """Read the tree once: the manifest, and every file a checker asks of.

    ``changed`` is every path the branch changed; ``contract``, ``code``
    and ``claimed`` are the C files among them that :func:`changed_c`
    returns.

    Raises
    ------
    SystemExit
        The manifest is unreadable or names no component: every table
        would be empty and the run would pass by checking nothing.
    """
    from just_makeit import components, load_manifest

    try:
        manifest = load_manifest(root)
    except (OSError, ValueError) as e:
        raise SystemExit(f"spine-check: the manifest: {e}") from e
    objects = sorted(components(manifest))
    if not objects:
        raise SystemExit("spine-check: the manifest names no components")
    inc = root / HEADER_ROOT
    names = set(objects) | (
        {p.name for p in inc.iterdir() if p.is_dir()}
        if inc.is_dir()
        else set()
    )
    mods = manifest.get("module") or {}
    module = {
        o: m
        for m, v in mods.items()
        if isinstance(v, dict)
        for o in v.get("objects", [])
    }
    # A module renders into the package its `package` key names, else
    # into one of its own name (`wfm_reader` is part of `doppler.wfm`).
    package = {o: str(mods[m].get("package") or m) for o, m in module.items()}
    exported = {
        f"{mod}.{sym}": sym
        for mod, syms in kinds(str(root / "src" / PKG)).items()
        for sym, kind in syms.items()
        if kind == "class"
    }
    exported.update(_private_bound(root, manifest, objects, package))
    classes = {
        o: _classes(manifest, o, package.get(o, ""), exported) for o in objects
    }

    user_gaps, _errors = user_docs_gaps(root, gallery)
    user_held = {
        (k, r)
        for k, r, _ in parse_entries(_read(root / USER_DOCS_EXEMPT))
        if r
    }

    def rel(p: Path) -> str:
        return p.relative_to(root).as_posix()

    design = {
        rel(p): _mentioned_tokens(str(p))
        | {"file:" + p.stem.replace("-", "_")}
        for p in sorted((root / "docs" / "design").glob("*.md"))
    }
    guide = {
        rel(p): _mentioned_tokens(str(p))
        for p in sorted((root / "docs" / "guide").rglob("*.md"))
        if "archive" not in p.parts
    }
    c_examples = {
        rel(p): _example_objects(_read(p), names)
        for p in sorted((root / "native" / "examples").glob("*.c"))
    }
    c_tests = _by_owner(
        (
            (p.name[len("test_") : -len(".c")], rel(p))
            for p in sorted((root / "native" / "tests").rglob("test_*.c"))
        ),
        names,
    )
    c_benches = _by_owner(
        (
            (p.name[len("bench_") : -len(".c")], rel(p))
            for p in sorted(
                (root / "native" / "benchmarks").rglob("bench_*.c")
            )
        ),
        names,
    )
    wraps = wrappers(root, objects)
    src = root / "src" / PKG
    py_benches: dict[str, dict[str, set[str]]] = {}
    for p in sorted(src.glob("*/benchmarks/bench_*.py")):
        py_benches.setdefault(p.parents[1].name, {})[rel(p)] = names_used(p)
    sweeps = _by_owner(
        [
            (p.stem, rel(p))
            for p in sorted((root / "native" / "validation").glob("*.c"))
        ]
        + [
            (p.name, rel(p) + "/")
            for p in sorted(src.glob("*/tests/characterization/*"))
            if p.is_dir() and not p.name.startswith("_")
        ],
        names,
        wraps,
    )
    reports = {
        p.parent.name: rel(p) for g in GLOBS for p in sorted(src.glob(g))
    }
    for core, obj in wraps.items():
        if core in reports:
            reports.setdefault(obj, reports[core])
    log = _read(root / VALIDATION_LOG)
    if START_MARKER in log and END_MARKER in log:
        log = log.split(START_MARKER, 1)[1].split(END_MARKER, 1)[0]
    else:
        log = ""
    return Tree(
        root=root,
        manifest=manifest,
        objects=objects,
        names=names,
        module=module,
        package=package,
        classes=classes,
        user_gaps=user_gaps,
        user_held=user_held,
        examples=example_names(root),
        design=design,
        c_examples=c_examples,
        c_tests=c_tests,
        c_benches=c_benches,
        py_benches=py_benches,
        sweeps=sweeps,
        reports=reports,
        log=log,
        stateless=_load_list(root / STATELESS),
        state_ignore=_load_list(root / STATE_IGNORE),
        land=land,
        guide=guide,
        wraps=wraps,
        changed=changed,
        was={},
        touched=touched(changed, objects, names, wraps),
        contract=touched(contract, objects, names, wraps),
        code=touched(code, objects, names, wraps),
        claimed=touched(claimed, objects, names, wraps),
        unmapped=sorted(
            p
            for p in changed
            if p.startswith(("native/src/", f"{HEADER_ROOT}/"))
            and p.endswith((".c", ".h"))
            and not touched([p], objects, names, wraps)
        ),
    )


def _file(t: Tree, name: str, rel: str) -> Item:
    """Present when ``rel`` is a file under the root."""
    if (t.root / rel).is_file():
        return Item(name, PRESENT, f"`{rel}`")
    return Item(name, MISSING, f"no `{rel}`")


def _first(name: str, found: list[str], what: str) -> Item:
    """Present when anything was found; the first is the evidence."""
    if not found:
        return Item(name, MISSING, f"no {what}")
    more = f" (+{len(found) - 1})" if len(found) > 1 else ""
    return Item(name, PRESENT, f"`{found[0]}`{more}")


def design_pages(t: Tree, obj: str) -> list[str]:
    """The ``docs/design/`` pages that name the object.

    Named means: the page is called after it (``docs/design/<obj>*.md``,
    by ``owner()``), or a backtick span or link text on it holds one of
    its classes, its header (``<obj>_core``) or one of its C symbols
    (``dp_<obj>_...``). The bare object name is not enough: ``delay``,
    ``frame`` and ``lo`` are words a page uses for other things.
    """
    bare = set(t.classes[obj].values())
    prefix = f"{C_PREFIX}_{obj}_" if C_PREFIX else f"{obj}_"
    pages = []
    for page, tokens in t.design.items():
        stems = {s[5:] for s in tokens if s.startswith("file:")}
        if (
            any(owner(s, t.names) == obj for s in stems)
            or bare & tokens
            or f"{obj}_core" in tokens
            or any(tok.startswith(prefix) for tok in tokens)
        ):
            pages.append(page)
    return pages


def check_why(t: Tree, obj: str) -> list[Item]:
    """A ``docs/design/`` page names the object (:func:`design_pages`)."""
    pages = design_pages(t, obj)
    return [_first("design-page", pages, "docs/design/ page names it")]


def check_declare(t: Tree, obj: str) -> list[Item]:
    """Its manifest fragment exists and a module lists it."""
    mod = t.module.get(obj)
    return [
        _file(t, "manifest", f"objects/{obj}.toml"),
        Item("module", PRESENT, f"`modules/{mod}.toml`")
        if mod
        else Item("module", MISSING, "no module lists it"),
    ]


def check_implement(t: Tree, obj: str) -> list[Item]:
    """The public header and the implementation exist.

    An object the manifest declares ``header_only`` has no ``_core.c`` to
    find: its header is the implementation.
    """
    table = t.manifest.get(obj)
    header_only = (
        isinstance(table, dict) and table.get("header_only") == "true"
    )
    return [
        _file(t, "header", f"{HEADER_ROOT}/{obj}/{obj}_core.h"),
        Item("source", NA, "`header_only` in its manifest: no `_core.c`")
        if header_only
        else _file(t, "source", f"native/src/{obj}/{obj}_core.c"),
    ]


def check_pin(t: Tree, obj: str) -> list[Item]:
    """A C test file is attributed to it."""
    return [_first("c-test", t.c_tests.get(obj, []), "C test file")]


def check_bind(t: Tree, obj: str) -> list[Item]:
    """Its class is exported and its binding fragment is rendered."""
    mod = t.module.get(obj, "")
    return [
        _first(
            "class",
            sorted(t.classes[obj]),
            f"class of it in {PKG}.{t.package.get(obj, mod)}.__all__",
        ),
        _file(t, "fragment", f"native/src/{mod}/{mod}_ext_{obj}.c"),
    ]


def check_instrument(t: Tree, obj: str) -> list[Item]:
    """It has declared its state stance, as ``check_serializable.py`` asks.

    Telemetry probes are not derived: no repository-wide rule says which
    object owes one (doppler#2478), so that half stays with review.
    """
    if _is_serializable(_read(t.root / "objects" / f"{obj}.toml")):
        return [Item("state", PRESENT, f"`objects/{obj}.toml`: serializable")]
    if obj in t.stateless:
        return [Item("state", PRESENT, f"stateless, by `{STATELESS}`")]
    held = STATE_IGNORE if obj in t.state_ignore else ""
    return [Item("state", MISSING, "no state stance declared", held)]


def check_explore(t: Tree, obj: str) -> list[Item]:
    """A C validator or a characterization subject is named for it."""
    return [
        _first(
            "sweep",
            t.sweeps.get(obj, []),
            f"`native/validation/{obj}_*.c` or characterization subject",
        )
    ]


def names_object(t: Tree, report: str, obj: str) -> bool:
    """Whether a report's text names the object, in backticks.

    See :func:`is_named`.
    """
    return is_named(t, mentioned_in(report), obj)


def is_named(t: Tree, tokens: set[str], obj: str) -> bool:
    """Whether one of the words is the object's.

    Its class, its header (``<obj>_core``) or a C symbol of its own.
    """
    symbols = {
        owner(tok[len(C_PREFIX) + 1 :], t.names)
        for tok in tokens
        if C_PREFIX and tok.startswith(f"{C_PREFIX}_")
    }
    classes = set(t.classes[obj].values())
    return bool(classes & tokens or f"{obj}_core" in tokens or obj in symbols)


def limits_of(report: str) -> list[str]:
    """The claims that hold in section 4 of a report's text."""
    section = LIMITS_RE.search(report)
    return LIMIT_RE.findall(section[1] if section else "")


def certified_in(t: Tree, obj: str, reason: str) -> str:
    """What a "certified in" reason lacks, or empty when it holds.

    The report has to be one this branch changes, name the object
    (:func:`names_object`) and have a limit of that name in section 4. The
    limit has to name the object itself, or it is about another one, and be
    new on the branch: with it on the base already, the change to the report
    is about something else.
    """
    m = CERTIFIED_RE.match(reason)
    if not m:
        return f"the form is `{CERTIFIED_IN} <report>, <the limit's name>`"
    rel = t.reports.get(m["report"], "")
    if not rel:
        return f"there is no report `{m['report']}`"
    if rel not in t.changed:
        return f"the branch does not change `{rel}`"
    now, was = _read(t.root / rel), t.was.get(rel, "")
    if not names_object(t, now, obj):
        return f"`{rel}` does not name {obj}, by class or header, in backticks"
    if m["limit"] not in limits_of(now):
        return f"section 4 of `{rel}` has no limit '{m['limit']}'"
    if not is_named(t, set(re.findall(r"\w+", m["limit"])), obj):
        return (
            f"the limit '{m['limit']}' does not name {obj}, by class or "
            "header, so it is about something else"
        )
    if m["limit"] in limits_of(was):
        return (
            f"`{rel}` had that limit before this branch, so it does not "
            "measure what is new"
        )
    return ""


def shared_report(t: Tree, obj: str) -> str:
    """The report of a shared name that this branch says covers ``obj``.

    A stand-in until a report declares its objects (doppler#3989): one whose
    directory is no object's, that the branch adds or changes, and that
    names the object (:func:`names_object`). Empty when there is none.
    """
    for name, rel in sorted(t.reports.items()):
        if name in t.objects or name in t.wraps:
            continue
        if rel in t.changed and names_object(t, _read(t.root / rel), obj):
            return rel
    return ""


def check_certify(t: Tree, obj: str) -> list[Item]:
    """It has a validation report, and the validation log links it."""
    report = t.reports.get(obj)
    if not report:
        return [
            Item("report", MISSING, f"no `tests/validation/{obj}/results.md`"),
            Item("log-row", NA, "no report to list"),
        ]
    row = f"({BLOB}/{report})" in t.log
    return [
        Item("report", PRESENT, f"`{report}`"),
        Item("log-row", PRESENT, f"`{VALIDATION_LOG}`")
        if row
        else Item("log-row", MISSING, f"no row in `{VALIDATION_LOG}`"),
    ]


def check_user_story(t: Tree, obj: str) -> list[Item]:
    """Guide, examples in both languages, gallery, benchmarks in both.

    The guide mention, the Python example and the gallery decision are
    ``check_user_docs.py``'s verdicts, per class, and a gap it already
    lists is held there. An object with no public class has none of the
    three to owe, and one with no example has no gallery decision.
    """
    classes = {
        k: v for k, v in t.classes[obj].items() if not v.startswith("_")
    }
    bare = set(classes.values())
    mod = t.package.get(obj, "")
    items: list[Item] = []
    for rule, name in (("guide", "guide"), ("example", "py-example")):
        if not classes:
            items.append(Item(name, NA, "no public class to owe one"))
            continue
        lacking = sorted(k for k in classes if (k, rule) in t.user_gaps)
        if not lacking:
            items.append(Item(name, PRESENT, "`make user-docs-check`"))
            continue
        held = all((k, rule) in t.user_held for k in lacking)
        items.append(
            Item(
                name,
                MISSING,
                f"no {rule} for {', '.join(f'`{k}`' for k in lacking)}",
                USER_DOCS_EXEMPT if held else "",
            )
        )
    scripts = sorted(s for s, used in t.examples.items() if used & bare)
    undecided = [s for s in scripts if (s, "gallery") in t.user_gaps]
    if not scripts:
        items.append(Item("gallery", NA, "no example to decide for"))
    elif undecided:
        held = all((s, "gallery") in t.user_held for s in undecided)
        items.append(
            Item(
                "gallery",
                MISSING,
                f"no decision for `{undecided[0]}`",
                USER_DOCS_EXEMPT if held else "",
            )
        )
    else:
        items.append(Item("gallery", PRESENT, f"`{scripts[0]}` is decided"))
    items.append(
        _first(
            "c-example",
            sorted(p for p, inc in t.c_examples.items() if obj in inc),
            f"`native/examples/*.c` includes `{PKG}/{obj}/` or, under the "
            f"umbrella header, calls it",
        )
    )
    items.append(_first("c-bench", t.c_benches.get(obj, []), "C benchmark"))
    if not classes:
        items.append(Item("py-bench", NA, "no public class to measure"))
    else:
        items.append(
            _first(
                "py-bench",
                sorted(
                    p
                    for p, used in t.py_benches.get(mod, {}).items()
                    if used & bare
                ),
                f"`src/{PKG}/{mod}/benchmarks/bench_*.py` uses its class",
            )
        )
    return items


def check_land(t: Tree, obj: str) -> list[Item]:
    """The branch that touches it has a changelog entry and an issue line.

    Land is a fact about a branch, read from the two gates that own it.
    An object the branch does not touch, or a tree with no commits ahead
    of the base, has no Land row to answer.
    """
    if not t.land:
        why = "no commits ahead of the base"
        return [Item("changelog", NA, why), Item("issue-link", NA, why)]
    if obj not in t.touched:
        why = "the branch does not touch it"
        return [Item("changelog", NA, why), Item("issue-link", NA, why)]
    return [t.land["changelog"], t.land["issue-link"]]


def left_alone(t: Tree, obj: str, slug: str) -> list[tuple[str, bool]]:
    """What this phase answers for and the branch did not change.

    Each entry is a sentence for the evidence cell and whether it fails
    the run or is only shown (``SHOWN``). Empty when the branch gave no
    cause to ask (``PAGES`` answer for the contract, ``EVIDENCE`` for the
    code, Certify for a claim too), and for a file the object does not
    have: that is a gap, and the phase's own checker reports it.
    """
    if slug not in CURRENT or obj not in _cause(t, slug):
        return []
    bare = set(t.classes[obj].values())
    # What is asked for: the files that exist, and whether one changed.
    asks: dict[str, tuple[list[str], bool]] = {}

    def ask(what: str, files: list[str]) -> None:
        asks[what] = files, bool(set(files) & t.changed)

    if slug == "why":
        ask("design page", design_pages(t, obj))
    elif slug == "explore":
        found = t.sweeps.get(obj, [])
        subjects = tuple(p for p in found if p.endswith("/"))
        asks["validator or characterization"] = (
            found,
            any(p.startswith(subjects) for p in t.changed)
            or any(
                p.startswith("native/validation/")
                and obj in touched([p], t.objects, t.names, t.wraps)
                for p in t.changed
            ),
        )
    elif slug == "certify":
        report = t.reports.get(obj, "")
        home = report.rpartition("/")[0] + "/"
        asks["report or its data"] = (
            [report] if report else [],
            any(
                p.startswith(home) and not p.endswith(NOT_DATA)
                for p in t.changed
            ),
        )
    else:
        ask("guide page", [p for p, tok in t.guide.items() if bare & tok])
        py = t.py_benches.get(t.package.get(obj, ""), {})
        ask(
            "benchmark",
            t.c_benches.get(obj, [])
            + [p for p, used in py.items() if used & bare],
        )
    cause = _why(t, obj, slug)
    return [
        (
            f"its {cause} changed and no {what} did (`{files[0]}`"
            + (f" +{len(files) - 1})" if len(files) > 1 else ")"),
            what not in SHOWN,
        )
        for what, (files, moved) in asks.items()
        if files and not moved
    ]


def _cause(t: Tree, slug: str) -> set[str]:
    """The objects whose change this phase answers for."""
    if slug in PAGES:
        return t.contract
    return t.code | t.claimed if slug == "certify" else t.code


def _why(t: Tree, obj: str, slug: str) -> str:
    """What changed, as a failure says it."""
    if slug in EVIDENCE and obj in t.code:
        return "code"
    return "public header"


#: One checker per phase, keyed by the card's name for it, lower case.
CHECKERS: dict[str, Callable[[Tree, str], list[Item]]] = {
    "why": check_why,
    "declare": check_declare,
    "implement": check_implement,
    "pin": check_pin,
    "bind": check_bind,
    "instrument": check_instrument,
    "explore": check_explore,
    "certify": check_certify,
    "user story": check_user_story,
    "land": check_land,
}

#: Phases of the card that no file can answer, and why. Empty: every phase
#: on the card has an artifact a checker finds.
REVIEW_ONLY: dict[str, str] = {}


def card_errors(phases: list[Phase]) -> list[str]:
    """The card and the checkers, compared in both directions."""
    errors = []
    listed = {p.name.lower() for p in phases}
    for p in phases:
        key = p.name.lower()
        if key not in CHECKERS and key not in REVIEW_ONLY:
            errors.append(
                f"{PAGE}: phase {p.number} '{p.name}' has no checker in "
                f"{SELF} and no reason in REVIEW_ONLY"
            )
        if key in CHECKERS and key in REVIEW_ONLY:
            errors.append(
                f"{SELF}: '{p.name}' is in CHECKERS and in REVIEW_ONLY"
            )
    for key in sorted((set(CHECKERS) | set(REVIEW_ONLY)) - listed):
        errors.append(
            f"{SELF}: a checker for '{key}', which the card in {PAGE} "
            "does not list"
        )
    return errors


def parse_skips(
    messages: str,
    phases: list[Phase],
    objects: list[str],
    keyword: str = "Spine-skip",
) -> tuple[list[Skip], list[str]]:
    """Every ``keyword:`` trailer in the messages, and every bad one.

    ``keyword`` is one of ``TRAILERS``. A line that starts with it (in any
    case, so ``spine-skip:`` is an error to fix rather than a line nothing
    reads) and does not match the form, or names a phase the card does not have
    or an object the manifest does not, is returned as an error with the line
    quoted.
    """
    by_name = {p.name.lower(): p for p in phases}
    by_name.update({p.slug: p for p in phases})
    by_name.update({str(p.number): p for p in phases})
    form, spelled = TRAILERS[keyword]
    attempt = re.compile(rf"^\s*{keyword}\b", re.I)
    skips: list[Skip] = []
    errors: list[str] = []
    for line in messages.splitlines():
        if not attempt.match(line):
            continue
        m = form.match(line.strip())
        if not m:
            errors.append(
                f"malformed trailer: '{line.strip()}' -- the form is "
                f"`{keyword}: {spelled}`"
            )
            continue
        phase = by_name.get(m["phase"].lower())
        if phase is None:
            errors.append(
                f"'{line.strip()}': '{m['phase']}' is no phase of the card"
            )
        elif m["object"] not in objects:
            errors.append(
                f"'{line.strip()}': '{m['object']}' is no object of the "
                "manifest"
            )
        else:
            issue = m.groupdict().get("issue", "")
            skips.append(Skip(phase.slug, m["object"], m["reason"], issue))
    return skips, errors


def parse_ratchet(text: str) -> tuple[dict[tuple[str, str, str], str], list]:
    """``{(object, phase, item): reason}`` and the lines that do not parse."""
    entries: dict[tuple[str, str, str], str] = {}
    bad: list[str] = []
    for line in text.splitlines():
        s = line.strip()
        if not s or s.startswith("#"):
            continue
        m = ENTRY_RE.match(s)
        if m:
            entries[(m[1], m[2], m[3])] = m[4]
        else:
            bad.append(s)
    return entries, bad


class Verdict(NamedTuple):
    """Every object's rows, and what fails the run."""

    rows: dict[str, list[tuple[Phase, str, str]]]
    errors: list[str]
    held: int


def _owed_at_once(line: str, it: Item, slug: str, fix: str) -> str:
    """The failure of a new object that lacks what it must land with."""
    obj = line.split()[0]
    *some, last = ARRIVES.values()
    text = (
        f"{line}: {it.evidence}, and {obj} is new on this branch: a new "
        f"object lands with its {', '.join(some)} and {last} -- "
        f"{fix.replace('<obj>', obj)}. No Spine-skip, {RATCHET} line or "
        f"{USER_DOCS_EXEMPT} line excuses it"
    )
    if slug == "certify":
        text += (
            ". If a report with a shared name covers it, name its class or "
            f"`{obj}_core` there, in backticks, on this branch, and declare "
            "the gap (doppler#3989)"
        )
    if slug == "user-story":
        text += "; only an object with no public Python class owes none"
    return text


def judge(
    t: Tree,
    phases: list[Phase],
    ratchet: dict[tuple[str, str, str], str],
    grown: set[tuple[str, str, str]],
    skips: list[Skip],
    sames: list[Skip],
    new: set[str],
) -> Verdict:
    """Decide every item of every object, and build each object's rows.

    A missing item is, in this order: held by its owning gate's list;
    recorded in the ratchet (and, when its line is new on this branch,
    declared by a trailer, which reads as skipped); declared by a trailer
    with no line yet (Land needs none, any other item is told the line to
    add); or new and undeclared, which fails. Ratchet lines that matched
    no gap are stale and fail.

    None of that holds a gap in ``ARRIVES`` for an object in ``new``: it
    fails, unless it is a report and :func:`shared_report` finds one.

    A held gap in ``CLAIMED`` does not excuse a new claim: it fails too,
    unless a ``Spine-same`` says there is none (Certify's answers the pages
    too). Where a claim is asked for, only a reason that starts with "no new
    claim" says so; a ``Spine-skip`` does not answer. A new claim that one
    report measures for several objects is answered by the line that names it
    (:func:`certified_in`), for Certify alone.

    A row is then asked for what describes the change and was left alone
    (:func:`left_alone`): *unchanged*, and a failure unless it is ``SHOWN``,
    a ``Spine-same`` says it is still true (Certify's answers Explore too),
    or a ``Spine-skip`` says which issue owns the edit.
    """
    errors: list[str] = []
    skipped = {(s.obj, s.phase): s for s in skips}
    # The lines that name a report are checked, and answer Certify alone.
    named = [
        s
        for s in sames
        if s.phase == "certify" and s.reason.lower().startswith(CERTIFIED_IN)
    ]
    elsewhere: dict[str, Skip] = {}
    for s in named:
        lacks = certified_in(t, s.obj, s.reason)
        if lacks:
            errors.append(f"Spine-same certify {s.obj}: {lacks}")
        else:
            elsewhere[s.obj] = s
    plain = [s for s in sames if s not in named]
    same = {(s.obj, s.phase): s for s in plain}
    for s in plain:
        if s.phase == "certify":
            same.setdefault((s.obj, "explore"), s)
    none_new = {
        (s.obj, s.phase): s for s in plain if NONE_NEW_RE.match(s.reason)
    }
    for s in sames:
        if s.phase not in CURRENT:
            errors.append(
                f"Spine-same {s.phase} {s.obj}: only {', '.join(CURRENT)} "
                "answer for a change; delete the trailer"
            )
        elif s.obj not in _cause(t, s.phase):
            cause = "public header" if s.phase in PAGES else "code"
            if s.phase == "certify":
                cause = "code or what its public header claims"
            errors.append(
                f"Spine-same {s.phase} {s.obj}: the branch does not change "
                f"its {cause}, so there is nothing to declare; delete the "
                "trailer"
            )
    rows: dict[str, list[tuple[Phase, str, str]]] = {}
    used: set[tuple[str, str, str]] = set()
    held_count = 0
    for obj in t.objects:
        rows[obj] = []
        for p in phases:
            key = p.name.lower()
            if key in REVIEW_ONLY:
                rows[obj].append((p, NA, f"review only: {REVIEW_ONLY[key]}"))
                continue
            if key not in CHECKERS:
                rows[obj].append((p, MISSING, "no checker"))
                continue
            items = CHECKERS[key](t, obj)
            states: list[str] = []
            cells: list[str] = []
            for it in items:
                k = (obj, p.slug, it.name)
                state, note = it.state, it.evidence
                skip = skipped.get((obj, p.slug))
                line = f"{obj} {p.slug}/{it.name}"
                fix = FIX[f"{p.slug}/{it.name}"]
                declare = (
                    f"declare it in a commit: `Spine-skip: {p.name} {obj}: "
                    "<reason> (#<issue>)`"
                )
                if skip:
                    said = f"skipped: {skip.reason} (#{skip.issue})"
                owed = (
                    it.state == MISSING
                    and obj in new
                    and (p.slug, it.name) in ARRIVES
                    and not (p.slug == "certify" and shared_report(t, obj))
                )
                if it.state != MISSING:
                    pass
                elif owed:
                    used.add(k)
                    errors.append(_owed_at_once(line, it, p.slug, fix))
                elif it.held:
                    held_count += 1
                    note += f" (held by `{it.held}`)"
                elif k in ratchet and k not in grown:
                    used.add(k)
                    held_count += 1
                    note += f" (held by `{RATCHET}`: {ratchet[k]})"
                elif k in ratchet and skip:
                    used.add(k)
                    held_count += 1
                    state, note = SKIPPED, said
                elif k in ratchet:
                    used.add(k)
                    errors.append(
                        f"{RATCHET}: '{line}' is new; the list only "
                        f"shrinks. Do the work ({fix}), or {declare}"
                    )
                elif skip and p.slug == "land":
                    state, note = SKIPPED, said
                elif skip:
                    state, note = SKIPPED, said
                    errors.append(
                        f"{line}: declared by Spine-skip and not recorded; "
                        f"add to {RATCHET}: `{line}: {skip.reason} "
                        f"(#{skip.issue})`"
                    )
                else:
                    errors.append(
                        f"{line}: {it.evidence} -- {fix}; or {declare}"
                    )
                excused = it.held or (k in ratchet and k not in grown)
                if (
                    it.state == MISSING
                    and excused
                    and not owed
                    and obj in t.claimed
                    and (p.slug, it.name) in CLAIMED
                ):
                    # One answer for every row this rule asks: is it new?
                    still = none_new.get((obj, p.slug)) or none_new.get(
                        (obj, "certify")
                    )
                    if still:
                        note += f"; still true: {still.reason}"
                    elif p.slug == "certify" and obj in elsewhere:
                        note += f"; the new claim: {elsewhere[obj].reason}"
                    else:
                        errors.append(
                            f"{line}: its public header changed, and a held "
                            "gap does not excuse a new claim -- write "
                            f"{CLAIMED[p.slug, it.name]}, or say there is "
                            f"none in a commit: `Spine-same: Certify {obj}: "
                            f"no new claim, <why>`; {NEW_CLAIM}"
                        )
                states.append(state)
                cells.append(note if len(items) == 1 else f"{it.name}: {note}")
            for what, refused in left_alone(t, obj, p.slug):
                said = same.get((obj, p.slug))
                if p.slug == "certify" and obj in t.claimed:
                    said = none_new.get((obj, p.slug))
                else:
                    said = said or skip
                if p.slug == "certify" and obj in elsewhere:
                    cells.append(elsewhere[obj].reason)
                elif said and said.issue:
                    states.append(SKIPPED)
                    cells.append(f"skipped: {said.reason} (#{said.issue})")
                elif said:
                    cells.append(f"still true: {said.reason}")
                else:
                    states.append(UNCHANGED)
                    cells.append(what)
                    if not refused:
                        continue
                    reason, todo = "<reason>", "update it"
                    say, tail = "it is still true", ""
                    if p.slug in EVIDENCE:
                        todo = TODO[p.slug]
                        reason = (
                            "<the committed command you ran, a make target "
                            "or a validator, and the commit it ran at>"
                        )
                    if p.slug == "certify" and obj in t.claimed:
                        todo, say = "certify what is new", "nothing is"
                        tail = f"; {NEW_CLAIM}"
                        reason = f"no new claim, {reason}"
                        if obj not in t.code:
                            reason = "no new claim, <why>"
                    errors.append(
                        f"{obj} {p.slug}: {what} -- {todo}, or say {say} "
                        f"in a commit: `Spine-same: {p.name} {obj}: "
                        f"{reason}`{tail}"
                    )
            order = (MISSING, UNCHANGED, SKIPPED, PRESENT)
            worst = next((s for s in order if s in states), NA)
            rows[obj].append((p, worst, "; ".join(cells)))
    for k in sorted(set(ratchet) - used):
        errors.append(
            f"{RATCHET}: '{k[0]} {k[1]}/{k[2]}' is stale (done, held "
            "elsewhere, or names nothing); delete the line"
        )
    return Verdict(rows, errors, held_count)


def render(
    principles: list[str], v: Verdict, show: list[str], t: Tree, note: str
) -> str:
    """The report: the principles, then one table per object in ``show``."""
    out = ["## Lifecycle spine", ""]
    out += [*principles, ""]
    out += [
        f"One table per object: a component of the jm manifest "
        f"({len(t.objects)} today). A header directory with no manifest "
        "and a handle module are not components and have no table. "
        f"{note}",
        "",
    ]
    for obj in show:
        mod = t.module.get(obj, "-")
        cls = ", ".join(f"`{c}`" for c in sorted(t.classes[obj].values()))
        out += [f"### `{obj}` ({PKG}.{mod}{': ' + cls if cls else ''})", ""]
        out += ["| # | phase | state | evidence | proven by |"]
        out += ["| --- | --- | --- | --- | --- |"]
        for p, state, cell in v.rows[obj]:
            loud = state in (MISSING, UNCHANGED, SKIPPED)
            mark = f"**{state}**" if loud else state
            cell = cell.replace("|", "\\|")
            out.append(
                f"| {p.number} | {p.name} | {mark} | {cell} | {p.proven_by} |"
            )
        out.append("")
    if t.unmapped:
        out += ["Changed C that belongs to no object, so no table asks:", ""]
        out += [*(f"- `{p}`" for p in t.unmapped), ""]
    return "\n".join(out)


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=(__doc__ or "").split("\n\n")[0])
    ap.add_argument("--root", type=Path, default=ROOT)
    ap.add_argument("--base", default="origin/main")
    ap.add_argument(
        "--all", action="store_true", help="a table for every object"
    )
    ap.add_argument(
        "--summary", type=Path, help="also append the report to this file"
    )
    ap.add_argument(
        "--fix",
        action="store_true",
        help=f"rewrite {COPY}'s copy of the principles from the page, "
        "and do nothing else",
    )
    ap.add_argument(
        "--copy-markers-optional",
        action="store_true",
        help=f"pass a {COPY} that has no spine-principles markers",
    )
    ap.add_argument("gallery", nargs="*", help="the GALLERY_SCRIPTS paths")
    a = ap.parse_args(argv)
    root = a.root.resolve()

    principles, phases = read_card(root)
    if a.fix:
        if fix_copy(root, principles):
            print(f"spine-check: rewrote the principles in {COPY}")
        return 0
    errors = card_errors(phases)
    errors += copy_errors(
        root, principles, markers_optional=a.copy_markers_optional
    )

    # The branch: what it changed, what its own commits declare, and what
    # the two Land gates say of it. None of it applies outside a
    # repository, which is a gate's test running on a bare tree.
    changed: set[str] = set()
    contract: set[str] = set()
    code: set[str] = set()
    claimed: set[str] = set()
    messages = ""
    land: dict[str, Item] = {}
    note = "No repository: the branch half is inert."
    git = in_git_repo(root)
    if git:
        try:
            rev = resolve_base(root, a.base)
        except BaseUnreadableError:
            errors.append(
                f"cannot resolve {a.base}; the branch and the ratchet are "
                "unchecked (CI needs fetch-depth: 0)"
            )
            git = False
    if git:
        diff = subprocess.run(
            ["git", "diff", "--name-only", f"{rev}..HEAD"],
            cwd=root,
            capture_output=True,
            text=True,
            check=False,
        )
        changed = set(diff.stdout.splitlines())
        if changed:
            contract, code, claimed = changed_c(root, rev, changed)
            land, own = land_gates(root, a.base)
            if own:
                messages = subprocess.run(
                    ["git", "log", "--format=%B", f"{rev}..HEAD"],
                    cwd=root,
                    capture_output=True,
                    text=True,
                    check=False,
                ).stdout
            else:
                errors.append(
                    "a commit of this branch is a base commit under a new "
                    "hash (make issue-link-check says which); no Spine "
                    "trailer of the branch is read until its commits "
                    "are its own"
                )
            note = f"The branch is measured against `{a.base}`."
        else:
            note = f"No commits ahead of `{a.base}`: the branch half is inert."

    gallery = {Path(g).name for g in a.gallery}
    t = survey(root, gallery, land, changed, contract, code, claimed)
    # Each report the branch changes, as the base has it.
    t = t._replace(
        was={
            rel: _at(root, rev, rel)
            for rel in t.reports.values()
            if rel in changed
        }
    )
    skips, bad_skips = parse_skips(messages, phases, t.objects)
    sames, bad_sames = parse_skips(messages, phases, t.objects, "Spine-same")
    errors += bad_skips + bad_sames

    ratchet, bad = parse_ratchet(_read(root / RATCHET))
    errors += [f"{RATCHET}: malformed line: {s}" for s in bad]
    grown: set[tuple[str, str, str]] = set()
    if git:
        try:
            grown = set(
                added_since_base(
                    root,
                    a.base,
                    RATCHET,
                    sorted(ratchet),
                    lambda text: parse_ratchet(text)[0],
                    since=SELF,
                )
            )
        except BaseUnreadableError:
            errors.append(
                f"cannot read {RATCHET} at {a.base}; the ratchet is unchecked"
            )

    new = arrivals(root, rev, t.objects) if changed else set()
    v = judge(t, phases, ratchet, grown, skips, sames, new)
    errors += v.errors

    show = t.objects if a.all else sorted(t.touched)
    report = render(principles, v, show, t, note)
    if not show:
        report += "\nThe branch touches no object.\n"
    print(report)
    if a.summary:
        with open(a.summary, "a", encoding="utf-8") as fh:
            fh.write(report + "\n")

    if errors:
        print("spine-check: FAILED", file=sys.stderr)
        for e in errors:
            print(f"  {e}", file=sys.stderr)
        return 1
    print(
        f"spine-check: OK -- {len(show)} object(s) shown of "
        f"{len(t.objects)}; {v.held} gap(s) held, {len(ratchet)} of them "
        f"in {RATCHET}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
