# PEP 604 (`X | None`) in the module-level annotations below is evaluated
# eagerly at import on Python 3.9, which this project still supports
# (`requires-python = ">=3.9"`). Deferring annotations keeps them as strings
# so 3.9 can import this file at all -- and conftest.py is imported by every
# pytest run, so getting this wrong takes the whole suite down, not one test.
from __future__ import annotations

import atexit
import os
import pathlib
import re
import shutil
import socket
import subprocess
import tempfile
import time

import pytest


#: The pull request half of the bench label gate (#2390): an opt-in
#: `--bench-rows PATH` that records every benchmark row the run measured.
#: Its own module, scripts/pytest_bench_rows.py, so a test can load it
#: alone with `-p pytest_bench_rows`. Here it is loaded by PATH and its
#: hooks bound into this conftest, for two measured reasons:
#: - never as `doppler.tests.<x>`: importing the `doppler.tests` package
#:   here binds it to whichever `doppler` is on the path (the coverage job's
#:   copied build-cov/pkg), and a nested pytest collecting src/doppler/tests
#:   fails on "import file mismatch" (test_git_env_isolation);
#: - never through `pytest_plugins`: pytest then imports a module this file
#:   already imported, warns that it cannot rewrite its asserts, and
#:   test-stubs runs with `-W error::UserWarning`, so every Python leg died
#:   at start-up (#3040's second CI run).
def _load_bench_rows_plugin():
    import importlib.util

    path = pathlib.Path(__file__).parent / "scripts" / "pytest_bench_rows.py"
    spec = importlib.util.spec_from_file_location("_bench_rows_hooks", path)
    assert spec and spec.loader
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


_bench_rows = _load_bench_rows_plugin()
pytest_addoption = _bench_rows.pytest_addoption
pytest_runtest_logreport = _bench_rows.pytest_runtest_logreport
pytest_sessionfinish = _bench_rows.pytest_sessionfinish


def _media_folder(medium, benchmark, tmp_path):
    """A fresh folder on ``medium`` for one benchmark, then its removal.

    scripts/bench_media.py chooses and checks it, for C and Python alike. A
    run that times nothing (every `make test-python`) records no number
    that a wrong medium could falsify, so it takes pytest's own folder and
    runs on any system. A timed run with no proven folder skips the row:
    the group's row count then fails the run.
    """
    if benchmark.disabled:
        yield tmp_path
        return
    import importlib.util

    path = pathlib.Path(__file__).parent / "scripts" / "bench_media.py"
    spec = importlib.util.spec_from_file_location("_bench_media", path)
    assert spec and spec.loader
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    root, why = mod.folder(medium)
    if why:
        pytest.skip(why)
    with tempfile.TemporaryDirectory(prefix="dp_bench_", dir=root) as d:
        yield pathlib.Path(d)


@pytest.hookimpl(trylast=True)
def pytest_generate_tests(metafunc):
    """Run a benchmark that takes ``media_dir`` once per medium.

    Last, so that the medium ends the row's name whatever else is in it:
    ``test_write_64k[cf32-medium=disk]``. A ``params=`` on the fixture would
    put it first.
    """
    if "media_dir" in metafunc.fixturenames:
        metafunc.parametrize(
            "media_dir", ["medium=memory", "medium=disk"], indirect=True
        )


@pytest.fixture
def media_dir(request, benchmark, tmp_path):
    """The folder of a benchmark that WRITES a file, measured on both media.

    The parameter is in the row's name, so each row says which it is.
    """
    yield from _media_folder(
        request.param.partition("=")[2], benchmark, tmp_path
    )


@pytest.fixture
def disk_dir(benchmark, tmp_path):
    """The folder of a benchmark that only READS its file: on disk, as
    every release since v0.90.0 measured it. The bytes come from the
    system's cache."""
    yield from _media_folder("disk", benchmark, tmp_path)


