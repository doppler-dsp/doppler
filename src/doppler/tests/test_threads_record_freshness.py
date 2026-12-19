"""The threads record is fresh for THIS release: three conditions, each tested.

``threads_record_problems`` in ``scripts/check_release_freshness.py`` refuses a
threads record whose measurement does not describe the release being tagged:

(a) its stamp is not a commit in HEAD's history;
(b) the last tag is not an ancestor of the stamp (the measurement is from an
    earlier release's window: "measured every release" is what (b) enforces);
(c) a threads path moved between the stamp and HEAD.

Every case builds a tiny scratch repository with exactly the history it needs
and calls the real predicate on it, so the test shows the predicate's answer
on a git history rather than a model of one. The sabotage the architect asked
for is the one in ``test_stamp_before_the_tag_fails_b``: remove condition (b)
and that case turns green, which is why it is the case that proves (b).
"""

from __future__ import annotations

import importlib.util
import json
import subprocess
import sys
from typing import TYPE_CHECKING

from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from pathlib import Path
    from types import ModuleType

    import pytest

REPO = repo_root(__file__)
SCRIPT = REPO / "scripts" / "check_release_freshness.py"

DP_PARALLEL = "native/inc/doppler/dp_parallel.h"
DOC = "docs/README.md"


def _load() -> ModuleType:
    """The script as a module, so the test calls the predicate itself."""
    spec = importlib.util.spec_from_file_location("crf", SCRIPT)
    assert spec is not None and spec.loader is not None
    mod = importlib.util.module_from_spec(spec)
    sys.modules["crf"] = mod
    spec.loader.exec_module(mod)
    return mod


def _git(cwd: Path, *args: str) -> str:
    return subprocess.run(
        ["git", "-c", "user.email=t@t", "-c", "user.name=t", *args],
        cwd=cwd,
        check=True,
        capture_output=True,
        text=True,
    ).stdout.strip()


def _commit(cwd: Path, path: str, text: str, msg: str) -> str:
    """Write *path* (creating its folders) and commit; return the new sha."""
    target = cwd / path
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_text(text, encoding="utf-8")
    _git(cwd, "add", path)
    _git(cwd, "commit", "-q", "-m", msg)
    return _git(cwd, "rev-parse", "HEAD")


def _repo(tmp_path: Path) -> tuple[Path, str]:
    """A repo with the threads files, tagged v1.0.0 at its last commit.

    Returns ``(repo, tag_commit)``. Every threads path exists at the tag, so
    a later edit to one of them is a real change to a file the rod reads.
    """
    _git(tmp_path, "init", "-q")
    _commit(tmp_path, DOC, "docs\n", "init")
    _commit(tmp_path, DP_PARALLEL, "int pf(void);\n", "parallel header")
    _commit(
        tmp_path,
        "native/inc/doppler/dp_thread.h",
        "int th(void);\n",
        "thread header",
    )
    _commit(tmp_path, "native/validation/dp_parallel_rod.c", "int r;\n", "rod")
    _commit(
        tmp_path,
        "native/validation/CMakeLists.txt",
        "add_executable(x)\n",
        "cmake",
    )
    _commit(tmp_path, "CMakeLists.txt", "project(d)\n", "root cmake")
    _git(tmp_path, "tag", "v1.0.0")
    return tmp_path, _git(tmp_path, "rev-parse", "HEAD")


def test_one_docs_commit_after_the_tag_passes(tmp_path: Path) -> None:
    """The one-commit release: the stamp is the tag, the release moved only
    docs. Ancestry would call this stale; the predicate must not."""
    mod = _load()
    repo, tag = _repo(tmp_path)
    _commit(repo, DOC, "docs, one more line\n", "release prep")
    assert mod.threads_record_problems(tag, "v1.0.0", repo) == []


def test_threads_header_change_after_the_stamp_fails_c(tmp_path: Path) -> None:
    """A code edit to dp_parallel.h after the measurement: (c) only."""
    mod = _load()
    repo, tag = _repo(tmp_path)
    _commit(repo, DP_PARALLEL, "int pf(int);\n", "change the pool")
    problems = mod.threads_record_problems(tag, "v1.0.0", repo)
    assert any(p.startswith("(c)") for p in problems), problems
    assert not any(p.startswith(("(a)", "(b)")) for p in problems), problems
    assert any("make threads-record" in p for p in problems), problems


def test_stamp_before_the_tag_fails_b(tmp_path: Path) -> None:
    """The sabotage for "every release".

    The stamp is an older commit than the tag, and nothing threads-shaped has
    moved since it: (c) passes, so the only refusal is (b). Remove the (b)
    branch from ``threads_record_problems`` and this case goes green, which is
    the proof that (b) is what enforces measured-every-release.
    """
    mod = _load()
    repo = tmp_path
    _git(repo, "init", "-q")
    _commit(repo, DOC, "docs\n", "init")
    _commit(repo, DP_PARALLEL, "int pf(void);\n", "parallel header")
    old = _git(
        repo, "rev-parse", "HEAD"
    )  # the stamp: after the last threads edit
    _commit(repo, DOC, "docs, released\n", "release prep")
    _git(repo, "tag", "v1.0.0")
    problems = mod.threads_record_problems(old, "v1.0.0", repo)
    assert any(p.startswith("(b)") for p in problems), problems
    assert not any(p.startswith("(c)") for p in problems), problems


