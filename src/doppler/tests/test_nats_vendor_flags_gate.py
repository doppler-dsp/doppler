"""`make nats-vendor-flags-check` reads flag ORDER, not flag presence.

The gate (`scripts/check_nats_vendor_flags.py`, #3906) requires every
vendored nats.c source to compile with `-Wno-unused-function` after the
last flag that turns the warning on. Under clang-cl, nats.c's own /W4
comes after anything doppler puts in CMAKE_C_FLAGS, so a check that only
looked for the flag would pass a build that still warns 78 times. These
cases pin the decision on recorded command shapes; the live configure
runs in CI's Linux Build legs and the clang-cl job.
"""

from __future__ import annotations

import importlib.util
import json
import sys
from typing import TYPE_CHECKING

import pytest

from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from pathlib import Path
    from types import ModuleType

REPO = repo_root(__file__)
SCRIPT = REPO / "scripts" / "check_nats_vendor_flags.py"
SWITCH = "-mllvm=-enable-dfa-jump-thread=false"
SRC = "C:/a/doppler/vendor/nats.c/src/conn.c"


@pytest.fixture(scope="module")
def gate() -> ModuleType:
    spec = importlib.util.spec_from_file_location("nats_flags", SCRIPT)
    assert spec is not None and spec.loader is not None
    mod = importlib.util.module_from_spec(spec)
    sys.modules["nats_flags"] = mod
    spec.loader.exec_module(mod)
    return mod


def entry(command: str, file: str = SRC) -> dict[str, object]:
    return {"file": file, "command": command}


def configured(
    build: Path, compiler: str = "Clang 21.1.8", answer: str | None = "1"
) -> Path:
    """What a configure leaves in `build`; `answer` None: never asked."""
    name, version = compiler.split()
    made = build / "CMakeFiles" / "4.2.1" / "CMakeCCompiler.cmake"
    made.parent.mkdir(parents=True, exist_ok=True)
    made.write_text(
        f'set(CMAKE_C_COMPILER_ID "{name}")\n'
        f'set(CMAKE_C_COMPILER_VERSION "{version}")\n'
    )
    line = "" if answer is None else f"DP_HAVE_DFA_SWITCH:INTERNAL={answer}\n"
    (build / "CMakeCache.txt").write_text(f"CMAKE_AR:FILEPATH=ar\n{line}")
    return build


@pytest.mark.parametrize(
    "command",
    [
        # doppler's appended flag after nats.c's WIN32 options
        "clang-cl /W4 /wd4100 -Wno-unused-function -c conn.c",
        # UNIX: nats.c's own string already ends the right way
        "cc -Wall -W -Wno-unused-parameter -Wno-unused-function -c conn.c",
        # the /clang: spelling counts as the flag it carries
        "clang-cl /W4 /clang:-Wno-unused-function -c conn.c",
    ],
)
def test_quiet_when_the_flag_comes_last(
    gate: ModuleType, command: str
) -> None:
    assert gate.check([entry(command)]) == (1, [])


@pytest.mark.parametrize(
    "command",
    [
        # the CMAKE_C_FLAGS placement: before /W4, so it does nothing
        "clang-cl -Wno-unused-function /W4 -c conn.c",
        # no flag at all: the warning as shipped
        "clang-cl /W4 /wd4100 -c conn.c",
        # re-enabled by name after being turned off
        "cc -Wno-unused-function -Wunused-function -c conn.c",
        "cc -Wno-unused-function -Wextra -c conn.c",
        "clang-cl -Wno-unused-function /Wall -c conn.c",
    ],
)
def test_warns_when_an_enabler_comes_last(
    gate: ModuleType, command: str
) -> None:
    assert gate.check([entry(command)]) == (1, [SRC])


def test_arguments_form_and_backslash_paths(gate: ModuleType) -> None:
    file = "C:\\a\\doppler\\vendor\\nats.c\\src\\conn.c"
    e = {
        "file": file,
        "arguments": [
            "clang-cl",
            "-Wno-unused-function",
            "/W4",
            "-c",
            "conn.c",
        ],
    }
    assert gate.check([e]) == (1, [file])


def test_only_nats_sources_are_judged(gate: ModuleType) -> None:
    other = entry("cc /W4 -c x.c", "/r/native/src/x.c")
    assert gate.check([other]) == (0, [])


def test_nothing_checked_fails(gate: ModuleType, tmp_path: Path) -> None:
    assert gate.report([], configured(tmp_path), "an empty database") == 1


