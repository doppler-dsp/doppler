"""The hostname gate's source leg: tracked code does not read the hostname.

A tracked file must never be given a machine's hostname (#3858). The file
leg of ``scripts/check_tracked_hostnames.py`` finds a name it knows, but a
validator that stamps its sweep with the hostname writes a name only the
sweep machine knows, or one since retired, and that leg passes over it. So
the gate also refuses the read itself, in tracked code of each kind, unless
the file is in ``HOSTNAME_READS_ALLOWED`` with the reason it writes no
tracked file. This leg needs no machine names, so CI runs it too.

Every sample below is assembled from two halves, so this file holds no read
of its own for the leg to find.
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
SCRIPT = REPO / "scripts" / "check_tracked_hostnames.py"

#: One read per kind of file the leg scans.
READS = [
    pytest.param("v.py", "who = platform" + ".node()", id="python-platform"),
    pytest.param(
        "s.py", "who = socket" + ".gethostname()", id="python-socket"
    ),
    pytest.param("u.py", "who = os.uname().node" + "name", id="python-uname"),
    pytest.param("r.sh", 'echo "$(host' + 'name)"', id="shell"),
    pytest.param("Makefile", "WHO := $(shell host" + "name)", id="make"),
    pytest.param("g.c", "gethost" + "name (buf, sizeof buf);", id="c-posix"),
    pytest.param("w.c", "GetComputer" + "NameA (b, &n);", id="c-windows"),
    pytest.param("p.ps1", "$who = $env:COMPUTER" + "NAME", id="powershell"),
]

#: Text that mentions a hostname read, or describes a machine another way.
NOT_READS = [
    pytest.param("m.c", "/* gethost" + "name() is POSIX */", id="c-comment"),
    pytest.param("d.md", "who = platform" + ".node()", id="not-code"),
    pytest.param("n.py", "who = cpu_model()", id="cpu-model"),
]


@pytest.fixture(scope="module")
def gate() -> ModuleType:
    """The gate script, loaded as a module."""
    spec = importlib.util.spec_from_file_location("tracked_hostnames", SCRIPT)
    assert spec is not None and spec.loader is not None
    mod = importlib.util.module_from_spec(spec)
    sys.modules[spec.name] = mod
    spec.loader.exec_module(mod)
    return mod


def test_the_tree_reads_no_hostname_outside_the_allowed_files(
    gate: ModuleType,
) -> None:
    """The leg on this checkout, as `make lint-tracked-hostnames` runs it.

    Sabotage: restoring the hostname in the async DSSS receiver's
    validate.py turns this red, naming the file and line.
    """
    own = SCRIPT.relative_to(REPO).as_posix()
    tracked = [p for p in gate.tracked_files(REPO) if p != own]
    assert gate.hostname_reads(REPO, tracked) == []


@pytest.mark.parametrize(("name", "line"), READS)
def test_a_read_in_tracked_code_is_refused(
    gate: ModuleType, tmp_path: Path, name: str, line: str
) -> None:
    (tmp_path / name).write_text(f"x\n{line}\n", encoding="utf-8")
    assert gate.hostname_reads(tmp_path, [name], allowed={}) == [
        f"reads the hostname: {name}:2"
    ]


@pytest.mark.parametrize(("name", "line"), NOT_READS)
def test_a_mention_or_another_identity_passes(
    gate: ModuleType, tmp_path: Path, name: str, line: str
) -> None:
    """The negative controls: the refusal above is the read's doing."""
    (tmp_path / name).write_text(f"{line}\n", encoding="utf-8")
    assert gate.hostname_reads(tmp_path, [name], allowed={}) == []


def test_an_allowed_reader_passes_and_a_stale_allowance_fails(
    gate: ModuleType, tmp_path: Path
) -> None:
    """The allowance is a ratchet like the exempt list: it only shrinks."""
    (tmp_path / "keep.py").write_text(
        "own = socket" + ".gethostname()\n", encoding="utf-8"
    )
    (tmp_path / "done.py").write_text("own = None\n", encoding="utf-8")
    allowed = {"keep.py": "why", "done.py": "why", "gone.py": "why"}
    assert gate.hostname_reads(tmp_path, ["keep.py", "done.py"], allowed) == [
        "stale allowance (no longer reads the hostname): done.py",
        "stale allowance (not tracked): gone.py",
    ]
