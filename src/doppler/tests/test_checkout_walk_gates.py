"""Gates that walk the whole checkout judge no build tree (#3924).

`check_cmake_script_policy.py`, `check_bare_libm.py` and `check_md_tables.py`
each listed the checkout and filtered afterwards, by a list of names that knew
`build` and not `build-asan-gcc`. So a tree left by another make target was
judged as the project's own source, and a tree removed during the walk could
fail it (#3911). All three now walk with `project_files()`.

Each case puts one bad file in a build tree, where it must not count, and the
same file in a source directory, where it must: a gate that reads nothing
would pass the first alone.
"""

from __future__ import annotations

import subprocess
import sys
from typing import TYPE_CHECKING

import pytest

from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from pathlib import Path

SCRIPTS = repo_root(__file__) / "scripts"

#: What every seeded tree has, so that each gate finds something to pass.
GOOD = {
    "CMakeLists.txt": "project(x C)\nadd_test(NAME a COMMAND c -P ok.cmake)\n",
    "ok.cmake": "cmake_minimum_required(VERSION 3.16)\n",
    "docs/index.md": "| a | b |\n| --- | --- |\n| 1 | 2 |\n",
}
BAD_TABLE = "| a | b |\n| --- | --- | --- |\n"

#: gate -> its root argument, the bad file's name, and the bad file.
GATES = {
    "check_cmake_script_policy.py": (
        [],
        "CMakeLists.txt",
        "add_test(NAME b COMMAND c -P absent.cmake)\n",
    ),
    "check_bare_libm.py": (
        ["--root"],
        "CMakeLists.txt",
        "target_link_libraries(a PRIVATE b m)\n",
    ),
    "check_md_tables.py": (["--root"], "page.md", BAD_TABLE),
}


def _run(
    root: Path, gate: str, files: dict[str, str]
) -> subprocess.CompletedProcess[str]:
    for rel, body in (GOOD | files).items():
        p = root / rel
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(body, encoding="utf-8")
    return subprocess.run(
        [sys.executable, str(SCRIPTS / gate), *GATES[gate][0], str(root)],
        capture_output=True,
        text=True,
    )


@pytest.mark.parametrize("gate", GATES)
@pytest.mark.parametrize("tree", ["build-x", "build-x/sub", "vendor/x"])
def test_a_bad_file_in_a_skipped_tree_is_not_judged(
    tmp_path: Path, gate: str, tree: str
) -> None:
    _, name, bad = GATES[gate]
    r = _run(tmp_path, gate, {f"{tree}/{name}": bad})
    assert r.returncode == 0, r.stdout + r.stderr


@pytest.mark.parametrize("gate", GATES)
def test_the_same_file_in_a_source_directory_is_refused(
    tmp_path: Path, gate: str
) -> None:
    _, name, bad = GATES[gate]
    r = _run(tmp_path, gate, {f"native/sub/{name}": bad})
    assert r.returncode == 1, r.stdout + r.stderr


@pytest.mark.parametrize("tree", ["docs/c-api", "site"])
def test_generated_pages_are_not_judged(tmp_path: Path, tree: str) -> None:
    """The walk enters these two, so the table gate leaves them out itself."""
    r = _run(tmp_path, "check_md_tables.py", {f"{tree}/page.md": BAD_TABLE})
    assert r.returncode == 0, r.stdout + r.stderr