def test_report_passes_and_fails(gate: ModuleType, tmp_path: Path) -> None:
    good = entry(f"clang-cl /W4 {SWITCH} -Wno-unused-function -c conn.c")
    bad = entry("clang-cl -Wno-unused-function /W4 -c conn.c")
    build = configured(tmp_path)
    assert gate.report([good], build, "db") == 0
    assert gate.report([good, bad], build, "db") == 1


@pytest.mark.parametrize(
    ("compiler", "answer", "without", "with_it"),
    [
        ("Clang 21.1.8", "1", 1, 0),
        ("AppleClang 17.0.0", "1", 1, 0),
        ("Clang 23.1.7", "1", 1, 0),
        ("Clang 14.0.0", "", 0, 1),  # it has no such switch, and no pass
        ("Clang 23.1.7", "", 1, 1),  # the pass is on: no excuse
        ("Clang 14.0.0", None, 1, 1),  # never asked: the include is lost
        ("Clang 23.1.7", None, 1, 1),
        ("GNU 15.2.0", None, 0, 1),
    ],
)
def test_the_switch_is_what_the_configure_found(
    gate: ModuleType,
    tmp_path: Path,
    compiler: str,
    answer: str | None,
    without: int,
    with_it: int,
) -> None:
    build = configured(tmp_path, compiler, answer)
    flags = "-Wno-unused-function -c conn.c"
    assert gate.report([entry(f"cc {flags}")], build, "db") == without
    both = [entry(f"cc {SWITCH} {flags}")]
    assert gate.report(both, build, "db") == with_it


def test_a_tree_that_names_no_compiler_fails(
    gate: ModuleType, tmp_path: Path
) -> None:
    command = entry(f"cc {SWITCH} -Wno-unused-function -c conn.c")
    assert gate.report([command], tmp_path, "db") == 1


def test_dopplers_own_database_is_held_to_the_switch(
    gate: ModuleType, tmp_path: Path, monkeypatch: pytest.MonkeyPatch
) -> None:
    vendor = tmp_path / "libnats-vendor" / "compile_commands.json"
    configured(vendor.parent)
    configured(tmp_path)
    good = f"clang {SWITCH} -Wno-unused-function -c conn.c"
    vendor.write_text(json.dumps([entry(good)]))
    monkeypatch.setattr(sys, "argv", ["gate", "--db", str(vendor)])
    assert gate.main() == 1  # no database of its own: nothing was checked
    own = tmp_path / "compile_commands.json"
    for command, exit_code in (
        ("clang -c x.c", 1),
        (f"clang {SWITCH} -c x.c", 0),
    ):
        own.write_text(json.dumps([entry(command, "/r/native/src/x.c")]))
        assert gate.main() == exit_code


ARGS = """set(_NATS_CONFIGURE_ARGS
    -G "${CMAKE_GENERATOR}"
    -DCMAKE_C_COMPILER=${CMAKE_C_COMPILER}
    -DNATS_BUILD_WITH_TLS=OFF
    %s
    -DCMAKE_EXPORT_COMPILE_COMMANDS=ON)
"""


def test_cross_options_take_the_include_from_cmakelists(
    gate: ModuleType,
) -> None:
    text = ARGS % "-DCMAKE_PROJECT_INCLUDE=${CMAKE_SOURCE_DIR}/cmake/q.cmake"
    opts = gate.cross_options(text, REPO)
    assert f"-DCMAKE_PROJECT_INCLUDE={REPO.as_posix()}/cmake/q.cmake" in opts
    assert "-DNATS_BUILD_WITH_TLS=OFF" in opts
    assert "-DCMAKE_EXPORT_COMPILE_COMMANDS=ON" in opts


def test_cross_options_refuse_without_an_include(gate: ModuleType) -> None:
    with pytest.raises(gate.RefusedError, match="CMAKE_SOURCE_DIR"):
        gate.cross_options(ARGS % "", REPO)


def test_the_real_cmakelists_passes_the_include(gate: ModuleType) -> None:
    text = (REPO / "CMakeLists.txt").read_text(encoding="utf-8")
    opts = gate.cross_options(text, REPO)
    inc = [o for o in opts if o.startswith("-DCMAKE_PROJECT_INCLUDE=")]
    assert inc == [
        f"-DCMAKE_PROJECT_INCLUDE={REPO.as_posix()}"
        "/cmake/nats-vendor-quiet.cmake"
    ]
    assert (REPO / "cmake" / "nats-vendor-quiet.cmake").is_file()
