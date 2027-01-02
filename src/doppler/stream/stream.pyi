# stream/stream.pyi — type stubs for the stream C extension.
from contextlib import AbstractContextManager
from typing import Any, Dict, Tuple
from numpy.typing import NDArray

# ---------------------------------------------------------------------------
# Sample-type constants
#
# These map to dp_sample_type_t values on the wire, and every one of them
# round-trips through both faces (send and recv decode).  The values are
# append-only so an older receiver keeps decoding what it already knew;
# 2 is absent because it was CF128, retired for being unreadable across
# architectures, and a retired value is never reused.
# ---------------------------------------------------------------------------

CI8: int
"""Complex int8 — interleaved ``int8_t`` I/Q (2 bytes/sample).

Each complex sample occupies two consecutive ``int8`` elements: element
2k is I, 2k+1 is Q.  For *n* complex samples the send functions expect a
C-contiguous ``numpy.int8`` array of length ``2*n``; recv returns the
same flat layout.

Wire value: the BLUE format code ``"CB"``, packed little-endian.

Examples
--------
>>> from doppler.stream import CI8
>>> bytes([CI8 & 0xFF, CI8 >> 8])
b'CB'

"""

CI16: int
"""Complex int16 — interleaved ``int16_t`` I/Q (4 bytes/sample).

Sent and received as a ``numpy.int16`` array of ``2*n`` interleaved
elements.  Wire value: the BLUE format code ``"CI"``.

Examples
--------
>>> from doppler.stream import CI16
>>> bytes([CI16 & 0xFF, CI16 >> 8])
b'CI'

"""

CI32: int
"""Complex int32 — interleaved ``int32_t`` I/Q (8 bytes/sample).

Sent and received as a ``numpy.int32`` array of ``2*n`` interleaved
elements.  Wire value: the BLUE format code ``"CL"``.

Examples
--------
>>> from doppler.stream import CI32
>>> bytes([CI32 & 0xFF, CI32 >> 8])
b'CL'

"""

CF32: int
"""Complex float32 — ``float _Complex`` (8 bytes/sample).

Sent and received as ``numpy.complex64``.  Wire value: the BLUE format
code ``"CF"``.

Examples
--------
>>> from doppler.stream import CF32
>>> bytes([CF32 & 0xFF, CF32 >> 8])
b'CF'

"""

CF64: int
"""Complex float64 — ``double _Complex`` (16 bytes/sample).

Sent and received as ``numpy.complex128``.  Default sample type for all
sender socket types.  Wire value: the BLUE format code ``"CD"``.

Examples
--------
>>> from doppler.stream import CF64
>>> bytes([CF64 & 0xFF, CF64 >> 8])
b'CD'

"""

TLM16: int
"""16-byte telemetry records (``dp_tlm_rec_t``) — a frame KIND, not a
sample format.

Telemetry is not a sample encoding, so it does not have a BLUE format
code and it does not sit alongside the five above on the wire: a frame
says ``kind = TLM16`` and leaves ``format`` at 0.  It reaches the API
through the same constructor argument because "what does this socket
publish" is one question to a caller, and the two vocabularies cannot
collide — a BLUE code is two ASCII characters packed into 16 bits, so
every one of them is at least 0x4200.

``Publisher(ep, TLM16).send(recs)`` publishes the structured array
``doppler.telemetry.Telemetry.read()`` returns, and ``Subscriber.recv()``
decodes it back into the same dtype ``[("n", "<u8"), ("value", "<f4"),
("probe", "<u2"), ("flags", "<u2")]``.  The C-side producer face is the
``dp_tlm_sink_*`` helper (``stream/tlm_sink.h``).  Publisher only.

Examples
--------
>>> from doppler.stream import TLM16
>>> TLM16
1

"""

WORK_QUEUE_MAX_ACK_PENDING: int
"""Unacked frames a :class:`Pull` may hold before the server stops.

Past this many frames delivered and not yet acked (:meth:`Pull.ack`), the
server hands out no NEW frames to the consumer, only redeliveries of the
pending ones, each an AckWait after the last. A consumer that never acks
therefore stalls at exactly this count.

``DP_WORK_QUEUE_MAX_ACK_PENDING`` in ``stream.h`` is the one declaration;
this is the same value.

Examples
--------
>>> from doppler.stream import WORK_QUEUE_MAX_ACK_PENDING
>>> WORK_QUEUE_MAX_ACK_PENDING
1000

"""


def mean_power(samples: NDArray[Any]) -> float:
    """Mean power of a complex sample block, normalised to full scale.

    ``mean(|x|**2)``, with the integer formats divided by their full
    scale first, so the answer means the same thing whatever the wire
    carried and ``10*log10()`` of it is dBFS in every case.

    This is the same ``dp_mean_power()`` the C examples call -- one
    implementation, so the Python and C receivers cannot report
    different numbers for one frame, and neither has to spell the loop
    out again.

    Parameters
    ----------
    samples : ndarray
        C-contiguous block: ``complex64``/``complex128`` for
        :data:`CF32`/:data:`CF64`, or ``int8``/``int16``/``int32``
        interleaved I/Q (length ``2*n``) for :data:`CI8`/:data:`CI16`/
        :data:`CI32`.

    Returns
    -------
    float
        Mean power, 0.0 for an empty block.

    Raises
    ------
    TypeError
        If the dtype is not one of the wire formats.
    ValueError
        If ``samples`` is not C-contiguous.

    Examples
    --------
    >>> import numpy as np
    >>> from doppler.stream import mean_power
    >>> mean_power(np.ones(4, dtype=np.complex64))
    1.0
    >>> round(mean_power(np.full(8, 16384, dtype=np.int16)), 4)
    0.5

    """
    ...


def format_name(code: int) -> str:
    """The name of a wire format code.

    The same ``dp_sample_type_str()`` the C face prints, so a Python
    receiver names a format exactly as the C one does rather than
    carrying a private code-to-name table.

    Parameters
    ----------
    code : int
        A wire format, e.g. :data:`CF64`.

    Returns
    -------
    str
        The format's name, or ``"UNKNOWN"`` for a code this build does
        not know.

    Examples
    --------
    >>> from doppler.stream import format_name, CF64, CI8
    >>> format_name(CF64), format_name(CI8)
    ('CF64', 'CI8')

    """
    ...


def get_timestamp_ns() -> int:
    """Current wall-clock time in nanoseconds since the UNIX epoch.

    Calls ``clock_gettime(CLOCK_REALTIME)`` in the C layer.  Useful for
    stamping outgoing frames when the caller does not supply its own
    ``timestamp_ns``, or for computing round-trip latency from the value
    returned in the received header dict.

    Returns
    -------
    int
        Non-negative nanosecond timestamp.  Guaranteed to be
        monotonically non-decreasing within a single process on any
        POSIX system that supports ``CLOCK_REALTIME``.

    Examples
    --------
    >>> from doppler.stream import get_timestamp_ns
    >>> t = get_timestamp_ns()
    >>> isinstance(t, int)
    True
    >>> t > 0
    True

    """
    ...


