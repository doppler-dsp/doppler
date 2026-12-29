"""What runs the Makefile's scripts and recipes, and what compiles (#3694).

A Windows box provisioned as documented has uv and Git, no ``python3`` and
no ``sh`` on PATH. The Makefile called ``python3`` in its recipes, which the
Microsoft Store's stub answers, and without an ``sh`` make ran every recipe
through cmd.exe. Scripts now go through ``PY3``, and Git's own ``usr/bin``
is put on PATH and its ``sh.exe`` named as SHELL.

The Windows cases here are a SIMULATION on a POSIX box: ``OS=Windows_NT``
and a fake Git tree under a directory with a space in its name. They hold
what the Makefile decides: which directory, which name, which message. They
cannot hold what a native make does with it, because the code that picks a
shell there is compiled on Windows only: these passed while every parse-time
``$(shell)`` on a real box ran in cmd.exe. ci.yml's ``bootstrap-winget`` job
covers that, from a PowerShell with no ``sh`` on PATH.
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
    'PYTHON_EXECUTABLE := $(shell python3 -c "import sys; print(sys.exec',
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
        "MEM_GUARD_PYTHON",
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
    """A Windows user name often holds one, and so every path under it."""
    mine = "PYTHON_EXECUTABLE=/My Py/python"
    assert _value(_ask(tmp_path, "$(PY3)", mine)) == '"/My Py/python"'
    # The whole flag, its quotes balanced: a lone `"` is mangled on its way
    # to Git's sh on Windows. Its `-U '...'` loses its quotes, to print.
    flag = _value(_ask(tmp_path, "$(subst ',,$(PY_CMAKE_FLAG))", mine))
    assert flag.startswith('-DPython3_EXECUTABLE="/My Py/python" '), flag


@simulated
@pytest.mark.parametrize("tail", ["", "/"])
def test_no_uv_falls_back_to_python3(tmp_path: Path, tail: str) -> None:
    """The C-only containers have no uv; their gates must still run.

    ``command -v`` keeps the doubled slash of a PATH entry that ends in one,
    as ``make coverage`` writes (``$(dir ...)``). That spelling still runs,
    so only the test normalizes it. Not ``samefile``: a venv's python3 links
    to the system one, and picking the wrong one of the two must fail.
    """
    found = shutil.which("python3")
    assert found
    path = f"{os.path.dirname(found)}{tail}:{os.environ['PATH']}"
    uv = f"UV={tmp_path / 'no-such-uv'}"
    got = _value(_ask(tmp_path, "$(PY3)", uv, PATH=path))
    assert os.path.normpath(got) == os.path.normpath(found)


@simulated
@pytest.mark.parametrize("name", ["python.exe", "python3.exe"])
def test_no_uv_on_windows_hands_cmake_the_name_python_gives_itself(
    tmp_path: Path, name: str
) -> None:
    """Not ``command -v``'s /c/... spelling, which native CMake cannot run.

    Windows' C suite ran before uv was installed, so make took python3 from
    PATH as Git's sh spells it, CMake could not run that, and the suite
    configured without wfmgen_flag_matrix and passed (#3821). Boxes differ
    in which of the two names that is (#3893). Sabotage: restoring
    ``command -v python3`` for Windows turns both red.
    """
    _script(
        tmp_path / "py" / "python3",
        f'case "$*" in *sys.executable*) echo "C:\\\\Py 3\\\\{name}";; '
        "*) echo 1;; esac\n",
    )
    env = {
        "OS": "Windows_NT",
        "STD_SHELL": "/bin/sh",
        "VSCMD_ARG_TGT_ARCH": "x64",
        "PATH": f"{tmp_path}/py:{os.environ['PATH']}",
    }
    uv = f"UV={tmp_path / 'no-such-uv'}"
    assert _value(_ask(tmp_path, "$(PYTHON_EXECUTABLE)", uv, **env)) == (
        f"C:/Py 3/{name}"
    )


@simulated
def test_a_refusing_uv_leaves_scripts_on_python3(tmp_path: Path) -> None:
    uv = _script(tmp_path / "uv", "echo 'error: no' >&2\nexit 2\n")
    assert _value(_ask(tmp_path, "$(PY3)", f"UV={uv}")) == "python3"


# What a python3 on PATH that is not a Python can do: the Store stub's own
# line and exit (9009, which sh truncates), fail silently, or exit 0 having
# printed nothing, or exit 0 having printed something that is not the
# answer. Only `print(1)` answered with 1 makes python3 trusted.
_STUBS = {
    "store": "echo 'Python was not found; run without arguments to install"
    " from the Microsoft Store' >&2\nexit 9009\n",
    "fails": "exit 49\n",
    "silent": "exit 0\n",
    # Failing case for a probe that trusts any output (#3828).
    "other": "echo 2\n",
}


@simulated
@pytest.mark.parametrize("stub", sorted(_STUBS))
def test_the_store_stub_sends_the_first_question_to_uv(
    tmp_path: Path, stub: str
) -> None:
    """The stub is on PATH, so `command -v` finds it, but it does not run."""
    _script(tmp_path / "stub" / "python3", _STUBS[stub])
    uv = _script(
        tmp_path / "uv", f'echo "$@" >> {tmp_path}/asked\necho 3.12\n'
    )
    env = {
        "OS": "Windows_NT",
        "STD_SHELL": "/bin/sh",
        "VSCMD_ARG_TGT_ARCH": "x64",
        "PATH": f"{tmp_path}/stub:{os.environ['PATH']}",
    }
    r = _ask(tmp_path, "$(UV_PYTHON) $(_PY_BOOT)", f"UV={uv}", **env)
    assert _value(r) == f"3.12 {uv} run --no-config --no-project python"
    asked = (tmp_path / "asked").read_text(encoding="utf-8").splitlines()
    assert asked[0].startswith(
        "run --no-config --no-project python scripts/python_versions.py --dev"
    ), asked


@simulated
@pytest.mark.parametrize(
    "noise",
    ["", "echo 'warning: noise' >&2\n"],
    ids=["quiet", "stderr-noise"],
)
def test_a_python3_that_runs_is_kept_on_windows(
    tmp_path: Path, noise: str
) -> None:
    """Failing cases: a probe that asks uv whatever python3 says, and one
    that reads stderr into the answer (#3828).

    The python3 here answers the probe with 1, and with *noise* also
    writes a warning to stderr, as a real interpreter can. Either way it
    is the bootstrap Python, and uv is never asked."""
    real = shutil.which("python3")
    assert real
    _script(
        tmp_path / "py" / "python3",
        f'if [ "$1" = -c ]; then\n{noise}echo 1; exit 0\nfi\n'
        f'exec "{real}" "$@"\n',
    )
    uv = _script(tmp_path / "uv", f'echo "$@" >> {tmp_path}/asked\n')
    env = {
        "OS": "Windows_NT",
        "STD_SHELL": "/bin/sh",
        "VSCMD_ARG_TGT_ARCH": "x64",
        "PATH": f"{tmp_path}/py:{os.environ['PATH']}",
    }
    r = _ask(tmp_path, "$(_PY_BOOT)", f"UV={uv}", "UV_PYTHON=3.12", **env)
    assert _value(r) == "python3"
    log = tmp_path / "asked"
    asked = log.read_text(encoding="utf-8") if log.exists() else ""
    assert "--no-project python" not in asked, asked


@simulated
def test_the_store_stub_and_no_uv_stop_with_one_line(tmp_path: Path) -> None:
    """Failing case: the stub is taken for PYTHON_EXECUTABLE, and the first
    script dies with "Python was not found"."""
    _script(tmp_path / "stub" / "python3", "exit 49\n")
    env = {
        "OS": "Windows_NT",
        "STD_SHELL": "/bin/sh",
        "VSCMD_ARG_TGT_ARCH": "x64",
        "PATH": f"{tmp_path}/stub:{os.environ['PATH']}",
    }
    uv = f"UV={tmp_path / 'no-such-uv'}"
    r = _ask(tmp_path, "$(PY3)", uv, **env)
    assert r.returncode != 0, r.stdout
    assert len(r.stderr.strip().splitlines()) == 1, r.stderr
    assert "no uv found" in r.stderr and "astral-sh.uv" in r.stderr, r.stderr
    r = _ask(tmp_path, "$(PY3)", uv, "PYTHON_EXECUTABLE=/my/python", **env)
    assert _value(r) == "/my/python", "a named interpreter needs no uv"


@simulated
def test_a_newer_uv_still_runs_the_scripts(tmp_path: Path) -> None:
    """winget installs the newest uv, which refuses doppler's pin wherever
    it reads pyproject.toml; scripts that need no project must still run."""
    _script(tmp_path / "stub" / "python3", "exit 49\n")
    uv = _script(
        tmp_path / "uv",
        'case " $* " in *" --no-config "*) echo 3.12 ;;\n'
        "*) echo 'error: Required uv version' >&2; exit 2 ;; esac\n",
    )
    env = {
        "OS": "Windows_NT",
        "STD_SHELL": "/bin/sh",
        "VSCMD_ARG_TGT_ARCH": "x64",
        "PATH": f"{tmp_path}/stub:{os.environ['PATH']}",
    }
    r = _ask(tmp_path, "$(UV_PYTHON) $(PY3)", f"UV={uv}", **env)
    assert _value(r) == f"3.12 {uv} run --no-config --no-project python"


# What makes the python3 on PATH one that cannot run a script that reads
# TOML: this Python, less its parsers (3.10), or by its own word too old.
_OLD = {
    "3.10": "sys.modules.update(tomllib=None, tomli=None)",
    "3.6": "sys.version_info = (3, 6, 8, 'final', 0)",
}


def _old_python3(tmp_path: Path, version: str) -> str:
    """A PATH whose ``python3`` is as good as *version*."""
    site = tmp_path / "old" / "site"
    site.mkdir(parents=True)
    (site / "sitecustomize.py").write_text(
        f"import sys; {_OLD[version]}", encoding="utf-8"
    )
    _script(
        tmp_path / "old" / "bin" / "python3",
        f'PYTHONPATH="{site}" exec "{sys.executable}" "$@"\n',
    )
    return f"{tmp_path}/old/bin:{os.environ['PATH']}"


def _uv_with_a_newer_one(tmp_path: Path) -> Path:
    """A uv that answers to a request for 3.11 or later, and logs it."""
    return _script(
        tmp_path / "uv",
        f'echo "$@" >> {tmp_path}/asked\n'
        'case "$*" in "run --no-config --no-project --python >=3.11 python "*)'
        f' shift 6; exec "{sys.executable}" "$@" ;; esac\nexit 2\n',
    )


@simulated
@pytest.mark.parametrize("version", sorted(_OLD))
def test_an_older_python3_asks_through_uv(
    tmp_path: Path, version: str
) -> None:
    """Failing case: every goal starts with a traceback, UV_PYTHON is empty,
    and uv picks an interpreter by itself (#4249)."""
    uv = _uv_with_a_newer_one(tmp_path)
    path = _old_python3(tmp_path, version)
    r = _ask(tmp_path, "$(UV_PYTHON)", f"UV={uv}", PATH=path)
    want = _ask(tmp_path, "$(UV_PYTHON)", f"UV={uv}")
    assert _value(r) == _value(want) != ""
    assert not r.stderr, r.stderr
    asked = (tmp_path / "asked").read_text(encoding="utf-8").splitlines()
    # Once: a python3 that will do, as in the second run, asks nothing.
    assert sum("python_versions.py" in a for a in asked) == 1, asked


@simulated
def test_no_python3_at_all_asks_through_uv(tmp_path: Path) -> None:
    """A clean AlmaLinux 8 (#4250). The script itself, on a PATH that holds
    uv and nothing else, since make needs its other tools."""
    _uv_with_a_newer_one(tmp_path)
    script = ["/bin/sh", "scripts/newer-python.sh"]
    r = subprocess.run(
        [*script, "scripts/python_versions.py", "--primary"],
        cwd=REPO,
        capture_output=True,
        text=True,
        env={"PATH": str(tmp_path)},
    )
    assert (r.returncode, r.stderr) == (0, ""), r.stderr
    assert re.fullmatch(r"3\.\d+\n", r.stdout), r.stdout


@simulated
def test_an_older_python3_and_no_uv_say_so_in_one_line(tmp_path: Path) -> None:
    uv = f"UV={tmp_path / 'no-such-uv'}"
    path = _old_python3(tmp_path, "3.10")
    r = _ask(tmp_path, "$(PY3)", uv, PATH=path)
    said = [ln for ln in r.stderr.splitlines() if "3.11 or later" in ln]
    assert len(said) == 1 and "installs uv" in said[0], r.stderr
    assert "Traceback" not in r.stderr, r.stderr
    # A caller's own UV_PYTHON is never worked out, so nothing is said.
    r = _ask(tmp_path, "$(UV_PYTHON)", uv, PATH=path, UV_PYTHON="3.12")
    assert _value(r) == "3.12" and not r.stderr, r.stderr


def _git(root: Path) -> str:
    """A Git tree with its sh.exe; returns the directory that holds it."""
    sh = _script(root / "usr" / "bin" / "sh.exe", "exit 1\n")
    return sh.parent.as_posix()


def _windows(tmp_path: Path, *path: str, **env: str) -> dict[str, str]:
    """A Windows-shaped environment: `;` in PATH, no real Git location.

    The real PATH is in the middle, `:`-separated, so that the recipes this
    POSIX make runs still find their tools on it, and a working `sh.exe`
    with them: the one in the fake Git tree is there to be found, not run."""
    posix = tmp_path / "posix"
    posix.mkdir(exist_ok=True)
    if not (posix / "sh.exe").exists():
        (posix / "sh.exe").symlink_to("/bin/sh")
    middle = f":{posix}:{os.environ['PATH']}:"
    return {
        "OS": "Windows_NT",
        "PATH": ";".join(["C:\\x", middle, *path]),
        "ProgramFiles": f"{tmp_path}/Program Files",
        "ProgramW6432": "",
        "VSCMD_ARG_TGT_ARCH": "x64",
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
def test_gits_sh_is_named_so_that_make_finds_it(tmp_path: Path) -> None:
    """Failing case: `/bin/sh`, which a native make looks for as
    `<PATH entry>//bin/sh`, misses, and drops, keeping cmd.exe."""
    _git(tmp_path / "Program Files" / "Git")
    r = _ask(tmp_path, "$(SHELL) $(shell echo ran)", **_windows(tmp_path))
    assert _value(r) == "sh.exe ran"


@simulated
def test_a_shell_that_is_not_posix_is_the_error(tmp_path: Path) -> None:
    """Failing case: every probe fails in cmd.exe, and the box is told it
    has no uv, which it has."""
    _git(tmp_path / "Program Files" / "Git")
    cmd = _script(tmp_path / "cmd", "shift\nprintf '%s\\n' \"${1#echo }\"\n")
    r = _ask(tmp_path, "$(PY3)", f"SHELL={cmd}", **_windows(tmp_path))
    assert r.returncode != 0, r.stdout
    assert len(r.stderr.strip().splitlines()) == 1, r.stderr
    assert "not a POSIX sh" in r.stderr and str(cmd) in r.stderr, r.stderr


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


# A Windows whose shell and compiler are already found: what is left is how
# the Makefile spells a path.
WINDOWS = {
    "OS": "Windows_NT",
    "STD_SHELL": "/bin/sh",
    "VSCMD_ARG_TGT_ARCH": "x64",
}


@simulated
@pytest.mark.parametrize("given", ["uv", "argument", "environment", "build"])
def test_a_recipe_gets_an_interpreter_it_can_run(
    tmp_path: Path, given: str
) -> None:
    """Failing case: uv answers D:\\a\\python.exe, sh eats the backslashes,
    and CMake cannot run D:apython.exe. Printed unquoted, as the configure
    line passes it, and by every route that decides the interpreter."""
    win, args, env = "D:\\a\\v\\python.exe", [], {}
    uv = _script(tmp_path / "uv", f"printf '%s\\n' '{win}'\n")
    if given == "uv":
        args = [f"UV={uv}"]
    elif given == "argument":
        args = [f"PYTHON_EXECUTABLE={win}"]
    else:
        name = {"build": "JUST_BUILDIT_PYTHON"}.get(given, "PYTHON_EXECUTABLE")
        env = {name: win}
    flag = "$(firstword $(PY_CMAKE_FLAG))"
    for expr, want in (
        ("'$(PYTHON_EXECUTABLE)'", "D:/a/v/python.exe"),
        ("'$(PY3)'", "D:/a/v/python.exe"),
        (f"'{flag}'", "-DPython3_EXECUTABLE=D:/a/v/python.exe"),
        ("'$$MEM_GUARD_PYTHON'", "D:/a/v/python.exe"),
    ):
        got = _ask(tmp_path, expr, *args, **{**WINDOWS, **env})
        assert _value(got) == want, (given, expr)


@simulated
def test_a_callers_windows_paths_reach_the_recipes_whole(
    tmp_path: Path,
) -> None:
    py = "PYTHON_EXECUTABLE=/fake/python"
    for name in ("BUILD_DIR", "DIST_DIR", "WHEEL_DIR", "UV"):
        expr = f"'$({name})'"
        given = f"{name}=D:\\out\\b"
        got = _value(_ask(tmp_path, expr, py, given, **WINDOWS))
        assert got == "D:/out/b", name
    env = {**WINDOWS, "BUILD_DIR": "D:\\out\\b"}
    assert _value(_ask(tmp_path, "'$(BUILD_DIR)'", py, **env)) == "D:/out/b"


@simulated
def test_a_backslash_is_part_of_a_name_elsewhere(tmp_path: Path) -> None:
    mine = "/a\\b/python"
    r = _ask(tmp_path, "$(PYTHON_EXECUTABLE)", f"PYTHON_EXECUTABLE={mine}")
    assert _value(r) == mine


@simulated
def test_the_uv_that_runs_make_is_found(tmp_path: Path) -> None:
    """uv sets UV to its own path for what it runs, so `uv run make` on
    Windows hands make a value with backslashes."""
    _script(tmp_path / "bin" / "uv", "exit 0\n")
    path = f"{tmp_path}/bin:{os.environ['PATH']}"
    env = {**WINDOWS, "UV": "D:\\u\\uv.exe", "PATH": path}
    py = "PYTHON_EXECUTABLE=/fake/python"
    assert _value(_ask(tmp_path, "$(_PY_UV)", py, **env)) == "D:/u/uv.exe"


# What vcvarsall changes, as the vendored msvc-env.sh writes it: the cases a
# makefile would read as something other than text.
CHANGED = {
    "VCINSTALLDIR": "C:\\VS 18\\VC\\",
    "INCLUDE": "C:\\a b\\inc;C:\\x (x86)\\inc",
    "ODD": "a$b#c",
    "VSCMD_ARG_TGT_ARCH": "x64",
}


PROBES = ("ask", "clean", "nested")


def _compile(
    tmp_path: Path,
    goal: str = "ask",
    fail: bool | str = False,
    msvc_path: str = "",
    args: tuple[str, ...] = (),
    **env: str,
) -> tuple[subprocess.CompletedProcess[str], bool]:
    """Run *goal* on a Windows with no MSVC environment loaded.

    Returns the run, and whether it looked for Visual Studio. ``ask``
    prints what a recipe sees, one variable a line."""
    path = msvc_path or f"/vs/bin:{os.environ['PATH']}"
    changed = {"Path": path, **CHANGED}
    changed["VCPKG_ROOT"] = "C:\\VS 18\\VC\\vcpkg"
    (tmp_path / "changed").write_text(
        "".join(f"{k}={v}\n" for k, v in changed.items()), encoding="utf-8"
    )
    stub = _script(
        tmp_path / "msvc env.sh",
        f'echo "$1" > "{tmp_path}/asked"\n'
        + (
            "echo noise\n"
            + (
                f"echo 'msvc-env: no tools {fail}' >&2\n"
                if isinstance(fail, str)
                else "echo 'msvc-env: it'\\''s gone' >&2\n"
            )
            + "exit 1\n"
            if fail
            else ""
        )
        + f'cat "{tmp_path}/changed" >> "$GITHUB_ENV"\necho chatter\n',
    )
    names = [*CHANGED, "PATH", "VCPKG_ROOT", "CC", "CMAKE_GENERATOR"]
    names.append("UV_PYTHON_ARCH")
    show = " ".join(f'"{n}=$${n}"' for n in names)
    show += ' "C_PLATFORM=$(C_PLATFORM)"'
    probe = tmp_path / "probe.mk"
    probe.write_text(
        f"ask clean: ; @printf '%s\\n' {show}\n"
        "nested: ; @$(MAKE) -s -f Makefile msvc-env-check\n",
        encoding="utf-8",
    )
    base = nested_make_env(
        "MSYSTEM",
        "VSCMD_ARG_TGT_ARCH",
        "CC",
        "CMAKE_GENERATOR",
        "MSVC_ARCH",
        "DOPPLER_MSVC_FROM",
        "UV_PYTHON_ARCH",
        "C_PLATFORM",
        "PROCESSOR_ARCHITECTURE",
        "PROCESSOR_ARCHITEW6432",
        "PROCESSOR_IDENTIFIER",
        "UV_PYTHON",
    )
    base["VCPKG_ROOT"] = "/mine"
    # Not uv's: told x86_64 for Windows, it fetches a Python that an ARM box
    # running this simulation cannot run.
    base["PYTHON_EXECUTABLE"] = "/fake/python"
    # With no UV_PYTHON, make keeps the version of the venv it finds. The
    # checkout's own is whatever the suite runs on, and on 3.9 or 3.10 an
    # ARM64 build is refused; no venv there leaves make on its default.
    no_venv = tmp_path / "no-venv"
    base["UV_PROJECT_ENVIRONMENT"] = str(no_venv)
    cmd = ["make", "-s", "-C", str(REPO), "-f", "Makefile"]
    r = subprocess.run(
        [
            *cmd,
            *(["-f", probe.as_posix()] if goal in PROBES else []),
            goal,
            *args,
            f"MSVC_ENV_SH={stub.as_posix()}",
            f"BUILD_DIR={tmp_path}/b",
        ],
        capture_output=True,
        text=True,
        env={**base, "OS": "Windows_NT", "STD_SHELL": "/bin/sh", **env},
    )
    assert not no_venv.exists(), "make created a venv"
    return r, (tmp_path / "asked").exists()


def _seen(r: subprocess.CompletedProcess[str]) -> dict[str, str]:
    assert r.returncode == 0, r.stdout + r.stderr
    return dict(ln.split("=", 1) for ln in r.stdout.splitlines())


def _database() -> str | None:
    """Where the checkout's compile_commands.json points, if anywhere."""
    link = REPO / "compile_commands.json"
    return os.readlink(link) if link.is_symlink() else None


@simulated
def test_the_msvc_environment_reaches_the_recipes(tmp_path: Path) -> None:
    r, _ = _compile(tmp_path)
    got = _seen(r)
    assert {k: got[k] for k in CHANGED} == CHANGED
    assert got["PATH"] == f"/vs/bin:{os.environ['PATH']}"
    assert got["VCPKG_ROOT"] == "/mine", "Visual Studio's copy replaced it"
    assert (tmp_path / "asked").read_text(encoding="utf-8") == "x64\n"


@simulated
def test_the_msvc_environment_is_loaded_once_and_only_to_compile(
    tmp_path: Path,
) -> None:
    """Failing case: every `make help` or nested make pays a vcvarsall."""
    for env in ({"VSCMD_ARG_TGT_ARCH": "x64"}, {"OS": ""}):
        assert not _compile(tmp_path, **env)[1], env
    for goal in ("clean", "print-uv-version"):
        r, looked = _compile(tmp_path, goal=goal)
        assert r.returncode == 0 and not looked, goal


@simulated
def test_the_msvc_environment_file_is_rewritten_only_when_it_changes(
    tmp_path: Path,
) -> None:
    """Failing case: `make test` left build/msvc-env.mk behind.

    The file sits in BUILD_DIR, the working directory of most ctests, so
    check_test_leaks.py fails a passing run whenever it is written during
    one, even with the bytes it already had."""
    assert _compile(tmp_path)[0].returncode == 0
    mk = tmp_path / "b" / "msvc-env.mk"
    old = mk.stat().st_mtime_ns - 10**10
    os.utime(mk, ns=(old, old))
    r, _ = _compile(tmp_path)
    assert r.returncode == 0, r.stdout + r.stderr
    assert mk.stat().st_mtime_ns == old, "rewritten with the same bytes"
    r, _ = _compile(tmp_path, msvc_path="/vs/other:/usr/bin:/bin")
    assert mk.stat().st_mtime_ns != old, "a changed environment was kept"
    assert "/vs/other" in mk.read_text(encoding="utf-8")


@simulated
def test_the_msvc_environment_file_is_replaced_by_a_rename(
    tmp_path: Path,
) -> None:
    """Failing case: built in the system temp directory and moved from
    there, a copy wherever that is another filesystem, so a second make
    can include it half-written (#3826).

    A logging mktemp on PATH records each template it is given: the file
    that becomes msvc-env.mk must be made in its own directory."""
    log = tmp_path / "mktemp.log"
    real = shutil.which("mktemp")
    assert real
    wrap = _script(
        tmp_path / "wrap" / "mktemp",
        f'printf "%s\\n" "$*" >> "{log}"\nexec "{real}" "$@"\n',
    )
    path = f"{wrap.parent}:{os.environ['PATH']}"
    r, _ = _compile(tmp_path, PATH=path)
    assert r.returncode == 0, r.stdout + r.stderr
    made = log.read_text(encoding="utf-8").splitlines()
    beside = f"{tmp_path}/b/"
    assert any(m.startswith(beside) for m in made), made
    left = [p.name for p in (tmp_path / "b").glob(".msvc-env.mk.*")]
    assert not left, f"the temporary file stayed: {left}"


@simulated
def test_no_visual_studio_stops_the_targets_that_compile(
    tmp_path: Path,
) -> None:
    before = _database()
    for goal in ("build", "pyext", "package-c"):
        r, _ = _compile(tmp_path, goal, fail=True, PREFIX=str(tmp_path / "p"))
        assert r.returncode != 0, goal
        assert "msvc-env: it's gone" in r.stdout, r.stdout + r.stderr
        assert "noise" not in r.stdout
        assert not (tmp_path / "b").exists(), f"{goal} wrote something"
        assert _database() == before, f"{goal} moved compile_commands.json"
    r, _ = _compile(tmp_path, fail=True)
    assert r.returncode == 0, "a goal that compiles nothing must still run"


@simulated
def test_windows_builds_with_clang_cl_and_ninja(tmp_path: Path) -> None:
    got = _seen(_compile(tmp_path)[0])
    assert (got["CC"], got["CMAKE_GENERATOR"]) == ("clang-cl", "Ninja")
    mine = {"CC": "clang", "CMAKE_GENERATOR": "Ninja Multi-Config"}
    got = _seen(_compile(tmp_path, **mine)[0])
    assert {k: got[k] for k in mine} == mine
    got = _seen(_compile(tmp_path, OS="")[0])
    assert (got["CC"], got["CMAKE_GENERATOR"]) == ("", "")


@simulated
def test_a_first_build_on_windows_links_nothing(tmp_path: Path) -> None:
    """Failing case: Git's `ln -s` copies, and on a fresh clone there is no
    database to copy yet, so the first `make` stops there."""
    # make leaves a target alone when it exists, as it does in a built tree.
    new = ("-n", "-B")
    for system, linked in (("Windows_NT", False), ("", True)):
        r, _ = _compile(tmp_path, "build", args=new, OS=system)
        assert r.returncode == 0, r.stdout + r.stderr
        assert ("ln -sfn" in r.stdout) is linked, r.stdout


@simulated
def test_uvs_python_is_of_the_architecture_that_is_built(
    tmp_path: Path,
) -> None:
    """Failing case: a native ARM64 uv brings an ARM64 Python, which cannot
    load the x64 extensions."""
    for env, arch in (
        ({}, "x86_64"),
        ({"MSVC_ARCH": "arm64"}, "aarch64"),
        ({"MSVC_ARCH": "x64_arm64"}, "aarch64"),
        ({"MSVC_ARCH": "x86"}, "x86"),
        ({"MSVC_ARCH": "ARM64"}, "aarch64"),
        ({"MSVC_ARCH": "X86"}, "x86"),
        ({"VSCMD_ARG_TGT_ARCH": "arm64"}, "aarch64"),
        ({"MSVC_ARCH": ""}, "x86_64"),
        ({"MSVC_ARCH": "", **_machine(ON_ARM["32-bit"])}, "aarch64"),
        ({"UV_PYTHON_ARCH": "mine"}, "mine"),
        ({"OS": ""}, ""),
    ):
        r, _ = _compile(tmp_path, **env)
        assert _seen(r)["UV_PYTHON_ARCH"] == arch, env


ARM_CPU = "ARMv8 (64-bit) Family 8 Model 2 Revision 201, Qualcomm"
# What make is given on an ARM64 machine, by what make itself is. winget's is
# the 32-bit one; read on a Windows 11 ARM64 machine from PowerShell, Git
# Bash, a 32-bit cmd and an x64 one, except that no x64 make was at hand.
ON_ARM = {
    "32-bit": ("x86", "ARM64", ARM_CPU),
    "x64": ("AMD64", "", ARM_CPU),
    "native": ("ARM64", "", ARM_CPU),
}
ON_X64 = {
    "32-bit, Intel": ("x86", "AMD64", "Intel64 Family 6 Model 189 Stepping 1"),
    "32-bit, AMD": ("x86", "AMD64", "AMD64 Family 26 Model 68 Stepping 0"),
    "x64": ("AMD64", "", "Intel64 Family 6 Model 189 Stepping 1"),
    "nothing set": ("", "", ""),
}


def _machine(row: tuple[str, str, str]) -> dict[str, str]:
    names = ("ARCHITECTURE", "ARCHITEW6432", "IDENTIFIER")
    return {f"PROCESSOR_{n}": v for n, v in zip(names, row)}


@simulated
@pytest.mark.parametrize(
    ("row", "arch"),
    [(r, ("arm64", "aarch64", "windows-arm64")) for r in ON_ARM.values()]
    + [(r, ("x64", "x86_64", "windows-x86_64")) for r in ON_X64.values()],
    ids=[f"arm-{k}" for k in ON_ARM] + [f"x64-{k}" for k in ON_X64],
)
def test_the_default_is_the_machines_own_architecture(
    tmp_path: Path, row: tuple[str, str, str], arch: tuple[str, str, str]
) -> None:
    """Failing case: make and Git's sh are emulated on Windows on Arm, and
    either one's own architecture is not the machine's (#3820)."""
    r, _ = _compile(tmp_path, **_machine(row))
    seen = _seen(r)
    asked = (tmp_path / "asked").read_text(encoding="utf-8").strip()
    assert (asked, seen["UV_PYTHON_ARCH"], seen["C_PLATFORM"]) == arch


@simulated
def test_x64_is_selectable_on_an_arm64_machine(tmp_path: Path) -> None:
    on_arm = _machine(ON_ARM["32-bit"])
    r, _ = _compile(tmp_path, MSVC_ARCH="x64", **on_arm)
    assert _seen(r)["UV_PYTHON_ARCH"] == "x86_64"
    assert (tmp_path / "asked").read_text(encoding="utf-8") == "x64\n"
    # An x64 developer prompt decides, as it does for the compiler.
    (tmp_path / "asked").unlink()
    r, looked = _compile(tmp_path, VSCMD_ARG_TGT_ARCH="x64", **on_arm)
    assert _seen(r)["UV_PYTHON_ARCH"] == "x86_64"
    assert not looked


@simulated
def test_the_architecture_and_who_chose_it_are_printed(
    tmp_path: Path,
) -> None:
    for tool in ("clang-cl", "cmake", "ninja"):
        _script(tmp_path / "vs" / tool, "echo 1.0\n")
    path = f"{tmp_path}/vs:{os.environ['PATH']}"
    for env, line in (
        ({}, "building for arm64, from this machine"),
        ({"MSVC_ARCH": ""}, "building for arm64, from this machine"),
        ({"MSVC_ARCH": "x64"}, "building for x64, from MSVC_ARCH"),
        (
            {"VSCMD_ARG_TGT_ARCH": "x64"},
            "building for x64, from the developer environment already loaded",
        ),
    ):
        r, _ = _compile(
            tmp_path,
            "toolchain-versions",
            msvc_path=path,
            PATH=path,
            **_machine(ON_ARM["32-bit"]),
            **env,
        )
        assert r.returncode == 0, r.stdout + r.stderr
        assert line in r.stdout.splitlines(), r.stdout


@simulated
@pytest.mark.parametrize("arm", [True, False])
def test_missing_build_tools_name_the_way_on(
    tmp_path: Path, arm: bool
) -> None:
    """Failing case: the x64 group's advice for a missing ARM64 component,
    or a quiet x64 build on an ARM64 machine that lacks it."""
    says = "for arm64 (X.VC.Tools.ARM64)" if arm else "for x64 (X.x86.x64)"
    r, _ = _compile(
        tmp_path,
        "build",
        fail=says,
        **_machine(ON_ARM["32-bit"] if arm else ON_X64["32-bit, AMD"]),
    )
    assert r.returncode != 0
    said = " ".join(r.stdout.split())
    assert says in said, r.stdout + r.stderr
    assert ("jrx install-deps -Group dev-arm64" in said) is arm, said
    assert ("pass MSVC_ARCH=x64 to build for x64" in said) is arm, said
    assert ("[dev.winget]" in said) is not arm, said
    assert not (tmp_path / "b").exists()


@simulated
@pytest.mark.parametrize(
    ("python", "env", "refused"),
    [
        ("3.10", {}, True),
        ("3.9.13", {}, True),
        ("310", {}, True),
        ("3.11", {}, False),
        ("3.10", {"MSVC_ARCH": "x64"}, False),
        ("3.10", _machine(ON_X64["x64"]), False),
    ],
)
def test_a_python_numpy_has_no_arm64_wheel_for_is_refused(
    tmp_path: Path, python: str, env: dict[str, str], refused: bool
) -> None:
    """Failing case: uv builds NumPy from source while make is still being
    read, and the error is NumPy's."""
    env = {**_machine(ON_ARM["32-bit"]), **env, "UV_PYTHON": python}
    r, _ = _compile(tmp_path, **env)
    assert (r.returncode != 0) is refused, r.stdout + r.stderr
    said = " ".join(r.stderr.split())
    if refused:
        assert (
            f"Python {python} cannot be used for an ARM64 Windows build: "
            "NumPy publishes no ARM64 wheel for it. Set UV_PYTHON to 3.11 or "
            "later, or pass MSVC_ARCH=x64 to build for x64" in said
        ), said
    r, _ = _compile(tmp_path, goal="clean", **env)
    assert r.returncode == 0, "make clean must always run"


@simulated
@pytest.mark.parametrize("python", ["3.9", "3.10", "3.12"])
def test_an_old_venv_is_refused_with_no_python_named(
    tmp_path: Path, python: str
) -> None:
    """Failing case: nobody set UV_PYTHON, and make keeps the version of an
    x64 venv from before, which NumPy has no ARM64 wheel for."""
    venv = tmp_path / "old"
    venv.mkdir()
    (venv / "pyvenv.cfg").write_text(
        f"version_info = {python}.1\n", encoding="utf-8"
    )
    r, _ = _compile(
        tmp_path,
        UV_PROJECT_ENVIRONMENT=str(venv),
        **_machine(ON_ARM["32-bit"]),
    )
    said = " ".join(r.stderr.split())
    sentence = (
        f"Python {python} cannot be used for an ARM64 Windows build: NumPy "
        "publishes no ARM64 wheel for it. Set UV_PYTHON to 3.11 or later, or "
        "pass MSVC_ARCH=x64 to build for x64"
    )
    refused = python != "3.12"
    assert (r.returncode != 0) is refused, r.stdout + r.stderr
    assert (sentence in said) is refused, said


def _tree(
    where: Path,
    record: str | None,
    crlf: str = "\r\n",
    version: str = "4.2.3",
    **more: str,
) -> None:
    """A tree as CMake leaves it, with an older version's record beside.

    ``version`` names the record's directory. The cache says 4.2.3 whatever
    follows it. ``more`` is further records: a suffix, and its line."""
    where.mkdir(parents=True)
    names = zip(("MAJOR", "MINOR", "PATCH"), (4, 2, 3))
    cache = [f"CMAKE_CACHE_{n}_VERSION:INTERNAL={v}" for n, v in names]
    (where / "CMakeCache.txt").write_text(
        crlf.join([*cache, ""]), encoding="utf-8"
    )
    for name, line in (
        ("3.31.0", "set(MSVC_C_ARCHITECTURE_ID X86)"),
        (version, record),
        *((f"4.2.3-{suffix}", line) for suffix, line in more.items()),
    ):
        if line is None:
            continue
        at = where / "CMakeFiles" / name / "CMakeCCompiler.cmake"
        at.parent.mkdir(parents=True)
        text = f"set(CMAKE_C_COMPILER x){crlf}{line}{crlf}"
        at.write_text(text, encoding="utf-8")


@simulated
@pytest.mark.parametrize(
    ("record", "says"),
    [
        ("set(MSVC_C_ARCHITECTURE_ID ARM64)", ""),
        ('set(CMAKE_C_COMPILER_ARCHITECTURE_ID "aarch64")', ""),
        ("set(MSVC_C_ARCHITECTURE_ID x64)", "was configured for x64"),
        (
            'set(CMAKE_C_COMPILER_ARCHITECTURE_ID "x86_64")',
            "was configured for x64",
        ),
        ("set(SOMETHING_ELSE 1)", "does not say"),
        (None, ""),
    ],
)
@pytest.mark.parametrize("version", ["4.2.3", "4.2.3-msvc6", "4.2.3-rc1"])
@pytest.mark.parametrize("prompt", [False, True])
def test_a_build_tree_of_another_architecture_is_refused(
    tmp_path: Path, record: str | None, says: str, version: str, prompt: bool
) -> None:
    """Failing case: "machine type x64 conflicts with arm64", from the
    linker, minutes in (#3857). Also in a developer prompt.

    The other failing case is a right tree refused: Visual Studio's CMake
    has a suffix in its version, which the cache leaves out. And a configure
    that failed leaves a cache and no record; the next make must reach it,
    not stop here."""
    _tree(tmp_path / "b", record, version=version)
    env = {"VSCMD_ARG_TGT_ARCH": "arm64"} if prompt else {}
    r, _ = _compile(
        tmp_path, "msvc-env-check", **_machine(ON_ARM["32-bit"]), **env
    )
    assert (r.returncode != 0) is bool(says), r.stdout + r.stderr
    assert says in r.stderr, r.stderr
    if says:
        assert "'make clean'" in r.stderr and "for arm64" in r.stderr
        assert ("MSVC_ARCH=x64" in r.stderr) is ("x64" in says and not prompt)


@simulated
@pytest.mark.parametrize("wrong", ["plain", "suffixed", "neither"])
def test_two_cmakes_of_one_version_must_both_agree(
    tmp_path: Path, wrong: str
) -> None:
    line = {
        k: f"set(MSVC_C_ARCHITECTURE_ID {'x64' if wrong == k else 'ARM64'})"
        for k in ("plain", "suffixed")
    }
    _tree(tmp_path / "b", line["plain"], msvc1=line["suffixed"])
    r, _ = _compile(tmp_path, "msvc-env-check", MSVC_ARCH="arm64")
    assert (r.returncode == 0) is (wrong == "neither"), r.stderr
    assert ("was configured for x64" in r.stderr) is (wrong != "neither")


@simulated
@pytest.mark.parametrize("given", ["", "command line", "x64"])
def test_a_nested_make_says_who_chose_as_the_one_above_it_would(
    tmp_path: Path, given: str
) -> None:
    """Failing case: `package-c-tarball` runs `package-c`, which found the
    environment loaded and blamed a developer prompt nobody had opened."""
    _tree(tmp_path / "b", "set(MSVC_C_ARCHITECTURE_ID ARM64)")
    env = {"MSVC_ARCH": given} if given == "x64" else {}
    args = ("MSVC_ARCH=",) if given == "command line" else ()
    r, _ = _compile(tmp_path, "nested", args=args, **env)
    said = f"from {'MSVC_ARCH' if given == 'x64' else 'this machine'})"
    assert r.returncode != 0
    assert said in r.stderr and "pass MSVC_ARCH=arm64" in r.stderr, r.stderr


@simulated
def test_a_build_tree_never_configured_is_no_mismatch(tmp_path: Path) -> None:
    (tmp_path / "b").mkdir()
    r, _ = _compile(tmp_path, "msvc-env-check")
    assert r.returncode == 0, r.stdout + r.stderr


@simulated
def test_the_c_archive_is_named_for_the_architecture_that_is_built(
    tmp_path: Path,
) -> None:
    """Failing case: ``uname -m`` named it, and on Windows on Arm that is
    the shell's architecture, whatever was compiled (#3820)."""
    here = os.uname()
    system = here.sysname.lower().replace("darwin", "macos")
    for env, name in (
        ({}, "windows-x86_64"),
        ({"MSVC_ARCH": "arm64"}, "windows-arm64"),
        ({"MSVC_ARCH": "x64_arm64"}, "windows-arm64"),
        ({"MSVC_ARCH": "x86"}, "windows-x86"),
        ({"MSVC_ARCH": "ARM64"}, "windows-arm64"),
        ({"MSVC_ARCH": "x64_ARM64"}, "windows-arm64"),
        ({"MSVC_ARCH": "X86"}, "windows-x86"),
        ({"VSCMD_ARG_TGT_ARCH": "arm64"}, "windows-arm64"),
        (
            {"VSCMD_ARG_TGT_ARCH": "x64", "MSVC_ARCH": "arm64"},
            "windows-x86_64",
        ),
        ({"OS": ""}, f"{system}-{here.machine}"),
    ):
        r, _ = _compile(tmp_path, **env)
        assert _seen(r)["C_PLATFORM"] == name, env


@simulated
def test_the_toolchain_is_printed_from_the_loaded_environment(
    tmp_path: Path,
) -> None:
    """Failing case: the caller's own clang-cl is recorded, and the build
    uses the one the MSVC environment puts in front of it."""
    for where in ("vs bin", "caller"):
        for tool in ("clang-cl", "cmake", "ninja"):
            _script(tmp_path / where / tool, f"echo '{where} {tool} 1.0'\n")
    tools = os.environ["PATH"]
    r, _ = _compile(
        tmp_path,
        goal="toolchain-versions",
        msvc_path=f"{tmp_path}/vs bin:{tools}",
        PATH=f"{tmp_path}/caller:{tools}",
    )
    assert r.returncode == 0, r.stdout + r.stderr
    for tool in ("clang-cl", "cmake", "ninja"):
        assert f"{tmp_path}/vs bin/{tool}\nvs bin {tool} 1.0" in r.stdout
    assert "built for" in r.stdout and "caller" not in r.stdout, r.stdout
    r, _ = _compile(tmp_path, goal="toolchain-versions", fail=True)
    assert r.returncode != 0 and "msvc-env: it's gone" in r.stdout


# What a POSIX sh may refuse. dash took `pipefail` only in its later builds,
# so a script that uses it runs on a new Ubuntu and not in the CI images.
BASHISM = re.compile(
    r"pipefail|\[\[ |^\s*\(\(|[<>]\(|<<<|&>|\w\+?=\("
    r"|\$\{\w+(\^|,|:\d|/)"
    r"|^\s*(function|declare|source|shopt|mapfile)\s"
)


def _run_as_sh() -> set[str]:
    """The tracked scripts something here starts as ``sh <script>``."""
    files = subprocess.run(
        ["git", "ls-files", "*.sh", "*.mk", "Makefile", "*.yml"],
        cwd=REPO,
        capture_output=True,
        text=True,
        check=True,
    ).stdout.split()
    names = {f.rsplit("/", 1)[-1]: f for f in files if f.endswith(".sh")}
    called = re.compile(r"(?<![\w./-])sh +[^\s;|&]*?([\w-]+\.sh)\b")
    return {
        names[name]
        for f in files
        for ln in (REPO / f).read_text(encoding="utf-8").splitlines()
        if not ln.lstrip().startswith("#")
        for name in called.findall(ln.replace("$(dirname ", ""))
        if name in names
    }


def test_a_script_started_with_sh_is_posix_sh() -> None:
    """Failing case: it passes where ``sh`` is bash or a new dash, and stops
    at ``set: Illegal option -o pipefail`` in the CI images."""
    scripts = _run_as_sh()
    assert "scripts/msvc-make-env.sh" in scripts, scripts
    for name in sorted(scripts):
        lines = (REPO / name).read_text(encoding="utf-8").splitlines()
        assert lines[0] == "#!/bin/sh", f"{name}: {lines[0]}"
        bad = [
            ln
            for ln in lines
            if BASHISM.search(ln) and not ln.lstrip().startswith("#")
        ]
        assert not bad, f"{name} is started as `sh`: {bad}"


def test_nothing_make_runs_chooses_the_compiler_again() -> None:
    """The Makefile is the one home for the choice. Not read here: what
    builds without make (windows.yml, the vcpkg triplet, the docs)."""
    flows = [REPO / ".github/workflows" / n for n in ("ci.yml", "release.yml")]
    scripts = sorted((REPO / "tests/install").rglob("*.sh"))
    assert scripts
    for path in [*flows, *scripts]:
        bad = [
            ln
            for ln in path.read_text(encoding="utf-8").splitlines()
            if re.search(r"CMAKE_C_COMPILER|-G ?['\"]?Ninja", ln)
            and not ln.lstrip().startswith("#")
        ]
        assert not bad, f"{path}: {bad}"
