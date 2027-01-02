"""A ``Writer`` on a named pipe: its bytes, and what a stop leaves behind.

That Ctrl+C ends its wait is in ``doppler/interrupt/tests/test_ctrl_c.py``.
"""

from __future__ import annotations

import os
import subprocess
import sys
import threading
import time

import numpy as np
import pytest

from doppler.interrupt import Interrupt
from doppler.tests._platform import stopped_after
from doppler.wfm import Writer

pytestmark = pytest.mark.skipif(
    sys.platform == "win32", reason="Windows has no mkfifo"
)


@pytest.mark.parametrize("file_type", ["raw", "csv", "blue"])
def test_a_slow_reader_gets_the_bytes_a_file_gets(file_type, tmp_path):
    x = np.exp(1j * np.arange(60_000)).astype(np.complex64)
    pipe, file = tmp_path / "pipe", tmp_path / "file"
    os.mkfifo(pipe)
    got = []

    def read():
        with open(pipe, "rb", buffering=0) as f:
            while part := f.read(50_000):
                got.append(part)
                time.sleep(0.001)

    reader = threading.Thread(target=read)
    reader.start()
    for path in (pipe, file):
        with Writer(path, 1e6, file_type=file_type, total=len(x)) as w:
            for block in np.split(x, 3):
                assert w.write(block) == len(block)
            w.flush()
    reader.join()
    assert b"".join(got) == file.read_bytes()


def test_a_stop_that_raises_nothing_makes_close_say_so(tmp_path):
    """From code, or on SIGTERM: the write raises, and close() again."""
    pipe = tmp_path / "pipe"
    os.mkfifo(pipe)
    frozen = os.open(pipe, os.O_RDWR)
    stop = Interrupt([])
    try:
        w = Writer(pipe, 1e6)
        stop.interrupt()
        start = time.monotonic()
        x = np.zeros(100_000, np.complex64)
        for _ in range(2):  # the second goes nowhere: nothing behind a gap
            with pytest.raises(OSError, match="stopped before"):
                w.write(x)
        with pytest.raises(InterruptedError):
            w.flush()
        with pytest.raises(OSError, match="not complete"):
            w.close()
        stopped_after(time.monotonic() - start)
    finally:
        stop.resume()
        os.close(frozen)


def test_going_on_after_ctrl_c_makes_close_say_so(tmp_path):
    """The press is caught and the reader is back: the gap is still told."""
    pipe = tmp_path / "pipe"
    os.mkfifo(pipe)
    code = """
import os, signal, sys, threading
import numpy as np
from doppler.wfm import Writer
fd = os.open(sys.argv[1], os.O_RDWR)
x = np.zeros(100_000, np.complex64)
w = Writer(sys.argv[1], 1e6)
threading.Timer(0.2, os.kill, (os.getpid(), signal.SIGINT)).start()
try:
    w.write(x)
except KeyboardInterrupt:
    print("pressed")
os.read(fd, 1 << 20)
try:
    w.write(x[:8])
except OSError as e:
    print("short", type(e).__name__)
try:
    w.close()
except OSError:
    print("told")
"""
    run = subprocess.run(
        [sys.executable, "-c", code, pipe],
        capture_output=True,
        text=True,
        timeout=30,
    )
    assert run.stdout.split() == [
        "pressed",
        "short",
        "InterruptedError",
        "told",
    ], run.stderr


def test_a_stop_from_before_the_open_ends_it(tmp_path):
    """No reader will come: wfmgen, stopped while it reads its scene."""
    pipe = tmp_path / "pipe"
    os.mkfifo(pipe)
    stop = Interrupt([])
    stop.interrupt()
    try:
        with pytest.raises(OSError):
            Writer(pipe, 1e6)
    finally:
        stop.resume()


def test_a_write_lets_other_threads_run(tmp_path):
    pipe = tmp_path / "pipe"
    os.mkfifo(pipe)
    fd = os.open(pipe, os.O_RDWR)
    x = np.zeros(100_000, np.complex64)
    w = Writer(pipe, 1e6)
    t = threading.Thread(target=w.write, args=(x,))
    t.start()
    time.sleep(0.2)
    with pytest.raises(RuntimeError):  # one write at a time
        w.write(x)
    left = x.nbytes
    while left:
        left -= len(os.read(fd, left))
    t.join()
    w.close()
    os.close(fd)
