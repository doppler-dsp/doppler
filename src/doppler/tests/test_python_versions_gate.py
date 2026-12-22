"""The Python-versions gate and the CI matrix it feeds, over seeded pyprojects.

`scripts/python_versions.py` is the one reader of the supported Python set:
CI's `classify` step derives the matrix from the classifiers through it, and
`make lint` holds the classifiers to `requires-python`. Each drift case seeds
a pyproject that would make the matrix test a set the package does not
declare, so it fails if the gate cannot see it.
"""

from __future__ import annotations

import json
import os
import subprocess
import sys
import textwrap
from typing import TYPE_CHECKING

import pytest

from doppler.tests._platform import posix_only
from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from pathlib import Path

REPO = repo_root(__file__)
SCRIPT = REPO / "scripts" / "python_versions.py"
#: The venv the Makefile's pin reads,
#: ``$(or $(UV_PROJECT_ENVIRONMENT),.venv)``, relative to the checkout.
#: ``make ci-run`` points it at the container's own venv (/w/<build>/.venv),
#: so a test that names ``REPO / ".venv"`` asks about the host's venv while
#: make reads the container's, and the two disagree whenever they run
#: different interpreters (#3817).
VENV = REPO / (os.environ.get("UV_PROJECT_ENVIRONMENT") or ".venv")


def _release(built: list[str]) -> str:
    """A release.yml with the three build-list shapes release.yml has: one
    in cp tags, one in quoted versions, and the derived smoke matrix (an
    expression, which the gate must skip)."""
    cp = ", ".join("cp" + v.replace(".", "") for v in built)
    dotted = ", ".join(f'"{v}"' for v in built)
    return textwrap.dedent(
        f"""\
        jobs:
          build-python:
            strategy:
              matrix:
                python: [{cp}]
          build-macos:
            strategy:
              matrix:
                python: [{dotted}]
          smoke-pypi:
            strategy:
              matrix:
                python: ${{{{ fromJSON(needs.v.outputs.pythons) }}}}
        """
    )


def _run(
    tmp_path: Path,
    requires: str,
    versions: list[str],
    *args: str,
    release: str | None = None,
):
    """Run the script on a seeded pyproject and release.yml. By default the
    release builds exactly the classifier set, so a case about the pyproject
    is not also a case about the release."""
    rel = tmp_path / "release.yml"
    rel.write_text(
        release
        if release is not None
        else _release(
            sorted(versions, key=lambda v: tuple(map(int, v.split("."))))
        ),
        encoding="utf-8",
    )
    classifiers = "\n".join(
        f'    "Programming Language :: Python :: {v}",' for v in versions
    )
    f = tmp_path / "pyproject.toml"
    f.write_text(
        textwrap.dedent(
            f"""\
            [project]
            name = "x"
            requires-python = "{requires}"
            classifiers = [
                "Programming Language :: Python :: 3",
            {classifiers}
            ]
            """
        ),
        encoding="utf-8",
    )
    return subprocess.run(
        [
            sys.executable,
            str(SCRIPT),
            "--pyproject",
            str(f),
            "--release",
            str(rel),
            *args,
        ],
        capture_output=True,
        text=True,
    )


def test_the_repos_own_pyproject_passes() -> None:
    r = subprocess.run(
        [sys.executable, str(SCRIPT)], capture_output=True, text=True
    )
    assert r.returncode == 0, r.stdout + r.stderr


def test_a_matching_set_passes(tmp_path: Path) -> None:
    r = _run(tmp_path, ">=3.9", ["3.9", "3.10"])
    assert r.returncode == 0, r.stdout + r.stderr


def test_a_raised_floor_with_the_classifiers_unchanged_fails(
    tmp_path: Path,
) -> None:
    r = _run(tmp_path, ">=3.10", ["3.9", "3.10"])
    assert r.returncode == 1
    assert "not the requires-python floor 3.10" in r.stderr


def test_a_classifier_below_the_floor_fails(tmp_path: Path) -> None:
    r = _run(tmp_path, ">=3.9", ["3.8", "3.9", "3.10"])
    assert r.returncode == 1
    assert "classifier 3.8 is outside" in r.stderr


