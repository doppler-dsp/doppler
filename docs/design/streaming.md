---
description: "the transport contract: the 64-byte dp_header_t envelope every role shares, how a frame too big for the broker is chunked and reassembled, the subjects and JetStream objects derived from an endpoint, and who owns which buffer"
---

# Streaming — one envelope, six roles, two planes

doppler's transport moves framed sample blocks between threads, processes,
and hosts over NATS. Every frame — whatever the role, whatever the sample
type — is one 64-byte `dp_header_t` followed by raw payload bytes, so a C
transmitter and a Python subscriber are the same participant seen twice.

This page owns the **contract**: what is on the wire, which subjects carry
it, who owns which buffer, and what the layer does not promise. It is the
page to read before writing a receiver that is not doppler's own.

- Calling the API: [Python Streaming API][doppler.stream] and
    [`native/inc/doppler/stream/stream.h`](../c-api/stream_8h.md)
- Runnable both-sides walk-throughs, network topologies, troubleshooting:
    [Streaming examples](../gallery/streaming.md)
- The telemetry payload that rides the same envelope:
    [Telemetry](telemetry.md)

Historical rationale — why NATS at all, and the ZMQ-era benchmarks that
decided it — is kept in
[the streaming roadmap](../dev/archive/streaming-roadmap.md) and
[the transport migration](../dev/archive/nats-jetstream-transport-migration.md).
Both are archives: ZMQ is gone, and NATS is the sole transport.

______________________________________________________________________

## 1. Two planes, one envelope

The layer serves two workloads whose figures of merit have nothing to do
with each other, and the split explains almost every design choice below.

|                | **I/Q firehose**                   | **status / control**   |
| -------------- | ---------------------------------- | ---------------------- |
| carries        | sample blocks                      | small messages, Hz–kHz |
| metric         | throughput, sustained              | delivery semantics     |
| roles          | PUSH/PULL, PUB/SUB                 | REQ/REP, PUB/SUB       |
| tolerates loss | a display can; a work queue cannot | no                     |

What both need is the *same* framing, because the same block flows from a
firehose into a control reply without being re-encoded. So there is one
`dp_header_t` and one magic, and the plane shows up as a choice of role,
not as a second format.

The cost is stated rather than hidden: every send copies. NATS takes one
contiguous buffer, and the header and payload are separate allocations
until then, so `nats_publish_framed` mallocs `header + payload` and
memcpys both. Receive is zero-copy; send is not, and cannot be without a
scatter-gather transport.

______________________________________________________________________

## 2. Roles and tiers

Six roles, three patterns, two NATS tiers:

| Role | C handle    | Python       | NATS tier    | Delivery                    |
| ---- | ----------- | ------------ | ------------ | --------------------------- |
| PUB  | `dp_pub_t`  | `Publisher`  | core         | at-most-once, fan-out       |
| SUB  | `dp_sub_t`  | `Subscriber` | core         | lossy on a slow consumer    |
| PUSH | `dp_push_t` | `Push`       | JetStream    | server-acked, persisted     |
| PULL | `dp_pull_t` | `Pull`       | JetStream    | at-least-once, explicit ack |
| REQ  | `dp_req_t`  | `Requester`  | core req/rep | lock-step                   |
| REP  | `dp_rep_t`  | `Replier`    | core req/rep | lock-step                   |

PUB/SUB and REQ/REP need only `nats-server`. PUSH/PULL ride the JetStream
work-queue tier and need `nats-server -js`.

Each role additionally carries a **raw-bytes** face in C —
`dp_req_send` / `dp_req_recv` / `dp_rep_send` / `dp_rep_recv` take a
`void *` and a byte count instead of a typed sample block, for control
messages that are not signals. Those are the status plane proper; they
have no Python face today (gap 3 in §10).

______________________________________________________________________

## 3. The wire envelope

Every message is:

```text
+------------------------+-------------------+------------------------+
| dp_header_t (64 bytes) | dp_chunk_t (24)?  | payload (n * elem)     |
+------------------------+-------------------+------------------------+
                          only when CHUNKED
```

Field by field, in declaration order — which is also byte order, because
the struct is memcpy'd whole. `stream_core.c` carries a `_Static_assert`
on the size and on every offset below, so the layout is a build failure
away from drifting rather than a comment.

