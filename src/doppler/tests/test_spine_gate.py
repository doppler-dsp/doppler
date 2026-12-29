"""The spine gate: every row of the lifecycle card, taken away in turn.

``scripts/check_spine.py`` (``make spine-check``) prints, for each object a
branch touches, which of the card's phases are present, and fails on a gap
nobody declared (doppler#3140). These cases run the real script on a
scratch repository holding one complete object, ``widget``, under the real
card, and remove one artifact at a time.

Every assertion here has its negative control beside it, as
``docs/dev/contributing/validation.md`` ("Three layers that prove a pin")
asks: the same question put to a named wrong case, which must answer the
other way. ``complete`` is that case for every removal: the untouched tree,
judged once, on which each expected failure is shown not to happen.
"""

from __future__ import annotations

import importlib.util
import re
import shutil
import subprocess
import sys
from typing import TYPE_CHECKING, NamedTuple

import pytest

from doppler.tests._platform import skip_module_posix_only
from doppler.tests._repo import repo_root

skip_module_posix_only("execs issue-link-check.sh and make, as lint does")

if TYPE_CHECKING:
    from collections.abc import Callable
    from pathlib import Path
    from types import ModuleType

    Branch = Callable[..., Path]

REPO = repo_root(__file__)
SCRIPTS = REPO / "scripts"
SCRIPT = SCRIPTS / "check_spine.py"
PAGE = "docs/dev/contributing/adding-algorithms.md"
LOG = "docs/dev/contributing/validation-log.md"
RATCHET = "scripts/.spine-gaps"
BASE = ("--base", "main")
REPORT = "src/doppler/sig/tests/validation/widget/results.md"
BLOB = "https://github.com/doppler-dsp/doppler/blob/main"
FRAGMENT = "changelog.d/added/widget.md"
CLOSES = "feat: the widget\n\nCloses #1\n"
ALL_PRESENT = {
    "Why": "present",
    "Declare": "present",
    "Implement": "present",
    "Pin": "present",
    "Bind": "present",
    "Instrument": "present",
    "Explore": "present",
    "Certify": "present",
    "User story": "present",
    "Land": "present",
}

#: The object, complete: one file per artifact a row looks for.
TREE = {
    "just-makeit.toml": 'include = ["objects/*.toml", "modules/*.toml"]\n\n'
    '[project]\nname = "doppler"\nversion = "0.1.0"\n',
    "modules/sig.toml": '[module.sig]\nobjects = ["widget"]\n',
    "objects/widget.toml": '[widget]\nclass_name = "Widget"\n'
    'serializable = "true"\n\n[[widget.methods]]\nname = "stats"\n'
    'single = true\nrecord_name = "WidgetStats"\n',
    "docs/design/widget.md": "# Widget\n\nWhy `Widget` is what it is.\n",
    "native/inc/doppler/widget/widget_core.h": "/* the contract */\n",
    "native/src/widget/widget_core.c": "/* the algorithm */\n",
    "native/tests/widget/test_widget_core.c": "/* the pins */\n",
    "native/src/sig/sig_ext_widget.c": "/* jm:generated */\n",
    "src/doppler/sig/__init__.py": '__all__ = ["Widget"]\n',
    "src/doppler/sig/sig.pyi": "class Widget: ...\n",
    "native/validation/widget_sweep.c": "/* the envelope */\n",
    REPORT: "# WIDGET — validation report\n",
    LOG: "# Log\n\n<!-- validation-log:start -->\n\n"
    f"| [WIDGET]({BLOB}/{REPORT}) | `sig` |\n\n"
    "<!-- validation-log:end -->\n",
    "docs/guide/widgets.md": "# Widgets\n\nUse `Widget` to ...\n",
    "src/doppler/examples/widget_demo.py": "from doppler.sig import Widget\n"
    "w = Widget()\n",
    "src/doppler/examples/.no-figure": "widget_demo.py: prints one number\n",
    "native/examples/widget_demo.c": "#include <doppler/widget/widget_core.h>"
    "\nint main (void) { return 0; }\n",
    "native/benchmarks/widget/bench_widget_core.c": "/* the C row */\n",
    "src/doppler/sig/benchmarks/bench_widget.py": "from doppler.sig import "
    "Widget\n\n\ndef test_widget(benchmark):\n    benchmark(Widget)\n",
    # `make changelog-check` as the gate reads it: a verdict line and an
    # exit code. The stub passes when the branch added a fragment.
    # The gate's own file, so the base has it and the ratchet has a
    # baseline: a list that arrives WITH its gate is not growth.
    "scripts/check_spine.py": "# the gate\n",
    "Makefile": "changelog-check:\n"
    "\t@if git diff --name-only $(CHANGELOG_BASE)...HEAD | grep -q "
    "'^changelog.d/'; then echo 'changelog-check: touched -- OK'; "
    "else echo 'changelog-check: says nothing -- FAIL'; exit 1; fi\n",
}


class Run(NamedTuple):
    """One run of the gate: its exit code, both streams, widget's rows."""

    rc: int
    out: str
    err: str
    states: dict[str, str]
    cells: dict[str, str]


def _w(root: Path, rel: str, text: str) -> None:
    p = root / rel
    p.parent.mkdir(parents=True, exist_ok=True)
    p.write_text(text, encoding="utf-8")


def _git(root: Path, *args: str) -> str:
    done = subprocess.run(
        ["git", "-c", "user.email=t@t", "-c", "user.name=t", *args],
        cwd=root,
        check=True,
        capture_output=True,
        text=True,
    )
    return done.stdout.strip()


def _card() -> str:
    """The real lifecycle page, so the fixture runs under the real card."""
    return (REPO / PAGE).read_text(encoding="utf-8")


def _gate(root: Path, *flags: str) -> Run:
    done = subprocess.run(
        [sys.executable, str(SCRIPT), "--root", str(root), *BASE, *flags],
        capture_output=True,
        text=True,
        check=False,
    )
    states: dict[str, str] = {}
    cells: dict[str, str] = {}
    table = done.stdout.partition("### `widget`")[2]
    for line in table.splitlines():
        m = re.match(r"\| \d+ \| ([^|]+) \| \**([a-z/]+)\** \| (.*) \|", line)
        if m:
            states[m[1].strip()] = m[2]
            cells[m[1].strip()] = m[3]
    return Run(done.returncode, done.stdout, done.stderr, states, cells)


@pytest.fixture(scope="module")
def pristine(tmp_path_factory: pytest.TempPathFactory) -> Path:
    """A repository whose ``main`` holds the complete object."""
    root = tmp_path_factory.mktemp("spine") / "repo"
    for rel, text in TREE.items():
        _w(root, rel, text)
    _w(root, PAGE, _card())
    _git(root, "init", "-q", "-b", "main")
    _git(root, "add", "-A")
    _git(root, "commit", "-q", "-m", "chore: the tree\n\nNo-issue:\n")
    return root


@pytest.fixture
def branch(pristine: Path, tmp_path: Path) -> Branch:
    """Make a copy of the repository with one commit on a work branch.

    ``before`` edits ``main`` first (a gap that predates the branch);
    ``change`` edits the branch. The commit always touches the widget's
    source, so the widget is the object the branch touches, and adds a
    changelog fragment unless ``fragment`` is False. Each call makes a
    repository of its own, so a test builds its case and its control.
    """
    made: list[None] = []

    def make(
        change: Callable[[Path], None] | None = None,
        *,
        msg: str = CLOSES,
        fragment: bool = True,
        before: Callable[[Path], None] | None = None,
    ) -> Path:
        made.append(None)
        root = tmp_path / f"repo{len(made)}"
        shutil.copytree(pristine, root)
        if before:
            before(root)
            _git(root, "add", "-A")
            _git(root, "commit", "-q", "-m", "chore: before\n\nNo-issue:\n")
        _git(root, "checkout", "-q", "-b", "work")
        _w(root, "native/src/widget/widget_core.c", "/* the change */\n")
        if fragment:
            _w(root, FRAGMENT, "- **Widget.** It widgets.\n")
        if change:
            change(root)
        _git(root, "add", "-A")
        _git(root, "commit", "-q", "-m", msg)
        return root

    return make


@pytest.fixture(scope="module")
def complete(pristine: Path, tmp_path_factory: pytest.TempPathFactory) -> Run:
    """The negative control of every removal: the untouched branch."""
    root = tmp_path_factory.mktemp("complete") / "repo"
    shutil.copytree(pristine, root)
    _git(root, "checkout", "-q", "-b", "work")
    _w(root, "native/src/widget/widget_core.c", "/* the change */\n")
    _w(root, FRAGMENT, "- **Widget.** It widgets.\n")
    _git(root, "add", "-A")
    _git(root, "commit", "-q", "-m", CLOSES)
    return _gate(root)


def _rm(rel: str) -> Callable[[Path], None]:
    return lambda root: (root / rel).unlink()


def _write(rel: str, text: str) -> Callable[[Path], None]:
    return lambda root: _w(root, rel, text)


def test_a_complete_object_reads_all_present(complete: Run) -> None:
    assert complete.rc == 0, complete.out + complete.err
    assert complete.states == ALL_PRESENT
    # Control: the comparison can fail. A table with one row changed is
    # not the complete one.
    assert {**complete.states, "Pin": "missing"} != ALL_PRESENT


def _prose_only(root: Path) -> None:
    """A page that says the word and names nothing: the bare object name
    in backticks, and the class outside them."""
    (root / "docs/design/widget.md").unlink()
    _w(root, "docs/design/notes.md", "A `widget` and a Widget.\n")


