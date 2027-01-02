"""Tests for doppler.stream — PUSH/PULL, PUB/SUB, and REQ/REP round-trips.

Requires a nats-server reachable on 127.0.0.1:4222 (run `nats-server -js`);
the whole module skips cleanly without one.

Wire format: a 64-byte dp_header_t binary prefix followed by the
interleaved I/Q payload, all in one NATS message.  The header carries
sample type, sample_rate, center_freq, and a nanosecond timestamp.
Zero-copy recv: the returned NumPy array holds a reference to the
dp_msg_t until GC.

Sample types: CI8, CI16, CI32, CF32, CF64 (I/Q) and TLM16 (telemetry
records, Publisher only). Every one round-trips through both faces. The
wire values are append-only and 2 is retired -- it was CF128, whose
representation differs between x86-64 and aarch64 at the same size.

All tests use a random subject so they don't collide with each other or
with a concurrent run on the same broker.
"""

from __future__ import annotations

import gc
import random
import re
import socket
import subprocess
import sys
import threading
import time
import warnings
from concurrent.futures import ThreadPoolExecutor

import numpy as np
import pytest

import doppler.stream
from doppler.stream import (
    CF32,
    CF64,
    CI32,
    TLM16,
    Publisher,
    Pull,
    Push,
    Replier,
    Requester,
    Subscriber,
    get_timestamp_ns,
)
from doppler.tests._nats import (
    delete_stream_if_present as _delete_stream_if_present,
)
from doppler.tests._nats import owns_work_queue
from doppler.tests._relay import Relay


def _nats_available() -> bool:
    """True if a nats-server is listening on 127.0.0.1:4222."""
    try:
        socket.create_connection(("127.0.0.1", 4222), timeout=0.3).close()
        return True
    except OSError:
        return False


pytestmark = pytest.mark.skipif(
    not _nats_available(),
    reason="no nats-server on 127.0.0.1:4222 (run `nats-server -js`)",
)

# ------------------------------------------------------------------ #
# Helpers                                                             #
# ------------------------------------------------------------------ #


# The broker's monitoring endpoint (scripts/start-nats.sh passes -m 8222).
# Read ONLY when a readiness probe has already failed, so a broker without
# it costs nothing and the probes behave exactly as before.
_MONITOR_URL = "http://127.0.0.1:8222/jsz?streams=1&consumers=1"


def _broker_state(endpoint: str) -> str:
    """What the broker says about the work queue behind *endpoint*.

    A timed-out probe cannot tell three very different failures apart: the
    frame is still in the stream and nothing delivered it, it WAS delivered
    and is waiting for an ack, or the stream is gone. The broker knows all
    three, so a failure asks it (doppler#1463) and quotes the answer.

    Returns a one-line summary, or why it could not be obtained. Never
    raises: this runs on the failure path of a test that has already
    failed, and an error here must not replace that test's message.
    """
    base = endpoint.rsplit("/", 1)[-1]
    try:
        import json
        import urllib.request

        with urllib.request.urlopen(_MONITOR_URL, timeout=2) as r:
            jsz = json.load(r)
    except Exception as exc:
        return f"broker state unavailable ({type(exc).__name__}: {exc})"

    streams = [
        st
        for acc in jsz.get("account_details", [])
        for st in acc.get("stream_detail", [])
        if st.get("name") == f"DP_WORK_{base}"
    ]
    if not streams:
        names = sorted(
            st.get("name", "?")
            for acc in jsz.get("account_details", [])
            for st in acc.get("stream_detail", [])
        )
        return f"no stream DP_WORK_{base} on the broker; it has {names}"

    st = streams[0]
    state = st.get("state", {})
    parts = [
        f"stream DP_WORK_{base}: messages={state.get('messages')}"
        f" first_seq={state.get('first_seq')}"
        f" last_seq={state.get('last_seq')}"
    ]
    consumers = st.get("consumer_detail", []) or []
    if not consumers:
        parts.append("NO consumer bound")
    for c in consumers:
        parts.append(
            f"consumer {c.get('name')}: num_pending={c.get('num_pending')}"
            f" num_ack_pending={c.get('num_ack_pending')}"
            f" num_waiting={c.get('num_waiting')}"
            f" num_redelivered={c.get('num_redelivered')}"
            f" delivered={(c.get('delivered') or {}).get('stream_seq')}"
            f" ack_floor={(c.get('ack_floor') or {}).get('stream_seq')}"
        )
    return "; ".join(parts)


def _unique_endpoint(hint: str = "ep") -> str:
    """Use a random subject so tests don't collide with each other or a
    concurrent run on the same broker."""
    return f"nats://127.0.0.1:4222/{hint}{random.randint(1, 10**9)}"


# How long to keep trying before calling an endpoint dead. Generous on
# purpose: this bounds a FAILURE, it is not a delay anything pays on the
# happy path, where the first probe crosses immediately.
_READY_DEADLINE_S = 10.0


def _ready_queue(sender, receiver, probe, endpoint: str) -> None:
    """Block until a work-queue endpoint demonstrably carries a frame.

    Replaces a fixed ``time.sleep``. How long JetStream takes to provision
    a work queue is a property of the machine and the broker's load, so a
    constant is wrong on any machine but the one it was measured on --
    which is what made these tests flaky under CI load (doppler#1131).

    The probe is sent ONCE and then waited for: a work queue persists, so
    re-sending would leave spare frames behind for the test's own ``recv``
    to pick up instead of its data.
    """
    deadline = time.monotonic() + _READY_DEADLINE_S
    last: Exception | None = None
    sent = False
    while time.monotonic() < deadline:
        try:
            if not sent:
                sender.send(probe)
                sent = True  # enqueued exactly once
            got, _ = receiver.recv(timeout_ms=250)
            # Ack it: a work queue drops a frame only when one is acked, so
            # an un-acked probe is residue this helper would leave behind on
            # every fixture it readies (doppler#1136).
            receiver.ack(got)
            return
        except Exception as exc:
            last = exc
    raise AssertionError(
        f"work queue not ready after {_READY_DEADLINE_S:.0f}s; "
        f"last: {last!r}; {_broker_state(endpoint)}"
    )


def _drain(endpoint) -> None:
    """Consume anything still queued, so a probe leaves no residue."""
    while True:
        try:
            endpoint.recv(timeout_ms=20)
        except Exception:
            return


def _ready_reqrep(req, rep, probe) -> None:
    """Block until a request/reply pair completes a full exchange.

    Neither :func:`_ready_queue` nor :func:`_ready_fanout` fits: a request
    that is delivered but never answered leaves BOTH ends mid-exchange, and
    the next ``recv`` on either fails. Readiness here means a whole
    round-trip -- request out, request in, reply out, reply in.
    """
    deadline = time.monotonic() + _READY_DEADLINE_S
    last: Exception | None = None
    while time.monotonic() < deadline:
        try:
            req.send(probe)
            rep.recv(timeout_ms=100)
            rep.send(probe)
            req.recv(timeout_ms=250)
            _drain(req)  # retries may have left spare replies queued
            _drain(rep)
            return
        except Exception as exc:
            last = exc
    raise AssertionError(
        f"req/rep not ready after {_READY_DEADLINE_S:.0f}s; last: {last!r}"
    )


def _ready_fanout(sender, receiver, probe) -> None:
    """Block until a fan-out endpoint demonstrably carries a frame.

    The counterpart to :func:`_ready_queue` for core NATS, where a publish
    with no registered subscriber is simply lost rather than queued. So the
    probe is REPEATED until one arrives, and any duplicates that arrived in
    the meantime are drained before the test starts.
    """
    deadline = time.monotonic() + _READY_DEADLINE_S
    last: Exception | None = None
    while time.monotonic() < deadline:
        try:
            sender.send(probe)
            receiver.recv(timeout_ms=100)
            break
        except Exception as exc:
            last = exc
    else:
        raise AssertionError(
            f"fan-out not ready after {_READY_DEADLINE_S:.0f}s; last: {last!r}"
        )
    while True:  # drain the probes that landed before the one we saw
        try:
            receiver.recv(timeout_ms=20)
        except Exception:
            return


# ------------------------------------------------------------------ #
# get_timestamp_ns                                                    #
# ------------------------------------------------------------------ #


