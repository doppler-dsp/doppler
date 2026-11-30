"""Reading never waits for a display, and a display never reads.

``doppler-specan --web`` used to read one block per frame it drew. That is
0.123 MSa/s at full span, so a 2.4 MSa/s stream queued in the NATS client
without limit and the page fell ever further behind.

Nothing here measures time. The pacing tests run the loop on this thread
with a fake clock, and the rest wait on events. A timeout only catches a
hang: it never decides whether working code passes. The one short wait is
for a step the test keeps stuck, which no wait could outlast.
"""

from __future__ import annotations

import asyncio
import contextlib
import json
import logging
import signal
import socket
import subprocess
import sys
import threading
import time
import urllib.request
from types import SimpleNamespace

import numpy as np
import pytest

from doppler.specan import runner
from doppler.specan.config import SpecanConfig
from doppler.specan.runner import FrameLoop, Latest
from doppler.specan.source import DemoSource, FileSource, Source
from doppler.specan.tests._server_proc import (
    free_port,
    log_tail,
    wait_for_state,
)

HANG_S = 60.0
# As stop()'s timeout. It waits twice this, and returns once the loop ends.
HANG_MS = int(HANG_S * 1e3)


def _frame(k: int) -> SimpleNamespace:
    return SimpleNamespace(
        fft_size=1,
        fs_out=1.0,
        center_freq=float(k),
        span=10.0 * k,
        rbw=1.0,
        db=[0.0],
        peaks=[],
    )


class _Source(Source):
    def __init__(self, live: bool = True) -> None:
        self.live = live
        self.closed = False

    def read(self, n):
        return np.empty(0, np.complex64), 0.0, 0.0

    def close(self):
        self.closed = True


class _Engine:
    """An engine whose ``step`` is the test's own function."""

    def __init__(self, step) -> None:
        self.step = step
        self.closed = False
        self.calls: list[tuple[str, float]] = []

    def retune(self, center):
        self.calls.append(("retune", center))

    def zoom(self, span):
        self.calls.append(("zoom", span))

    def follow_source(self):
        self.calls.append(("follow", 0.0))

    def close(self):
        self.closed = True


class _BlockedStep:
    """A ``step`` that starts, then waits for the test to let it finish."""

    def __init__(self) -> None:
        self.entered = threading.Event()
        self.release = threading.Event()

    def __call__(self, source):
        self.entered.set()
        assert self.release.wait(HANG_S)
        return None


@pytest.fixture
def server():
    # The server needs fastapi; skip, not error, where it is not installed.
    return pytest.importorskip("doppler.specan.server")


# ── the loop ─────────────────────────────────────────────────────────────


def test_only_the_newest_frame_is_kept():
    loop = None

    def step(source):
        step.n += 1
        if step.n == 5:
            loop.request_stop()
        return _frame(step.n)

    step.n = 0
    loop = FrameLoop(_Engine(step), _Source())
    assert loop.latest == Latest(0, None, None)

    loop._run()

    assert loop.latest.number == 5
    assert loop.latest.frame.center_freq == 5.0


def test_an_error_is_reported_and_the_loop_carries_on():
    loop, errors, shown = None, [], []

    def step(source):
        step.n += 1
        shown.append(loop.error)
        if step.n == 1:
            raise ValueError("bad block")
        if step.n == 3:
            loop.request_stop()
        return _frame(step.n)

    step.n = 0
    loop = FrameLoop(_Engine(step), _Source(), on_error=errors.append)
    loop._run()

    assert [str(e) for e in errors] == ["bad block"]
    # Shown until a later step makes a frame, then cleared.
    assert shown == [None, "ValueError: bad block", None]
    assert loop.latest[0] == 2


def test_a_call_waits_for_the_step_and_calls_keep_their_order():
    step, ran = _BlockedStep(), []
    loop = FrameLoop(_Engine(step), _Source())
    loop.start()
    try:
        assert step.entered.wait(HANG_S)
        done = [loop.submit(lambda k=k: ran.append(k)) for k in range(20)]
        assert ran == []
        assert not any(f.done() for f in done)
        step.release.set()
        for f in done:
            f.result(HANG_S)
        assert ran == list(range(20))
    finally:
        step.release.set()
        assert loop.stop(HANG_MS)