#: (what is taken away, the rows that go missing, a word of the failure).
#: One row each, except Declare: an object no module lists renders into no
#: package, so it has no class either and Bind goes with it.
REMOVALS = [
    ("design-page", _rm("docs/design/widget.md"), {"Why"}, "why/design-page"),
    (
        "module-entry",
        _write("modules/sig.toml", "[module.sig]\nobjects = []\n"),
        {"Declare", "Bind"},
        "declare/module",
    ),
    (
        "header",
        _rm("native/inc/doppler/widget/widget_core.h"),
        {"Implement"},
        "implement/header",
    ),
    (
        "c-test",
        _rm("native/tests/widget/test_widget_core.c"),
        {"Pin"},
        "pin/c-test",
    ),
    (
        "fragment",
        _rm("native/src/sig/sig_ext_widget.c"),
        {"Bind"},
        "bind/fragment",
    ),
    (
        "class",
        _write("src/doppler/sig/__init__.py", "__all__ = []\n"),
        {"Bind"},
        "bind/class",
    ),
    (
        "state-stance",
        _write(
            "objects/widget.toml",
            TREE["objects/widget.toml"].replace('serializable = "true"\n', ""),
        ),
        {"Instrument"},
        "instrument/state",
    ),
    (
        "validator",
        _rm("native/validation/widget_sweep.c"),
        {"Explore"},
        "explore/sweep",
    ),
    ("report", _rm(REPORT), {"Certify"}, "certify/report"),
    (
        "log-row",
        _write(LOG, TREE[LOG].replace("widget/results.md", "x/results.md")),
        {"Certify"},
        "certify/log-row",
    ),
    (
        "guide",
        _write("docs/guide/widgets.md", "# Widgets\n\nNothing named.\n"),
        {"User story"},
        "user-story/guide",
    ),
    (
        "py-example",
        _write("src/doppler/examples/widget_demo.py", "print('hello')\n"),
        {"User story"},
        "user-story/py-example",
    ),
    (
        "gallery-decision",
        _write("src/doppler/examples/.no-figure", "# none\n"),
        {"User story"},
        "user-story/gallery",
    ),
    (
        "c-example",
        _rm("native/examples/widget_demo.c"),
        {"User story"},
        "user-story/c-example",
    ),
    (
        "c-example-of-a-neighbor",
        _write(
            "native/examples/widget_demo.c",
            "#include <doppler/widget_bank/widget_bank_core.h>\n",
        ),
        {"User story"},
        "user-story/c-example",
    ),
    (
        "c-example-that-includes-all-and-calls-another",
        _write(
            "native/examples/widget_demo.c",
            "#include <doppler/doppler.h>\n"
            "/* dp_widget_create */ int x = dp_gadget_create (1);\n",
        ),
        {"User story"},
        "user-story/c-example",
    ),
    (
        "c-example-that-includes-all-and-calls-it-in-a-comment",
        _write(
            "native/examples/widget_demo.c",
            "#include <doppler/doppler.h>\n/* dp_widget_create (1) */\n",
        ),
        {"User story"},
        "user-story/c-example",
    ),
    (
        "c-example-that-includes-all-and-calls-it-in-a-string",
        _write(
            "native/examples/widget_demo.c",
            "#include <doppler/doppler.h>\n"
            'const char *s = "dp_widget_create (1)";\n',
        ),
        {"User story"},
        "user-story/c-example",
    ),
    (
        "c-example-that-includes-all-and-calls-it-in-dead-code",
        _write(
            "native/examples/widget_demo.c",
            "#include <doppler/doppler.h>\n"
            "#if 0\nint x = dp_widget_create (1);\n#endif\n",
        ),
        {"User story"},
        "user-story/c-example",
    ),
    (
        "py-bench-of-a-neighbor",
        _write(
            "src/doppler/sig/benchmarks/bench_widget.py",
            "from doppler.sig import Gadget\n",
        ),
        {"User story"},
        "user-story/py-bench",
    ),
    ("design-page-in-prose-only", _prose_only, {"Why"}, "why/design-page"),
    (
        "c-bench",
        _rm("native/benchmarks/widget/bench_widget_core.c"),
        {"User story"},
        "user-story/c-bench",
    ),
    (
        "py-bench",
        _rm("src/doppler/sig/benchmarks/bench_widget.py"),
        {"User story"},
        "user-story/py-bench",
    ),
]


@pytest.mark.parametrize(
    ("change", "rows", "key"),
    [c[1:] for c in REMOVALS],
    ids=[c[0] for c in REMOVALS],
)
def test_removing_an_artifact_turns_its_row_missing(
    branch: Branch,
    complete: Run,
    change: Callable[[Path], None],
    rows: set[str],
    key: str,
) -> None:
    r = _gate(branch(change))
    missing = {p for p, s in r.states.items() if s == "missing"}
    assert missing == rows, r.out
    assert r.rc == 1
    assert f"widget {key}:" in r.err
    # Control: with the artifact in place none of the three holds.
    assert complete.rc == 0
    assert not {p for p, s in complete.states.items() if s == "missing"}
    assert f"widget {key}:" not in complete.err


def test_an_example_under_the_umbrella_header_shows_what_it_calls(
    branch: Branch,
) -> None:
    """Its red case is ``c-example-that-includes-all-and-calls-another``."""
    example = _write(
        "native/examples/widget_demo.c",
        "#include <doppler/doppler.h>\nint x = dp_widget_create (1);\n",
    )
    r = _gate(branch(example))
    assert r.rc == 0, r.err
    assert r.states["User story"] == "present"


def _private(imported: bool) -> Callable[[Path], None]:
    """The object's class renamed ``_Widget``: private, so not in
    ``__all__`` (just-makeit gh-2607), and imported by the package or not."""

    def change(root: Path) -> None:
        toml = (root / "objects/widget.toml").read_text(encoding="utf-8")
        _w(root, "objects/widget.toml", toml.replace('"Widget"', '"_Widget"'))
        line = "from .sig import _Widget\n\n" if imported else ""
        _w(root, "src/doppler/sig/__init__.py", line + "__all__ = []\n")

    return change


def test_a_private_class_is_bound_by_its_import(branch: Branch) -> None:
    r = _gate(branch(_private(imported=True)))
    assert r.states["Bind"] == "present", r.out
    assert "widget bind/class:" not in r.err
    # Control: the same private class with no import line is not bound.
    c = _gate(branch(_private(imported=False)))
    assert c.states["Bind"] == "missing", c.out
    assert "widget bind/class:" in c.err


LAND = [
    ("no-changelog", {"fragment": False}, "land/changelog"),
    ("no-issue-line", {"msg": "feat: the widget\n"}, "land/issue-link"),
]


@pytest.mark.parametrize(
    ("how", "key"), [c[1:] for c in LAND], ids=[c[0] for c in LAND]
)
def test_a_branch_that_does_not_land_turns_land_missing(
    branch: Branch, complete: Run, how: dict[str, object], key: str
) -> None:
    r = _gate(branch(**how))
    assert {p for p, s in r.states.items() if s == "missing"} == {"Land"}
    assert r.rc == 1
    assert f"widget {key}:" in r.err
    # Control: the branch with its fragment and its `Closes` lands.
    assert complete.states["Land"] == "present"
    assert f"widget {key}:" not in complete.err


SKIP = "Spine-skip: Explore widget: no sweep yet (#12)"
LINE = "widget explore/sweep: no sweep yet (#12)\n"


def _no_sweep(root: Path) -> None:
    (root / "native/validation/widget_sweep.c").unlink()


def _no_sweep_recorded(root: Path) -> None:
    _no_sweep(root)
    _w(root, RATCHET, LINE)


@pytest.mark.parametrize("phase", ["Explore", "explore", "7"])
def test_a_declared_and_recorded_gap_reads_skipped(
    branch: Branch, phase: str
) -> None:
    msg = f"{CLOSES}\n{SKIP.replace('Explore', phase)}\n"
    r = _gate(branch(_no_sweep_recorded, msg=msg))
    assert r.rc == 0, r.err
    assert r.states["Explore"] == "skipped"
    assert "no sweep yet (#12)" in r.cells["Explore"]
    # Control: the same tree and line with no trailer is the ratchet
    # growing in silence, and is refused.
    silent = _gate(branch(_no_sweep_recorded))
    assert silent.rc == 1
    assert silent.states["Explore"] == "missing"
    assert "is new; the list only shrinks" in silent.err


def test_a_declared_gap_must_be_recorded(branch: Branch) -> None:
    """A trailer is read from the branch's commits, and there are none
    once it merges: the ratchet line is what holds the gap afterwards."""
    r = _gate(branch(_no_sweep, msg=f"{CLOSES}\n{SKIP}\n"))
    assert r.rc == 1
    assert r.states["Explore"] == "skipped"
    assert f"add to {RATCHET}: `{LINE.strip()}`" in r.err
    # Control: with the line it names, the same branch passes.
    ok = _gate(branch(_no_sweep_recorded, msg=f"{CLOSES}\n{SKIP}\n"))
    assert ok.rc == 0, ok.err
    assert "not recorded" not in ok.err


def test_a_land_skip_needs_no_ratchet_line(branch: Branch) -> None:
    """Land is a fact about the branch; nothing is left in the tree."""
    msg = f"{CLOSES}\nSpine-skip: Land widget: internal only (#5)\n"
    r = _gate(branch(msg=msg, fragment=False))
    assert r.rc == 0, r.err
    assert r.states["Land"] == "skipped"
    assert "internal only (#5)" in r.cells["Land"]
    # Control: a skip of another phase does not cover Land.
    other = msg.replace("Land widget", "Why widget")
    assert _gate(branch(msg=other, fragment=False)).rc == 1


