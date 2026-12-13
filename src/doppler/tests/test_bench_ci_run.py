"""Tests for the bench run inside the pinned image (#3709).

Each fault of the container run has a test, and each fix was proven by
reverting it and watching the test go red (the revert list is in the PR
body):

- the run root and the raw and fragment directories follow
  ``DOPPLER_BENCH_RUN_DIR``;
- a worktree builds, measures and reads its compiler in ONE directory,
  ``<wt>/build``, which is what ``just-makeit bench`` measures;
- an empty compiler is refused by one rule, shared with the publish;
- the host fetches, and the container does not fetch again only on ``1``;
- the exit code a watcher waits on is written last, and a failure before the
  container starts leaves a nonzero code;
- the host passes what the container cannot see, and the bench image is the
  26.10 one for both the run and the box check.
"""

import ast
import doctest
import importlib
import json
import os
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile
from types import SimpleNamespace

import pytest

from doppler.tests._platform import WINDOWS, posix_only
from doppler.tests._repo import nested_make_env, repo_root

REPO = repo_root()

# Every test here that runs the repo's make: its recipes are POSIX shell,
# and the make must not inherit an outer make's MAKEFLAGS (nested_make_env).
make_only = posix_only("runs the repo's make, whose recipes are POSIX shell")

# The .rc tests run real commands; these are the same on every platform.
OK = [sys.executable, "-c", "raise SystemExit(0)"]
BAD = [sys.executable, "-c", "raise SystemExit(1)"]
SCRIPTS = REPO / "scripts"


def _load(name):
    """Import ``scripts/<name>.py``; the scripts import each other by name."""
    if str(SCRIPTS) not in sys.path:
        sys.path.insert(0, str(SCRIPTS))
    return importlib.import_module(name)


class _StopError(Exception):
    """Raised by a fake to end a call once the thing under test has run."""


def _dry(*args):
    """``make -n`` of the given goal, from the repo root, as text."""
    return subprocess.run(
        ["make", "-n", *args],
        cwd=REPO,
        env=nested_make_env("BUILD_DIR", "DOPPLER_BENCH_RUN_DIR"),
        capture_output=True,
        text=True,
        check=False,
    ).stdout


def _ci_image_pins():
    """``{name: image}`` for the pins in ``.github/ci-images.env``."""
    out = {}
    text = (REPO / ".github/ci-images.env").read_text(encoding="utf-8")
    for line in text.splitlines():
        if "=" in line and not line.lstrip().startswith("#"):
            key, _, value = line.partition("=")
            out[key.strip()] = value.strip()
    return out


def test_run_root_is_the_env_value_or_the_default(tmp_path):
    """The one place the run files go, whatever make was told."""
    report = _load("bench_report")
    assert report.run_root(str(tmp_path), "") == os.path.join(
        str(tmp_path), "build", "bench-runs"
    )
    assert report.run_root(str(tmp_path), "build-ci/bench-runs") == (
        os.path.join(str(tmp_path), "build-ci", "bench-runs")
    )


def test_the_interleaver_writes_its_timing_where_the_env_says(monkeypatch):
    """``timing_path`` follows DOPPLER_BENCH_RUN_DIR."""
    monkeypatch.setenv("DOPPLER_BENCH_RUN_DIR", "build-ci/bench-runs")
    bi = _load("bench_interleaved")
    assert os.path.join("build-ci", "bench-runs") in bi.timing_path("x")


def test_raw_dir_and_the_fragment_follow_the_run_root(monkeypatch):
    """The raw copies and the fragment both live under the run root."""
    monkeypatch.setenv("DOPPLER_BENCH_RUN_DIR", "build-ci/bench-runs")
    bi = _load("bench_interleaved")
    runs = os.path.join(str(bi.REPO), "build-ci", "bench-runs")
    assert bi.raw_dir("v1.2.3", "box-b").startswith(runs)
    assert bi.fragment_dir("v1.2.3", "box-b") == os.path.join(
        runs, "v1.2.3", "box-b"
    )


def test_main_reaches_its_fragment_only_through_fragment_dir():
    """Both fragment sites in ``main`` name the directory through the helper.

    The helper is tested; the two call sites in ``main`` are not run by any
    test, so a literal path in either would pass. This reads ``main``'s
    syntax: two ``fragment_dir`` calls, no ``run_root`` call, and no literal
    ``bench-runs`` path.
    """
    tree = ast.parse(
        (SCRIPTS / "bench_interleaved.py").read_text(encoding="utf-8")
    )
    main = next(
        n
        for n in tree.body
        if isinstance(n, ast.FunctionDef) and n.name == "main"
    )
    names = [
        getattr(n.func, "id", "")
        for n in ast.walk(main)
        if isinstance(n, ast.Call)
    ]
    assert names.count("fragment_dir") == 2, names
    assert "run_root" not in names
    literals = [
        n.value
        for n in ast.walk(main)
        if isinstance(n, ast.Constant) and isinstance(n.value, str)
    ]
    assert "bench-runs" not in literals, literals


def test_build_info_reads_the_make_build_dir(tmp_path, monkeypatch):
    """The compiler comes from ``<BUILD_DIR>/compile_commands.json``.

    The fake compiler is this interpreter, whose ``--version`` names it, so
    the record is a real compiler name.
    """
    report = _load("bench_report")
    db_dir = tmp_path / "build-ci"
    db_dir.mkdir()
    (db_dir / "compile_commands.json").write_text(
        json.dumps(
            [
                {
                    "file": "/w/src/x/x_core.c",
                    "command": f"{sys.executable} -c pass -O2",
                }
            ]
        ),
        encoding="utf-8",
    )
    monkeypatch.setenv("BUILD_DIR", "build-ci")
    compiler, flags = report.build_info(str(tmp_path))
    assert compiler.startswith("Python "), compiler
    assert "-O2" in flags


def test_a_build_dir_with_no_database_records_no_compiler(
    tmp_path, monkeypatch
):
    """A missing database is ``("", "")``, which the caller then refuses."""
    report = _load("bench_report")
    monkeypatch.delenv("BUILD_DIR", raising=False)
    assert report.build_info(str(tmp_path)) == ("", "")


def test_an_empty_compiler_is_refused_by_one_rule():
    """A build with no compiler is refused, and both callers share the rule."""
    report = _load("bench_report")
    bi = _load("bench_interleaved")
    assert report.compiler_refusal({"portable": ("cc 1.0", "-O2")}) is None
    refusal = report.compiler_refusal(
        {"portable": ("cc 1.0", "-O2"), "native": ("", "")}
    )
    assert refusal is not None and "native" in refusal
    assert "not recorded" in refusal
    assert bi.compiler_refusal is report.compiler_refusal


