"""
doppler.specan.runner — the one loop that reads a source, for every display.

Reading never waits for a display. :class:`FrameLoop` calls
``engine.step(source)`` on its own thread and keeps only the newest frame;
the terminal and web displays look at it on their own schedule, and a frame
nobody drew is dropped. Drawing from the loop instead ties the read rate to
the display: one block per 30 fps frame is 0.123 MSa/s at full span, and a
faster live stream queues in the NATS client without limit.
"""

from __future__ import annotations

import queue
import sys
import threading
import time
from concurrent.futures import Future
from typing import TYPE_CHECKING, Any, NamedTuple

if TYPE_CHECKING:
    from collections.abc import Callable

    from doppler.specan.engine import SpecanEngine, SpectrumFrame
    from doppler.specan.source import Source

# How long the loop rests after an error, so one that repeats on every step
# does not spin.
_ERROR_PAUSE_S = 0.05


class Latest(NamedTuple):
    """The newest frame, and what was saved with it.

    Attributes
    ----------
    number : int
        0 before the first frame, then one more for each. A display that has
        already drawn a frame can tell by its number, and a jump of more
        than one is frames it never saw.
    frame : SpectrumFrame or None
    saved : object
        What ``on_frame`` returned for this frame.
    """

    number: int = 0
    frame: SpectrumFrame | None = None
    saved: Any = None