MALFORMED = [
    ("no-issue", "Spine-skip: Explore widget: no sweep yet", "malformed"),
    ("no-reason", "Spine-skip: Explore widget: (#12)", "malformed"),
    ("no-object", "Spine-skip: Explore: no sweep yet (#12)", "malformed"),
    ("lower-case", "spine-skip: Explore widget: later (#12)", "malformed"),
    ("no-colon", "Spine-skip Explore widget: later (#12)", "malformed"),
    ("unknown-phase", "Spine-skip: Polish widget: later (#12)", "no phase"),
    ("unknown-object", "Spine-skip: Explore gadget: later (#12)", "no object"),
]


@pytest.mark.parametrize(
    ("line", "says"), [c[1:] for c in MALFORMED], ids=[c[0] for c in MALFORMED]
)
def test_a_malformed_skip_is_an_error(
    branch: Branch, complete: Run, line: str, says: str
) -> None:
    """On a branch with nothing to skip, so only the line can fail it."""
    r = _gate(branch(msg=f"{CLOSES}\n{line}\n"))
    assert r.rc == 1
    assert says in r.err
    # Control: the same branch without the line passes, and a well-formed
    # trailer on it is not an error.
    assert complete.rc == 0
    assert says not in complete.err
    assert _gate(branch(msg=f"{CLOSES}\n{SKIP}\n")).rc == 0


def test_a_stale_ratchet_line_fails(branch: Branch) -> None:
    r = _gate(branch(before=_write(RATCHET, LINE)))
    assert r.rc == 1
    assert "'widget explore/sweep' is stale" in r.err
    # Control: the same line over a gap that is there holds it, and the
    # row reads missing with the line's reason.
    held = _gate(branch(before=_no_sweep_recorded))
    assert held.rc == 0, held.err
    assert held.states["Explore"] == "missing"
    assert "no sweep yet (#12)" in held.cells["Explore"]
    assert "stale" not in held.err


def test_a_malformed_ratchet_line_fails(branch: Branch) -> None:
    r = _gate(branch(before=_write(RATCHET, "widget explore sweep\n")))
    assert r.rc == 1
    assert "malformed line: widget explore sweep" in r.err
    # Control: a comment is not a line.
    assert _gate(branch(before=_write(RATCHET, "# none\n"))).rc == 0


def test_an_untouched_object_is_checked_and_not_shown(branch: Branch) -> None:
    """A gap in an object the branch does not touch still fails; its
    table is printed only with --all, where Land does not apply."""

    def docs_only(root: Path) -> None:
        source = "native/src/widget/widget_core.c"
        _w(root, source, TREE[source])
        _w(root, "docs/notes.md", "notes\n")

    root = branch(docs_only, before=_no_sweep)
    r = _gate(root)
    assert r.rc == 1
    assert "widget explore/sweep:" in r.err
    assert "The branch touches no object." in r.out
    assert not r.states
    every = _gate(root, "--all")
    assert every.states["Explore"] == "missing"
    assert every.states["Land"] == "n/a"
    # Control: the branch that touches the widget shows it without --all.
    assert _gate(branch(_no_sweep)).states["Explore"] == "missing"


def test_no_commits_ahead_is_inert(pristine: Path, tmp_path: Path) -> None:
    root = tmp_path / "repo"
    shutil.copytree(pristine, root)
    r = _gate(root, "--all")
    assert r.rc == 0, r.err
    assert "No commits ahead of `main`" in r.out
    assert r.states["Land"] == "n/a"
    # Control: the tree is still judged. A gap on main itself fails.
    _no_sweep(root)
    _git(root, "add", "-A")
    _git(root, "commit", "-q", "-m", "chore: drop\n\nNo-issue:\n")
    assert _gate(root, "--all").rc == 1


def test_a_rewritten_base_commit_lends_no_skip(
    pristine: Path, tmp_path: Path
) -> None:
    """An --amend on the base's tip keeps its author, date and subject:
    issue-link-check refuses the branch, and its trailer is not read."""
    root = tmp_path / "repo"
    shutil.copytree(pristine, root)
    _w(root, "notes.md", "one\n")
    _git(root, "add", "-A")
    _git(root, "commit", "-q", "-m", "docs: notes\n\nNo-issue:\n")
    _git(root, "checkout", "-q", "-b", "work")
    _no_sweep_recorded(root)
    _git(root, "add", "-A")
    _git(root, "commit", "-q", "--amend", "-m", f"docs: notes\n\n{SKIP}\n")
    r = _gate(root)
    assert r.rc == 1
    assert "base commit under a new hash" in r.err
    assert "is new; the list only shrinks" in r.err
    # Control: the same change as a commit of the branch's own is read.
    _git(root, "reset", "-q", "--soft", "main")
    _git(root, "commit", "-q", "-m", f"{CLOSES}\n{SKIP}\n")
    own = _gate(root)
    assert "base commit under a new hash" not in own.err
    assert "is new; the list only shrinks" not in own.err


def _page(root: Path, old: str, new: str) -> None:
    text = (root / PAGE).read_text(encoding="utf-8")
    assert old in text
    _w(root, PAGE, text.replace(old, new, 1))


def test_a_card_row_with_no_checker_fails(
    branch: Branch, complete: Run
) -> None:
    def add_row(root: Path) -> None:
        _page(
            root,
            "\n<!-- spine-card:end -->",
            "| 11 | **Retire** | a notice | this page | review only |\n"
            "\n<!-- spine-card:end -->",
        )

    r = _gate(branch(add_row))
    assert r.rc == 1
    assert "phase 11 'Retire' has no checker" in r.err
    # Control: the card as it is has a checker for every row.
    assert "has no checker" not in complete.err


def test_a_checker_the_card_does_not_list_fails(
    branch: Branch, complete: Run
) -> None:
    r = _gate(
        branch(lambda root: _page(root, "| **Explore** ", "| **Roam** "))
    )
    assert r.rc == 1
    assert "a checker for 'explore', which the card" in r.err
    assert "phase 7 'Roam' has no checker" in r.err
    # Control: the same card with the row's name intact.
    assert "a checker for" not in complete.err


def test_the_principles_are_printed_from_the_page(
    branch: Branch, complete: Run
) -> None:
    assert "**A deviation is declared.**" in complete.out
    r = _gate(
        branch(
            lambda root: _page(
                root, "**A deviation is declared.**", "**Say so.**"
            )
        )
    )
    assert "**Say so.**" in r.out
    # Control: the edited text is the page's, not the script's.
    assert "**A deviation is declared.**" not in r.out
    assert "**Say so.**" not in complete.out


def test_the_summary_file_gets_the_tables(branch: Branch) -> None:
    root = branch()
    out = root.parent / "summary.md"
    out.write_text("# job\n", encoding="utf-8")
    r = _gate(root, "--summary", str(out))
    text = out.read_text(encoding="utf-8")
    assert text.startswith("# job\n")
    assert "### `widget`" in text
    assert "| 10 | Land | present |" in text
    # Control: without the flag nothing is appended.
    out.write_text("# job\n", encoding="utf-8")
    assert _gate(root).rc == r.rc == 0
    assert out.read_text(encoding="utf-8") == "# job\n"


# ── CLAUDE.md's copy of the principles ──────────────────────────────────


def _principles() -> str:
    card = _card().split("<!-- spine-card:start -->")[1]
    body = card[card.index("**The principles.**") :]
    return body[: body.index("**The phases.**")].strip("\n")


def _claude(body: str) -> str:
    return (
        "# Guide\n\n<!-- spine-principles:start -->\n\n"
        f"{body}\n\n<!-- spine-principles:end -->\n\nMore.\n"
    )


def test_an_equal_copy_passes(branch: Branch) -> None:
    r = _gate(branch(_write("CLAUDE.md", _claude(_principles()))))
    assert r.rc == 0, r.err
    # Control: one word of the copy changed fails.
    drift = _claude(_principles().replace("Reuse first", "Reuse last"))
    assert _gate(branch(_write("CLAUDE.md", drift))).rc == 1


def test_a_different_copy_fails_and_fix_repairs_it(branch: Branch) -> None:
    drift = _claude(_principles().replace("Reuse first", "Reuse last"))
    root = branch(_write("CLAUDE.md", drift))
    r = _gate(root)
    assert r.rc == 1
    assert "CLAUDE.md: its copy of the principles differs" in r.err
    fixed = _gate(root, "--fix")
    assert fixed.rc == 0
    text = (root / "CLAUDE.md").read_text(encoding="utf-8")
    assert text == _claude(_principles())
    after = _gate(root)
    assert "CLAUDE.md" not in after.err
    # Control: --fix on a copy that is right leaves the file's bytes.
    assert _gate(root, "--fix").rc == 0
    assert (root / "CLAUDE.md").read_text(encoding="utf-8") == text
    assert text != drift


def test_a_claude_md_without_markers_fails(
    branch: Branch, complete: Run
) -> None:
    root = branch(_write("CLAUDE.md", "# Guide\n\nNo copy here.\n"))
    r = _gate(root)
    assert r.rc == 1
    assert "CLAUDE.md: no <!-- spine-principles:start -->" in r.err
    # --fix does not invent the markers' place.
    _gate(root, "--fix")
    assert _gate(root).rc == 1
    # Controls: the flag that makes the markers optional passes the same
    # tree; a tree with no CLAUDE.md has no copy to hold.
    assert _gate(root, "--copy-markers-optional").rc == 0
    assert complete.rc == 0
    assert "CLAUDE.md" not in complete.err