def test_a_worktree_builds_and_measures_in_one_directory(
    tmp_path, monkeypatch
):
    """The worktree's build dir, the one jm measures, and the one whose
    compiler is recorded are the same directory.

    The native C rows are measured from ``<wt>/build``: ``just-makeit bench``
    hard-codes it. A pyext build or a compile database in any other directory
    (the checkout's ``build-ci`` in ``make ci-run``) would make the native
    column a portable build with native flags. This test fails if the three
    names differ: the environment that configures the build, the one that
    builds it, and the one the compiler is read from.
    """
    bi = _load("bench_interleaved")
    report = _load("bench_report")
    monkeypatch.setenv("BUILD_DIR", "build-ci")
    assert bi.WORKTREE_BUILD_DIR == "build"
    assert bi.worktree_env(str(tmp_path))["BUILD_DIR"] == (
        bi.WORKTREE_BUILD_DIR
    )
    # A checkout build beside the worktree's must not be the one read.
    ci = tmp_path / "build-ci"
    ci.mkdir()
    (ci / "compile_commands.json").write_text(
        json.dumps(
            [
                {
                    "file": "/w/x_core.c",
                    "command": f"{sys.executable} -c pass -O0",
                }
            ]
        ),
        encoding="utf-8",
    )
    wt_build = tmp_path / "build"
    wt_build.mkdir()
    (wt_build / "compile_commands.json").write_text(
        json.dumps(
            [
                {
                    "file": "/w/x_core.c",
                    "command": f"{sys.executable} -c pass -O2 -march=native",
                }
            ]
        ),
        encoding="utf-8",
    )
    compiler, flags = bi.worktree_build_info(str(tmp_path))
    assert "-march=native" in flags and "-O0" not in flags, flags
    assert compiler.startswith("Python "), compiler
    assert bi.build_info is report.build_info


def test_the_cmake_cache_is_read_from_the_worktrees_build_dir(tmp_path):
    """``cmake_cache_value`` reads ``<wt>/build/CMakeCache.txt`` only."""
    bi = _load("bench_interleaved")
    (tmp_path / "build").mkdir()
    (tmp_path / "build" / "CMakeCache.txt").write_text(
        "DOPPLER_NATIVE:BOOL=ON\n", encoding="utf-8"
    )
    (tmp_path / "build-ci").mkdir()
    (tmp_path / "build-ci" / "CMakeCache.txt").write_text(
        "DOPPLER_NATIVE:BOOL=OFF\n", encoding="utf-8"
    )
    worktree_build = os.path.join(str(tmp_path), bi.WORKTREE_BUILD_DIR)
    assert bi.cmake_cache_value(worktree_build, "DOPPLER_NATIVE") == "ON"


class _StopFetchError(_StopError):
    """Raised by the fake git once the fetch decision has been made."""


@pytest.mark.parametrize(
    ("fetched", "expect_fetch"),
    [("1", False), ("0", True), ("", True), (None, True)],
)
def test_a_container_run_fetches_only_on_a_marked_host_fetch(
    monkeypatch, tmp_path, fetched, expect_fetch
):
    """The container skips its own fetch only when the host marked it done.

    The mark is exactly ``1``: a ``0`` or an empty value is not a host
    fetch, and the container's fetch then runs (it has no credentials, but a
    stale ``base`` is worse). ``make ci-bench-*`` sets ``1``.
    """
    bi = _load("bench_interleaved")
    calls = []

    def fake_run(argv, cwd, **kw):
        calls.append(argv)
        if argv[:2] == ["git", "remote"]:
            return SimpleNamespace(returncode=0, stdout="origin\n", stderr="")
        if argv[:2] == ["git", "fetch"]:
            return SimpleNamespace(returncode=0, stdout="", stderr="")
        raise _StopFetchError

    monkeypatch.setattr(bi, "_run", fake_run)
    if fetched is None:
        monkeypatch.delenv("DOPPLER_FETCHED_ON_HOST", raising=False)
    else:
        monkeypatch.setenv("DOPPLER_FETCHED_ON_HOST", fetched)
    with pytest.raises(_StopFetchError):
        bi.clear_published_copies("origin/main", root=str(tmp_path))
    fetched_now = any(a[:2] == ["git", "fetch"] for a in calls)
    assert fetched_now is expect_fetch


def test_each_worktree_gets_its_own_venv(monkeypatch):
    """A worktree's build and measurement use ``<wt>/.venv``."""
    bi = _load("bench_interleaved")
    monkeypatch.setenv("UV_PROJECT_ENVIRONMENT", "/w/build-ci/.venv")
    env = bi.worktree_env("/tmp/wt-a")
    assert env["UV_PROJECT_ENVIRONMENT"] == os.path.join("/tmp/wt-a", ".venv")
    assert (
        bi.worktree_env("/tmp/wt-b")["UV_PROJECT_ENVIRONMENT"]
        != (env["UV_PROJECT_ENVIRONMENT"])
    )


def _write_cache(cwd, cached):
    """Leave ``DOPPLER_NATIVE:BOOL=<cached>`` in the build's CMake cache.

    What a pyext build writes into ``<wt>/build``; ``None`` writes nothing.
    """
    if cached is None:
        return
    build = os.path.join(cwd, "build")
    os.makedirs(build, exist_ok=True)
    with open(
        os.path.join(build, "CMakeCache.txt"), "w", encoding="utf-8"
    ) as fh:
        fh.write(f"DOPPLER_NATIVE:BOOL={cached}\n")


@pytest.mark.parametrize("own_session", [False, True])
def test_setup_worktree_builds_in_the_worktrees_venv_and_build_dir(
    monkeypatch, tmp_path, capsys, own_session
):
    """``setup_worktree`` hands the worktree's env and build dir to pyext.

    Both paths are checked: the plain one and the own-session one bench-ab
    uses. The venv and the build directory are pinned, and the build dir is
    on the command line (the env does not win under MAKEFLAGS).
    """
    bi = _load("bench_interleaved")
    monkeypatch.setenv("UV_PROJECT_ENVIRONMENT", "/w/build-ci/.venv")
    monkeypatch.setenv("BUILD_DIR", "build-ci")
    wt = str(tmp_path / "wt")
    seen = {}

    def fake_run(cmd, cwd, **kw):
        if cmd[:2] == ["make", "pyext"]:
            seen["cmd"], seen["env"] = cmd, kw.get("env")
            _write_cache(cwd, "OFF")
        return SimpleNamespace(returncode=0, stdout="", stderr="")

    def fake_own(cmd, cwd, env=None):
        seen["cmd"], seen["env"] = cmd, env
        _write_cache(cwd, "OFF")
        return SimpleNamespace(returncode=0, stdout="", stderr="")

    monkeypatch.setattr(bi, "_run", fake_run)
    monkeypatch.setattr(bi, "_run_own_session", fake_own)
    bi.setup_worktree("portable", "HEAD", wt=wt, own_session=own_session)
    assert seen["env"]["UV_PROJECT_ENVIRONMENT"] == os.path.join(wt, ".venv")
    assert seen["env"]["BUILD_DIR"] == bi.WORKTREE_BUILD_DIR
    assert f"BUILD_DIR={bi.WORKTREE_BUILD_DIR}" in seen["cmd"], seen["cmd"]
    out = capsys.readouterr().out
    assert "build/CMakeCache.txt: DOPPLER_NATIVE=OFF (want OFF)" in out, out


