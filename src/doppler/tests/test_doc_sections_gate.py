"""The section-citation gate, exercised over a seeded tree.

`scripts/check_doc_sections.py` checks that a `docs/x.md §N` citation names a
section that is really there. It shipped without a test, and the shape of what
it missed is the argument for having one: it recognised exactly one spelling —
a repository-relative path with `§N` directly after it — and printed "OK, 135
citations resolve" while sixty more sat unexamined beside it. A gate that
reports a number over a set it silently chose is worse than one that never ran,
because the number is believed.

That hole is what let the `async-dsss-receiver.md` split go unnoticed: §12
moved to the companion measurements page, and the citations left pointing at
the old one were found by grep. Widening the gate to all three spellings then
found three more the same day, in `CHANGELOG.md`, aimed at two design pages
folded into `mpsk.md` a month earlier.

Which files are scanned was the same defect one level up: the scan named seven
directories, `native/benchmarks` was not among them, and a benchmark's citation
to a section that had moved was checked by nobody. It surfaced only by
sabotaging a real citation and watching the gate stay green — the one way an
inclusion list's gaps are ever found. The scan set is now git's.

So each spelling is seeded here and must be caught: path-first, a
continuation sharing the previous citation's document, and a markdown link
whose path follows the number and is relative to the citing file. The two
things that must NOT be
caught are seeded too — a page's own `§4.1 and §4.2` self-reference names no
document, and a title that matches is not a finding — because a gate that fires
on those is one someone turns off.
"""

from __future__ import annotations

import os
import subprocess
import sys
from typing import TYPE_CHECKING

import pytest

from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from pathlib import Path

REPO = repo_root(__file__)
SCRIPT = REPO / "scripts" / "check_doc_sections.py"

#: The cited page. Numbered headings, and one the citations get wrong.
TARGET = """\
# The widget

## 1. What it is

Prose.

## 3.2 The NDA discriminator + lock signal

Prose.

## 8. The shapes

Prose.
"""


def _run(root: Path) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        [sys.executable, str(SCRIPT), "--root", str(root)],
        capture_output=True,
        text=True,
        cwd=REPO,
    )


def _tree(tmp_path: Path, citing: str) -> Path:
    """A seeded tree: one cited page under `docs/design`, one citing file."""
    design = tmp_path / "docs" / "design"
    design.mkdir(parents=True)
    (design / "widget.md").write_text(TARGET, encoding="utf-8")
    (tmp_path / "CHANGELOG.md").write_text(citing, encoding="utf-8")
    return tmp_path


# --------------------------------------------------------------------------
# Each spelling resolves when it is right, and is caught when it is wrong.
# --------------------------------------------------------------------------

GOOD = (
    ("path-first", "See `docs/design/widget.md` §3.2 for the derivation.\n"),
    (
        "continuation-comma",
        "See docs/design/widget.md §1, §3.2 and §8 for the derivation.\n",
    ),
    (
        "continuation-slash",
        "See docs/design/widget.md §3.2/§8 for the derivation.\n",
    ),
    (
        "markdown-link-repo-relative",
        "See [design §3.2](docs/design/widget.md) for the derivation.\n",
    ),
    (
        "markdown-link-anchored",
        "See [design §8](docs/design/widget.md#the-shapes) for it.\n",
    ),
    (
        "titled",
        'See `docs/design/widget.md` §3.2, "The NDA discriminator '
        '+ lock signal".\n',
    ),
    (
        "section-word",
        "See docs/design/widget.md section 3.2 for the derivation.\n",
    ),
    (
        "wrapped-before-the-mark",
        "/* The derivation (docs/design/widget.md\n * §3.2) holds. */\n",
    ),
    (
        "wrapped-before-the-number",
        "/* The derivation (docs/design/widget.md section\n * 3.2). */\n",
    ),
)