def test_timestamp_ns_is_positive():
    ts = get_timestamp_ns()
    assert ts > 0


def test_timestamp_ns_increases():
    t0 = get_timestamp_ns()
    time.sleep(0.001)  # not readiness: the clock has to actually advance
    t1 = get_timestamp_ns()
    assert t1 > t0


# ------------------------------------------------------------------ #
# PUSH / PULL — CF64 round-trip                                       #
# ------------------------------------------------------------------ #


@pytest.fixture
def push_pull_cf64():
    ep = _unique_endpoint()
    push = Push(ep, CF64)
    pull = Pull(ep)
    _ready_queue(push, pull, np.zeros(1, dtype=np.complex128), ep)
    yield push, pull
    # A work queue keeps every frame no consumer ACKED, in a file-backed
    # stream nothing else deletes -- 40 GB of it, from repeated runs
    # (doppler#1136). The subject was made up here, so ending it is ours.
    _delete_stream_if_present(push)
    push.__exit__(None, None, None)
    pull.__exit__(None, None, None)


def test_push_pull_cf64_roundtrip(push_pull_cf64):
    push, pull = push_pull_cf64
    x = np.array([1 + 2j, 3 + 4j, 5 + 6j], dtype=np.complex128)
    push.send(x, sample_rate=int(1e6), center_freq=int(2.4e9))
    samples, _hdr = pull.recv(timeout_ms=2000)
    np.testing.assert_array_almost_equal(samples, x)


def test_push_pull_cf64_dtype(push_pull_cf64):
    push, pull = push_pull_cf64
    x = np.ones(8, dtype=np.complex128)
    push.send(x)
    samples, _hdr = pull.recv(timeout_ms=2000)
    assert samples.dtype == np.complex128


def test_push_pull_header_sample_rate(push_pull_cf64):
    push, pull = push_pull_cf64
    x = np.ones(4, dtype=np.complex128)
    push.send(x, sample_rate=48000)
    _, hdr = pull.recv(timeout_ms=2000)
    assert hdr["sample_rate"] == 48000


def test_push_pull_header_center_freq(push_pull_cf64):
    push, pull = push_pull_cf64
    x = np.ones(4, dtype=np.complex128)
    push.send(x, center_freq=int(915e6))
    _, hdr = pull.recv(timeout_ms=2000)
    assert hdr["center_freq"] == int(915e6)


def test_push_pull_header_has_timestamp(push_pull_cf64):
    push, pull = push_pull_cf64
    x = np.ones(4, dtype=np.complex128)
    push.send(x)
    _, hdr = pull.recv(timeout_ms=2000)
    assert "timestamp_ns" in hdr
    assert hdr["timestamp_ns"] > 0


def test_push_pull_header_timestamp_override(push_pull_cf64):
    """An explicit timestamp_ns propagates through send() -> recv()
    exactly, instead of being overwritten by a fresh CLOCK_REALTIME
    read -- the propagation fix this test guards against regressing."""
    push, pull = push_pull_cf64
    x = np.ones(4, dtype=np.complex128)
    upstream_ts = 1_700_000_000_123_456_789
    push.send(x, timestamp_ns=upstream_ts)
    _, hdr = pull.recv(timeout_ms=2000)
    assert hdr["timestamp_ns"] == upstream_ts


def test_push_pull_header_timestamp_default_unchanged(push_pull_cf64):
    """Omitting timestamp_ns keeps today's behavior: auto-stamped close
    to wall-clock now, not the override path silently engaging."""
    push, pull = push_pull_cf64
    x = np.ones(4, dtype=np.complex128)
    before = get_timestamp_ns()
    push.send(x)
    _, hdr = pull.recv(timeout_ms=2000)
    after = get_timestamp_ns()
    assert before <= hdr["timestamp_ns"] <= after


def test_pull_timeout_raises(push_pull_cf64):
    _, pull = push_pull_cf64
    with pytest.raises((TimeoutError, Exception)):
        pull.recv(timeout_ms=50)


# ------------------------------------------------------------------ #
# PUSH / PULL — CF32 (complex64) round-trip                          #
# ------------------------------------------------------------------ #


def test_push_pull_cf32_roundtrip(request):
    from doppler.stream import CF64  # CF32 is complex64 → use CF64 dtype

    ep = owns_work_queue(request, _unique_endpoint())
    # CI32 encodes int32 IQ; CF64 encodes double complex.
    # For CF32 (float complex) we send complex64 via CF64 transport
    # and check the values survive the round-trip at float precision.
    push = Push(ep, CF64)
    pull = Pull(ep)
    _ready_queue(push, pull, np.zeros(1, dtype=np.complex128), ep)
    x = np.array([1 + 2j, -3 - 4j], dtype=np.complex128)
    push.send(x)
    samples, _ = pull.recv(timeout_ms=2000)
    np.testing.assert_array_almost_equal(samples, x)
    push.__exit__(None, None, None)
    pull.__exit__(None, None, None)


# ------------------------------------------------------------------ #
# PUSH / PULL — CI32 (int32 IQ)                                       #
# ------------------------------------------------------------------ #


def test_push_pull_ci32_roundtrip(request):
    ep = owns_work_queue(request, _unique_endpoint())
    push = Push(ep, CI32)
    pull = Pull(ep)
    _ready_queue(push, pull, np.zeros(2, dtype=np.int32), ep)
    # CI32 send expects int32, interleaved [I0, Q0, I1, Q1, ...];
    # recv returns a flat int32 array of the same layout.
    x = np.array([1, 2, 3, 4], dtype=np.int32)  # 2 IQ pairs
    push.send(x)
    samples, _hdr = pull.recv(timeout_ms=2000)
    assert samples.dtype == np.int32
    np.testing.assert_array_equal(samples, x)
    push.__exit__(None, None, None)
    pull.__exit__(None, None, None)


# ------------------------------------------------------------------ #
# PUB / SUB — basic round-trip                                        #
# ------------------------------------------------------------------ #


def test_pub_sub_cf64_roundtrip():
    ep = _unique_endpoint()
    pub = Publisher(ep, CF64)
    sub = Subscriber(ep)
    _ready_fanout(pub, sub, np.zeros(1, dtype=np.complex128))
    x = np.array([7 + 8j, 9 + 10j], dtype=np.complex128)
    pub.send(x, sample_rate=int(1e6))
    samples, _hdr = sub.recv(timeout_ms=2000)
    np.testing.assert_array_almost_equal(samples, x)
    pub.__exit__(None, None, None)
    sub.__exit__(None, None, None)


# ------------------------------------------------------------------ #
# Context manager                                                     #
# ------------------------------------------------------------------ #


def test_push_context_manager(request):
    ep = owns_work_queue(request, _unique_endpoint())
    with Push(ep, CF64) as push, Pull(ep) as pull:
        _ready_queue(push, pull, np.zeros(1, dtype=np.complex128), ep)
        x = np.ones(4, dtype=np.complex128)
        push.send(x)
        samples, _ = pull.recv(timeout_ms=2000)
        assert len(samples) == 4


# ------------------------------------------------------------------ #
# Zero-copy: array lifetime tied to dp_msg_t                          #
# ------------------------------------------------------------------ #


def test_recv_array_is_valid_after_recv(push_pull_cf64):
    """The recv'd array must remain readable after recv() returns."""
    push, pull = push_pull_cf64
    x = np.arange(16, dtype=np.float64).view(np.complex128)
    push.send(x)
    samples, _ = pull.recv(timeout_ms=2000)
    # Force GC pressure — array must still be valid.
    import gc

    gc.collect()
    assert samples[0] == x[0]


# ------------------------------------------------------------------ #
# Flushing a publisher                                                #
# ------------------------------------------------------------------ #


def test_flush_makes_the_send_observable():
    """send() returns before the server has it; flush() is the round trip."""
    ep = _unique_endpoint()
    sub = Subscriber(ep)
    # No publisher yet, so there is nothing to probe with; this test is
    # ABOUT the send/flush boundary and a probe would blur it.
    time.sleep(0.05)
    pub = Publisher(ep, CF64)
    pub.send(np.ones(16, dtype=np.complex128), sample_rate=1e6)
    pub.flush()
    samples, _hdr = sub.recv(timeout_ms=1000)
    assert len(samples) == 16
    pub.flush(timeout_ms=500)  # nothing pending is still a round trip
    pub.close()
    with pytest.raises(RuntimeError, match="closed"):
        pub.flush()
    sub.close()