#: The variables through which git is pointed at a repository other than
#: the one its working directory is in. `git rebase -x CMD` exports GIT_DIR
#: and GIT_PREFIX to CMD, and a hook may export the rest. Many gate tests
#: build a scratch repo (`git init <tmp>`, `git -C <tmp> add .`), and with
#: GIT_DIR inherited those calls re-initialise and rewrite the CALLER's
#: index instead: one per-commit replay ended with 3,771 staged deletions
#: and 38 gate tests red (#2212). Cleared here, at import, in every process
#: that loads this file (each xdist worker too), so every test, and every
#: subprocess a test starts, finds its repository from its own cwd.
GIT_REDIRECTS = (
    "GIT_DIR",
    "GIT_WORK_TREE",
    "GIT_INDEX_FILE",
    "GIT_PREFIX",
    "GIT_COMMON_DIR",
)
for _name in GIT_REDIRECTS:
    os.environ.pop(_name, None)

_IGNORE = pathlib.Path(__file__).parent / "docs" / ".doc-snippet-ignore"

_NATS_ADDR = ("127.0.0.1", 4222)
_nats_proc: subprocess.Popen | None = None
_nats_store: tempfile.TemporaryDirectory | None = None


def _nats_available(timeout: float = 0.3) -> bool:
    """True if a nats-server is already listening on 127.0.0.1:4222."""
    try:
        socket.create_connection(_NATS_ADDR, timeout=timeout).close()
        return True
    except OSError:
        return False


