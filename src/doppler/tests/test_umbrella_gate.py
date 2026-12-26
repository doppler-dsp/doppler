"""The umbrella-header gate, exercised over a seeded tree.

``scripts/check_umbrella.py`` (``make lint-umbrella``) holds two rules
(#4136): ``doppler/doppler.h`` reaches every public header or the header is
named with the reason it stays out, and a C example that includes four or
more doppler headers includes the umbrella instead. Each case breaks one
thing in a tree that passes, and the tree that passes is its control.
"""

from __future__ import annotations

import doctest
import importlib.util
import sys
from typing import TYPE_CHECKING

import pytest

from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from pathlib import Path
    from types import ModuleType

REPO = repo_root(__file__)
SCRIPTS = REPO / "scripts"

EMPTY = (
    "/** @file */\n#ifndef M_H\n#define M_H\n"
    '#include "doppler/a/a_core.h"\n'
    '#ifdef __cplusplus\nextern "C" {\n#endif\n'
    "/* Declare module-level functions here. */\n"
    "#ifdef __cplusplus\n}\n#endif\n#endif\n"
)


def _w(root: Path, rel: str, text: str) -> None:
    path = root / rel
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8")


@pytest.fixture
def gate(monkeypatch: pytest.MonkeyPatch) -> ModuleType:
    monkeypatch.setattr(sys, "path", [str(SCRIPTS), *sys.path])
    spec = importlib.util.spec_from_file_location(
        "_t_check_umbrella", SCRIPTS / "check_umbrella.py"
    )
    assert spec is not None and spec.loader is not None
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    names = ("doppler/glue.h", "doppler/seam.h")
    monkeypatch.setattr(mod, "LEFT_OUT", dict.fromkeys(names, "a reason"))
    return mod


@pytest.fixture
def tree(tmp_path: Path) -> Path:
    inc = "native/inc/doppler"
    _w(tmp_path, f"{inc}/doppler.h", '#include "doppler/a/a_core.h"\n')
    _w(tmp_path, f"{inc}/a/a_core.h", '#include "doppler/b.h"\nint a;\n')
    _w(tmp_path, f"{inc}/b.h", "int b;\n")
    _w(tmp_path, f"{inc}/glue.h", "int glue;\n")
    _w(tmp_path, f"{inc}/seam.h", "int seam;\n")
    _w(tmp_path, f"{inc}/a/a_private.h", "int p;\n")
    _w(tmp_path, f"{inc}/m/m_core.h", EMPTY)
    _w(
        tmp_path,
        "native/examples/small.c",
        "".join(f'#include "doppler/{h}.h"\n' for h in "xyz")
        + '/*\n#include "doppler/w.h"\n*/\n',
    )
    _w(
        tmp_path,
        "native/examples/large.c",
        '#include <doppler/doppler.h>\n#include "doppler/glue.h"\n',
    )
    return tmp_path


def test_the_seeded_tree_passes(
    gate: ModuleType, tree: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    assert gate.main(["--root", str(tree)]) == 0, capsys.readouterr().err


CASES = [
    (
        "public-header-not-reached",
        "native/inc/doppler/new/new.h",
        "int n;\n",
        "new/new.h: public, and doppler/doppler.h does not reach it",
    ),
    (
        "module-header-gains-a-function",
        "native/inc/doppler/m/m_core.h",
        EMPTY.replace("/* Declare", "int m (void); /* Declare"),
        "m/m_core.h: public, and",
    ),
    (
        "include-only-in-a-comment",
        "native/inc/doppler/a/a_core.h",
        '/*\n#include "doppler/b.h"\n*/\nint a;\n',
        "doppler/b.h: public, and",
    ),
    (
        "named-header-now-reached",
        "native/inc/doppler/b.h",
        '#include "doppler/seam.h"\n',
        "LEFT_OUT names doppler/seam.h, which the umbrella reaches",
    ),
    (
        "example-with-four",
        "native/examples/small.c",
        "".join(f'#include "doppler/{h}.h"\n' for h in "wxyz"),
        "small.c: includes 4 doppler headers",
    ),
    (
        "example-repeats-the-umbrella",
        "native/examples/large.c",
        '#include <doppler/doppler.h>\n#include "doppler/b.h"\n',
        "large.c: includes doppler/b.h, which",
    ),
]


@pytest.mark.parametrize(
    ("rel", "text", "said"),
    [c[1:] for c in CASES],
    ids=[c[0] for c in CASES],
)
def test_one_break_is_one_problem(
    gate: ModuleType,
    tree: Path,
    capsys: pytest.CaptureFixture[str],
    rel: str,
    text: str,
    said: str,
) -> None:
    _w(tree, rel, text)
    assert gate.main(["--root", str(tree)]) == 1
    (line,) = capsys.readouterr().err.splitlines()
    assert said in line


def test_a_named_header_that_is_gone_is_stale(
    gate: ModuleType, tree: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    (tree / "native/inc/doppler/glue.h").unlink()
    _w(tree, "native/examples/large.c", "#include <doppler/doppler.h>\n")
    assert gate.main(["--root", str(tree)]) == 1
    assert "which is no header here" in capsys.readouterr().err


def test_an_empty_tree_is_not_a_pass(gate: ModuleType, tmp_path: Path) -> None:
    assert gate.main(["--root", str(tmp_path)]) == 1


def test_the_doctests_hold(gate: ModuleType) -> None:
    result = doctest.testmod(gate)
    assert result.attempted > 0
    assert result.failed == 0