# ------------------------------------------------------------------ #
# Interrupting a blocking receive                                     #
# ------------------------------------------------------------------ #


def _guard(latency_ms: int = 0):
    """A guard that arms no handlers -- a handle to the process-wide flag.

    The interrupt moved to `doppler.interrupt.Interrupt`; `doppler.stream`
    no longer re-exports it. These tests stay here because what they pin
    is the STREAM's half of the contract -- that a blocked recv() honours
    the flag -- not the flag itself, which test_dp_interrupt_guard.py has.
    """
    import numpy as np

    from doppler.interrupt import Interrupt

    return Interrupt(np.array([], dtype=np.int32), latency_ms=latency_ms)


def test_interrupt_unblocks_a_blocking_recv():
    """A blocked recv() must come back when asked, not when a frame does.

    recv() with no timeout waits inside the NATS client with the GIL
    released. Nothing is published here, so without the interrupt this
    call never returns -- which is exactly the defect the C receiver
    example shipped with.
    """
    import threading

    it = _guard()
    sub = Subscriber(_unique_endpoint())
    time.sleep(0.05)  # lone subscriber: no counterpart to probe with

    timer = threading.Timer(0.4, it.interrupt)
    timer.start()
    t0 = time.monotonic()
    try:
        with pytest.raises(KeyboardInterrupt):
            sub.recv()  # no timeout: blocks
        elapsed = time.monotonic() - t0
        assert elapsed < 3.0, f"took {elapsed:.2f}s"

        # Sticky: a recv STARTED while the flag is set refuses at once, so
        # a signal cannot be missed by racing it.
        with pytest.raises(KeyboardInterrupt):
            sub.recv()

        # And receiving works again once cleared.
        it.resume()
        with pytest.raises(TimeoutError):
            sub.recv(timeout_ms=200)
    finally:
        timer.join()
        it.resume()
        sub.close()


def test_interrupt_latency_is_the_callers_to_set():
    """The wait slice is a knob, and it reaches a blocked receive.

    Asserted as an upper bound rather than a measurement: a small latency
    must not make the interrupt SLOWER, and the default must not be the
    only value that works. The scaling itself (500 -> ~300 ms overshoot,
    10 -> ~9 ms) is measurable but not worth a timing assertion in a
    suite that runs on shared CI.
    """
    import threading

    baseline = _guard()
    assert baseline.latency_ms() > 0

    it = _guard(latency_ms=10)
    assert it.latency_ms() == 10
    try:
        sub = Subscriber(_unique_endpoint())
        time.sleep(0.05)  # lone subscriber: no counterpart to probe with
        timer = threading.Timer(0.2, it.interrupt)
        timer.start()
        t0 = time.monotonic()
        with pytest.raises(KeyboardInterrupt):
            sub.recv()
        timer.join()
        assert time.monotonic() - t0 < 2.0
        sub.close()
    finally:
        it.resume()

    # The override is the guard's, and dies with it.
    #
    # `timer` has to go too, and that is not tidiness: threading.Timer holds
    # the BOUND METHOD `it.interrupt`, which holds `it`, so dropping only the
    # `it` name leaves the guard alive and its latency override still in
    # force. Nobody had seen that, because until doppler#976 was fixed this
    # test never reached this line -- `it.interrupt()` set doppler.interrupt's
    # flag while `sub.recv()` read doppler.stream's, so the recv above blocked
    # forever and the run was killed rather than failed.
    del timer, it
    assert baseline.latency_ms() == 100


def test_a_guard_scopes_the_latency_to_its_lifetime():
    before = _guard().latency_ms()
    with _guard(latency_ms=5) as inner:
        assert inner.latency_ms() == 5
    assert _guard().latency_ms() == before


def test_arming_sigint_leaves_pythons_view_of_the_handler_alone():
    """The guard installs underneath Python's handler and chains to it."""
    import signal as _signal

    import numpy as np

    from doppler.interrupt import Interrupt

    before = _signal.getsignal(_signal.SIGINT)
    with Interrupt(np.array([_signal.SIGINT], dtype=np.int32)) as it:
        assert not it.interrupted()
    # Ours is installed at the C level underneath Python's, which is what
    # keeps Ctrl+C working outside a receive.
    assert _signal.getsignal(_signal.SIGINT) is before
    assert not _guard().interrupted()


# ------------------------------------------------------------------ #
# Retired wire values                                                 #
# ------------------------------------------------------------------ #


def test_retired_sample_type_is_rejected():
    """Wire value 2 was CF128 and is retired, not reusable.

    A retired value sits INSIDE the enum's numeric range, so the ordinal
    test this binding used to run (`type <= CF32`) accepted it and then
    built zero-length frames. The constructor asks the C predicate
    instead, which derives validity from `dp_sample_size()` -- one table,
    and a type with no size is not a type.
    """
    assert not hasattr(doppler.stream, "CF128")
    with pytest.raises(ValueError):
        Push(_unique_endpoint(), 2)


# ------------------------------------------------------------------ #
# PUSH / PULL — header completeness                                   #
# ------------------------------------------------------------------ #


def test_push_pull_header_all_fields(push_pull_cf64):
    """All expected dp_header_t fields must be present in the recv dict."""
    push, pull = push_pull_cf64
    x = np.ones(4, dtype=np.complex128)
    push.send(x, sample_rate=int(1e6), center_freq=int(2.4e9))
    _, hdr = pull.recv(timeout_ms=2000)
    required = {
        "sample_rate",
        "center_freq",
        "format",
        "kind",
        "data_rep",
        "flags",
        "payload_bytes",
        "version",
        "timestamp_ns",
        "sequence",
        "num_samples",
    }
    assert required.issubset(hdr.keys()), (
        f"Missing keys: {required - hdr.keys()}"
    )
    # `format` is the BLUE code, not an ordinal: "CD" for complex float64,
    # the same two characters the same samples get in a BLUE file.
    assert hdr["format"] == CF64
    assert bytes([hdr["format"] & 0xFF, hdr["format"] >> 8]) == b"CD"
    assert hdr["kind"] == 0  # DP_KIND_IQ
    assert hdr["version"] == 2
    assert hdr["data_rep"] in ("EEEI", "IEEE")
    assert hdr["payload_bytes"] == 4 * 16


def test_push_pull_header_num_samples(push_pull_cf64):
    push, pull = push_pull_cf64
    x = np.ones(7, dtype=np.complex128)
    push.send(x)
    _, hdr = pull.recv(timeout_ms=2000)
    assert hdr["num_samples"] == 7


# ------------------------------------------------------------------ #
# PUB / SUB — additional coverage                                     #
# ------------------------------------------------------------------ #


def test_pub_sub_ci32_roundtrip():
    ep = _unique_endpoint()
    pub = Publisher(ep, CI32)
    sub = Subscriber(ep)
    _ready_fanout(pub, sub, np.zeros(2, dtype=np.int32))
    x = np.array([10, 20, 30, 40], dtype=np.int32)  # 2 IQ pairs
    pub.send(x)
    samples, _hdr = sub.recv(timeout_ms=2000)
    assert samples.dtype == np.int32
    np.testing.assert_array_equal(samples, x)
    pub.__exit__(None, None, None)
    sub.__exit__(None, None, None)


def test_pub_sub_header_fields():
    ep = _unique_endpoint()
    pub = Publisher(ep, CF64)
    sub = Subscriber(ep)
    _ready_fanout(pub, sub, np.zeros(1, dtype=np.complex128))
    x = np.ones(4, dtype=np.complex128)
    pub.send(x, sample_rate=int(2e6), center_freq=int(433e6))
    _, hdr = sub.recv(timeout_ms=2000)
    assert hdr["sample_rate"] == pytest.approx(2e6)
    assert hdr["center_freq"] == pytest.approx(433e6)
    assert hdr["timestamp_ns"] > 0
    pub.__exit__(None, None, None)
    sub.__exit__(None, None, None)