def test_a_classifier_above_an_upper_bound_fails(tmp_path: Path) -> None:
    r = _run(tmp_path, ">=3.9,<3.11", ["3.9", "3.10", "3.11"])
    assert r.returncode == 1
    assert "classifier 3.11 is outside" in r.stderr


def test_the_matrix_sorts_by_version_not_as_text(
    tmp_path: Path,
) -> None:
    # "3.10" < "3.9" as strings; the matrix must not put 3.10 first.
    r = _run(tmp_path, ">=3.9", ["3.10", "3.9", "3.14"], "--matrix")
    assert r.returncode == 0, r.stderr
    assert json.loads(r.stdout) == ["3.9", "3.10", "3.14"]


def test_the_primary_leg_is_the_floor(tmp_path: Path) -> None:
    # Bare, not JSON: ci.yml compares it to matrix.python-version as a string.
    r = _run(tmp_path, ">=3.10", ["3.12", "3.10", "3.11"], "--primary")
    assert r.returncode == 0, r.stderr
    assert r.stdout == "3.10\n"


def test_the_primary_follows_the_classifiers(tmp_path: Path) -> None:
    """A floor raised past the old literal moves the primary with it."""
    r = _run(tmp_path, ">=3.13", ["3.13", "3.14"], "--primary")
    assert r.returncode == 0, r.stderr
    assert r.stdout == "3.13\n"


def test_the_dev_interpreter_is_the_newest_classifier(
    tmp_path: Path,
) -> None:
    """Newest by version, not as text ("3.9" > "3.14" as strings)."""
    r = _run(tmp_path, ">=3.9", ["3.9", "3.14", "3.10"], "--dev")
    assert r.returncode == 0, r.stderr
    assert r.stdout == "3.14\n"


def _seed_venv(tmp_path: Path, version: str) -> Path:
    """A directory uv would read as a venv built on ``version``."""
    venv = tmp_path / "venv"
    venv.mkdir()
    (venv / "pyvenv.cfg").write_text(
        f"home = /x\nversion_info = {version}.7\n", encoding="utf-8"
    )
    return venv


@pytest.mark.parametrize(
    ("built_on", "kept"),
    [("3.10", "3.10"), ("3.15", "3.14"), (None, "3.14")],
    ids=["supported-kept", "unsupported-replaced", "no-venv"],
)
def test_the_dev_interpreter_keeps_a_supported_venv(
    tmp_path: Path, built_on: str | None, kept: str
) -> None:
    """Naming any other Python makes uv rebuild the venv, so a supported one
    stays; an unsupported one (3.15, no pillow wheel: #3049) or none at all
    gets the newest classifier."""
    venv = _seed_venv(tmp_path, built_on) if built_on else tmp_path / "none"
    r = _run(
        tmp_path,
        ">=3.9",
        ["3.9", "3.10", "3.14"],
        "--dev",
        "--venv",
        str(venv),
    )
    assert r.returncode == 0, r.stderr
    assert r.stdout == f"{kept}\n"


def test_a_stdlib_venv_is_read_too(tmp_path: Path) -> None:
    """`python -m venv` writes `version =`, not uv's `version_info =`; read
    as no venv, it would be named 3.14 and rebuilt."""
    venv = tmp_path / "venv"
    venv.mkdir()
    (venv / "pyvenv.cfg").write_text(
        "home = /x\nversion = 3.10.4\n", encoding="utf-8"
    )
    r = _run(
        tmp_path,
        ">=3.9",
        ["3.9", "3.10", "3.14"],
        "--dev",
        "--venv",
        str(venv),
    )
    assert r.returncode == 0, r.stderr
    assert r.stdout == "3.10\n"


def test_a_bare_environment_make_keeps_the_venvs_python(
    tmp_path: Path,
) -> None:
    """doppler#3303's regression: test_make_env_budget.py runs the real
    Makefile with PATH and HOME only, and the pin then named 3.14 to a CI
    leg's 3.12 venv, which uv rebuilt under the suite still using it. Here
    the venv is a seeded one, reached through UV_PROJECT_ENVIRONMENT, and
    the probe is skipped, so the real venv is never touched."""
    venv = _seed_venv(tmp_path, "3.9")
    r = subprocess.run(
        ["make", "-s", "print-uv-python"],
        cwd=REPO,
        env={
            "PATH": os.environ["PATH"],
            "HOME": str(tmp_path),
            "UV_PROJECT_ENVIRONMENT": str(venv),
            "PYTHON_EXECUTABLE": sys.executable,
        },
        capture_output=True,
        text=True,
        check=False,
    )
    assert r.returncode == 0, r.stderr
    assert r.stdout.strip() == "3.9"


