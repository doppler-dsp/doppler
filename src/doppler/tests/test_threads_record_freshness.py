"""The threads record describes THIS release: two conditions, each tested.

``threads_record_problems`` in ``scripts/check_release_freshness.py`` refuses a
threads record whose measurement does not describe the release being tagged:

(a) its stamp is not a commit in HEAD's history;
(b) a threads path moved between the stamp and HEAD.

Every case builds a tiny scratch repository with exactly the history it needs
and calls the real predicate on it, so the test shows the predicate's answer
on a git history rather than a model of one.
"""

from __future__ import annotations

import importlib.util
import json
import re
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
    assert mod.threads_record_problems(tag, repo) == []


def test_threads_header_change_after_the_stamp_fails_b(tmp_path: Path) -> None:
    """A code edit to dp_parallel.h after the measurement: (b) only."""
    mod = _load()
    repo, tag = _repo(tmp_path)
    _commit(repo, DP_PARALLEL, "int pf(int);\n", "change the pool")
    problems = mod.threads_record_problems(tag, repo)
    assert any(p.startswith("(b)") for p in problems), problems
    assert not any(p.startswith("(a)") for p in problems), problems
    assert any("make threads-record" in p for p in problems), problems


def test_an_older_record_of_the_same_code_passes(tmp_path: Path) -> None:
    """Measured before the last tag, and no threads path has moved since.

    The record still describes the code being released, so it is carried.
    One edit to the pool and the same record is refused.
    """
    mod = _load()
    repo, old = _repo(tmp_path)
    _commit(repo, DOC, "docs, released\n", "release prep")
    _git(repo, "tag", "v1.1.0")
    _commit(repo, DOC, "docs, the next one\n", "release prep")
    assert mod.threads_record_problems(old, repo) == []
    _commit(repo, DP_PARALLEL, "int pf(int);\n", "change the pool")
    problems = mod.threads_record_problems(old, repo)
    assert any(p.startswith("(b)") for p in problems), problems


def test_stamp_not_in_history_fails_a(tmp_path: Path) -> None:
    """A stamp from a branch that was never merged: (a)."""
    mod = _load()
    repo, _tag = _repo(tmp_path)
    _git(repo, "checkout", "-q", "-b", "side")
    side = _commit(repo, DOC, "side work\n", "side")
    _git(repo, "checkout", "-q", "-")
    problems = mod.threads_record_problems(side, repo)
    assert any(p.startswith("(a)") for p in problems), problems


def test_comment_only_change_after_the_stamp_passes(tmp_path: Path) -> None:
    """A prose edit to dp_parallel.h after the measurement is not a change to
    what the rod runs, so it passes. This is the same filter stale_benchmarks
    uses, and it is what keeps the rule from demanding a rerun for a typo."""
    mod = _load()
    repo, tag = _repo(tmp_path)
    _commit(
        repo,
        DP_PARALLEL,
        "/* the wake path, reworded */\nint pf(void);\n",
        "comment",
    )
    assert mod.threads_record_problems(tag, repo) == []


ROOT_CMAKE = (
    "project(doppler VERSION {v} LANGUAGES C)\n\nset(CMAKE_C_STANDARD 99)\n"
)


def _measured_root(tmp_path: Path) -> tuple[Path, str]:
    """A repo whose root CMakeLists.txt is the real shape, measured after it.

    Returns ``(repo, stamp)``: the stamp is the commit that wrote the root
    CMakeLists.txt at 1.0.0, after the tag, so (a) holds and only (b)
    can speak.
    """
    repo, _tag = _repo(tmp_path)
    stamp = _commit(
        repo, "CMakeLists.txt", ROOT_CMAKE.format(v="1.0.0"), "real root"
    )
    return repo, stamp


def test_the_release_commits_version_bump_passes(tmp_path: Path) -> None:
    """#3813: the release commit rewrites `project(doppler VERSION …)`, a
    line in a threads path, and nothing else there. That is not a change to
    what the rod is built with, so a record measured before it passes. Take
    the version filter out of ``code_changed`` and this is (b)."""
    mod = _load()
    repo, stamp = _measured_root(tmp_path)
    _commit(repo, "CMakeLists.txt", ROOT_CMAKE.format(v="1.1.0"), "bump")
    assert mod.threads_record_problems(stamp, repo) == []


def test_a_flag_change_beside_the_bump_still_fails_b(tmp_path: Path) -> None:
    """The bump does not launder the rest of the file: a flag changed in the
    same diff is still (b)."""
    mod = _load()
    repo, stamp = _measured_root(tmp_path)
    text = ROOT_CMAKE.format(v="1.1.0").replace("99", "11")
    _commit(repo, "CMakeLists.txt", text, "bump and a flag")
    problems = mod.threads_record_problems(stamp, repo)
    assert any(p.startswith("(b)") for p in problems), problems


def test_a_change_on_the_version_line_itself_still_fails_b(
    tmp_path: Path,
) -> None:
    """Only the version literal is masked: a language added to the same
    `project()` line in the bump is still a change."""
    mod = _load()
    repo, stamp = _measured_root(tmp_path)
    text = ROOT_CMAKE.format(v="1.1.0").replace(
        "LANGUAGES C", "LANGUAGES C CXX"
    )
    _commit(repo, "CMakeLists.txt", text, "bump and a language")
    problems = mod.threads_record_problems(stamp, repo)
    assert any(p.startswith("(b)") for p in problems), problems


