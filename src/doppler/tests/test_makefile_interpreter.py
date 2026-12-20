"""What runs the Makefile's scripts, and what runs its recipes (#3694).

A Windows box provisioned as documented has uv and Git, no ``python3`` and
no ``sh`` on PATH. The Makefile called ``python3`` in its recipes, which the
Microsoft Store's stub answers, and without an ``sh`` make ran every recipe
through cmd.exe. Scripts now go through ``PY3``, and Git's own ``usr/bin``
is put on PATH, where make finds ``sh.exe``.

The Windows cases here are a SIMULATION on a POSIX box: ``OS=Windows_NT``
and a fake Git tree under a directory with a space in its name. They hold
the lookup's logic, not that a native Windows make starts that shell.
"""

from __future__ import annotations

import os
import re
import shutil
import subprocess
import sys
from typing import TYPE_CHECKING

import pytest

from doppler.tests._repo import nested_make_env, repo_root

if TYPE_CHECKING:
    from pathlib import Path

REPO = repo_root(__file__)
simulated = pytest.mark.skipif(
    sys.platform == "win32", reason="simulates Windows on a POSIX box"
)

# The lines that may name python3: how PY3 and PYTHON_EXECUTABLE are found,
# the memory guard's own copy of that choice, and two messages.
ALLOWED = (
    "_PY_BOOT := python3",
    'ifneq ($(shell python3 -c "print(1)" 2>/dev/null),1)',
    "PYTHON_EXECUTABLE := $(shell command -v python3 2>/dev/null)",
    "    no uv and no python3 on PATH))",
    "Not falling back to python3: that",
    "export MEM_GUARD_PYTHON ?= $(or $(PYTHON_EXECUTABLE),python3)",
)


def _script(path: Path, body: str) -> Path:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text("#!/bin/sh\n" + body, encoding="utf-8")
    path.chmod(0o755)
    return path


def _ask(
    tmp_path: Path, expr: str, *args: str, **env: str
) -> subprocess.CompletedProcess[str]:
    """Run a recipe that prints *expr* as the repo's Makefile sees it."""
    probe = tmp_path / "probe.mk"
    probe.write_text(f"ask: ; @printf '%s\\n' '{expr}'\n", encoding="utf-8")
    base = nested_make_env(
        "PYTHON_EXECUTABLE",
        "JUST_BUILDIT_PYTHON",
        "MSYSTEM",
        "STD_SHELL",
        "UV_PYTHON",
    )
    cmd = ["make", "-s", "-C", str(REPO), "-f", "Makefile"]
    return subprocess.run(
        [*cmd, "-f", probe.as_posix(), "ask", *args],
        capture_output=True,
        text=True,
        env={**base, **env},
    )


def _value(r: subprocess.CompletedProcess[str]) -> str:
    assert r.returncode == 0, r.stdout + r.stderr
    return r.stdout.strip()


def test_no_recipe_names_python3() -> None:
    text = (REPO / "Makefile").read_text(encoding="utf-8")
    lines = [
        ln
        for ln in text.splitlines()
        if re.search(r"(?<![\w-])python3\b", ln)
        and not ln.lstrip().startswith("#")
    ]
    bad = [ln for ln in lines if not any(a in ln for a in ALLOWED)]
    assert not bad, "spell these $(PY3):\n" + "\n".join(bad)
    stale = [a for a in ALLOWED if not any(a in ln for ln in lines)]
    assert not stale, f"allowed, but no longer in the Makefile: {stale}"


def test_scripts_run_on_uvs_interpreter(tmp_path: Path) -> None:
    uv = _script(tmp_path / "uv", "echo /fake/venv/bin/python\n").as_posix()
    assert _value(_ask(tmp_path, "$(PY3)", f"UV={uv}")) == (
        "/fake/venv/bin/python"
    )


def test_the_vendored_scripts_run_on_it_too(tmp_path: Path) -> None:
    """standard.mk defaults to python3, which Windows may not have."""
    r = _ask(tmp_path, "$(STD_PYTHON)", "PYTHON_EXECUTABLE=/fake/python")
    assert _value(r) == "/fake/python"


def test_an_interpreter_path_with_a_space_is_quoted(tmp_path: Path) -> None:
    r = _ask(tmp_path, "$(PY3)", "PYTHON_EXECUTABLE=C:\\My Py\\python.exe")
    assert _value(r) == '"C:/My Py/python.exe"'


@simulated
def test_no_uv_falls_back_to_python3(tmp_path: Path) -> None:
    """The C-only containers have no uv; their gates must still run."""
    r = _ask(tmp_path, "$(PY3)", f"UV={tmp_path / 'no-such-uv'}")
    assert _value(r) == shutil.which("python3")