class Publisher:
    """NATS core PUB — one-to-many broadcast of signal frames.

    Wraps ``dp_pub_t``.  Each :meth:`send` call stages one
    ``[dp_header_t][raw data]`` buffer and publishes it to the
    endpoint's ``iq.<subject>.<type>`` NATS subject.  Multiple
    :class:`Subscriber` sockets can subscribe to the same subject;
    each subscriber receives every frame.  NATS core has no
    persistence or back-pressure: a slow subscriber simply misses
    frames published while it isn't reading.

    The endpoint identifies a subject on a NATS broker; both
    Publisher and Subscriber connect to the same ``nats-server`` (no
    bind/connect distinction — the broker mediates fan-out).

    Parameters
    ----------
    endpoint : str
        NATS endpoint, e.g. ``"nats://127.0.0.1:4222/iq"``
        (``host:port/subject``; the subject defaults to ``"default"``
        if omitted). Requires a running ``nats-server``.
    sample_type : int
        Wire encoding.  One of :data:`CI8`, :data:`CI16`,
        :data:`CI32`, :data:`CF32`, :data:`CF64` (default), or (on a
        :class:`Publisher`) :data:`TLM16`.  Raises :exc:`ValueError` for
        any other value.

    Raises
    ------
    ValueError
        If ``sample_type`` is not one of the three supported values.
    RuntimeError
        If ``nats-server`` isn't reachable at ``endpoint``.

    Examples
    --------
    Construct, use as a context manager, and verify the type:

    >>> from doppler.stream import Publisher, CF64
    >>> pub = Publisher("nats://127.0.0.1:4222/t19100", CF64)
    >>> type(pub).__name__
    'Publisher'
    >>> pub.close()

    Context-manager form (preferred — ensures close on exception):

    >>> with Publisher("nats://127.0.0.1:4222/t19101", CF64) as pub:
    ...     type(pub).__name__
    'Publisher'

    Full send round-trip with a :class:`Subscriber` (requires a live
    ``nats-server`` and a brief warm-up sleep so the subscription is
    established before the first publish):

    >>> import numpy as np, time                        # doctest: +SKIP
    >>> from doppler.stream import Subscriber           # doctest: +SKIP
    >>> pub = Publisher("nats://127.0.0.1:4222/iq", CF64)  # doctest: +SKIP
    >>> sub = Subscriber("nats://127.0.0.1:4222/iq")        # doctest: +SKIP
    >>> time.sleep(0.1)                                 # doctest: +SKIP
    >>> pub.send(np.array([1+2j, 3+4j],                # doctest: +SKIP
    ...          dtype=np.complex128),                  # doctest: +SKIP
    ...          sample_rate=int(1e6),                  # doctest: +SKIP
    ...          center_freq=int(2.4e9))                # doctest: +SKIP
    >>> samples, hdr = sub.recv(timeout_ms=2000)        # doctest: +SKIP
    >>> pub.close(); sub.close()                        # doctest: +SKIP
    """

    def __init__(self, endpoint: str, sample_type: int = ...) -> None:
        """Create a Publisher and connect to ``endpoint``'s NATS broker.

        Parameters
        ----------
        endpoint : str
            NATS endpoint, e.g. ``"nats://127.0.0.1:4222/iq"``.
        sample_type : int, optional
            Wire encoding: :data:`CI8`, :data:`CI16`, :data:`CI32`,
            :data:`CF32`, or :data:`CF64` (default).
        """
        ...

    def __enter__(self) -> "Publisher":
        """Return ``self`` for use as a context manager.

        Examples
        --------
        >>> from doppler.stream import Publisher, CF64
        >>> with Publisher("nats://127.0.0.1:4222/t19102", CF64) as pub:
        ...     type(pub).__name__
        'Publisher'

        """
        ...

    def __exit__(self, *args: object) -> None:
        """Call :meth:`close` on context-manager exit."""
        ...

    def send(
        self,
        samples: NDArray[Any],
        sample_rate: float = 0,
        center_freq: float = 0,
        timestamp_ns: int | None = None,
    ) -> None:
        """Broadcast one block of samples to all connected Subscribers.

        Constructs a ``dp_header_t`` with the supplied metadata (plus a
        per-socket monotonically increasing ``sequence`` number), stages
        one ``[header][raw sample bytes]`` buffer (NATS has no scatter/
        gather send, so header and data are copied into one contiguous
        buffer first), and publishes it.  The call releases the GIL
        while blocked in the underlying NATS client, so other Python
        threads can run concurrently.

        Parameters
        ----------
        samples : ndarray
            C-contiguous array whose dtype must match the socket's
            ``sample_type``: ``numpy.complex64`` for :data:`CF32`,
            ``numpy.complex128`` for :data:`CF64`, or ``numpy.int8`` /
            ``numpy.int16`` / ``numpy.int32`` for :data:`CI8` /
            :data:`CI16` / :data:`CI32` (interleaved I/Q, length
            ``2*n_samples``).
        sample_rate : float, optional
            Samples per second written into the header (default 0).
        center_freq : float, optional
            Centre frequency in Hz written into the header (default 0).
        timestamp_ns : int, optional
            UNIX nanoseconds to stamp on ``timestamp_ns`` instead of a
            fresh ``CLOCK_REALTIME`` read -- propagate an upstream
            message's own origin timestamp (or one derived from
            :class:`~doppler.wfm.SampleClock`) through this hop instead
            of overwriting it with "now" (default ``None``: auto-stamp).

        Raises
        ------
        TypeError
            If ``samples.dtype`` does not match the socket's
            ``sample_type``.
        ValueError
            If ``samples`` is not C-contiguous.
        RuntimeError
            If the publish fails (e.g. the broker connection dropped).

        Examples
        --------
        >>> from doppler.stream import Publisher, CF64  # doctest: +SKIP
        >>> import numpy as np, time                    # doctest: +SKIP
        >>> pub = Publisher("nats://127.0.0.1:4222/iq", CF64)  # doctest: +SKIP
        >>> pub.send(np.ones(4, dtype=np.complex128),   # doctest: +SKIP
        ...          sample_rate=int(48000),             # doctest: +SKIP
        ...          center_freq=int(433e6))             # doctest: +SKIP
        >>> pub.close()                                 # doctest: +SKIP
        """
        ...

    def drain(self, timeout_ms: int = 5000) -> None:
        """Shut down gracefully: stop new work, finish, flush, close.

        This **waits** for the connection to close, which is the part
        worth having: the underlying drain returns immediately and
        finishes in the background, so a process that exits when it
        returns abandons exactly the work the drain was for.

        Drain **last**, after you have stopped producing. It cannot be
        reversed, and a send issued while one is in progress races its
        phases -- it may slip through, or be refused. Because this waits,
        a single-threaded caller need not reason about that: afterwards a
        send raises ``RuntimeError`` deterministically.

        Against :meth:`flush`: flush asks whether the server has what you
        published and leaves the publisher usable; drain ends it. A
        drained shutdown needs no flush of its own -- the drain's final
        phase *is* that flush.

        Size ``timeout_ms`` to the slowest thing the drain waits for,
        with margin. doppler's receive is synchronous, so there is no
        handler to finish and the wait is dominated by flushing what is
        buffered; the default is generous for a link that is keeping up.

        Parameters
        ----------
        timeout_ms : int, optional
            How long to wait for the close (default 5000).

        Raises
        ------
        TimeoutError
            If the drain did not complete in the budget.
        RuntimeError
            If the publisher is already closed, or the drain failed.

        Examples
        --------
        >>> from doppler.stream import Publisher, CF64   # doctest: +SKIP
        >>> pub = Publisher("nats://127.0.0.1:4222/iq", CF64)  # doctest: +SKIP
        >>> pub.drain()      # stopped producing, so shut down  # doctest: +SKIP
        >>> pub.close()                                         # doctest: +SKIP

        """
        ...

    def send_eos(self) -> None:
        """Tell subscribers the stream has ended.

        A subscriber's :meth:`Subscriber.recv` raises :class:`EOFError`
        instead of waiting out a timeout -- which means only "nothing
        yet", and cannot be told from "nothing ever" without this.

        Send it **before** :meth:`drain`, not after: a drain cannot be
        reversed and refuses sends once it reaches its publish-flushing
        phase. The order is stop producing, ``send_eos()``, ``drain()``,
        ``close()``.

        Notes
        -----
        PUB/SUB is at-most-once, so this frame can be dropped like any
        other. It makes the common case end promptly, not reliably, and a
        subscriber that must not hang on a lost marker still needs a
        timeout. PUSH/PULL delivers it at-least-once, so handling it must
        be idempotent.

        Examples
        --------
        >>> from doppler.stream import Publisher, CF32
        >>> pub = Publisher("nats://127.0.0.1:4222/demo", CF32)  # doctest: +SKIP
        >>> pub.send_eos()                                        # doctest: +SKIP
        >>> pub.drain()                                           # doctest: +SKIP

        """
    def flush(self, timeout_ms: int = 2000) -> None:
        """Wait until the server has everything published so far.

        :meth:`send` hands the frame to the client and returns; the client
        writes it in the background, so "the send returned" is not "the
        server has it".  This waits for a round trip.

        You do **not** need it before :meth:`close`, which waits for the
        same answer.  Call this for a time limit of your own, or to ask
        the question without closing.

        Parameters
        ----------
        timeout_ms : int, optional
            How long to wait (default 2000).

        Raises
        ------
        TimeoutError
            If the budget ran out with data still buffered.
        RuntimeError
            If the publisher is closed, or the flush failed outright.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.stream import Publisher, CF64   # doctest: +SKIP
        >>> with Publisher("nats://127.0.0.1:4222/iq", CF64) as pub:
        ...     pub.send(np.zeros(8, dtype=np.complex128))  # doctest: +SKIP
        ...     pub.flush()                                 # doctest: +SKIP

        """
        ...

    def close(self) -> None:
        """Destroy the underlying NATS handle and release all resources.

        Calls ``dp_pub_destroy()``.  Safe to call multiple times —
        subsequent calls are no-ops.  After ``close()`` the object
        must not be used for sending.

        Waits until the server has everything that was sent, for as long
        as data is moving, however slow the link.  It gives up once
        nothing has moved for 1 s, and Ctrl+C ends it.  Called while
        Ctrl+C is ending the program, it has 1 s in all.

        Warns
        -----
        RuntimeWarning
            If the server has not confirmed everything that was sent.
            The socket is closed all the same, and the last of it may be
            lost.

        Examples
        --------
        >>> from doppler.stream import Publisher, CF64
        >>> pub = Publisher("nats://127.0.0.1:4222/t19103", CF64)
        >>> pub.close()
        >>> pub.close()  # idempotent — no error

        """
        ...


