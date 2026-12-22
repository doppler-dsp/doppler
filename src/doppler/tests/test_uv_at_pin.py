"""Any installed uv runs the make targets (#3694).

pyproject.toml pins uv to one version, because uv.lock's bytes depend on the
uv that writes it, and a contributor's uv is whatever winget, brew or pacman
installed that day. `scripts/uv-at-pin.sh` keeps the pinned one beside it and
the Makefile puts that first on PATH.

The uv on PATH is a stub with the real refusal's words, and it does the
fetch too, so no network is touched. The make-level cases run the repo's own
Makefile with it.
"""

from __future__ import annotations

import os
import subprocess
from typing import TYPE_CHECKING

import pytest

from doppler.tests._platform import posix_only
from doppler.tests._repo import nested_make_env, repo_root

if TYPE_CHECKING:
    from pathlib import Path

pytestmark = posix_only("execs #!/bin/sh stubs by path")

REPO = repo_root(__file__)
PIN = subprocess.run(
    ["python3", "scripts/check_uv_pin.py", "--print-version"],
    cwd=REPO,
    capture_output=True,
    text=True,
    check=True,
).stdout.strip()

REFUSAL = (
    f"error: Required uv version `=={PIN}` does not match the running "
    "version `99.0.0`"
)

# What uv does: `--version` always answers, `uv tool` reads no project
# settings, and whatever does read them is refused. The uv it installs names
# its own version as its interpreter. Like uv, it installs into UV_TOOL_DIR
# (else the user's own tool directory), links the binary into
# UV_TOOL_BIN_DIR, and leaves a tool whose receipt is there as it is, binary
# and all, unless asked to --reinstall. What it installs is hard-linked from
# its cache (XDG_CACHE_HOME/uv), so damage to one is damage to both, unless
# asked for --no-cache. WRONG_VERSION stands for a fetch that yields another
# uv than the one asked for, and STUB_PY for the interpreter the uv it
# installs names (Windows' D:\a\...\python.exe, say).
OFF_PIN = f"""
case "$*" in
--version) echo "uv 99.0.0" ;;
"tool install "*)
  echo "$*" >> "$STUBS/fetch.log"
  [ -z "${{FETCH_FAILS:-}}" ] || {{ echo "error: offline" >&2; exit 2; }}
  for last; do :; done
  v=${{WRONG_VERSION:-${{last#uv==}}}}
  tools=${{UV_TOOL_DIR:-${{XDG_DATA_HOME:-$HOME/.local/share}}/uv/tools}}
  mkdir -p "$tools/uv/bin" "$UV_TOOL_BIN_DIR"
  case " $* " in
  *" --reinstall "*) ;;
  *) [ -e "$tools/uv/uv-receipt.toml" ] && exit 0 ;;
  esac
  wheel=$XDG_CACHE_HOME/uv/uv-$v
  case " $* " in
  *" --no-cache "*) wheel=$tools/uv/fresh; rm -f "$wheel" ;;
  esac
  [ -e "$wheel" ] || {{
    mkdir -p "${{wheel%/*}}"
    cat > "$wheel" <<UV
#!/bin/sh
case "\\$1" in
--version) echo "uv $v" ;;
*) printf '%s\\n' "\\${{STUB_PY:-/python/of/$v}}" ;;
esac
UV
    chmod +x "$wheel"
  }}
  ln -f "$wheel" "$tools/uv/bin/uv"
  : > "$tools/uv/uv-receipt.toml"
  ln -sf "$tools/uv/bin/uv" "$UV_TOOL_BIN_DIR/uv" ;;
*) echo '{REFUSAL}' >&2; exit 2 ;;
esac
"""


def _exe(path: Path, body: str) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text("#!/bin/sh\n" + body, encoding="utf-8")
    path.chmod(0o755)


@pytest.fixture
def env(tmp_path: Path) -> dict[str, str]:
    """A box whose only uv is off the pin."""
    stubs = tmp_path / "my stubs"
    _exe(stubs / "uv", OFF_PIN)
    # DP_UV_PIN_FAILED too: a make running this suite whose own fetch failed
    # exports it, and it would stop every fetch here.
    base = nested_make_env(
        "UV", "PYTHON_EXECUTABLE", "JUST_BUILDIT_PYTHON", "DP_UV_PIN_FAILED"
    )
    return {
        **base,
        "PATH": f"{stubs}:{os.environ['PATH']}",
        "STUBS": str(stubs),
        "XDG_CACHE_HOME": f"{tmp_path}/my cache",
        "XDG_DATA_HOME": f"{tmp_path}/my data",
        "UV_PYTHON": "3.12",
    }


def _fetches(env: dict[str, str]) -> int:
    log = os.path.join(env["STUBS"], "fetch.log")
    if not os.path.exists(log):
        return 0
    with open(log, encoding="utf-8") as f:
        return len(f.readlines())


def _script(
    env: dict[str, str], *args: str, python: str = "python3"
) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        ["sh", "scripts/uv-at-pin.sh", python, *args],
        cwd=REPO,
        capture_output=True,
        text=True,
        env=env,
    )