# ── A change answers for what describes it (#3974) ──────────────────────

HEADER = "native/inc/doppler/widget/widget_core.h"
GUIDE = "docs/guide/widgets.md"
DESIGN = "docs/design/widget.md"
C_BENCH = "native/benchmarks/widget/bench_widget_core.c"
SOURCE = "native/src/widget/widget_core.c"
SWEEP = "native/validation/widget_sweep.c"
HOME = REPORT.rpartition("/")[0]
#: One contract in five spellings; only the last two say something else.
CONTRACT = (
    "/** Holds the seed until it locks. */\nint dp_widget_hold (void);\n"
)
REFLOWED = (
    "#include <stddef.h>\n\n/**\n * Holds the seed\n * until it locks.\n */\n"
    "int dp_widget_hold(void);\n"
)
REWORDED = CONTRACT.replace("Holds", "Drops")
RECODED = CONTRACT.replace("(void)", "(int)")
#: Its source, before and after a faster kernel.
KERNEL = "int dp_widget_hold (void) { return 1; }\n"
FASTER = "int dp_widget_hold (void) { return 2; }\n"
SAMES = (
    "Spine-same: Why widget: the design is as it was\n"
    "Spine-same: 8 widget: no new claim, make validate-c at 1a2b3c4\n"
    "Spine-same: User story widget: no caller sees it\n"
)


def _base(root: Path) -> None:
    _w(root, HEADER, CONTRACT)
    _w(root, SOURCE, KERNEL)


def _header(*pages: str, text: str = RECODED) -> Callable[[Path], None]:
    """The widget's header becomes ``text``; each page gains a line."""

    def change(root: Path) -> None:
        _w(root, HEADER, text)
        for rel in pages:
            _w(root, rel, TREE[rel] + "\nOne more line.\n")

    return change


def _unchanged(r: Run) -> set[str]:
    return {p for p, s in r.states.items() if s == "unchanged"}


def _source_kept(change: Callable[[Path], None]) -> Callable[[Path], None]:
    """``change`` with the widget's source as ``main`` has it."""

    def both(root: Path) -> None:
        _w(root, SOURCE, KERNEL)
        change(root)

    return both


def _source(text: str, *pages: str, add: str = "") -> Callable[[Path], None]:
    """The widget's source becomes ``text``, its header left as it was."""

    def change(root: Path) -> None:
        _header(*pages, text=CONTRACT)(root)
        _w(root, SOURCE, text)
        if add:
            _w(root, add, "1,2\n")

    return change


@pytest.mark.parametrize(
    ("text", "evidence"),
    [(RECODED, {"Explore", "Certify"}), (REWORDED, {"Certify"})],
    ids=["code", "words"],
)
def test_a_changed_contract_that_leaves_its_pages_is_refused(
    branch: Branch, text: str, evidence: set[str]
) -> None:
    """Words ask for the pages and may claim something new, so for Certify;
    code asks for the characterization as well."""
    r = _gate(branch(_source_kept(_header(text=text)), before=_base))
    assert r.rc == 1, r.out
    assert _unchanged(r) == {"Why", "User story"} | evidence
    assert "widget why: its public header changed and no design" in r.err
    assert "widget user-story: its public header changed and no gu" in r.err
    # Control: with every file edited in the same branch it is complete.
    pages = _header(DESIGN, REPORT, GUIDE, C_BENCH, SWEEP, text=text)
    ok = _gate(branch(_source_kept(pages), before=_base))
    assert ok.rc == 0, ok.err
    assert ok.states == ALL_PRESENT


@pytest.mark.parametrize(
    "gone",
    [
        f"// {CONTRACT.splitlines()[1]}\n",
        f"/* {CONTRACT.splitlines()[1]} */\n",
        "",
    ],
    ids=["line", "block", "deleted"],
)
def test_a_declaration_commented_out_is_a_change(
    branch: Branch, gone: str
) -> None:
    lead = CONTRACT.splitlines()[0] + "\n"
    r = _gate(branch(_source_kept(_header(text=lead + gone)), before=_base))
    assert r.rc == 1, r.out
    assert _unchanged(r) == {"Why", "User story", "Explore", "Certify"}
    # Control: the header as it was, and nothing is asked.
    same = _source_kept(_header(text=CONTRACT))
    assert _gate(branch(same, before=_base)).rc == 0


def test_reworded_with_only_the_design_page_fails_its_guide(
    branch: Branch,
) -> None:
    """The first version of #3791: the header changed in comments only,
    its design page was edited, and the guide said nothing of it."""
    only = _source_kept(_header(DESIGN, REPORT, text=REWORDED))
    r = _gate(branch(only, before=_base))
    assert r.rc == 1, r.out
    assert "widget user-story: its public header changed and no gu" in r.err
    assert r.states["Why"] == "present"
    assert "widget why:" not in r.err
    # Control: the guide edited too, and the run passes.
    both = _source_kept(_header(DESIGN, GUIDE, REPORT, text=REWORDED))
    ok = _gate(branch(both, before=_base))
    assert ok.rc == 0, ok.err


def test_a_benchmark_is_shown_and_not_refused(branch: Branch) -> None:
    pages = _source_kept(_header(DESIGN, GUIDE, REPORT, text=REWORDED))
    r = _gate(branch(pages, before=_base))
    assert r.rc == 0, r.err
    assert _unchanged(r) == {"User story"}
    assert "no benchmark did" in r.cells["User story"]
    # Control: edited too, and it is not shown.
    pages = _header(DESIGN, GUIDE, REPORT, C_BENCH, text=REWORDED)
    every = _source_kept(pages)
    assert not _unchanged(_gate(branch(every, before=_base)))


def test_a_changed_kernel_asks_for_evidence_and_no_page(
    branch: Branch,
) -> None:
    """The header is as it was: performance can move and no page is asked,
    which is the accepted gap, pinned."""
    r = _gate(branch(_source(FASTER), before=_base))
    assert r.rc == 1, r.out
    assert _unchanged(r) == {"Explore", "Certify"}
    assert "widget explore: its code changed and no validator" in r.err
    assert "re-run the characterization" in r.err
    assert "widget certify: its code changed and no report" in r.err
    assert "a C test seen to fail and a limit" in r.err
    assert "the committed command you ran" in r.err
    # Control: a comment and an include in the same source ask for nothing.
    prose = "#include <math.h>\n/* A faster kernel. */\n" + KERNEL
    assert _gate(branch(_source(prose), before=_base)).rc == 0


SATISFIES = [
    ("report", REPORT, {"Explore"}),
    ("data", f"{HOME}/data/limits.csv", {"Explore"}),
    ("figure", f"{HOME}/limits.png", {"Explore", "Certify"}),
    ("script", f"{HOME}/validate.py", {"Explore", "Certify"}),
    ("validator", SWEEP, {"Certify"}),
    ("record", "native/validation/widget_sweep.csv", {"Certify"}),
    ("neighbor", "native/validation/gadget.c", {"Explore", "Certify"}),
    (
        "characterization",
        "src/doppler/sig/tests/characterization/widget/characterize.py",
        {"Certify"},
    ),
]


@pytest.mark.parametrize(
    ("rel", "left"), [c[1:] for c in SATISFIES], ids=[c[0] for c in SATISFIES]
)
def test_what_answers_for_changed_code(
    branch: Branch, rel: str, left: set[str]
) -> None:
    """Each file alone, and the rows it leaves asked. The report and the
    validator are each other's control, as the figure is the data's."""
    r = _gate(branch(_source(FASTER, add=rel), before=_base))
    assert _unchanged(r) == left, r.err
    assert r.rc == 1


@pytest.mark.parametrize(
    ("rel", "left"),
    [
        ("native/src/sig/sig_ext_widget.c", set()),
        ("native/inc/doppler/widget/widget_impl.h", {"Explore", "Certify"}),
        (HEADER, {"Why", "User story", "Explore", "Certify"}),
    ],
    ids=["binding", "private-header", "public-header"],
)
def test_which_c_file_asks_for_what(
    branch: Branch, rel: str, left: set[str]
) -> None:
    """One line of code, in each kind of file; each is the others' control."""
    r = _gate(branch(_write(rel, "int moved (void);\n")))
    assert _unchanged(r) == left, r.err


def test_one_certify_line_answers_explore_too(branch: Branch) -> None:
    line = "Spine-same: Certify widget: make validate-c at 1a2b3c4\n"
    ok = _gate(branch(_source(FASTER), before=_base, msg=CLOSES + line))
    assert ok.rc == 0, ok.err
    assert "still true: make validate-c" in ok.cells["Explore"]
    # Control: a line for Explore answers Explore alone.
    line = line.replace("Certify", "Explore")
    r = _gate(branch(_source(FASTER), before=_base, msg=CLOSES + line))
    assert r.rc == 1
    assert _unchanged(r) == {"Certify"}


def test_a_held_missing_report_is_not_asked_for_twice(branch: Branch) -> None:
    def held(root: Path) -> None:
        _base(root)
        (root / REPORT).unlink()
        _w(root, RATCHET, "widget certify/report: none yet (#2)\n")

    r = _gate(branch(_source(FASTER, SWEEP), before=held))
    assert r.rc == 0, r.err
    assert "held by" in r.cells["Certify"]
    assert "its code changed" not in r.cells["Certify"]
    # Control: with the report there, the same change is asked for it.
    c = _gate(branch(_source(FASTER, SWEEP), before=_base))
    assert "its code changed" in c.cells["Certify"]


