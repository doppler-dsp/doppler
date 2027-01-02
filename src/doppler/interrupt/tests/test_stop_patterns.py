"""The programs of the guide page "Stopping a Run", each stopped once.

The page shows these files as they are, in Python and in C, and promises what
is checked here: one Ctrl+C ends each, a receiver ends with its sender and
nothing is missing, a recording is whole, and a request outlives its replier.
"""

from __future__ import annotations

import os
import re
import signal
import subprocess
import sys
import time
from typing import TYPE_CHECKING

import numpy as np
import pytest

from doppler.stream import CF32, Publisher, Pull, Push, Subscriber
from doppler.tests._nats import nats_available, owns_work_queue
from doppler.tests._platform import (
    START_LIMIT_S,
    STOP_LIMIT_S,
    ctrl_c,
    own_console,
    posix_only,
    stopped_after,
)
from doppler.tests._repo import build_dir, exe, repo_root
from doppler.wfm import Reader

if TYPE_CHECKING:
    from collections.abc import Callable
    from pathlib import Path

#: Each uses the page's own addresses and files, and some keep real time: one
#: at a time, in the examples' serial pass.
pytestmark = [pytest.mark.examples, pytest.mark.examples_wallclock]

PYTHON = repo_root() / "src/doppler/examples/stop"
C = repo_root() / "native/examples/stop"
NAMES = sorted(p.stem for p in PYTHON.glob("*.py"))
FACES = ["Python", "C"]

#: Seconds that a program gets to start, where nothing shows that it has.
AT_WORK_S = 2.0

needs_server = pytest.mark.skipif(
    not nats_available(),
    reason="no nats-server on 127.0.0.1:4222 (run `nats-server -js`)",
)


def until(what: Callable[[], object]) -> None:
    """Wait for the evidence that a program is at work, not for a time."""
    end = time.monotonic() + START_LIMIT_S
    while not what():
        assert time.monotonic() < end, "it never began"
        time.sleep(0.05)


class Program:
    """One of the page's programs, running in a folder."""

    def __init__(self, face: str, name: str, cwd: Path) -> None:
        if face == "Python":
            command = [sys.executable, str(PYTHON / f"{name}.py")]
        else:
            built = exe(build_dir() / f"native/examples/stop/stop_{name}")
            if not built.exists():
                pytest.skip(f"{built.name} not built (run `make build`)")
            command = [str(built)]
        self.face = face
        self.path = cwd / f"{face}-{name}.out"
        with self.path.open("wb") as out:
            self.process = subprocess.Popen(
                command,
                cwd=cwd,
                stdin=subprocess.DEVNULL,
                stdout=out,
                stderr=subprocess.STDOUT,
                **(own_console() if sys.platform == "win32" else {}),
            )
        time.sleep(AT_WORK_S)

    def __enter__(self) -> Program:
        return self

    def __exit__(self, *_: object) -> None:
        self.process.kill()
        self.process.wait()

    @property
    def said(self) -> str:
        return self.path.read_text("utf-8", "replace")

    @property
    def counts(self) -> list[int]:
        return [int(n) for n in re.findall(r"^(\d+)\r?$", self.said, re.M)]

    def press(self) -> None:
        """Ctrl+C, once. It ends the program, as the language has it."""
        assert self.process.poll() is None, self.said
        begin = time.monotonic()
        if sys.platform == "win32":
            ctrl_c(self.process.pid)
        else:
            self.process.send_signal(signal.SIGINT)
        status = self.process.wait(STOP_LIMIT_S)
        stopped_after(time.monotonic() - begin)
        if self.face == "C":
            assert status == 0, self.said
        else:
            assert status != 0
            assert "KeyboardInterrupt" in self.said

    def ends(self) -> int:
        """Wait for it to end by itself."""
        return self.process.wait(STOP_LIMIT_S)


def test_every_program_is_in_both_languages() -> None:
    assert sorted(p.stem for p in C.glob("*.c")) == NAMES
    page = (repo_root() / "docs/guide/interrupt.md").read_text("utf-8")
    for name in NAMES:
        assert f'"src/doppler/examples/stop/{name}.py"' in page
        assert f'"native/examples/stop/{name}.c"' in page


@needs_server
@pytest.mark.parametrize("sender", FACES)
@pytest.mark.parametrize("receiver", FACES)
def test_a_receiver_ends_with_its_sender(sender, receiver, tmp_path) -> None:
    with Program(receiver, "receive", tmp_path) as source:
        with Program(sender, "send", tmp_path) as out:
            until(lambda: source.counts)
            out.press()
        assert source.ends() == 0
        assert source.said.rstrip().endswith("The sender has ended.")
        assert source.counts
        assert set(source.counts) == {4096}


