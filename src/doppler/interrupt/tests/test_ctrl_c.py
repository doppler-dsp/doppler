"""One Ctrl+C ends every call that waits, with ``KeyboardInterrupt`` (#4269).

Each case is a program on a terminal of its own, whose Ctrl+C is pressed once
while the call waits. It needs no ``Interrupt``: a program that never heard of
it is the normal case.

What waits is read from the library, not remembered: every method of the
``doppler.stream`` classes is either a case here or named in `NEVER_WAITS`
with the reason, and so is every source file that sleeps or blocks.
"""

from __future__ import annotations

import inspect
import os
import re
import socket
import subprocess
import sys
import time
from typing import TYPE_CHECKING

import numpy as np
import pytest

import doppler.buffer
import doppler.stream
from doppler.interrupt import Interrupt
from doppler.tests._nats import nats_available, owns_work_queue
from doppler.tests._platform import (
    own_console,
    press_ctrl_c,
    press_ctrl_c_at,
    type_at_console,
)
from doppler.tests._repo import build_dir, repo_root
from doppler.wfm import Reader, cli

if TYPE_CHECKING:
    from pathlib import Path

#: Seconds from the press to the exception.
LIMIT = 1.0

_BEFORE = """
import sys, time
import numpy as np
from doppler.stream import *
from doppler.wfm import Composer, Reader, SampleClock, Segment
import doppler.buffer
from doppler.tests._relay import Relay
direct, path = sys.argv[1:]
relay = Relay()
via = direct.replace(":4222", f":{relay.port}")
x = np.ones(64, np.complex64)
big = np.ones(100_000, np.complex64)  # more than the socket holds
"""

_WAIT = """
print("WAITING", flush=True)
try:
    CALL
except KeyboardInterrupt:
    print("KeyboardInterrupt", time.time(), flush=True)
"""

_NO_ANSWER = "relay.stalled.set()"

#: The call that waits, by class and method: what comes before it, and it.
CASES: dict[str, tuple[str, str]] = {
    "Reader.read_follow": (
        "open(path, 'wb').close(); r = Reader(path, 'cf32')",
        "r.read_follow(1024)",
    ),
    "SampleClock.pace": ("c = SampleClock(1.0)", "c.pace(30)"),
    "Composer.stream": (
        "c = Composer(Segment('tone', num_samples=100_000))",
        "list(c.stream(block=30, realtime=1.0))",
    ),
    **{
        f"{ring}.wait": (f"b = doppler.buffer.{ring}(4096)", "b.wait(16)")
        for ring in doppler.buffer.__all__
        if hasattr(getattr(doppler.buffer, ring), "wait")
    },
    "Publisher": (_NO_ANSWER, "Publisher(via, CF32)"),
    "Subscriber": (_NO_ANSWER, "Subscriber(via)"),
    "Push": (_NO_ANSWER, "Push(via, CF32)"),
    "Pull": (_NO_ANSWER, "Pull(via)"),
    "Requester": (_NO_ANSWER, "Requester(via, CF32)"),
    "Replier": (_NO_ANSWER, "Replier(via)"),
    "Subscriber.recv": ("s = Subscriber(direct)", "s.recv()"),
    "Subscriber.recv, timeout_ms": (
        "s = Subscriber(direct)",
        "s.recv(timeout_ms=30_000)",
    ),
    "Pull.recv": ("s = Pull(direct)", "s.recv()"),
    "Replier.recv": ("s = Replier(direct)", "s.recv()"),
    "Requester.recv": (
        "r = Replier(direct); s = Requester(direct, CF32); s.send(x)",
        "s.recv()",
    ),
    "Publisher.send": (
        "p = Publisher(via, CF32); relay.stall()",
        "while True: p.send(x)",
    ),
    "Publisher.send, large": (
        "p = Publisher(via, CF32); relay.stall()",
        "while True: p.send(big)",
    ),
    "Publisher.send_eos": (
        "p = Publisher(via, CF32); relay.stall()",
        "while True: p.send_eos()",
    ),
    "Publisher.flush": (
        "p = Publisher(via, CF32); relay.stall(); p.send(x)",
        "p.flush(timeout_ms=30_000)",
    ),
    "Publisher.drain": (
        "p = Publisher(via, CF32); relay.stall(); p.send(x)",
        "p.drain(timeout_ms=30_000)",
    ),
    "Push.send": (
        "p = Push(via, CF32); p.send(x); relay.stall()",
        "p.send(x)",
    ),
    "Push.send, large": (
        "p = Push(via, CF32); p.send(x); relay.stall()",
        "p.send(big)",
    ),
    "Push.send_eos": (
        "p = Push(via, CF32); relay.stall()",
        "p.send_eos()",
    ),
    "Push.delete_stream": (
        "p = Push(via, CF32); relay.stall()",
        "p.delete_stream()",
    ),
    "Requester.send": (
        "q = Replier(direct); s = Requester(via, CF32); relay.stall()",
        "s.send(x)",
    ),
    "Requester.send, large": (
        "q = Replier(direct); s = Requester(via, CF32); relay.stall()",
        "s.send(big)",
    ),
    "Replier.send, large": (
        "r = Replier(via, CF32); q = Requester(direct, CF32); time.sleep(0.3);"
        " q.send(x); r.recv(timeout_ms=5000); relay.stall()",
        "r.send(big)",
    ),
    "Replier.send": (
        "r = Replier(via, CF32); q = Requester(direct, CF32); time.sleep(0.3);"
        " q.send(x); r.recv(timeout_ms=5000); relay.stall()",
        "r.send(x)",
    ),
}

