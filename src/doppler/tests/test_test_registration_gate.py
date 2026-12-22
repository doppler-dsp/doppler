"""The test-registration gate: no configuration drops a test without a word.

``scripts/check_test_registration.py`` requires every branch of an ``if()``
in the project's CMake files to register the same test names, a test that
cannot run there registered with ``dp_test_not_here()`` so ctest reports it
skipped, with its reason (#3821). Each test below builds a small tree and
shows the gate red for one way a test can go missing, or green for the
shape that keeps it.
"""

from __future__ import annotations

import importlib.util
import os
import shutil
import sys
from pathlib import Path
from typing import TYPE_CHECKING

import pytest

from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from collections.abc import Iterator
    from types import ModuleType

REPO = repo_root(__file__)
SCRIPT = REPO / "scripts" / "check_test_registration.py"
SKIP = 'dp_test_not_here({name} "X is off here, so it cannot run")'


@pytest.fixture(scope="module")
def gate() -> ModuleType:
    """The gate script, loaded as a module."""
    spec = importlib.util.spec_from_file_location("test_registration", SCRIPT)
    assert spec is not None and spec.loader is not None
    mod = importlib.util.module_from_spec(spec)
    sys.modules[spec.name] = mod
    spec.loader.exec_module(mod)
    return mod


def tree(root: Path, files: dict[str, str]) -> Path:
    """Write *files* under *root* and return it."""
    for rel, text in files.items():
        (root / rel).parent.mkdir(parents=True, exist_ok=True)
        (root / rel).write_text(text, encoding="utf-8")
    return root


def test_the_project_registers_every_test_in_every_branch(
    gate: ModuleType,
) -> None:
    """The tree as `make lint-test-registration` reads it, and it read some.

    Sabotage: deleting any ``else()`` added for #3821 turns this red.
    """
    assert gate.problems(REPO) == []
    # wfmgen_flag_matrix, the stream tests, the two POSIX-only wfmgen
    # tests and the per-ISA FIR tests: the read found them.
    assert gate.counted(REPO) >= 11


class _Listed:
    """A directory listing already read: what ``os.scandir`` returns, but
    fixed, so the directory can change after it was listed."""

    def __init__(self, entries: list[os.DirEntry[str]]) -> None:
        self._it = iter(entries)

    def __enter__(self) -> _Listed:
        return self

    def __exit__(self, *exc: object) -> None:
        return None

    def __iter__(self) -> Iterator[os.DirEntry[str]]:
        return self._it

    def __next__(self) -> os.DirEntry[str]:
        return next(self._it)

    def close(self) -> None:
        return None


def _race(
    monkeypatch: pytest.MonkeyPatch, root: Path, remove: list[Path]
) -> list[Path]:
    """List ``root``, then remove ``remove`` before the walk goes on (#3911).

    This is the CI failure made deterministic: another test's scratch tree
    is in the listing and gone by the time it is read. Every directory the
    walk opens is recorded and returned, so a test can also say what it
    must never open.
    """
    real = os.scandir
    opened: list[Path] = []
    removing = False

    def scandir(path: str | os.PathLike[str] | int = ".") -> object:
        nonlocal removing
        # The removal below is this hook's own, not the walk's: shutil.rmtree
        # lists what it deletes through os.scandir too -- by descriptor on
        # Linux, by PATH on Windows, which has no dir_fd -- so recording
        # it would charge the test's deletion to the walk (#3911, PR 3923's
        # Windows job).
        if removing or isinstance(path, int):
            return real(path)
        opened.append(Path(path))
        with real(path) as it:
            entries = list(it)
        if Path(path) == root:
            removing = True
            try:
                for d in remove:
                    shutil.rmtree(d)
            finally:
                removing = False
        return _Listed(entries)

    monkeypatch.setattr(os, "scandir", scandir)
    return opened


def test_a_build_tree_removed_mid_walk_is_never_opened(
    gate: ModuleType, tmp_path: Path, monkeypatch: pytest.MonkeyPatch
) -> None:
    """#3911: a ``build-nats-pin-*`` tree in the listing, gone when read.

    The walk must not open it at all, nor any build tree or hidden or
    vendored directory, and must still read the project's own files.

    Sabotage: the old ``rglob`` walk (list, then filter) raises
    FileNotFoundError here, as it did in CI.
    """
    root = tree(
        tmp_path,
        {
            "CMakeLists.txt": "add_subdirectory(native)\n",
            "native/CMakeLists.txt": "add_test(NAME t COMMAND t)\n",
            "build-nats-pin-x/sub/CMakeLists.txt": "\n",
            "build/x.cmake": "\n",
            ".git/x.cmake": "\n",
            "vendor/nats.c/CMakeLists.txt": "\n",
        },
    )
    opened = _race(monkeypatch, root, [root / "build-nats-pin-x"])
    found = gate.cmake_files(root)
    assert root in opened, "the walk did not list the root through scandir"
    assert [p.relative_to(root).as_posix() for p in found] == [
        "CMakeLists.txt",
        "native/CMakeLists.txt",
    ]
    entered = {p.relative_to(root).parts[0] for p in opened if p != root}
    assert entered == {"native"}


def test_a_project_directory_removed_mid_walk_is_not_an_error(
    gate: ModuleType, tmp_path: Path, monkeypatch: pytest.MonkeyPatch
) -> None:
    """A directory the walk WOULD read, removed after it was listed, holds
    nothing to check any more: skipped, not a crash."""
    root = tree(
        tmp_path,
        {
            "CMakeLists.txt": "\n",
            "scratch/CMakeLists.txt": "\n",
        },
    )
    opened = _race(monkeypatch, root, [root / "scratch"])
    found = gate.cmake_files(root)
    assert root in opened
    assert [p.relative_to(root).as_posix() for p in found] == [
        "CMakeLists.txt"
    ]


