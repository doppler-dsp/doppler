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


def issue_link(work: Path) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        ["bash", str(ISSUE_LINK)],
        cwd=work,
        capture_output=True,
        text=True,
        env={**os.environ, "ISSUE_BASE": "origin/main", "PY3": sys.executable},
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
    assert "is behind the commit this branch was created on" in r.stderr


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


def test_a_branch_rebased_onto_a_newer_main_is_refused(
    gb: ModuleType, clone: tuple[Path, Path, str]
) -> None:
    """A builder's case: the newer main came in as some other ref, the
    branch was rebased onto it, and origin/main was never updated."""
    up, work, _ = clone
    git(work, "switch", "-q", "-c", "feat", "origin/main")
    commit(work, "src/c.c", "feat: mine\n\nRefs #9")
    m5 = newer_main(up)
    git(work, "fetch", "-q", str(up), "main:refs/heads/upstream-main")
    git(work, "rebase", "-q", "upstream-main")
    assert gb.declared_base(work) == m5
    with pytest.raises(gb.StaleBaseError):
        gb.branch_base(work, "origin/main")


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
    assert gb.declared_base(work) is None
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