def test_a_failed_call_raises_for_its_caller_and_not_in_the_loop():
    loop = FrameLoop(_Engine(lambda source: None), _Source())
    bad, good = loop.submit(lambda: 1 / 0), loop.submit(lambda: "applied")
    loop.start()
    try:
        assert good.result(HANG_S) == "applied"
        with pytest.raises(ZeroDivisionError):
            bad.result(HANG_S)
        assert loop.error is None
    finally:
        assert loop.stop(HANG_MS)


def test_a_stop_request_cancels_waiting_calls_while_a_step_is_stuck():
    step = _BlockedStep()
    loop = FrameLoop(_Engine(step), _Source())
    loop.start()
    try:
        assert step.entered.wait(HANG_S)
        waiting = loop.submit(lambda: None)
        loop.request_stop()
        assert waiting.cancelled()
        assert not loop.stopped  # still in its step, and not needed
        assert loop.submit(lambda: None).cancelled()
    finally:
        step.release.set()
        assert loop.stop(HANG_MS)


def test_a_call_after_the_loop_stopped_is_cancelled():
    loop = FrameLoop(_Engine(lambda source: None), _Source())
    loop.start()
    assert loop.stop(HANG_MS)
    assert loop.submit(lambda: None).cancelled()


def test_stopping_a_loop_that_never_started_cancels_its_calls():
    loop = FrameLoop(_Engine(lambda source: None), _Source())
    waiting = loop.submit(lambda: None)
    assert loop.stop(HANG_MS)
    assert waiting.cancelled()
    assert loop.submit(lambda: None).cancelled()


def test_a_loop_ended_by_its_error_callback_cancels_its_calls():
    waiting = []

    def step(source):
        # Submitted during the step, so it is still waiting when that ends.
        waiting.append(loop.submit(lambda: None))
        raise ValueError("bad block")

    def on_error(exc):
        raise RuntimeError("the callback failed too")

    loop = FrameLoop(_Engine(step), _Source(), on_error=on_error)
    with pytest.raises(RuntimeError, match="the callback failed too"):
        loop._run()
    assert [f.cancelled() for f in waiting] == [True]
    assert loop.submit(lambda: None).cancelled()


def test_a_cancelled_calls_callback_may_submit():
    # It runs inside request_stop(), so holding the lock there would hang.
    loop, late = FrameLoop(_Engine(lambda source: None), _Source()), []
    loop.submit(lambda: None).add_done_callback(
        lambda _: late.append(loop.submit(lambda: None))
    )
    stopping = threading.Thread(target=loop.request_stop, daemon=True)
    stopping.start()
    stopping.join(HANG_S)
    assert not stopping.is_alive(), "request_stop() deadlocked"
    assert [f.cancelled() for f in late] == [True]


def test_no_call_is_stranded_by_a_stop_at_the_same_time():
    # A race, so a pass proves little, but a failure is always real.
    for _ in range(50):
        loop = FrameLoop(_Engine(lambda source: None), _Source())
        loop.start()
        ready, calls = threading.Barrier(2), []

        def submit(loop=loop, ready=ready, calls=calls):
            ready.wait(HANG_S)
            calls.extend(loop.submit(lambda: None) for _ in range(50))

        submitting = threading.Thread(target=submit)
        submitting.start()
        ready.wait(HANG_S)
        assert loop.stop(HANG_MS)
        submitting.join(HANG_S)
        assert len(calls) == 50
        assert all(f.done() for f in calls)


def test_what_on_frame_returns_is_published_with_its_frame():
    loop, seen = None, []

    def step(source):
        step.n += 1
        seen.append(loop.latest)
        if step.n == 3:
            loop.request_stop()
        return _frame(step.n)

    step.n = 0
    loop = FrameLoop(
        _Engine(step), _Source(), on_frame=lambda f: f"saved {f.center_freq}"
    )
    loop._run()
    seen.append(loop.latest)
    assert [(n, f and f.center_freq, saved) for n, f, saved in seen] == [
        (0, None, None),
        (1, 1.0, "saved 1.0"),
        (2, 2.0, "saved 2.0"),
        (3, 3.0, "saved 3.0"),
    ]


# ── the web server ───────────────────────────────────────────────────────


