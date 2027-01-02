"""One Ctrl+C ends every call that waits, with ``KeyboardInterrupt`` (#4269).

Each case is a program on a terminal of its own, whose Ctrl+C is pressed once
while the call waits. It needs no ``Interrupt``: a program that never heard of
it is the normal case.

What waits is read from the library, not remembered: every method of the
``doppler.stream`` classes and of ``StreamSink`` is either a case here or named
in `NEVER_WAITS` with the reason, and so is every source file that sleeps or
blocks.
"""

from __future__ import annotations

import inspect
import os
import re
import signal
import socket
import subprocess
import sys
import time
from typing import TYPE_CHECKING

import numpy as np
import pytest

import doppler.buffer
import doppler.stream
import doppler.wfm
from doppler.interrupt import Interrupt
from doppler.tests._nats import nats_available, owns_work_queue
from doppler.tests._platform import (
    STOP_LIMIT_S,
    own_console,
    posix_only,
    press_ctrl_c,
    press_ctrl_c_at,
    stopped_after,
    type_at_console,
)
from doppler.tests._repo import build_dir, repo_root
from doppler.wfm import Reader, cli

if TYPE_CHECKING:
    from pathlib import Path

_BEFORE = """
import os, sys, time
import numpy as np
from doppler.stream import *
from doppler.wfm import Composer, Reader, SampleClock, Segment
from doppler.wfm import StreamSink, Writer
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

#: A connect gives up by itself after 2 s, and with a press pending that raises
#: KeyboardInterrupt too. One that the press ended is still under way.
_CONNECTING = """
print("gave up by itself" if relay.left() else "connecting", flush=True)
"""

#: A sink opens with the GIL held, so a relay in its own process would never
#: get to answer it.
_SINK = """
import subprocess
from doppler.tests import _relay
q = subprocess.Popen([sys.executable, _relay.__file__], text=True,
                     stdin=subprocess.PIPE, stdout=subprocess.PIPE)