def test_stamp_not_in_history_fails_a(tmp_path: Path) -> None:
    """A stamp from a branch that was never merged: (a)."""
    mod = _load()
    repo, _tag = _repo(tmp_path)
    _git(repo, "checkout", "-q", "-b", "side")
    side = _commit(repo, DOC, "side work\n", "side")
    _git(repo, "checkout", "-q", "-")
    problems = mod.threads_record_problems(side, "v1.0.0", repo)
    assert any(p.startswith("(a)") for p in problems), problems


def test_comment_only_change_after_the_stamp_passes(tmp_path: Path) -> None:
    """A prose edit to dp_parallel.h after the measurement is not a change to
    what the rod runs, so it passes. This is the same filter stale_benchmarks
    uses, and it is what keeps the every-release rule from demanding a rerun
    for a typo."""
    mod = _load()
    repo, tag = _repo(tmp_path)
    _commit(
        repo,
        DP_PARALLEL,
        "/* the wake path, reworded */\nint pf(void);\n",
        "comment",
    )
    assert mod.threads_record_problems(tag, "v1.0.0", repo) == []


def test_first_release_with_no_tag_has_no_b(tmp_path: Path) -> None:
    """No tag yet: (b) cannot be evaluated, so it is vacuous, and the record is
    judged on (a) and (c) alone. The same record with a threads change after
    its stamp still fails (c), so the first release is not a free pass."""
    mod = _load()
    repo, tag = _repo(tmp_path)
    _git(repo, "tag", "-d", "v1.0.0")
    assert mod.threads_record_problems(tag, "", repo) == []
    _commit(repo, DP_PARALLEL, "int pf(int);\n", "change the pool")
    problems = mod.threads_record_problems(tag, "", repo)
    assert any(p.startswith("(c)") for p in problems), problems


def _record(repo: Path, commit: str) -> None:
    """Commit a threads record stamped at *commit*."""
    _commit(
        repo,
        _load().THREADS_RECORD,
        json.dumps({"stamp": {"commit": commit}}),
        "record",
    )


def _main(repo: Path) -> int:
    return _load().main(["--version", "1.1.0", "--repo", str(repo)])


def test_the_gate_reads_the_record(
    tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    """The whole gate, not the predicate: a record of this window passes, and
    the same release with one of the window before is refused by name. Unwire
    ``threads_record_problems`` from ``main`` and the second half is red."""
    repo, tag = _repo(tmp_path)
    before = _git(repo, "rev-parse", "HEAD~1")
    _record(repo, tag)
    assert _main(repo) == 0, capsys.readouterr().out
    _record(repo, before)
    assert _main(repo) == 1
    out = capsys.readouterr().out
    assert "(b)" in out and "make threads-record" in out, out


def test_a_missing_record_is_refused_not_skipped(
    tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    repo, _tag = _repo(tmp_path)
    assert _main(repo) == 1
    assert "the file is missing" in capsys.readouterr().out


def test_a_threads_waiver_clears_the_gate_only_while_it_is_stale(
    tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    """Waived, the stale record is printed and passes; the same waiver beside a
    fresh record matches nothing and is itself refused."""
    repo, tag = _repo(tmp_path)
    (repo / "release-waivers").mkdir()
    (repo / "release-waivers/v1.1.0.md").write_text(
        "- threads: record -- the bench box is down\n", encoding="utf-8"
    )
    assert _main(repo) == 0
    assert "WAIVED threads record" in capsys.readouterr().out
    _record(repo, tag)
    assert _main(repo) == 1
    assert "threads: record" in capsys.readouterr().out


def test_threads_waiver_parses_and_refuses_a_reasonless_line(
    tmp_path: Path,
) -> None:
    """The new waiver kind: a reason on the line is accepted, and a bare
    ``threads:`` head with no reason is refused by name, as gallery and
    benchmarks already are."""
    mod = _load()
    waivers = tmp_path / "release-waivers"
    waivers.mkdir()
    (waivers / "v1.0.0.md").write_text(
        "- threads: record -- the bench box is down; measured at v0.9.0\n"
        "- threads: other\n",
        encoding="utf-8",
    )
    declared, refused = mod.waivers("1.0.0", tmp_path)
    assert declared[("threads", "record")].startswith("the bench box is down")
    assert refused == ["threads: other"], refused
    assert mod.WAIVER_RE.match("- threads: record -- a reason")
    assert mod.WAIVER_HEAD_RE.match("- threads: record")