class FrameLoop:
    """
    Read a source on one thread, and keep the newest frame.

    That thread is the only one that touches the engine and the source while
    it runs. Displays read :attr:`latest` and change settings through
    :meth:`submit`, whose calls run between steps, in the order submitted.
    Running a retune during ``Specan.execute`` instead would change the
    sample count that call is using. What a display needs to know about the
    source, ``on_frame`` saves with the frame it belongs to.

    Parameters
    ----------
    engine : SpecanEngine
    source : Source
    interval : float
        Least time between the starts of two steps, in seconds. 0 does not
        wait, which is right for a live source: its ``read()`` blocks until
        samples arrive, and that sets the pace.
    on_frame : callable, optional
        Called on the loop's thread with each new frame, before the next
        step can change the source. What it returns becomes
        :attr:`Latest.saved`, in the same swap as the frame.
    on_error : callable, optional
        Called on the loop's thread with each exception a step or
        ``on_frame`` raises. The loop carries on, unless ``on_error`` itself
        raises: that ends it, as :meth:`request_stop` would.
    """

    def __init__(
        self,
        engine: SpecanEngine,
        source: Source,
        *,
        interval: float = 0.0,
        on_frame: Callable[[SpectrumFrame], Any] | None = None,
        on_error: Callable[[Exception], None] | None = None,
    ) -> None:
        self._engine = engine
        self._source = source
        self._interval = interval
        self._on_frame = on_frame
        self._on_error = on_error
        # Guards _latest, _error, and _stopping together with _calls: a call
        # is either queued before the stop, which cancels it, or refused.
        self._lock = threading.Lock()
        self._latest = Latest()
        self._error: str | None = None
        self._calls: queue.Queue[tuple[Future[Any], Callable[[], Any]]] = (
            queue.Queue()
        )
        self._stopping = threading.Event()
        self._thread = threading.Thread(
            target=self._run, name="specan-frames", daemon=True
        )

    @property
    def latest(self) -> Latest:
        """The newest frame, its number, and what was saved with it."""
        with self._lock:
            return self._latest

    @property
    def error(self) -> str | None:
        """The last step's error, or None once a later step made a frame."""
        with self._lock:
            return self._error

    @property
    def stopped(self) -> bool:
        """Whether the loop's thread has finished, or never started.

        Only then may the source and engine be closed: while the thread
        lives it may be inside ``source.read()``.
        """
        return not self._thread.is_alive()

    def submit(self, call: Callable[[], Any]) -> Future[Any]:
        """Run *call* on the loop's thread, between two steps.

        It waits for the step in progress, so on a quiet stream it can wait
        for the source's receive to time out.

        Returns
        -------
        Future
            *call*'s result, or the exception it raised. It always finishes
            once the loop is started or asked to stop. It is cancelled if
            the loop is asked to stop before *call* starts, and returned
            already cancelled after that.
        """
        future: Future[Any] = Future()
        with self._lock:
            refused = self._stopping.is_set()
            if not refused:
                self._calls.put((future, call))
        if refused:
            future.cancel()
        return future

    def start(self) -> None:
        """Start reading."""
        self._thread.start()

    def request_stop(self) -> None:
        """Ask the loop to stop, without waiting for it.

        This cancels every call that has not started, and :meth:`submit`
        refuses any more. It does not need the loop's thread, so it releases
        anyone waiting on a call even if that thread is stuck in a read.
        """
        waiting = []
        with self._lock:
            self._stopping.set()
            while (item := self._next_call()) is not None:
                waiting.append(item[0])
        # Outside the lock: cancelling runs the future's callbacks, and one
        # may call submit().
        for future in waiting:
            future.cancel()

    def stop(self, timeout_ms: int) -> bool:
        """:meth:`request_stop`, then wait a bounded time for the thread.

        Parameters
        ----------
        timeout_ms : int
            The source's receive timeout. The wait covers one receive, not a
            ``read()``, which loops until it has a whole block (forever at
            -1). Ending the read itself is #3489.

        Returns
        -------
        bool
            :attr:`stopped`: False means the thread is still reading.
        """
        self.request_stop()
        if self._thread.is_alive():
            self._thread.join(timeout=2 * max(timeout_ms, 0) / 1e3 + 1.0)
        return self.stopped

    def _run(self) -> None:
        try:
            self._read()
        finally:
            # However the loop ends, nobody is left waiting on it.
            self.request_stop()

    def _read(self) -> None:
        while not self._stopping.is_set():
            began = time.monotonic()
            self._apply()
            try:
                frame = self._engine.step(self._source)
                if frame is not None:
                    saved = self._on_frame(frame) if self._on_frame else None
                    with self._lock:
                        number = self._latest.number + 1
                        self._latest = Latest(number, frame, saved)
                        self._error = None
            except Exception as exc:
                # One bad block must not end the display, but a repeating
                # error is a real bug, so say what it was.
                with self._lock:
                    self._error = f"{type(exc).__name__}: {exc}"
                if self._on_error is not None:
                    self._on_error(exc)
                self._stopping.wait(_ERROR_PAUSE_S)
            if self._interval > 0:
                self._pause(self._interval - (time.monotonic() - began))

    def _next_call(self) -> tuple[Future[Any], Callable[[], Any]] | None:
        """Take the next waiting call, or None. Never waits for one."""
        # Not empty() then get(): the loop's thread and request_stop() both
        # take calls, so the one empty() saw could be gone by the get().
        try:
            return self._calls.get_nowait()
        except queue.Empty:
            return None

    def _apply(self) -> None:
        """Run every submitted call, in order."""
        while (item := self._next_call()) is not None:
            future, call = item
            if not future.set_running_or_notify_cancel():
                continue
            # BaseException, as ThreadPoolExecutor does: whatever the call
            # raises belongs to the caller waiting on it.
            try:
                result = call()
            except BaseException as exc:
                future.set_exception(exc)
            else:
                future.set_result(result)

    def _pause(self, seconds: float) -> None:
        """Wait out the rest of an interval, or until told to stop."""
        if seconds > 0:
            self._stopping.wait(seconds)


def close_if_stopped(
    stopped: bool, source: Source, engine: SpecanEngine
) -> None:
    """Close the source and engine, unless a loop may still be using them.

    Closing under a live read is the use-after-free of #2016. The process is
    exiting, so it can clean them up instead.
    """
    if stopped:
        source.close()
        engine.close()
    else:
        print(
            "doppler-specan: the DSP thread is still reading; leaving"
            " the source and engine open rather than closing them"
            " under it (#2016)",
            file=sys.stderr,
        )
