"""A gate never judges main's commits as the branch's because a ref is old.

``scripts/_gitbase.py``'s :func:`branch_base` is the one answer to "which
commits are this branch's" for the gates that judge them (issue-link-check,
changelog-check). In a clone whose ``origin/main`` is older than the main the
branch sits on, ``merge-base..HEAD`` also holds main's newer commits; a bare
``Refs #N`` passed because their ``Closes`` lines were in range (#3912).

Each case builds a real clone: an upstream with a ``main``, cloned so the
clone has ``origin/main`` and reflogs, as a developer's clone does.
"""

from __future__ import annotations

import importlib.util
import os
import subprocess
import sys
from typing import TYPE_CHECKING

import pytest

from doppler.tests._platform import skip_without_posix_shell
from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from pathlib import Path
    from types import ModuleType

REPO = repo_root(__file__)
GITBASE = REPO / "scripts" / "_gitbase.py"
ISSUE_LINK = REPO / "scripts" / "issue-link-check.sh"


@pytest.fixture(scope="module")
def gb() -> ModuleType:
    """scripts/_gitbase.py, loaded as a module."""
    spec = importlib.util.spec_from_file_location("_gitbase", GITBASE)
    assert spec is not None and spec.loader is not None
    mod = importlib.util.module_from_spec(spec)
    sys.modules[spec.name] = mod
    spec.loader.exec_module(mod)
    return mod


def git(repo: Path, *args: str) -> str:
    r = subprocess.run(
        ["git", *args],
        cwd=repo,
        capture_output=True,
        text=True,
        env={
            **os.environ,
            "GIT_CONFIG_GLOBAL": os.devnull,
            "GIT_CONFIG_NOSYSTEM": "1",
        },
    )
    assert r.returncode == 0, r.stderr
    return r.stdout.strip()


def commit(repo: Path, path: str, msg: str) -> str:
    """Write `path` (under src/, which the gates count as code) and commit."""
    f = repo / path
    f.parent.mkdir(parents=True, exist_ok=True)
    f.write_text(f"{msg}\n", encoding="utf-8")
    git(repo, "add", "-A")
    git(repo, "commit", "-q", "--no-verify", "-m", msg)
    return git(repo, "rev-parse", "HEAD")


def configure(repo: Path) -> None:
    git(repo, "config", "user.email", "t@example.com")
    git(repo, "config", "user.name", "t")
    git(repo, "config", "core.logAllRefUpdates", "true")


@pytest.fixture
def clone(tmp_path: Path) -> tuple[Path, Path, str]:
    """An upstream with three main commits, and a clone of it.

    Returns the upstream, the clone, and main's third commit, which is the
    clone's ``origin/main``.
    """
    up = tmp_path / "up"
    up.mkdir()
    git(up, "init", "-q", "-b", "main")
    configure(up)
    commit(up, "src/a.c", "feat: one\n\nCloses #1")
    commit(up, "src/a.c", "feat: two\n\nCloses #2")
    m3 = commit(up, "src/a.c", "feat: three\n\nCloses #3")
    work = tmp_path / "work"
    git(tmp_path, "clone", "-q", str(up), str(work))
    configure(work)
    return up, work, m3


def newer_main(up: Path) -> str:
    """Two more main commits upstream, each closing an issue; the newest."""
    commit(up, "src/b.c", "feat: four\n\nCloses #4")
    return commit(up, "src/b.c", "feat: five\n\nCloses #5")


def issue_link(work: Path, **env: str) -> subprocess.CompletedProcess[str]:
    """Run the shell gate in `work`. On Windows this skips the test, so make
    every assertion that does not need the script before calling it."""
    skip_without_posix_shell("scripts/issue-link-check.sh")
    return subprocess.run(
        ["bash", str(ISSUE_LINK)],
        cwd=work,
        capture_output=True,
        text=True,
        env={
            **os.environ,
            "ISSUE_BASE": "origin/main",
            "PY3": sys.executable,
            **env,
        },
    )


def test_a_fresh_branch_is_measured_from_the_ref_and_says_so(
    gb: ModuleType, clone: tuple[Path, Path, str]
) -> None:
    _, work, m3 = clone
    git(work, "switch", "-q", "-c", "feat", "origin/main")
    commit(work, "src/c.c", "feat: mine\n\nCloses #9")
    found = gb.branch_base(work, "origin/main")
    assert found.base == m3
    assert found.commits == 1
    assert found.describe().startswith(f"measured from origin/main = {m3[:9]}")