BAD = (
    ("path-first", "See `docs/design/widget.md` §4.9 for the derivation.\n"),
    (
        "continuation-comma",
        "See docs/design/widget.md §3.2, §4.9 for the derivation.\n",
    ),
    (
        "continuation-and",
        "See docs/design/widget.md §3.2 and §4.9 for the derivation.\n",
    ),
    (
        "continuation-slash",
        "See docs/design/widget.md §3.2/§4.9 for the derivation.\n",
    ),
    (
        "markdown-link-repo-relative",
        "See [design §4.9](docs/design/widget.md) for the derivation.\n",
    ),
    (
        "markdown-link-two-in-one-label",
        "See [the widget's §3.2/§4.9](docs/design/widget.md) for it.\n",
    ),
    ("deleted-page", "See `docs/design/gone.md` §5 for the derivation.\n"),
    (
        "section-word",
        "See docs/design/widget.md section 4.9 for the derivation.\n",
    ),
    (
        "wrapped-before-the-mark",
        "/* The derivation (docs/design/widget.md\n * §4.9) holds. */\n",
    ),
    (
        "wrapped-before-the-number",
        "/* The derivation (docs/design/widget.md section\n * 4.9). */\n",
    ),
    (
        "wrapped-hash",
        "# The derivation (docs/design/widget.md\n# §4.9) holds.\n",
    ),
    (
        "wrapped-slashes",
        "// The derivation (docs/design/widget.md\n// §4.9) holds.\n",
    ),
    (
        "capitalised-section",
        "See docs/design/widget.md Section 4.9 for the derivation.\n",
    ),
)


@pytest.mark.parametrize(("shape", "text"), GOOD, ids=[s for s, _ in GOOD])
def test_a_citation_that_resolves_passes(
    tmp_path: Path, shape: str, text: str
) -> None:
    proc = _run(_tree(tmp_path, text))
    assert proc.returncode == 0, proc.stdout + proc.stderr


@pytest.mark.parametrize(("shape", "text"), BAD, ids=[s for s, _ in BAD])
def test_a_citation_that_does_not_resolve_is_caught(
    tmp_path: Path, shape: str, text: str
) -> None:
    """Sabotage, one spelling at a time. Each must go red."""
    proc = _run(_tree(tmp_path, text))
    assert proc.returncode == 1, proc.stdout + proc.stderr
    assert "points somewhere it should not" in proc.stdout


# --------------------------------------------------------------------------
# What must NOT be a finding.
# --------------------------------------------------------------------------


def test_a_page_citing_its_own_sections_is_not_claimed(tmp_path: Path) -> None:
    """`§4.1 and §4.2` names no document, so it is nobody's to check.

    Without the joiner rule the continuation would inherit whatever document
    was last named anywhere in the file, and every self-reference in
    `docs/design/` would become a false finding — which is how a gate gets
    switched off rather than fixed.
    """
    body = (
        "The budget has two terms (`docs/design/widget.md` §3.2).\n"
        "\n"
        "Later, about this very page: see §4.1 and §4.2 below.\n"
    )
    proc = _run(_tree(tmp_path, body))
    assert proc.returncode == 0, proc.stdout + proc.stderr


def test_a_continuation_does_not_cross_prose(tmp_path: Path) -> None:
    """Only a joiner carries the document forward, and only a short one."""
    body = (
        "See `docs/design/widget.md` §3.2 for the derivation. A different\n"
        "matter entirely is handled in §4.9 of some other document.\n"
    )
    proc = _run(_tree(tmp_path, body))
    assert proc.returncode == 0, proc.stdout + proc.stderr


def test_a_wrong_title_is_caught(tmp_path: Path) -> None:
    """The half that matters: §3.2 exists, but it is about something else."""
    body = 'See `docs/design/widget.md` §3.2, "The invariant".\n'
    proc = _run(_tree(tmp_path, body))
    assert proc.returncode == 1, proc.stdout
    assert "the number or the title is" in proc.stdout


def test_a_relative_link_resolves_against_the_citing_file(
    tmp_path: Path,
) -> None:
    """`docs/design/*.md` cite each other by bare filename.

    A repository-relative prefix match would report every one of them as a
    missing page, so the resolution has to be relative to the citer.
    """
    design = tmp_path / "docs" / "design"
    design.mkdir(parents=True)
    (design / "widget.md").write_text(TARGET, encoding="utf-8")
    (design / "peer.md").write_text(
        "# Peer\n\nAs [the widget §3.2](widget.md) has it.\n", encoding="utf-8"
    )
    proc = _run(tmp_path)
    assert proc.returncode == 0, proc.stdout + proc.stderr