@pytest.mark.parametrize(
    ("build", "cached", "refused"),
    [
        ("native", "ON", False),
        ("native", "OFF", True),
        ("native", None, True),
        ("portable", "OFF", False),
        ("portable", "ON", True),
    ],
)
def test_a_build_that_is_not_the_flavour_it_claims_is_refused(
    monkeypatch, tmp_path, build, cached, refused
):
    """A native build whose cache is not ON stops the run before pass 1.

    The cache is the tree the benchmarks run from. A ``None`` means the
    cache has no DOPPLER_NATIVE at all, which is a refusal too (#3709).
    """
    bi = _load("bench_interleaved")

    def fake_run(cmd, cwd, **kw):
        if cmd[:2] == ["make", "pyext"]:
            _write_cache(cwd, cached)
        return SimpleNamespace(returncode=0, stdout="", stderr="")

    monkeypatch.setattr(bi, "_run", fake_run)
    wt = str(tmp_path / "wt")
    if refused:
        with pytest.raises(SystemExit, match="not the flavour it claims"):
            bi.setup_worktree(build, "HEAD", wt=wt)
    else:
        assert bi.setup_worktree(build, "HEAD", wt=wt) == wt


@make_only
def test_the_pyext_command_builds_the_worktrees_build_dir_under_ci_run(
    monkeypatch, tmp_path
):
    """A real make resolves the build dir ``setup_worktree`` names.

    ``make ci-run`` leaves BUILD_DIR=build-ci in MAKEFLAGS, and that outranks
    an environment BUILD_DIR: the probe that found this (#3709). This runs
    the argv the code builds, under that MAKEFLAGS, through ``make -n``, and
    reads which directory the child make resolves. A dict assertion cannot
    see the override; the make can.
    """
    bi = _load("bench_interleaved")
    seen = {}

    def fake_run(cmd, cwd, **kw):
        if cmd[:2] == ["make", "pyext"]:
            seen["cmd"] = cmd
            _write_cache(cwd, "OFF")
        return SimpleNamespace(returncode=0, stdout="", stderr="")

    monkeypatch.setattr(bi, "_run", fake_run)
    bi.setup_worktree("portable", "HEAD", wt=str(tmp_path / "wt"))
    out = subprocess.run(
        ["make", "-n", *seen["cmd"][1:]],
        cwd=REPO,
        env={
            **nested_make_env("BUILD_DIR"),
            "MAKEFLAGS": "BUILD_DIR=build-ci",
        },
        capture_output=True,
        text=True,
        check=False,
    ).stdout
    assert "-B build" in out, out
    assert "-B build-ci" not in out, out


@make_only
def test_the_timed_bench_recipe_gets_the_worktrees_build_dir_under_ci_run(
    monkeypatch, tmp_path
):
    """The ``make bench`` that is timed resolves ``BUILD_DIR=build``.

    Under the ci-run MAKEFLAGS, the make that is timed must see the worktree's
    directory, because its recipe's Python children read BUILD_DIR to record
    the compiler (#3709). The argv is the one the code builds.
    """
    bi = _load("bench_interleaved")
    seen = {}

    class _Popen:
        def __init__(self, argv, **kw):
            seen["argv"] = argv
            raise _StopError

    monkeypatch.setattr(bi.subprocess, "Popen", _Popen)
    with pytest.raises(_StopError):
        bi._timed_make_bench(
            ["make", "bench", "GROUP=box-c", "ROW="], str(tmp_path), None
        )
    # The fake Popen is global (bi.subprocess is the stdlib): restore it
    # before the real make runs.
    monkeypatch.undo()
    # `make bench` depends on a host gate (bench-interpreter) that a dry run
    # does not execute, so a recipe probe cannot run here. $(info) is
    # evaluated at parse time under -n, which is where the command-line
    # BUILD_DIR and the MAKEFLAGS one are resolved.
    out = subprocess.run(
        [*seen["argv"], "-n", "--eval=$(info BUILD_DIR=$(BUILD_DIR))"],
        cwd=REPO,
        env={
            **nested_make_env("BUILD_DIR"),
            "MAKEFLAGS": "BUILD_DIR=build-ci",
        },
        capture_output=True,
        text=True,
        check=False,
    ).stdout
    assert "BUILD_DIR=build\n" in out, out
    assert "BUILD_DIR=build-ci" not in out, out


def test_timed_make_bench_runs_in_the_worktrees_venv_and_build_dir(
    monkeypatch, tmp_path
):
    """The timed ``make bench`` is started with the worktree's env."""
    bi = _load("bench_interleaved")
    monkeypatch.setenv("UV_PROJECT_ENVIRONMENT", "/w/build-ci/.venv")
    monkeypatch.setenv("BUILD_DIR", "build-ci")
    seen = {}

    class _Popen:
        def __init__(self, argv, **kw):
            seen.update(kw)
            raise _StopError

    monkeypatch.setattr(bi.subprocess, "Popen", _Popen)
    wt = str(tmp_path)
    with pytest.raises(_StopError):
        bi._timed_make_bench(["make", "bench"], wt, None)
    assert seen["env"]["UV_PROJECT_ENVIRONMENT"] == os.path.join(wt, ".venv")
    assert seen["env"]["BUILD_DIR"] == bi.WORKTREE_BUILD_DIR


def test_the_rc_is_removed_first_and_written_last(tmp_path, monkeypatch):
    """A stale ``0`` is gone before the fetch runs, and the code lands last.

    Without the removal, a run whose host fetch or image pull failed left
    the previous run's ``0`` for a watcher to read.
    """
    ci = _load("ci_bench_run")
    rc = tmp_path / "9.9.9.rc"
    rc.write_text("0\n", encoding="utf-8")
    seen = {}

    def stub_call(argv):
        if argv[0] == "fetch-stub":
            seen["rc_during_fetch"] = rc.exists()
            return 1
        seen["command_ran"] = True
        return 0

    monkeypatch.setattr(ci, "_call", stub_call)
    assert ci.run_command(str(rc), ["command"], fetch=["fetch-stub"]) == 1
    assert seen == {"rc_during_fetch": False}, seen
    assert rc.read_text(encoding="utf-8") == "1\n"