s = StreamSink(direct.replace(":4222", ":" + q.stdout.readline().strip()))
print("stall", file=q.stdin, flush=True); q.stdout.readline()
"""

#: A named pipe whose reader has stopped reading.
_FROZEN = "os.mkfifo(path); fd = os.open(path, os.O_RDWR); "

#: Standard input is a pipe whose sender sent so many bytes, and is silent. A
#: pipe of Windows holds 4,096, and nobody reads before they are all in it.
_SILENT = "a, b = os.pipe(); os.dup2(a, 0); os.write(b, bytes({})); "

#: Standard input is a pipe from another program, which writes so many bytes
#: every so many seconds and does not hear the press. Nothing is ever missing
#: for long, so a call that asks for a stop only then goes on.
_SENDING = """
import subprocess
q = subprocess.Popen([sys.executable, "-c", '''
import os, signal, sys, time
signal.signal(signal.SIGINT, signal.SIG_IGN)
piece, pause = bytes(int(sys.argv[1])), float(sys.argv[2])
while True:
    try:
        os.write(1, piece)
    except OSError:
        break
    if pause:
        time.sleep(pause)
''', "{}", "{}"], stdout=subprocess.PIPE)
os.dup2(q.stdout.fileno(), 0)
q.stdout.close()
"""

#: The call that waits, by class and method: what comes before it, and it.
CASES: dict[str, tuple[str, str]] = {
    "Reader.read_follow": (
        "open(path, 'wb').close(); r = Reader(path, 'cf32')",
        "r.read_follow(1024)",
    ),
    "Reader, a pipe": (_SILENT.format(100), "Reader('-')"),
    "Reader.read, a pipe": (
        _SILENT.format(2400) + "r = Reader('-'); r.read(10)",
        "r.read(1000)",
    ),
    "Reader.read_follow, a pipe": (
        _SILENT.format(2400) + "r = Reader('-'); r.read(300)",
        "r.read_follow(1000)",
    ),
    "Reader, a pipe, steady": (_SENDING.format(1, 0.04), "Reader('-')"),
    "Reader.read, a pipe, steady": (
        _SENDING.format(8, 0.01) + "r = Reader('-')",
        "r.read(10_000_000)",
    ),
    "Reader.read, a pipe, no pause": (
        _SENDING.format(8, 0) + "r = Reader('-')",
        "r.read(50_000_000)",
    ),
    "Reader.read_follow, a pipe, steady": (
        _SENDING.format(8, 0.01) + "r = Reader('-')",
        "while True: r.read_follow(1000)",
    ),
    "Reader.read_follow, a pipe, no pause": (
        _SENDING.format(8, 0) + "r = Reader('-')",
        "while True: r.read_follow(1000)",
    ),
    "Writer": ("os.mkfifo(path)", "Writer(path, 1e6)"),
    "Writer.write": (_FROZEN + "w = Writer(path, 1e6)", "w.write(big)"),
    "Writer.write, loop": (
        _FROZEN + "w = Writer(path, 1e6)",
        "while True: w.write(x)",
    ),
    "Writer.write, with": (
        _FROZEN + "w = Writer(path, 1e6, file_type='csv')",
        "with w: w.write(big)",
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
    "Requester.recv, nobody replies": (
        "s = Requester(direct, CF32); s.send(x)",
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
    "StreamSink": (_NO_ANSWER, "StreamSink(via)"),
    "StreamSink.send": (
        _SINK,
        "while True: s.send(x, 1.0, 0.0)",
    ),
    "StreamSink.send_eos": (
        _SINK,
        "while True: s.send_eos()",
    ),
    "StreamSink.drain": (
        _SINK + "s.send(x, 1.0, 0.0)",
        "s.drain(timeout_ms=30_000)",
    ),
}

#: What the stream classes have that is not a case, and why not.
NEVER_WAITS = {
    "close": "gives a connection that hangs one second, and then warns",
    "ack": "at most 1,000 are out at once, and they fit in any socket",
    "reasm_stats": "reads counters",
    "track_clipping": "sets a flag",
    "clip_fraction": "reads counters",
    "peak_dbfs": "reads the peak",
    "clipped": "reads the peak",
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
    "native/src/app/console.c": "no case: test_console_app.c",
    "native/src/console/console_core.c": "no case: test_console_core.c",
    "native/src/console/console_term.c": "no case: test_console_core.c",
    "native/src/dp_interrupt.c": "no case: a closing console's last wait",
    "native/src/dp_tlm_capture/dp_tlm_capture_core.c": "no case: its disk",
    "native/src/wfm_writer/wfm_writer_core.c": "Writer.write",
    "native/inc/doppler/wfm/wfm_fd_private.h": "Reader.read, a pipe",
}

#: What sleeps or blocks, in C.
_SLEEP = re.compile(
    r"\b(dp_thread_sleep_us|dp_cond_wait\w*|dp_thread_join|nanosleep"
    r"|clock_nanosleep|usleep|Sleep|poll|WSAPoll|select|DP_SPIN_HINT"
    r"|natsSubscription_(NextMsg|Fetch)|natsConnection_Flush\w*)\s*\("
)


def _press(name: str, endpoint: str, path: Path) -> None:
    before, call = CASES[name]
    if "mkfifo" in before and sys.platform == "win32":
        pytest.skip("Windows has no mkfifo")
    code = _BEFORE + before + _WAIT.replace("CALL", call)
    if before == _NO_ANSWER:
        code += _CONNECTING
    said, pressed = press_ctrl_c(code, endpoint, str(path))
    match = re.search(r"^KeyboardInterrupt (\S+)$", said, re.M)
    assert match, f"{name}: {said or 'it returned'}"
    stopped_after(float(match[1]) - pressed)
    assert before != _NO_ANSWER or "\nconnecting" in said, said


_uses_broker = {
    name for name, case in CASES.items() if re.search("direct|via", str(case))
}


#: A publisher whose server has stopped reading, and what it still does in a
#: `finally` after the press. Another thread has filled the socket by then.
_FINALLY = (
    _BEFORE
    + """