@pytest.mark.parametrize(
    ("link", "ok"),
    [("docs/design/widget.md", True), ("../../docs/design/widget.md", False)],
    ids=["from-the-root", "from-the-fragment"],
)
def test_a_changelog_fragment_resolves_from_the_root(
    tmp_path: Path, link: str, ok: bool
) -> None:
    """A fragment is read in the root CHANGELOG.md it is assembled into.

    `../../docs/...` is right from `changelog.d/fixed/` and points outside
    the repository once assembled. v0.74.0's release commit went red on
    every CI leg for exactly that (#2571), after the fragment's own PR had
    passed, so the fragment's PR is where it must be caught.
    """
    root = _tree(tmp_path, "# Changelog\n")
    frag = root / "changelog.d" / "fixed" / "x.md"
    frag.parent.mkdir(parents=True)
    frag.write_text(f"- **X.** ([widget §3.2]({link})).\n", encoding="utf-8")
    proc = _run(root)
    assert (proc.returncode == 0) is ok, proc.stdout + proc.stderr


def test_a_tracked_file_anywhere_is_scanned(tmp_path: Path) -> None:
    """The scan set is git's, so no directory has to be remembered.

    Seeded in a real checkout, and in `native/benchmarks` specifically:
    that directory was outside the inclusion list this replaced, so the
    citation living there went unchecked while the gate reported a count
    that did not include it.
    """
    design = tmp_path / "docs" / "design"
    design.mkdir(parents=True)
    (design / "widget.md").write_text(TARGET, encoding="utf-8")
    bench = tmp_path / "native" / "benchmarks"
    bench.mkdir(parents=True)
    (bench / "bench_widget.c").write_text(
        "/* The operating point (docs/design/widget.md §4.9). */\n",
        encoding="utf-8",
    )
    for cmd in (
        ["git", "init", "-q"],
        ["git", "add", "-A"],
    ):
        subprocess.run(cmd, cwd=tmp_path, check=True, capture_output=True)

    proc = _run(tmp_path)
    assert proc.returncode == 1, proc.stdout + proc.stderr
    assert "native/benchmarks/bench_widget.c" in proc.stdout


def test_any_tracked_text_file_is_scanned(tmp_path: Path) -> None:
    """Not a suffix list: `native/validation/CMakeLists.txt` cited seven
    sections of a page that no longer had them while the scan read only
    `.h .c .md .py`."""
    design = tmp_path / "docs" / "design"
    design.mkdir(parents=True)
    (design / "widget.md").write_text(TARGET, encoding="utf-8")
    (tmp_path / "CMakeLists.txt").write_text(
        "# The harness (docs/design/widget.md §4.9).\n", encoding="utf-8"
    )
    for cmd in (["git", "init", "-q"], ["git", "add", "-A"]):
        subprocess.run(cmd, cwd=tmp_path, check=True, capture_output=True)
    proc = _run(tmp_path)
    assert proc.returncode == 1, proc.stdout + proc.stderr
    assert "CMakeLists.txt:1" in proc.stdout


@pytest.mark.parametrize(
    "text",
    [
        "As the design §3.2 has it.\n",
        "As design section 3.2 has it.\n",
        "/* As the design\n * section 3.2 has it. */\n",
        "Design section 3.2 has it.\n",
    ],
    ids=["mark", "word", "wrapped", "capitalised"],
)
def test_a_citation_naming_no_page_is_refused(
    tmp_path: Path, text: str
) -> None:
    """`design §3.2` names no page, so nothing can check it: refused unless
    its file is on the shrink-only list."""
    proc = _run(_tree(tmp_path, text))
    assert proc.returncode == 1, proc.stdout + proc.stderr
    assert "without naming the page" in proc.stdout


def test_a_link_label_names_its_page(tmp_path: Path) -> None:
    """`[design §3.2](widget.md)` names the page in the link: not bare."""
    body = "See [design §3.2](docs/design/widget.md) for it.\n"
    proc = _run(_tree(tmp_path, body))
    assert proc.returncode == 0, proc.stdout + proc.stderr


def test_an_unmatched_bracket_does_not_open_a_label(tmp_path: Path) -> None:
    """A half-open interval's `[` is not the start of a link (#3276).

    The label used to run from it, across the paragraph break, past the
    correct `docs/design/widget.md` §3.2 to the next `](x.md)`, and the gate
    reported §3.2 as cited from `peer.md`, a page with no numbered
    sections. The shape is the generated C API page that met it.
    """
    body = (
        "Exact in [-2^-53, 0) under strict IEEE evaluation.\n"
        "\n"
        "See `docs/design/widget.md` §3.2, then [the peer](peer.md).\n"
    )
    root = _tree(tmp_path, body)
    (root / "peer.md").write_text("# Peer\n\nProse.\n", encoding="utf-8")
    proc = _run(root)
    assert proc.returncode == 0, proc.stdout + proc.stderr