| Offset | Size | Field           | Value                                   |
| ------ | ---- | --------------- | --------------------------------------- |
| 0      | 8    | `magic`         | `DP_STREAM_MAGIC` — `DPSTREAM` as u64   |
| 8      | 4    | `data_rep`      | `"EEEI"` (LE) or `"IEEE"` (BE)          |
| 12     | 2    | `format`        | BLUE code; 0 when the kind is not I/Q   |
| 14     | 2    | `kind`          | `dp_frame_kind_t` — what the payload IS |
| 16     | 2    | `version`       | `DP_WIRE_VERSION` = 2                   |
| 18     | 2    | `flags`         | bit 0 = `DP_FLAG_CHUNKED` (§4)          |
| 20     | 4    | `payload_bytes` | payload length THIS message claims      |
| 24     | 8    | `sequence`      | per-socket, from 0                      |
| 32     | 8    | `timestamp_ns`  | `CLOCK_REALTIME` ns, or 0 = unset       |
| 40     | 8    | `sample_rate`   | Hz, `double`                            |
| 48     | 8    | `center_freq`   | Hz, `double`                            |
| 56     | 8    | `num_samples`   | samples or records in THIS message      |

**The magic is an integer, not a `char[8]`, and that is load-bearing.**
The header is host byte order with no conversion, so a peer of the
opposite endianness reads the magic byte-swapped and it stops matching —
the format tag is therefore also the endianness probe, for free. A
`char[8]` would read identically either way and detect nothing.
`data_rep` then says *which* order it was, using BLUE's own token so a
hex dump answers the question without decoding anything.

### What a receiver checks

Five things, before it hands anything back:

1. `magic` — is this ours, in our byte order;
1. `version` — a different major is refused, not guessed at;
1. `flags` — any bit outside `DP_FLAG_KNOWN` is refused, because an
    unknown block would move where the payload starts;
1. `payload_bytes` against the message length the transport reports —
    the header's claim must equal the transport's truth;
1. `num_samples × element size` against that same length.

Checks 4 and 5 are the reason the field exists. v1 validated the magic
and nothing else, so a header claiming more samples than its message
carried produced an out-of-bounds read on both faces — the numpy array
was sized from the header's own claim, over a buffer nobody measured.

### Formats are BLUE codes, and that is the point

The value in `format` is the two-character Midas BLUE 1.1 Table 6 code,
packed little-endian — the same two characters the same samples get at
HCB bytes 52/53 when written to a file.

| Format | Code   | Wire        | Payload                 | numpy dtype       |
| ------ | ------ | ----------- | ----------------------- | ----------------- |
| `CI8`  | `"CB"` | 2 B/sample  | interleaved I,Q `int8`  | `int8`, len `2n`  |
| `CI16` | `"CI"` | 4 B/sample  | interleaved I,Q `int16` | `int16`, len `2n` |
| `CI32` | `"CL"` | 8 B/sample  | interleaved I,Q `int32` | `int32`, len `2n` |
| `CF32` | `"CF"` | 8 B/sample  | `float _Complex`        | `complex64`       |
| `CF64` | `"CD"` | 16 B/sample | `double _Complex`       | `complex128`      |

doppler used to hold **three** enumerations of these five types — the
stream's own, `wfm_writer`'s `stype` in "wavegen order", and
`wfm_sink.c`'s `WT_*` — agreeing on no single value, plus a `FMTCH[]`
table mapping one of them to BLUE and a `BPS[]` table restating the
sizes. Every boundary between them was a hand-written switch. Naming a
format by the code the file format already defines leaves one vocabulary
and nothing to translate, so the codes live in `native/inc/doppler/dp_format.h`
(a header, all `static inline`) rather than in either container: the
transport is the wrong thing to link in order to name a file's samples.

There is no code for a quad or extended float. BLUE defines none, which
is the file format independently reaching the conclusion that retired
CF128 from the wire — its representation differs between x86-64 and
aarch64 at identical size, so a frame crossed an architecture boundary,
matched every field a receiver checks, and decoded to nonsense.

### A telemetry frame is a kind, not a format

`TLM16` used to be a sixth sample type. It is not a sample encoding: its
payload is 16-byte `dp_tlm_rec_t` records, `num_samples` counts records,
and only a Publisher can emit it. As a sample type it forced every
I/Q-only sender to carry an exception for it and left `format` holding a
value BLUE does not define.

So the frame says what it is in `kind` (`DP_KIND_IQ` / `DP_KIND_TLM`),
`format` stays purely a BLUE sample code, and a telemetry frame sets it
to 0. In C a telemetry publisher has its own constructor
(`dp_pub_create_tlm`) because there is no format to pass; in Python it
stays `Publisher(ep, TLM16)`, since "what does this socket publish" is
one question to a caller and the two vocabularies cannot collide — every
BLUE code is two ASCII characters packed into 16 bits, so all of them
are ≥ 0x4200, while `DP_KIND_TLM` is 1.