import threading
p = Publisher(via, CF32)
x = np.ones(4096, np.complex64)
def fill():
    try:
        while True: p.send(x)
    except RuntimeError: pass
relay.stall()
try:
    with p:
        try:
            FILLED
            print("WAITING", flush=True)
            while True: PRESSED
        finally:
            for call in CALLS:
                try: call()
                except KeyboardInterrupt: pass
except KeyboardInterrupt:
    print("KeyboardInterrupt", time.time(), flush=True)
"""
)


@pytest.mark.parametrize(
    "calls",
    [
        # The buffer takes some, where the frame before them did not fit.
        "lambda: [p.send_eos() for _ in range(999)]",
        "lambda: p.flush(timeout_ms=30_000)",
        "lambda: p.drain(timeout_ms=30_000)",
        "lambda: [p.send_eos() for _ in range(999)], p.flush, p.drain",
    ],
    ids=["send_eos", "flush", "drain", "all three"],
)
@pytest.mark.parametrize("pressed_in", ["send", "python"])
def test_one_press_ends_the_finally_too(calls, pressed_in, endpoint, tmp_path):
    """The press is over when the `finally` begins: no flag, no signal. What
    it calls gets one second for the whole connection."""
    filled, pressed_at = {
        "send": ("", "p.send(x)"),
        "python": (
            "threading.Thread(target=fill).start()",
            "time.sleep(0.01)",
        ),
    }[pressed_in]
    code = _FINALLY.replace("CALLS", f"[{calls}]")
    code = code.replace("FILLED", filled).replace("PRESSED", pressed_at)
    said, pressed = press_ctrl_c(code, endpoint, str(tmp_path), after=1.0)
    match = re.search(r"^KeyboardInterrupt (\S+)$", said, re.M)
    assert match, said or "it returned"
    took = float(match[1]) - pressed
    stopped_after(took)
    if "," in calls:
        assert took < 3, "a second for each, not one for all"


def test_close_warns_of_a_flush_that_the_press_ended(endpoint, tmp_path):
    """nats.c is still at it, so this close is not the last and cannot tell."""
    code = _BEFORE + "p = Publisher(via, CF32); relay.stall(); p.send(x)"
    code += _WAIT.replace("CALL", "p.flush(timeout_ms=30_000)")
    code += "p.close()\n"
    said, _ = press_ctrl_c(code, endpoint, str(tmp_path))
    assert said.startswith("KeyboardInterrupt"), said
    assert "has not confirmed everything" in said, said


#: The press ends a send on a slow link, and the program goes on.
_CAUGHT = (
    _BEFORE
    + """
link = Relay(rate=40e3 if sys.platform == "win32" else 250e3)
p = Publisher(direct.replace(":4222", f":{link.port}"), CF32)
s = Subscriber(direct)
x = np.ones(4096, np.complex64)
sent = came = 0
print("WAITING", flush=True)
try:
    while True:
        p.send(x)
        sent += 1
except KeyboardInterrupt:
    pass
began = time.time()
p.close()
took = time.time() - began
try:
    while True:
        s.recv(timeout_ms=1000)
        came += 1
except TimeoutError:
    print("closed", took, sent, came, flush=True)
"""
)


@pytest.mark.skipif(
    sys.platform == "darwin",
    reason="a socket takes 340 kB at once there, whatever its buffer is set "
    "to, and close() cannot see them move",
)
def test_a_press_that_was_caught_leaves_close_its_time(endpoint, tmp_path):
    """The program has dealt with it, so this close waits while data moves:
    also while nats.c's own thread waits for room and holds the connection. On
    Linux that is until a third of the socket is free: seconds here, and the
    press comes early in them. Windows takes far less into a socket, so the
    link is slower there."""
    said, _ = press_ctrl_c(
        _CAUGHT, endpoint, str(tmp_path), after=0.3, limit=60
    )
    match = re.fullmatch(r"closed (\S+) (\d+) (\d+)\s*", said)
    assert match, said  # a warning is more than that line
    assert float(match[1]) > 1.5, "the link was faster than the limit"
    # The send that the press ended may have handed its frame over.
    assert int(match[3]) - int(match[2]) in (0, 1), "every frame arrived"


#: How each program below waits for the wfmgen it runs, as `p`.
_ENDED = f"""print("WAITING", flush=True)
try:
    print("ended", p.wait({STOP_LIMIT_S + 1}), time.time(), flush=True)
