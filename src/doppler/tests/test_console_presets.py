"""Every receiver class has a screen in the console, and no screen has none.

A preset (``native/src/console/presets/*.view``) names the classes it is for
on its ``for`` line. That its values are those the receiver sends is
``native/tests/console/test_console_presets.c``.
"""

from __future__ import annotations

import ast
import re
from typing import TYPE_CHECKING

from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from pathlib import Path

REPO = repo_root()

#: Receivers that don't show their values yet, each with the step of
#: docs/design/live-view.md that brings its preset. It only gets shorter: a
#: new receiver comes with a preset.
NOT_YET = {
    "MpskReceiver": "step 5",
    "MpskReceiverR": "step 5",
    "BpskReceiver": "step 5",
    "DsssReceiver": "step 6",
    "DsssBurstReceiver": "step 7",
}


def _receivers(root: Path) -> set[str]:
    """The public classes that are a receiver or a pool of them, by name."""
    return {
        node.name
        for stub in (root / "src/doppler").glob("*/*.pyi")
        for node in ast.parse(stub.read_text("utf-8")).body
        if isinstance(node, ast.ClassDef)
        and re.search(r"(Receiver|ReceiverR|Pool)$", node.name)
        and not node.name.startswith("_")
    }


def _served(root: Path) -> dict[str, str]:
    """Each class that a preset is for, and the preset."""
    out: dict[str, str] = {}
    for view in sorted((root / "native/src/console/presets").glob("*.view")):
        line = re.search(r"^for\s*=\s*(.+)$", view.read_text("utf-8"), re.M)
        assert line, f"{view.name} has no line `for = <classes>`"
        for name in re.split(r"\s*,\s*", line[1].strip()):
            assert name not in out, f"{name}: in {out[name]} and {view.stem}"
            out[name] = view.stem
    return out


def _faults(
    receivers: set[str], served: set[str], not_yet: set[str]
) -> list[str]:
    return [
        *(f"{n}: no preset is for it" for n in receivers - served - not_yet),
        *(
            f"{n}: a preset is for it, and there is no such class"
            for n in served - receivers
        ),
        *(f"{n}: take it off NOT_YET" for n in not_yet & served),
        *(
            f"{n}: on NOT_YET, and there is no such class"
            for n in not_yet - receivers
        ),
    ]


def test_every_receiver_has_a_preset() -> None:
    receivers, served = _receivers(REPO), set(_served(REPO))
    assert len(receivers) >= 9
    assert _faults(receivers, served, set(NOT_YET)) == []


def test_it_sees_each_fault() -> None:
    def one(r: str, s: str, n: str) -> list[str]:
        return _faults(set(r.split()), set(s.split()), set(n.split()))

    assert one("A B", "A", "B") == []
    assert one("A B", "A", "") == ["B: no preset is for it"]
    assert "no such class" in one("A", "A B", "")[0]
    assert "take it off" in one("A", "A", "A")[0]
    assert "no such class" in one("A", "A", "B")[0]