#: The methods of the stream classes that are not a case, and why not.
NEVER_WAITS = {
    "close": "gives a connection that hangs one second, and then warns",
    "ack": "at most 1,000 are out at once, and they fit in any socket",
    "reasm_stats": "reads counters",
}

#: Every file that sleeps, or waits for a socket, a file or a thread: a case
#: that shows Ctrl+C ends it, or why there is none.
SLEEPERS = {
    "native/inc/doppler/buffer/buffer.h": "F32Buffer.wait",
    "native/src/stream/stream_nats.c": "Subscriber.recv",
    "native/src/timing/timing_core.c": "SampleClock.pace",
    "native/src/wfm_reader/wfm_reader_core.c": "Reader.read_follow",
    "native/inc/doppler/dp_parallel.h": "no case: workers, which compute",
    "native/src/interrupt/interrupt_host.c": "F32Buffer.wait",
    "native/src/dp_interrupt.c": "no case: a closing console's last wait",
    "native/src/dp_tlm_capture/dp_tlm_capture_core.c": "no case: its disk",
    "native/src/wfm/wfm_data.c": (
        "no case: test_one_press_ends_wfmgen_waiting_for_data"
    ),
}

#: What sleeps or blocks, in C.
_SLEEP = re.compile(
    r"\b(dp_thread_sleep_us|dp_cond_wait\w*|dp_thread_join|nanosleep"
    r"|clock_nanosleep|usleep|Sleep|poll|WSAPoll|select|DP_SPIN_HINT"
    r"|natsSubscription_(NextMsg|Fetch)|natsConnection_Flush\w*)\s*\("
)


def _press(name: str, endpoint: str, path: Path) -> None:
    before, call = CASES[name]
    code = _BEFORE + before + _WAIT.replace("CALL", call)
    said, pressed = press_ctrl_c(code, endpoint, str(path))
    match = re.search(r"^KeyboardInterrupt (\S+)$", said, re.M)
    assert match, f"{name}: {said or 'it returned'}"
    assert float(match[1]) - pressed < LIMIT


_uses_broker = {
    name for name, case in CASES.items() if re.search("direct|via", str(case))
}


#: wfmgen waiting for data bits. The press reaches it and this program, which
#: only waits for it. It has two frames of its data by then.
_WFMGEN = """
import signal, subprocess, sys, time
from doppler.wfm import cli
signal.signal(signal.SIGINT, lambda *_: None)
out, stdin = sys.argv[1:]
if stdin == "a pipe":
    stdin = subprocess.PIPE
else:
    stdin = open("CONIN$", "r+b", 0) if sys.platform == "win32" else 0
p = subprocess.Popen(
    [cli._runnable(), "--type", "bits", "--modulation", "bpsk", "--sps", "8",
     "--data-from-file", "-", "--data-len", "16", "--fill", "01", "-o", out],
    stdin=stdin,
)
if p.stdin:
    p.stdin.write(b"doppl")
    p.stdin.flush()
print("WAITING", flush=True)
try:
    print("ended", p.wait(8), time.time(), flush=True)
finally:
    p.kill()
"""


@pytest.mark.parametrize("stdin", ["a pipe", "a terminal"])
def test_one_press_ends_wfmgen_waiting_for_data(stdin, tmp_path):
    out = tmp_path / "x.cf32"
    said, pressed = press_ctrl_c(_WFMGEN, str(out), stdin, after=1.0)
    match = re.search(r"^ended (\S+) (\S+)$", said, re.M)
    assert match, said
    # As when it is stopped while it writes: a short run is a good run.
    assert match[1] == "0", said
    assert float(match[2]) - pressed < LIMIT
    # The whole frames it had, and nothing of the one it had not.
    frames = 2 if stdin == "a pipe" else 0
    assert out.stat().st_size == frames * 16 * 8 * 8