finally:
    p.kill()
"""

#: wfmgen waiting for data bits. The press reaches it and this program, which
#: only waits for it. It has two frames of its data by then.
_WFMGEN = (
    """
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
"""
    + _ENDED
)


@pytest.mark.parametrize("stdin", ["a pipe", "a terminal"])
def test_one_press_ends_wfmgen_waiting_for_data(stdin, tmp_path):
    out = tmp_path / "x.cf32"
    said, pressed = press_ctrl_c(_WFMGEN, str(out), stdin, after=1.0)
    match = re.search(r"^ended (\S+) (\S+)$", said, re.M)
    assert match, said
    # As when it is stopped while it writes: a short run is a good run.
    assert match[1] == "0", said
    stopped_after(float(match[2]) - pressed)
    # The whole frames it had, and nothing of the one it had not.
    frames = 2 if stdin == "a pipe" else 0
    assert out.stat().st_size == frames * 16 * 8 * 8


#: wfmgen whose data never stop coming: a byte now and then, which makes no
#: frame in time, or more than it can use.
_WFMGEN_FED = (
    """
import signal, subprocess, sys, threading, time
from doppler.wfm import cli
signal.signal(signal.SIGINT, lambda *_: None)
out, pause = sys.argv[1], float(sys.argv[2])
p = subprocess.Popen(
    [cli._runnable(), "--type", "bits", "--modulation", "bpsk", "--sps", "8",
     "--data-from-file", "-", "--data-len", "16384", "--fill", "01",
     "-o", out],
    stdin=subprocess.PIPE,
)
def feed():
    try:
        while True:
            p.stdin.write(b"d")
            p.stdin.flush()
            if pause:
                time.sleep(pause)
    except OSError:
        pass
threading.Thread(target=feed, daemon=True).start()
"""
    + _ENDED
)


@pytest.mark.parametrize("pause", ["0.01", "0"])
def test_one_press_ends_wfmgen_whose_data_keep_coming(pause, tmp_path):
    slow = pause != "0"
    out = tmp_path / "x.cf32" if slow else os.devnull
    said, pressed = press_ctrl_c(_WFMGEN_FED, str(out), pause, after=1.0)
    match = re.search(r"^ended (\S+) (\S+)$", said, re.M)
    assert match, said
    assert match[1] == "0", said
    stopped_after(float(match[2]) - pressed)
    if slow:
        assert out.stat().st_size == 0


#: wfmgen sending to a server that stops reading. It has no way to deliver its
#: last frames, and gives them a second.
_WFMGEN_STALLED = (
    """
import signal, subprocess, sys, time
from doppler.tests._relay import Relay
from doppler.wfm import cli
signal.signal(signal.SIGINT, lambda *_: None)
relay = Relay()
ep, when = sys.argv[1:]
if when == "connecting":
    relay.stalled.set()
command = [cli._runnable(), "--type", "tone", "--continuous"]
command += ["--realtime"] if when == "paced" else []
command += ["-o", ep.replace(":4222", f":{relay.port}")]
p = subprocess.Popen(command)
if when != "connecting":
    time.sleep(1.0)
    relay.stall()