@simulated
def test_a_refusing_uv_leaves_scripts_on_python3(tmp_path: Path) -> None:
    uv = _script(tmp_path / "uv", "echo 'error: no' >&2\nexit 2\n")
    assert _value(_ask(tmp_path, "$(PY3)", f"UV={uv}")) == "python3"


@simulated
def test_the_store_stub_sends_the_first_question_to_uv(
    tmp_path: Path,
) -> None:
    """The stub is on PATH and exits nonzero, so `command -v` finds it."""
    _script(tmp_path / "stub" / "python3", "exit 49\n")
    uv = _script(
        tmp_path / "uv", f'echo "$@" >> {tmp_path}/asked\necho 3.12\n'
    )
    env = {
        "OS": "Windows_NT",
        "STD_SHELL": "/bin/sh",
        "PATH": f"{tmp_path}/stub:{os.environ['PATH']}",
    }
    r = _ask(tmp_path, "$(UV_PYTHON) $(_PY_BOOT)", f"UV={uv}", **env)
    assert _value(r) == f"3.12 {uv} run --no-project python"
    asked = (tmp_path / "asked").read_text(encoding="utf-8").splitlines()
    assert asked[0].startswith(
        "run --no-project python scripts/python_versions.py --dev"
    ), asked


def _git(root: Path) -> str:
    """A Git tree with its sh.exe; returns the directory that holds it."""
    sh = _script(root / "usr" / "bin" / "sh.exe", "exit 1\n")
    return sh.parent.as_posix()


def _windows(tmp_path: Path, *path: str, **env: str) -> dict[str, str]:
    """A Windows-shaped environment: `;` in PATH, no real Git location.

    The real PATH is in the middle, `:`-separated, so that the recipes this
    POSIX make runs still find their tools on it."""
    return {
        "OS": "Windows_NT",
        "PATH": ";".join(["C:\\x", f":{os.environ['PATH']}:", *path]),
        "ProgramFiles": f"{tmp_path}/Program Files",
        "ProgramW6432": "",
        "LOCALAPPDATA": f"{tmp_path}/Local Data",
        **env,
    }


def _added(tmp_path: Path, env: dict[str, str]) -> str:
    """What the Makefile put in front of PATH, empty for nothing."""
    path = _value(_ask(tmp_path, "$(PATH)", **env))
    assert path.endswith(env["PATH"]), path
    return path[: -len(env["PATH"])]


@simulated
@pytest.mark.parametrize(
    "root", ["Program Files/Git", "Local Data/Programs/Git"]
)
def test_gits_sh_is_found_where_the_installer_puts_it(
    tmp_path: Path, root: str
) -> None:
    where = _git(tmp_path / root)
    assert _added(tmp_path, _windows(tmp_path)) == where + ";"


@simulated
def test_the_git_on_path_wins(tmp_path: Path) -> None:
    _git(tmp_path / "Program Files" / "Git")
    where = _git(tmp_path / "My Tools" / "Git")
    cmd = f"{tmp_path}/My Tools/Git/cmd".replace("/", "\\")
    assert _added(tmp_path, _windows(tmp_path, cmd)) == where + ";"


@simulated
def test_the_recipes_see_gits_directory_first(tmp_path: Path) -> None:
    """Exported, not only set: a recipe's own `find` must be Git's."""
    where = _git(tmp_path / "Program Files" / "Git")
    r = _ask(tmp_path, "'\"$$PATH\"'", **_windows(tmp_path))
    assert _value(r).startswith(where + ";")


@simulated
def test_no_git_stops_with_one_line_naming_it(tmp_path: Path) -> None:
    r = _ask(tmp_path, "$(SHELL)", **_windows(tmp_path))
    assert r.returncode != 0, r.stdout
    assert len(r.stderr.strip().splitlines()) == 1, r.stderr
    assert "no sh.exe found" in r.stderr and "Git.Git" in r.stderr, r.stderr


@simulated
def test_a_shell_already_there_is_left_alone(tmp_path: Path) -> None:
    """Git Bash, an sh.exe on PATH, a caller's STD_SHELL, not Windows."""
    _git(tmp_path / "Program Files" / "Git")
    on_path = _script(tmp_path / "some bin" / "sh.exe", "exit 1\n").parent
    for env in (
        _windows(tmp_path, MSYSTEM="MINGW64"),
        _windows(tmp_path, str(on_path)),
        _windows(tmp_path, STD_SHELL="/bin/sh"),
        _windows(tmp_path, OS=""),
    ):
        assert _added(tmp_path, env) == ""
