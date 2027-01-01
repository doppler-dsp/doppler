"""``Reader`` on a pipe (doppler#4308), in a program of its own.

The rules are pinned in C (``test_wfm_reader_core.c``, "From a pipe"). This is
what Python adds: a sender that is another process or another thread, and the
sentence a refusal gives. Ctrl+C is in ``interrupt/tests/test_ctrl_c.py``.
"""

from __future__ import annotations

import os
import struct
import subprocess
import sys
import threading

import numpy as np
import pytest

from doppler.wfm import Reader, Writer, write_blue_header

_N = 30_000


def _run(code: str, sent: bytes, *args: str) -> str:
    """Run ``code`` with ``sent`` arriving on its stdin in odd pieces."""
    p = subprocess.Popen(
        [sys.executable, "-c", code, *args],
        stdin=subprocess.PIPE,
        stdout=subprocess.PIPE,
        text=False,
        bufsize=0,
    )
    try:
        at, piece = 0, 1
        while at < len(sent):
            at += p.stdin.write(sent[at : at + piece])
            piece = piece * 7 % 8191 + 1
        out, _ = p.communicate(timeout=60)
    finally:
        p.kill()
    assert p.returncode == 0
    return out.decode().strip()


_READ = """
import sys
import numpy as np
from doppler.wfm import Reader
how, out = sys.argv[1:]
with Reader("-", sample_type="ci16") as r:
    if how == "read":
        parts = list(r.stream(block=7001))
        assert all(len(p) == 7001 for p in parts[:-1])
    else:
        parts = []
        while len(part := r.read_follow(7001)):
            parts.append(part)
    assert r.ending == "eof"
    np.save(out, np.concatenate(parts))
    print(r.file_type, r.num_samples)
"""


@pytest.mark.parametrize("how", ["read", "read_follow"])
@pytest.mark.parametrize("file_type", ["raw", "csv", "blue", "blue, no size"])
def test_a_pipe_gives_what_the_file_gives(file_type, how, tmp_path):
    name = file_type.split(",")[0]
    file, out = tmp_path / "x", tmp_path / "out.npy"
    x = np.exp(1j * np.arange(_N)).astype(np.complex64)
    with Writer(file, 1e6, file_type=name, sample_type="ci16") as w:
        w.write(x)
    sent = bytearray(file.read_bytes())
    if file_type.endswith("no size"):
        sent[40:48] = bytes(8)
    assert _run(_READ, bytes(sent), how, str(out)) == f"{name} {_N}"
    with Reader(file, sample_type="ci16") as r:
        assert np.array_equal(np.load(out), r.read(_N))


_THREAD = """
import os, threading
import numpy as np
from doppler.wfm import Reader
a, b = os.pipe()
os.dup2(a, 0)
x = np.arange(50_000).astype(np.complex64)
os.write(b, x[:64])
def send():
    data = memoryview(x[64:].tobytes())
    while data:
        data = data[os.write(b, data[:9973]):]
    os.close(b)
t = threading.Thread(target=send)
r = Reader("-")
t.start()
assert np.array_equal(r.read(50_000), x)
t.join()
print("read")
"""


def test_the_sender_may_be_a_thread_of_the_same_program():
    """``read()`` lets it run while it waits."""
    assert _run(_THREAD, b"") == "read"


_REFUSED = """
from doppler.wfm import Reader
r = Reader("-")
r.read(3)
for call in (
    r.reset,
    lambda: r.seek(0),
    lambda: r.seek_time(0.0),
    lambda: r.num_samples,
):
    try:
        call()
    except ValueError as e:
        assert "is a pipe" in str(e), e
    else:
        raise AssertionError("it was not refused")
assert r.position == 3
assert len(r.read(1000)) == 97
assert len(r.read(1)) == 0
assert (r.num_samples, r.trailing_bytes) == (100, 3)
print("refused")
"""


def test_what_a_pipe_cannot_do_is_refused_with_a_sentence():
    assert _run(_REFUSED, bytes(803)) == "refused"


def test_a_detached_blue_header_is_refused_with_a_sentence(tmp_path):
    file = tmp_path / "x.hdr"
    write_blue_header(file, 1e6, total=100)
    code = """
from doppler.wfm import Reader
try:
    Reader("-")
except ValueError as e:
    print(e)
"""
    assert "two files" in _run(code, file.read_bytes())


_BROKEN = """
import os, sys
from doppler.wfm import Reader
with Reader("-") as r:
    if sys.argv[1] == "error":
        os.dup2(os.open(os.devnull, os.O_WRONLY), 0)
    got = 0
    try:
        for block in r.stream(block=7, follow=sys.argv[2] == "follow"):
            got += len(block)
    except (OSError, ValueError) as e:
        print(got, r.ending, type(e).__name__, e)
"""


@pytest.mark.parametrize("how", ["read", "follow"])
def test_a_pipe_that_breaks_raises_after_the_samples(how):
    """Not the end: a caller of ``stream()`` never looks at ``ending``."""
    csv = b"0.5,0.25\n" * 100
    said = _run(_BROKEN, csv + b"half\n" + csv, "malformed", how)
    assert said.startswith("100 malformed ValueError after 100 samples")
    said = _run(_BROKEN, bytes(512), "error", how)
    assert said.startswith("64 error OSError after 64 samples")


def test_a_header_may_put_its_samples_far_away(tmp_path):
    """What lies between goes by, however much it is."""
    file = tmp_path / "x.hdr"
    write_blue_header(file, 1e6)
    h = bytearray(file.read_bytes()[:512])
    gap = 3_000_000
    h[12:16] = bytes(4)  # its samples follow: not detached
    h[32:40] = struct.pack("<d", 512 + gap)
    x = np.arange(100).astype(np.complex64)
    code = """
from doppler.wfm import Reader
with Reader("-", sample_type="cf32") as r:
    x = r.read(1000)
    print(r.file_type, len(x), int(x[0].real), int(x[-1].real))
"""
    sent = bytes(h) + bytes(gap) + x.tobytes()
    assert _run(code, sent) == "blue 100 0 99"


def test_a_directory_is_refused(tmp_path):
    with pytest.raises(ValueError, match="cannot open"):
        Reader(tmp_path)


@pytest.mark.skipif(sys.platform == "win32", reason="Windows has no mkfifo")
def test_a_named_pipe_has_its_vote_for_csv(tmp_path):
    """As a file called ``x.csv`` has, whose first line is a heading."""
    fifo = tmp_path / "x.csv"
    os.mkfifo(fifo)
    t = threading.Thread(target=fifo.write_text, args=("I,Q\n0.5,0.5\n",))
    t.start()
    # The open keeps the interpreter, so the sender opens its end first.
    fd = os.open(fifo, os.O_RDONLY | os.O_NONBLOCK)
    t.join()
    with Reader(fifo) as r:
        os.close(fd)
        assert r.file_type == "csv"
        with pytest.raises(ValueError, match="after 0 samples"):
            r.read(10)