NO_CLAIM = "Spine-same: Certify widget: no new claim, a clearer word\n"
EXEMPT = "docs/.user-docs-exempt"


def _lacks(path: str, ledger: str, line: str) -> Callable[[Path], None]:
    """``main`` without ``path``, and the list that holds the lack."""

    def before(root: Path) -> None:
        _base(root)
        if path == GUIDE:
            _w(root, GUIDE, "# Widgets\n\nNothing named.\n")
        else:
            (root / path).unlink()
        _w(root, ledger, line)

    return before


CLAIMED = [
    (
        "report",
        _lacks(REPORT, RATCHET, "widget certify/report: none yet (#2)\n"),
        (DESIGN, GUIDE),
        "certify/report",
        "Certify",
    ),
    (
        "design",
        _lacks(DESIGN, RATCHET, "widget why/design-page: none yet (#2)\n"),
        (REPORT, GUIDE),
        "why/design-page",
        "Why",
    ),
    (
        "guide",
        _lacks(GUIDE, EXEMPT, "doppler.sig.Widget guide: none yet (#2)\n"),
        (REPORT, DESIGN),
        "user-story/guide",
        "User story",
    ),
]


@pytest.mark.parametrize(
    ("before", "edits", "gap", "phase"),
    [c[1:] for c in CLAIMED],
    ids=[c[0] for c in CLAIMED],
)
def test_a_held_gap_does_not_excuse_a_new_claim(
    branch: Branch,
    before: Callable[[Path], None],
    edits: tuple[str, ...],
    gap: str,
    phase: str,
) -> None:
    """The gap is old and the claim is new (#3979)."""
    change = _source_kept(_header(*edits, text=REWORDED))
    r = _gate(branch(change, before=before))
    assert r.rc == 1, r.out
    assert f"widget {gap}: its public header changed, and a held" in r.err
    assert "cannot tell a new claim from a reworded one" in r.err
    assert "leave the sentence out of the header" in r.err
    # Controls: the header as it was, and the same gap holds; a line that
    # says nothing is new passes.
    same = _source_kept(_header(*edits, text=REFLOWED))
    assert _gate(branch(same, before=before)).rc == 0
    line = f"Spine-same: {phase} widget: no new claim, a clearer word\n"
    ok = _gate(branch(change, before=before, msg=CLOSES + line))
    assert ok.rc == 0, ok.err
    assert "no new claim, a clearer word" in ok.cells[phase]
    # Certify's line answers each of these rows: it is one question.
    ok = _gate(branch(change, before=before, msg=CLOSES + NO_CLAIM))
    assert ok.rc == 0, ok.err
    # An issue does not answer a claim: the evidence comes with it.
    line = f"Spine-skip: {phase} widget: it is being written (#7)\n"
    owed = _gate(branch(change, before=before, msg=CLOSES + line))
    assert owed.rc == 1, owed.out
    assert f"widget {gap}: its public header changed, and a held" in owed.err


def test_certifys_line_does_not_answer_for_a_page_left_alone(
    branch: Branch,
) -> None:
    """Nothing is new, and the page may still be stale."""
    change = _source_kept(_header(REPORT, GUIDE, text=REWORDED))
    r = _gate(branch(change, before=_base, msg=CLOSES + NO_CLAIM))
    assert r.rc == 1, r.out
    assert "widget why: its public header changed and no design" in r.err
    # Control: the page's own line does.
    line = "Spine-same: Why widget: the design is as it was\n"
    ok = _gate(branch(change, before=_base, msg=CLOSES + NO_CLAIM + line))
    assert ok.rc == 0, ok.err


def test_a_held_example_still_excuses_a_new_claim(branch: Branch) -> None:
    """A missing C example is no evidence for a claim, so it stays held."""
    path = "native/examples/widget_demo.c"
    line = "widget user-story/c-example: none yet (#2)\n"
    before = _lacks(path, RATCHET, line)
    every = _source_kept(_header(DESIGN, GUIDE, REPORT, text=REWORDED))
    r = _gate(branch(every, before=before))
    assert r.rc == 0, r.err
    assert r.states["User story"] == "missing"
    # Control: the same claim over a held missing report is refused.
    held = _lacks(REPORT, RATCHET, "widget certify/report: none yet (#2)\n")
    pages = _source_kept(_header(DESIGN, GUIDE, text=REWORDED))
    assert _gate(branch(pages, before=held)).rc == 1


def test_a_claim_in_words_asks_a_certified_object(branch: Branch) -> None:
    """The code is as it was; what the header promises is not."""
    change = _source_kept(_header(DESIGN, GUIDE, text=REWORDED))
    r = _gate(branch(change, before=_base))
    assert r.rc == 1, r.out
    assert _unchanged(r) == {"Certify", "User story"}  # a bench is shown
    assert "widget certify: its public header changed and no rep" in r.err
    assert "cannot tell a new claim from a reworded one" in r.err
    assert "`Spine-same: Certify widget: no new claim, <why>`" in r.err
    # Controls: the declaration passes, and an example added to the same
    # comment claims nothing.
    ok = _gate(branch(change, before=_base, msg=CLOSES + NO_CLAIM))
    assert ok.rc == 0, ok.err
    shown = CONTRACT.replace("locks.", "locks. @code f (); @endcode")
    example = _source_kept(_header(DESIGN, GUIDE, text=shown))
    assert _gate(branch(example, before=_base)).rc == 0


RAN = "Spine-same: Certify widget: make validate-c at 1a2b3c4, all pass\n"
STILL = "Spine-same: Certify widget: the report's numbers do not move\n"
LATER = "Spine-same: Certify widget: make validate-c, no new claim, a run\n"
BARE = "Spine-same: Certify widget: no new claim\n"
DOTTED = "Spine-same: Certify widget: no new claim, ...\n"
LONGER = "Spine-same: Certify widget: no new claimant, a run\n"


@pytest.mark.parametrize(
    ("line", "faster"),
    [
        (STILL, False),
        (RAN, True),
        (LATER, True),
        (BARE, False),
        (DOTTED, False),
        (LONGER, False),
    ],
    ids=["words", "words-and-code", "later", "no-why", "dots", "longer"],
)
def test_only_no_new_claim_answers_a_claim(
    branch: Branch, line: str, faster: bool
) -> None:
    """A line written for the code says nothing about the header (#4004)."""
    words = _source_kept(_header(DESIGN, GUIDE, text=REWORDED))

    def change(root: Path) -> None:
        words(root)
        if faster:
            _w(root, SOURCE, FASTER)

    r = _gate(branch(change, before=_base, msg=CLOSES + line))
    assert r.rc == 1, r.out
    assert r.states["Certify"] == "unchanged"
    assert "not start with 'no new claim' and then say why" in r.err
    # Controls: the words answer it, alone or beside that line in either
    # order; and the line still answers for code with no claim beside it.
    for said in (NO_CLAIM, line + NO_CLAIM, NO_CLAIM + line):
        ok = _gate(branch(change, before=_base, msg=CLOSES + said))
        assert ok.rc == 0, ok.err
        assert "no new claim, a clearer word" in ok.cells["Certify"]
    ok = _gate(branch(_source(FASTER), before=_base, msg=CLOSES + line))
    assert ok.rc == 0, ok.err


def test_a_held_gap_is_not_answered_by_a_line_for_code(
    branch: Branch,
) -> None:
    """The same, where the object never had a report."""
    held = _lacks(REPORT, RATCHET, "widget certify/report: none yet (#2)\n")
    change = _source_kept(_header(DESIGN, GUIDE, text=REWORDED))
    r = _gate(branch(change, before=held, msg=CLOSES + STILL))
    assert r.rc == 1, r.out
    assert "widget certify/report: its public header changed" in r.err
    # Control: with the words beside it, the gap is held.
    ok = _gate(branch(change, before=held, msg=CLOSES + STILL + NO_CLAIM))
    assert ok.rc == 0, ok.err


GAUGE = "src/doppler/sig/tests/validation/gauge/results.md"
HELD_AT = "Widget: the seed is dropped, in any blocks"
OF_GADGET = "Gadget: the seed is dropped, in any blocks"
MEASURED = (
    "# gauge — validation report\n\n## 3. Review\n\n| PASS | not a limit |\n\n"
    f"## 4. Limits\n\n| verdict | claim |\n|---|---|\n| PASS | {HELD_AT} |\n"
    "| PASS | Widget: and another | C test |\n"
    f"| PASS | {OF_GADGET} |\n\n## 5. Summary\n\n"
    "`Widget` is measured here.\n"
)
IN_GAUGE = f"Spine-same: Certify widget: certified in gauge, {HELD_AT}\n"


def _measured(
    text: str = MEASURED, on_main: str = ""
) -> tuple[Callable[[Path], None], Callable[[Path], None]]:
    """A new claim, and the one report that measures it for several."""
    held = _lacks(REPORT, RATCHET, "widget certify/report: none yet (#2)\n")
    words = _source_kept(_header(DESIGN, GUIDE, text=REWORDED))

    def before(root: Path) -> None:
        held(root)
        _w(root, GAUGE, on_main or "# gauge — validation report\n")

    def change(root: Path) -> None:
        words(root)
        _w(root, GAUGE, text)

    return before, change


