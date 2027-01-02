"""A TCP hop to the test broker that can stop reading from its client.

A real server in front of a client that must see it hang: everything passes
both ways until :meth:`Relay.stall`, and from then on nothing the client
writes is read. The bytes already sent stay in the sockets, as they do when a
server or the link to it freezes.
"""

from __future__ import annotations

import contextlib
import select
import signal
import socket
import sys
import threading
import time

from doppler.tests._nats import HOST, PORT

__all__ = ["Relay"]


class Relay:
    """Pass one client on to the broker on ``127.0.0.1:4222``.

    Its segments and window are small, so a few frames fill the socket.

    Parameters
    ----------
    rate : float, optional
        Bytes a second it reads from its client, as a slow link does. Its
        segments are of the usual size then, and the client's socket holds a
        megabyte or more. As fast as it can by default.
    rest : tuple of (int, float), optional
        After so many bytes, read nothing for so many seconds, once: a link
        that loses packets is as quiet, for TCP doubles its wait each time.

    Attributes
    ----------
    port : int
        Where the client connects, on ``127.0.0.1``.
    stalled : threading.Event
        Set while the client's bytes are left unread. Set it before the
        client connects and the client's greeting is never answered.
    """

    def __init__(
        self,
        rate: float | None = None,
        rest: tuple[int, float] | None = None,
    ) -> None:
        self.rate = rate
        self.rest = rest
        self.listener = socket.socket()
        self.listener.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 4096)
        # Windows sizes segments by itself.
        if rate is None and sys.platform != "win32":
            self.listener.setsockopt(
                socket.IPPROTO_TCP, socket.TCP_MAXSEG, 512
            )
        self.listener.bind((HOST, 0))
        self.listener.listen(1)
        self.port: int = self.listener.getsockname()[1]
        self.stalled = threading.Event()  # asked to stop reading ...
        self.parked = threading.Event()  # ... and it has
        self.accepted = threading.Event()
        threading.Thread(target=self._run, daemon=True).start()

    def _run(self) -> None:
        client, _ = self.listener.accept()
        self.client = client
        self.accepted.set()
        broker = socket.create_connection((HOST, PORT))

        def back() -> None:
            with contextlib.suppress(OSError):  # one of the two has left
                while data := broker.recv(16384):
                    client.sendall(data)

        threading.Thread(target=back, daemon=True).start()
        passed = 0
        while True:
            if self.stalled.is_set():
                self.parked.set()
                time.sleep(0.01)
            elif select.select([client], [], [], 0.01)[0]:
                try:
                    data = client.recv(16384)
                except ConnectionResetError:  # it left with bytes unread
                    data = b""
                if not data:
                    break
                broker.sendall(data)
                passed += len(data)
                if self.rate:
                    time.sleep(len(data) / self.rate)
                if self.rest and passed > self.rest[0]:
                    time.sleep(self.rest[1])
                    self.rest = None
        broker.close()

    def left(self) -> bool:
        """Whether the client has closed its connection. Only once stalled."""
        self.accepted.wait(20)
        self.client.settimeout(0.1)
        try:
            while self.client.recv(16384):
                pass
        except socket.timeout:  # all it sent is read, and it is still there
            return False
        except ConnectionResetError:
            pass
        return True

    def stall(self) -> None:
        """Stop reading, and return once no read is still under way."""
        self.stalled.set()
        assert self.parked.wait(20)


if __name__ == "__main__":  # for a client that holds the GIL: say the port,
    signal.signal(signal.SIGINT, signal.SIG_IGN)
    relay = Relay()
    print(relay.port, flush=True)
    if sys.stdin.readline():  # stall when told to, and end with the client
        relay.stall()
        print("stalled", flush=True)
        sys.stdin.read()