def test_an_old_ref_under_a_branch_made_on_a_newer_main_is_refused(
    gb: ModuleType, clone: tuple[Path, Path, str]
) -> None:
    """#3912's case, and its sabotage: the clone fetched main at five and
    made the branch there; its origin/main is then back at three. The two
    commits between are main's, not the branch's."""
    up, work, m3 = clone
    m5 = newer_main(up)
    git(work, "fetch", "-q")
    git(work, "switch", "-q", "-c", "feat", "origin/main")
    commit(work, "src/c.c", "feat: mine\n\nRefs #9")
    git(work, "update-ref", "refs/remotes/origin/main", m3)
    with pytest.raises(gb.StaleBaseError, match="the 2 commit"):
        gb.branch_base(work, "origin/main", "CHANGELOG_BASE")
    with pytest.raises(gb.StaleBaseError, match=f"CHANGELOG_BASE={m5[:12]}"):
        gb.branch_base(work, "origin/main", "CHANGELOG_BASE")


def test_the_bare_refs_branch_is_red_with_the_reason_not_green(
    clone: tuple[Path, Path, str],
) -> None:
    """The gate end to end: the same bare ``Refs`` that main's Closes lines
    let through is now refused, saying why."""
    up, work, m3 = clone
    newer_main(up)
    git(work, "fetch", "-q")
    git(work, "switch", "-q", "-c", "feat", "origin/main")
    commit(work, "src/c.c", "feat: mine\n\nRefs #9")
    git(work, "update-ref", "refs/remotes/origin/main", m3)
    r = issue_link(work)
    assert r.returncode == 1, r.stdout + r.stderr
    assert "where this branch was created from origin/main" in r.stderr


def test_with_a_current_ref_the_bare_refs_branch_fails_as_it_always_did(
    clone: tuple[Path, Path, str],
) -> None:
    _, work, _ = clone
    git(work, "switch", "-q", "-c", "feat", "origin/main")
    commit(work, "src/c.c", "feat: mine\n\nRefs #9")
    r = issue_link(work)
    assert r.returncode == 1, r.stdout + r.stderr
    assert "measured from origin/main" in r.stderr
    assert "1 commit(s) on this branch" in r.stderr


def test_a_branch_rebased_onto_a_newer_origin_main_is_refused(
    gb: ModuleType, clone: tuple[Path, Path, str]
) -> None:
    """Rebased onto origin/main at five; origin/main is then back at three.
    The rebase's start entry names origin/main, so that is proof."""
    up, work, m3 = clone
    git(work, "switch", "-q", "-c", "feat", "origin/main")
    commit(work, "src/c.c", "feat: mine\n\nRefs #9")
    m5 = newer_main(up)
    git(work, "fetch", "-q")
    git(work, "rebase", "-q", "origin/main")
    git(work, "update-ref", "refs/remotes/origin/main", m3)
    put = gb.placement(work)
    assert (put.sha, put.name, put.how) == (m5, "origin/main", "rebased onto")
    with pytest.raises(gb.StaleBaseError, match="rebased onto origin/main"):
        gb.branch_base(work, "origin/main")


def test_a_branch_rebased_onto_some_other_name_gets_a_note_not_a_refusal(
    gb: ModuleType, clone: tuple[Path, Path, str]
) -> None:
    """The newer main came in under another name: the record cannot say
    the commits it skipped are main's, so it is a note. The accepted cost
    of never refusing a branch for history that is its own."""
    up, work, _ = clone
    git(work, "switch", "-q", "-c", "feat", "origin/main")
    commit(work, "src/c.c", "feat: mine\n\nRefs #9")
    m5 = newer_main(up)
    git(work, "fetch", "-q", str(up), "main:refs/heads/upstream-main")
    git(work, "rebase", "-q", "upstream-main")
    found = gb.branch_base(work, "origin/main", "CHANGELOG_BASE")
    assert found.commits == 3
    assert found.note is not None
    assert f"rebased onto upstream-main = {m5[:9]}" in found.note
    assert f"CHANGELOG_BASE={m5[:12]}" in found.note


def test_checkout_dash_b_onto_a_newer_origin_main_is_refused(
    gb: ModuleType, clone: tuple[Path, Path, str]
) -> None:
    """``checkout -B feat origin/main`` of an existing branch records
    ``branch: Reset to origin/main``: proof, as a creation is."""
    up, work, m3 = clone
    git(work, "switch", "-q", "-c", "feat", "origin/main")
    commit(work, "src/c.c", "feat: old attempt\n\nCloses #8")
    newer_main(up)
    git(work, "fetch", "-q")
    git(work, "checkout", "-q", "-B", "feat", "origin/main")
    commit(work, "src/c.c", "feat: mine\n\nRefs #9")
    git(work, "update-ref", "refs/remotes/origin/main", m3)
    assert gb.placement(work).how == "reset to"
    with pytest.raises(gb.StaleBaseError, match="reset to origin/main"):
        gb.branch_base(work, "origin/main")