def test_a_claim_certified_in_one_report_for_several(branch: Branch) -> None:
    before, change = _measured()
    ok = _gate(branch(change, before=before, msg=CLOSES + IN_GAUGE))
    assert ok.rc == 0, ok.err
    # The gap is as it was: this answers the claim, not the missing report.
    assert ok.states["Certify"] == "missing"
    assert "held by" in ok.cells["Certify"]
    assert f"certified in gauge, {HELD_AT}" in ok.cells["Certify"]
    # A limit whose report also says what holds it is found by its claim.
    line = IN_GAUGE.replace(HELD_AT, "Widget: and another")
    assert _gate(branch(change, before=before, msg=CLOSES + line)).rc == 0
    # Control: the same branch without the line.
    r = _gate(branch(change, before=before))
    assert "a held gap does not excuse a new claim" in r.err


@pytest.mark.parametrize(
    "heading",
    ["Limits -- the certified envelope", "Limits — the certified envelope"],
)
def test_a_limits_heading_may_say_more(branch: Branch, heading: str) -> None:
    """Most reports write words after "Limits"; their limits count too."""
    text = MEASURED.replace("## 4. Limits\n", f"## 4. {heading}\n")
    assert text != MEASURED
    before, change = _measured(text)
    ok = _gate(branch(change, before=before, msg=CLOSES + IN_GAUGE))
    assert ok.rc == 0, ok.err
    # Control: a claim outside that section is still no limit.
    line = "Spine-same: Certify widget: certified in gauge, not a limit\n"
    r = _gate(branch(change, before=before, msg=CLOSES + line))
    assert "has no limit 'not a limit'" in r.err


@pytest.mark.parametrize(
    ("text", "on_main", "line", "lacks"),
    [
        (MEASURED, MEASURED, IN_GAUGE, "the branch does not change"),
        (
            MEASURED.replace("`Widget` is", "A Widget is"),
            "",
            IN_GAUGE,
            "does not name widget",
        ),
        (
            MEASURED,
            "",
            IN_GAUGE.replace("dropped", "kept"),
            "has no limit 'Widget: the seed is kept, in any blocks'",
        ),
        (
            MEASURED,
            "",
            "Spine-same: Certify widget: certified in gauge, not a limit\n",
            "has no limit 'not a limit'",
        ),
        (
            MEASURED,
            "",
            IN_GAUGE.replace("gauge", "gage"),
            "there is no report `gage`",
        ),
        (
            MEASURED,
            "",
            "Spine-same: Certify widget: certified in gauge\n",
            "the form is `certified in <report>, <the limit's name>`",
        ),
        (
            MEASURED,
            "",
            IN_GAUGE.replace(HELD_AT, OF_GADGET),
            f"the limit '{OF_GADGET}' does not name widget",
        ),
    ],
    ids=[
        "unchanged",
        "unnamed",
        "no-limit",
        "section",
        "report",
        "form",
        "another-object",
    ],
)
def test_what_a_certified_in_line_lacks_is_said(
    branch: Branch, text: str, on_main: str, line: str, lacks: str
) -> None:
    before, change = _measured(text, on_main)
    r = _gate(branch(change, before=before, msg=CLOSES + line))
    assert r.rc == 1, r.out
    assert "Spine-same certify widget: " in r.err
    assert lacks in r.err
    assert "a held gap does not excuse a new claim" in r.err


@pytest.mark.parametrize(
    ("on_main", "passes"),
    [
        (MEASURED, False),
        (MEASURED.replace("`Widget` is", "A Widget is"), False),
        (MEASURED.replace(f"| PASS | {HELD_AT} |\n", ""), True),
    ],
    ids=["both-old", "named-now", "limit-now"],
)
def test_an_old_limit_does_not_certify_a_new_claim(
    branch: Branch, on_main: str, passes: bool
) -> None:
    """The report changed; what matters is what the change brought."""
    before, change = _measured(MEASURED + "\nOne more line.\n", on_main)
    r = _gate(branch(change, before=before, msg=CLOSES + IN_GAUGE))
    assert (r.rc == 0) is passes, r.err
    assert ("had that limit before this branch" in r.err) is not passes


def test_certified_in_answers_certify_alone(branch: Branch) -> None:
    """The claim is new, so the pages and the sweep are still asked for."""
    before = _lacks(DESIGN, RATCHET, "widget why/design-page: none (#2)\n")

    def change(root: Path) -> None:
        _header(GUIDE)(root)
        _w(root, GAUGE, MEASURED)

    r = _gate(branch(change, before=before, msg=CLOSES + IN_GAUGE))
    assert r.rc == 1, r.out
    assert "widget why/design-page: its public header changed" in r.err
    assert "widget explore: its code changed" in r.err
    assert "widget certify" not in r.err
    # Control: with each given, it passes.
    ran = "Spine-same: Explore widget: make validate-c at 1a2b3c4\n"

    def whole(root: Path) -> None:
        change(root)
        _w(root, DESIGN, TREE[DESIGN])
        _w(root, RATCHET, "")

    ok = _gate(branch(whole, before=before, msg=CLOSES + IN_GAUGE + ran))
    assert ok.rc == 0, ok.err


def test_a_skip_answers_changed_code_and_no_claim(branch: Branch) -> None:
    """An issue owns the evidence for a faster kernel, not for a promise."""
    line = (
        "Spine-skip: Certify widget: the sweep takes a week (#7)\n"
        "Spine-skip: Explore widget: the sweep takes a week (#7)\n"
    )
    words = _source_kept(_header(DESIGN, GUIDE, text=REWORDED))

    def both(root: Path) -> None:
        words(root)
        _w(root, SOURCE, FASTER)

    for change in (words, both):
        r = _gate(branch(change, before=_base, msg=CLOSES + line))
        assert r.rc == 1, r.out
        assert r.states["Certify"] == "unchanged"
        assert "A Spine-skip does not answer it" in r.err
    # Asked for both reasons, the skip still answers the other row.
    assert r.states["Explore"] == "skipped"
    # Control: the same lines answer the same kernel with no claim beside it.
    ok = _gate(branch(_source(FASTER), before=_base, msg=CLOSES + line))
    assert ok.rc == 0, ok.err
    assert ok.states["Certify"] == "skipped"


def test_a_skip_covers_a_page_left_alone(branch: Branch) -> None:
    """Work owed later: the row reads skipped and names the issue."""
    line = "Spine-skip: Why widget: the page is being redrawn (#7)\n"
    change = _source_kept(_header(GUIDE, REPORT, text=REWORDED))
    ok = _gate(branch(change, before=_base, msg=CLOSES + line))
    assert ok.rc == 0, ok.err
    assert ok.states["Why"] == "skipped"
    assert "(#7)" in ok.cells["Why"]
    # Control: the same branch without the line is refused.
    r = _gate(branch(change, before=_base))
    assert r.rc == 1
    assert _unchanged(r) >= {"Why"}


def test_a_contract_that_says_the_same_asks_for_nothing(
    branch: Branch,
) -> None:
    """Reflowed, reformatted, and one more include: the same contract."""
    same = _source_kept(_header(text=REFLOWED))
    r = _gate(branch(same, before=_base))
    assert r.rc == 0, r.err
    assert r.states == ALL_PRESENT
    # Control: the same reflowed header with one word changed is refused.
    word = REFLOWED.replace("Holds", "Drops")
    other = _source_kept(_header(text=word))
    assert _gate(branch(other, before=_base)).rc == 1


def test_a_page_declared_still_true_passes(branch: Branch) -> None:
    r = _gate(branch(_header(), msg=f"{CLOSES}\n{SAMES}"))
    assert r.rc == 0, r.err
    assert r.states == ALL_PRESENT
    assert "still true: no caller sees it" in r.cells["User story"]
    # Control: one declaration short, that row alone is refused.
    short = SAMES.replace("Spine-same: Why", "Refs: Why")
    c = _gate(branch(_header(), msg=f"{CLOSES}\n{short}"))
    assert {p for p, s in c.states.items() if s == "unchanged"} == {"Why"}
    assert c.rc == 1


BAD_SAME = [
    ("no-reason", "Spine-same: Why widget:", "malformed"),
    ("lower-case", "spine-same: Why widget: as it was", "malformed"),
    ("unknown-object", "Spine-same: Why gadget: as it was", "no object"),
    ("unknown-phase", "Spine-same: Ship widget: as it was", "no phase"),
    ("phase-not-asked", "Spine-same: Pin widget: as it was", "answer for a"),
]


@pytest.mark.parametrize(
    ("line", "word"), [c[1:] for c in BAD_SAME], ids=[c[0] for c in BAD_SAME]
)
def test_a_bad_same_is_an_error(branch: Branch, line: str, word: str) -> None:
    pages = _header(DESIGN, GUIDE, SWEEP, REPORT)
    r = _gate(branch(pages, msg=f"{CLOSES}\n{line}\n"))
    assert r.rc == 1, r.out
    assert word in r.err
    # Control: the same branch without the line passes.
    assert _gate(branch(pages)).rc == 0


def test_a_same_for_a_header_the_branch_leaves_alone_is_an_error(
    branch: Branch,
) -> None:
    msg = f"{CLOSES}\nSpine-same: Why widget: as it was\n"
    r = _gate(branch(msg=msg))  # The fixture edits the source only.
    assert r.rc == 1
    assert "does not change its public header" in r.err
    # Control: with the header changed, the same line is accepted.
    ok = _gate(branch(_header(GUIDE, SWEEP, REPORT), msg=msg))
    assert ok.rc == 0, ok.err


# ── A new object lands with its evidence (#3990) ────────────────────────

SHARED = "src/doppler/sig/tests/validation/shared/results.md"
WIDGETS_OWN = [
    rel for rel in TREE if "widget" in rel or rel in ("modules/sig.toml", LOG)
]


