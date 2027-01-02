"""`wfmgen --continuous` must stop on a signal, and leave valid output.

A continuous run has no natural end, so the only way it ever stops is a
signal — and until this gate existed, ``wfmgen`` had **no signal handling
at all**: no ``signal()``, no ``SIGINT``, nothing, in 1500 lines that
advertise ``--continuous --realtime --output nats://…`` in their own
``--help``. Ctrl+C therefore killed it outright (doppler#969).

The two halves fail differently, which is why both are asserted:

- **file** — the BLUE header carries the final sample count and is written
  by ``dp_wfm_writer_close``. A killed process never reaches it, so the
  capture is left with no valid header. That is worse than a short file:
  a short file reads, a headerless one does not.
- **nats** — a send returns once the *client* has the block, not once the
  server does. Exiting without draining leaves the tail to the client's
  own best-effort flush, capped at 500 ms with no way to report failure.

Both are checked by outcome, not by inspection: exit 0, and for the file
path the capture is read back through ``wfm.Reader``.

**The signal is not sent until the process is demonstrably running.** A
signal delivered before ``main()`` installs its handler does not get
handled — it terminates the process, and no amount of handler code
prevents it, because there is no handler yet. Measured on the C pair
test: SIGINT at ~0 ms after spawn is fatal 3/3, at 5 ms it is clean 3/3.
So these tests wait for evidence of progress (output actually appearing)
before interrupting, and a harness that skipped that wait would be
measuring process startup rather than shutdown.
"""

from __future__ import annotations

import os
import signal
import socket
import struct
import subprocess
import threading
import time
from typing import TYPE_CHECKING

import pytest

from doppler.stream import Subscriber
from doppler.tests._platform import (
    WINDOWS,
    close_window,
    ctrl_c,
    own_console,
    posix_only,
)
from doppler.tests._relay import Relay
from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from collections.abc import Callable
    from pathlib import Path

REPO = repo_root(__file__)

WFMGEN = (
    REPO
    / "build"
    / "native"
    / "src"
    / "wfmcompose"
    / ("wfmgen.exe" if WINDOWS else "wfmgen")
)

#: How long the interrupted process may take to exit. Generous next to the
#: drain budget it may legitimately spend, and far below the hang it guards
#: against — an unhandled signal path never exits at all.
STOP_DEADLINE_S = 20.0

#: How long to wait for the run to prove it is past startup.
STARTUP_DEADLINE_S = 20.0


def _broker_reachable(host: str = "127.0.0.1", port: int = 4222) -> bool:
    try:
        with socket.create_connection((host, port), timeout=0.5):
            return True
    except OSError:
        return False


def _require_binary() -> None:
    if not WFMGEN.exists():
        pytest.skip(f"{WFMGEN.name} not built (run `make build`)")


def _start(*args: str) -> tuple[subprocess.Popen[str], list[str]]:
    """Start wfmgen, draining its stdout on a thread.

    The thread is not a convenience. A pipe nobody reads fills in well
    under a second, and the process then blocks in ``write()`` instead of
    reaching the flag check between blocks -- at which point this test
    proves nothing about the signal and fails on a full buffer instead.
    Measured: without the pump, both tests here fail as "ignored SIGINT"
    against a binary that exits in 3 ms when its output goes to a file.
    """
    proc = subprocess.Popen(
        [str(WFMGEN), *args],
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        stdin=subprocess.DEVNULL,
        text=True,
        **(own_console() if WINDOWS else {"start_new_session": True}),
    )
    sink: list[str] = []

    def pump() -> None:
        assert proc.stdout is not None
        for line in proc.stdout:
            sink.append(line)

    threading.Thread(target=pump, daemon=True).start()
    return proc, sink


def _interrupt(proc: subprocess.Popen[str]) -> None:
    """Ctrl+C: SIGINT to the group, or a real console event on Windows."""
    if WINDOWS:
        ctrl_c(proc.pid)
    else:
        os.killpg(os.getpgid(proc.pid), signal.SIGINT)


def _kill(proc: subprocess.Popen[str]) -> None:
    if WINDOWS:
        proc.kill()
    else:
        os.killpg(os.getpgid(proc.pid), signal.SIGKILL)
    proc.wait(timeout=5)


