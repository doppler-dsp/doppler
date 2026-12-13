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
from doppler.tests._python_patch import off_patch
from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from pathlib import Path

REPO = repo_root(__file__)
SCRIPT = REPO / "scripts" / "python_versions.py"


def _declared() -> str:
    """The `[bench] python` the repo declares, read from its one home."""
    text = (REPO / "benchmarks" / "machines.toml").read_text(encoding="utf-8")
    return tomllib.loads(text)["bench"]["python"]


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
    assert "the venv is not used" in r.stderr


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
            str(_venv(tmp_path, off_patch(declared))),
        ],
        capture_output=True,
        text=True,
        check=False,
    )
    assert r.returncode == 1
    assert f"UV_PYTHON={declared}" in r.stderr, r.stderr


_GUARDED_UV_RUN = (
    "bench",
    "bench-interleaved",
    "bench-ab",
    "bench-levels",
    "bench-preflight",
    "bench-publish",
)


@posix_only("runs the repo's make, whose recipes are POSIX shell")
@pytest.mark.parametrize("goal", _GUARDED_UV_RUN)
def test_a_guarded_target_resolves_the_declared_interpreter(
    goal: str, tmp_path: Path
) -> None:
    """Through make, each guarded target's UV_PYTHON is the declared one.

    The venv is absent, which is the case that creates one: the probe picks
    the interpreter that ``uv run`` will create .venv on. The expected value
    is ``python_versions.py --bench`` on the same path. Left out of
    BENCH_GOALS, a goal falls to the dev probe and resolves 3.14, so a goal
    dropped from the list is red here (#3709).

    The make is nested under an outer make's environment, so MAKEFLAGS and
    any UV_PYTHON or BUILD_DIR the caller exported are dropped first
    (nested_make_env), or the outer value would be the one measured.
    """
    from doppler.tests._repo import nested_make_env

    venv = tmp_path / "no-venv"
    env = nested_make_env("UV_PYTHON", "UV_PROJECT_ENVIRONMENT", "BUILD_DIR")
    env["UV_PROJECT_ENVIRONMENT"] = str(venv)
    # A makefile read after the Makefile prints the value make resolves:
    # ``--eval`` text runs before the Makefile defines UV_PYTHON, so it cannot.
    # PYTHON_EXECUTABLE on the command line skips the Makefile's parse-time
    # ``uv run`` probe, which would otherwise create a real venv (and fetch
    # its interpreter on a machine without one) for every parameter. The
    # probe gates PYTHON_EXECUTABLE only, not UV_PYTHON, which is what this
    # test reads; measured: with the skip no venv appears and UV_PYTHON is
    # unchanged.
    probe = tmp_path / "probe.mk"
    probe.write_text("$(info UV_PYTHON=$(UV_PYTHON))\n", encoding="utf-8")
    res = subprocess.run(
        [
            "make",
            "-n",
            "-f",
            "Makefile",
            "-f",
            str(probe),
            "PYTHON_EXECUTABLE=python3",
            goal,
        ],
        cwd=REPO,
        env=env,
        capture_output=True,
        text=True,
        check=True,
    )
    got = next(
        line.split("=", 1)[1]
        for line in res.stdout.splitlines()
        if line.startswith("UV_PYTHON=")
    )
    assert not venv.exists(), f"the probe created {venv}"
    # The expected value runs under the same python3 that make's $(shell)
    # calls, with the same environment, so the test compares one thing.
    want = subprocess.run(
        ["python3", str(SCRIPT), "--bench", "--venv", str(venv)],
        cwd=REPO,
        env=env,
        capture_output=True,
        text=True,
        check=True,
    ).stdout.strip()
    assert want == _declared(), (want, _declared())
    assert got == want, f"make {goal} resolved {got}, declared {want}"


@posix_only("runs the repo's make, whose recipes are POSIX shell")
@pytest.mark.parametrize("goal", ("bench-preflight", "bench-publish"))
def test_a_run_that_uv_creates_is_checked_before_its_recipe(
    goal: str, tmp_path: Path
) -> None:
    """``bench-interpreter`` is a prerequisite of the two new gated targets.

    Its check prints in a dry run. Without the prerequisite, an off-patch
    .venv would reach ``uv run``, which rebuilds it on the declared patch
    without saying so; the check is what refuses it first (#3709).
    """
    from doppler.tests._repo import nested_make_env

    env = nested_make_env("UV_PYTHON", "UV_PROJECT_ENVIRONMENT", "BUILD_DIR")
    env["UV_PROJECT_ENVIRONMENT"] = str(tmp_path / "no-venv")
    res = subprocess.run(
        ["make", "-n", "PYTHON_EXECUTABLE=python3", goal],
        cwd=REPO,
        env=env,
        capture_output=True,
        text=True,
        check=True,
    )
    assert "python_versions.py --bench" in res.stdout, res.stdout