@pytest.mark.parametrize(
    ("label", "fetch", "command", "nonzero"),
    [
        ("fetch fails", ["no-such-program-3709"], OK, True),
        ("container fails", OK, BAD, True),
        ("both succeed", OK, OK, False),
    ],
)
def test_the_outer_rc_is_nonzero_for_each_failure_before_the_container(
    tmp_path, monkeypatch, label, fetch, command, nonzero
):
    """A watcher reads the code: a failed fetch or container is nonzero.

    The host runs the fetch and the container; either one's failure is the
    run's failure, and the code the watcher reads says so.
    ``no-such-program-3709`` does not exist: a fetch that cannot run.
    """
    ci = _load("ci_bench_run")
    monkeypatch.setattr(ci, "CCACHE_DIR", str(tmp_path / "ccache"))
    rc = tmp_path / "9.9.9.rc"
    rc.write_text("0\n", encoding="utf-8")
    code = ci.run_command(str(rc), command, fetch=fetch)
    written = rc.read_text(encoding="utf-8").strip()
    assert written == str(code), label
    assert (code != 0) is nonzero, label


def test_the_wrapper_usage_is_status_two():
    """Without ``RC -- COMMAND`` the script refuses before anything runs."""
    ci = _load("ci_bench_run")
    assert ci.main(["only-one-arg"]) == 2


def test_ci_bench_run_doctests():
    """The examples in ``scripts/ci_bench_run.py`` run as written."""
    ci = _load("ci_bench_run")
    assert doctest.testmod(ci).failed == 0


@make_only
def test_the_container_run_gets_the_host_values():
    """The flags that carry what only the host can see reach the container.

    - the ccache directory is mounted, so the cache survives the ``--rm``
      container;
    - the host's fetch is recorded as done (``1``);
    - the host's platform profile is read on the host, with ``absent`` when
      the host has no file;
    - the uv the bootstrap installs in the build tree is named as
      BENCH_UV_BIN, the exact path ``ci-run-bootstrap.sh`` writes to.

    ``make -n`` prints the shell expression, not its value; the value is
    checked on a box by ``make ci-bench-preflight``.
    """
    out = _dry("ci-bench-interleaved", "VERSION=9.9.9")
    assert "scripts/ci_bench_run.py" in out
    assert "doppler-bench-ccache:/ccache" in out
    assert "CCACHE_DIR=/ccache" in out
    assert "DOPPLER_FETCHED_ON_HOST=1" in out
    assert (
        "BENCH_PLATFORM_PROFILE=$(cat /sys/firmware/acpi/platform_profile "
        "2>/dev/null || echo absent)"
    ) in out
    assert "BENCH_UV_BIN=/w/build-ci/uv-bin" in out


@make_only
def test_ci_bench_forwards_the_inner_knobs():
    """BENCH_PYTHON_CHANGE and BENCH_COMMIT_BASE reach the container's make.

    They were dropped silently before: a host that set them measured with
    the defaults, and nothing said so.
    """
    out = _dry(
        "ci-bench-interleaved",
        "VERSION=9.9.9",
        "BENCH_PYTHON_CHANGE=1",
        "BENCH_COMMIT_BASE=origin/x",
    )
    assert "BENCH_PYTHON_CHANGE=1" in out
    assert "BENCH_COMMIT_BASE=origin/x" in out
    pre = _dry("ci-bench-preflight", "BENCH_COMMIT_BASE=origin/x")
    assert "BENCH_COMMIT_BASE=origin/x" in pre


@make_only
def test_the_run_root_reaches_the_interleaver_in_the_recipe():
    """``DOPPLER_BENCH_RUN_DIR`` is the build dir's run root, in the recipe."""
    out = _dry("bench-interleaved", "VERSION=9.9.9", "BUILD_DIR=build-ci")
    assert "DOPPLER_BENCH_RUN_DIR=build-ci/bench-runs" in out


@make_only
def test_the_outer_and_inner_rc_are_one_path():
    """The code a watcher reads is written at the path the container writes.

    The container's inner recipe writes ``$(BENCH_RUN_DIR)/$(VERSION).rc``
    with BUILD_DIR=build-ci, the checkout the host sees under the same name.
    The outer target's rc must name that path, or the two disagree.
    """
    outer = _dry("ci-bench-interleaved", "VERSION=9.9.9")
    inner = _dry("bench-interleaved", "VERSION=9.9.9", "BUILD_DIR=build-ci")
    assert "build-ci/bench-runs/9.9.9.rc" in outer
    assert "build-ci/bench-runs/9.9.9.rc" in inner


@make_only
def test_the_assembler_reads_the_run_root_it_is_given():
    """``make bench-assemble`` names the run root the assembler reads.

    The line is ``DOPPLER_BENCH_RUN_DIR=$(BENCH_RUN_DIR)``. Dropping it reads
    the default run root, which on a box holds a stale host fragment.
    """
    out = _dry("bench-assemble", "VERSION=9.9.9", "BUILD_DIR=build-ci")
    assert "DOPPLER_BENCH_RUN_DIR=build-ci/bench-runs" in out


@make_only
def test_bench_ab_writes_its_run_record_under_the_run_root():
    """``make bench-ab`` names the run root its timing record goes under."""
    out = _dry("bench-ab", "A=HEAD~1", "B=HEAD")
    assert "DOPPLER_BENCH_RUN_DIR=build/bench-runs" in out


@make_only
def test_ci_bench_refuses_without_a_version():
    """A ci-bench target with no VERSION stops with status 2 and no run."""
    res = subprocess.run(
        ["make", "-s", "ci-bench-interleaved"],
        cwd=REPO,
        env=nested_make_env("VERSION"),
        capture_output=True,
        text=True,
        check=False,
    )
    assert res.returncode == 2
    assert "usage: make ci-bench-interleaved VERSION" in res.stdout


@make_only
def test_ci_bench_and_bench_ready_name_the_bench_image():
    """Both the box check and the container run use the 26.10 bench image.

    The 24.04 image is ordinary ci-run's default; a bench run in it proves
    one image and measures in another, and records the wrong compiler.
    """
    pins = _ci_image_pins()
    bench, default = pins["CI_IMAGE_2610"], pins["CI_IMAGE_2404"]
    assert bench != default
    ci_bench = _dry("ci-bench-interleaved", "VERSION=9.9.9")
    assert bench in ci_bench and default not in ci_bench
    ready = _dry("bench-ready")
    assert bench in ready and default not in ready


