---
description: "Move sample blocks between processes or hosts over NATS: publish/subscribe, push/pull and request/reply, one wire format, and stopping a blocked receive."
---

# Streaming over NATS

[`doppler.stream`][doppler.stream] moves sample blocks between processes (or hosts) over
NATS, in three subject-based patterns that share **one wire format** — a
`dp_header_t` (sample rate, centre frequency, sample type, an auto
`timestamp_ns`, and a per-socket `sequence` counter) followed by the raw
sample bytes. Because the header is shared, a C transmitter and a Python
receiver interoperate freely.

Every pattern needs a `nats-server` reachable at the endpoint's
`host:port` — plain `nats-server` is enough for PUB/SUB and REQ/REP;
PUSH/PULL rides the JetStream work-queue tier, so start it with
`nats-server -js` ([NATS Broker](../install/broker.md) installs and runs one). Endpoints are `nats://host:port/subject`.

Source:
[`src/doppler/stream/__init__.py`](https://github.com/doppler-dsp/doppler/blob/v0.96.0/src/doppler/stream/__init__.py)

For the C side and a runnable end-to-end walk-through, see the
[Streaming examples](../gallery/streaming.md).

## Socket patterns

| Pattern   | Sender      | Receiver     | NATS tier            | Use                                     |
| --------- | ----------- | ------------ | -------------------- | --------------------------------------- |
| PUB / SUB | `Publisher` | `Subscriber` | Core NATS            | fan-out broadcast; subscribers may drop |
| PUSH/PULL | `Push`      | `Pull`       | JetStream work-queue | load-balanced pipeline; durable, acked  |
| REQ / REP | `Requester` | `Replier`    | NATS request/reply   | request/response (lock-step)            |

Every socket is a **context manager** and releases the GIL while blocked
waiting on NATS, so receive loops thread cleanly. The sender's
`sample_type` fixes the NumPy dtype on both ends:

| Constant | BLUE code | dtype              | layout                       |
| -------- | --------- | ------------------ | ---------------------------- |
| `CF32`   | `"CF"`    | `numpy.complex64`  | complex I/Q                  |
| `CF64`   | `"CD"`    | `numpy.complex128` | complex I/Q                  |
| `CI8`    | `"CB"`    | `numpy.int8`       | interleaved I/Q, length `2n` |
| `CI16`   | `"CI"`    | `numpy.int16`      | interleaved I/Q, length `2n` |
| `CI32`   | `"CL"`    | `numpy.int32`      | interleaved I/Q, length `2n` |

A format's value **is** its two-character Midas BLUE code, packed
little-endian — the same characters the same samples get in a BLUE file,
so nothing translates between the wire and the file. `TLM16` is the
exception in the same argument slot: it is a frame *kind*, not a sample
format (telemetry records, Publisher only — see
[Telemetry][doppler.telemetry.Telemetry]), because BLUE has no code for a record
stream.

`recv()` returns `(samples, header)` where `header` is a dict of the
decoded `dp_header_t` fields: `format`, `kind`, `version`, `flags`,
`data_rep`, `payload_bytes`, `sequence`, `timestamp_ns`, `sample_rate`,
`center_freq` and `num_samples`. The full byte layout, and what a
receiver validates before handing anything back, is in
[Design: Streaming](../design/streaming.md).

## PUB / SUB — broadcast

The publisher fans out to every subscriber on the subject; a slow
subscriber drops frames rather than back-pressuring the sender. Core NATS
has no backlog, so a subscriber must already be listening before the
publish — start the `Subscriber` first (or add a brief warm-up sleep).

<!-- docs-snippet: broker=publishes and receives one CF64 burst over NATS; needs a broker on :4222 -->

```python
import time
import numpy as np
from doppler.stream import Publisher, Subscriber, CF64

# receiver: subscribe first. Core NATS drops a frame sent before the
# subscription reaches the broker, so give it a moment.
with Subscriber("nats://127.0.0.1:4222/iq") as sub:
    time.sleep(0.5)

    # transmitter
    with Publisher("nats://127.0.0.1:4222/iq", CF64) as pub:
        iq = np.exp(2j * np.pi * 1e3 * np.arange(1000) / 1e6)   # complex128
        pub.send(iq, sample_rate=1e6, center_freq=2.4e9)
        # A send returns once the client holds the frame. The end of the
        # `with` closes, and that waits until the server has it.

    samples, header = sub.recv(timeout_ms=1000)
    assert len(samples) == 1000
    assert header["sample_rate"] == 1e6
    print(header["sample_rate"], header["sequence"], len(samples))
```

## PUSH / PULL — pipeline

PUSH publishes onto a durable JetStream work-queue subject; JetStream
load-balances each frame to exactly one connected PULL worker, giving a
back-pressured, at-least-once work queue. Call `Pull.ack()` once a frame
has been fully processed. Requires a JetStream-enabled broker
(`nats-server -js`).

<!-- docs-snippet: skip=blocking two-endpoint NATS recv; see stream tests -->

```python
import numpy as np
from doppler.stream import Push, Pull, CF64

with Push("nats://127.0.0.1:4222/work", CF64) as push:
    push.send(np.zeros(4096, dtype=np.complex128), sample_rate=1e6)

with Pull("nats://127.0.0.1:4222/work") as pull:
    samples, header = pull.recv()       # blocks until a frame arrives
    pull.ack(samples)
```

A worker may hold `WORK_QUEUE_MAX_ACK_PENDING` frames delivered and not
yet acked. Past that, the server hands it no new frames, only
redeliveries of the pending ones, each an AckWait after the last, so a
worker that never acks stalls at exactly that count. An ack is
fire-and-forget, so a lost one is a redelivery too: the header's
`sequence`, which counts each producer's frames from 0, is how a worker
can tell one from a new frame.

### A pipeline of blocks

The `doppler compose` CLI builds a pipeline from exactly this pattern: each
stage runs as its own process, joined to the next by a PUSH/PULL subject.
A stage is a [`Block`][doppler.cli.Block], its settings a
[`BlockConfig`][doppler.cli.BlockConfig] (a pydantic model with defaults),
and [`register`][doppler.cli.register] makes it reachable by name.
[CLI & Pipelines](../cli/index.md) walks through writing one, and
`python -m doppler.examples.custom_block_demo` runs one.

## REQ / REP — request/response

A `Requester` sends a sample block and blocks for the `Replier`'s response;
the two alternate strictly, over NATS's native request/reply.

<!-- docs-snippet: skip=blocking two-endpoint NATS recv; see stream tests -->

```python
import numpy as np
from doppler.stream import Requester, Replier, CF64

# server: receive a request, send a reply
with Replier("nats://127.0.0.1:4222/ctrl", CF64) as rep:
    req, header = rep.recv()
    rep.send(req * 2)                   # echo-and-scale, say

# client: send, then receive the reply
with Requester("nats://127.0.0.1:4222/ctrl", CF64) as req:
    req.send(np.ones(256, dtype=np.complex128), sample_rate=1e6)
    resp, header = req.recv()
```

Start them in any order. `recv()` waits until somebody replies, and a `Replier`
that starts later still gets the request, never twice. With `timeout_ms` it
raises `TimeoutError` instead, which says so if nobody replies. If the server is
gone or does not answer, `recv()` waits 10 s for it, then raises `RuntimeError`.
Ctrl+C ends each of these waits at once.

**Without a limit, `recv()` can wait forever**: if the `Replier` took the request
and ended before it answered, or if the connection broke just while the request
was under way. Give `timeout_ms`, and send again after it.

**After a `recv()` that waited and got no answer, a new `send()` throws away the answers
to everything sent before it.** So a late answer is never taken for the next one's. If you
send at a steady pace and look for answers in between, use `timeout_ms=0`, which gives
nothing up, or a limit longer than an answer takes: a short one loses the answers
that are still under way. While nobody replies, one request can wait. A second `send()`
sends nothing and raises `RuntimeError`, until the first is answered or given up.

## Timestamps

`get_timestamp_ns()` returns the same `CLOCK_REALTIME` nanosecond stamp the
senders embed in each header, so a receiver can compute end-to-end latency
against `header["timestamp_ns"]`.

## Closing a socket from another thread

`close()` may be called while another thread is blocked in `recv()`, or is
in the middle of a `send()`. It does not wait for that call. The `recv()`
raises `RuntimeError` within about 100 ms (the interrupt latency). So does a
`send()` that is waiting for the server, and its frame may not have arrived. An
`ack()` runs to its own end, and every later call on the socket raises.

## What close() waits for

`close()` returns once the server has everything you sent, usually in
milliseconds. On a slow link it waits for as long as data is moving. It gives up
when nothing has moved for a second, or when the connection breaks, and warns
with a `RuntimeWarning`.

**Ctrl+C ends the program within about a second**, on a slow link too. Pressed
during `close()`, it ends the wait. Pressed before, it leaves `close()` one second
for what is still on its way, when that is called from the `with`, `finally` or
`except` the press leads to, or when nothing catches the press. So close inside
the `with` or the `except`, and one press is enough. If your program catches it,
goes on and closes later, that `close()` is an ordinary one: press again to end
it.

**Three programs may need a second press on a slow link**, for `close()` cannot
see the first one there, and goes on for as long as data is moving:

- one that runs under `asyncio.run()`, from Python 3.11 on,
- one whose own `SIGINT` handler calls `sys.exit()`,
- one that closes on another thread, where a `join()` of that thread can take one
    press more: newer Pythons wait for it again as they end.

A `send()`, `send_eos()`, `flush()` or `drain()` in that `finally` or `except` ends
too. They and the `close()` after them have that one second together.

The warning means "not confirmed", not "lost": all of it may still have arrived.
For a `Pull` it is an `ack()` that may be missing, so the server may deliver the
frame again and a worker must expect the same frame twice. A `Publisher`'s last
frames may be gone.

**Through a tunnel such as `ssh -L`, call `drain(timeout_ms)` first**, with the
time it may take. `close()` may not see the data move there: a tunnel takes it in
large steps. It then gives up, with its warning, and the end is lost.

<!-- docs-snippet: broker=blocks a receive and closes its socket; needs a broker on :4222 -->

```python
import threading
import time

from doppler.stream import Subscriber

sub = Subscriber("nats://127.0.0.1:4222/quiet")
ended = []


def receive():
    try:
        while True:
            samples, header = sub.recv()  # no timeout: blocks
    except RuntimeError as exc:
        ended.append(str(exc))


worker = threading.Thread(target=receive)
worker.start()
time.sleep(0.2)
sub.close()
worker.join()
assert "closed" in ended[0]
```

In C the same holds for a call in progress: a receive returns
`DP_ERR_CLOSED`. A thread that will call *again* needs one thing more,
because between two calls it has only a pointer: give it a hold with
[`dp_ctx_retain()`](../c-api/group__utils.md) before it starts, and let it
call `dp_ctx_release()` when its loop ends.

To stop every wait in the process at once, as Ctrl+C does, use the interrupt
below.

## Stopping a blocked receive

The interrupt is no longer part of this module. It was never a streaming
feature — the same flag ends a ring wait and a capture read — so it now
lives on its own, as an object rather than as six free functions:

```python
import numpy as np

from doppler.interrupt import Interrupt

it = Interrupt(np.array([], dtype=np.int32))

# Requested from another thread. Ctrl+C needs none of this: it ends a
# blocked call by itself. A Subscriber.recv() blocked in the NATS client raises
# KeyboardInterrupt; so does a ring wait, and so does a capture read.
it.interrupt()
assert it.interrupted()
it.resume()
```

`doppler.stream.interrupt_on_sigint()`, `interrupt()`, `resume()`,
`interrupted()`, `set_interrupt_latency_ms()` and `interrupt_latency_ms()`
are **gone**, not deprecated. See [Stopping a Run](interrupt.md) for the
object that replaces them and
[Ending a wait](../design/io-termination.md) for the contract it serves on
all three transports.