class Subscriber:
    """NATS core SUB — receives signal frames from one or more Publishers.

    Wraps ``dp_sub_t``.  Subscribes to the endpoint's ``iq.<subject>.>``
    NATS subject, so it receives every frame any :class:`Publisher` bound
    to that subject sends (fan-out: every Subscriber on the subject gets
    every frame).  There is no "connect to exactly one Publisher" concept
    — the broker mediates delivery by subject, not by socket.

    For load-balanced consumption (each frame delivered to exactly one
    of several workers, with durable redelivery) use :class:`Pull`
    instead, which is backed by NATS JetStream rather than NATS core.

    The recv path is zero-copy: the returned NumPy array's memory is
    owned by an internal ``dp_msg_t`` handle that points into the
    received NATS message; the buffer is freed only when the array
    (and all views of it) are garbage-collected.

    Parameters
    ----------
    endpoint : str
        NATS endpoint, e.g. ``"nats://127.0.0.1:4222/iq"``
        (``host:port/subject``; the subject defaults to ``"default"``
        if omitted). Requires a running ``nats-server``.

    Raises
    ------
    RuntimeError
        If ``nats-server`` isn't reachable at ``endpoint``.

    Examples
    --------
    >>> from doppler.stream import Subscriber
    >>> sub = Subscriber("nats://127.0.0.1:4222/t19104")
    >>> type(sub).__name__
    'Subscriber'
    >>> sub.close()

    Context-manager form:

    >>> with Subscriber("nats://127.0.0.1:4222/t19105") as sub:
    ...     type(sub).__name__
    'Subscriber'

    Receive one frame (requires a live :class:`Publisher`):

    >>> sub.recv(timeout_ms=500)            # doctest: +SKIP
    (array([1.+2.j, 3.+4.j]), {'sample_rate': 1000000.0, ...})
    """

    def __init__(self, endpoint: str) -> None:
        """Create a Subscriber socket and connect to ``endpoint``.

        Parameters
        ----------
        endpoint : str
            NATS endpoint, e.g.
            ``"nats://127.0.0.1:4222/iq"``.
        """
        ...

    def __enter__(self) -> "Subscriber":
        """Return ``self`` for use as a context manager.

        Examples
        --------
        >>> from doppler.stream import Subscriber
        >>> with Subscriber("nats://127.0.0.1:4222/t19106") as sub:
        ...     type(sub).__name__
        'Subscriber'

        """
        ...

    def __exit__(self, *args: object) -> None:
        """Call :meth:`close` on context-manager exit."""
        ...

    def recv(
        self, timeout_ms: int = -1
    ) -> Tuple[NDArray[Any], Dict[str, Any]]:
        """Receive one signal frame from the connected Publisher.

        Blocks until a frame arrives or the optional timeout expires.
        The returned NumPy array is a zero-copy view into the received
        NATS message buffer; the buffer is freed when the array is
        garbage-collected.

        Parameters
        ----------
        timeout_ms : int, optional
            Milliseconds to wait before raising :exc:`TimeoutError`.
            ``-1`` (default) blocks indefinitely; ``0`` returns
            immediately if no frame is available.

        Returns
        -------
        samples : ndarray
            Decoded sample data.  dtype follows the frame's own
            ``sample_type``: ``numpy.complex64`` / ``numpy.complex128``
            for :data:`CF32` / :data:`CF64`, or ``numpy.int8`` /
            ``numpy.int16`` / ``numpy.int32`` flat interleaved I/Q for
            :data:`CI8` / :data:`CI16` / :data:`CI32`.
        header : dict
            Decoded ``dp_header_t`` fields:

            ``sample_rate`` : float
                Samples per second as reported by the sender.
            ``center_freq`` : float
                Centre frequency in Hz as reported by the sender.
            ``timestamp_ns`` : int
                Frame timestamp (``CLOCK_REALTIME`` nanoseconds) set
                by the sender at the moment of the send call.
            ``sequence`` : int
                Monotonically increasing per-sender frame counter;
                gaps indicate dropped frames.
            ``num_samples`` : int
                Number of IQ samples in the frame (``len(samples)``
                for CF32/CF64; ``len(samples)//2`` for the interleaved
                integer types).
            ``format`` : int
                BLUE sample-format code, one of :data:`CI8`,
                :data:`CI16`, :data:`CI32`, :data:`CF32`, :data:`CF64`;
                0 for a frame that is not sample data.
            ``kind`` : int
                What the payload is: 0 sample data, 1 telemetry
                records (:data:`TLM16`), 2 end of stream.
            ``data_rep`` : str
                Byte order of the payload, ``"EEEI"`` (little-endian)
                or ``"IEEE"`` (big-endian).
            ``flags`` : int
                Bitwise OR of the ``DP_FLAG_*`` bits.
            ``payload_bytes`` : int
                Payload bytes in this message.
            ``version`` : int
                Wire revision the sender wrote.

        Raises
        ------
        TimeoutError
            If ``timeout_ms`` elapses before a frame arrives.
        RuntimeError
            If the underlying NATS recv fails for any other reason.

        Examples
        --------
        >>> from doppler.stream import Subscriber          # doctest: +SKIP
        >>> with Subscriber("nats://127.0.0.1:4222/iq") as sub:# doctest: +SKIP
        ...     samples, hdr = sub.recv(timeout_ms=1000)  # doctest: +SKIP
        ...     print(samples.dtype, hdr["sample_rate"])  # doctest: +SKIP
        """
        ...

    def reasm_stats(self) -> dict[str, int]:
        """What reassembling chunked frames has given up on this subscriber.

        A frame above the server's max_payload (1 MiB by default) arrives as
        chunks, and recv() rebuilds one frame at a time. A frame it can no
        longer complete is given up and counted here rather than hidden: the
        next frame still arrives intact. A frame recv() DOES return is
        complete and exact. The counts run from the subscriber's creation and
        are never reset. Read them from the thread that calls recv(): a recv()
        on another thread releases the GIL and updates them without a lock.

        Returns
        -------
        dict
            ``abandoned``: partial assemblies given up -- a count of
            assemblies, not of frames lost (a late joiner abandons a frame it
            never had). Given up when a chunk of a different frame arrives, or
            an unchunked frame of the same stream, or an end-of-stream, which
            under one publisher per subject prove the frame in progress lost a
            chunk. ``rejected``:
            chunks no frame could hold, dropped (off the chunk grid, out of
            range, or overlapping). ``mid_frame_timeouts``: receives that timed
            out with a frame part-assembled; the frame is kept, and the next
            recv() resumes it.

        Raises
        ------
        RuntimeError
            If the subscriber is closed.

        Examples
        --------
        >>> from doppler.stream import Subscriber
        >>> sub = Subscriber("nats://127.0.0.1:4222/t19124")
        >>> sub.reasm_stats()
        {'abandoned': 0, 'rejected': 0, 'mid_frame_timeouts': 0}
        >>> sub.close()

        """
        ...

    def close(self) -> None:
        """Destroy the underlying NATS handle and release all resources.

        Calls ``dp_sub_destroy()``.  Safe to call multiple times.

        Warns
        -----
        RuntimeWarning
            If the server has not confirmed everything that was sent.
            The socket is closed all the same, and the last of it may be
            lost.

        Examples
        --------
        >>> from doppler.stream import Subscriber
        >>> sub = Subscriber("nats://127.0.0.1:4222/t19107")
        >>> sub.close()
        >>> sub.close()  # idempotent — no error

        """
        ...