Its producer side is `dp_tlm_sink_*`; see [Telemetry](telemetry.md).

______________________________________________________________________

## 4. Chunking

A NATS server caps message size (1 MiB by default; the connection reports
its own limit, which the context caches at create time). A CF64 frame of
100 k samples is 1.6 MB and does not fit.

**Chunking is a PUB/SUB feature only, deliberately.** Every subscriber
receives the whole in-order chunk sequence and reassembles independently.
Over a load-balanced work queue the chunks of one frame could land on
different workers, so PUSH does not chunk: an oversized frame returns
`DP_ERR_TOO_LARGE` (-7) rather than being silently split.

A chunked frame's messages each carry a full header with
`DP_FLAG_CHUNKED` set, all sharing the logical frame's `sequence`,
followed by a 24-byte `dp_chunk_t`:

| Offset | Size | Field         | Meaning                            |
| ------ | ---- | ------------- | ---------------------------------- |
| 0      | 4    | `index`       | 0-based chunk number               |
| 4      | 4    | `count`       | chunks in this frame               |
| 8      | 8    | `total_bytes` | payload bytes in the whole frame   |
| 16     | 8    | `offset`      | this chunk's byte offset into that |

It rides only chunked frames. v1 spent a third of its 96-byte header on
four `reserved[]` words carrying exactly this, zeroed on every unchunked
frame — and documented as "set to zero, do not interpret", which meant
the format could not be implemented from the header doppler publishes.

Chunks are element-aligned — the split is `max_payload` minus the header
and chunk block, rounded down to a whole number of elements — so no
sample straddles two messages.

Reassembly accepts a chunk only if it passes every check in §3, carries
`DP_FLAG_CHUNKED`, and sits on the sender's chunk grid: chunk `i` covers
`[i·S, min((i+1)·S, total))`, where `S` is fixed by the frame's first
chunk. Distinct indices therefore cover disjoint bytes, and a frame with
every index seen has every byte written. A chunk belongs to the frame in
progress when its whole header (`sequence`, `timestamp_ns`, rate,
centre frequency, format; not the per-chunk `payload_bytes` and
`num_samples`), its `count` and its `total_bytes` all agree. A repeat of
an index already seen is a no-op, so redelivery is harmless. When the
last chunk lands, the receiver is handed **one clean logical frame**:
doppler-owned buffer, `num_samples` and `payload_bytes` set to the
totals, `DP_FLAG_CHUNKED` cleared. A subscriber never sees a chunk.

The rule lives in the core, not the transport: `dp_reasm_feed`
(`stream_core.c`) works over parsed chunks, as `dp_frame_parse` does over
a buffer, so `test_stream_wire.c` scripts lost chunks, late joins,
mid-frame timeouts and interleaved publishers against it directly.

Consequences worth stating plainly:

- **A lost chunk loses its frame, and only its frame.** Core NATS is
    at-most-once, so a slow subscriber can drop one chunk of a 4-chunk
    frame. When a chunk of a *different* frame arrives, and passes the
    grid check as a frame of its own, the frame in progress is
    abandoned, and that chunk starts the next frame rather than going
    down with it. An unchunked frame of the same stream (the same kind
    and format, so the same subject), or an end-of-stream, abandons it
    too: with one publisher per subject, either proves it lost a chunk.
    A frame of another type on the base leaves it alone. An
    end-of-stream names no stream, so any publisher's EOS on the base
    ends the receive, and the frame with it (#2039).
    The next frame arrives intact. A late joiner loses only the frame it
    joined in the middle of. A chunk no frame could hold is rejected and
    costs the frame in progress nothing.
- **A timeout mid-frame keeps the frame.** The reassembly state lives
    as long as the socket, so the next `recv` resumes it. One receive
    has one deadline however many chunks it reads, so `recv(timeout_ms)`
    returns on time even while chunks that never complete a frame keep
    arriving.
- **Losses are counted, not hidden.** `dp_sub_reasm_stats` (Python:
    `Subscriber.reasm_stats()`) reports partial assemblies `abandoned`,
    chunks `rejected` (off the grid, out of range, overlapping) and
    `mid_frame_timeouts`, from the socket's creation.
- **One publisher per subject, if frames may chunk.** Two publishers are
    not merged into one frame, even with coincident sequences, because
    the whole header is the key -- unless their headers are
    bit-identical, which the same explicit `timestamp_ns` (a shared
    clock, or 0) can make them; only a sender id would close that
    (#2017). And reassembly holds one frame at a time, so two publishers
    interleaving chunked frames on one subject abandon each other's
    frames (#2031).

______________________________________________________________________

## 5. Subjects and JetStream objects

An endpoint is `nats://host:port/<base>`. The authority becomes the
server URL verbatim; `<base>` is a **name, not a subject** — the roles
derive their own subjects from it, and an endpoint with no path uses the
base `default`.

| Role | Subject                                             |
| ---- | --------------------------------------------------- |
| PUB  | publishes `iq.<base>.<type>` (e.g. `iq.iq.CF64`)    |
| SUB  | subscribes `iq.<base>.>` — every type on that base  |
| PUSH | publishes `work.<base>.<type>` via JetStream        |
| PULL | pulls the durable consumer below                    |
| REQ  | publishes `<base>` with a reply inbox               |
| REP  | subscribes `<base>`, replies to the request's inbox |

Replies come to an address under `_INBOX.` followed by 22 random characters
that are the connection's own, from the system's random source. A server that
restricts subjects has to allow `_INBOX.>`.

Each request names an address of its own, the connection's with the request's number
behind it, and the replier publishes its answer there. So an answer always says which
request it belongs to, whoever wrote the replier. Once a receive has waited and got none,
and the caller has sent again, the answers to what was sent before are thrown away. Until
then they come out in order, so several requests may be sent ahead
([#4342](https://github.com/doppler-dsp/doppler/issues/4342)).

The type token in the subject is what lets a subscriber take a wildcard
and still decode per message: the authority on a frame's type is its
header, and the subject merely allows broker-side filtering by type if a
consumer wants it.

JetStream objects, both derived from `<base>`:

| Object   | Name             | Config                                                              |
| -------- | ---------------- | ------------------------------------------------------------------- |
| Stream   | `DP_WORK_<base>` | subjects `work.<base>.>`, work-queue retention, file storage, `R=1` |
| Consumer | `DP_PULL_<base>` | durable, explicit ack, manual ack by the caller                     |

`R=1` is a development default; a production deployment pre-provisions
the stream with `R=3` before any doppler process connects, and
`nats_ensure_stream` then adopts the existing stream as-is rather than
reconfiguring it.

**Either side creates the stream.** Push and Pull both call
`nats_ensure_stream`, so a worker may start before any producer on a broker
that has never carried `DP_WORK_<base>`, and start order does not matter.
Until [#956](https://github.com/doppler-dsp/doppler/issues/956) only Push
created it, and a worker started first failed immediately.

______________________________________________________________________

## 6. Ownership and lifetime

Receive is zero-copy, and that has a lifetime consequence the API makes
explicit rather than hiding.

`*_recv` yields an opaque `dp_msg_t *`. `dp_msg_data()` points **into**
the NATS message (past the 64-byte header) for an unchunked frame, or to
a doppler-owned buffer for a reassembled one — `dp_msg_free()` is correct
for both. The data is valid until that free, and not after.

In Python the returned numpy array holds the reference: the array *is*
the message handle's owner, and the buffer lives until the array is
collected. Which is also why `Pull.ack()` takes the array back —
acknowledging a JetStream delivery needs the underlying message, and the
array is what is holding it. It works, and it makes the caller carry a C
ownership detail; see gap 4 in §10.

Acks are the work queue's contract, not a formality: delivery is
at-least-once, a frame stays pending until acked, and a worker that dies
before acking gets its frame redelivered to another worker.

______________________________________________________________________

## 6b. When a publish has actually happened

`dp_pub_send_*` hands the frame to the NATS client and returns. The client
writes it in the background, which is what makes publishing fast and what
makes "the send returned" different from "the server has it".

Closing does not lose it in the ordinary case: the client flushes what is
buffered when the connection closes — measured, 0 frames lost in 25
publish-then-close cycles. But that flush is **best-effort, capped at
500 ms, and reports nothing**, so a backlog that cannot drain in half a
second is dropped in silence, and on a link slower than loopback that is
not a large backlog. The destroy reports one case only: a server that has
stopped reading, so that the connection did not close at all.

`dp_pub_flush()` / `Publisher.flush()` is the round trip: a budget you
chose and an answer you can act on (`DP_ERR_TIMEOUT` / `TimeoutError`
means data is still buffered). It is also the only way to ask the
question without closing, which is what a long-lived publisher needs to
checkpoint.

A frame the client has taken can still be lost when the connection drops: the
client writes what it held once it has reconnected, but what the old socket held
is gone. Push is the pattern that guarantees delivery.

The other two senders do not need it. A JetStream `PUSH` is server-acked
before `send` returns — that is the tier's whole point — and REQ/REP
flush on every message, because a request nobody sent gets no reply.

### Shutting down: drain, and wait for it

`dp_stream_drain()` / `Publisher.drain()` is the ordered exit: stop
accepting new work, let what is in flight finish, flush everything
pending, close. It **waits for CLOSED**, and that wait is the reason it
belongs in the library — the client's own drain returns immediately and
finishes in the background, so a process that exits on its return
abandons exactly the work the drain was for.

Two rules come with it, both from
[NATS's own guidance](https://docs.nats.io/learn/resilient-clients/drain-and-shutdown):

- **Drain last**, once the application has stopped producing. A drain
    cannot be reversed, and a send issued while one is running races its
    phases: it may slip through during the unsubscribe phase, or be
    refused once the connection reaches the flush phase. Because doppler's
    drain waits, a single-threaded caller never meets that race — after it
    returns, a send is refused with `DP_ERR_CLOSED`, deterministically,
    and that is a *state* rather than a transport failure so a caller can
    tell "I shut this down" from "the network broke".
- **A drained shutdown needs no flush.** The drain ends with that flush as
    its final phase; `flush()` is for checkpoints a drain does not cover.

Size the timeout to the slowest thing being waited on, with margin —
cutting a drain off mid-write on every deploy is worse than waiting.
doppler's receive is synchronous, so there is no handler to finish and
the wait is dominated by the buffered bytes.

One drain is missing: the client also drains a *single subscription*,
which is how a queue-group member leaves without dropping its work — a
`Pull` worker scaling down. Tracked as
[#966](https://github.com/doppler-dsp/doppler/issues/966).

### Destroying a context another thread is using

A receive with no timeout parks its thread, so the thread that decides to
stop is a different one, and it destroys the context while the receive is
still inside it. Two answers were possible: the destroy waits for the call,
or whichever finishes last frees the context. It is the second, because a
`PUSH` waits for the broker's answer inside its send, and a destroy that
waited for the send would hang on a broker that never answers.

So a context counts its holds. Its creator has one, and every send,
receive, flush, drain and stream delete takes one while it runs.
`dp_*_destroy()` marks the context closed, drops the creator's hold and
returns; the last hold to go closes the connection and frees the memory,
once. What the other thread sees:

| it is in          | it gets                                                                                                                        |
| ----------------- | ------------------------------------------------------------------------------------------------------------------------------ |
| a receive         | `DP_ERR_CLOSED` within about one wait slice ([§8b](#8b-stopping-a-blocking-receive)), or the frame it was already being handed |
| a send or flush   | the call's own result; it is not cut short                                                                                     |
| a drain           | the drain's own result                                                                                                         |
| between two calls | nothing yet: it needs a hold of its own, `dp_ctx_retain()`, and then its next call is refused with `DP_ERR_CLOSED`             |

The last row is the limit of what a call can do for itself. A count taken
inside the call cannot help a thread that has the pointer and has not made
the call yet, so the hold is public, and the Python binding is its first
user: it takes one before it releases the GIL. A Python caller has nothing
to do. `close()` returns, and the `recv()` it ended raises `RuntimeError`.

A frame a `Pull` was being handed as the destroy came is delivered, but its
ack is refused, so the broker redelivers it.

An ack is one more call: it takes a hold, publishes, and drops the hold. It
used to publish under a lock that the destroy also took
([#2016](https://github.com/doppler-dsp/doppler/issues/2016)), so a destroy
could wait behind it.

A second destroy of the same context changes nothing: only the one that
closed it drops the creator's hold. It is safe only from a caller that still
has a hold of its own.

`test_stream_nats_close.c` holds each kind of call open across a destroy.

### Destroying a context whose server has stopped reading

A server that hangs keeps its connection open and reads nothing. The
client's writes then fill the socket, and the next one waits. nats.c waits
without a limit, and holds the connection's lock while it does. Its own
background writer waits the same way, so the lock can be held with no call of
doppler's in flight. Closing the connection needs that lock, so a destroy
could wait for as long as the server hung
([#4122](https://github.com/doppler-dsp/doppler/issues/4122)).

Three ways to end that wait were considered:

| way                                       | why it is, or is not, the one                                                                                                                    |
| ----------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------ |
| a write deadline on the connection        | no: it also ends a send that is only slow. A large frame on a slow link would run out of time, and the client would drop it and reconnect        |
| shut the socket down under the writer     | no: nats.c has no call for it, and reading its descriptor without the lock can shut down a socket that another part of the program has since got |
| close on a helper thread, wait 1 s for it | **yes**: it uses public calls only, changes nothing while a context is open, and costs a close that finishes in time about 40 µs                 |

So the last hold to go starts the close on a thread of its own and waits at
most **1 s**. That is the 500 ms nats.c allows its last flush, and as much
again to stop its threads. A healthy close is finished when the destroy
returns: about 83 µs, of which the helper is about 40 (`bench_stream close`, on
an x86-64 Linux machine). The caller sleeps until the helper signals, in
`dp_cond_wait_for()`; it does not poll. When the second runs out, the
destroy returns and the helper stays, holding the connection and nothing of
doppler's: not the context, which is freed, and no Python object. It finishes
when the server reads again or the connection breaks, and otherwise ends with
the process, which it does not hold up. If no thread can be started, the close
runs in the caller, with no limit.

What each side sees after a close that gave up:

| who                          | what it sees                                                                                                                                                                                 |
| ---------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| the thread that closed       | the destroy returns `DP_ERR_TIMEOUT` after 1 s; Python's `close()` warns with a `RuntimeWarning`, which is shown by default. The context is gone either way                                  |
| a thread inside an ack       | its call is not cut short: it returns when the server reads again or the connection breaks. `DP_OK` means that nats.c took the ack, not that the server has it                               |
| the server, about acks       | an ack still in the client is lost if the process ends or the connection breaks first. The frame stays pending, so the server delivers it again: a consumer must expect the same frame twice |
| the server, about `PUB` data | frames still in the client are lost the same way. The close says that it gave up, not what was lost. `dp_pub_flush()` or `dp_stream_drain()` before the close gives an answer                |

`test_stream_nats_stalled.c` puts a relay that stops reading between a
context and a real server, fills the socket, and holds the destroy to a limit.
It then lets the server read again and sees the late close finish, ends a
program while one is still blocked, and refuses the thread.

______________________________________________________________________

## 7. Sequence and time

`sequence` counts **per socket**, from 0, incremented on every logical
frame (a chunked frame consumes one number, not one per chunk). It is
therefore a *sender-side* counter: a gap at a subscriber means that
subscriber dropped frames, and two publishers on one subject produce two
interleaved sequences that no receiver can reconcile.

`timestamp_ns` is `CLOCK_REALTIME` nanoseconds, stamped at send. A hop
that re-publishes upstream data should not restamp it — the origin time
is what a latency measurement or a downstream time base needs — so the
senders take an override (`dp_ctx_set_timestamp_ns` in C,
`timestamp_ns=` in Python) that applies to the next send and then clears
itself. The same clock is exposed as `dp_get_timestamp_ns()` /
`get_timestamp_ns()` so a receiver can subtract.

______________________________________________________________________

## 8. Connection behaviour

- **Reconnect is on and unbounded** — infinite retries, 100 ms apart,
    with an 8 MiB reconnect buffer. A broker restart is survivable; the
    frames published into the buffer while disconnected are not
    guaranteed.
- **Subscriptions have unbounded pending limits.** A subscriber that
    stops calling `recv()` grows the client's pending queue rather than
    dropping early — memory is the backstop, which suits a DSP consumer
    that stalls briefly and recovers.
- **Timeouts are per receiver.** `dp_*_set_timeout` (`timeout_ms=` in
    Python) sets a millisecond deadline; the default is to block.
    `DP_ERR_TIMEOUT` (-5) is a normal, expected return, and Python raises
    `TimeoutError`.
- **`max_payload` is discovered, not assumed** — read from the connection
    at create time, with a 1 MiB fallback if the server reports nothing.
- **A receiver is ready when it is made.** Creating a Subscriber or a Replier
    returns once the server knows the subscription, one round trip later. Before
    that the server drops what a sender on another connection sends, and says
    nothing ([#4273](https://github.com/doppler-dsp/doppler/issues/4273)).

______________________________________________________________________

## 8b. Stopping a blocking receive

A blocking `*_recv` waits inside the NATS client. A flag your signal
handler sets is read by your loop — which the blocking call is keeping
you out of. With traffic arriving that is invisible, because every frame
returns control to you; the moment a sender stops, Ctrl+C stops working.

That is not hypothetical. doppler's own C receiver example shipped with
it: 0.00 s to exit while the transmitter ran, indefinite once it stopped.

Two answers, and the layer supports both:

- **Bound the wait.** `*_set_timeout` plus treating `DP_ERR_TIMEOUT` as
    "loop round and re-read my flag". Simple, and it makes every caller
    trade latency against responsiveness.
- **Interrupt it.** `dp_interrupt()` sets a process-wide flag that
    the library checks *inside* the wait, so a blocking receive stays
    blocking and still returns — with `DP_ERR_INTERRUPTED`, which is a
    request to stop rather than a failure. `dp_interrupt_on_signal()` installs the one
    handler that sets it on Ctrl+C or another stop signal; `dp_resume()` clears the flag. The primitive is not
    specific to streaming and lives in `native/inc/doppler/dp_interrupt.h`;
    the `dp_stream_interrupt*` / `dp_stream_resume()` spellings in
    `stream.h` are deprecated forwarders to it (see
    [Ending a wait](io-termination.md)).

Internally every wait is sliced at 100 ms, which is what bounds how long
an interrupt appears to be ignored — ten wakeups a second on an idle
subscriber, and a delay no human perceives. The flag is checked *before*
the first slice too, so a receive started after the signal refuses
immediately rather than parking once: interrupt-then-receive and
receive-then-interrupt behave the same.

The flag is **sticky**. A handler fires once and the loops it unblocks
may be several, so an auto-clearing flag would release one caller and
leave the rest parked.

**In Python, Ctrl+C needs no handler of ours**
([#4269](https://github.com/doppler-dsp/doppler/issues/4269)). A Python handler
runs when the interpreter next regains control, which the wait prevents. So
between two slices the wait asks Python itself: on the main thread, the only one
Python delivers signals to, it takes the GIL and calls `PyErr_CheckSignals()`.
A worker thread never takes the GIL for this, and a C program installs nothing
(`dp_interrupt_poll()` in `dp_interrupt.h`).

**A call into nats.c that cannot be sliced is made aside.** Connecting, a flush
and a drain wait inside the client, which cannot be told to give up. They run on
a thread of the context's own, and the caller stops waiting for it at a stop. A
send is written by the caller itself, as the client does it, but without
waiting inside the client for a full socket.

**With a stop already pending, a send, a flush and a drain still try, for one
second at most**, because a program delivers its last frames after the stop.
That is as long as a close may take, and a connection gets it once.

An unblocked `recv()` raises `KeyboardInterrupt` — the exception Ctrl+C
raises anywhere else, so a caller's existing `try`/`finally` and `with`
cleanup applies unchanged. It is raised **once**: the binding calls
`PyErr_CheckSignals()` first and lets CPython raise its own pending one
if there is one, because raising ours as well delivered a second
`KeyboardInterrupt` into the caller's cleanup block.

______________________________________________________________________

## 9. What this layer does not promise

- **No ordering across senders**, and no global ordering — only a
    per-socket sequence.
- **No exactly-once.** PUB/SUB is at-most-once; PUSH/PULL is
    at-least-once, so a duplicate after a redelivery is normal and a
    consumer that must not double-count needs its own dedupe on
    `(sender, sequence)`.
- **No cross-endian frames** (§3). The magic detects it; nothing
    converts.
- **No optional-block negotiation.** A receiver refuses a frame carrying
    a flag bit it does not know rather than guessing where the payload
    starts, which is what makes a later additive block (BLUE keywords is
    the candidate) safe to introduce inside major version 2.
- **No authentication or TLS configuration.** The endpoint parser accepts
    `nats://` only and passes the authority to the client verbatim, so
    URL-embedded credentials reach the server, but there is no
    creds-file, JWT, or TLS-options path — and no comma-separated cluster
    seed list, so a client points at one server (or a load-balanced
    address) rather than a seed set.
- **No role checking.** All six handle types are `typedef struct dp_ctx`,
    so in C nothing stops `dp_sub_recv()` on a publisher; see gap 1.
- **No backpressure on PUB.** A slow subscriber drops. That is the tier's
    property, not a defect — choose PUSH/PULL when loss is unacceptable.

______________________________________________________________________

## 10. Known gaps

Each is filed; this table is the map, not the detail. Three more stood
here and are closed: the stale "only three sample types" prose and the
ordinal type check went with the CF128 retirement, and the public header
now documents the flags and the chunk block, because v2 made them real
fields instead of a `reserved[]` the format secretly used.

| #   | Gap                                                                                                                               | Issue                                                     |
| --- | --------------------------------------------------------------------------------------------------------------------------------- | --------------------------------------------------------- |
| 1   | Six handle types are one type; no entry point validates its role                                                                  | [#959](https://github.com/doppler-dsp/doppler/issues/959) |
| 2   | ~~`Pull` cannot create the work-queue stream, so a worker started first fails on a fresh broker~~ closed: both sides provision it | [#956](https://github.com/doppler-dsp/doppler/issues/956) |
| 3   | The raw-bytes control plane has no Python face                                                                                    | [#959](https://github.com/doppler-dsp/doppler/issues/959) |
| 4   | `Pull.ack(samples)` makes the caller hold a message lifetime                                                                      | [#959](https://github.com/doppler-dsp/doppler/issues/959) |
| 5   | `CI8` and `CI16` have no round-trip test                                                                                          | [#962](https://github.com/doppler-dsp/doppler/issues/962) |
| 6   | Format names are unprefixed in a public header (`CF32`, `CI16`, …)                                                                | [#962](https://github.com/doppler-dsp/doppler/issues/962) |
| 7   | `Push.send`'s size ceiling is undocumented on the Python face                                                                     | [#959](https://github.com/doppler-dsp/doppler/issues/959) |

______________________________________________________________________

## 11. What is not measured

Everything above describes behaviour. None of it carries a number, and
several of the claims are quantitative — §8b bounds an interrupt at one
100 ms slice, §6b's flush warns that the client's own close drops a
backlog it cannot clear in 500 ms, and its drain (`dp_stream_drain()`)
defaults to 5 s because that is "generous for a link that is keeping up". Not one of
those three figures has been measured on this layer. They are design
intent written as prose, which is the state the characterization phase
exists to end.

Written down first, deliberately: an unknown recorded before the sweep
is a question, and the same unknown recorded after is a result looking
for a justification.

### The use cases the numbers are for

- **A continuous producer.** `wfmgen --continuous --realtime --output   nats://…` as a signal source feeding receivers for as long as someone
    leaves it running. It must hold rate, and it must stop on Ctrl+C
    without losing the tail it has already published.
- **A consumer at rate.** A dashboard or analyzer that must stay
    responsive to Ctrl+C while frames are arriving as fast as the link
    delivers them.
- **A request/reply control exchange**, whose round trip is the only
    latency this layer can measure without two synchronized clocks.

### The unknowns

1. **Throughput per pattern and format.** Three patterns × five sample
    formats, recorded as **both** MSa/s and MB/s. The two orders disagree
    on purpose: `CI8` moves a quarter the bytes of `CF32` per sample, so
    whichever of the two is flat across formats names the bottleneck —
    flat MB/s means the link, flat MSa/s means the conversion.
1. **End-to-end latency.** A one-way send-to-receive difference measures
    clock skew between two processes as much as it measures the wire, and
    the frame header carries a timestamp that would make that mistake
    easy to publish. The honest headline is a REQ/REP round trip, halved,
    with the symmetry assumption stated rather than hidden.
1. **Whether the 100 ms interrupt bound holds at full rate.** The slice
    mechanism checks the flag *between* waits. On an idle subscriber that
    is ten checks a second; under saturation the receive spends most of
    its time inside the client's wait, and the bound has never been
    measured there. This is the one that matters most, because it is the
    claim a caller reads as a guarantee.
1. **Drain duration against backlog depth**, and the depth at which the
    5 s default stops being generous and starts truncating.
1. **The publish rate at which the close-path 500 ms cap begins dropping
    frames.** §6b asserts that on a link slower than loopback this is
    "not a large backlog" — a claim with no number behind it, made in the
    docstring a caller consults when deciding whether they need a flush.

### A floor that is not this layer's to fix

Time-to-shutdown has a lower bound that no library code can move: a
process cannot answer a signal before it is running. Measured while
fixing the C pair test — SIGINT delivered ~0 ms after `Popen` returns
kills the transmitter outright (exit `-2`, three times out of three),
because it is still in the dynamic linker and has not reached
`signal(SIGINT, …)`; by 5 ms it exits 0, three out of three.

So a shutdown measurement must start its clock **after** the handler is
installed, and prove that rather than assume it. A harness that starts
timing at process launch measures startup and reports it as shutdown
latency.

### Where the answers will live

Per [Adding an algorithm](../dev/contributing/adding-algorithms.md), a
long sweep is phase 7 and belongs under `characterization/`, not in the
pinning tests. The claims in §6b and §8b are phase 8 material: they
are header prose today, and each one that survives measurement becomes an
assertion in `test_stream_*.c` rather than a sentence.