def test_a_live_source_is_read_with_no_client_connected(server):
    drained, left = threading.Event(), list(range(500))

    def step(source):
        if left:
            return _frame(left.pop())
        drained.set()
        return None

    loop = server._make_loop(_Engine(step), _Source(live=True))
    loop.start()
    try:
        assert drained.wait(HANG_S), f"{len(left)} blocks were never read"
        assert loop.latest[0] == 500
    finally:
        assert loop.stop(HANG_MS)


def _pauses(server, monkeypatch, source) -> list[float]:
    """The pauses of a loop whose three steps each take 10 ms."""
    clock, pauses, loop = SimpleNamespace(now=100.0), [], None
    monkeypatch.setattr(
        runner, "time", SimpleNamespace(monotonic=lambda: clock.now)
    )

    def step(source):
        step.n += 1
        clock.now += 0.010
        if step.n == 3:
            loop.request_stop()
        return None

    step.n = 0
    loop = server._make_loop(_Engine(step), source)
    monkeypatch.setattr(loop, "_pause", pauses.append)
    loop._run()
    return pauses


def test_a_live_source_is_not_held_to_the_display_rate(server, monkeypatch):
    assert _pauses(server, monkeypatch, _Source(live=True)) == []


def test_a_source_that_can_wait_steps_once_per_display_frame(
    server, monkeypatch
):
    pauses = _pauses(server, monkeypatch, _Source(live=False))
    assert pauses == pytest.approx([1 / 30 - 0.010] * 3)


def test_which_sources_are_live():
    from doppler.specan.source import PullSource, SocketSource

    assert SocketSource.live and PullSource.live
    assert not DemoSource.live and not FileSource.live


class _Client:
    """A websocket that records the center of every frame it is sent."""

    def __init__(self) -> None:
        self.sent: asyncio.Queue[float] = asyncio.Queue()

    async def send_text(self, text):
        self.sent.put_nowait(json.loads(text)["center_freq"])


class _Latest:
    """Stands in for a loop: a newest frame, and a count of looks at it."""

    def __init__(self) -> None:
        self.value = Latest(1, _frame(1), [])
        self.looks = 0

    @property
    def latest(self):
        self.looks += 1
        return self.value


def test_every_client_gets_the_newest_frame_once_and_none_reads(
    server, monkeypatch
):
    def step(source):
        raise AssertionError("a client read the source")

    loop = _Latest()
    monkeypatch.setattr(server, "_loop", loop)
    monkeypatch.setattr(server, "_engine", _Engine(step))
    monkeypatch.setattr(server, "_source", _Source())
    monkeypatch.setattr(server, "_FRAME_DT", 0.0)

    async def looks(n: int) -> None:
        target = loop.looks + n
        while loop.looks < target:
            await asyncio.sleep(0)

    async def drive() -> list[list[float]]:
        clients = [_Client(), _Client()]
        tasks = [asyncio.create_task(server._send_frames(c)) for c in clients]
        try:
            await looks(20)
            # Frames 2 to 4 came and went between two looks.
            loop.value = Latest(5, _frame(5), [])
            await looks(20)
        finally:
            for t in tasks:
                t.cancel()
            await asyncio.gather(*tasks, return_exceptions=True)
        return [
            [c.sent.get_nowait() for _ in range(c.sent.qsize())]
            for c in clients
        ]

    sent = asyncio.run(asyncio.wait_for(drive(), HANG_S))
    assert sent == [[1.0, 5.0], [1.0, 5.0]]


def test_a_page_that_is_slow_to_receive_does_not_delay_another(
    server, monkeypatch
):
    loop = _Latest()
    monkeypatch.setattr(server, "_loop", loop)
    monkeypatch.setattr(server, "_FRAME_DT", 0.0)

    class _SlowClient(_Client):
        def __init__(self) -> None:
            super().__init__()
            self.blocked = asyncio.Event()

        async def send_text(self, text):
            self.blocked.set()
            await asyncio.Event().wait()  # never finishes this send

    async def drive() -> list[float]:
        slow, fast = _SlowClient(), _Client()
        tasks = [asyncio.create_task(server._send_frames(slow))]
        try:
            await slow.blocked.wait()
            tasks.append(asyncio.create_task(server._send_frames(fast)))
            got = [await fast.sent.get()]
            for k in (2, 3):
                loop.value = Latest(k, _frame(k), [])
                got.append(await fast.sent.get())
            return got
        finally:
            for t in tasks:
                t.cancel()
            await asyncio.gather(*tasks, return_exceptions=True)

    got = asyncio.run(asyncio.wait_for(drive(), HANG_S))
    assert got == [1.0, 2.0, 3.0]