class Push:
    """NATS JetStream work-queue producer — durable pipeline sender.

    Wraps ``dp_push_t``.  Each :meth:`send` is a synchronous, server-
    acked JetStream publish: the frame is persisted (and replicated, on
    a clustered broker) before the call returns, so a producer crash
    never silently drops a frame.  Each persisted frame is later
    delivered to exactly one :class:`Pull` worker (competing-consumers
    distribution), unlike :class:`Publisher` which fans out to every
    Subscriber.

    Use the PUSH/PULL pattern when you have a pool of workers pulling
    from a shared, durable queue and want at-least-once delivery with
    redelivery on worker crash (see :meth:`Pull.ack`).

    Both ends address the same NATS work-queue subject; there is no
    bind/connect distinction (the broker mediates delivery).

    Parameters
    ----------
    endpoint : str
        NATS endpoint, e.g. ``"nats://127.0.0.1:4222/work"``.
    sample_type : int
        Wire encoding.  One of :data:`CI8`, :data:`CI16`,
        :data:`CI32`, :data:`CF32`, :data:`CF64` (default), or (on a
        :class:`Publisher`) :data:`TLM16`.  Raises :exc:`ValueError` for
        any other value.

    Raises
    ------
    ValueError
        If ``sample_type`` is not one of the three supported values.
    RuntimeError
        If ``nats-server`` isn't reachable at ``endpoint``.

    Examples
    --------
    >>> from doppler.stream import Push, CF64
    >>> push = Push("nats://127.0.0.1:4222/t19108", CF64)
    >>> type(push).__name__
    'Push'
    >>> push.close()

    Context-manager form:

    >>> with Push("nats://127.0.0.1:4222/t19109", CF64) as push:
    ...     type(push).__name__
    'Push'

    Round-trip with a :class:`Pull` worker (requires a live connection):

    >>> import numpy as np, time                        # doctest: +SKIP
    >>> from doppler.stream import Pull                 # doctest: +SKIP
    >>> push = Push("nats://127.0.0.1:4222/work", CF64)       # doctest: +SKIP
    >>> pull = Pull("nats://127.0.0.1:4222/work")             # doctest: +SKIP
    >>> time.sleep(0.05)                                # doctest: +SKIP
    >>> push.send(np.ones(4, dtype=np.complex128))      # doctest: +SKIP
    >>> samples, hdr = pull.recv(timeout_ms=2000)       # doctest: +SKIP
    >>> push.close(); pull.close()                      # doctest: +SKIP
    """

    def __init__(self, endpoint: str, sample_type: int = ...) -> None:
        """Create a Push socket and bind to ``endpoint``.

        Parameters
        ----------
        endpoint : str
            NATS endpoint, e.g. ``"nats://127.0.0.1:4222/work"``.
        sample_type : int, optional
            Wire encoding: :data:`CI8`, :data:`CI16`, :data:`CI32`,
            :data:`CF32`, or :data:`CF64` (default).
        """
        ...

    def __enter__(self) -> "Push":
        """Return ``self`` for use as a context manager.

        Examples
        --------
        >>> from doppler.stream import Push, CF64
        >>> with Push("nats://127.0.0.1:4222/t19110", CF64) as push:
        ...     type(push).__name__
        'Push'

        """
        ...

    def __exit__(self, *args: object) -> None:
        """Call :meth:`close` on context-manager exit."""
        ...

    def send(
        self,
        samples: NDArray[Any],
        sample_rate: float = 0,
        center_freq: float = 0,
        timestamp_ns: int | None = None,
    ) -> None:
        """Durably publish one block of samples to the work-queue.

        Blocks until the broker acks that the frame is persisted (and
        replicated, on a clustered broker) — not until a Pull worker is
        ready; the frame waits in the queue for the next available
        worker. Releases the GIL while blocked on the broker round trip.

        Parameters
        ----------
        samples : ndarray
            C-contiguous array whose dtype must match the socket's
            ``sample_type``: ``numpy.complex64`` for :data:`CF32`,
            ``numpy.complex128`` for :data:`CF64`, or ``numpy.int8`` /
            ``numpy.int16`` / ``numpy.int32`` for :data:`CI8` /
            :data:`CI16` / :data:`CI32` (interleaved I/Q, length
            ``2*n``).
        sample_rate : float, optional
            Samples per second written into the header (default 0).
        center_freq : float, optional
            Centre frequency in Hz written into the header (default 0).
        timestamp_ns : int, optional
            UNIX nanoseconds to stamp on ``timestamp_ns`` instead of a
            fresh ``CLOCK_REALTIME`` read -- propagate an upstream
            message's own origin timestamp through this hop instead of
            overwriting it with "now" (default ``None``: auto-stamp).

        Raises
        ------
        TypeError
            If ``samples.dtype`` does not match the socket's
            ``sample_type``.
        ValueError
            If ``samples`` is not C-contiguous.
        RuntimeError
            If the publish fails (e.g. the broker connection dropped).

        Examples
        --------
        >>> from doppler.stream import Push, Pull, CF64  # doctest: +SKIP
        >>> import numpy as np, time                     # doctest: +SKIP
        >>> push = Push("nats://127.0.0.1:4222/work", CF64)    # doctest: +SKIP
        >>> pull = Pull("nats://127.0.0.1:4222/work")          # doctest: +SKIP
        >>> time.sleep(0.05)                             # doctest: +SKIP
        >>> push.send(np.array([1+2j, 3+4j],            # doctest: +SKIP
        ...           dtype=np.complex128),              # doctest: +SKIP
        ...           sample_rate=int(48000))            # doctest: +SKIP
        >>> samples, hdr = pull.recv(timeout_ms=2000)   # doctest: +SKIP
        >>> push.close(); pull.close()                  # doctest: +SKIP
        """
        ...

    def delete_stream(self) -> None:
        """Destroy the work-queue stream backing this endpoint.

        Every frame still in the queue goes with it, acked or not.

        Administrative, and deliberately never automatic: a work queue is
        shared infrastructure and outliving any one producer is the
        feature, so closing a ``Push`` must not end it. Call this only
        when you own the queue's lifetime — a test that invented the
        subject, or a tool tearing down what it provisioned. A work queue
        drops a frame only when a consumer *acks* it, so frames nobody
        consumed are kept forever otherwise (doppler#1136).

        Only a ``Push`` provisions the stream, so a ``Pull`` cannot attach
        to the endpoint again until another ``Push`` re-creates it.

        Raises
        ------
        ValueError
            If the push is already closed.
        RuntimeError
            If the broker refuses; the message carries what it said.

        Examples
        --------
        >>> from doppler.stream import Push, CF64
        >>> push = Push("nats://127.0.0.1:4222/t19112", CF64)  # doctest: +SKIP
        >>> push.delete_stream()                               # doctest: +SKIP
        >>> push.close()                                       # doctest: +SKIP
        """
        ...

    def close(self) -> None:
        """Destroy the underlying NATS handle and release all resources.

        Calls ``dp_push_destroy()``.  Safe to call multiple times.

        Warns
        -----
        RuntimeWarning
            If the server has not confirmed everything that was sent.
            The socket is closed all the same, and the last of it may be
            lost.

        Examples
        --------
        >>> from doppler.stream import Push, CF64
        >>> push = Push("nats://127.0.0.1:4222/t19111", CF64)
        >>> push.close()
        >>> push.close()  # idempotent — no error

        """
        ...