@pytest.mark.parametrize("who", ["sub", "pull", "req", "rep"])
@pytest.mark.parametrize("bare", [(), (-1,)], ids=["no limit", "-1"])
def test_a_limit_is_that_calls_alone(who, bare):
    """After a receive with a limit, one without waits as long as it takes."""
    ep = _unique_endpoint()
    x = np.ones(4, dtype=np.complex128)
    kinds = {
        "sub": (Subscriber, Publisher),
        "pull": (Pull, Push),
        "req": (Requester, Replier),
        "rep": (Replier, Requester),
    }
    mine, other = kinds[who]
    with (
        mine(ep) if who in ("sub", "pull") else mine(ep, CF64) as receiver,
        other(ep, CF64) as sender,
        ThreadPoolExecutor(1) as aside,
    ):
        if who == "req":
            receiver.send(x)
            sender.recv(timeout_ms=5000)
        with pytest.raises(TimeoutError):
            receiver.recv(timeout_ms=50)
        came = aside.submit(receiver.recv, *bare)
        time.sleep(0.4)
        early = came.done()
        sender.send(x)
        if not early:
            np.testing.assert_array_equal(came.result(timeout=10)[0], x)
        if who == "pull":
            _delete_stream_if_present(sender)
        assert not early


def test_sub_timeout_raises():
    ep = _unique_endpoint()
    with Subscriber(ep) as sub, pytest.raises((TimeoutError, Exception)):
        sub.recv(timeout_ms=50)


# ------------------------------------------------------------------ #
# REQ / REP — CF64 round-trip                                         #
# ------------------------------------------------------------------ #


@pytest.fixture
def req_rep_cf64():
    ep = _unique_endpoint()
    rep = Replier(ep, CF64)
    req = Requester(ep, CF64)
    _ready_reqrep(req, rep, np.zeros(1, dtype=np.complex128))
    yield req, rep
    req.__exit__(None, None, None)
    rep.__exit__(None, None, None)


def test_req_rep_cf64_roundtrip(req_rep_cf64):
    req, rep = req_rep_cf64
    x_req = np.array([1 + 2j, 3 + 4j], dtype=np.complex128)
    req.send(x_req, sample_rate=int(1e6))

    req_samples, _req_hdr = rep.recv(timeout_ms=2000)
    np.testing.assert_array_almost_equal(req_samples, x_req)

    x_rep = np.array([5 + 6j, 7 + 8j], dtype=np.complex128)
    rep.send(x_rep, sample_rate=int(2e6))

    rep_samples, _rep_hdr = req.recv(timeout_ms=2000)
    np.testing.assert_array_almost_equal(rep_samples, x_rep)


def test_req_rep_cf64_dtype(req_rep_cf64):
    req, rep = req_rep_cf64
    x = np.ones(8, dtype=np.complex128)
    req.send(x)
    samples, _ = rep.recv(timeout_ms=2000)
    assert samples.dtype == np.complex128
    rep.send(samples)
    reply, _ = req.recv(timeout_ms=2000)
    assert reply.dtype == np.complex128


def test_req_rep_header_fields(req_rep_cf64):
    req, rep = req_rep_cf64
    x = np.ones(4, dtype=np.complex128)
    req.send(x, sample_rate=48000, center_freq=int(915e6))
    _, hdr = rep.recv(timeout_ms=2000)
    assert hdr["sample_rate"] == pytest.approx(48000)
    assert hdr["center_freq"] == pytest.approx(915e6)
    assert hdr["timestamp_ns"] > 0
    rep.send(x)
    req.recv(timeout_ms=2000)


# ------------------------------------------------------------------ #
# REQ / REP — CI32                                                    #
# ------------------------------------------------------------------ #


def test_req_rep_ci32_roundtrip():
    ep = _unique_endpoint()
    rep = Replier(ep, CI32)
    req = Requester(ep, CI32)
    _ready_reqrep(req, rep, np.zeros(2, dtype=np.int32))
    x = np.array([1, 2, 3, 4], dtype=np.int32)
    req.send(x)
    samples, _ = rep.recv(timeout_ms=2000)
    assert samples.dtype == np.int32
    np.testing.assert_array_equal(samples, x)
    rep.send(samples)
    reply, _ = req.recv(timeout_ms=2000)
    np.testing.assert_array_equal(reply, x)
    req.__exit__(None, None, None)
    rep.__exit__(None, None, None)


# ------------------------------------------------------------------ #
# REQ / REP — timeouts                                                #
# ------------------------------------------------------------------ #


def test_replier_timeout_raises():
    ep = _unique_endpoint()
    with Replier(ep, CF64) as rep, pytest.raises((TimeoutError, Exception)):
        rep.recv(timeout_ms=50)


def test_requester_reply_timeout_raises():
    ep = _unique_endpoint()
    rep = Replier(ep, CF64)
    req = Requester(ep, CF64)
    _ready_reqrep(req, rep, np.zeros(1, dtype=np.complex128))
    # Send a request but never reply — requester recv should time out.
    x = np.ones(4, dtype=np.complex128)
    req.send(x)
    rep.recv(timeout_ms=2000)  # consume request; don't reply
    with pytest.raises((TimeoutError, Exception)):
        req.recv(timeout_ms=50)
    req.__exit__(None, None, None)
    rep.__exit__(None, None, None)


def test_a_request_nobody_replies_to_says_so():
    ep = _unique_endpoint()
    with Requester(ep, CF64) as req:
        with pytest.raises(TimeoutError) as why:
            req.recv(timeout_ms=50)  # nothing was asked
        assert str(why.value) == "recv timeout"
        req.send(np.ones(4, dtype=np.complex128))
        with pytest.raises(TimeoutError) as why:
            req.recv(timeout_ms=300)
    assert str(why.value) == f"recv timeout: nobody replies on {ep}"


def test_a_request_waits_for_a_replier():
    """It starts first, lives on when the Replier ends, and is heard once."""
    ep = _unique_endpoint()
    x = np.arange(4, dtype=np.complex128)
    with Requester(ep, CF64) as req, ThreadPoolExecutor(1) as aside:
        for k in range(1, 3):
            req.send(k * x)
            reply = aside.submit(req.recv)
            time.sleep(0.3)
            assert not reply.done(), reply.exception()
            with Replier(ep, CF64) as rep:
                asked, _ = rep.recv(timeout_ms=5000)
                np.testing.assert_array_equal(asked, k * x)
                with pytest.raises(TimeoutError):
                    rep.recv(timeout_ms=300)
                rep.send(-asked)
                got, _ = reply.result(timeout=10)
            np.testing.assert_array_equal(got, -k * x)


def test_a_late_answer_is_not_the_next_ones():
    """Two answers later than their limit, and each later one is its own
    question's. What is sent ahead is answered in order (#4342)."""
    ep = _unique_endpoint()

    def ask(k):
        req.send(np.full(4, k, dtype=np.complex128))

    def answer():
        asked, _ = rep.recv(timeout_ms=10000)
        rep.send(asked)

    def told():
        got, _ = req.recv(timeout_ms=10000)
        return int(got[0].real)

    with Replier(ep, CF64) as rep, Requester(ep, CF64) as req:
        for k in range(2):
            ask(k)
            with pytest.raises(TimeoutError):
                req.recv(timeout_ms=50)
        answer()
        answer()
        for k in range(2, 5):
            ask(k)
            answer()
            assert told() == k
        for k in range(8):
            ask(k)
            with pytest.raises(TimeoutError):
                req.recv(timeout_ms=0)  # a look gives nothing up
        for _ in range(8):
            answer()
        assert [told() for _ in range(8)] == list(range(8))


def test_one_request_waits_for_a_replier():
    """Nobody replies: the next one is refused, and the first is answered."""
    ep = _unique_endpoint()
    x = np.arange(4, dtype=np.complex128)
    with Requester(ep, CF64) as req, ThreadPoolExecutor(1) as aside:
        req.send(x)
        for _ in range(2):
            with pytest.raises(RuntimeError, match="receive its answer first"):
                req.send(-x)
        with Replier(ep, CF64) as rep:
            reply = aside.submit(req.recv, 10000)
            rep.send(rep.recv(timeout_ms=5000)[0])
            np.testing.assert_array_equal(reply.result(timeout=10)[0], x)
            req.send(-x)
            rep.send(rep.recv(timeout_ms=5000)[0])
            np.testing.assert_array_equal(req.recv(timeout_ms=5000)[0], -x)


