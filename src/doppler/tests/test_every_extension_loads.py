"""Every built extension loads, each in an interpreter of its own.

An extension that calls a function nothing on its link line defines still
builds: the loader is the first to say so, when a user imports it. Importing
the packages does not find it, because a package may load an extension only
when it is needed, as ``doppler.wfm`` does with ``wfm_sink`` (doppler#4122).

A fresh interpreter each time, and the extension loaded from its file with
none of its package first: in a shared process, one loaded earlier can bring
in what a later one forgot to link.
"""

from __future__ import annotations

import subprocess
import sys
from typing import TYPE_CHECKING

import pytest

from doppler.tests._repo import extensions

if TYPE_CHECKING:
    from pathlib import Path

_LOAD = """
import importlib.util, sys
spec = importlib.util.spec_from_file_location(sys.argv[1], sys.argv[2])
spec.loader.exec_module(importlib.util.module_from_spec(spec))
"""


def _name(path: Path) -> str:
    """The import name of an extension, from where it was built."""
    return f"doppler.{path.parent.name}.{path.name.split('.')[0]}"


def test_there_are_extensions_to_load() -> None:
    """With none built, the test below has no case and says nothing."""
    assert extensions(), "no extension is built: run `make pyext`"


@pytest.mark.parametrize("path", extensions(), ids=_name)
def test_an_extension_loads_alone(path: Path) -> None:
    done = subprocess.run(
        [sys.executable, "-c", _LOAD, _name(path), str(path)],
        capture_output=True,
        text=True,
        check=False,
    )
    assert done.returncode == 0, done.stderr
