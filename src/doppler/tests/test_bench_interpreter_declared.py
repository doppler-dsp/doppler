"""The bench interpreter: one declared home, `[bench] python`, and a refusal
for a venv on another patch (scripts/python_versions.py --bench).

A bench run's numbers are one interpreter's, so the bench targets derive
UV_PYTHON from the declaration, never from whichever venv happens to exist.
The failing case: a venv already on 3.14 where 3.13 is declared, which a
run would otherwise measure on without saying so.
"""

from __future__ import annotations

import subprocess
import sys
from typing import TYPE_CHECKING

try:
    import tomllib
except ModuleNotFoundError:  # Python 3.9 and 3.10
    import tomli as tomllib

import pytest

from doppler.tests._platform import posix_only
from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from pathlib import Path

REPO = repo_root(__file__)
SCRIPT = REPO / "scripts" / "python_versions.py"


def _declared() -> str:
    """The `[bench] python` the repo declares, read from its one home."""
    text = (REPO / "benchmarks" / "machines.toml").read_text(encoding="utf-8")
    return tomllib.loads(text)["bench"]["python"]


def _off_patch(version: str) -> str:
    """The same minor with the next patch: a venv the check must refuse."""
    major, minor, patch = version.split(".")
    return f"{major}.{minor}.{int(patch) + 1}"


def _machines(tmp: Path, body: str) -> Path:
    p = tmp / "machines.toml"
    p.write_text(body, encoding="utf-8")
    return p


def _venv(tmp: Path, version: str) -> Path:
    """A venv whose python reports ``version``, as a real one would.

    `--bench` asks the venv's own interpreter, so the stand-in is a script
    that prints the version; pyvenv.cfg is written too, for `--dev`.
    """
    v = tmp / ".venv"
    (v / "bin").mkdir(parents=True)
    py = v / "bin" / "python"
    py.write_text(f"#!/bin/sh\necho {version}\n", encoding="utf-8")
    py.chmod(0o755)
    (v / "pyvenv.cfg").write_text(f"version_info = {version}\n")
    return v


def _bench(*args: str):
    return subprocess.run(
        [sys.executable, str(SCRIPT), "--bench", *args],
        capture_output=True,
        text=True,
        check=False,
    )


def test_the_repo_declares_the_bench_interpreter() -> None:
    r = _bench("--machines", str(REPO / "benchmarks" / "machines.toml"))
    assert r.returncode == 0, r.stderr
    assert r.stdout.strip() == "3.13.13"


@posix_only("the stand-in venv interpreter is a POSIX shell script")
def test_a_venv_on_another_minor_is_refused(tmp_path: Path) -> None:
    """A 3.14 venv where 3.13 is declared is refused, and the message names
    both, never keeps the venv, and never rebuilds it."""
    m = _machines(tmp_path, '[bench]\npython = "3.13.13"\n')
    r = _bench("--machines", str(m), "--venv", str(_venv(tmp_path, "3.14.10")))
    assert r.returncode == 1
    assert r.stdout == ""
    assert "the bench venv" in r.stderr
    assert "runs 3.14.10" in r.stderr
    assert "declares 3.13.13" in r.stderr
    assert "never kept or rebuilt silently" in r.stderr


@posix_only("the stand-in venv interpreter is a POSIX shell script")
def test_a_venv_on_another_patch_is_refused(tmp_path: Path) -> None:
    """The exact-patch failing case: 3.13.12 is refused where 3.13.13 is
    declared, because the declaration promises a patch level, not a minor."""
    m = _machines(tmp_path, '[bench]\npython = "3.13.13"\n')
    r = _bench("--machines", str(m), "--venv", str(_venv(tmp_path, "3.13.12")))
    assert r.returncode == 1, r.stdout
    assert "runs 3.13.12" in r.stderr
    assert "declares 3.13.13" in r.stderr


@posix_only("the stand-in venv interpreter is a POSIX shell script")
def test_a_venv_with_no_working_python_is_refused(tmp_path: Path) -> None:
    v = tmp_path / ".venv"
    (v / "bin").mkdir(parents=True)
    m = _machines(tmp_path, '[bench]\npython = "3.13.13"\n')
    r = _bench("--machines", str(m), "--venv", str(v))
    assert r.returncode == 1
    assert "no working interpreter" in r.stderr


@posix_only("the stand-in venv interpreter is a POSIX shell script")
def test_a_venv_on_the_declared_patch_is_used(tmp_path: Path) -> None:
    m = _machines(tmp_path, '[bench]\npython = "3.13.13"\n')
    r = _bench("--machines", str(m), "--venv", str(_venv(tmp_path, "3.13.13")))
    assert r.returncode == 0, r.stderr
    assert r.stdout.strip() == "3.13.13"


def test_no_declaration_is_refused(tmp_path: Path) -> None:
    m = _machines(tmp_path, "# nothing declared\n")
    r = _bench("--machines", str(m))
    assert r.returncode == 1
    assert "has no [bench] python" in r.stderr


@pytest.mark.parametrize("bad", ['"3.13"', '"three"', '"3.13.13 "'])
def test_a_malformed_value_is_refused(tmp_path: Path, bad: str) -> None:
    m = _machines(tmp_path, f"[bench]\npython = {bad}\n")
    r = _bench("--machines", str(m))
    assert r.returncode == 1, f"{bad} is not an exact 3.N.M, yet it was taken"
    assert "[bench] python" in r.stderr


@posix_only("the stand-in venv interpreter is a POSIX shell script")
def test_dev_is_unchanged_by_the_declaration(tmp_path: Path) -> None:
    """Non-bench targets keep `--dev`: the newest supported, which keeps a
    supported venv. The declaration does not reach them.

    Failing case: a `--dev` that took the declared interpreter would print
    3.13 for this 3.14.10 venv, not 3.14. Sabotage (`--dev` returns the
    declared value) turns this red.
    """
    r = subprocess.run(
        [
            sys.executable,
            str(SCRIPT),
            "--dev",
            "--venv",
            str(_venv(tmp_path, "3.14.10")),
        ],
        capture_output=True,
        text=True,
        check=False,
    )
    assert r.returncode == 0, r.stderr
    assert r.stdout.strip() == "3.14"


@posix_only("the stand-in venv interpreter is a POSIX shell script")
def test_the_refusal_names_the_uv_python_that_rebuilds_the_venv(
    tmp_path: Path,
) -> None:
    """The refusal's advice must work from a fresh clone.

    Failing case: advice that says only "remove .venv" sends a clone back
    into the Makefile's --dev probe, which rebuilds .venv on the dev default
    (3.14) and refuses again. Naming UV_PYTHON=<declared> is the one rebuild
    that passes. Sabotage: restore the old message and this goes red.
    """
    declared = _declared()
    r = subprocess.run(
        [
            sys.executable,
            str(SCRIPT),
            "--bench",
            "--venv",
            str(_venv(tmp_path, _off_patch(declared))),
        ],
        capture_output=True,
        text=True,
        check=False,
    )
    assert r.returncode == 1
    assert f"UV_PYTHON={declared}" in r.stderr, r.stderr