@needs_server
@pytest.mark.parametrize("face", FACES)
def test_a_receiver_stops_with_a_sender_and_without(face, tmp_path) -> None:
    with Program(face, "receive", tmp_path) as source:
        source.press()
        assert not source.counts
    with (
        Program(face, "send", tmp_path),
        Program(face, "receive", tmp_path) as source,
    ):
        until(lambda: source.counts)
        source.press()


@needs_server
def test_a_late_receiver_hears_nothing_and_a_late_worker_all(request) -> None:
    block = np.zeros(64, np.complex64)
    address = f"nats://127.0.0.1:4222/late-{os.getpid()}"
    with Publisher(address, CF32) as out:
        out.send(block)
        out.send_eos()
        out.drain()
    with Subscriber(address) as late, pytest.raises(TimeoutError):
        late.recv(timeout_ms=500)
    queue = owns_work_queue(request, address + "-work")
    with Push(queue, CF32) as work:
        work.send(block)
        work.send_eos()
    with Pull(queue) as worker:
        samples, _ = worker.recv(timeout_ms=5000)
        assert len(samples) == len(block)
        worker.ack(samples)
        with pytest.raises(EOFError):
            worker.recv(timeout_ms=5000)


@needs_server
@pytest.mark.parametrize("face", FACES)
def test_a_request_and_its_reply_stop(face, tmp_path) -> None:
    with Program(face, "reply", tmp_path) as answers:
        with Program(face, "request", tmp_path) as asks:
            until(lambda: asks.counts)
            asks.press()
            assert set(asks.counts) == {1024}
        answers.press()


@needs_server
@pytest.mark.parametrize("face", FACES)
def test_a_request_waits_for_its_replier_and_for_the_next(
    face, tmp_path
) -> None:
    with Program(face, "request", tmp_path) as asks:
        assert not asks.counts
        with Program(face, "reply", tmp_path):
            until(lambda: asks.counts)
        # killed, and with it a question that is never answered
        time.sleep(0.5)
        before = len(asks.counts)
        with Program(face, "reply", tmp_path):
            until(lambda: len(asks.counts) > before)
            asks.press()


@pytest.mark.parametrize("face", FACES)
def test_a_recording_is_whole_and_ends_its_follower(face, tmp_path) -> None:
    with Program(face, "record", tmp_path) as recorder:
        until((tmp_path / "recording.blue").exists)
        with Program(face, "follow", tmp_path) as follower:
            until(lambda: follower.counts)
            recorder.press()
            assert follower.ends() == 0
            assert follower.said.rstrip().endswith("has closed the file.")
    with Reader(tmp_path / "recording.blue") as capture:
        held = sum(len(block) for block in capture.stream())
        assert capture.num_samples == held == sum(follower.counts) > 0


@pytest.mark.parametrize("face", FACES)
def test_a_follower_of_a_dead_recorder_waits_and_stops(face, tmp_path) -> None:
    with Program(face, "record", tmp_path) as recorder:
        until((tmp_path / "recording.blue").exists)
        with Program(face, "follow", tmp_path) as follower:
            until(lambda: follower.counts)
            recorder.process.kill()
            recorder.process.wait()
            time.sleep(1.0)
            follower.press()


@pytest.mark.parametrize("face", FACES)
def test_receivers_stop_after_their_block(face, tmp_path) -> None:
    with Program(face, "receivers", tmp_path) as receivers:
        until(lambda: re.search(r"^\d+ signals", receivers.said, re.M))
        receivers.press()


#: The page's own lines for it, without the timer.
_ON_SIGTERM = """
import signal

from doppler.interrupt import Interrupt
from doppler.wfm import SampleClock

clock = SampleClock(1e6)
with Interrupt([signal.SIGTERM]) as stop:
    print("at work", flush=True)
    while not stop.interrupted():
        clock.pace(10_000)
print("cleaned up")
"""


@posix_only("a plain `kill`")
def test_a_plain_kill_stops_a_program_that_asks_for_it() -> None:
    with subprocess.Popen(
        [sys.executable, "-c", _ON_SIGTERM],
        stdout=subprocess.PIPE,
        text=True,
    ) as program:
        assert program.stdout is not None
        assert program.stdout.readline() == "at work\n"
        program.terminate()
        said, _ = program.communicate(timeout=STOP_LIMIT_S)
    assert (program.returncode, said) == (0, "cleaned up\n")