"""
    + _ENDED
)


@pytest.mark.parametrize("when", ["unpaced", "paced", "connecting"])
def test_one_press_ends_wfmgen_sending_to_a_stalled_server(when, endpoint):
    said, pressed = press_ctrl_c(_WFMGEN_STALLED, endpoint, when, after=1.0)
    match = re.search(r"^ended (\S+) (\S+)$", said, re.M)
    assert match, said
    # 1: what it sent last, and its ending, did not arrive.
    assert match[1] == ("0" if when == "connecting" else "1"), said
    stopped_after(float(match[2]) - pressed)


@pytest.mark.skipif(sys.platform == "win32", reason="it sends a SIGINT")
def test_a_press_at_any_moment_leaves_a_whole_stream(endpoint):
    """wfmgen, unpaced, to a healthy server: status 0, and all of it arrives.

    About one press in three meets a send that waits for the socket, so 30
    of them do not miss it.
    """
    for i in range(30):
        ep = f"{endpoint}x{i}"
        command = [str(cli._runnable()), "--type", "tone", "--continuous"]
        with doppler.stream.Subscriber(ep) as sub:
            p = subprocess.Popen(
                [*command, "-o", ep], stderr=subprocess.PIPE, text=True
            )
            try:
                _, last = sub.recv(timeout_ms=10_000)
                time.sleep(0.003 * i)
                p.send_signal(signal.SIGINT)
                said = p.communicate(timeout=5)[1]
                assert (p.returncode, said) == (0, "")
                with pytest.raises(EOFError):
                    while True:
                        _, header = sub.recv(timeout_ms=2000)
                        assert header["sequence"] == last["sequence"] + 1
                        last = header
            finally:
                p.kill()


#: A child that a worker thread forked, as `multiprocessing` may: there that
#: thread is the main one, which Python raises on.
_FORKED = """
import os, threading, time
import doppler.buffer
def fork():
    child = os.fork()
    if child:
        os.waitpid(child, 0)
        ended.append(child)
        return
    b = doppler.buffer.F32Buffer(4096)
    print("WAITING", flush=True)
    try:
        b.wait(16)
    except KeyboardInterrupt:
        print("KeyboardInterrupt", flush=True)
    os._exit(0)
ended = []
threading.Thread(target=fork).start()
while not ended:  # the child loses its terminal if this ends first
    try:
        time.sleep(0.05)
    except KeyboardInterrupt:
        pass
"""


@pytest.mark.skipif(not hasattr(os, "fork"), reason="it has no fork()")
def test_one_press_ends_a_wait_in_a_forked_child():
    said, _ = press_ctrl_c(_FORKED)
    assert re.search("^KeyboardInterrupt$", said, re.M), said


@pytest.mark.skipif(not hasattr(os, "fork"), reason="it has no fork()")
def test_the_press_is_heard_where_this_run_ignores_it():
    """As ``nohup make test-python &`` in a script does, for all it starts."""
    before = signal.signal(signal.SIGINT, signal.SIG_IGN)
    try:
        said, _ = press_ctrl_c(_FORKED)
    finally:
        signal.signal(signal.SIGINT, before)
    assert re.search("^KeyboardInterrupt$", said, re.M), said


#: A program and its forked child that hear neither the press nor the end of
#: their terminal.
_DEAF = """
import os, signal, time
signal.signal(signal.SIGINT, signal.SIG_IGN)
signal.signal(signal.SIGHUP, signal.SIG_IGN)
if not os.fork():
    print("WAITING", flush=True)
time.sleep(60)
"""


@pytest.mark.skipif(not hasattr(os, "fork"), reason="it has no fork()")
def test_a_program_that_is_ended_leaves_no_child():
    """One that stays keeps the pipe open, and the run waits for it."""
    began = time.monotonic()
    said, _ = press_ctrl_c(_DEAF, limit=0.5)
    assert said == "still waiting"
    assert time.monotonic() - began < 30


#: wfmgen writing to a named pipe or to a pipe on stdout, whose reader this
#: program is, or is not.
_WFMGEN_FIFO = (
    """
import os, signal, subprocess, sys, threading, time
from doppler.wfm import cli
signal.signal(signal.SIGINT, lambda *_: None)
out, reader, to_stdout = sys.argv[1], sys.argv[2], sys.argv[3] == "stdout"
os.mkfifo(out)
fd = os.open(out, os.O_RDONLY | os.O_NONBLOCK) if reader != "none" else -1
if to_stdout:
    fd, stdout = os.pipe()
    os.set_blocking(fd, False)