def test_a_label_wrapped_over_a_line_is_still_read(tmp_path: Path) -> None:
    """`[the widget\\n§9](widget.md)` is one link, and §9 is not there.

    `docs/design/vocabulary.md` wraps a label this way; a pattern that
    stopped at the line break would read nothing and pass it.
    """
    body = "See [the widget\n§9](docs/design/widget.md) for it.\n"
    proc = _run(_tree(tmp_path, body))
    assert proc.returncode == 1, proc.stdout + proc.stderr
    assert "docs/design/widget.md has no §9" in proc.stdout, proc.stdout


def _exempt(root: Path, line: str) -> None:
    path = root / "scripts" / ".doc-section-bare-exempt"
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text("# the ratchet\n" + line, encoding="utf-8")


def test_the_list_admits_what_existed_and_only_shrinks(tmp_path: Path) -> None:
    """One listed, one present: passes. A second one added: refused. The
    one removed and the entry left at 1: refused, until it is lowered."""
    root = _tree(tmp_path, "As the design §3.2 has it.\n")
    _exempt(root, "1 CHANGELOG.md\n")
    assert _run(root).returncode == 0

    (root / "CHANGELOG.md").write_text(
        "As the design §3.2 has it, and design §8 too.\n", encoding="utf-8"
    )
    grew = _run(root)
    assert grew.returncode == 1, grew.stdout
    assert "2 citation(s) say `design §N`" in grew.stdout

    (root / "CHANGELOG.md").write_text(
        "As docs/design/widget.md §3.2 has it.\n", encoding="utf-8"
    )
    stale = _run(root)
    assert stale.returncode == 1, stale.stdout
    assert "lower its entry" in stale.stdout


# --------------------------------------------------------------------------
# On a docs page a section reference is a link (#3993).
# --------------------------------------------------------------------------

PAGE = "docs/design/widget.md"


def _page(tmp_path: Path, says: str) -> Path:
    """A tree whose one docs page ends with ``says``."""
    root = _tree(tmp_path, "# Changelog\n")
    (root / PAGE).write_text(f"{TARGET}\n{says}\n", encoding="utf-8")
    return root


BARE = [
    ("own", "The gain is derived (§3.2).", "write [§3.2](#"),
    ("no-such-section", "As §7.5 has it.", "§7.5: this page has no such"),
    ("beside-a-value", "At 45 dB-Hz (§8) it holds.", "§8: write"),
    ("the-record", "The record's runs (§8) set it.", "§8: write"),
    ("after-a-standard", "C23 rules it out (§8).", "§8: write"),
    (
        "after-an-issue",
        "Fixed ([#1](https://github.com/o/r/issues/1), §8).",
        "§8: write",
    ),
    ("after-an-own-link", "See [§1](#1-what-it-is), §8.", "§8: write"),
    ("source-file", "It is in `widget_core.c` (§8).", "§8: write"),
    ("run", "See §1, §3.2 and §8.", "§3.2: write"),
    # The standard above names its own paragraph's mark, not the next one's.
    (
        "next-paragraph",
        "By 415.1-B-1 §7.4.1\n\n§3.2 sets the gain.",
        "§3.2: write",
    ),
]
LINKED = [
    ("link", "See [§3.2](#32-the-nda-discriminator-lock-signal)."),
    ("link-elsewhere", "See [the peer's §8](widget.md#8-the-shapes)."),
    ("standard", "Within 20 s (415.1-B-1 §7.4.1)."),
    ("standard-possessive", "It is 415.1-B-1 §7.4.1's figure."),
    ("standard-family", "By RFC 1951 §3.2.7, and TS 38.211 §5.1."),
    ("standard-run", "By 232.0-B-4 §4.1.2, §4.1.3 and §4.1.4."),
    ("c-standard", "Defined by C23 §6.3.1.3."),
    ("file", "As `widget.md` §3.2 derives."),
    ("test-file", "Pinned (`test_widget_core.c` (§8))."),
    ("after-a-link", "See [the widget](widget.md), §3.2 and §8."),
    ("of-a-link", "It is §3.2 of the [widget](widget.md)."),
    ("path-after", "In the report, §3.2 (`docs/design/widget.md`)."),
    ("directory-after", "In the report, §3.2 (`src/doppler/x/validation/`)."),
    ("code-span", "Write `§3.2` as a link."),
    ("fence", "```text\nsee §3.2\n```"),
    ("generated", "<!-- GENERATED by x.py -->\n\nTitle: §3.2 is wrong."),
]