class Pull:
    """NATS JetStream work-queue consumer — durable pipeline receiver.

    Wraps ``dp_pull_t``.  Consumes frames persisted by one or more
    :class:`Push` producers.  Multiple Pull workers can share the same
    durable consumer group; each frame is delivered to exactly one
    worker.  Call :meth:`ack` once a frame is fully processed — an
    un-acked frame is redelivered if the worker dies first.

    The recv path is zero-copy: see :class:`Subscriber` for the buffer
    lifetime semantics.

    Both ends address the same NATS work-queue subject; there is no
    bind/connect distinction (the broker mediates delivery).

    Parameters
    ----------
    endpoint : str
        NATS endpoint, e.g. ``"nats://127.0.0.1:4222/work"``. Requires
        a running ``nats-server -js`` (JetStream enabled).

    Raises
    ------
    RuntimeError
        If ``nats-server`` isn't reachable at ``endpoint``.

    Examples
    --------
    >>> from doppler.stream import Push, Pull, CF64
    >>> _ = Push("nats://127.0.0.1:4222/t19112", CF64)  # provisions the queue
    >>> pull = Pull("nats://127.0.0.1:4222/t19112")
    >>> type(pull).__name__
    'Pull'
    >>> pull.close()

    Context-manager form:

    >>> _ = Push("nats://127.0.0.1:4222/t19113", CF64)  # provisions the queue
    >>> with Pull("nats://127.0.0.1:4222/t19113") as pull:
    ...     type(pull).__name__
    'Pull'

    Receive one frame (requires a live :class:`Push`):

    >>> pull.recv(timeout_ms=500)             # doctest: +SKIP
    (array([1.+2.j, ...]), {'sample_rate': ..., ...})
    """

    def __init__(self, endpoint: str) -> None:
        """Create a Pull socket and connect to ``endpoint``.

        Parameters
        ----------
        endpoint : str
            NATS endpoint, e.g.
            ``"nats://127.0.0.1:4222/work"``.
        """
        ...

    def __enter__(self) -> "Pull":
        """Return ``self`` for use as a context manager.

        Examples
        --------
        >>> from doppler.stream import Push, Pull, CF64
        >>> _ = Push("nats://127.0.0.1:4222/t19114", CF64)  # provisions queue
        >>> with Pull("nats://127.0.0.1:4222/t19114") as pull:
        ...     type(pull).__name__
        'Pull'

        """
        ...

    def __exit__(self, *args: object) -> None:
        """Call :meth:`close` on context-manager exit."""
        ...

    def recv(
        self, timeout_ms: int = -1
    ) -> Tuple[NDArray[Any], Dict[str, Any]]:
        """Receive one signal frame from the connected Push socket.

        Blocks until a frame arrives or the optional timeout expires.
        The returned NumPy array is a zero-copy view into the received
        NATS message buffer; the buffer is freed when the array is
        garbage-collected.

        Parameters
        ----------
        timeout_ms : int, optional
            Milliseconds to wait before raising :exc:`TimeoutError`.
            ``-1`` (default) blocks indefinitely; ``0`` returns
            immediately if no frame is available.

        Returns
        -------
        samples : ndarray
            Decoded sample data.  dtype follows the frame's own
            ``sample_type``: ``numpy.complex64`` / ``numpy.complex128``
            for :data:`CF32` / :data:`CF64`, or ``numpy.int8`` /
            ``numpy.int16`` / ``numpy.int32`` flat interleaved I/Q for
            :data:`CI8` / :data:`CI16` / :data:`CI32`.
        header : dict
            Decoded ``dp_header_t`` fields — see
            :meth:`Subscriber.recv` for the full key list.

        Raises
        ------
        TimeoutError
            If ``timeout_ms`` elapses before a frame arrives.
        RuntimeError
            If the underlying NATS recv fails for any other reason.

        Examples
        --------
        >>> from doppler.stream import Pull             # doctest: +SKIP
        >>> with Pull("nats://127.0.0.1:4222/work") as pull:  # doctest: +SKIP
        ...     samples, hdr = pull.recv(timeout_ms=1000)# doctest: +SKIP
        ...     print(samples.dtype, hdr["num_samples"])# doctest: +SKIP
        """
        ...

    def ack(self, samples: NDArray[Any]) -> None:
        """Acknowledge a frame consumed from the JetStream work-queue.

        Delivery is at-least-once: a frame stays pending until acked
        and is redelivered to another worker if this one dies first.
        Pass the array returned by :meth:`recv` once it has been fully
        processed, then drop the array. Ack before :meth:`close`: once
        the Pull that received the frame is closed, nothing can be sent.

        A frame that did not come from a Pull -- a :class:`Subscriber`'s,
        say -- has nothing to acknowledge: its ack is a no-op that never
        raises, whether or not its receiver is closed.

        Parameters
        ----------
        samples : ndarray
            The samples array returned by :meth:`recv` (its buffer still
            alive — do not ack after the array is garbage-collected).

        Raises
        ------
        ValueError
            If ``samples`` is not an un-freed :meth:`recv` result, or if
            the Pull that received it is closed. Nothing is sent then,
            and the broker redelivers the frame.
        RuntimeError
            If the broker could not be told.

        Examples
        --------
        >>> from doppler.stream import Pull                 # doctest: +SKIP
        >>> pull = Pull("nats://localhost:4222/work")       # doctest: +SKIP
        >>> samples, hdr = pull.recv(timeout_ms=1000)       # doctest: +SKIP
        >>> pull.ack(samples)                               # doctest: +SKIP
        """
        ...

    def close(self) -> None:
        """Destroy the underlying NATS handle and release all resources.

        Calls ``dp_pull_destroy()``.  Safe to call multiple times.

        Warns
        -----
        RuntimeWarning
            If the server has not confirmed everything that was sent.
            The socket is closed all the same, and the last of it may be
            lost.

        Examples
        --------
        >>> from doppler.stream import Push, Pull, CF64
        >>> _ = Push("nats://127.0.0.1:4222/t19115", CF64)  # provisions queue
        >>> pull = Pull("nats://127.0.0.1:4222/t19115")
        >>> pull.close()
        >>> pull.close()  # idempotent — no error

        """
        ...