p = subprocess.Popen(
    [cli._runnable(), "--type", "tone", "--fs", "1e6",
     "--count", "2000000000", "-o", "-" if to_stdout else out],
    stdout=stdout if to_stdout else None,
    stderr=subprocess.PIPE,
)
if to_stdout:
    os.close(stdout)
got = 0
def read_all():
    global got
    while True:
        try:
            n = len(os.read(fd, 16384))
        except BlockingIOError:
            n = -1
        if n == 0 and p.poll() is not None:
            return
        got += max(n, 0)
        time.sleep(0.01)
t = threading.Thread(target=read_all, daemon=True)
if reader == "slow":
    t.start()
"""
    + _ENDED
    + """
if reader == "slow":
    t.join(5)
print("got", got, flush=True)
print("said", p.stderr.read().decode().strip(), flush=True)
"""
)


@pytest.mark.skipif(sys.platform == "win32", reason="Windows has no mkfifo")
@pytest.mark.parametrize(
    ("reader", "status", "to"),
    [
        ("none", "0", "a named pipe"),
        ("frozen", "1", "a named pipe"),
        ("slow", "0", "a named pipe"),
        ("frozen", "1", "stdout"),
        ("slow", "0", "stdout"),
    ],
)
def test_one_press_ends_wfmgen_writing_to_a_pipe(reader, status, to, tmp_path):
    said, pressed = press_ctrl_c(
        _WFMGEN_FIFO, str(tmp_path / "x"), reader, to, after=1.0
    )
    match = re.search(r"^ended (\S+) (\S+)$", said, re.M)
    assert match, said
    assert match[1] == status, said
    stopped_after(float(match[2]) - pressed)
    # Cut short is said; a reader that is only slow gets whole blocks.
    assert ("cut short" in said) == (reader == "frozen"), said
    if reader == "slow":
        got = int(re.search(r"^got (\d+)$", said, re.M)[1])
        assert got > 0
        assert got % (4096 * 8) == 0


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


def test_a_program_that_never_says_it_is_ready_fails_its_test():
    """Not the whole run: a case stuck in its own setup once did."""
    stuck = "import time; print('stuck', flush=True); time.sleep(600)"
    with pytest.raises(AssertionError, match="it never waited: stuck"):
        press_ctrl_c_at([sys.executable, "-c", stuck], "ready", start=20.0)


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
    classes["StreamSink"] = doppler.wfm.StreamSink
    tested = {name.split(",")[0] for name in CASES}
    missing = [
        f"{n}.{m}" if m else n
        for n, c in classes.items()
        for m in ["", *(m for m in vars(c) if not m.startswith("_"))]
        if (f"{n}.{m}" if m else n) not in tested
        and (m or n) not in NEVER_WAITS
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


@pytest.mark.parametrize(
    "name", ["Reader.read_follow", "F32Buffer.wait", "Writer.write, with"]
)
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


#: Nine jobs at full speed, in both languages, which only Ctrl+C ends; those
#: that need a server; and those whose other half has to run.
_JOBS = repo_root() / "src/doppler/interrupt/tests/full_speed.py"
_OFFLINE = ("receivers", "stdout", "disk", "record", "follow")
_ONLINE = ("send", "receive", "request", "reply")
_PARTNER = {"follow": "record", "request": "reply"}


def _job(face: str, mode: str) -> list[str]:
    if face == "Python":
        return [sys.executable, str(_JOBS), mode]
    exe = build_dir() / "native/tests/full_speed"
    if sys.platform == "win32":
        exe = exe.with_suffix(".exe")
    if not exe.exists():
        pytest.skip("full_speed not built (run `make build`)")
    return [str(exe), mode]


def _refusal(command: list[str], cwd: Path) -> str:
    """What a job says when it ends by itself, which is with status 1."""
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


# The endpoint and the files' names are the programs' own, and each takes the
# whole machine: one at a time, in the examples' serial pass.
@pytest.mark.examples
@pytest.mark.examples_wallclock
@pytest.mark.parametrize("mode", [*_OFFLINE, *_ONLINE])
@pytest.mark.parametrize("face", ["Python", "C"])
def test_one_press_ends_the_job(face, mode, tmp_path):
    if mode in _ONLINE and not nats_available():
        pytest.skip("no nats-server on 127.0.0.1:4222 (run `nats-server -js`)")
    partner = None
    if mode in _PARTNER:
        partner = subprocess.Popen(
            _job(face, _PARTNER[mode]),
            cwd=tmp_path,
            stdin=subprocess.DEVNULL,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
            **(own_console() if sys.platform == "win32" else {}),
        )
    try:
        if mode == "follow":
            recording = tmp_path / "full_speed.cf32"
            for _ in range(200):
                if recording.exists() and recording.stat().st_size:
                    break
                time.sleep(0.05)
        elif partner:
            time.sleep(2.0)
        said, _, status = press_ctrl_c_at(
            _job(face, mode),
            "Press Ctrl+C to exit.",
            after=1.0,
            cwd=tmp_path,
            drop_stdout=True,
            # It begins a new file each second or so, which is empty at first.
            once=(tmp_path / "full_speed.blue") if mode == "disk" else None,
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
        path = tmp_path / "full_speed.blue"
        with Reader(path) as r:
            n = sum(len(x) for x in r.stream())
            # None at all if the press came just as a new file began.
            assert r.num_samples == n
        assert n % (1 << 17) == 0, "not whole blocks"
        # The samples are all of the file but its 512 byte header, and what
        # rounds the end up.
        assert 0 <= path.stat().st_size - 512 - 8 * n < 512


#: Runs a program and presses Ctrl+C on it at the first line that it runs
#: while it handles an OSError: a pipe that has lost its reader gives EPIPE,
#: and on Windows EINVAL too.
_PRESS_IN_THE_HANDLER = """
import runpy, signal, sys

