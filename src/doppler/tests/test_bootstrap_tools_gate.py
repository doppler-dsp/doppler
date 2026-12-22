"""The ``[tools.*]`` sources of both bootstrap files, and the gate on them.

`scripts/check_bootstrap_tools.py` exists because of #3869: both files named
``just-runit:just-makeit``, a source the runner's site does not serve, so
just-runit's ``install`` failed on both. Each case seeds a root file, an
example and a jm template in a scratch directory, so the gate is tested
without touching the real ones, and each refused case asserts it goes RED.
"""

from __future__ import annotations

import importlib.util
import subprocess
import sys
from typing import TYPE_CHECKING

from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from pathlib import Path

REPO = repo_root(__file__)
SCRIPT = REPO / "scripts" / "check_bootstrap_tools.py"

_spec = importlib.util.spec_from_file_location("cbt", SCRIPT)
assert _spec is not None and _spec.loader is not None
cbt = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(cbt)

JM_URL = "https://just-buildit.github.io/just-makeit/install.sh"
#: The one allowed difference as the script declares it, and jm's value.
DEPS_OURS = cbt.ALLOWED["install-deps"][0]
DEPS_JM = "just-bashit:install-deps"


def _toml(tools: dict[str, str]) -> str:
    """A bootstrap.toml whose [tools.NAME] tables have these sources."""
    return "".join(
        f'[tools.{k}]\nsource = "{v}"\n\n' for k, v in tools.items()
    )


def _run(
    tmp: Path,
    root: dict[str, str],
    example: dict[str, str],
    template: dict[str, str],
) -> subprocess.CompletedProcess[str]:
    files = {}
    for name, tools in (
        ("root", root),
        ("example", example),
        ("template", template),
    ):
        f = tmp / f"{name}.toml"
        f.write_text(_toml(tools), encoding="utf-8")
        files[name] = f
    return subprocess.run(
        [
            sys.executable,
            str(SCRIPT),
            *(a for n, f in files.items() for a in (f"--{n}", str(f))),
        ],
        capture_output=True,
        text=True,
        check=False,
    )


ROOT_OK = {"install-deps": "just-runit:install-deps"}
EXAMPLE_OK = {"install-deps": DEPS_OURS, "just-makeit": JM_URL}
TEMPLATE = {"install-deps": DEPS_JM, "just-makeit": JM_URL}


def test_the_tree_as_committed_passes() -> None:
    """The real files against the pinned jm's own template."""
    r = subprocess.run(
        [sys.executable, str(SCRIPT)],
        capture_output=True,
        text=True,
        check=False,
    )
    assert r.returncode == 0, r.stdout
    assert "bootstrap-tools-check: OK" in r.stdout


def test_seeded_good_files_pass(tmp_path: Path) -> None:
    r = _run(tmp_path, ROOT_OK, EXAMPLE_OK, TEMPLATE)
    assert r.returncode == 0, r.stdout


def test_the_dead_jm_source_is_refused_in_the_example(
    tmp_path: Path,
) -> None:
    """#3869's own value, put back."""
    ex = dict(EXAMPLE_OK, **{"just-makeit": "just-runit:just-makeit"})
    r = _run(tmp_path, ROOT_OK, ex, TEMPLATE)
    assert r.returncode == 1
    assert "[tools.just-makeit] source is `just-runit:just-makeit`" in (
        r.stdout
    )
    assert JM_URL in r.stdout  # it names what jm writes


def test_a_jm_table_in_the_root_is_refused(tmp_path: Path) -> None:
    """Even with jm's working URL: a second source for jm."""
    root = dict(ROOT_OK, **{"just-makeit": JM_URL})
    r = _run(tmp_path, root, EXAMPLE_OK, TEMPLATE)
    assert r.returncode == 1
    assert "bootstrap.toml: [tools.just-makeit] has a source" in r.stdout
    assert "second source" in r.stdout


def test_a_root_without_install_deps_is_refused(tmp_path: Path) -> None:
    r = _run(tmp_path, {}, EXAMPLE_OK, TEMPLATE)
    assert r.returncode == 1
    assert "[tools.install-deps] has no source" in r.stdout


def test_a_difference_not_in_the_table_is_refused(tmp_path: Path) -> None:
    tpl = dict(TEMPLATE, **{"just-makeit": JM_URL + "?v=2"})
    r = _run(tmp_path, ROOT_OK, EXAMPLE_OK, tpl)
    assert r.returncode == 1
    assert "add an ALLOWED entry naming the upstream issue" in r.stdout


def test_an_allowed_entry_the_example_does_not_carry_is_refused(
    tmp_path: Path,
) -> None:
    ex = dict(EXAMPLE_OK, **{"install-deps": "just-runit:other"})
    r = _run(tmp_path, ROOT_OK, ex, TEMPLATE)
    assert r.returncode == 1
    assert f"ALLOWED allows `{DEPS_OURS}`" in r.stdout


def test_an_entry_goes_stale_once_jm_agrees(tmp_path: Path) -> None:
    """The jm bump that fixes the template makes the entry an error, so it
    is deleted with that bump rather than left behind."""
    tpl = dict(TEMPLATE, **{"install-deps": DEPS_OURS})
    r = _run(tmp_path, ROOT_OK, EXAMPLE_OK, tpl)
    assert r.returncode == 1
    assert "ALLOWED['install-deps'] is stale" in r.stdout
    assert "delete the entry" in r.stdout


def test_a_table_jm_stops_writing_is_refused(tmp_path: Path) -> None:
    tpl = {"install-deps": DEPS_JM}
    r = _run(tmp_path, ROOT_OK, EXAMPLE_OK, tpl)
    assert r.returncode == 1
    assert "writes no such table" in r.stdout


def test_every_allowed_entry_names_a_filed_issue() -> None:
    """An entry's issue is a real number, never the placeholder."""
    for key, (_, issue) in cbt.ALLOWED.items():
        assert issue.startswith("just-buildit/just-makeit#"), key
        assert issue.rsplit("#", 1)[1].isdigit(), (key, issue)
