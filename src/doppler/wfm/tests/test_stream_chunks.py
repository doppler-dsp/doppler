"""``stream()``: the promises Reader and Composer both make.

`docs/design/chunked-stream.md` lists them. Both classes run the same tests,
over the same samples: a recording of the scene, and the scene itself.
"""

from __future__ import annotations

import gc
import itertools
import os
import signal
import subprocess
import sys
import textwrap
import threading
import time
import warnings
from pathlib import Path

import numpy as np
import pytest

from doppler.interrupt import Interrupt
from doppler.tests._platform import STOP_LIMIT_S, stopped_after
from doppler.wfm import Composer, Reader, Segment, Writer

DEFAULT = 65_536  # DP_STREAM_BLOCK
KINDS = ("reader", "composer")


def scene(n: int) -> Composer:
    return Composer(Segment("qpsk", sps=8, num_samples=n, seed=3))


def record(path: Path, x: np.ndarray, **kw) -> Path:
    with Writer(path, 1e6, **kw) as w:
        if len(x):
            w.write(x)
    return path


@pytest.fixture(params=KINDS)
def source(request, tmp_path):
    """Opens the `n` sample signal, as a recording or as a scene."""
    if request.param == "composer":
        return scene
    return lambda n: Reader(record(tmp_path / "x.cf32", scene(n).compose()))


def is_open(path: Path) -> bool:
    fds = Path("/proc/self/fd")
    if not fds.is_dir():
        pytest.skip("needs /proc to list the open files")
    return any(
        os.path.samefile(fd, path) for fd in fds.iterdir() if fd.exists()
    )


@pytest.mark.parametrize("n", [1, 1000, 4 * 251, 4 * 251 + 1])
@pytest.mark.parametrize("block", [1, 251, DEFAULT])
def test_every_sample_once_and_only_the_last_chunk_short(source, n, block):
    with source(n) as s:
        chunks = list(s.stream(block))
    assert np.array_equal(np.concatenate(chunks), scene(n).compose())
    assert [len(c) for c in chunks[:-1]] == [block] * (len(chunks) - 1)
    assert 0 < len(chunks[-1]) <= block


def test_the_default_chunk(source):
    with source(DEFAULT + 1) as s:
        assert [len(c) for c in s.stream()] == [DEFAULT, 1]


def test_no_samples_gives_no_chunks(tmp_path):
    empty = record(tmp_path / "empty.cf32", np.zeros(0, np.complex64))
    with Reader(empty) as r:
        assert list(r.stream()) == []


def test_it_goes_on_where_the_last_call_stopped(source):
    whole = scene(1000).compose()
    with source(1000) as s:
        one = s.read if isinstance(s, Reader) else s.execute
        got = [one(100)]
        for x in s.stream(300):
            got.append(x)
            break
        got += s.stream(300)
        assert np.array_equal(np.concatenate(got), whole)
        assert list(s.stream(300)) == []


def test_reset_goes_back_to_the_start(tmp_path):
    x = scene(1000).compose()
    with Reader(record(tmp_path / "x.cf32", x)) as r:
        list(r.stream())
        r.reset()
        assert np.array_equal(np.concatenate(list(r.stream(300))), x)


def test_a_chunk_is_not_used_again(source):
    with source(1000) as s:
        chunks = s.stream(300)
        first = next(chunks)
        copy = first.copy()
        list(chunks)
    assert np.array_equal(first, copy)


@pytest.mark.parametrize("block", [0, -1])
def test_a_block_below_one_is_refused(source, block):
    with source(10) as s, pytest.raises(ValueError, match="block must be > 0"):
        next(s.stream(block))


def test_a_closed_source_raises_and_does_not_end(source):
    with source(1000) as s:
        chunks = s.stream(300)
        next(chunks)
    for _ in range(2):
        with pytest.raises(RuntimeError, match="closed"):
            next(chunks)
    with pytest.raises(RuntimeError, match="closed"):
        next(s.stream(300))


def test_a_stream_keeps_its_source_alive(source):
    chunks = source(1000).stream(300)
    gc.collect()
    assert sum(map(len, chunks)) == 1000


@pytest.mark.parametrize("leave", ["end", "break", "error", "temporary"])
def test_no_file_is_left_open(tmp_path, leave):
    path = record(tmp_path / "x.cf32", scene(1000).compose())
    if leave == "temporary":
        assert sum(len(x) for x in Reader(path).stream(300)) == 1000
    else:
        try:
            with Reader(path) as r:
                for _ in r.stream(300):
                    assert is_open(path)
                    if leave == "break":
                        break
                    if leave == "error":
                        raise KeyError
        except KeyError:
            pass
    gc.collect()
    assert not is_open(path)


@pytest.mark.parametrize("name", ["count", "on_block"])
def test_what_a_loop_does_itself_is_not_an_argument(source, name):
    with source(10) as s, pytest.raises(TypeError, match=name):
        s.stream(**{name: None})


# In real time -------------------------------------------------------------


@pytest.mark.parametrize(
    ("rate", "size"), [(48_000, 4_800), (1e6, DEFAULT), (1e7, DEFAULT)]
)
def test_in_real_time_a_chunk_is_a_tenth_of_a_second(rate, size):
    with scene(2 * DEFAULT) as c:
        assert len(next(c.stream(realtime=rate))) == size


def test_a_given_block_wins_in_real_time():
    with scene(1000) as c:
        assert len(next(c.stream(300, realtime=48_000))) == 300


# Stopping -----------------------------------------------------------------

posix = pytest.mark.skipif(
    os.name == "nt", reason="os.kill() ends the process on Windows"
)