class Requester:
    """NATS request/reply — sends a request frame, then waits for a reply.

    Wraps ``dp_req_t``.  Built on a NATS request: :meth:`send` publishes
    to the endpoint's subject with a reply-to address (a dedicated
    inbox created for this Requester), and :meth:`recv` waits on that
    same inbox for the :class:`Replier`'s answer.  Use this pattern
    strictly alternating (send, then recv, then send again) — unlike
    ZMQ's REQ socket there is no enforced state machine, but calling
    ``recv`` before a matching ``send`` simply blocks/times out on an
    empty inbox rather than raising immediately.

    Complements :class:`Replier`.  Use this pattern for control-plane
    messages (tuning commands, metadata queries) or synchronous
    signal-frame RPC where one peer processes each frame and returns a
    result.

    Both ends address the same NATS subject; there is no bind/connect
    distinction (the broker mediates delivery via the reply-to inbox).

    Parameters
    ----------
    endpoint : str
        NATS endpoint, e.g. ``"nats://127.0.0.1:4222/ctrl"``.
    sample_type : int
        Wire encoding of frames *sent* by this socket.  One of
        :data:`CI8`, :data:`CI16`, :data:`CI32`, :data:`CF32`, or
        :data:`CF64` (default).  The
        reply frame's type is determined by the :class:`Replier`.

    Raises
    ------
    ValueError
        If ``sample_type`` is not one of the three supported values.
    RuntimeError
        If ``nats-server`` isn't reachable at ``endpoint``.

    Examples
    --------
    >>> from doppler.stream import Requester, CF64
    >>> req = Requester("nats://127.0.0.1:4222/t19116", CF64)
    >>> type(req).__name__
    'Requester'
    >>> req.close()

    Context-manager form:

    >>> with Requester("nats://127.0.0.1:4222/t19117", CF64) as req:
    ...     type(req).__name__
    'Requester'

    Full REQ/REP round-trip (requires a live :class:`Replier`):

    >>> import numpy as np, time                            # doctest: +SKIP
    >>> from doppler.stream import Replier                  # doctest: +SKIP
    >>> rep = Replier("nats://127.0.0.1:4222/ctrl", CF64)  # doctest: +SKIP
    >>> req = Requester("nats://127.0.0.1:4222/ctrl", CF64)  # doctest: +SKIP
    >>> time.sleep(0.05)                                    # doctest: +SKIP
    >>> req.send(np.ones(4, dtype=np.complex128),           # doctest: +SKIP
    ...          sample_rate=int(1e6))                      # doctest: +SKIP
    >>> request, hdr = rep.recv(timeout_ms=2000)            # doctest: +SKIP
    >>> rep.send(request)                                   # doctest: +SKIP
    >>> reply, hdr2 = req.recv(timeout_ms=2000)             # doctest: +SKIP
    >>> req.close(); rep.close()                            # doctest: +SKIP
    """

    def __init__(self, endpoint: str, sample_type: int = ...) -> None:
        """Create a Requester socket and connect to ``endpoint``.

        Parameters
        ----------
        endpoint : str
            NATS endpoint, e.g.
            ``"nats://127.0.0.1:4222/ctrl"``.
        sample_type : int, optional
            Wire encoding of frames sent by this socket:
            :data:`CI8`, :data:`CI16`, :data:`CI32`, :data:`CF32`, or
            :data:`CF64` (default).
        """
        ...

    def __enter__(self) -> "Requester":
        """Return ``self`` for use as a context manager.

        Examples
        --------
        >>> from doppler.stream import Requester, CF64
        >>> with Requester("nats://127.0.0.1:4222/t19118", CF64) as req:
        ...     type(req).__name__
        'Requester'

        """
        ...

    def __exit__(self, *args: object) -> None:
        """Call :meth:`close` on context-manager exit."""
        ...

    def send(
        self,
        samples: NDArray[Any],
        sample_rate: float = 0,
        center_freq: float = 0,
        timestamp_ns: int | None = None,
    ) -> None:
        """Publish a request frame with this Requester's reply-to inbox.

        Requests may be sent ahead once a :class:`Replier` runs, and
        :meth:`recv` gives their answers in the order they were sent.
        While nobody replies, one request can wait: the next ``send()``
        sends nothing and raises, until the first one's answer is there
        or a :meth:`recv` gave it up.

        Parameters
        ----------
        samples : ndarray
            C-contiguous array whose dtype must match the socket's
            ``sample_type``: ``numpy.complex64`` for :data:`CF32`,
            ``numpy.complex128`` for :data:`CF64`, or ``numpy.int8`` /
            ``numpy.int16`` / ``numpy.int32`` for :data:`CI8` /
            :data:`CI16` / :data:`CI32`.
        sample_rate : float, optional
            Samples per second written into the header (default 0).
        center_freq : float, optional
            Centre frequency in Hz written into the header (default 0).
        timestamp_ns : int, optional
            UNIX nanoseconds to stamp on ``timestamp_ns`` instead of a
            fresh ``CLOCK_REALTIME`` read (default ``None``: auto-stamp).

        Raises
        ------
        TypeError
            If ``samples.dtype`` does not match the socket's
            ``sample_type``.
        ValueError
            If ``samples`` is not C-contiguous.
        RuntimeError
            If the publish fails (e.g. the broker connection dropped).
            If nobody replies and the request before still waits.

        Examples
        --------
        >>> from doppler.stream import Requester, CF64   # doctest: +SKIP
        >>> import numpy as np                           # doctest: +SKIP
        >>> req = Requester("nats://127.0.0.1:4222/ctrl", CF64)# doctest: +SKIP
        >>> req.send(np.ones(4, dtype=np.complex128),    # doctest: +SKIP
        ...          sample_rate=int(1e6))               # doctest: +SKIP
        """
        ...

    def recv(
        self, timeout_ms: int = -1
    ) -> Tuple[NDArray[Any], Dict[str, Any]]:
        """Receive the reply frame from the :class:`Replier`.

        Either side may start first.  While nobody replies on the
        endpoint, this sends the request again every 100 ms, so a
        :class:`Replier` that starts has it at once.  The request never
        arrives twice: a ``Replier`` that took it and is silent is
        waited for and not asked again.  A server that is gone is waited
        for for 10 s.

        After a ``recv`` that waited and got no answer, a new
        :meth:`send` throws away the answers to everything sent before
        it.  Until then they come in the order of the requests.

        Waits on this Requester's reply-to inbox.  Call after
        :meth:`send`; calling without a prior ``send`` just blocks (or
        times out) on an empty inbox rather than raising immediately.

        Parameters
        ----------
        timeout_ms : int, optional
            Milliseconds to wait before raising :exc:`TimeoutError`.
            ``-1`` (default) blocks indefinitely.  ``0`` looks whether
            an answer is there, and gives no request up.

        Returns
        -------
        samples : ndarray
            Decoded reply data.  dtype mirrors the :class:`Replier`'s
            ``sample_type``.
        header : dict
            Decoded ``dp_header_t`` fields — see
            :meth:`Subscriber.recv` for the full key list.

        Raises
        ------
        TimeoutError
            If ``timeout_ms`` elapses before a reply arrives (including
            calling ``recv`` without a prior ``send``).  The message says
            so if nobody replies on the endpoint.  The request is kept,
            and the next ``recv`` goes on with it.
        RuntimeError
            If the server is gone, or the socket was closed.

        Examples
        --------
        >>> from doppler.stream import Requester, CF64   # doctest: +SKIP
        >>> req = Requester("nats://127.0.0.1:4222/ctrl", CF64)# doctest: +SKIP
        >>> req.send(np.ones(4, dtype=np.complex128))    # doctest: +SKIP
        >>> reply, hdr = req.recv(timeout_ms=2000)       # doctest: +SKIP
        """
        ...

    def close(self) -> None:
        """Destroy the underlying NATS handle and release all resources.

        Calls ``dp_req_destroy()``.  Safe to call multiple times.

        Warns
        -----
        RuntimeWarning
            If the server has not confirmed everything that was sent.
            The socket is closed all the same, and the last of it may be
            lost.

        Examples
        --------
        >>> from doppler.stream import Requester, CF64
        >>> req = Requester("nats://127.0.0.1:4222/t19119", CF64)
        >>> req.close()
        >>> req.close()  # idempotent — no error

        """
        ...