def test_the_release_page_names_both_outcome_files():
    """The page a watcher follows names the file each route writes (#3709).

    A host run writes ``build/bench-runs/X.Y.Z.rc``; a container run writes
    ``build-ci/bench-runs/X.Y.Z.rc``. A watcher told only the first waits out
    the whole cap for a container run.
    """
    text = (REPO / "docs/dev/release.md").read_text(encoding="utf-8")
    assert "build/bench-runs/X.Y.Z.rc" in text
    assert "build-ci/bench-runs/X.Y.Z.rc" in text


def test_the_partial_level_run_asks_the_run_root():
    """``bench_levels`` names no run root of its own (#3709).

    Its partial output must follow DOPPLER_BENCH_RUN_DIR like every other
    run file, or a container's partial run lands where no watcher looks.
    """
    tree = ast.parse((SCRIPTS / "bench_levels.py").read_text(encoding="utf-8"))
    literals = [
        n.value
        for n in ast.walk(tree)
        if isinstance(n, ast.Constant) and isinstance(n.value, str)
    ]
    names = {n.id for n in ast.walk(tree) if isinstance(n, ast.Name)}
    assert "bench-runs" not in literals, literals
    assert "run_root" in names


@make_only
def test_bench_levels_names_the_run_root():
    """``make bench-levels`` hands the run root to bench_levels (#3709).

    Without the prefix, a container's partial level run writes under
    ``build/bench-runs``, where no watcher looks, and the page would say the
    run root moved when nothing moved.
    """
    out = _dry("bench-levels", "VARIANT=portable", "BUILD_DIR=build-ci")
    assert "DOPPLER_BENCH_RUN_DIR=build-ci/bench-runs" in out, out


def test_a_container_run_records_the_host_platform_profile(
    monkeypatch, tmp_path
):
    """The record and the gate read the host's profile, the same way.

    In a container the profile file is hidden, so the host's value arrives as
    BENCH_PLATFORM_PROFILE. The fragment's metadata must record that value,
    not None, and the gate must judge it (#3709).
    """
    report = _load("bench_report")
    monkeypatch.setattr(report, "PROFILE_PATH", str(tmp_path / "no-file"))
    monkeypatch.setenv("BENCH_PLATFORM_PROFILE", "powersave")
    meta = report.collect_meta(
        {}, "cc 1.0", "-O2", "abc1234", "2026-01-01T00:00:00+00:00"
    )
    assert meta["platform_profile"] == "powersave", meta
    (tmp_path / "loadavg").write_text("0.10 0 0 1/1 1\n", encoding="utf-8")
    problems = report.machine_not_ready(
        cpu_sysfs=str(tmp_path / "cpu"),
        profile_path=str(tmp_path / "no-file"),
        loadavg_path=str(tmp_path / "loadavg"),
    )
    assert any("powersave" in p for p in problems), problems


def test_the_compiler_refusal_names_the_directory_it_read(monkeypatch):
    """The refusal names the directory that was read, not the make run's.

    The interleaver reads ``<worktree>/build``; inside ``make ci-run`` the
    make run's BUILD_DIR is ``build-ci``, and naming that sends a reader to a
    directory that was never looked at (#3709).
    """
    report = _load("bench_report")
    monkeypatch.setenv("BUILD_DIR", "build-ci")
    msg = report.compiler_refusal({"native": ("", "")}, build_dir="build")
    assert "under build/" in msg and "build-ci" not in msg, msg
    assert "under build-ci/" in report.compiler_refusal({"native": ("", "")})


def test_the_interleaver_names_its_worktree_build_in_the_refusal():
    """Its one refusal call passes the worktree's build directory."""
    tree = ast.parse(
        (SCRIPTS / "bench_interleaved.py").read_text(encoding="utf-8")
    )
    calls = [
        n
        for n in ast.walk(tree)
        if isinstance(n, ast.Call)
        and getattr(n.func, "id", "") == "compiler_refusal"
    ]
    assert calls, "bench_interleaved no longer calls compiler_refusal"
    for call in calls:
        values = {
            k.arg: k.value for k in call.keywords if k.arg == "build_dir"
        }
        assert set(values) == {"build_dir"}, ast.dump(call)
        value = values["build_dir"]
        assert isinstance(value, ast.Name), ast.dump(call)
        assert value.id == "WORKTREE_BUILD_DIR", ast.dump(call)


def test_the_flavour_readers_are_one_function():
    """One CMake cache reader, used by the interleaver and bench_levels."""
    report = _load("bench_report")
    bi = _load("bench_interleaved")
    lv = _load("bench_levels")
    assert bi.cmake_cache_value is report.cmake_cache_value
    assert lv.cmake_cache_value is report.cmake_cache_value


def test_build_variant_reads_the_flavour_the_cache_records(tmp_path):
    lv = _load("bench_levels")
    (tmp_path / "CMakeCache.txt").write_text(
        "DOPPLER_NATIVE:BOOL=ON\n", encoding="utf-8"
    )
    assert lv.build_variant(str(tmp_path)) == "native"
    assert lv.build_variant(str(tmp_path / "absent")) is None


def test_a_refused_run_removes_every_worktree_it_built(monkeypatch, tmp_path):
    """The portable worktree goes when the native build refuses the run."""
    bi = _load("bench_interleaved")
    portable = str(tmp_path / "portable")
    removed = []

    def fake_setup(build, commit, wt=None, **kw):
        if build == "portable":
            return portable
        raise SystemExit("native refused")

    def fake_run(cmd, cwd, **kw):
        if cmd[:3] == ["git", "worktree", "remove"]:
            removed.append(cmd[-1])
        return SimpleNamespace(returncode=0, stdout="", stderr="")

    monkeypatch.setattr(bi, "setup_worktree", fake_setup)
    monkeypatch.setattr(bi, "_run", fake_run)
    with pytest.raises(SystemExit, match="native refused"):
        bi.build_worktrees("HEAD")
    assert removed == [portable], removed


def test_a_failed_pyext_build_removes_its_own_worktree(monkeypatch, tmp_path):
    """A failed ``make pyext`` takes its own worktree with it."""
    bi = _load("bench_interleaved")
    wt = str(tmp_path / "wt")
    removed = []

    def fake_run(cmd, cwd, **kw):
        if cmd[:3] == ["git", "worktree", "remove"]:
            removed.append(cmd[-1])
        code = 1 if cmd[:2] == ["make", "pyext"] else 0
        return SimpleNamespace(returncode=code, stdout="", stderr="")

    monkeypatch.setattr(bi, "_run", fake_run)
    with pytest.raises(SystemExit, match="make pyext"):
        bi.setup_worktree("portable", "HEAD", wt=wt)
    assert removed[-1] == wt, removed