def test_rewording_the_branchs_own_commits_is_not_refused(
    gb: ModuleType, clone: tuple[Path, Path, str]
) -> None:
    """``rebase -i HEAD~2`` records "onto" the branch's OWN commit; its
    start entry names HEAD~2, not the ref, so nothing is refused."""
    _, work, m3 = clone
    git(work, "switch", "-q", "-c", "feat", "origin/main")
    for i in range(3):
        commit(work, f"src/c{i}.c", f"feat: mine {i}\n\nCloses #9")
    r = subprocess.run(
        ["git", "rebase", "-q", "-i", "HEAD~2"],
        cwd=work,
        capture_output=True,
        text=True,
        env={
            **os.environ,
            "GIT_CONFIG_GLOBAL": os.devnull,
            "GIT_SEQUENCE_EDITOR": "sed -i 1s/^pick/reword/",
            "GIT_EDITOR": "sed -i 1s/$/x/",
        },
    )
    assert r.returncode == 0, r.stderr
    assert gb.placement(work).name == "HEAD~2"
    found = gb.branch_base(work, "origin/main")
    assert (found.base, found.commits) == (m3, 3)


# The six flows from the review: each is current with origin/main, and the
# record names the branch's OWN commit, not the ref. Each must be measured
# normally -- no refusal -- so a bare ``Refs`` FAILS as it always did,
# rather than the refusal's remedy making the range empty and inert.


def _published(up: Path) -> None:
    git(up, "switch", "-q", "-c", "pub")
    commit(up, "src/p.c", "feat: published\n\nRefs #9")
    git(up, "switch", "-q", "main")


def _flow_switch_published(work: Path, up: Path) -> Path:
    _published(up)
    git(work, "fetch", "-q")
    git(work, "switch", "-q", "pub")
    return work


def _flow_worktree_published(work: Path, up: Path) -> Path:
    _published(up)
    git(work, "fetch", "-q")
    wt = work.parent / "wt"
    git(work, "worktree", "add", "-q", str(wt), "pub")
    return wt


def _flow_worktree_published_plus_one(work: Path, up: Path) -> Path:
    wt = _flow_worktree_published(work, up)
    commit(wt, "src/q.c", "feat: more\n\nRefs #9")
    return wt


def _flow_v2_from_own_branch(work: Path, up: Path) -> Path:
    git(work, "switch", "-q", "-c", "feat", "origin/main")
    commit(work, "src/c.c", "feat: mine\n\nRefs #9")
    git(work, "switch", "-q", "-c", "feat-v2")
    return work


def _flow_detached_then_switch(work: Path, up: Path) -> Path:
    git(work, "switch", "-q", "--detach", "origin/main")
    commit(work, "src/c.c", "feat: mine\n\nRefs #9")
    git(work, "switch", "-q", "-c", "feat")
    return work


def _flow_main_then_switch(work: Path, up: Path) -> Path:
    commit(work, "src/c.c", "feat: mine\n\nRefs #9")
    git(work, "switch", "-q", "-c", "feat")
    return work


@pytest.mark.parametrize(
    "flow",
    [
        _flow_switch_published,
        _flow_worktree_published,
        _flow_worktree_published_plus_one,
        _flow_v2_from_own_branch,
        _flow_detached_then_switch,
        _flow_main_then_switch,
    ],
    ids=lambda f: f.__name__.removeprefix("_flow_"),
)
def test_a_current_branch_put_on_its_own_commit_is_never_refused(
    gb: ModuleType, clone: tuple[Path, Path, str], flow: object
) -> None:
    up, work, m3 = clone
    here = flow(work, up)  # type: ignore[operator]
    found = gb.branch_base(here, "origin/main")
    assert found.base == m3
    assert found.commits >= 1
    r = issue_link(here)
    assert r.returncode == 1, r.stdout + r.stderr
    assert "says nothing about" in r.stdout
    assert "FAIL --" not in r.stderr


def test_a_detached_checkout_has_no_record_and_is_measured_as_before(
    gb: ModuleType, clone: tuple[Path, Path, str]
) -> None:
    """A CI merge checkout is detached: there is nothing to prove with, so
    the range stands, and the count is what the user sees."""
    up, work, m3 = clone
    newer_main(up)
    git(work, "fetch", "-q")
    git(work, "switch", "-q", "--detach", "origin/main")
    commit(work, "src/c.c", "feat: mine\n\nRefs #9")
    git(work, "update-ref", "refs/remotes/origin/main", m3)
    assert gb.placement(work) is None
    found = gb.branch_base(work, "origin/main")
    assert found.commits == 3