def _absent(root: Path) -> None:
    """``main`` before the widget: none of its files."""
    for rel in WIDGETS_OWN:
        (root / rel).unlink()


def _arrives(
    *without: str, also: dict[str, str] | None = None
) -> Callable[[Path], None]:
    """The branch adds the widget, all but ``without``."""

    def change(root: Path) -> None:
        for rel in WIDGETS_OWN:
            if rel not in without:
                _w(root, rel, TREE[rel])
        for rel, text in (also or {}).items():
            _w(root, rel, text)

    return change


#: (the file it lacks, its gap, the phase, the list that would hold it, how).
OWED = [
    (DESIGN, "why/design-page", "Why", RATCHET, "widget why/design-page"),
    (REPORT, "certify/report", "Certify", RATCHET, "widget certify/report"),
    (
        GUIDE,
        "user-story/guide",
        "User story",
        EXEMPT,
        "doppler.sig.Widget guide",
    ),
]


@pytest.mark.parametrize(
    ("lacks", "gap", "phase", "ledger", "entry"),
    OWED,
    ids=["design", "report", "guide"],
)
def test_a_new_object_lands_with_all_three(
    branch: Branch, lacks: str, gap: str, phase: str, ledger: str, entry: str
) -> None:
    """Declared, recorded and refused: the evidence comes with it."""
    line = {ledger: f"{entry}: later (#7)\n"}
    msg = f"{CLOSES}\nSpine-skip: {phase} widget: later (#7)\n"
    for also, said in (({}, CLOSES), (line, msg)):
        change = _arrives(lacks, also=also)
        r = _gate(branch(change, before=_absent, msg=said))
        assert r.rc == 1, r.out
        assert f"widget {gap}:" in r.err
        assert "widget is new on this branch" in r.err
        assert "is stale" not in r.err
        assert r.err.count("widget is new") == 1
    # Controls: with all three it lands; and the same gap, declared the same
    # way, passes for an object main already has.
    ok = _gate(branch(_arrives(), before=_absent))
    assert ok.rc == 0, ok.err
    assert ok.states == ALL_PRESENT
    if ledger == RATCHET:
        held = _arrives(lacks, also=line)
        old = _gate(branch(held, msg=msg, before=_rm(lacks)))
        assert old.rc == 0, old.err


def test_a_new_object_may_still_declare_its_sweep(branch: Branch) -> None:
    change = _arrives(SWEEP, also={RATCHET: LINE})
    ok = _gate(branch(change, before=_absent, msg=f"{CLOSES}\n{SKIP}\n"))
    assert ok.rc == 0, ok.err
    assert ok.states["Explore"] == "skipped"
    # Control: undeclared, it is refused as for any object.
    assert _gate(branch(_arrives(SWEEP), before=_absent)).rc == 1


def test_a_new_object_with_no_class_owes_no_guide(branch: Branch) -> None:
    """There is no name for a guide page to give."""

    def private(root: Path) -> None:
        _arrives(GUIDE)(root)
        _private(imported=True)(root)
        _w(root, DESIGN, "# Widget\n\nWhy `widget_core` is as it is.\n")

    r = _gate(branch(private, before=_absent))
    assert r.rc == 0, r.err
    # Control: the same tree with a public class owes one.
    public = _gate(branch(_arrives(GUIDE), before=_absent))
    assert "widget user-story/guide:" in public.err


@pytest.mark.parametrize(
    ("says", "on_main", "counts"),
    [
        ("`Widget` meets its bound.", False, True),
        ("`widget_core.h` meets its bound.", False, True),
        ("`dp_widget_hold()` meets its bound.", False, True),
        ("`Widgets` and `dp_widgetry_run()` do.", False, False),
        ("A Widget in prose does.", False, False),
        ("`Widget` meets its bound.", True, False),
    ],
    ids=["class", "header", "symbol", "part-of-a-word", "prose", "untouched"],
)
def test_a_report_of_a_shared_name_lifts_the_refusal(
    branch: Branch, says: str, on_main: bool, counts: bool
) -> None:
    """It stands in for a declaration (#3989), and is itself declared."""
    text = f"# shared — validation report\n\n{says}\n"
    line = "widget certify/report: in the shared one (#3989)\n"
    msg = f"{CLOSES}\nSpine-skip: Certify widget: in the shared one (#3989)\n"

    def before(root: Path) -> None:
        _absent(root)
        if on_main:
            _w(root, SHARED, text)

    change = _arrives(REPORT, also={SHARED: text, RATCHET: line})
    r = _gate(branch(change, before=before, msg=msg))
    assert ("widget is new on this branch" not in r.err) is counts, r.err
    assert (r.rc == 0) is counts, r.err
    # Control: undeclared, the gap is refused whatever the report says.
    bare = _arrives(REPORT, also={SHARED: text})
    assert _gate(branch(bare, before=before)).rc == 1


GADGET = '[%s]\nclass_name = "%s"\nserializable = "true"\n' + "".join(
    f'\n[[%s.methods]]\nname = "m{i}"\nsingle = true\n' for i in range(6)
)
CONTENT = "".join(f"int gadget_{i} (void);\n" for i in range(20))


def _toml(name: str) -> str:
    return GADGET.replace("%s", name)


def _renamed_manifest(root: Path) -> None:
    (root / "objects/gadget.toml").unlink()
    _w(root, "objects/gizmo.toml", _toml("gizmo"))


def _renamed_header(root: Path) -> None:
    (root / "objects/gadget.toml").unlink()
    _w(root, "objects/gizmo.toml", "[gizmo]\nname = 'all other text'\n")
    old = root / "native/inc/doppler/gadget/gadget_core.h"
    _w(root, "native/inc/doppler/gizmo/gizmo_core.h", old.read_text("utf-8"))
    old.unlink()


def _replaced(root: Path) -> None:
    (root / "objects/gadget.toml").unlink()
    _w(root, "objects/gizmo.toml", "[gizmo]\nname = 'all other text'\n")


def _moved(root: Path) -> None:
    (root / "objects/gadget.toml").unlink()
    _w(root, "objects/more/gadgets.toml", _toml("gadget"))


def _copied_and_moved(root: Path) -> None:
    """Git pairs gadget's file with the copy, and gadget is still there."""
    (root / "objects/spare.toml").unlink()
    (root / "objects/gadget.toml").unlink()
    _w(root, "just-makeit.toml", "[project]\n\n" + _toml("gadget"))
    _w(root, "objects/gizmo.toml", _toml("gizmo"))


@pytest.mark.parametrize(
    ("change", "names", "new"),
    [
        (_write("objects/gizmo.toml", _toml("gizmo")), {"gizmo"}, {"gizmo"}),
        (_renamed_manifest, {"gizmo"}, set()),
        (_renamed_header, {"gizmo"}, set()),
        (_replaced, {"gizmo"}, {"gizmo"}),
        (_moved, {"gadget"}, set()),
        (_copied_and_moved, {"gadget", "gizmo"}, {"gizmo"}),
    ],
    ids=[
        "copied",
        "renamed",
        "renamed-header",
        "replaced",
        "moved",
        "copied-and-moved",
    ],
)
def test_what_counts_as_a_new_object(
    spine: ModuleType,
    tmp_path: Path,
    change: Callable[[Path], None],
    names: set[str],
    new: set[str],
) -> None:
    """A copy, with nothing removed, is new; a rename or a move is not."""
    _w(tmp_path, "just-makeit.toml", "[project]\n")
    _w(tmp_path, "objects/spare.toml", "[spare]\nkind = 'nothing alike'\n")
    _w(tmp_path, "objects/gadget.toml", _toml("gadget"))
    _w(tmp_path, "native/inc/doppler/gadget/gadget_core.h", CONTENT)
    _git(tmp_path, "init", "-q", "-b", "main")
    _git(tmp_path, "add", "-A")
    _git(tmp_path, "commit", "-q", "-m", "chore: gadget")
    base = _git(tmp_path, "rev-parse", "HEAD")
    change(tmp_path)
    _git(tmp_path, "add", "-A")
    _git(tmp_path, "commit", "-q", "-m", "feat: the change")
    assert spine.arrivals(tmp_path, base, names) == new
    # Control: an object that was there and stayed is never new.
    assert spine.arrivals(tmp_path, base, {"gadget"}) == set()


def test_c_that_belongs_to_no_object_is_listed(
    branch: Branch, complete: Run
) -> None:
    stray = "native/src/loose/loose_core.c"
    r = _gate(branch(_write(stray, "int loose;\n")))
    assert r.rc == 0, r.err
    assert f"- `{stray}`" in r.out
    assert "belongs to no object" not in complete.out


# ── The pieces, on their own ────────────────────────────────────────────


@pytest.fixture
def spine(monkeypatch: pytest.MonkeyPatch) -> ModuleType:
    """The script as a module, with scripts/ importable as when it runs."""
    monkeypatch.syspath_prepend(str(SCRIPTS))
    spec = importlib.util.spec_from_file_location("_t_check_spine", SCRIPT)
    assert spec is not None
    assert spec.loader is not None
    mod = importlib.util.module_from_spec(spec)
    sys.modules[spec.name] = mod
    spec.loader.exec_module(mod)
    return mod


TOUCHES = [
    ("native/inc/doppler/mpsk_receiver/mpsk_receiver_core.h", "mpsk_receiver"),
    ("native/src/fir/fir_core.c", "fir"),
    ("native/tests/fir/test_fir_symbols.c", "fir"),
    ("native/benchmarks/fir/bench_fir_core.c", "fir"),
    ("objects/fir.toml", "fir"),
    ("native/validation/mpsk_receiver_ber.c", "mpsk_receiver"),
    ("native/src/filter/filter_ext_fir.c", "fir"),
    ("src/doppler/filter/benchmarks/bench_fir.py", "fir"),
    ("src/doppler/filter/tests/validation/fir/results.md", "fir"),
]

