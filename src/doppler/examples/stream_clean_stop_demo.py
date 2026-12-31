"""Stop a sender and its receivers cleanly.

One program sends frames from its main thread while two threads block in
``recv()`` with no timeout. Ctrl+C has to end all three, and the three end
for different reasons:

- **the sender** sees the stop flag, sends end-of-stream, and drains, so its
  last frames reach the broker;
- **the listener** hears that end-of-stream: ``EOFError``, after the last
  frame;
- **the quiet one** listens where nobody sends, so no ending ever comes. The
  main thread closes its socket: ``RuntimeError``.

Ctrl+C raises ``KeyboardInterrupt`` in the main thread, and the listeners go
on. A stop from code sets a flag instead, and one detail of that is easy to
get wrong: the flag is the whole process's. While it is set, every ``recv()``
here raises ``KeyboardInterrupt`` at once, so a listener that quit on that
would miss the frames still coming and the ending. The sender clears the flag
before it sends the ending, and a listener that was interrupted goes back to
listening. (A program that only receives quits on it instead: see
``receiver.py``.)

Run it (needs a NATS broker on 127.0.0.1:4222, ``make nats-up``)::

    python -m doppler.examples.stream_clean_stop_demo      # stops by itself
    python -m doppler.examples.stream_clean_stop_demo 0    # until Ctrl+C

It checks that all three ended as above and that no frame was lost from the
end. Its C twin is ``native/examples/stream_clean_stop_demo.c``.
"""

from __future__ import annotations

import sys
import threading
import time

import numpy as np

from doppler.interrupt import Interrupt
from doppler.stream import CF32, Publisher, Subscriber

ENDING_WAIT_S = 5.0


class Listener(threading.Thread):
    """Receive until the stream ends or the socket is closed."""

    def __init__(self, endpoint: str) -> None:
        super().__init__()
        self.sub = Subscriber(endpoint)
        self.sequence: list[int] = []
        self.ending: Exception | None = None
        self.start()

    def run(self) -> None:
        while self.ending is None:
            try:
                _, header = self.sub.recv()  # blocks: no timeout
                self.sequence.append(header["sequence"])
            except KeyboardInterrupt:
                time.sleep(0.01)  # the sender clears the flag soon
            except (EOFError, RuntimeError) as why:
                self.ending = why


def main(limit: int = 500) -> None:
    """Send ``limit`` frames, or until Ctrl+C when it is 0, then stop."""
    # No signals: it only sets and reads the flag, for the stop from code.
    stop = Interrupt([])

    # Subjects of this run's own, so two runs cannot hear each other.
    base = f"nats://127.0.0.1:4222/clean-stop-py-{time.time_ns()}"
    frame = np.zeros(1024, dtype=np.complex64)
    sent = 0

    with Publisher(base, CF32) as pub:
        data = Listener(base)
        quiet = Listener(f"{base}-quiet")
        try:
            time.sleep(0.2)  # let the subscriptions reach the broker
            how = "stops by itself" if limit else "press Ctrl+C to stop"
            print(f"sending; {how}", flush=True)

            # 1. Send until somebody asks for a stop.
            try:
                while not stop.interrupted():
                    pub.send(frame, sample_rate=1e6)
                    sent += 1
                    if sent == limit:
                        stop.interrupt()
                    time.sleep(0.001)
            except KeyboardInterrupt:
                pass  # Ctrl+C

            # 2. The request has been taken. Clear it, or no recv() in this
            #    process can hear what comes next.
            stop.resume()

            # 3. Say that the stream is over, then wait until the broker has
            #    it all. In this order: a drained socket sends nothing more.
            pub.send_eos()
            pub.drain(5000)

            # 4. Give the listener time to hear it. PUB/SUB may lose any
            #    frame, the ending too, so this wait has a limit.
            data.join(ENDING_WAIT_S)
        finally:
            # 5. Close both sockets. The quiet listener ends here, and so
            #    would the other one had it missed its ending.
            data.sub.close()
            quiet.sub.close()
            data.join()
            quiet.join()

    print(f"sender:   {sent} frames, then end-of-stream")
    for name, who in (("listener:", data), ("quiet:   ", quiet)):
        print(f"{name} {len(who.sequence)} frames, ended by: {who.ending!r}")

    assert isinstance(data.ending, EOFError)
    assert isinstance(quiet.ending, RuntimeError)
    assert data.sequence, "no frame arrived"
    first, end = data.sequence[0], data.sequence[-1] + 1
    assert data.sequence == list(range(first, end)), "frames lost"
    # Ctrl+C can come between a send and its count: one more than counted.
    assert end in (sent, sent + 1), "the last frames were lost"
    print("OK")


if __name__ == "__main__":
    main(*map(int, sys.argv[1:2]))