def test_measuring_from_the_branchs_own_base_passes(
    gb: ModuleType, clone: tuple[Path, Path, str]
) -> None:
    """The remedy the refusal names works: set the base to the commit the
    branch was put on."""
    up, work, m3 = clone
    m5 = newer_main(up)
    git(work, "fetch", "-q")
    git(work, "switch", "-q", "-c", "feat", "origin/main")
    commit(work, "src/c.c", "feat: mine\n\nCloses #9")
    git(work, "update-ref", "refs/remotes/origin/main", m3)
    found = gb.branch_base(work, m5)
    assert (found.base, found.commits) == (m5, 1)


def test_no_merge_base_is_reported_as_before(
    gb: ModuleType, clone: tuple[Path, Path, str]
) -> None:
    _, work, _ = clone
    with pytest.raises(gb.BaseUnreadableError):
        gb.branch_base(work, "no-such-ref")


def test_the_cli_prints_the_base_on_stdout_and_the_line_on_stderr(
    clone: tuple[Path, Path, str],
) -> None:
    _, work, m3 = clone
    git(work, "switch", "-q", "-c", "feat", "origin/main")
    r = subprocess.run(
        [
            sys.executable,
            str(GITBASE),
            "branch-base",
            "--gate",
            "g",
            "origin/main",
        ],
        cwd=work,
        capture_output=True,
        text=True,
    )
    assert r.returncode == 0, r.stderr
    assert r.stdout.strip() == m3
    assert r.stderr.startswith("g: measured from origin/main")


def test_both_gates_take_their_base_from_the_helper() -> None:
    """One helper, every gate that judges the branch's commits: the shell
    gate and the Makefile recipe both call it, and neither keeps its own
    `git merge-base`."""
    sh = ISSUE_LINK.read_text(encoding="utf-8")
    mk = (REPO / "Makefile").read_text(encoding="utf-8")
    recipe = mk[mk.index("\nchangelog-check:") :]
    recipe = recipe[: recipe.index("\n\n")]
    for text in (sh, recipe):
        assert "_gitbase.py" in text and "branch-base" in text
        assert "git merge-base HEAD" not in text


def test_a_base_set_by_the_variable_says_so(
    gb: ModuleType, clone: tuple[Path, Path, str]
) -> None:
    """A stale exported CHANGELOG_BASE is visible in the line."""
    _, work, m3 = clone
    git(work, "switch", "-q", "-c", "feat", "origin/main")
    commit(work, "src/c.c", "feat: mine\n\nCloses #9")
    line = gb.branch_base(work, m3, "CHANGELOG_BASE").describe()
    assert "(set by CHANGELOG_BASE, not origin/main)" in line
    plain = gb.branch_base(work, "origin/main", "CHANGELOG_BASE").describe()
    assert "set by" not in plain


def test_through_make_the_refusal_names_the_variable_that_works(
    clone: tuple[Path, Path, str],
) -> None:
    """The Makefile sets ISSUE_BASE from CHANGELOG_BASE, so ISSUE_BASE has
    no effect there: the message must name CHANGELOG_BASE (review M1)."""
    up, work, m3 = clone
    newer_main(up)
    git(work, "fetch", "-q")
    git(work, "switch", "-q", "-c", "feat", "origin/main")
    commit(work, "src/c.c", "feat: mine\n\nRefs #9")
    git(work, "update-ref", "refs/remotes/origin/main", m3)
    r = issue_link(work, ISSUE_BASE_NAME="CHANGELOG_BASE")
    assert r.returncode == 1, r.stdout + r.stderr
    assert "set CHANGELOG_BASE=" in r.stderr
    assert "ISSUE_BASE=" not in r.stderr


def test_the_makefile_tells_the_gate_which_variable_sets_its_base() -> None:
    """The other half of the test above, which needs no shell: the recipe
    passes the name the refusal prints."""
    mk = (REPO / "Makefile").read_text(encoding="utf-8")
    recipe = mk[mk.index("\nissue-link-check:") :]
    recipe = recipe[: recipe.index("\n\n")]
    assert "ISSUE_BASE_NAME=CHANGELOG_BASE" in recipe


def test_a_reader_of_a_gate_finds_its_verdict_not_the_base_line(
    gb: ModuleType,
) -> None:
    """check_spine reads changelog-check's LAST line and issue-link-check's
    FIRST; the base line and the note are neither (review M3)."""
    text = (
        "changelog-check: 1 code file(s) on this branch, changelog "
        "touched — OK\n"
        "changelog-check: measured from origin/main = abc (2026-12-22), "
        "1 commit(s) on this branch\n"
        "changelog-check: note: this branch was created from HEAD\n"
    )
    said = gb.gate_lines(text, "changelog-check")
    assert said == [text.splitlines()[0]]
    spine = (REPO / "scripts" / "check_spine.py").read_text(encoding="utf-8")
    assert spine.count("gate_lines(text, ") == 2