def test_a_version_line_elsewhere_is_not_masked(tmp_path: Path) -> None:
    """The mask belongs to the declared site's file. The same line in a
    threads path that is not a version site is code."""
    mod = _load()
    repo, stamp = _measured_root(tmp_path)
    path = "native/validation/CMakeLists.txt"
    _commit(repo, path, ROOT_CMAKE.format(v="1.0.0"), "a project line")
    stamp = _git(repo, "rev-parse", "HEAD")
    _commit(repo, path, ROOT_CMAKE.format(v="1.1.0"), "its version moves")
    problems = mod.threads_record_problems(stamp, repo)
    assert any(p.startswith("(b)") for p in problems), problems


def _two_revisions(tmp_path: Path, path: str, a: str, b: str) -> str:
    """A repo with *path* at *a*, then at *b*; returns the first commit."""
    _git(tmp_path, "init", "-q")
    first = _commit(tmp_path, path, a, "a")
    _commit(tmp_path, path, b, "b")
    return first


def test_a_version_outside_the_sites_table_is_a_change(
    tmp_path: Path,
) -> None:
    """The site is found the way bump-version finds it, table included:
    pyproject.toml's site is ``[project] version``, so a ``[tool.x]
    version`` moving under an unchanged project version is a change. A
    pattern matched outside its table would mask it."""
    mod = _load()
    a = '[project]\nversion = "1.0.0"\n\n[tool.x]\nversion = "1.0"\n'
    first = _two_revisions(
        tmp_path, "pyproject.toml", a, a.replace('"1.0"', '"2.0"')
    )
    assert mod.code_changed("pyproject.toml", first, tmp_path)


def test_an_indented_site_bump_alone_is_no_change(tmp_path: Path) -> None:
    """vcpkg.json's site line is indented, and its pattern says so: the
    site's own line, unstripped, is what is masked, so its bump alone
    does not count, and a second key moving beside it does."""
    mod = _load()
    path = "packaging/vcpkg/ports/doppler/vcpkg.json"
    a = '{\n  "name": "doppler",\n  "version": "1.0.0",\n}\n'
    first = _two_revisions(tmp_path, path, a, a.replace("1.0.0", "1.1.0"))
    assert not mod.code_changed(path, first, tmp_path)
    _commit(
        tmp_path,
        path,
        a.replace("1.0.0", "1.1.0").replace("doppler", "doppler2"),
        "and a name",
    )
    assert mod.code_changed(path, first, tmp_path)


def test_the_gate_passes_a_release_measured_before_its_bump(
    tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    """The whole gate on #3813's history: measure, commit the record, then
    the release commit bumps the version. `make ship` refused v0.91.0 here
    and needed a waiver; it must pass with none."""
    repo, stamp = _measured_root(tmp_path)
    _record(repo, stamp)
    _commit(repo, "CMakeLists.txt", ROOT_CMAKE.format(v="1.1.0"), "release")
    assert _main(repo) == 0, capsys.readouterr().out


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
    """The whole gate, not the predicate: a record of the released code
    passes, and one from before a threads path moved is refused by name. Unwire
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


def _recipe(target: str) -> list[str]:
    """*target*'s recipe lines in the repo's Makefile, tab stripped.

    Read as text, not run: ``make -n`` still executes every ``$(MAKE)`` line,
    and release-pr's would fetch, branch and bump.
    """
    lines = (REPO / "Makefile").read_text(encoding="utf-8").splitlines()
    start = next(
        i for i, ln in enumerate(lines) if ln.startswith(f"{target}:")
    )
    out: list[str] = []
    for ln in lines[start + 1 :]:
        if ln.startswith("\t"):
            out.append(ln[1:])
        elif ln and not ln.startswith(("if", "endif", "else")):
            break
    return out


def test_release_pr_asks_freshness_of_the_commit_it_pushes() -> None:
    """#3813: the gate reads HEAD, and the release commit is what carries
    the bump, so release-pr asks again after its commit and before its push.
    The answer at the PR is then the answer `make ship` gets at the tag.
    Move or delete that second call and this is red."""
    rec = _recipe("release-pr")
    commit = next(i for i, ln in enumerate(rec) if ln.startswith("git commit"))
    push = next(i for i, ln in enumerate(rec) if ln.startswith("git push"))
    asks = [i for i, ln in enumerate(rec) if "release-freshness-check" in ln]
    assert asks and asks[0] < commit, rec
    assert any(commit < i < push for i in asks), rec


def test_every_file_the_rod_is_compiled_from_is_watched() -> None:
    """The rod's own includes, followed to the end, are all in the list.

    Nine headers were not, dp_once.h and clib_common.h among them, so a
    change to one left an old record standing as the release's.
    """
    dirs = ("native/inc", "native/benchmarks", "native/tests")
    todo = ["native/validation/dp_parallel_rod.c"]
    built: set[str] = set()
    while todo:
        path = todo.pop()
        if path in built:
            continue
        built.add(path)
        text = (REPO / path).read_text(encoding="utf-8")
        for name in re.findall(r'^\s*#\s*include "([^"]+)"', text, re.M):
            found = [d for d in dirs if (REPO / d / name).is_file()]
            assert found, f"{path} includes {name}, found in none of {dirs}"
            todo.append(f"{found[0]}/{name}")
    assert len(built) > 5, built
    missing = built - set(_load().THREADS_PATHS)
    assert not missing, missing


def test_every_watched_path_exists() -> None:
    """A renamed file would otherwise be watched under its old name only."""
    gone = [p for p in _load().THREADS_PATHS if not (REPO / p).is_file()]
    assert not gone, gone