def trace(frame, event, arg):
    if frame.f_code.co_filename != sys.argv[0]:
        return None
    if event == "line" and isinstance(sys.exc_info()[1], OSError):
        sys.settrace(None)
        signal.raise_signal(signal.SIGINT)
    return trace

del sys.argv[0]
sys.settrace(trace)
runpy.run_path(sys.argv[0], run_name="__main__")
"""


# One press reaches both ends of `stdout | cat`, and cat may go first.
@pytest.mark.examples
def test_the_job_when_the_press_ends_its_reader_first(tmp_path):
    job = subprocess.Popen(
        [sys.executable, "-c", _PRESS_IN_THE_HANDLER, str(_JOBS), "stdout"],
        cwd=tmp_path,
        stdin=subprocess.DEVNULL,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
        **(own_console() if sys.platform == "win32" else {}),
    )
    job.stdout.close()
    _, said = job.communicate(timeout=60)
    assert job.returncode == 0, said
    assert said.endswith("\nStopped.\n")
    assert "Traceback" not in said


# A write that a stop interrupts may have taken only a part of the block.
@pytest.mark.examples
@posix_only("Ctrl+Z, and then `fg`")
def test_the_job_loses_no_samples_when_it_is_suspended(tmp_path):
    job = subprocess.Popen(
        _job("Python", "stdout"),
        cwd=tmp_path,
        stdin=subprocess.DEVNULL,
        stdout=subprocess.PIPE,
        stderr=subprocess.DEVNULL,
    )
    try:
        got = job.stdout.read(1 << 20)
        for _ in range(5):
            time.sleep(0.1)  # the pipe is full again, in the middle of a block
            job.send_signal(signal.SIGSTOP)
            job.send_signal(signal.SIGCONT)
            got += job.stdout.read(1 << 22)
    finally:
        job.kill()
        job.wait()
        job.stdout.close()
    x = np.frombuffer(got, np.complex64)
    # A tone of 1000 samples a cycle: each sample is one step from the last.
    step = np.angle(x[1:] * np.conj(x[:-1])) * 1000 / (2 * np.pi)
    assert np.abs(step - 1).max() < 0.1


@pytest.mark.examples
@pytest.mark.parametrize("face", ["Python", "C"])
def test_the_job_when_its_reader_ends(face, tmp_path):
    job = subprocess.Popen(
        _job(face, "stdout"),
        cwd=tmp_path,
        stdin=subprocess.DEVNULL,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
    )
    job.stdout.buffer.read(1 << 20)
    job.stdout.close()
    _, said = job.communicate(timeout=60)
    status = job.returncode
    # In C on POSIX, SIGPIPE ends it, as it ends any program in a pipe.
    assert status == 0 or (face == "C" and status == -signal.SIGPIPE), said
    assert re.fullmatch(
        r"Press Ctrl\+C to exit\.\s+([\d.]+ MSa(/s)?\s*)*", said
    )


@pytest.mark.examples
@pytest.mark.examples_wallclock
@pytest.mark.parametrize("face", ["Python", "C"])
def test_the_job_says_what_is_missing(face, tmp_path):
    said = _refusal(_job(face, "follow"), tmp_path)
    assert "There is no recording yet: start `record` first." in said


@pytest.mark.examples
@pytest.mark.examples_wallclock
@pytest.mark.parametrize("face", ["Python", "C"])
def test_the_job_request_waits_for_a_reply(face, tmp_path):
    """It starts first, and it lives on when `reply` ends and comes back."""
    if not nats_available():
        pytest.skip("no nats-server on 127.0.0.1:4222 (run `nats-server -js`)")
    log = tmp_path / "said"

    def start(mode, err):
        return subprocess.Popen(
            _job(face, mode),
            cwd=tmp_path,
            stdin=subprocess.DEVNULL,
            stdout=subprocess.DEVNULL,
            stderr=err,
        )

    def says(text, since):
        for _ in range(1200):  # 60 s, for a slow machine
            said = log.read_bytes()[since:]
            assert asking.poll() is None, said
            if text in said:
                return
            time.sleep(0.05)
        pytest.fail(f"no {text!r} in {said[-300:]!r}")

    with log.open("wb") as err:
        asking = start("request", err)
        replying = None
        try:
            for _ in range(3):
                says(b"Waiting for `reply`.", log.stat().st_size)
                replying = start("reply", subprocess.DEVNULL)
                says(b"MSa/s", log.stat().st_size)
                replying.kill()
                replying.wait()
        finally:
            for job in filter(None, (asking, replying)):
                job.kill()
                job.wait()
    said, _, status = press_ctrl_c_at(
        _job(face, "request"),
        "Press Ctrl+C to exit.",
        after=2.0,
        cwd=tmp_path,
    )
    assert status == 0, said
    assert said.endswith("Waiting for `reply`.\nStopped.\n"), said


@pytest.mark.examples
def test_the_job_without_a_server(tmp_path):
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        port = s.getsockname()[1]
    copy = tmp_path / "job.py"
    text = _JOBS.read_text("utf-8")
    assert ":4222" in text
    copy.write_text(text.replace(":4222", f":{port}"), "utf-8")
    for mode in _ONLINE:
        said = _refusal([sys.executable, str(copy), mode], tmp_path)
        assert len(said.strip().splitlines()) >= 2, said


@pytest.mark.examples
@pytest.mark.skipif(not os.path.exists("/dev/full"), reason="no /dev/full")
@pytest.mark.parametrize("mode", ["disk", "record", "stdout"])
@pytest.mark.parametrize("face", ["Python", "C"])
def test_the_job_on_a_full_disk(face, mode, tmp_path):
    for name in ("full_speed.blue", "full_speed.cf32"):
        (tmp_path / name).symlink_to("/dev/full")
    with open("/dev/full", "wb") as full:
        r = subprocess.run(
            _job(face, mode),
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