def _make_uv_python(env_python: str | None) -> str:
    """What the Makefile hands uv, with UV_PYTHON set or not by the caller."""
    env = {k: v for k, v in os.environ.items() if k != "UV_PYTHON"}
    env.pop("MAKEFLAGS", None)
    # Skips the Makefile's parse-time `uv run` probe, which would otherwise
    # rebuild this checkout's venv on env_python under the running suite.
    env["PYTHON_EXECUTABLE"] = sys.executable
    if env_python is not None:
        env["UV_PYTHON"] = env_python
    r = subprocess.run(
        ["make", "-s", "print-uv-python"],
        cwd=REPO,
        env=env,
        capture_output=True,
        text=True,
        check=False,
    )
    assert r.returncode == 0, r.stderr
    return r.stdout.strip()


def test_make_pins_uv_to_the_dev_interpreter() -> None:
    """doppler#3303: with no UV_PYTHON from the caller, every uv sync in the
    Makefile builds its venv on the newest classifier, never on whatever
    newer interpreter the box has (3.15 had no pillow wheel, #3049). Fails
    if the Makefile's pin is removed: uv's choice then reaches it as ''."""
    r = subprocess.run(
        [sys.executable, str(SCRIPT), "--dev", "--venv", str(VENV)],
        capture_output=True,
        text=True,
        check=False,
    )
    assert r.returncode == 0, r.stderr
    assert _make_uv_python(None) == r.stdout.strip()


@posix_only("execs a #!/bin/sh fake uv; Windows' make finds none to run")
def test_the_pin_reaches_the_probe_that_creates_the_venv(
    tmp_path: Path,
) -> None:
    """The Makefile's parse-time interpreter probe runs `uv run python`,
    which CREATES the venv when there is none, so the pin must be set before
    it and passed to it. A fake uv answers with the UV_PYTHON it was given,
    and PYTHON_EXECUTABLE reads that back: '/fake/py-' (empty) if the pin is
    moved below the probe. The real venv is never touched."""
    fake = tmp_path / "uv"
    fake.write_text('#!/bin/sh\necho "/fake/py-$UV_PYTHON"\n')
    fake.chmod(0o755)
    env = {
        k: v
        for k, v in os.environ.items()
        # JUST_BUILDIT_PYTHON and PYTHON_EXECUTABLE each skip the probe.
        if k
        not in (
            "UV_PYTHON",
            "PYTHON_EXECUTABLE",
            "JUST_BUILDIT_PYTHON",
            "MAKEFLAGS",
        )
    }
    r = subprocess.run(
        ["make", "-s", "-p", "print-uv-python", f"UV={fake}"],
        cwd=REPO,
        env=env,
        capture_output=True,
        text=True,
        check=False,
    )
    assert r.returncode == 0, r.stderr
    probed = [
        line.split(":=", 1)[1].strip()
        for line in r.stdout.splitlines()
        if line.startswith("PYTHON_EXECUTABLE :=")
    ]
    dev = subprocess.run(
        [sys.executable, str(SCRIPT), "--dev", "--venv", str(VENV)],
        capture_output=True,
        text=True,
        check=False,
    ).stdout.strip()
    assert dev
    assert probed == [f"/fake/py-{dev}"]


def test_a_callers_uv_python_wins() -> None:
    """CI's legs set UV_PYTHON per leg through setup-uv; the pin must not
    override it, or every leg would test the newest classifier."""
    assert _make_uv_python("3.9") == "3.9"


# ── release.yml's build lists, both directions (doppler#1964) ───────────────


