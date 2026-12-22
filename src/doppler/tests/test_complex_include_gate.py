"""The complex-include gate: C reaches <complex.h> through the mapper.

``scripts/check_complex_include.py`` refuses a direct ``#include
<complex.h>`` anywhere under ``native/`` but ``doppler/dp_complex.h``, and
in the consumer programs meant to build on Windows (#3874). The mapping is
what makes ``crealf`` and friends compile there (#3803).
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
CONSUMERS = ("example-projects/standalone", "tests/install/stream-consumer")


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
    """A tree with the mapper and every consumer in place, plus *files*."""
    files = {
        "native/inc/doppler/dp_complex.h": DIRECT,
        **{f"{d}/CMakeLists.txt": "" for d in CONSUMERS},
        **files,
    }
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


def test_nothing_checked_includes_complex_h_but_the_mapper(
    gate: ModuleType,
) -> None:
    """The tree as `make lint-complex-include` reads it.

    Sabotage: putting ``<complex.h>`` back in any converted file, such as
    native/tests/dp_round_test.h or example-projects/standalone/main.c,
    turns this red.
    """
    assert gate.includers(REPO) == []
    assert run(REPO).returncode == 0


@pytest.mark.parametrize(
    "rel",
    [
        "native/tests/dp_new_test.h",
        "native/src/x/x_core.c",
        "native/examples/demo.c",
        "example-projects/standalone/main.c",
        "tests/install/stream-consumer/app.c",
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
                "example-projects/uno-q/main.c": DIRECT,
            },
        )
    )
    assert r.returncode == 0, r.stdout


@pytest.mark.parametrize("gone", CONSUMERS)
def test_a_renamed_consumer_has_not_passed(tmp_path: Path, gone: str) -> None:
    """A listed directory that moved away is a failure, not a clean read."""
    root = mapped_tree(tmp_path, {})
    (root / gone).rename(root / "moved")
    r = run(root)
    assert r.returncode == 1, r.stdout
    assert f"{gone} is not there" in r.stdout


def test_a_tree_without_the_mapper_has_not_passed(tmp_path: Path) -> None:
    """A read that found nothing to read is not a pass."""
    (tmp_path / "native").mkdir()
    r = run(tmp_path)
    assert r.returncode == 1
    assert "has not passed" in r.stdout
