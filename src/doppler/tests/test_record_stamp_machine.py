"""A record stamp names no machine, and takes its CPU from one function.

The record stamp is published with every run. A host name in it is a machine
name in a public repository, so the stamp has two rules, both checked here:

- ``require_toolchain`` refuses any stamp that carries a top-level
  ``machine`` key, at every schema, so a record with one fails ``--check``
  rather than publishing it;
- ``run_stamp`` writes no ``machine`` key, and writes ``cpu_model`` from
  ``bench_levels.cpu_model``, the one function the benchmark labels use.

Each test has a failing case: the refusal test feeds a stamp that has the
field, and the writer test would see the field if ``run_stamp`` wrote it
(sabotage: restoring the platform's node name turns it red).
"""

from __future__ import annotations

import importlib.util
import sys
from typing import TYPE_CHECKING, Any

import pytest

from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from pathlib import Path
    from types import ModuleType

REPO = repo_root(__file__)
SCRIPT = REPO / "docs/design/_record_blocks.py"

#: A complete toolchain, as `toolchain` writes one.
FULL = {
    "compiler": "GNU 16.2.1",
    "compiler_path": "/usr/bin/cc",
    "libc": "glibc 2.44",
    "build_type": "Release",
    "c_flags": "-O3 -DNDEBUG",
    "native": "OFF",
}


@pytest.fixture(scope="module")
def record() -> ModuleType:
    """The shared record module, loaded as the records load it."""
    spec = importlib.util.spec_from_file_location("record_blocks", SCRIPT)
    assert spec is not None and spec.loader is not None
    mod = importlib.util.module_from_spec(spec)
    sys.modules[spec.name] = mod
    spec.loader.exec_module(mod)
    return mod


@pytest.mark.parametrize(
    "stamp",
    [
        pytest.param({"stamp_schema": 1, "machine": "box-a"}, id="schema-1"),
        pytest.param(
            {"stamp_schema": 2, "machine": "box-a", "toolchain": FULL},
            id="schema-2",
        ),
        pytest.param(
            {"stamp_schema": 3, "machine": "box-a", "toolchain": FULL},
            id="schema-3",
        ),
    ],
)
def test_a_stamp_that_names_a_machine_is_refused(
    record: ModuleType, stamp: dict[str, Any]
) -> None:
    """The refusal holds at every schema: the field is never published."""
    with pytest.raises(SystemExit, match="carries a machine field"):
        record.require_toolchain("meta.json", stamp)


def test_a_stamp_without_a_machine_passes(record: ModuleType) -> None:
    """The negative control: the same stamp minus the field is accepted, so
    the refusal above is the field's doing and not the schema's."""
    record.require_toolchain(
        "meta.json", {"stamp_schema": 3, "toolchain": dict(FULL)}
    )


def test_the_writer_names_no_machine(
    record: ModuleType, tmp_path: Path, monkeypatch: pytest.MonkeyPatch
) -> None:
    """``run_stamp`` writes schema 3 and no ``machine`` key.

    The validator and source are temporary files, with the source older than
    the validator, so the staleness check passes. ``git`` and ``toolchain``
    are replaced: the stamp's content is what is under test, not the tree's.
    """
    source = tmp_path / "src.c"
    source.write_text("int main(void) { return 0; }\n", encoding="utf-8")
    validator = tmp_path / "validate"
    validator.write_text("#!/bin/sh\n", encoding="utf-8")
    validator.touch()
    monkeypatch.setattr(record, "git", lambda *_a: "abc123def")
    monkeypatch.setattr(record, "toolchain", lambda _b: dict(FULL))

    stamp = record.run_stamp(REPO, validator, source)

    assert "machine" not in stamp
    assert stamp["stamp_schema"] == record.STAMP_SCHEMA == 3
    record.require_toolchain("meta.json", stamp)


def test_the_writer_takes_its_cpu_from_the_shared_function(
    record: ModuleType,
) -> None:
    """One function answers for the benchmark labels and the record stamp:
    the record's ``cpu_model`` is bench_levels', not a copy of it."""
    bench_levels = sys.modules["bench_levels"]
    assert record.cpu_model is bench_levels.cpu_model


def test_load_average_is_null_where_the_platform_has_none(
    record: ModuleType, monkeypatch: pytest.MonkeyPatch
) -> None:
    """Windows has no ``os.getloadavg``: the stamp records null there, not a
    crash. Removing the attribute simulates that platform on any host. The
    negative control is a platform that has the call: it is put there by
    the test, since the host running this may itself be Windows, and its
    three figures come back rounded to two places."""
    import os

    monkeypatch.setattr(
        os, "getloadavg", lambda: (0.123, 1.456, 2.789), raising=False
    )
    assert record.load_avg() == [0.12, 1.46, 2.79]
    monkeypatch.delattr(os, "getloadavg")
    assert record.load_avg() is None