@pytest.mark.skipif(sys.platform != "win32", reason="a Windows console's read")
def test_ctrl_c_after_typed_text_is_a_stop(tmp_path):
    """Its read ends as at the end of the data, before the stop is recorded.

    Taking it for the end let Windows end the program, in 21 of 30 runs.
    """
    command = [str(cli._runnable()), "--type", "bits", "--modulation", "bpsk"]
    command += ["--sps", "8", "--data-from-file", "-", "--data-len", "16"]
    command += ["--fill", "01", "-o", str(tmp_path / "x.cf32")]
    keys = [(0.5, b"abc"), (0.2, b"\x03")]
    assert [type_at_console(command, keys) for _ in range(8)] == [0] * 8


@pytest.fixture
def endpoint(request):
    if not nats_available():
        pytest.skip("no nats-server on 127.0.0.1:4222 (run `nats-server -js`)")
    ep = f"nats://127.0.0.1:4222/ctrlc{time.time_ns()}"
    return owns_work_queue(request, ep)


@pytest.mark.parametrize("name", sorted(set(CASES) - _uses_broker))
def test_one_press_ends_the_call(name, tmp_path):
    _press(name, "nats://127.0.0.1:4222/unused", tmp_path / "x.cf32")


@pytest.mark.parametrize("name", sorted(_uses_broker))
def test_one_press_ends_the_stream_call(name, endpoint, tmp_path):
    _press(name, endpoint, tmp_path / "unused")


def test_every_stream_call_is_a_case_or_says_why():
    classes = {
        n: c
        for n, c in vars(doppler.stream).items()
        if n in doppler.stream.__all__ and inspect.isclass(c)
    }
    assert len(classes) == 6
    tested = {name.split(",")[0] for name in CASES}
    missing = [
        f"{n}.{m}" if m else n
        for n, c in classes.items()
        for m in ["", *(m for m in vars(c) if not m.startswith("_"))]
        if (f"{n}.{m}" if m else n) not in tested and m not in NEVER_WAITS
    ]
    assert missing == []


def test_every_file_that_sleeps_is_a_case_or_says_why():
    root = repo_root()
    found = set()
    for path in [
        *(root / "native/src").rglob("*.c"),
        *(root / "native/inc").rglob("*.h"),
    ]:
        code = re.sub(
            r"/\*.*?\*/|//[^\n]*", "", path.read_text("utf-8"), flags=re.S
        )
        if path.name != "dp_thread.h" and _SLEEP.search(code):
            found.add(path.relative_to(root).as_posix())
    assert found == set(SLEEPERS)
    for case in SLEEPERS.values():
        assert case in CASES or case.startswith("no case: ")


@pytest.mark.parametrize("name", ["Reader.read_follow", "F32Buffer.wait"])
def test_one_press_ends_it_inside_interrupt_too(name, tmp_path, monkeypatch):
    """``Interrupt`` hears the press first, and Python still raises."""
    before, call = CASES[name]
    armed = "import signal; from doppler.interrupt import Interrupt"
    armed += "; it = Interrupt([signal.SIGINT]); it.__enter__(); "
    monkeypatch.setitem(CASES, name, (armed + before, call))
    _press(name, "nats://127.0.0.1:4222/unused", tmp_path / "x.cf32")


def test_a_stop_from_before_does_not_end_a_send(endpoint):
    """A program sends its last frames after it was told to stop."""
    x = np.ones(64, np.complex64)
    stop = Interrupt([])
    CF32 = doppler.stream.CF32
    try:
        with (
            doppler.stream.Publisher(endpoint, CF32) as p,
            doppler.stream.Push(endpoint, CF32) as q,
        ):
            stop.interrupt()
            p.send(x)
            p.flush()
            p.drain()
            q.send(x)
            assert stop.interrupted()
    finally:
        stop.resume()


#: The demo in both languages: nine jobs at full speed, which only Ctrl+C
#: ends. The jobs that need a server, and the one whose other half has to run.
_DEMO = repo_root() / "src/doppler/examples/ctrl_c_demo.py"
_OFFLINE = ("receivers", "stdout", "disk", "record", "follow")
_ONLINE = ("send", "receive", "request", "reply")
_PARTNER = {"follow": "record", "request": "reply"}