@pytest.mark.parametrize(
    ("says", "fix"), [c[1:] for c in BARE], ids=[c[0] for c in BARE]
)
def test_a_bare_reference_on_a_docs_page_is_refused(
    tmp_path: Path, says: str, fix: str
) -> None:
    proc = _run(_page(tmp_path, says))
    assert proc.returncode == 1, proc.stdout + proc.stderr
    assert "A reference on a docs page is a link" in proc.stdout
    assert fix in proc.stdout


@pytest.mark.parametrize(
    "says", [c[1] for c in LINKED], ids=[c[0] for c in LINKED]
)
def test_a_reference_that_names_its_document_passes(
    tmp_path: Path, says: str
) -> None:
    proc = _run(_page(tmp_path, says))
    assert proc.returncode == 0, proc.stdout + proc.stderr


def test_a_removed_section_does_not_silence_its_references(
    tmp_path: Path,
) -> None:
    """The heading goes and its reference stays: still refused, or the rule
    would go quiet just when the reference breaks."""
    root = _page(tmp_path, "As §8 has it.")
    assert "§8: write [§8](#" in _run(root).stdout
    text = (root / PAGE).read_text(encoding="utf-8")
    (root / PAGE).write_text(text.replace("## 8. The", "## The"), "utf-8")
    gone = _run(root)
    assert gone.returncode == 1, gone.stdout
    assert "§8: this page has no such section" in gone.stdout


def _git(root: Path, *args: str) -> None:
    who = ["-c", "user.name=t", "-c", "user.email=t@example.invalid"]
    subprocess.run(
        ["git", *who, *args], cwd=root, check=True, capture_output=True
    )


def _based(root: Path) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        [sys.executable, str(SCRIPT), "--root", str(root), "--base", "main"],
        capture_output=True,
        text=True,
        cwd=REPO,
    )


@pytest.fixture
def two_pages(tmp_path: Path) -> Path:
    """``main`` holds two pages with two listed marks each; HEAD is a branch
    of it."""
    root = _page(tmp_path, "As §1 has it.\n\nAs §8 has it.")
    text = (root / PAGE).read_text(encoding="utf-8")
    (root / "docs/design/peer.md").write_text(text, encoding="utf-8")
    _exempt(root, "2 docs/design/peer.md\n2 docs/design/widget.md\n")
    _git(root, "init", "-q", "-b", "main")
    _git(root, "add", "-A")
    _git(root, "commit", "-q", "-m", "chore: the pages")
    _git(root, "checkout", "-q", "-b", "work")
    return root


def _edit(root: Path, rel: str, old: str, new: str) -> None:
    text = (root / rel).read_text(encoding="utf-8")
    assert old in text
    (root / rel).write_text(text.replace(old, new), encoding="utf-8")


def test_one_page_does_not_pay_for_another(two_pages: Path) -> None:
    """One count up and one down is the same total, and both are refused."""
    assert _based(two_pages).returncode == 0
    _edit(two_pages, PAGE, "As §8 has it.", "As §8 has it.\n\nSo §3.2 says.")
    _edit(two_pages, "docs/design/peer.md", "As §8 has it.", "It is so.")
    r = _based(two_pages)
    assert r.returncode == 1, r.stdout
    assert f"{PAGE}: 3 bare section reference(s), 2 allowed" in r.stdout
    assert "peer.md is allowed 2 unnamed citation(s) and has 1" in r.stdout
    # The mark just added is the one shown, not the two that were listed.
    assert "§3.2: write" in r.stdout
    assert "§1: write" not in r.stdout
    # Raising the one count and lowering the other is refused too.
    _exempt(two_pages, "1 docs/design/peer.md\n3 docs/design/widget.md\n")
    r = _based(two_pages)
    assert r.returncode == 1, r.stdout
    assert f"{PAGE} went from 2 to 3" in r.stdout
    # Control: the mark linked and the other page's entry lowered.
    link = "So [§3.2](#32-the-nda-discriminator-lock-signal) says."
    _edit(two_pages, PAGE, "So §3.2 says.", link)
    _exempt(two_pages, "1 docs/design/peer.md\n2 docs/design/widget.md\n")
    ok = _based(two_pages)
    assert ok.returncode == 0, ok.stdout