def test_doctests_leave_the_environment_as_they_found(monkeypatch):
    """The interleaver's doctests put back every variable they touch.

    The variable is set first: a doctest that pops an unset variable touches
    nothing, so the restore is only tested when there is something to put back.
    """
    monkeypatch.setenv("DOPPLER_BENCH_RUN_DIR", "build-ci/bench-runs")
    bi = _load("bench_interleaved")
    before = dict(os.environ)
    doctest.testmod(bi, verbose=False)
    assert dict(os.environ) == before


def test_a_readable_profile_file_wins_over_the_environment(
    monkeypatch, tmp_path
):
    """The file decides when it is readable; the environment is the fallback.

    A host that can read its own profile must not be overridden by a value
    sent in through BENCH_PLATFORM_PROFILE: the file says powersave, the
    environment says performance, and the value and the refusal both come
    from the file (#3709). Swapping the order to environment-first makes this
    red.
    """
    report = _load("bench_report")
    prof = tmp_path / "platform_profile"
    prof.write_text("powersave\n", encoding="utf-8")
    (tmp_path / "loadavg").write_text("0.10 0 0 1/1 1\n", encoding="utf-8")
    monkeypatch.setattr(report, "PROFILE_PATH", str(prof))
    monkeypatch.setenv("BENCH_PLATFORM_PROFILE", "performance")
    assert report.platform_profile() == "powersave"
    problems = report.machine_not_ready(
        cpu_sysfs=str(tmp_path / "cpu"),
        profile_path=str(prof),
        loadavg_path=str(tmp_path / "loadavg"),
    )
    assert any("platform profile is powersave" in p for p in problems), (
        problems
    )


def test_a_successful_build_keeps_every_worktree(monkeypatch, tmp_path):
    """Removal happens on an exception only: a good run keeps its trees.

    Moving the removal into a ``finally`` would delete the worktrees the
    measurement needs, and this test is the one that sees it (#3709).
    """
    bi = _load("bench_interleaved")
    paths = {b: str(tmp_path / b) for b in bi.BUILD_ARGS}
    removed = []
    monkeypatch.setattr(
        bi,
        "setup_worktree",
        lambda build, commit, wt=None, **kw: paths[build],
    )
    monkeypatch.setattr(
        bi,
        "_run",
        lambda cmd, cwd, **kw: (
            removed.append(cmd),
            SimpleNamespace(returncode=0, stdout="", stderr=""),
        )[1],
    )
    wts, _seconds = bi.build_worktrees("HEAD")
    assert wts == paths
    assert removed == [], removed


def test_main_builds_through_build_worktrees():
    """``main`` takes its worktrees from build_worktrees, not an inline loop.

    The inline loop had no cleanup on an exception; a revert to it would
    leave a refused run's finished tree on disk, and only this AST check
    fails in that case.
    """
    tree = ast.parse(
        (SCRIPTS / "bench_interleaved.py").read_text(encoding="utf-8")
    )
    main = next(
        n
        for n in tree.body
        if isinstance(n, ast.FunctionDef) and n.name == "main"
    )
    called = {
        n.func.id
        for n in ast.walk(main)
        if isinstance(n, ast.Call) and isinstance(n.func, ast.Name)
    }
    assert "build_worktrees" in called, sorted(called)


def test_a_run_removes_only_its_rc_and_tmp(tmp_path, monkeypatch):
    """The host's run owner deletes nothing but the stale ``.rc`` and ``.tmp``.

    A venv beside ``bench-runs`` is left as it is: a derived delete path that a
    typed CI_BUILD_DIR or VERSION can point at the host's own ``.venv`` is the
    thing this keeps out (#3709). The bench venv lives in the container's /tmp
    instead (``make -n`` pins it, below).
    """
    ci = _load("ci_bench_run")
    build = tmp_path / "build-ci"
    venv_bin = build / ".venv" / "bin"
    venv_bin.mkdir(parents=True)
    (venv_bin / "python").write_text("#!/bin/sh\n", encoding="utf-8")
    rc = build / "bench-runs" / "9.9.9.rc"
    rc.parent.mkdir(parents=True)
    rc.write_text("0\n", encoding="utf-8")
    monkeypatch.setattr(ci, "_call", lambda argv: 0)
    assert ci.run_command(str(rc), ["command"], fetch=["fetch-stub"]) == 0
    assert (venv_bin / "python").exists()
    assert rc.read_text(encoding="utf-8") == "0\n"


@make_only
def test_the_container_bench_venv_is_outside_the_checkout_mount():
    """Every ci-bench run names a container-only venv for the uv project.

    The checkout's own ``/w/<build>/.venv`` is set by CONTAINER_CHECKOUT, and
    the bench's ``-e`` comes later on the docker line, so it wins. A venv in
    the bind mount would dangle for the next container: its interpreter is in
    container's /tmp (#3709).
    """
    out = _dry("ci-bench-interleaved", "VERSION=9.9.9")
    assert "UV_PROJECT_ENVIRONMENT=/tmp/doppler-bench-venv" in out, out


def _bench_extra(tmp_path):
    """The Makefile's CI_BENCH_EXTRA, as the wrapper hands it to ``ci-run``.

    A probe makefile prints the variable after the Makefile is read, so the
    value is the real one, not a copy of it. Each ``$`` is doubled again: the
    value goes back in as a command-line variable, which make expands the way
    the wrapper's own recipe expands it.
    """
    probe = tmp_path / "probe.mk"
    probe.write_text(
        "$(info BENCH_EXTRA=$(CI_BENCH_EXTRA))\n", encoding="utf-8"
    )
    r = subprocess.run(
        [
            "make",
            "-n",
            "-f",
            "Makefile",
            "-f",
            str(probe),
            "ci-bench-interleaved",
            "VERSION=9.9.9",
        ],
        cwd=REPO,
        env=nested_make_env("BUILD_DIR", "DOPPLER_BENCH_RUN_DIR"),
        capture_output=True,
        text=True,
        check=False,
    )
    line = next(
        x for x in r.stdout.splitlines() if x.startswith("BENCH_EXTRA=")
    )
    return line[len("BENCH_EXTRA=") :].replace("$", "$$")


