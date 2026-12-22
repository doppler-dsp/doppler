"""The complex-include gate: native/ C reaches <complex.h> through the mapper.

``scripts/check_complex_include.py`` refuses a direct ``#include
<complex.h>`` anywhere under ``native/`` but ``doppler/dp_complex.h``, whose
mapping is what makes ``crealf`` and friends compile on Windows (#3803).
"""

from __future__ import annotations

import importlib.util
import subprocess
import sys
from typing import TYPE_CHECKING

import pytest

from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from pathlib import Path
    from types import ModuleType

REPO = repo_root(__file__)
SCRIPT = REPO / "scripts" / "check_complex_include.py"
DIRECT = "#" + "include <complex.h>\n"


@pytest.fixture(scope="module")
def gate() -> ModuleType:
    """The gate script, loaded as a module."""
    spec = importlib.util.spec_from_file_location("complex_include", SCRIPT)
    assert spec is not None and spec.loader is not None
    mod = importlib.util.module_from_spec(spec)
    sys.modules[spec.name] = mod
    spec.loader.exec_module(mod)
    return mod


def mapped_tree(root: Path, files: dict[str, str]) -> Path:
    """A tree with the mapper in place and *files* beside it."""
    files = {"native/inc/doppler/dp_complex.h": DIRECT, **files}
    for rel, text in files.items():
        (root / rel).parent.mkdir(parents=True, exist_ok=True)
        (root / rel).write_text(text, encoding="utf-8")
    return root


def run(root: Path) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        [sys.executable, str(SCRIPT), str(root)],
        capture_output=True,
        text=True,
    )


def test_nothing_in_native_includes_complex_h_but_the_mapper(
    gate: ModuleType,
) -> None:
    """The tree as `make lint-complex-include` reads it.

    Sabotage: putting ``<complex.h>`` back in any converted file, such as
    native/tests/dp_round_test.h, turns this red.
    """
    assert gate.includers(REPO) == []
    assert run(REPO).returncode == 0


@pytest.mark.parametrize(
    "rel",
    [
        "native/tests/dp_new_test.h",
        "native/src/x/x_core.c",
        "native/examples/demo.c",
    ],
)
def test_a_direct_include_is_refused(tmp_path: Path, rel: str) -> None:
    """The matrix DFT shape: a test header that includes it directly."""
    r = run(mapped_tree(tmp_path, {rel: "/* x */\n  # include <complex.h>\n"}))
    assert r.returncode == 1, r.stdout
    assert f"{rel}:2: includes <complex.h>" in r.stdout


def test_the_mapper_and_prose_are_not_includes(tmp_path: Path) -> None:
    """The negative controls: the mapper itself, and a comment showing it."""
    r = run(
        mapped_tree(
            tmp_path,
            {
                "native/tests/t.h": " * "
                + DIRECT
                + '#include "doppler/dp_complex.h"\n',
                "docs/page.c": DIRECT,
            },
        )
    )
    assert r.returncode == 0, r.stdout


def test_a_tree_without_the_mapper_has_not_passed(tmp_path: Path) -> None:
    """A read that found nothing to read is not a pass."""
    (tmp_path / "native").mkdir()
    r = run(tmp_path)
    assert r.returncode == 1
    assert "has not passed" in r.stdout
