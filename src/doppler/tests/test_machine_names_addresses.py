"""An address is not a machine name, and name matching compiles once.

Two properties of ``bench_report``:

- ``HostName`` values that are loopback names or IP literals are dropped from
  the derived names. ``HostName localhost`` in an ssh config would otherwise
  flag every file that says "localhost", on every machine that has the line.
  A ``Host`` alias is not an address and is kept as before.
- ``name_hits`` compiles one alternation per names set, not one pattern per
  name per file, and reports overlapping names exactly.
"""

from __future__ import annotations

import importlib.util
import sys
from typing import TYPE_CHECKING

from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from pathlib import Path
    from types import ModuleType

    import pytest

REPO = repo_root(__file__)
SCRIPT = REPO / "scripts" / "bench_report.py"


def _load() -> ModuleType:
    """bench_report as a module, so the test calls the real functions."""
    if str(REPO / "scripts") not in sys.path:
        sys.path.insert(0, str(REPO / "scripts"))
    spec = importlib.util.spec_from_file_location(
        "bench_report_addresses", SCRIPT
    )
    assert spec is not None and spec.loader is not None
    mod = importlib.util.module_from_spec(spec)
    sys.modules["bench_report_addresses"] = mod
    spec.loader.exec_module(mod)
    return mod


def _config(tmp_path: Path, text: str) -> Path:
    path = tmp_path / "ssh-config"
    path.write_text(text, encoding="utf-8")
    return path


def test_loopback_and_ip_hostnames_are_not_names(tmp_path: Path) -> None:
    """A HostName of localhost, 127.0.0.1, ::1 or any IP literal is an
    address. It is dropped, and the alias it belongs to is kept."""
    br = _load()
    config = _config(
        tmp_path,
        "Host local-alias\n    HostName localhost\n"
        "Host v4-alias\n    HostName 127.0.0.1\n"
        "Host v6-alias\n    HostName ::1\n"
        "Host lan-alias\n    HostName 10.0.0.9\n"
        "Host real-alias\n    HostName real-box.example\n",
    )
    names = br._ssh_config_names(config)
    assert "localhost" not in names
    assert "127.0.0.1" not in names
    assert "::1" not in names
    assert "10.0.0.9" not in names
    assert "real-box.example" in names
    assert {"local-alias", "v4-alias", "v6-alias", "lan-alias"} <= names


def test_a_file_that_says_localhost_is_not_flagged(tmp_path: Path) -> None:
    """The consequence the rule prevents: with ``HostName localhost`` in the
    config, a text that mentions localhost is not refused."""
    br = _load()
    names = br._ssh_config_names(
        _config(tmp_path, "Host local-alias\n    HostName localhost\n")
    )
    assert br.name_hits("the server binds to localhost:8080", names) == []


def test_name_hits_compiles_once_per_names_set(
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    """Five texts against one names set cost one ``re.compile``: the first
    call compiles the alternation and the other four reuse it. The count is
    taken from ``re.compile`` itself, not from the cache's attributes, so a
    sabotage that removes the cache reds this test by its count (five
    compiles) rather than by an AttributeError. The names are unique to this
    test, so no other test has already cached their alternation."""
    br = _load()
    names = {"compile-count-box-7", "compile-count-box-8"}
    compiled: list[str] = []
    real_compile = br.re.compile

    def counting(pattern, *args, **kwargs):
        compiled.append(pattern)
        return real_compile(pattern, *args, **kwargs)

    monkeypatch.setattr(br.re, "compile", counting)
    for text in (
        "a compile-count-box-7",
        "b compile-count-box-8",
        "c",
        "d compile-count-box-7",
        "e",
    ):
        br.name_hits(text, names)
    assert len(compiled) == 1


def test_overlapping_names_are_both_reported() -> None:
    """``a.b`` and ``b`` both occur in ``a.b`` (a dot is a boundary). A
    consuming match reports only ``a.b``; the zero-width form reports both."""
    br = _load()
    assert br.name_hits("a.b", {"a.b", "b"}) == ["a.b", "b"]


def test_an_empty_names_set_names_nothing() -> None:
    """With no names there is nothing to find, and no pattern is built."""
    br = _load()
    assert br.name_hits("anything at all", set()) == []