def _ci_run_docker_line(tmp_path):
    """The docker command ``ci-run`` prints, with the bench's extra flags.

    ``make -n`` prints the recipe's text, so the line is read from the dry
    run: from ``docker run`` to the bootstrap call after the image name.
    """
    r = subprocess.run(
        [
            "make",
            "-n",
            "ci-run",
            "TARGET=lint",
            f"CI_RUN_EXTRA={_bench_extra(tmp_path)}",
        ],
        cwd=REPO,
        env=nested_make_env("BUILD_DIR", "DOPPLER_BENCH_RUN_DIR"),
        capture_output=True,
        text=True,
        check=False,
    )
    start = r.stdout.index("docker run")
    end = r.stdout.index("sh scripts/ci-run-bootstrap.sh", start)
    return r.stdout[start:end]


@make_only
def test_ci_run_puts_the_bench_extra_on_its_docker_line(tmp_path):
    """The bench's extra flags reach ``ci-run``'s docker line, in order.

    One check covers the host values the wrapper passes (the ccache mount,
    its CCACHE_DIR and DOPPLER_FETCHED_ON_HOST) and the bench venv. The
    wrapper's own line shows them only as text; the docker line is where they
    must arrive. The checkout's UV_PROJECT_ENVIRONMENT (``/w/<build>/.venv``)
    comes first on that line and the bench's ``/tmp`` venv after it: docker
    keeps the last value of a repeated ``-e``, so the bench's venv is the one
    the container sees.
    """
    line = _ci_run_docker_line(tmp_path)
    for flag in (
        "doppler-bench-ccache:/ccache",
        "CCACHE_DIR=/ccache",
        "DOPPLER_FETCHED_ON_HOST=1",
    ):
        assert flag in line, line
    bench = "UV_PROJECT_ENVIRONMENT=/tmp/doppler-bench-venv"
    checkout = re.search(r"UV_PROJECT_ENVIRONMENT=/w/\S+/\.venv", line)
    assert checkout and bench in line, line
    assert checkout.start() < line.index(bench), line


@make_only
def test_a_gated_recipe_sees_the_declared_interpreter_over_the_environment(
    tmp_path,
):
    """A gated recipe runs on the declared interpreter, whatever was set.

    The target-specific export of UV_PYTHON on bench-interleaved gives its
    recipe the declared value. Here the caller names another patch in the
    environment and there is no venv at the path, so nothing else would
    choose the declared value: without the export the recipe sees the
    caller's 3.12.1.

    The recipe is replaced by a probe that prints what its shell sees; the
    Makefile's own export and its global one are what is measured. A venv on
    another patch is not a case here: the real recipe checks it before any
    ``uv run``, so its value is never read.
    """
    declared = _load("python_versions").bench(
        REPO / "benchmarks" / "machines.toml", None
    )[0]
    assert declared and declared != "3.12.1", declared
    probe = tmp_path / "probe.mk"
    probe.write_text(
        'bench-interleaved:\n\t@echo "SEEN=[$$UV_PYTHON]"\n', encoding="utf-8"
    )
    env = nested_make_env(
        "BUILD_DIR",
        "DOPPLER_BENCH_RUN_DIR",
        "UV_PYTHON",
        "UV_PROJECT_ENVIRONMENT",
    )
    env["UV_PYTHON"] = "3.12.1"
    env["UV_PROJECT_ENVIRONMENT"] = str(tmp_path / ".venv")
    r = subprocess.run(
        [
            "make",
            "-s",
            "-f",
            "Makefile",
            "-f",
            str(probe),
            "PYTHON_EXECUTABLE=python3",
            "bench-interleaved",
        ],
        cwd=REPO,
        env=env,
        capture_output=True,
        text=True,
        check=False,
    )
    assert r.returncode == 0, r.stderr
    assert f"SEEN=[{declared}]" in r.stdout, r.stdout


# A stand-in `uv` for the Makefile's parse-time probes. Each call is logged
# with the UV_PYTHON it was given. `uv run` makes the project venv on that
# interpreter, as uv does, and answers the probe's `python -c` with it. Real
# uv would fetch an interpreter; the stand-in never does, so no test pulls
# anything.
_STUB_UV = """#!/bin/sh
echo "$* UV_PYTHON=${UV_PYTHON-}" >> "$STUB_UV_LOG"
if [ "$1" = run ]; then
    v="${UV_PROJECT_ENVIRONMENT:-.venv}"
    if [ ! -e "$v" ]; then
        mkdir -p "$v/bin"
        printf '#!/bin/sh\\necho %s\\n' "$UV_PYTHON" > "$v/bin/python"
        chmod +x "$v/bin/python"
        printf 'version_info = %s\\n' "$UV_PYTHON" > "$v/pyvenv.cfg"
    fi
    if [ "$2" = python ] && [ "$3" = -c ]; then echo "$v/bin/python"; fi
fi
"""


def _uv_stub_env(tmp_path):
    """A make environment whose ``uv`` is the stand-in, and an absent venv.

    ``UV_PROJECT_ENVIRONMENT`` names the venv under ``tmp_path``, as a
    checkout's own ``.venv`` would be named, so the test never touches the
    real one.
    """
    bindir = tmp_path / "bin"
    bindir.mkdir()
    stub = bindir / "uv"
    stub.write_text(_STUB_UV, encoding="utf-8")
    stub.chmod(0o755)
    env = nested_make_env(
        "BUILD_DIR",
        "DOPPLER_BENCH_RUN_DIR",
        "UV",
        "UV_PYTHON",
        "UV_PROJECT_ENVIRONMENT",
        "PYTHON_EXECUTABLE",
    )
    env["PATH"] = f"{bindir}{os.pathsep}{env['PATH']}"
    env["STUB_UV_LOG"] = str(tmp_path / "uv.log")
    env["UV_PROJECT_ENVIRONMENT"] = str(tmp_path / ".venv")
    return env


def _uv_calls(tmp_path):
    """The stand-in's log, one line per call; empty when uv was never run."""
    log = tmp_path / "uv.log"
    return log.read_text(encoding="utf-8") if log.exists() else ""