def test_a_classifier_with_no_build_entry_fails(tmp_path: Path) -> None:
    """3.11 declared and smoked, but no job builds its wheel."""
    r = _run(
        tmp_path,
        ">=3.9",
        ["3.9", "3.10", "3.11"],
        release=_release(["3.9", "3.10"]),
    )
    assert r.returncode == 1
    assert "builds no cp311 wheel" in r.stderr
    assert r.stderr.count("builds no cp311") == 2  # both literal lists


def test_a_build_entry_with_no_classifier_fails(tmp_path: Path) -> None:
    """A cp311 wheel built and shipped that no smoke leg installs."""
    r = _run(
        tmp_path,
        ">=3.9",
        ["3.9", "3.10"],
        release=_release(["3.9", "3.10", "3.11"]),
    )
    assert r.returncode == 1
    assert "builds cp311, which no classifier declares" in r.stderr


def test_a_release_with_no_literal_build_list_fails(tmp_path: Path) -> None:
    """Nothing to compare is not a pass: a renamed key would hide the gate."""
    r = _run(
        tmp_path, ">=3.9", ["3.9"], release="jobs:\n  x:\n    runs-on: y\n"
    )
    assert r.returncode == 1
    assert "found no job whose matrix python is a list" in r.stderr


#: build-windows's list as a YAML BLOCK list: the spelling a text scan for
#: `python: [...]` skipped, so the gate passed with that job unchecked.
_BLOCK = """\
  build-windows:
    strategy:
      matrix:
        python:
          - "3.9"
          - "3.10"
"""


def test_a_block_list_is_checked_like_a_flow_list(tmp_path: Path) -> None:
    ok = _run(
        tmp_path,
        ">=3.9",
        ["3.9", "3.10"],
        release=_release(["3.9", "3.10"]) + _BLOCK,
    )
    assert ok.returncode == 0, ok.stderr
    assert "build-windows" in ok.stdout


def test_a_block_list_missing_a_classifier_fails(tmp_path: Path) -> None:
    r = _run(
        tmp_path,
        ">=3.9",
        ["3.9", "3.10", "3.11"],
        release=_release(["3.9", "3.10", "3.11"]) + _BLOCK,
    )
    assert r.returncode == 1
    assert "job build-windows: builds no cp311 wheel" in r.stderr


def test_an_unquoted_version_is_not_read_as_another(tmp_path: Path) -> None:
    """YAML reads an unquoted 3.10 as the float 3.1; flag it, never treat
    it as some version."""
    rel = (
        "jobs:\n  b:\n    strategy:\n      matrix:\n"
        "        python: [3.9, 3.10]\n"
    )
    r = _run(tmp_path, ">=3.9", ["3.9", "3.10"], release=rel)
    assert r.returncode == 1
    assert "neither cp3N nor quoted 3.N" in r.stderr


def test_a_python_that_is_neither_list_nor_expression_fails(
    tmp_path: Path,
) -> None:
    rel = _release(["3.9"]) + (
        "  odd:\n    strategy:\n      matrix:\n        python: cp39\n"
    )
    r = _run(tmp_path, ">=3.9", ["3.9"], release=rel)
    assert r.returncode == 1
    assert "job odd: matrix python is 'cp39'" in r.stderr


# ── the Pythons a platform starts at (#3820) ────────────────────────────────

RELEASE_YML = REPO / ".github" / "workflows" / "release.yml"
ROW = '          - { tag: win_arm64, python: "3.10" }\n'


@pytest.mark.parametrize("job", ["build-windows", "smoke-pypi"])
@pytest.mark.parametrize("edit", ["", ROW + ROW.replace("3.10", "3.11")])
def test_a_platforms_first_python_is_the_release_ones(
    tmp_path: Path, job: str, edit: str
) -> None:
    """The real release.yml with one exclude row fewer, or one more."""
    head, tail = RELEASE_YML.read_text(encoding="utf-8").split(f"\n  {job}:\n")
    assert ROW in tail
    f = tmp_path / "release.yml"
    f.write_text(
        f"{head}\n  {job}:\n{tail.replace(ROW, edit, 1)}", encoding="utf-8"
    )
    r = subprocess.run(
        [sys.executable, str(SCRIPT), "--release", str(f)],
        capture_output=True,
        text=True,
    )
    assert r.returncode == 1, r.stdout
    assert f"job {job}: win_arm64 must exclude python 3.9, 3.10" in r.stderr