def pytest_configure(config):
    """Start a JetStream broker for the session if one isn't already up.

    The `nats://` paths are covered by real round-trips, not mocks, so
    every one of them needs a live broker on 127.0.0.1:4222. CI starts
    `nats:2.10 -js` in Docker for the two jobs that run the stream suite
    and the examples, and the suites that know about the broker
    self-skip when it is absent.

    That leaves a gap the self-skips cannot close: the `.pyi`
    **doctest** gate runs as a plain pytest invocation
    with no broker step, and a doctest has nowhere to hang a skip
    marker. `detection.pyi` and `stream.pyi` both open real publishers
    in their synthesized examples, so on a developer machine they failed
    with `dp_pub_create failed on nats://127.0.0.1:4222/...` — a real
    gate reporting a real failure that nobody could act on, which is
    the kind of noise that trains you to ignore a red run.

    So rather than teach those gates to bail, start what they need: if
    the port is already open (CI's Docker broker, or a developer's own
    long-running one) nothing happens and we never touch it. Otherwise,
    when a `nats-server` binary is on PATH, bring one up for the
    session against a throwaway JetStream store and shut it down after.
    When there is no binary either, leave the port closed and let the
    existing self-skips do their job — this makes coverage better where
    it can and never worse.
    """
    _bench_rows.pytest_configure(config)
    global _nats_proc, _nats_store
    if _nats_available() or shutil.which("nats-server") is None:
        return

    _nats_store = tempfile.TemporaryDirectory(prefix="doppler-nats-js-")
    try:
        _nats_proc = subprocess.Popen(
            [
                "nats-server",
                "-a",
                _NATS_ADDR[0],
                "-p",
                str(_NATS_ADDR[1]),
                "-js",  # JetStream: the stream suite needs it
                "-sd",
                _nats_store.name,  # throwaway store, never the repo
            ],
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
    except OSError:
        _nats_store.cleanup()
        _nats_proc, _nats_store = None, None
        return

    # Wait for the port rather than sleeping a fixed amount: startup is
    # tens of milliseconds, but a loaded machine can take longer.
    deadline = time.monotonic() + 10.0
    while time.monotonic() < deadline:
        if _nats_available(timeout=0.2):
            atexit.register(_stop_nats)  # covers a hard exit past unconfigure
            return
        if _nats_proc.poll() is not None:  # died on startup (port taken, ...)
            break
        time.sleep(0.05)
    _stop_nats()


def _stop_nats():
    """Terminate the broker this session started, if any."""
    global _nats_proc, _nats_store
    if _nats_proc is not None:
        _nats_proc.terminate()
        try:
            _nats_proc.wait(timeout=5)
        except subprocess.TimeoutExpired:
            _nats_proc.kill()
            _nats_proc.wait(timeout=5)
        _nats_proc = None
    if _nats_store is not None:
        _nats_store.cleanup()
        _nats_store = None


def pytest_unconfigure(config):
    _stop_nats()


#: A ``Push`` in a doctest: the one constructor that makes a work queue.
_PUSH_ENDPOINT = re.compile(r"Push\(\s*[\"'](nats://[^\"']+)[\"']")


def _load_nats_helpers():
    """src/doppler/tests/_nats.py, by PATH, as the bench plugin is loaded
    above and for the same reasons: never as ``doppler.tests._nats``."""
    import importlib.util

    path = (
        pathlib.Path(__file__).parent
        / "src"
        / "doppler"
        / "tests"
        / "_nats.py"
    )
    spec = importlib.util.spec_from_file_location("_nats_helpers", path)
    assert spec and spec.loader
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def _end_doctest_work_queues(item) -> None:
    """A ``.pyi`` doctest that makes a work queue does not leave it (#3908).

    A doctest has no ``request`` to hang ``owns_work_queue`` on, so its
    queues are read from its own source -- every ``Push("nats://...")`` --
    and deleted here, after it ran, whether it passed or failed, by the same
    ``delete_work_queue`` the tests use.
    """
    dtest = getattr(item, "dtest", None)
    if dtest is None or not str(item.fspath).endswith(".pyi"):
        return
    source = "".join(ex.source for ex in dtest.examples)
    endpoints = sorted(set(_PUSH_ENDPOINT.findall(source)))
    if endpoints and _nats_available():
        helpers = _load_nats_helpers()
        for endpoint in endpoints:
            helpers.delete_work_queue(endpoint)


def pytest_runtest_teardown(item, nextitem):
    _bench_rows.pytest_runtest_teardown(item, nextitem)
    _end_doctest_work_queues(item)


def pytest_collection_modifyitems(config, items):
    """Mark every test in a ``test_validation_limits.py`` `validation_limits`.

    From the file NAME, so the dozen per-module limits files -- and the next
    one -- carry the marker without anyone adding it. Those tests build a
    whole validation report in a fixture, which is cheap enough per push and
    ruinous under instrumentation, so `make coverage` deselects the marker the
    way its ctest leg drops `sweep` (see the marker's entry in pyproject.toml).
    """
    import pytest

    mark = pytest.mark.validation_limits
    for item in items:
        if pathlib.Path(str(item.fspath)).name == "test_validation_limits.py":
            item.add_marker(mark)


def _display_name(fullname: str, name: str) -> str:
    """Short, unique label -- same disambiguation as scripts/bench_report.py's
    _display_name(). Raw pytest-benchmark ``name``s collide across modules
    (every bench_*.py has its own test_bench_step/test_bench_steps_64k/...),
    so derive a ``module::case`` label from ``fullname`` instead."""
    if "::" in fullname:
        mod = fullname.rsplit("::", 1)[0].rsplit("/", 1)[-1]
        mod = mod.removesuffix(".py").removeprefix("bench_")
        case = name.removeprefix("test_bench_").removeprefix("test_")
        return f"{mod}::{case}" if mod else case
    return name


def pytest_terminal_summary(terminalreporter, exitstatus, config):
    # Doc-snippet burn-down backlog: how many doc pages are not yet gated by
    # the drift gate (docs/.doc-snippet-ignore). Printed every run so the
    # number stays visible and shrinks to zero. See
    # docs/dev/contributing/doc-examples.md.
    if _IGNORE.exists():
        pending = [
            ln
            for ln in _IGNORE.read_text().splitlines()
            if ln.strip() and not ln.startswith("#")
        ]
        if pending:
            terminalreporter.write_line(
                f"doc-snippet backlog: {len(pending)} page(s) not yet gated "
                f"(docs/.doc-snippet-ignore)"
            )

    session = getattr(config, "_benchmarksession", None)
    if session is None:
        return
    rows = [
        (_display_name(b.fullname, b.name), b.extra_info["MSa_s"])
        for b in session.benchmarks
        if "MSa_s" in b.extra_info
    ]
    if not rows:
        return
    terminalreporter.write_sep("-", "throughput")
    for name, msa in rows:
        terminalreporter.write_line(f"  {name}: {msa:.2f} MSa/s")