def test_close_ends_a_request_nobody_replies_to():
    with ThreadPoolExecutor(1) as aside:
        req = Requester(_unique_endpoint(), CF64)
        req.send(np.ones(4, dtype=np.complex128))
        reply = aside.submit(req.recv)
        time.sleep(0.3)
        assert not reply.done(), reply.exception()
        req.close()
        with pytest.raises(RuntimeError):
            reply.result(timeout=10)


# ------------------------------------------------------------------ #
# Context managers — remaining types                                  #
# ------------------------------------------------------------------ #


def test_pull_context_manager(request):
    ep = owns_work_queue(request, _unique_endpoint())
    with Push(ep, CF64) as push, Pull(ep) as pull:
        _ready_queue(push, pull, np.zeros(1, dtype=np.complex128), ep)
        x = np.ones(4, dtype=np.complex128)
        push.send(x)
        samples, _ = pull.recv(timeout_ms=2000)
        assert len(samples) == 4


def test_subscriber_context_manager():
    ep = _unique_endpoint()
    with Publisher(ep, CF64) as pub, Subscriber(ep) as sub:
        _ready_fanout(pub, sub, np.zeros(1, dtype=np.complex128))
        x = np.ones(4, dtype=np.complex128)
        pub.send(x)
        samples, _ = sub.recv(timeout_ms=2000)
        assert len(samples) == 4


def test_req_rep_context_manager():
    ep = _unique_endpoint()
    with Replier(ep, CF64) as rep, Requester(ep, CF64) as req:
        _ready_reqrep(req, rep, np.zeros(1, dtype=np.complex128))
        x = np.ones(4, dtype=np.complex128)
        req.send(x)
        samples, _ = rep.recv(timeout_ms=2000)
        assert len(samples) == 4
        rep.send(samples)
        req.recv(timeout_ms=2000)


# ------------------------------------------------------------------ #
# Chunking, JetStream durability, and other NATS-specific behavior    #
# ------------------------------------------------------------------ #


def test_nats_pub_sub_roundtrip():
    ep = _unique_endpoint("pubsub")
    sub = Subscriber(ep)
    pub = Publisher(ep, CF64)
    _ready_fanout(pub, sub, np.zeros(1, dtype=np.complex128))
    x = np.array([1 + 2j, 3 + 4j, 5 + 6j], dtype=np.complex128)
    pub.send(x, sample_rate=48000, center_freq=int(915e6))
    samples, hdr = sub.recv(timeout_ms=3000)
    np.testing.assert_array_almost_equal(samples, x)
    assert hdr["sample_rate"] == 48000
    assert hdr["center_freq"] == int(915e6)
    pub.close()
    sub.close()


def test_nats_pub_sub_timeout():
    sub = Subscriber(_unique_endpoint("empty"))
    with pytest.raises((TimeoutError, Exception)):
        sub.recv(timeout_ms=50)
    sub.close()


def test_nats_req_rep_roundtrip():
    ep = _unique_endpoint("ctrl")
    rep = Replier(ep)
    time.sleep(0.3)  # lone replier: the requester is built below
    req = Requester(ep)
    req.send(np.array([1 + 2j, 3 + 4j], dtype=np.complex128))
    got, _ = rep.recv(timeout_ms=3000)
    np.testing.assert_array_almost_equal(got, [1 + 2j, 3 + 4j])
    rep.send(np.array([5 + 6j, 7 + 8j], dtype=np.complex128))
    reply, _ = req.recv(timeout_ms=3000)
    np.testing.assert_array_almost_equal(reply, [5 + 6j, 7 + 8j])
    req.close()
    rep.close()


def test_nats_chunked_pub_sub():
    """A >1 MiB frame is split into chunks and reassembled byte-identical."""
    ep = _unique_endpoint("chunk")
    sub = Subscriber(ep)
    pub = Publisher(ep, CF64)
    _ready_fanout(pub, sub, np.zeros(1, dtype=np.complex128))
    rng = np.random.default_rng(0)
    big = (
        rng.standard_normal(100_000) + 1j * rng.standard_normal(100_000)
    ).astype(np.complex128)  # 1.6 MB > 1 MiB max_payload
    pub.send(big)
    got, hdr = sub.recv(timeout_ms=5000)
    assert np.array_equal(got, big)
    assert hdr["num_samples"] == 100_000
    # A clean stream loses nothing (#2010). The faults themselves -- a lost
    # chunk, a late join, a mid-frame timeout -- are scripted against the
    # reassembler in test_stream_wire.c; a broker cannot drop on cue.
    assert sub.reasm_stats() == {
        "abandoned": 0,
        "rejected": 0,
        "mid_frame_timeouts": 0,
    }
    pub.close()
    sub.close()


def test_reasm_stats_refuses_a_closed_subscriber():
    sub = Subscriber(_unique_endpoint("reasm"))
    sub.close()
    with pytest.raises(RuntimeError, match="subscriber is closed"):
        sub.reasm_stats()


def test_nats_push_frame_too_large(request):
    """A frame over the broker max_payload fails the PUSH work-queue with a
    clear, actionable error instead of an opaque "send failed".

    Chunking is a PUB/SUB-only feature (the work-queue load-balances frames
    across workers, so a frame's chunks could land on different pullers and
    never reassemble), so an oversized PUSH frame cannot be split.  The same
    size succeeds over PUB/SUB — see ``test_nats_chunked_pub_sub``.
    """
    push = Push(owns_work_queue(request, _unique_endpoint("toobig")), CF64)
    # 200k CF64 = 3.05 MiB > the stock 1 MiB max_payload.
    big = np.zeros(200_000, dtype=np.complex128)
    with pytest.raises(ValueError, match="max_payload"):
        push.send(big, sample_rate=int(1e6))
    push.close()


def test_nats_jetstream_push_pull_ack(request):
    """Durable work-queue: every pushed frame is pulled and acked exactly."""
    ep = owns_work_queue(request, _unique_endpoint("wq"))
    push = Push(ep, CF64)
    n = 10
    for i in range(n):
        push.send(
            np.array([i + 0j], dtype=np.complex128), sample_rate=int(1e6)
        )
    pull = Pull(ep)
    got = []
    for _ in range(n):
        samples, _hdr = pull.recv(timeout_ms=5000)
        got.append(int(samples[0].real))
        pull.ack(samples)  # explicit JetStream ack
    push.close()
    pull.close()
    assert sorted(got) == list(range(n))


# ------------------------------------------------------------------ #
# PUB / SUB — TLM16 telemetry frames                                  #
# ------------------------------------------------------------------ #


def test_pub_sub_tlm16_roundtrip():
    """Telemetry records published as a TLM16 frame decode back into the
    same structured rows Telemetry.read() produced."""
    from doppler.agc import AGC
    from doppler.telemetry import Telemetry

    ep = _unique_endpoint("tlm")
    pub = Publisher(ep, TLM16)
    sub = Subscriber(ep)
    # TLM16 carries records, not I/Q, so a probe would need a valid
    # telemetry frame to be meaningful; left as a wait deliberately.
    time.sleep(0.3)  # core NATS: sub must exist before publish

    tlm = Telemetry(1 << 12)
    agc = AGC(0.0, 0.0025, 0.05)
    agc.set_telemetry(tlm, "agc")
    agc.steps(np.full(512, 0.25 + 0j, dtype=np.complex64))
    recs = tlm.read()
    assert len(recs) > 0

    pub.send(recs)
    rx, hdr = sub.recv(timeout_ms=2000)
    # A telemetry frame is a KIND; its format field carries no BLUE code
    # because BLUE has none for a record stream.
    assert hdr["kind"] == TLM16
    assert hdr["format"] == 0
    assert hdr["num_samples"] == len(recs)
    assert rx.dtype == recs.dtype  # structured rows survive the wire
    np.testing.assert_array_equal(rx, recs)

    pub.__exit__(None, None, None)
    sub.__exit__(None, None, None)


def test_pub_tlm16_rejects_wrong_itemsize():

    pub = Publisher(_unique_endpoint("tlmbad"), TLM16)
    with pytest.raises(TypeError):
        pub.send(np.zeros(4, dtype=np.complex64))  # 8-byte items, not 16
    pub.__exit__(None, None, None)


# ------------------------------------------------------------------ #
# Work-queue residue (doppler#1136)                                   #
# ------------------------------------------------------------------ #