def _make(
    tmp_path: Path, env: dict[str, str], *args: str, goal: str = "ask"
) -> subprocess.CompletedProcess[str]:
    """Print the interpreter make chose, and the uv its recipes run.

    `exe` prints the interpreter with printf, so a backslash in it survives
    the recipe's own shell; `nested` runs `named` in a make of its own."""
    probe = tmp_path / "probe.mk"
    probe.write_text(
        "ask: ; @echo '$(PYTHON_EXECUTABLE)'; $(UV) --version\n"
        "exe: ; @printf '%s\\n' '$(PYTHON_EXECUTABLE)'\n"
        "named: ; @echo '$(_PY_UV)'\n"
        "sep: ; @echo '$(_PATH_SEP)'\n"
        f"nested: ; @$(MAKE) -s -f Makefile -f '{probe}' named\n",
        encoding="utf-8",
    )
    return subprocess.run(
        ["make", "-s", "-f", "Makefile", "-f", str(probe), goal, *args],
        cwd=REPO,
        capture_output=True,
        text=True,
        env=env,
    )


def test_make_runs_the_pinned_uv_beside_another(
    tmp_path: Path, env: dict[str, str]
) -> None:
    """Failing case: uv's refusal, in every target that reads the project."""
    r = _make(tmp_path, env)
    assert r.stdout.splitlines() == [f"/python/of/{PIN}", f"uv {PIN}"], (
        r.stdout + r.stderr
    )
    assert "99.0.0" in r.stderr and PIN in r.stderr, "said nothing"
    # In full, because make before 4.4 does not export PATH to $(shell).
    named = _make(tmp_path, env, goal="named").stdout
    assert named == f'"{env["XDG_CACHE_HOME"]}/doppler/uv/{PIN}/uv"\n'
    assert _fetches(env) == 1
    again = _make(tmp_path, env)
    assert again.stdout == r.stdout and not again.stderr, again.stderr
    assert _fetches(env) == 1, "fetched again"
    mine = subprocess.run(
        ["uv", "--version"], capture_output=True, text=True, env=env
    )
    assert mine.stdout == "uv 99.0.0\n", "the box's own uv was changed"
    assert not os.path.exists(env["XDG_DATA_HOME"]), (
        "fetched into the user's own uv tool directory"
    )


def _pinned(env: dict[str, str]) -> str:
    return f"{env['XDG_CACHE_HOME']}/doppler/uv/{PIN}"


def test_a_damaged_cache_is_fetched_again(env: dict[str, str]) -> None:
    """An empty uv exits 0 and says nothing, so every recipe would pass.

    The receipt is still there, so only --reinstall replaces it, and the
    cache it was linked from is empty too, so only --no-cache mends it."""
    assert _script(env).stdout == f"{_pinned(env)}\n"
    with open(f"{_pinned(env)}/tool/uv/bin/uv", "w"):
        pass
    r = _script(env)
    assert (r.returncode, r.stdout) == (0, f"{_pinned(env)}\n"), r.stderr
    assert _fetches(env) == 2
    ran = subprocess.run(
        [f"{_pinned(env)}/uv", "--version"], capture_output=True, text=True
    )
    assert ran.stdout == f"uv {PIN}\n", "the empty uv was kept"


def test_a_fetch_of_another_version_names_no_directory(
    env: dict[str, str],
) -> None:
    env["WRONG_VERSION"] = "98.0.0"
    r = _script(env)
    assert r.returncode != 0 and r.stdout == "", r.stdout
    assert f"answers '98.0.0' to --version, not {PIN}" in r.stderr, r.stderr


def test_a_uv_that_accepts_the_project_is_used_as_it_is(
    env: dict[str, str], tmp_path: Path
) -> None:
    _exe(tmp_path / "my stubs" / "uv", "echo fine\n")
    r = _script(env)
    assert (r.returncode, r.stdout, r.stderr) == (0, "", "")
    assert _fetches(env) == 0


def test_only_the_version_refusal_fetches(
    env: dict[str, str], tmp_path: Path
) -> None:
    """Another uv would fail the same way on, say, a broken uv.toml."""
    _exe(tmp_path / "my stubs" / "uv", "echo 'error: bad uv.toml' >&2\nexit 2")
    r = _script(env)
    assert (r.returncode, r.stdout) == (0, "")
    assert _fetches(env) == 0


def test_a_failed_fetch_says_so_and_names_no_directory(
    tmp_path: Path, env: dict[str, str]
) -> None:
    env["FETCH_FAILS"] = "1"
    r = _script(env)
    assert r.returncode != 0 and r.stdout == "", r.stdout
    assert "offline" in r.stderr, "uv's own reason is lost"
    assert f"uv {PIN} could not be fetched" in r.stderr, r.stderr
    r = _make(tmp_path, env, goal="python-executable-check")
    assert r.returncode != 0
    assert REFUSAL in r.stdout + r.stderr, r.stdout + r.stderr