def test_a_frame_and_state_carry_the_tones_of_their_own_step(
    server, monkeypatch
):
    """Not those of the step after it, whose read has moved the chirp."""
    moved, release, own = threading.Event(), threading.Event(), []

    class _Chirping(DemoSource):
        def read(self, n):
            block = super().read(n)  # moves the chirp first
            own.append(self.get_tones())
            if len(own) == 2:
                moved.set()
                assert release.wait(HANG_S)
            return block

    def step(source):
        source.read(64)
        return _frame(1)

    source = _Chirping(sample_rate=1e6, center_freq=0.0, tone_freq=1e5, seed=3)
    source.set_chirp(0.025)
    engine = _Engine(step)
    loop = server._make_loop(engine, source)
    monkeypatch.setattr(server, "_loop", loop)
    monkeypatch.setattr(server, "_engine", engine)
    monkeypatch.setattr(server, "_source", source)
    monkeypatch.setattr(server, "_cfg", SpecanConfig())
    monkeypatch.setattr(server, "_state", {})

    class _Page:
        def __init__(self) -> None:
            self.sent: asyncio.Queue[dict] = asyncio.Queue()

        async def send_text(self, text):
            self.sent.put_nowait(json.loads(text))

    async def drive() -> tuple[dict, dict]:
        page = _Page()
        sending = asyncio.create_task(server._send_frames(page))
        try:
            return await page.sent.get(), await server.get_state()
        finally:
            sending.cancel()
            await asyncio.gather(sending, return_exceptions=True)

    loop.start()
    try:
        # Stopped in the second step, after its chirp moved, with the first
        # step's frame still the newest.
        assert moved.wait(HANG_S)
        assert own[1] != own[0] == loop.latest.saved
        payload, state = asyncio.run(asyncio.wait_for(drive(), HANG_S))
        assert payload["tones"] == own[0]
        assert state["demo"]["tones"] == own[0]
    finally:
        release.set()
        assert loop.stop(HANG_MS)


def test_web_commands_wait_for_the_step_in_order(server, monkeypatch):
    step = _BlockedStep()
    engine, cfg = _Engine(step), SpecanConfig()
    loop = server._make_loop(engine, _Source())
    monkeypatch.setattr(server, "_loop", loop)
    monkeypatch.setattr(server, "_engine", engine)
    monkeypatch.setattr(server, "_source", _Source())
    monkeypatch.setattr(server, "_cfg", cfg)
    monkeypatch.setattr(server, "_state", {})

    class _Commands:
        def __init__(self) -> None:
            self.left = ['{"center": 1}', '{"span": 2}']
            self.taken = asyncio.Event()

        async def receive_text(self):
            if self.left:
                return self.left.pop(0)
            self.taken.set()
            await asyncio.Event().wait()

    async def drive() -> None:
        ws = _Commands()
        receiving = asyncio.create_task(server._recv_commands(ws))
        # Both were queued while the step was still running.
        await ws.taken.wait()
        tuned = asyncio.create_task(server.tune({"center": 3}))
        while loop._calls.qsize() < 3:
            await asyncio.sleep(0)
        assert engine.calls == []
        assert not tuned.done()
        step.release.set()
        assert await tuned == {"ok": True}
        # /tune answered, so /state already shows it.
        assert (await server.get_state())["center"] == 3.0
        receiving.cancel()
        await asyncio.gather(receiving, return_exceptions=True)

    loop.start()
    try:
        assert step.entered.wait(HANG_S)
        asyncio.run(asyncio.wait_for(drive(), HANG_S))
        assert engine.calls == [
            ("retune", 1.0),
            ("zoom", 2.0),
            ("retune", 3.0),
        ]
    finally:
        step.release.set()
        assert loop.stop(HANG_MS)


def test_tune_reports_a_change_that_fails(server, monkeypatch):
    engine = _Engine(lambda source: None)
    loop = server._make_loop(engine, _Source())
    monkeypatch.setattr(server, "_loop", loop)
    monkeypatch.setattr(server, "_engine", engine)
    monkeypatch.setattr(server, "_source", _Source())
    monkeypatch.setattr(server, "_cfg", SpecanConfig())
    monkeypatch.setattr(server, "_state", {})
    loop.start()
    try:
        with pytest.raises(ValueError, match="could not convert"):
            asyncio.run(
                asyncio.wait_for(
                    server.tune({"center": 7, "span": "x"}), HANG_S
                )
            )
        # The center was applied before the span failed, and /state says so.
        assert asyncio.run(server.get_state())["center"] == 7.0
    finally:
        assert loop.stop(HANG_MS)


