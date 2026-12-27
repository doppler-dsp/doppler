"""The receiver's diagrams are what their script draws.

The block diagram was first written by a script nobody committed and then
edited by hand, so no one could redraw it. ``gen_receiver_diagrams.py`` now
owns every picture it lists, and these tests hold its check: green on the
committed files, red on an edited or a missing one.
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

pytest.importorskip("matplotlib", reason="its font metrics set the widths")

SCRIPTS = repo_root(__file__) / "scripts"


def _load(name: str) -> ModuleType:
    spec = importlib.util.spec_from_file_location(name, SCRIPTS / f"{name}.py")
    assert spec and spec.loader
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


@pytest.fixture
def gen(monkeypatch: pytest.MonkeyPatch) -> ModuleType:
    monkeypatch.setattr(sys, "path", [str(SCRIPTS), *sys.path])
    return _load("gen_receiver_diagrams")


def _run(gen: ModuleType, mode: str, mp: pytest.MonkeyPatch) -> int:
    mp.setattr(sys, "argv", ["gen_receiver_diagrams.py", mode])
    return gen.main()


def test_the_committed_diagrams_are_current(gen, monkeypatch):
    assert _run(gen, "--check", monkeypatch) == 0


@pytest.mark.parametrize("harm", ["edit", "delete"])
def test_a_hand_edit_or_a_missing_file_is_red(
    gen, harm: str, tmp_path: Path, monkeypatch, capsys
):
    monkeypatch.setattr(gen, "ASSETS", tmp_path)
    assert _run(gen, "--write", monkeypatch) == 0
    assert _run(gen, "--check", monkeypatch) == 0
    victim = tmp_path / next(iter(gen.DIAGRAMS))
    if harm == "edit":
        text = victim.read_text(encoding="utf-8")
        victim.write_text(
            text.replace("Coast", "Hold", 1).replace("COAST", "HOLD", 1),
            encoding="utf-8",
        )
    else:
        victim.unlink()
    assert _run(gen, "--check", monkeypatch) == 1
    assert victim.name in capsys.readouterr().err


def test_the_drawing_module_examples_hold():
    result = doctest.testmod(_load("svg_diagram"))
    assert result.attempted > 0
    assert result.failed == 0