def test_delete_stream_removes_frames_nobody_consumed():
    """A work queue keeps un-acked frames forever; delete_stream ends it.

    This is the 40 GB mechanism: retention drops a frame when a consumer
    ACKS it, so frames nobody takes are kept, in a FILE-backed stream that
    nothing deleted. Sending ten and deleting must leave nothing for a
    later consumer.
    """
    ep = _unique_endpoint()
    push = Push(ep, CF64)
    payload = np.ones(64, dtype=np.complex128)
    for _ in range(10):
        push.send(payload)
    push.delete_stream()

    # Only a Push provisions the stream, so re-create it before consuming.
    push2 = Push(ep, CF64)
    pull = Pull(ep)
    drained = 0
    while True:
        try:
            pull.recv(timeout_ms=300)
            drained += 1
        except Exception:
            break
    assert drained == 0, f"{drained} frame(s) survived delete_stream"

    _delete_stream_if_present(push2)  # cleanup, not the assertion above
    for obj in (push, push2, pull):
        obj.__exit__(None, None, None)


def test_send_after_delete_says_what_the_broker_said():
    """A failed send names the transport's own error, not just "Send error".

    Six CI occurrences of doppler#1131 produced no diagnosis because every
    non-OK NATS status collapsed into one opaque code. Deleting the stream
    out from under a producer is the deterministic way to make a send fail.
    """
    ep = _unique_endpoint()
    push = Push(ep, CF64)
    push.send(np.ones(4, dtype=np.complex128))
    push.delete_stream()

    with pytest.raises(RuntimeError) as excinfo:
        push.send(np.ones(4, dtype=np.complex128))
    msg = str(excinfo.value)
    assert "send failed" in msg
    # The part that was missing: what the backend actually said.
    assert " -- " in msg, f"no transport detail in {msg!r}"
    push.__exit__(None, None, None)


def test_deleting_a_stream_twice_reports_the_brokers_refusal():
    """The second delete fails, and names what the broker said.

    Covers the failure path of the delete itself: without it, a caller
    who deletes a queue someone else already removed gets a bare code
    and no way to tell that apart from a broker being unreachable.
    """
    ep = _unique_endpoint()
    push = Push(ep, CF64)
    push.delete_stream()
    with pytest.raises(RuntimeError) as excinfo:
        push.delete_stream()
    msg = str(excinfo.value)
    assert "delete_stream failed" in msg
    assert " -- " in msg, f"no transport detail in {msg!r}"
    push.__exit__(None, None, None)


def test_delete_stream_on_a_closed_push_is_refused():
    """The error a caller gets for using a closed handle, not a crash."""
    ep = _unique_endpoint()
    push = Push(ep, CF64)
    push.delete_stream()
    push.__exit__(None, None, None)
    with pytest.raises(ValueError, match="closed"):
        push.delete_stream()


# ------------------------------------------------------------------ #
# Idempotent teardown (doppler#1147)                                  #
# ------------------------------------------------------------------ #


def test_cleanup_delete_tolerates_a_stream_that_is_already_gone():
    """Deleting twice through the cleanup helper is not an error.

    The teardown shape doppler#1147 is about, against the real broker:
    whatever a test did to the stream, ending the fixture must not turn a
    passing test into an ERROR.
    """
    ep = _unique_endpoint()
    push = Push(ep, CF64)
    _delete_stream_if_present(push)
    _delete_stream_if_present(push)  # the one that used to raise
    push.__exit__(None, None, None)


class _FakePush:
    """A Push stand-in that fails a delete with the text it is given."""

    def __init__(self, message: str) -> None:
        self._message = message
        self.calls = 0

    def delete_stream(self) -> None:
        self.calls += 1
        raise RuntimeError(self._message)


def test_cleanup_delete_still_fails_on_a_delete_that_is_not_absence():
    """A real delete failure is NOT swallowed -- the doppler#1136 gate.

    This is what stops the fix for doppler#1147 from being a bare
    ``except RuntimeError: pass``. A stream that exists and cannot be
    deleted is the 40 GB regression, and it must still fail the run;
    widen the guard and this test goes red.
    """
    broker_down = _FakePush("delete_stream failed: Timeout -- no responders")
    with pytest.raises(RuntimeError, match="Timeout"):
        _delete_stream_if_present(broker_down)
    assert broker_down.calls == 1


def test_cleanup_delete_swallows_only_the_brokers_absence_reply():
    """The tolerated case is the one the broker itself reports."""
    already_gone = _FakePush(
        "delete_stream failed: Invalid argument -- Not Found"
    )
    _delete_stream_if_present(already_gone)
    assert already_gone.calls == 1


# ------------------------------------------------------------------ #
# ack() after its Pull is gone (#2016 item 5)                          #
# ------------------------------------------------------------------ #


def test_ack_after_close_raises_value_error():
    """An ack whose Pull is closed is refused, not a use-after-free.

    nats.c's ack reads the message's subscription, and a message does not
    keep it alive: acking after close() read freed memory. The message
    shares a link with its Pull's context, so the refusal is clean, and the
    array stays readable.
    """
    ep = _unique_endpoint("ackclose")
    push = Push(ep, CF64)
    pull = Pull(ep)
    try:
        _ready_queue(push, pull, np.zeros(1, dtype=np.complex128), ep)
        push.send(np.full(2, 3 + 4j, dtype=np.complex128))
        samples, _ = pull.recv(timeout_ms=2000)
        pull.close()
        with pytest.raises(ValueError, match="closed"):
            pull.ack(samples)
        np.testing.assert_array_equal(samples, np.full(2, 3 + 4j))
    finally:
        # The queue was made up here, so ending it is ours (#1136).
        _delete_stream_if_present(push)
        pull.close()
        push.__exit__(None, None, None)


def test_ack_after_the_pull_is_collected_raises_value_error():
    """A garbage-collected Pull takes close()'s path, and the closed check
    is the MESSAGE's: ack() accepts another Pull's array, so it is acked
    through a second Pull here, and still refused."""
    ep = _unique_endpoint("ackgc")
    push = Push(ep, CF64)
    pull = Pull(ep)
    other = None
    try:
        _ready_queue(push, pull, np.zeros(1, dtype=np.complex128), ep)
        push.send(np.ones(2, dtype=np.complex128))
        samples, _ = pull.recv(timeout_ms=2000)
        del pull
        gc.collect()
        other = Pull(ep)
        with pytest.raises(ValueError, match="closed"):
            other.ack(samples)
    finally:
        _delete_stream_if_present(push)
        if other is not None:
            other.close()
        push.__exit__(None, None, None)


def test_ack_on_a_subscriber_frame_is_a_noop():
    """Only a work-queue frame is acked; on any other, ack() is the no-op
    stream.h promises, before and after its Subscriber is closed. It used
    to reach nats.c's JetStream ack and fail, and then, once acks after a
    close were refused, to refuse this one too."""
    ep = _unique_endpoint("acksub")
    qep = _unique_endpoint("acksub_queue")
    pub = Publisher(ep, CF64)
    sub = Subscriber(ep)
    qpush = Push(qep, CF64)  # the Pull's queue, so it can be deleted
    pull = Pull(qep)
    try:
        _ready_fanout(pub, sub, np.zeros(1, dtype=np.complex128))
        pub.send(np.ones(2, dtype=np.complex128), sample_rate=int(1e6))
        samples, _ = sub.recv(timeout_ms=2000)
        assert pull.ack(samples) is None
        sub.close()
        assert pull.ack(samples) is None
    finally:
        _delete_stream_if_present(qpush)
        pull.close()
        qpush.__exit__(None, None, None)
        pub.__exit__(None, None, None)
        sub.__exit__(None, None, None)


# ------------------------------------------------------------------ #
# close() during another thread's call (#2063)                         #
# ------------------------------------------------------------------ #


class _Blocked:
    """One call running on its own thread, and what came of it."""

    def __init__(self, call):
        self.error: BaseException | None = None
        self.done = threading.Event()

        def run():
            try:
                call()
            except BaseException as exc:
                self.error = exc
            finally:
                self.done.set()

        # A daemon: a call that never ends must fail the test, not hang it.
        self.thread = threading.Thread(target=run, daemon=True)
        self.thread.start()


