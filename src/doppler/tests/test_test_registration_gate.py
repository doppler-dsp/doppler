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
import sys
from typing import TYPE_CHECKING

import pytest

from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from pathlib import Path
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
