"""The evidence gate, over throwaway repositories.

`scripts/check_evidence.py` refuses a new file in a `*-measurements/` folder
under `docs/` unless a script beside it names it, and the Makefile both takes
the data again and checks it with that script (#4112). Each case builds
a small repository with a main branch, so a run folder is really planted and
really refused.
"""

from __future__ import annotations

import doctest
import importlib.util
import subprocess
import sys
from typing import TYPE_CHECKING

import pytest

from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from pathlib import Path

REPO = repo_root(__file__)
GATE = REPO / "scripts" / "check_evidence.py"
LIST = "scripts/.measurement-files"
OLD = "docs/design/rx-measurements/old.csv"
RECORD = "docs/design/rx-measurements/record.py"
CHECKED = f"define DOCS_CHECK_PRE_CMDS\npython {RECORD} --check\nendef\n"
MEASURED = f"rx-record:\n\tpython {RECORD} measure\n"


def _git(cwd: Path, *args: str) -> None:
    subprocess.run(
        ["git", "-c", "user.email=t@t", "-c", "user.name=t", *args],
        cwd=cwd,
        check=True,
        capture_output=True,
    )


def _put(repo: Path, rel: str, text: str = "1\n") -> None:
    path = repo / rel
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8")


@pytest.fixture
def repo(tmp_path: Path) -> Path:
    """Main holds one old file and its list; the work is on a branch."""
    _git(tmp_path, "init", "-q", "-b", "main")
    _put(tmp_path, OLD)
    _put(tmp_path, LIST, f"# held\n{OLD}\n")
    _put(tmp_path, "scripts/check_evidence.py", "")
    _put(tmp_path, "Makefile", "all:\n")
    _git(tmp_path, "add", "-A")
    _git(tmp_path, "commit", "-qm", "base")
    _git(tmp_path, "switch", "-qc", "work")
    return tmp_path


def _gate(repo: Path) -> tuple[int, str]:
    run = subprocess.run(
        [sys.executable, str(GATE), "--root", str(repo), "--base", "main"],
        capture_output=True,
        text=True,
    )
    return run.returncode, run.stdout + run.stderr


def test_the_files_from_before_the_rule_pass(repo: Path) -> None:
    code, out = _gate(repo)
    assert code == 0, out
    assert "1 listed" in out


@pytest.mark.parametrize("staged", [True, False])
@pytest.mark.parametrize(
    "run",
    [
        "docs/design/rx-measurements/run-0123abc/rows.csv",
        "docs/guide/rx-measurements/rows.csv",
        "docs/design/archive/rx-measurements/rows.csv",
    ],
)
def test_a_run_folder_is_refused(repo: Path, run: str, staged: bool) -> None:
    _put(repo, run)
    if staged:
        _git(repo, "add", "-A")
    code, out = _gate(repo)
    assert code == 1, out
    assert f"{run}: saved output" in out


def test_a_run_folder_is_refused_beside_a_record_script(repo: Path) -> None:
    """A script above the folder does not vouch for what is below it."""
    _put(repo, "Makefile", CHECKED + MEASURED)
    _put(repo, RECORD, 'DATA = HERE / "data.json"\nROWS = "rows.csv"\n')
    _put(repo, "docs/design/rx-measurements/data.json")
    code, out = _gate(repo)
    assert code == 0, out
    _put(repo, "docs/design/rx-measurements/run-0123abc/rows.csv")
    code, out = _gate(repo)
    assert code == 1, out
    assert "run-0123abc/rows.csv" in out
    assert "data.json" not in out


@pytest.mark.parametrize(
    "source",
    ["", "# stray.csv\n", '"""Reads stray.csv."""\n', 'X = "my-stray.csv"\n'],
    ids=["unnamed", "comment", "sentence", "another's name"],
)
def test_a_stray_file_beside_the_script_is_refused(
    repo: Path, source: str
) -> None:
    """Standing next to a script that runs is not being written by it."""
    stray = "docs/design/rx-measurements/stray.csv"
    _put(repo, "Makefile", CHECKED + MEASURED)
    _put(repo, RECORD, source)
    _put(repo, stray)
    code, out = _gate(repo)
    assert code == 1, out
    assert f"{stray}: saved output" in out
    assert f"{RECORD}: saved output" not in out


@pytest.mark.parametrize(
    "makefile",
    [
        CHECKED,
        MEASURED,
        CHECKED + MEASURED.replace("measure\n", "--write\n"),
        CHECKED + MEASURED.replace("\tpython", "\t# python"),
        MEASURED + f"rx-check:\n\tpython {RECORD} --check\n",
        CHECKED + MEASURED.replace("\tpython", "\t@echo run python"),
        CHECKED + MEASURED.replace("\tpython", "\t@true # python"),
        CHECKED.replace("python", "@echo run python") + MEASURED,
        CHECKED.replace("python", "@true # python") + MEASURED,
        CHECKED.replace("python", "-python") + MEASURED,
        CHECKED.replace("--check", "--check || true") + MEASURED,
        CHECKED + MEASURED.replace("\tpython", "\t-python"),
        CHECKED + MEASURED.replace("measure\n", "measure || true\n"),
        CHECKED + MEASURED.replace("measure\n", "measure all; true\n"),
        CHECKED + MEASURED.replace("measure\n", "measure all | tee log\n"),
    ],
    ids=[
        "no measure",
        "no check",
        "only renders",
        "comment",
        "not in lint",
        "measure echoed",
        "measure behind a #",
        "check echoed",
        "check behind a #",
        "check may fail",
        "check cannot fail",
        "measure may fail",
        "measure cannot fail",
        "measure and then true",
        "measure into a pipe",
    ],
)
def test_one_half_is_not_enough(repo: Path, makefile: str) -> None:
    _put(repo, "Makefile", makefile)
    _put(repo, RECORD)
    code, out = _gate(repo)
    assert code == 1, out
    assert f"{RECORD}: saved output" in out


def test_measure_takes_plain_arguments(repo: Path) -> None:
    measured = MEASURED.replace("measure\n", "measure $(BOX) --k=9\n")
    _put(repo, "Makefile", CHECKED + measured)
    _put(repo, RECORD)
    code, out = _gate(repo)
    assert code == 0, out


def test_the_list_only_shrinks(repo: Path) -> None:
    new = "docs/design/rx-measurements/new.csv"
    _put(repo, new)
    _put(repo, LIST, f"{OLD}\n{new}\n")
    code, out = _gate(repo)
    assert code == 1, out
    assert f"{new} was ADDED" in out


def test_a_deleted_file_leaves_the_list(repo: Path) -> None:
    (repo / OLD).unlink()
    code, out = _gate(repo)
    assert code == 1, out
    assert f"{OLD} is gone" in out
    _put(repo, LIST, "")
    code, out = _gate(repo)
    assert code == 0, out


def test_the_doctest(monkeypatch: pytest.MonkeyPatch) -> None:
    monkeypatch.syspath_prepend(str(GATE.parent))
    spec = importlib.util.spec_from_file_location("check_evidence", GATE)
    assert spec is not None
    assert spec.loader is not None
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    result = doctest.testmod(module)
    assert result.attempted > 0
    assert result.failed == 0