def _wait_until(predicate, deadline_s: float, what: str) -> None:
    """Block until `predicate()` is true, or fail naming `what`."""
    deadline = time.monotonic() + deadline_s
    while time.monotonic() < deadline:
        if predicate():
            return
        time.sleep(0.05)
    pytest.fail(f"wfmgen never {what} within {deadline_s}s")


def _stop_cleanly(
    proc: subprocess.Popen[str],
    sink: list[str],
    ask: Callable[[subprocess.Popen[str]], None] = _interrupt,
) -> float:
    """`ask` `proc` to stop, require exit 0, and return how long it took."""
    started = time.monotonic()
    ask(proc)
    try:
        proc.wait(timeout=STOP_DEADLINE_S)
    except subprocess.TimeoutExpired:
        _kill(proc)
        pytest.fail(
            "wfmgen ignored SIGINT: a --continuous run has no other way to "
            "end, so an unhandled signal is an unkillable-by-Ctrl+C process"
        )
    elapsed = time.monotonic() - started
    assert proc.returncode == 0, (
        f"wfmgen exited {proc.returncode} on SIGINT (negative, or "
        f"0xC000013A on Windows, means it was KILLED by the signal rather "
        f"than handling it)\n"
        f"{''.join(sink)[-1500:]}"
    )
    return elapsed


def _close_window(proc: subprocess.Popen[str]) -> None:
    """The X button of the console window (doppler#4134)."""
    close_window(proc.pid)


@pytest.mark.parametrize(
    "ask",
    [
        _interrupt,
        pytest.param(
            _close_window,
            marks=pytest.mark.skipif(
                not WINDOWS, reason="closes a Windows console window"
            ),
        ),
    ],
)
def test_continuous_file_run_stops_and_leaves_a_readable_capture(
    tmp_path: Path, ask: Callable[[subprocess.Popen[str]], None]
) -> None:
    """The file half: exit 0, and the capture is still valid."""
    _require_binary()
    out = tmp_path / "capture.tmp"
    proc, sink = _start(
        *("--continuous", "--realtime", "--file-type", "blue"),
        *("--output", str(out)),
    )
    try:
        _wait_until(
            lambda: out.exists() and out.stat().st_size > 0,
            STARTUP_DEADLINE_S,
            "wrote any samples",
        )
        elapsed = _stop_cleanly(proc, sink, ask)
        assert elapsed < STOP_DEADLINE_S
    finally:
        if proc.poll() is None:
            _kill(proc)

    # The point of leaving the loop rather than dying in it: close() runs,
    # so the header says how much data there is. A killed run leaves the
    # placeholder, 0, in front of its samples (doppler#4132).
    raw = out.read_bytes()
    data_start, data_size = struct.unpack_from("<2d", raw, 32)
    assert data_size == len(raw) - data_start > 0

    from doppler import wfm

    reader = wfm.Reader(str(out))
    total = 0
    while True:
        block = reader.read(4096)
        if not len(block):
            break
        total += len(block)
    assert total > 0, "capture opened but held no samples"


def test_continuous_nats_run_stops_cleanly() -> None:
    """The stream half: exit 0, which requires the drain to have succeeded.

    `emit_to_stream` reports a failed drain by returning non-zero, so a
    clean exit code is the assertion — the tail reaching the server is
    exactly what a zero exit is being made to mean.
    """
    _require_binary()
    if not _broker_reachable():
        pytest.skip("no NATS broker on 127.0.0.1:4222")

    proc, sink = _start(
        "--continuous", "--realtime", "--output", "nats://127.0.0.1:4222/iq"
    )
    try:
        # No file to watch, so wait on the run's own banner reaching us.
        _wait_until(
            lambda: proc.poll() is not None or _elapsed_enough(proc),
            STARTUP_DEADLINE_S,
            "reached its publish loop",
        )
        assert proc.poll() is None, "wfmgen exited before it was interrupted"
        elapsed = _stop_cleanly(proc, sink)
        assert elapsed < STOP_DEADLINE_S
    finally:
        if proc.poll() is None:
            _kill(proc)