def test_the_base_is_read_as_utf8_whatever_the_locale(
    two_pages: Path,
) -> None:
    """Windows decodes a pipe in its own code page unless told otherwise.

    A base page read that way has no line in common with the page on disk,
    so every listed mark is printed as new. A C locale without Python's
    UTF-8 mode is the same fault on this machine.
    """
    _edit(two_pages, PAGE, "As §8 has it.", "As §8 has it.\n\nSo §3.2 says.")
    env = {
        **os.environ,
        "LC_ALL": "C",
        "PYTHONUTF8": "0",
        "PYTHONCOERCECLOCALE": "0",
        "PYTHONIOENCODING": "utf-8",
    }
    r = subprocess.run(
        [
            sys.executable,
            str(SCRIPT),
            "--root",
            str(two_pages),
            "--base",
            "main",
        ],
        capture_output=True,
        encoding="utf-8",
        cwd=REPO,
        env=env,
    )
    assert r.returncode == 1, r.stdout + r.stderr
    assert "§3.2: write" in r.stdout, r.stderr
    assert "§1: write" not in r.stdout


def test_a_count_above_the_real_one_fails(two_pages: Path) -> None:
    """The slack would let a new one in."""
    _edit(two_pages, PAGE, "As §8 has it.", "It is so.")
    r = _based(two_pages)
    assert r.returncode == 1, r.stdout
    assert "widget.md is allowed 2 unnamed citation(s) and has 1" in r.stdout


def test_a_renamed_page_starts_at_zero(two_pages: Path) -> None:
    """Its count does not move with it: the references are linked then."""
    _git(two_pages, "mv", "docs/design/peer.md", "docs/design/pool.md")
    _exempt(two_pages, "2 docs/design/pool.md\n2 docs/design/widget.md\n")
    r = _based(two_pages)
    assert r.returncode == 1, r.stdout
    assert "docs/design/pool.md went from 0 to 2" in r.stdout
    # Control: without a line for it, its marks are what is refused.
    _exempt(two_pages, "2 docs/design/widget.md\n")
    r = _based(two_pages)
    assert "pool.md: 2 bare section reference(s), 0 allowed" in r.stdout


def test_the_change_that_brings_the_rule_brings_its_list(
    two_pages: Path,
) -> None:
    """A base whose gate had no such rule has no baseline to compare with."""
    gate = two_pages / "scripts/check_doc_sections.py"
    _git(two_pages, "checkout", "-q", "main")
    gate.write_text("# check_doc_sections, before the rule\n", "utf-8")
    _exempt(two_pages, "")
    _git(two_pages, "add", "-A")
    _git(two_pages, "commit", "-q", "-m", "chore: before the rule")
    _git(two_pages, "checkout", "-q", "-B", "work")
    _exempt(two_pages, "2 docs/design/peer.md\n2 docs/design/widget.md\n")
    r = _based(two_pages)
    assert r.returncode == 0, r.stdout
    # Control: a base that has the rule holds the list to its counts.
    _git(two_pages, "checkout", "-q", "-B", "main")
    gate.write_text("def bare_marks(text): ...\n", "utf-8")
    _exempt(two_pages, "2 docs/design/widget.md\n")
    _git(two_pages, "add", "-A")
    _git(two_pages, "commit", "-q", "-m", "chore: the rule")
    _git(two_pages, "checkout", "-q", "-B", "work")
    _exempt(two_pages, "2 docs/design/peer.md\n2 docs/design/widget.md\n")
    r = _based(two_pages)
    assert r.returncode == 1, r.stdout
    assert "peer.md went from 0 to 2" in r.stdout


def test_an_unreadable_base_fails(two_pages: Path) -> None:
    _git(two_pages, "branch", "-m", "main", "other")
    r = _based(two_pages)
    assert r.returncode == 1, r.stdout
    assert "cannot resolve main" in r.stdout


def test_an_empty_scan_fails(tmp_path: Path) -> None:
    """A scan that matched nothing has not run, so it has not passed."""
    (tmp_path / "empty").mkdir()
    proc = _run(tmp_path)
    assert proc.returncode == 1, proc.stdout


def test_the_repository_passes() -> None:
    """The gate over the real tree, which is what CI runs."""
    proc = subprocess.run(
        [sys.executable, str(SCRIPT)],
        capture_output=True,
        text=True,
        cwd=REPO,
    )
    assert proc.returncode == 0, proc.stdout + proc.stderr
    assert "section citation(s) resolve" in proc.stdout