def test_a_failed_websocket_command_is_logged_and_the_next_one_applied(
    server, monkeypatch, caplog
):
    engine = _Engine(lambda source: None)
    loop = server._make_loop(engine, _Source())
    monkeypatch.setattr(server, "_loop", loop)
    monkeypatch.setattr(server, "_engine", engine)
    monkeypatch.setattr(server, "_source", _Source())
    monkeypatch.setattr(server, "_cfg", SpecanConfig())
    monkeypatch.setattr(server, "_state", {})

    class _Commands:
        def __init__(self) -> None:
            self.left = ['{"span": "y"}', '{"center": 4}']
            self.taken = asyncio.Event()

        async def receive_text(self):
            if self.left:
                return self.left.pop(0)
            self.taken.set()
            await asyncio.Event().wait()

    async def drive() -> None:
        ws = _Commands()
        receiving = asyncio.create_task(server._recv_commands(ws))
        try:
            # Reached only if the failed command left the connection open.
            await ws.taken.wait()
            assert not receiving.done()
            # Runs after both commands, so both have been handled.
            await asyncio.wrap_future(loop.submit(lambda: None))
        finally:
            receiving.cancel()
            await asyncio.gather(receiving, return_exceptions=True)

    with caplog.at_level(logging.WARNING, logger=server.log.name):
        loop.start()
        try:
            asyncio.run(asyncio.wait_for(drive(), HANG_S))
        finally:
            assert loop.stop(HANG_MS)
    assert engine.calls == [("retune", 4.0)]
    assert caplog.text.count("specan command error: could not convert") == 1


def test_the_web_server_logs_a_step_error(server, caplog):
    logged = threading.Event()

    def step(source):
        if step.n:
            logged.set()  # the first step's error has been handled
            return None
        step.n += 1
        raise ValueError("bad block")

    step.n = 0
    loop = server._make_loop(_Engine(step), _Source())
    with caplog.at_level(logging.WARNING, logger=server.log.name):
        loop.start()
        try:
            assert logged.wait(HANG_S)
        finally:
            assert loop.stop(HANG_MS)
    assert "frame error: bad block" in caplog.text


def _logged(caplog) -> list[str]:
    return [r.getMessage() for r in caplog.records]


def test_a_new_error_is_logged_at_once_and_its_repeats_are_limited(
    server, caplog
):
    clock = SimpleNamespace(now=100.0)
    report = server._ErrorLog(clock=lambda: clock.now)
    a, b = "frame error: a", "frame error: b"

    with caplog.at_level(logging.WARNING, logger=server.log.name):
        report(ValueError("a"))
        assert _logged(caplog) == [a]  # the first, at once

        for _ in range(20):
            clock.now += 0.05
            report(ValueError("a"))
        assert _logged(caplog) == [a]  # its repeats are not

        report(ValueError("b"))
        assert _logged(caplog) == [a, b]  # a different one is, at once
        report(ValueError("a"))
        report(ValueError("b"))
        assert _logged(caplog) == [a, b]  # and alternating adds nothing

        # The same text from another type is a different error.
        report(KeyError("a"))
        assert len(_logged(caplog)) == 3

        clock.now = 100.0 + report.REPEAT_S
        report(ValueError("a"))
        assert _logged(caplog)[3:] == [a]  # still failing: said again


def test_errors_that_never_repeat_do_not_pile_up(server, caplog):
    clock = SimpleNamespace(now=0.0)
    report = server._ErrorLog(clock=lambda: clock.now)
    with caplog.at_level(logging.CRITICAL, logger=server.log.name):
        for k in range(500):
            clock.now += report.REPEAT_S / 10
            report(ValueError(k))
    assert len(report._logged) <= 10