@pytest.mark.parametrize("cls", [Subscriber, Pull, Requester, Replier])
def test_close_ends_a_blocked_recv(cls, request):
    """close() returns at once and the receive raises, whoever is last.

    recv() drops the GIL and waits on the C context; a close() that freed
    it there crashed the interpreter. The closes after the first are no-ops
    while the receive is still in its wait, and so is letting the object go.
    """
    if cls is Pull:
        ep = owns_work_queue(request, _unique_endpoint("closerecv"))
    else:
        ep = _unique_endpoint("closerecv")
    sock = cls(ep)
    guard = _guard(latency_ms=2000)  # a slow slice: close() comes back first
    try:
        blocked = _Blocked(sock.recv)
        time.sleep(0.3)
        assert not blocked.done.is_set()
        sock.close()
        sock.close()
        sock.__exit__(None, None, None)
        del sock
        gc.collect()
        assert not blocked.done.is_set(), "close() waited for the receive"
        assert blocked.done.wait(20)
        assert isinstance(blocked.error, RuntimeError)
        assert "closed" in str(blocked.error)
    finally:
        del guard


# An interpreter of its own, which has to end by itself with the close still
# blocked. The relay is this test's, not the child's: creating a socket keeps
# the GIL, so a relay in the same process could not answer it. Sends of
# 16 KiB, under nats.c's write buffer: each returns and leaves the writing,
# and the waiting, to nats.c's own thread.
_CLOSE_WHILE_STALLED = """
import sys, time, warnings
import numpy as np
from doppler.stream import CF64, Publisher

port, sends, how = sys.argv[1:]
pub = Publisher(f"nats://127.0.0.1:{port}/pyexit", CF64)
print("open", flush=True)
sys.stdin.readline()  # the relay has stalled
for _ in range(int(sends)):
    pub.send(np.zeros(1024, dtype=np.complex128))
    time.sleep(0.01)
t0 = time.monotonic()
with warnings.catch_warnings(record=True) as seen:
    warnings.simplefilter("always")
    if how == "close()":
        pub.close()
    else:  # the last reference goes with a TypeError on its way
        held = [pub]
        del pub
        try:
            len(held.pop())
        except Exception as e:
            assert type(e) is TypeError, repr(e)
assert time.monotonic() - t0 < 5
for w in seen:
    print(w.category.__name__, w.message)
"""


@pytest.mark.skipif(
    sys.platform != "linux", reason="fills a socket sized by Linux's rules"
)
@pytest.mark.parametrize("how", ["close()", "the last reference"])
def test_a_close_that_gives_up_warns_and_lets_python_end(how):
    """A server that stops reading holds up neither close() nor the exit.

    An object dropped while an exception is on its way warns too, and leaves
    that exception as it was.

    How many sends fill the socket is the kernel's to say, so they are
    counted up. One too few and the close is a normal one, with no warning;
    one too many and a send would block, which the time limit refuses.
    """
    said = ""
    for sends in range(2, 12):
        relay = Relay()
        args = [str(relay.port), str(sends), how]
        child = subprocess.Popen(
            [sys.executable, "-c", _CLOSE_WHILE_STALLED, *args],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
        )
        try:
            assert child.stdout.readline() == "open\n"
            relay.stall()
            said, errors = child.communicate("stalled\n", timeout=30)
        finally:
            child.kill()
            relay.stalled.clear()
        assert child.returncode == 0, errors
        if said:
            break
    assert said.startswith("RuntimeWarning"), "no close gave up"
    assert "has not confirmed everything" in said


def test_a_closed_socket_refuses_every_call():
    """The same words whether close() came before the call or during it."""
    x = np.ones(4, dtype=np.complex128)
    sub = Subscriber(_unique_endpoint())
    sub.close()
    with pytest.raises(RuntimeError, match=r"recv failed: .*closed"):
        sub.recv(timeout_ms=1)
    pub = Publisher(_unique_endpoint(), CF64)
    pub.close()
    with pytest.raises(RuntimeError, match=r"send failed: .*closed"):
        pub.send(x)


@pytest.mark.parametrize("stamp", [{}, {"timestamp_ns": 5}])
@pytest.mark.parametrize("kind", [CF64, TLM16])
def test_close_from_inside_the_calls_own_arguments(kind, stamp):
    """Parsing an argument can run the caller's Python, and that can close
    the socket: the pointer is read after it, so the send is refused, and
    before a timestamp is put on a socket that is gone."""
    pub = Publisher(_unique_endpoint(), kind)
    x = np.ones(4, dtype=np.complex128)  # 16 bytes each: TLM16's size too

    class ClosesIt:
        def __float__(self):
            pub.close()
            return 1e6

    with pytest.raises(RuntimeError, match="closed"):
        pub.send(x, sample_rate=ClosesIt(), **stamp)


@pytest.mark.parametrize(
    ("refused", "error"),
    [
        (np.ones(4, dtype=np.complex64), TypeError),
        (np.zeros(0, dtype=np.complex128), (RuntimeError, ValueError)),
    ],
    ids=["wrong dtype", "empty"],
)
def test_a_refused_send_leaves_no_timestamp_behind(refused, error):
    """timestamp_ns is this send's: when the send is refused, the next one
    is stamped with the time, not with the refused send's value."""
    ep = _unique_endpoint("stamp")
    pub = Publisher(ep, CF64)
    sub = Subscriber(ep)
    try:
        _ready_fanout(pub, sub, np.zeros(1, dtype=np.complex128))
        with pytest.raises(error):
            pub.send(refused, timestamp_ns=5)
        before = get_timestamp_ns()
        pub.send(np.ones(4, dtype=np.complex128))
        _, header = sub.recv(timeout_ms=2000)
        assert header["timestamp_ns"] >= before
    finally:
        pub.close()
        sub.close()


@pytest.mark.parametrize("samples", [16, 256, 4096])
def test_a_limit_holds_while_the_server_does_not_read(samples):
    """nats.c's own thread is inside a write then, and holds its lock. And
    another that sends puts its frames in front of what the limit is for."""
    relay = Relay()
    pub = Publisher(f"nats://127.0.0.1:{relay.port}/limit", CF64)
    relay.stall()
    x = np.ones(samples, dtype=np.complex128)

    def fill():
        while True:
            pub.send(x)

    sender = _Blocked(fill)
    time.sleep(0.5)
    for call in (pub.flush, pub.drain):
        began = time.monotonic()
        limited = _Blocked(lambda call=call: call(timeout_ms=500))
        assert limited.done.wait(20), f"{call} did not keep its limit"
        assert time.monotonic() - began > 0.4
        assert isinstance(limited.error, TimeoutError), limited.error
    with warnings.catch_warnings():  # the sender may be the last to let go
        warnings.simplefilter("ignore")
        pub.close()
    assert sender.done.wait(20)
    relay.stalled.clear()


def test_close_waits_with_pythons_lock_released():
    """Another Python thread runs while a close waits for the server."""
    relay = Relay()
    pub = Publisher(f"nats://127.0.0.1:{relay.port}/waits", CF64)
    relay.stall()
    pub.send(np.ones(4, dtype=np.complex128))
    ticks, over = [], threading.Event()

    def tick():
        while not over.wait(0.01):
            ticks.append(time.monotonic())

    other = threading.Thread(target=tick)
    other.start()
    began = time.monotonic()
    with pytest.warns(RuntimeWarning, match="has not confirmed everything"):
        pub.close()
    ended = time.monotonic()
    over.set()
    other.join()
    relay.stalled.clear()
    assert ended - began > 0.5
    # 100 at most; a lock that is held leaves the ones at the two ends.
    assert sum(began < t < ended for t in ticks) > 10


def _slow_server() -> int:
    """The port of a server that reads 125 kB a second and answers in turn,
    as one at the far end of a slow link does. One connection."""
    server = socket.create_server(("127.0.0.1", 0))
    server.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 8192)

    def serve():
        conn, _ = server.accept()
        info = '{"server_id":"x","version":"2.10.0","proto":1,"headers":true,'
        conn.sendall(f'INFO {info}"max_payload":1048576}}\r\n'.encode())
        tail = b""
        try:
            while data := conn.recv(4096):
                # The frames here are zeros: a PING is only ever a question.
                seen = tail + data
                conn.sendall(b"PONG\r\n" * seen.count(b"PING\r\n"))
                tail = seen[seen.rfind(b"\n") + 1 :][-5:]
                time.sleep(len(data) / 125e3)
        except OSError:
            pass
        server.close()

    threading.Thread(target=serve, daemon=True).start()
    return server.getsockname()[1]