def seconds_to_stop(loop) -> float:
    """Press Ctrl-C while `loop` waits; the seconds until it comes out."""
    pressed = []

    def press():
        pressed.append(time.monotonic())
        os.kill(os.getpid(), signal.SIGINT)

    timer = threading.Timer(0.3, press)
    timer.start()
    try:
        with pytest.raises(KeyboardInterrupt):
            loop()
    finally:
        timer.join()
    return time.monotonic() - pressed[0]


@posix
def test_ctrl_c_ends_a_wait_for_real_time():
    with scene(10_000) as c:
        # One chunk that would take 20 s.
        loop = c.stream(10_000, realtime=500)
        stopped_after(seconds_to_stop(lambda: list(loop)))


@posix
def test_ctrl_c_ends_a_wait_for_a_writer_and_loses_nothing(tmp_path):
    x = scene(1000).compose()
    path = tmp_path / "x.cf32"
    with Writer(path, 1e6) as w, Reader(path) as r:
        w.write(x[:600])
        w.flush()
        got = []
        r.follow_timeout_ms = 5000  # so that a miss fails and does not hang
        stopped_after(
            seconds_to_stop(lambda: got.extend(r.stream(follow=True)))
        )
        assert r.ending == "interrupted"
        w.write(x[600:])
        w.flush()
        got += r.stream()
    assert np.array_equal(np.concatenate(got), x)


def test_a_stop_from_code_ends_the_loop_without_an_error(tmp_path):
    x = scene(1000).compose()
    path = tmp_path / "x.cf32"
    stop = Interrupt(np.array([], np.int32))
    with Writer(path, 1e6) as w, Reader(path) as r:
        w.write(x)
        w.flush()
        r.follow_timeout_ms = 5000
        timer = threading.Timer(0.3, stop.interrupt)
        timer.start()
        try:
            got = list(r.stream(follow=True))
        finally:
            timer.join()
            stop.resume()
        assert r.ending == "interrupted"
    assert np.array_equal(np.concatenate(got), x)


def test_a_stop_from_code_ends_a_paced_scene_that_never_ends():
    """And nothing comes out unpaced: the clock stops waiting at a stop."""
    fs = 1e4
    stop = Interrupt(np.array([], np.int32))
    timer = threading.Timer(0.3, stop.interrupt)
    segment = Segment("tone", fs=fs, num_samples=1000)
    with Composer(segment, continuous=True) as c:
        start = time.monotonic()
        timer.start()
        n = 0
        try:
            for x in c.stream(realtime=fs):
                n += len(x)
                if n > STOP_LIMIT_S * fs:
                    pytest.fail(f"it went on after the stop: {n} samples")
            took = time.monotonic() - start
            assert stop.interrupted()  # this, and not the scene's end
        finally:
            timer.join()
            stop.resume()
    stopped_after(took - 0.3)
    # One chunk over: a clock that ticks every 15.6 ms may read `took` short.
    assert 0 < n <= took * fs + segment.num_samples


@pytest.mark.parametrize(
    ("rate", "warns"), [(1.0, True), (9.0, True), (1e3, False), (1e6, False)]
)
def test_a_factor_in_place_of_a_rate_warns(rate, warns):
    """``realtime=1.0`` is one sample a second, which nobody wants."""
    with scene(10) as c, warnings.catch_warnings(record=True) as said:
        warnings.simplefilter("always")
        c.stream(realtime=rate)
    assert [w.category for w in said] == [RuntimeWarning] * warns
    assert all("sample rate" in str(w.message).lower() for w in said)


# A file that is still being written ---------------------------------------

WRITER = textwrap.dedent("""
    import sys, time
    path, sizes, end = sys.argv[1], sys.argv[2], sys.argv[3]
    data = open(path + ".whole", "rb").read()
    with open(path, "ab", buffering=0) as f:
        at = 0
        for n in map(int, sizes.split(",")):
            time.sleep(0.05)
            f.write(data[at:at + n])
            at += n
        time.sleep(0.05)
        f.write(data[at:])
        if end == "timeout":
            time.sleep(0.05)
""")


@pytest.mark.parametrize("block", [100, DEFAULT])
def test_following_a_writer_gives_every_sample_once(tmp_path, block):
    """Pieces below and above a chunk, two of them ending in half a sample."""
    x = scene(5000).compose()
    path = tmp_path / "x.cf32"
    Path(f"{path}.whole").write_bytes(x.tobytes())
    path.touch()
    cut = "8,44,4000,3,16001"
    with (
        subprocess.Popen(
            [sys.executable, "-c", WRITER, path, cut, "timeout"]
        ) as writer,
        Reader(path, "cf32") as r,
    ):
        r.follow_timeout_ms = 3000
        got = list(r.stream(block, follow=True))
        assert r.ending == "timeout"
    assert writer.returncode == 0
    assert np.array_equal(np.concatenate(got), x)
    assert all(0 < len(c) <= block for c in got)


def test_following_ends_when_the_writer_closes_a_blue_file(tmp_path):
    x = scene(5000).compose()
    path = tmp_path / "x.blue"
    w = Writer(path, 1e6, file_type="blue")
    w.write(x[:3000])
    w.flush()

    def finish():
        w.write(x[3000:])
        w.close()

    timer = threading.Timer(0.2, finish)
    timer.start()
    with Reader(path) as r:
        r.follow_timeout_ms = 5000
        got = list(r.stream(1000, follow=True))
        assert r.ending == "eof"
    timer.join()
    assert np.array_equal(np.concatenate(got), x)


def test_a_finished_recording_ends_without_follow(tmp_path):
    path = record(tmp_path / "x.cf32", scene(1000).compose())
    with Reader(path) as r:
        assert sum(map(len, itertools.islice(r.stream(300), 9))) == 1000