def test_the_web_servers_loop_limits_repeated_errors(
    server, monkeypatch, caplog
):
    monkeypatch.setattr(server._ErrorLog, "REPEAT_S", float("inf"))
    monkeypatch.setattr(runner, "_ERROR_PAUSE_S", 0.0)
    texts = ["a", "a", "a", "b", "a", "b"]

    def step(source):
        text = texts.pop(0)
        if not texts:
            loop.request_stop()
        raise ValueError(text)

    loop = server._make_loop(_Engine(step), _Source())
    with caplog.at_level(logging.WARNING, logger=server.log.name):
        loop._run()
    assert _logged(caplog) == ["frame error: a", "frame error: b"]


@pytest.mark.parametrize("stuck", [False, True])
def test_the_web_server_never_closes_a_source_being_read(
    server, monkeypatch, capsys, stuck
):
    import uvicorn

    import doppler.specan.engine

    step, source = _BlockedStep(), _Source()
    engine = _Engine(step if stuck else lambda source: None)
    for name in ("_engine", "_source", "_cfg", "_loop"):
        monkeypatch.setattr(server, name, None)
    monkeypatch.setattr(server, "_state", {})
    monkeypatch.setattr(doppler.specan.source, "make_source", lambda _: source)
    monkeypatch.setattr(
        doppler.specan.engine, "SpecanEngine", lambda _: engine
    )

    def serve(self):
        self.started = True
        # "Serving" ends once the loop is inside its step.
        assert not stuck or step.entered.wait(HANG_S)

    monkeypatch.setattr(uvicorn.Server, "run", serve)
    # A short wait only for the step this test keeps stuck.
    cfg = SpecanConfig(timeout=0 if stuck else HANG_MS)
    try:
        server.main(open_browser=False, cfg=cfg)
        assert (source.closed, engine.closed) == (not stuck, not stuck)
        assert ("#2016" in capsys.readouterr().err) == stuck
    finally:
        step.release.set()  # let a stuck daemon thread finish


# A real server, for the tests that send it a real signal. Its read either
# works or, when stuck, never returns. It prints what it has reached, so a
# test waits for that instead of guessing how long it takes.
_CHILD = """
import sys, threading
import doppler.specan.engine
import doppler.specan.source
from doppler.specan import runner, server
from doppler.specan.config import SpecanConfig

port, stuck = int(sys.argv[1]), sys.argv[2] == "stuck"

class Source(doppler.specan.source.DemoSource):
    def read(self, n):
        if stuck:
            print("CHILD stuck in a read", flush=True)
            threading.Event().wait()
        return super().read(n)

    def close(self):
        print("CHILD source closed", flush=True)

class Engine(doppler.specan.engine.SpecanEngine):
    def close(self):
        super().close()
        print("CHILD engine closed", flush=True)

submit = runner.FrameLoop.submit

def announced(self, call):
    future = submit(self, call)
    print("CHILD command waiting", flush=True)
    return future

runner.FrameLoop.submit = announced
doppler.specan.engine.SpecanEngine = Engine
doppler.specan.source.make_source = lambda cfg: Source(
    sample_rate=1e6, center_freq=0.0, tone_freq=1e5, seed=3
)
server.main(
    port=port,
    open_browser=False,
    cfg=SpecanConfig(timeout=-1 if stuck else 2000),
)
print("CHILD main returned", flush=True)
"""


@contextlib.contextmanager
def _child_server(tmp_path, mode: str):
    port, log = free_port(), tmp_path / "child.log"
    with log.open("wb") as out:
        proc = subprocess.Popen(
            [sys.executable, "-c", _CHILD, str(port), mode],
            stdout=out,
            stderr=subprocess.STDOUT,
        )
    try:
        wait_for_state(f"http://127.0.0.1:{port}/state", proc, log)
        yield port, proc, log
    finally:
        proc.kill()
        proc.wait()


def _wait_for_line(log, proc, line: str) -> None:
    deadline = time.monotonic() + HANG_S
    while line not in log.read_text(encoding="utf-8", errors="replace"):
        assert proc.poll() is None, log_tail(log)
        assert time.monotonic() < deadline, log_tail(log)
        time.sleep(0.02)


_needs_signals = pytest.mark.skipif(
    sys.platform == "win32",
    reason="Windows cannot send one process SIGINT or SIGTERM",
)