def test_any_other_error_reading_the_tree_stops_the_gate(
    gate: ModuleType, tmp_path: Path, monkeypatch: pytest.MonkeyPatch
) -> None:
    """Only a vanished directory is forgiven: a tree it cannot read is
    never a pass."""
    root = tree(tmp_path, {"native/CMakeLists.txt": "\n"})
    real = os.scandir

    def scandir(path: str | os.PathLike[str] | int = ".") -> object:
        if not isinstance(path, int) and Path(path) == root / "native":
            raise PermissionError(13, "Permission denied", str(path))
        return real(path)

    monkeypatch.setattr(os, "scandir", scandir)
    with pytest.raises(PermissionError):
        gate.cmake_files(root)


def test_a_new_conditional_test_with_no_else_is_refused(
    gate: ModuleType, tmp_path: Path
) -> None:
    tree(
        tmp_path,
        {
            "CMakeLists.txt": (
                "if(HAVE_X)\n  add_test(NAME t_x COMMAND t_x)\nendif()\n"
            )
        },
    )
    assert gate.problems(tmp_path) == [
        (
            "CMakeLists.txt:3",
            "if(HAVE_X): branch no else() does not register t_x",
        )
    ]


def test_a_test_renamed_in_one_branch_only_is_refused(
    gate: ModuleType, tmp_path: Path
) -> None:
    tree(
        tmp_path,
        {
            "CMakeLists.txt": (
                "if(HAVE_X)\n  add_test(NAME t_new COMMAND t_new)\nelse()\n  "
                + SKIP.format(name="t_old")
                + "\nendif()\n"
            )
        },
    )
    assert gate.problems(tmp_path) == [
        (
            "CMakeLists.txt:1",
            "if(HAVE_X): branch if(HAVE_X) does not register t_old",
        ),
        (
            "CMakeLists.txt:3",
            "if(HAVE_X): branch else() does not register t_new",
        ),
    ]


def test_a_conditional_subdirectory_that_registers_tests_is_refused(
    gate: ModuleType, tmp_path: Path
) -> None:
    files = {
        "sub/CMakeLists.txt": "add_test(NAME t_sub COMMAND t_sub)\n",
        "CMakeLists.txt": "if(HAVE_X)\n  add_subdirectory(sub)\nendif()\n",
    }
    tree(tmp_path, files)
    assert gate.problems(tmp_path) == [
        (
            "CMakeLists.txt:3",
            "if(HAVE_X): branch no else() does not register t_sub",
        )
    ]
    files["CMakeLists.txt"] = (
        "if(HAVE_X)\n  add_subdirectory(sub)\nelse()\n  "
        + SKIP.format(name="t_sub")
        + "\nendif()\n"
    )
    tree(tmp_path, files)
    assert gate.problems(tmp_path) == []


def test_a_conditional_subdirectory_the_gate_cannot_follow_is_refused(
    gate: ModuleType, tmp_path: Path
) -> None:
    tree(
        tmp_path,
        {
            "CMakeLists.txt": (
                "if(HAVE_X)\n  add_subdirectory(${SOMEWHERE})\nendif()\n"
            )
        },
    )
    [(where, what)] = gate.problems(tmp_path)
    assert where == "CMakeLists.txt:2"
    assert "cannot resolve" in what


def test_a_name_with_a_variable_matches_only_under_the_same_loop(
    gate: ModuleType, tmp_path: Path
) -> None:
    """The per-ISA shape: one list, iterated by both branches."""
    reg = (
        "foreach(_i ${LIST})\n add_test(NAME t_${_i} COMMAND t)\n"
        "endforeach()\n"
    )
    same = (
        "foreach(_i ${LIST})\n "
        + SKIP.format(name="t_${_i}")
        + "\nendforeach()\n"
    )
    restated = same.replace("${LIST}", "a b")
    tree(
        tmp_path,
        {"CMakeLists.txt": (f"if(X86)\n{reg}else()\n{same}endif()\n")},
    )
    assert gate.problems(tmp_path) == []
    tree(
        tmp_path,
        {"CMakeLists.txt": (f"if(X86)\n{reg}else()\n{restated}endif()\n")},
    )
    assert [what for _, what in gate.problems(tmp_path)] == [
        "if(X86): branch if(X86) does not register t_${_i} "
        "(inside foreach(_i a b))",
        "if(X86): branch else() does not register t_${_i} "
        "(inside foreach(_i ${LIST}))",
    ]


def test_a_branch_that_stops_the_configure_needs_no_registration(
    gate: ModuleType, tmp_path: Path
) -> None:
    """wfmgen_flag_matrix's shape: run it, refuse the configure, or skip."""
    tree(
        tmp_path,
        {
            "CMakeLists.txt": (
                "if(PY_RUNS)\n  add_test(NAME m COMMAND m)\n"
                'elseif(REQUIRE)\n  message(FATAL_ERROR "no python")\n'
                "else()\n  " + SKIP.format(name="m") + "\nendif()\n"
            )
        },
    )
    assert gate.problems(tmp_path) == []


def test_a_comment_naming_add_test_is_not_a_registration(
    gate: ModuleType, tmp_path: Path
) -> None:
    """The negative control: the refusals above are the registration's."""
    tree(
        tmp_path,
        {
            "CMakeLists.txt": (
                "if(HAVE_X)\n  # add_test(NAME t_x COMMAND t_x)\n"
                '  message(STATUS "add_test(NAME t_y)")\nendif()\n'
            )
        },
    )
    assert gate.problems(tmp_path) == []
    assert gate.counted(tmp_path) == 0