def test_a_failed_fetch_is_not_tried_again_by_a_nested_make(
    tmp_path: Path, env: dict[str, str]
) -> None:
    """Offline, uv takes about 13 s to give up, and make nests makes (#3824).

    Failing case: without the export, the nested make fetches again."""
    env["FETCH_FAILS"] = "1"
    r = _make(tmp_path, env, goal="nested")
    assert _fetches(env) == 1, r.stderr
    assert "not tried again" in r.stderr, r.stderr
    # For that make's life only: the next one tries, so a box back online
    # is not stuck with the refusal.
    _make(tmp_path, env, goal="named")
    assert _fetches(env) == 2


def test_an_interpreter_path_with_a_backslash_reaches_make_whole(
    tmp_path: Path, env: dict[str, str]
) -> None:
    """uv names D:\\a\\...\\python.exe on Windows CI (#3824).

    Failing case: the probe's printf reverted to echo. dash, /bin/sh on
    Debian and Ubuntu, reads that \\a as a bell. Where sh's echo leaves a
    backslash alone (bash as sh) the revert stays green here, so CI's
    Ubuntu jobs are this test's check."""
    env["STUB_PY"] = "D:\\a\\python.exe"
    r = _make(tmp_path, env, goal="exe")
    assert r.stdout == "D:\\a\\python.exe\n", r.stdout + r.stderr


def test_a_pin_read_with_a_carriage_return_names_the_same_directory(
    tmp_path: Path, env: dict[str, str]
) -> None:
    """Windows' Python ends its line with \\r\\n (#3824).

    Failing case: without the \\r stripped, it rides into the version
    asked for, the directory and the version compared, and the directory
    printed ends in \\r."""
    # <python> is split into words, as "uv run --no-project python" is.
    crlf = tmp_path / "crlf-python"
    _exe(crlf, f"printf '{PIN}\\r\\n'\n")
    r = _script(env, python=str(crlf))
    assert (r.returncode, r.stdout) == (0, f"{_pinned(env)}\n"), r.stderr
    # Read on disk, not from stdout: text mode turns a printed "\r\n" into
    # "\n", so the directory would look right with the \r still in it.
    made = os.listdir(f"{env['XDG_CACHE_HOME']}/doppler/uv")
    assert made == [PIN], made


def test_a_native_make_gets_a_windows_path(
    env: dict[str, str], tmp_path: Path
) -> None:
    """`/c/...` in the PATH of a native process names nothing.

    The native spelling stands for the same directory, as C:/ does for /c/,
    through a link: a made-up C:/ would be a directory in the checkout."""
    posix, native = tmp_path / "posix", tmp_path / "native"
    posix.mkdir()
    native.symlink_to(posix)
    _exe(
        tmp_path / "my stubs" / "cygpath",
        f'[ "$1" = -u ] && echo "{posix}" || echo "{native}${{2#{posix}}}"\n',
    )
    del env["XDG_CACHE_HOME"]
    env["LOCALAPPDATA"] = "C:\\Users\\a b"
    assert _script(env, ";").stdout == f"{native}/doppler/uv/{PIN}\n"
    assert _script(env, ":").stdout == f"{posix}/doppler/uv/{PIN}\n"


def test_a_caller_naming_a_uv_and_a_goal_about_it_fetch_nothing(
    tmp_path: Path, env: dict[str, str]
) -> None:
    uv = f"UV={env['STUBS']}/uv".replace(" ", "\\ ")
    r = _make(tmp_path, env, uv)
    assert "uv 99.0.0" in r.stdout, r.stdout + r.stderr
    # Windows respells the caller's value, and it must still count as theirs.
    mine = tmp_path / "mine" / "uv"
    _exe(mine, OFF_PIN)
    win = {"OS": "Windows_NT", "STD_SHELL": "/bin/sh"}
    win |= {"VSCMD_ARG_TGT_ARCH": "x64", "PYTHON_EXECUTABLE": "/fake/python"}
    r = _make(tmp_path, {**env, **win}, f"UV={mine}", goal="named")
    assert r.stdout == f"{mine}\n", r.stdout + r.stderr
    for goal in ("print-uv-version", "bench-pin-check", "help"):
        _make(tmp_path, env, goal=goal)
    assert _fetches(env) == 0


@pytest.mark.parametrize(
    ("host", "sep"),
    [("x86_64-w64-mingw32", ";"), ("x86_64-pc-msys", ":")],
)
def test_path_takes_the_separator_of_the_make_reading_it(
    tmp_path: Path, env: dict[str, str], host: str, sep: str
) -> None:
    """Decided by the make that runs, not guessed from PATH's contents.

    MSYS2's make sees OS=Windows_NT too, and splits PATH on `:`."""
    win = {"OS": "Windows_NT", "STD_SHELL": "/bin/sh"}
    win |= {"VSCMD_ARG_TGT_ARCH": "x64", "PYTHON_EXECUTABLE": "/fake/python"}
    _exe(tmp_path / "my stubs" / "uv", "echo fine\n")
    r = _make(tmp_path, {**env, **win}, f"MAKE_HOST={host}", goal="sep")
    assert r.stdout == f"{sep}\n", r.stdout + r.stderr
    r = _make(tmp_path, env, goal="sep")
    assert r.stdout == ":\n", r.stdout + r.stderr