@_needs_signals
@pytest.mark.parametrize("name", ["SIGINT", "SIGTERM"])
def test_one_signal_stops_the_server_while_tune_waits_on_a_stuck_read(
    server, tmp_path, name
):
    sig, replies = getattr(signal, name), []
    with _child_server(tmp_path, "stuck") as (port, proc, log):
        _wait_for_line(log, proc, "CHILD stuck in a read")

        def tune() -> None:
            request = urllib.request.Request(
                f"http://127.0.0.1:{port}/tune",
                data=b'{"center": 5}',
                headers={"Content-Type": "application/json"},
            )
            with urllib.request.urlopen(request, timeout=2 * HANG_S) as r:
                replies.append(json.loads(r.read()))

        tuning = threading.Thread(target=tune, daemon=True)
        tuning.start()
        _wait_for_line(log, proc, "CHILD command waiting")
        proc.send_signal(sig)  # once
        try:
            code = proc.wait(HANG_S)
        except subprocess.TimeoutExpired:
            pytest.fail(f"one {name} did not stop it:\n{log_tail(log)}")
        tuning.join(HANG_S)
        text = log.read_text(encoding="utf-8", errors="replace")

    assert replies == [
        {"ok": False, "error": "shutting down: change not applied"}
    ]
    # SIGINT is an ordinary exit. SIGTERM still ends it as SIGTERM would.
    assert code == (0 if sig == signal.SIGINT else -sig), text
    assert text.count("#2016") == 1
    assert "CHILD source closed" not in text, text
    assert "CHILD engine closed" not in text, text


@_needs_signals
def test_sigterm_closes_the_source_and_engine_once(server, tmp_path):
    with _child_server(tmp_path, "working") as (_, proc, log):
        proc.send_signal(signal.SIGTERM)
        code = proc.wait(HANG_S)
        text = log.read_text(encoding="utf-8", errors="replace")
    assert code == -signal.SIGTERM, text
    assert text.count("CHILD source closed") == 1, text
    assert text.count("CHILD engine closed") == 1, text
    # Closed before the signal was raised again, not by code after run().
    assert "CHILD main returned" not in text


@_needs_signals
def test_a_server_that_cannot_bind_still_closes_the_source(server, tmp_path):
    with socket.socket() as taken:
        taken.bind(("127.0.0.1", 0))
        taken.listen()
        port = taken.getsockname()[1]
        done = subprocess.run(
            [sys.executable, "-c", _CHILD, str(port), "working"],
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            timeout=2 * HANG_S,
            text=True,
        )
    assert done.returncode != 0, done.stdout
    assert done.stdout.count("CHILD source closed") == 1, done.stdout
    assert done.stdout.count("CHILD engine closed") == 1, done.stdout


# ── the terminal ─────────────────────────────────────────────────────────


def test_terminal_keys_wait_for_the_step_in_order():
    terminal = pytest.importorskip("doppler.specan.terminal")
    step = _BlockedStep()
    engine, cfg = _Engine(step), SpecanConfig(center=0.0, span=100.0)
    display = terminal.TerminalDisplay(engine, cfg, _Source())
    display._freq_step = 10.0
    display._loop.start()
    try:
        assert step.entered.wait(HANG_S)
        for key in ("ESC[C", "+", "r"):
            assert display._handle_key(key)
        assert engine.calls == []
        assert (cfg.center, cfg.span) == (0.0, 100.0)
        step.release.set()
        display._loop.submit(lambda: None).result(HANG_S)
        # "+" stops at the 1 kHz floor; "r" restores the 100 Hz it began at.
        assert engine.calls == [
            ("retune", 10.0),
            ("zoom", 1e3),
            ("zoom", 100.0),
            ("follow", 0.0),
        ]
    finally:
        step.release.set()
        assert display._loop.stop(HANG_MS)


def test_a_terminal_arrow_key_moves_a_tenth_of_the_newest_span():
    terminal = pytest.importorskip("doppler.specan.terminal")
    blocked = _BlockedStep()

    def step(source):
        if step.n:
            return blocked(source)
        step.n += 1
        return _frame(50)  # a 500 Hz span

    step.n = 0
    engine, cfg = _Engine(step), SpecanConfig(center=0.0)
    display = terminal.TerminalDisplay(engine, cfg, _Source())
    display._loop.start()
    try:
        assert blocked.entered.wait(HANG_S)  # so the first frame is in
        display._handle_key("ESC[C")
        done = display._loop.submit(lambda: None)
        blocked.release.set()
        done.result(HANG_S)
        assert engine.calls == [("retune", 50.0)]
    finally:
        blocked.release.set()
        assert display._loop.stop(HANG_MS)