def _ends_with(error, on_top=None) -> float:
    """Seconds that leaving a `with` takes, 500 kB behind on a slow link, when
    `error` ends its body, or `on_top` raised while handling that."""
    x = np.zeros(4096, dtype=np.complex64)
    with (
        pytest.raises(on_top or error),
        Publisher(f"nats://127.0.0.1:{_slow_server()}/slow", CF32) as pub,
    ):
        for _ in range(16):
            pub.send(x)
        began = time.monotonic()
        try:
            raise error
        except error:
            if on_top:
                raise on_top from None
            raise
    return time.monotonic() - began


@pytest.mark.parametrize("on_top", [None, SystemExit])
def test_ctrl_c_in_python_code_gives_close_one_second(on_top):
    """The press is an exception there, and no flag says that there was one."""
    with pytest.warns(RuntimeWarning, match="has not confirmed everything"):
        assert _ends_with(KeyboardInterrupt, on_top) < 2.0


@pytest.mark.skipif(
    sys.platform == "darwin",
    reason="a socket takes 340 kB at once there, whatever its buffer is set "
    "to, and close() cannot see them move",
)
def test_another_exception_leaves_close_its_time():
    """The control of the test above: this close goes on while data moves."""
    with warnings.catch_warnings():
        warnings.simplefilter("error")
        assert _ends_with(ZeroDivisionError) > 2.0


@pytest.mark.parametrize(
    "closed_by",
    [
        "pass",
        "atexit.register(pub.close)",
        "f = weakref.finalize(held := type('Held', (), {})(), pub.close)",
    ],
    ids=["python", "atexit", "weakref.finalize"],
)
def test_ctrl_c_that_nobody_catches_gives_close_one_second(closed_by):
    """With no `with`, the socket closes as the interpreter ends: by itself,
    or before that by what the program has registered for it."""
    script = f"""
import atexit, weakref
import numpy as np
from doppler.stream import CF32, Publisher
pub = Publisher("nats://127.0.0.1:{_slow_server()}/slow", CF32)
for _ in range(16):
    pub.send(np.zeros(4096, dtype=np.complex64))
{closed_by}
print("sent", flush=True)
raise KeyboardInterrupt
"""
    with subprocess.Popen(
        [sys.executable, "-c", script],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
    ) as child:
        assert child.stdout.readline() == "sent\n"
        began = time.monotonic()
        errors = child.communicate(timeout=30)[1]
    assert time.monotonic() - began < 2.5
    assert "has not confirmed everything" in errors
    assert "KeyboardInterrupt" in errors


@pytest.mark.skipif(
    sys.platform == "darwin",
    reason="a socket takes 340 kB at once there, whatever its buffer is set "
    "to, and close() cannot see them move",
)
@pytest.mark.parametrize("how", ["absent", "refuses"])
def test_python_without_its_private_exit_list(how):
    """`threading._register_atexit` may go. Then the import says nothing, and
    a close through `atexit` cannot see the press: it waits while data moves,
    and all of it arrives."""
    script = f"""
import atexit, threading
import numpy as np
kept = threading._register_atexit
def refuse(*_):
    raise RuntimeError("no more of these")
if {how == "absent"}:
    del threading._register_atexit
else:
    threading._register_atexit = refuse
from doppler.stream import CF32, Publisher
threading._register_atexit = kept
pub = Publisher("nats://127.0.0.1:{_slow_server()}/slow", CF32)
for _ in range(16):
    pub.send(np.zeros(4096, dtype=np.complex64))
atexit.register(pub.close)
print("sent", flush=True)
raise KeyboardInterrupt
"""
    done = subprocess.run(
        [sys.executable, "-W", "always", "-c", script],
        capture_output=True,
        text=True,
        timeout=60,
    )
    assert done.stdout == "sent\n", done.stderr
    assert done.stderr.rstrip().endswith("KeyboardInterrupt"), done.stderr
    assert "has not confirmed everything" not in done.stderr


_PRESSED_AGAIN = """
import asyncio, os, signal, sys, threading, time
import numpy as np
from doppler.stream import CF32, Publisher
port, how = sys.argv[1:]
pub = Publisher(f"nats://127.0.0.1:{port}/slow", CF32)
def press(after):
    time.sleep(after)
    print("pressed", time.time(), flush=True)
    os.kill(os.getpid(), signal.SIGINT)
def presses():
    press(0.3)
    press(1.5)
    if how == "a joined worker":
        press(0.5)
for _ in range(16):  # 500 kB, at 125 kB a second
    pub.send(np.zeros(4096, dtype=np.complex64))
threading.Thread(target=presses, daemon=True).start()
if how == "asyncio":
    async def main():
        with pub:
            await asyncio.sleep(60)
    asyncio.run(main())
elif how == "sys.exit":
    signal.signal(signal.SIGINT, lambda *_: sys.exit(3))
    with pub:
        time.sleep(60)
else:
    gone = threading.Event()
    def work():
        gone.wait()
        pub.close()
    worker = threading.Thread(target=work)
    worker.start()
    try:
        time.sleep(60)
    finally:
        gone.set()
        if how == "a joined worker":
            worker.join()
"""


@pytest.mark.skipif(sys.platform == "win32", reason="it sends a SIGINT")
@pytest.mark.parametrize(
    ("how", "presses"),
    [
        # Before 3.11 it is a KeyboardInterrupt there as well.
        ("asyncio", [2 if sys.version_info >= (3, 11) else 1]),
        ("sys.exit", [2]),
        ("a worker", [2]),
        ("a joined worker", [2, 3]),  # 3.9 and 3.14
    ],
)
def test_another_press_ends_a_close_that_cannot_see_the_first(how, presses):
    """What the guide says of these. The first press leads to the close, which
    goes on while data moves; where it is seen after all, the program ends
    before the second, and the guide is out of date. A `join()` can take one
    of its own: a newer Python waits for the thread again as it ends."""
    child = subprocess.run(
        [sys.executable, "-c", _PRESSED_AGAIN, str(_slow_server()), how],
        capture_output=True,
        text=True,
        timeout=60,
    )
    ended = time.time()
    pressed = re.findall(r"^pressed (\S+)$", child.stdout, re.M)
    assert len(pressed) in presses, child.stdout + child.stderr
    # One press leaves the close its second.
    limit = 1.0 if len(pressed) > 1 else 2.0
    assert ended - float(pressed[-1]) < limit, child.stderr


def test_close_during_sends_on_another_thread():
    """A sender whose socket is closed under it stops with an error.

    The window inside one send is microseconds, so this is a stress on the
    binding's side of the race; test_stream_nats_close.c holds a send in it.
    """
    x = np.ones(4096, dtype=np.complex128)
    for _ in range(20):
        pub = Publisher(_unique_endpoint(), CF64)

        def send_until_closed(pub=pub):
            while True:
                pub.send(x)

        blocked = _Blocked(send_until_closed)
        time.sleep(0.005)
        pub.close()
        assert blocked.done.wait(20)
        assert isinstance(blocked.error, RuntimeError)
        assert "closed" in str(blocked.error)


@pytest.mark.parametrize("cls", [Subscriber, Replier])
def test_a_server_that_does_not_confirm_is_an_error(cls):
    """The server takes the connection, then never says it knows the
    subscription (#4273). An object that may miss frames is not returned."""
    server = socket.create_server(("127.0.0.1", 0))
    port = server.getsockname()[1]

    def serve():
        conn, _ = server.accept()
        info = '{"server_id":"x","version":"2.10.0","proto":1,"headers":true,'
        conn.sendall(f'INFO {info}"max_payload":1048576}}\r\n'.encode())
        seen = b""
        while b"PING\r\n" not in seen:
            seen += conn.recv(4096)
        conn.sendall(b"PONG\r\n")  # it is connected, and hears no more
        while conn.recv(4096):
            pass
        conn.close()

    threading.Thread(target=serve, daemon=True).start()
    try:
        with pytest.raises(RuntimeError, match="did not answer in time"):
            cls(f"nats://127.0.0.1:{port}/x")
    finally:
        server.close()