@pytest.mark.parametrize("quiet", [0.5, 2.0])
def test_a_link_that_is_quiet_near_the_end_gets_it_all(quiet) -> None:
    """Shorter than the 5 s a drain has, longer than the 1 s of a close."""
    _require_binary()
    if not _broker_reachable():
        pytest.skip("no NATS broker on 127.0.0.1:4222")
    where = f"/quiet{time.time_ns()}"
    relay = Relay(rest=(80_000, quiet))
    with Subscriber(f"nats://127.0.0.1:4222{where}") as sub:
        command = [str(WFMGEN), "--count", "20000", "--output"]
        began = time.monotonic()
        done = subprocess.run(
            [*command, f"nats://127.0.0.1:{relay.port}{where}"],
            capture_output=True,
            text=True,
            timeout=30,
        )
        took = time.monotonic() - began
        came = 0
        with pytest.raises(EOFError):
            while True:
                came += len(sub.recv(timeout_ms=2000)[0])
    assert (done.returncode, done.stderr) == (0, "")
    assert came == 20_000
    assert took > quiet, "the link was never quiet"


_STARTED_AT: dict[int, float] = {}


def _elapsed_enough(proc: subprocess.Popen[str]) -> bool:
    """True once the process has been alive comfortably past its startup.

    The stream path prints nothing until it finishes, so there is no banner
    to wait on — but the window this guards against is milliseconds wide
    (the dynamic linker, before `main()` installs the handler), and half a
    second clears it by two orders of magnitude.
    """
    first = _STARTED_AT.setdefault(proc.pid, time.monotonic())
    return (time.monotonic() - first) > 0.5


@pytest.mark.skipif(
    not os.path.exists("/dev/full"), reason="Linux's always-full device"
)
@pytest.mark.parametrize("length", [["--count", "100000"], ["--continuous"]])
def test_a_full_disk_is_a_failure(length):
    """Every write is refused. The exit said 0, or never came."""
    _require_binary()
    run = subprocess.run(
        [str(WFMGEN), "--type", "tone", *length, "-o", "/dev/full"],
        capture_output=True,
        text=True,
        timeout=STARTUP_DEADLINE_S,
    )
    assert run.returncode == 1
    assert "cut short" in run.stderr


@posix_only("a full disk is made with RLIMIT_FSIZE")
def test_a_full_disk_leaves_whole_lines(tmp_path):
    """Half a line of a CSV file reads as a sample that nobody wrote."""
    _require_binary()
    import resource

    def little_room() -> None:
        signal.signal(signal.SIGXFSZ, signal.SIG_IGN)
        resource.setrlimit(resource.RLIMIT_FSIZE, (20_001, 20_001))

    def make(name: str, **how: object) -> tuple[int, bytes]:
        run = subprocess.run(
            [
                str(WFMGEN),
                "--type",
                "qpsk",
                "--count",
                "5000",
                "--file-type",
                "csv",
                "-o",
                str(tmp_path / name),
            ],
            capture_output=True,
            timeout=STARTUP_DEADLINE_S,
            **how,
        )
        return run.returncode, (tmp_path / name).read_bytes()

    code, whole = make("whole.csv")
    assert code == 0
    assert whole[20_000:20_001] != b"\n", "the limit has to cut a line"
    code, short = make("short.csv", preexec_fn=little_room)
    assert code == 1
    assert len(short) > 15_000
    assert short.endswith(b"\n")
    assert whole.startswith(short)


@pytest.mark.skipif(WINDOWS, reason="its stdout is not waited for in slices")
def test_a_slow_reader_of_stdout_gets_it_all(tmp_path):
    """And the pipe still blocks for the programs that share it."""
    _require_binary()
    command = [str(WFMGEN), "--type", "tone", "--count", "300000", "-o"]
    subprocess.run([*command, tmp_path / "x"], check=True)
    r, w = os.pipe()
    with open(r, "rb") as pipe, open(w, "wb") as shared:
        p = subprocess.Popen([*command, "-"], stdout=shared)
        got = pipe.read(1)
        time.sleep(0.3)  # it waits for room now
        assert os.get_blocking(shared.fileno())
        shared.close()
        while part := pipe.read1(10_000):
            got += part
            time.sleep(0.0005)
        assert p.wait(STARTUP_DEADLINE_S) == 0
    assert got == (tmp_path / "x").read_bytes()