def _make_list(name):
    """The Makefile's own ``name`` variable, read back through a probe.

    A probe makefile prints the variable from ``$(info)``, so the list the
    Makefile uses is the list the tests use: a goal added to it is covered
    without a copy here. The probe runs under the stand-in ``uv``, in a
    scratch directory, so it creates no venv in the checkout.
    """
    scratch = pathlib.Path(tempfile.mkdtemp())
    try:
        probe = scratch / "list.mk"
        probe.write_text(
            f"$(info LIST=$({name}))\n.PHONY: list-probe\nlist-probe:\n\t@:\n",
            encoding="utf-8",
        )
        r = subprocess.run(
            ["make", "-s", "-f", "Makefile", "-f", str(probe), "list-probe"],
            cwd=REPO,
            env=_uv_stub_env(scratch),
            capture_output=True,
            text=True,
            check=False,
        )
        assert r.returncode == 0, r.stderr
        lines = [x for x in r.stdout.splitlines() if x.startswith("LIST=")]
        assert lines, r.stdout
        names = lines[0][len("LIST=") :].split()
        # A probe that silently prints nothing would empty the negative
        # control without failing it, so an empty list is a refusal here.
        assert names, f"the Makefile's {name} is empty: {r.stdout!r}"
        return names
    finally:
        shutil.rmtree(scratch, ignore_errors=True)


# Read only where the tests that use it run: on Windows make is absent or
# its $(shell) lines fail, and the module is collected there too. An empty
# list makes pytest report the parametrized tests as skipped.
# bench-rx only delegates: its recipe is `make bench`, which runs the probe
# itself, so a dry run of bench-rx cannot tell a skip from a probe. It is
# covered through bench, the goal it runs; see the negative control below.
_DELEGATES = ("bench-rx",)
_GATED = (
    []
    if WINDOWS
    else [g for g in _make_list("BENCH_GATED_GOALS") if g not in _DELEGATES]
)


@make_only
@pytest.mark.parametrize(
    "goal", ["bench-ready", "bench-env", "bench-pin-check"]
)
def test_a_goal_that_reads_no_interpreter_makes_no_venv(tmp_path, goal):
    """``make <goal>`` on a fresh tree leaves no ``.venv``, and runs no uv.

    Each of these goals reads no interpreter, but the parse-time probe would
    run ``uv run`` on the dev default whenever uv is on PATH, and that creates
    the venv the gated goals then refuse. ``make -n`` evaluates the same
    probes and prints each recipe without running it, so no image is pulled.
    ``bench-env``'s ``$(MAKE)`` line is printed too, not run, so its nested
    ``bench-env-child`` make and its ``uv`` calls do not run either; the probe
    must still be skipped for that nested make, which parses the Makefile.
    """
    env = _uv_stub_env(tmp_path)
    r = subprocess.run(
        ["make", "-n", goal],
        cwd=REPO,
        env=env,
        capture_output=True,
        text=True,
        check=False,
    )
    assert r.returncode == 0, r.stderr
    assert not (tmp_path / ".venv").exists(), _uv_calls(tmp_path)
    assert _uv_calls(tmp_path) == "", _uv_calls(tmp_path)


@make_only
@pytest.mark.parametrize("goal", _GATED)
def test_a_gated_goal_probes_and_makes_the_venv_on_the_declared_patch(
    tmp_path, goal
):
    """A gated goal's probe creates ``.venv`` on ``[bench] python``.

    This is the negative control for the skip: each goal the Makefile gates
    and runs itself must reach the probe. Its list is read from
    ``BENCH_GATED_GOALS`` through a probe, so a goal added there is covered at
    once, except the delegating ones in ``_DELEGATES``. Adding a covered goal
    to ``_NO_PY_GOALS`` makes its case fail: the probe is skipped, no venv
    appears, and the assertion says the probe did not run for that goal. Each
    goal gets a fresh directory, so no venv carries over from another case.
    """
    declared = _load("python_versions").bench(
        REPO / "benchmarks" / "machines.toml", None
    )[0]
    d = tmp_path / goal
    d.mkdir()
    env = _uv_stub_env(d)
    r = subprocess.run(
        ["make", "-n", goal],
        cwd=REPO,
        env=env,
        capture_output=True,
        text=True,
        check=False,
    )
    assert r.returncode == 0, r.stderr
    venv = d / ".venv"
    assert venv.exists(), (
        f"the probe did not run for {goal}: no .venv after make -n; "
        f"uv calls: {_uv_calls(d)!r}"
    )
    assert f"version_info = {declared}" in (venv / "pyvenv.cfg").read_text(
        encoding="utf-8"
    ), _uv_calls(d)


@make_only
def test_a_setup_goal_beside_a_real_goal_still_probes(tmp_path):
    """``make -n bench-ready build`` runs the probe: the skip is only for
    goals that are ALL setup goals.

    ``bench-ready`` alone is skipped; put any other goal beside it and the
    probe runs again, because that goal may read the interpreter. ``build``
    reads it through the probe, so the venv must appear here.
    """
    env = _uv_stub_env(tmp_path)
    r = subprocess.run(
        ["make", "-n", "bench-ready", "build"],
        cwd=REPO,
        env=env,
        capture_output=True,
        text=True,
        check=False,
    )
    assert r.returncode == 0, r.stderr
    assert (tmp_path / ".venv").exists(), _uv_calls(tmp_path)


@make_only
def test_the_documented_host_order_meets_the_declared_interpreter(tmp_path):
    """After ``make bench-ready``, a gated goal runs on the declared patch.

    The page's order on a fresh clone is ``make bench-ready`` and then a gated
    goal. The first step must leave no venv the gate would refuse. The gated
    goal's probe then builds ``.venv`` on the declared interpreter, and the
    gate itself, run for real (it reads the venv and calls no uv), must
    accept it. Every ``uv run`` in the order must name the declared value.
    Both makes are ``make -n``, so no image is pulled.
    """
    declared = _load("python_versions").bench(
        REPO / "benchmarks" / "machines.toml", None
    )[0]
    env = _uv_stub_env(tmp_path)
    venv = tmp_path / ".venv"
    for goal in ("bench-ready", "bench-interleaved"):
        r = subprocess.run(
            ["make", "-n", goal],
            cwd=REPO,
            env=env,
            capture_output=True,
            text=True,
            check=False,
        )
        assert r.returncode == 0, r.stderr
        if goal == "bench-ready":
            assert not venv.exists(), _uv_calls(tmp_path)
    gate = subprocess.run(
        ["make", "bench-interpreter", "PYTHON_EXECUTABLE=python3"],
        cwd=REPO,
        env=env,
        capture_output=True,
        text=True,
        check=False,
    )
    assert gate.returncode == 0, gate.stdout + gate.stderr
    assert venv.exists(), _uv_calls(tmp_path)
    assert f"version_info = {declared}" in (venv / "pyvenv.cfg").read_text(
        encoding="utf-8"
    ), _uv_calls(tmp_path)
    runs = [x for x in _uv_calls(tmp_path).splitlines() if x.startswith("run")]
    assert runs, "the gated goal's probe never ran uv"
    assert all(x.endswith(f"UV_PYTHON={declared}") for x in runs), runs