def _demo(face: str, mode: str) -> list[str]:
    if face == "Python":
        return [sys.executable, str(_DEMO), mode]
    exe = build_dir() / "native/examples/ctrl_c_demo"
    if sys.platform == "win32":
        exe = exe.with_suffix(".exe")
    if not exe.exists():
        pytest.skip("ctrl_c_demo not built (run `make build`)")
    return [str(exe), mode]


def _refusal(command: list[str], cwd: Path) -> str:
    """What the demo says when it ends by itself, which is with status 1."""
    r = subprocess.run(
        command,
        cwd=cwd,
        stdout=subprocess.DEVNULL,
        stderr=subprocess.PIPE,
        stdin=subprocess.DEVNULL,
        text=True,
        timeout=30,
    )
    assert r.returncode == 1, r.stderr
    assert "Traceback" not in r.stderr
    return r.stderr


# The endpoint and the files' names are the demo's own, and it takes the whole
# machine: one at a time, in the examples' serial pass.
@pytest.mark.examples
@pytest.mark.examples_wallclock
@pytest.mark.parametrize("mode", [*_OFFLINE, *_ONLINE])
@pytest.mark.parametrize("face", ["Python", "C"])
def test_one_press_ends_the_demo(face, mode, tmp_path):
    if mode in _ONLINE and not nats_available():
        pytest.skip("no nats-server on 127.0.0.1:4222 (run `nats-server -js`)")
    partner = None
    if mode in _PARTNER:
        partner = subprocess.Popen(
            _demo(face, _PARTNER[mode]),
            cwd=tmp_path,
            stdin=subprocess.DEVNULL,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
            **(own_console() if sys.platform == "win32" else {}),
        )
    try:
        if mode == "follow":
            recording = tmp_path / "ctrl_c_demo.cf32"
            for _ in range(200):
                if recording.exists() and recording.stat().st_size:
                    break
                time.sleep(0.05)
        elif partner:
            time.sleep(2.0)
        said, _, status = press_ctrl_c_at(
            _demo(face, mode),
            "Press Ctrl+C to exit.",
            after=1.0,
            cwd=tmp_path,
            drop_stdout=True,
        )
    finally:
        if partner:
            partner.kill()
            partner.wait()
    assert status == 0, said[-2000:]
    assert said.endswith("Stopped.\n")
    assert "Traceback" not in said
    if mode not in ("receivers", "receive", "reply"):
        assert "MSa/s" in said, "it had not begun"
    if mode == "disk":
        path = tmp_path / "ctrl_c_demo.blue"
        with Reader(path) as r:
            n = sum(len(x) for x in r.stream())
            assert r.num_samples == n > 0
        assert n % (1 << 17) == 0, "not whole blocks"
        # The samples are all of the file but its 512 byte header, and what
        # rounds the end up.
        assert 0 <= path.stat().st_size - 512 - 8 * n < 512


@pytest.mark.examples
@pytest.mark.examples_wallclock
@pytest.mark.parametrize("face", ["Python", "C"])
def test_the_demo_says_what_is_missing(face, tmp_path):
    said = _refusal(_demo(face, "follow"), tmp_path)
    assert "There is no recording yet: start `record` first." in said
    if nats_available():
        said = _refusal(_demo(face, "request"), tmp_path)
        assert "Nobody replies: start `reply` first." in said


@pytest.mark.examples
def test_the_demo_without_a_server(tmp_path):
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        port = s.getsockname()[1]
    copy = tmp_path / "demo.py"
    text = _DEMO.read_text("utf-8")
    assert ":4222" in text
    copy.write_text(text.replace(":4222", f":{port}"), "utf-8")
    for mode in _ONLINE:
        said = _refusal([sys.executable, str(copy), mode], tmp_path)
        assert len(said.strip().splitlines()) >= 2, said


@pytest.mark.examples
@pytest.mark.skipif(not os.path.exists("/dev/full"), reason="no /dev/full")
@pytest.mark.parametrize("mode", ["disk", "record", "stdout"])
@pytest.mark.parametrize("face", ["Python", "C"])
def test_the_demo_on_a_full_disk(face, mode, tmp_path):
    for name in ("ctrl_c_demo.blue", "ctrl_c_demo.cf32"):
        (tmp_path / name).symlink_to("/dev/full")
    with open("/dev/full", "wb") as full:
        r = subprocess.run(
            _demo(face, mode),
            cwd=tmp_path,
            stdin=subprocess.DEVNULL,
            stdout=full,
            stderr=subprocess.PIPE,
            text=True,
            timeout=30,
        )
    assert r.returncode == 1, r.stderr
    assert "Traceback" not in r.stderr
    assert re.search("disk is full|No space left on device", r.stderr)