#: Paths that are no object's: a primitive's validator (`mpsk` is a header
#: directory, not a component), a module's own files, and a page.
TOUCHES_NOTHING = [
    "native/validation/mpsk_soft.c",
    "modules/filter.toml",
    "src/doppler/filter/__init__.py",
    "docs/design/fir.md",
    "objects/README.md",
]


FIELD = "typedef struct\n{\n  /** %s */\n  int n;\n} dp_widget_state_t;\n"
WHOLE = "/** Treat all\n * fields as internal (use the getters). */\n" + FIELD
STATIC = "/** %s */\nstatic inline int\nf (void)\n{\n  return 1;\n}\n"
PUBLIC = "/** %s */\nint f (void);\n"
#: (a header, what it said, what it says, whether that may be a claim).
CLAIM_CASES = [
    ("field", FIELD, "Internal: a cache.", "Internal: two.", False),
    ("field-public", FIELD, "The count.", "The count, at most 8.", True),
    ("all-internal", WHOLE, "The count.", "The count, at most 8.", False),
    ("static", STATIC, "Internal: a.", "Internal: b.", False),
    ("static-plain", STATIC, "Returns 1.", "Returns 2.", True),
    ("function", PUBLIC, "Internal: once.", "Internal: twice.", True),
    ("brief", PUBLIC, "@brief Internal: 1.", "@brief Internal: 2.", True),
    ("example", PUBLIC, "It.", "It. @code f (); @endcode", False),
    ("see", PUBLIC, "It.", "It.\n *\n * @see dp_other()\n", False),
    (
        "after-see",
        PUBLIC,
        "@see a()\n *\n * It.",
        "@see a()\n *\n * No.",
        True,
    ),
    ("issue", PUBLIC, "It.", "It (doppler#12).", False),
    ("bound", PUBLIC, "For n < 8.", "For n <= 8.", True),
    ("sign", PUBLIC, "At 3 dB.", "At -3 dB.", True),
    ("interval", PUBLIC, "In [0, 1).", "In [0, 1].", True),
    ("rewrap", PUBLIC, "It holds it.", "It\n * holds\n * it.", False),
]


@pytest.mark.parametrize(
    ("header", "was", "now", "claim"),
    [c[1:] for c in CLAIM_CASES],
    ids=[c[0] for c in CLAIM_CASES],
)
def test_what_structure_can_tell_is_no_claim(
    spine: ModuleType, header: str, was: str, now: str, claim: bool
) -> None:
    """Each case sits beside its control: the same edit where it counts."""
    changed = spine.claims(header % was) != spine.claims(header % now)
    assert changed is claim


def _macro(text: str) -> str:
    """``text`` as the body of a macro: a backslash ends every line."""
    lines = ["#define DECLARE(name)", *text.splitlines()]
    return "".join(f"{ln:<70}\\\n" for ln in lines[:-1]) + lines[-1] + "\n"


@pytest.mark.parametrize(
    ("header", "was", "now", "claim"),
    [c[1:] for c in CLAIM_CASES],
    ids=[c[0] for c in CLAIM_CASES],
)
def test_a_macros_comments_read_as_any_other(
    spine: ModuleType, header: str, was: str, now: str, claim: bool
) -> None:
    """The backslash that ends each line is no text and hides none."""
    old, new = _macro(header % was), _macro(header % now)
    assert (spine.claims(old) != spine.claims(new)) is claim


def test_an_internal_fields_declaration_counts(spine: ModuleType) -> None:
    """Only its comment is skipped: the struct a caller holds has grown."""
    before = "struct s\n{\n  int a;\n};\n"
    grown = before.replace("};", "  /** Internal: a cache. */\n  int b;\n};")
    assert spine.claims(before) != spine.claims(grown)
    # Control: the comment alone, over a field that was there.
    bare = before.replace("};", "  int b;\n};")
    assert spine.claims(bare) == spine.claims(grown)


def test_a_path_is_attributed_to_its_object(spine: ModuleType) -> None:
    objects = ["fir", "mpsk_receiver"]
    names = {"fir", "mpsk", "mpsk_receiver"}
    for path, obj in TOUCHES:
        assert spine.touched([path], objects, names, {}) == {obj}, path
    # Control: the same function answers nothing for a path that is not
    # an object's, so the positives above are not an always-true.
    for path in TOUCHES_NOTHING:
        assert spine.touched([path], objects, names, {}) == set(), path


def test_a_core_belongs_to_the_object_that_wraps_it(spine: ModuleType) -> None:
    """The real headers: a wrapper's state type is a typedef of the core's."""
    from just_makeit import components, load_manifest

    objects = sorted(components(load_manifest(REPO)))
    wraps = spine.wrappers(REPO, objects)
    names = {*objects, "resamp", "hbdecim", "detection"}
    for path, obj in [
        (
            "src/doppler/resample/tests/validation/resamp/results.md",
            "Resampler",
        ),
        ("native/validation/hbdecim_r2c_x.c", "HalfbandDecimatorR2C"),
        ("native/src/resamp/resamp_core.c", "Resampler"),
        ("native/src/hbdecim/hbdecim_core.c", "HalfbandDecimator"),
        ("native/src/hbdecim/hbdecim_r2c_core.c", "HalfbandDecimatorR2C"),
    ]:
        assert spine.touched([path], objects, names, wraps) == {obj}, path
        # Control: without the map the path is dropped, as it was (#3974).
        assert spine.touched([path], objects, names, {}) == set(), path
    # Not wrappers: each has a struct of its own and holds the core in it,
    # though its `depends_on` is that core and nothing else.
    assert not {"doppler_channel", "syncword"} & set(wraps.values())
    assert {"doppler_channel", "syncword"} <= set(objects)
    path = "native/src/detection/detection_core.c"
    assert spine.touched([path], objects, names, wraps) == set()


def _wrapped(*evidence: str) -> Callable[[Path], None]:
    """``widget`` as an adapter over a core, ``wcore``, that is no object.

    The widget's own report and validator go; each path in ``evidence`` is
    written under the core's name, and the log links the core's report.
    """

    def change(root: Path) -> None:
        _w(root, HEADER, "typedef wcore_state_t dp_widget_state_t;\n")
        _w(root, "native/inc/doppler/wcore/wcore_core.h", CONTRACT)
        _w(root, CORE, KERNEL)
        (root / REPORT).unlink()
        (root / SWEEP).unlink()
        _w(root, LOG, TREE[LOG].replace(REPORT, CORE_REPORT))
        for rel in evidence:
            _w(root, rel, "measured\n")

    return change


CORE = "native/src/wcore/wcore_core.c"
CORE_SWEEP = "native/validation/wcore_sweep.c"
CORE_REPORT = REPORT.replace("/widget/", "/wcore/")
HELD = (
    "widget explore/sweep: predates (#2)\n"
    "widget certify/report: predates (#2)\n"
)


def _core(text: str, *also: str) -> Callable[[Path], None]:
    """The core's source becomes ``text``; each file gains a line."""

    def change(root: Path) -> None:
        _w(root, SOURCE, TREE[SOURCE])
        _w(root, CORE, text)
        for rel in also:
            _w(root, rel, "measured again\n")

    return change


def test_a_wrapped_cores_evidence_is_its_objects(branch: Branch) -> None:
    """A report filed under the core's name answers for the object, and a
    changed core asks for it (#3979)."""
    before = _wrapped(CORE_REPORT, CORE_SWEEP)
    r = _gate(branch(_core(FASTER), before=before))
    assert r.rc == 1, r.out
    assert _unchanged(r) == {"Explore", "Certify"}
    assert CORE_REPORT in r.cells["Certify"]
    assert CORE_SWEEP in r.cells["Explore"]
    # Control: each file edited answers its own row.
    for rel, left in [(CORE_REPORT, {"Explore"}), (CORE_SWEEP, {"Certify"})]:
        one = _gate(branch(_core(FASTER, rel), before=before))
        assert _unchanged(one) == left, one.err
    both = _core(FASTER, CORE_REPORT, CORE_SWEEP)
    ok = _gate(branch(both, before=before))
    assert ok.rc == 0, ok.err
    assert ok.states == ALL_PRESENT


def test_a_held_gap_whose_evidence_exists_is_stale(branch: Branch) -> None:
    """`Resampler certify/report` was held while `resamp` was certified."""

    def held(*evidence: str) -> Callable[[Path], None]:
        def change(root: Path) -> None:
            _wrapped(*evidence)(root)
            _w(root, RATCHET, HELD)

        return change

    r = _gate(branch(before=held(CORE_REPORT, CORE_SWEEP)))
    assert r.rc == 1
    assert "'widget certify/report' is stale" in r.err
    assert "'widget explore/sweep' is stale" in r.err
    # Control: with nothing under either name the same two lines hold.
    ok = _gate(branch(before=held()))
    assert ok.rc == 0, ok.err
    assert "stale" not in ok.err


def test_the_real_card_and_the_checkers_agree(spine: ModuleType) -> None:
    _principles, phases = spine.read_card(REPO)
    assert spine.card_errors(phases) == []
    assert [p.number for p in phases] == list(range(1, 11))
    # Control: one more row, and the same call reports it.
    extra = [*phases, spine.Phase(11, "Retire", "review only")]
    assert len(spine.card_errors(extra)) == 1