class Replier:
    """NATS request/reply — receives a request frame, then sends a reply.

    Wraps ``dp_rep_t``.  Subscribes to the endpoint's subject; each
    :meth:`recv` captures the request's reply-to inbox, and the next
    :meth:`send` publishes the reply directly to that inbox.  Calling
    ``send`` before ``recv`` has captured a request raises
    :exc:`RuntimeError` immediately (there is no reply-to target yet)
    — unlike ZMQ's REP FSM, ``recv`` itself has no such restriction and
    simply waits for the next request.

    Complements :class:`Requester`.  Use for control-plane responses or
    signal-frame RPC where the Replier processes each frame and returns
    a result synchronously.

    Both ends address the same NATS subject; there is no bind/connect
    distinction (the broker mediates delivery via the reply-to inbox).

    Parameters
    ----------
    endpoint : str
        NATS endpoint, e.g. ``"nats://127.0.0.1:4222/ctrl"``.
    sample_type : int
        Wire encoding of frames *sent* by this socket (the reply).  One
        of :data:`CI8`, :data:`CI16`, :data:`CI32`, :data:`CF32`, or
        :data:`CF64` (default).  The
        request frame's type is determined by the :class:`Requester`.

    Raises
    ------
    ValueError
        If ``sample_type`` is not one of the three supported values.
    RuntimeError
        If ``nats-server`` isn't reachable at ``endpoint``.

    Examples
    --------
    >>> from doppler.stream import Replier, CF64
    >>> rep = Replier("nats://127.0.0.1:4222/t19120", CF64)
    >>> type(rep).__name__
    'Replier'
    >>> rep.close()

    Context-manager form:

    >>> with Replier("nats://127.0.0.1:4222/t19121", CF64) as rep:
    ...     type(rep).__name__
    'Replier'

    Full REQ/REP server loop (requires a live :class:`Requester`):

    >>> from doppler.stream import Requester            # doctest: +SKIP
    >>> import numpy as np, time                        # doctest: +SKIP
    >>> rep = Replier("nats://127.0.0.1:4222/ctrl", CF64)  # doctest: +SKIP
    >>> req = Requester("nats://127.0.0.1:4222/ctrl", CF64)   # doctest: +SKIP
    >>> time.sleep(0.05)                                # doctest: +SKIP
    >>> req.send(np.ones(4, dtype=np.complex128))       # doctest: +SKIP
    >>> request, hdr = rep.recv(timeout_ms=2000)        # doctest: +SKIP
    >>> rep.send(request, sample_rate=hdr["sample_rate"])# doctest: +SKIP
    >>> reply, _ = req.recv(timeout_ms=2000)            # doctest: +SKIP
    >>> req.close(); rep.close()                        # doctest: +SKIP
    """

    def __init__(self, endpoint: str, sample_type: int = ...) -> None:
        """Create a Replier socket and bind to ``endpoint``.

        Parameters
        ----------
        endpoint : str
            NATS endpoint, e.g. ``"nats://127.0.0.1:4222/ctrl"``.
        sample_type : int, optional
            Wire encoding of reply frames sent by this socket:
            :data:`CI8`, :data:`CI16`, :data:`CI32`, :data:`CF32`, or
            :data:`CF64` (default).
        """
        ...

    def __enter__(self) -> "Replier":
        """Return ``self`` for use as a context manager.

        Examples
        --------
        >>> from doppler.stream import Replier, CF64
        >>> with Replier("nats://127.0.0.1:4222/t19122", CF64) as rep:
        ...     type(rep).__name__
        'Replier'

        """
        ...

    def __exit__(self, *args: object) -> None:
        """Call :meth:`close` on context-manager exit."""
        ...

    def recv(
        self, timeout_ms: int = -1
    ) -> Tuple[NDArray[Any], Dict[str, Any]]:
        """Receive one request frame from a :class:`Requester`.

        Blocks until a request arrives or the timeout expires. Captures
        the request's reply-to inbox so the next :meth:`send` reaches
        the right Requester.

        Parameters
        ----------
        timeout_ms : int, optional
            Milliseconds to wait before raising :exc:`TimeoutError`.
            ``-1`` (default) blocks indefinitely.

        Returns
        -------
        samples : ndarray
            Decoded request data.  dtype mirrors the
            :class:`Requester`'s ``sample_type``.
        header : dict
            Decoded ``dp_header_t`` fields — see
            :meth:`Subscriber.recv` for the full key list.

        Raises
        ------
        TimeoutError
            If ``timeout_ms`` elapses before a request arrives.
        RuntimeError
            If the underlying NATS recv fails for any other reason.

        Examples
        --------
        >>> from doppler.stream import Replier, CF64    # doctest: +SKIP
        >>> rep = Replier("nats://127.0.0.1:4222/ctrl", CF64)  # doctest: +SKIP
        >>> request, hdr = rep.recv(timeout_ms=5000)    # doctest: +SKIP
        >>> rep.send(request,                           # doctest: +SKIP
        ...          sample_rate=hdr["sample_rate"])    # doctest: +SKIP
        """
        ...

    def send(
        self,
        samples: NDArray[Any],
        sample_rate: float = 0,
        center_freq: float = 0,
        timestamp_ns: int | None = None,
    ) -> None:
        """Publish the reply to the request's captured reply-to inbox.

        Must be called after :meth:`recv`; calling without a prior
        ``recv`` raises :exc:`RuntimeError` immediately (there is no
        reply-to target yet). After this call returns, the Replier is
        ready to ``recv`` the next request.

        Parameters
        ----------
        samples : ndarray
            C-contiguous array whose dtype must match the socket's
            ``sample_type``: ``numpy.complex64`` for :data:`CF32`,
            ``numpy.complex128`` for :data:`CF64`, or ``numpy.int8`` /
            ``numpy.int16`` / ``numpy.int32`` for :data:`CI8` /
            :data:`CI16` / :data:`CI32`.
        sample_rate : float, optional
            Samples per second written into the reply header
            (default 0).
        center_freq : float, optional
            Centre frequency in Hz written into the reply header
            (default 0).
        timestamp_ns : int, optional
            UNIX nanoseconds to stamp on ``timestamp_ns`` instead of a
            fresh ``CLOCK_REALTIME`` read (default ``None``: auto-stamp).

        Raises
        ------
        TypeError
            If ``samples.dtype`` does not match the socket's
            ``sample_type``.
        ValueError
            If ``samples`` is not C-contiguous.
        RuntimeError
            If ``send`` is called before ``recv`` has captured a
            request, or the publish otherwise fails.

        Examples
        --------
        >>> from doppler.stream import Replier, CF64    # doctest: +SKIP
        >>> import numpy as np                          # doctest: +SKIP
        >>> rep = Replier("nats://127.0.0.1:4222/ctrl", CF64)  # doctest: +SKIP
        >>> request, hdr = rep.recv(timeout_ms=5000)    # doctest: +SKIP
        >>> rep.send(np.zeros_like(request),            # doctest: +SKIP
        ...          sample_rate=hdr["sample_rate"])    # doctest: +SKIP
        """
        ...

    def close(self) -> None:
        """Destroy the underlying NATS handle and release all resources.

        Calls ``dp_rep_destroy()``.  Safe to call multiple times.

        Warns
        -----
        RuntimeWarning
            If the server has not confirmed everything that was sent.
            The socket is closed all the same, and the last of it may be
            lost.

        Examples
        --------
        >>> from doppler.stream import Replier, CF64
        >>> rep = Replier("nats://127.0.0.1:4222/t19123", CF64)
        >>> rep.close()
        >>> rep.close()  # idempotent — no error

        """
        ...
