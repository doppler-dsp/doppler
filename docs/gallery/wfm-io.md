---
description: "one capture written to raw / CSV / BLUE / SigMF and read back."
---

# Waveform I/O — One Capture, Four File Types

![waveform I/O demo](../assets/wfm_io_demo.png)

A waveform has to land somewhere. `doppler.wfm` writes the same `complex64`
samples to four file types and reads each back — the same C codec behind the
`wfmgen` CLI's `--file-type`. The trade is metadata for size and simplicity.

## What you're seeing

The same QPSK capture written to **raw**, **CSV**, **BLUE type-1000**, and
**SigMF**, then read back; each panel overlays the round-tripped spectrum on the
original (they coincide — the codec is lossless for `cf32`) and annotates the
on-disk size and the metadata the file type recovered:

- **raw** — bare interleaved I/Q. Smallest and fastest, and the container holds
    **no metadata at all**; what it gets instead is a `<path>.sigmf-meta`
    sidecar, written beside it and read back automatically, carrying the sample
    type, `fs` and `fc`. So a doppler round trip needs no hint. The sidecar is
    a *second file*, though: copy the capture without it and you are back to
    bare bytes, read as `cf32` with no rate.
- **CSV** — human-readable `I,Q` text. Self-describing shape, the same sidecar
    for its metadata, ~3× the bytes (and a tiny text-rounding error).
- **BLUE (type-1000)** — a 512-byte header recording the sample format, byte
    order, and `fs` (as `xdelta = 1/fs`); the reader recovers them with no hints.
    The `format` field is a `[mode][type]` pair: doppler writes and reads both
    `C` (complex, interleaved I/Q) and `S` (scalar/real — a real `sample_type`
    such as `"f32"` writes `SF`; `r.mode` says which, and an `S` capture comes
    back with `imag == 0`). Every other
    Midas mode (`V`/`Q`/`M`/`T`/…, three or more components per sample) is
    **refused at open** rather than walked at the wrong stride and returned as
    garbage.
- **SigMF** — a `.sigmf-data` + `.sigmf-meta` JSON pair, both written by
    `Writer`; the most self-describing, recovering `fs`, `fc` and the start
    time `t0` (from `core:datetime`), and one annotation per segment.

`Reader` auto-detects the file type (BLUE magic / `.sigmf-meta` sidecar / `.csv`
extension / else raw). Pass `sample_type=` only to override what a capture says
about itself — for raw bytes that arrived without their sidecar, or from a tool
that never wrote one.

## Building it

```python
from doppler.wfm import Composer, Reader, Segment, Writer

seg = Segment("qpsk", fs=1e6, freq=1.5e5, snr=20, sps=8, num_samples=1 << 14)
comp = Composer([seg])
x = comp.compose()

# BLUE: one self-describing file — fs/fc tagged on write, recovered on read.
with Writer("cap.blue", file_type="blue", sample_type="cf32", fs=1e6, fc=2.4e9) as w:
    w.write(x)
with Reader("cap.blue") as r:                 # file type auto-detected
    y, fs = r.read(r.num_samples), r.fs        # fs recovered from the header

# SigMF is a pair: Writer writes both, and annotate() adds the scene's rows.
with Writer("cap.sigmf-data", file_type="sigmf", sample_type="cf32", fs=1e6, fc=2.4e9) as w:
    w.annotate(comp)
    w.write(x)
```

The CLI writes the same file types — `wfmgen --file-type raw|csv|blue|sigmf` —
byte-for-byte identical to the Python `Writer`.

## BLUE detached (`.hdr` + `.det`)

BLUE can split the self-describing header from the samples — a 512-byte
`.hdr` Header Control Block plus a raw `.det` body — for pipelines that stream
the payload separately. `write_blue_header` lays down a standalone detached
header; pair it with a raw `Writer` for the body:

```python
from doppler.wfm import Composer, Segment, Writer, write_blue_header

x = Composer([Segment("qpsk", sps=8, num_samples=1 << 14)]).compose()

# Header carries BLUE magic, byte order, data_size, type-1000 tag, xdelta=1/fs.
# fs is required here for the same reason it is on Writer: it IS the header.
write_blue_header("cap.hdr", 1e6, sample_type="cf32", fc=2.4e9,
                  total=len(x), detached=True)
with Writer("cap.det", fs=1e6, file_type="raw", sample_type="cf32") as w:
    w.write(x)                       # raw interleaved I/Q body
```

The CLI does the same in one shot with `--file-type blue --detached -o cap`
(writes `cap.hdr` + `cap.det`); detached output needs `--output` and a finite
(non-`--continuous`) run.

Read it back through the **header**, not the body. The HCB's `detached` field
is what says where the samples live, so `Reader` follows it to the collocated
`.det` — the extension never decides. Per BLUE §3.1.1.4 the header is
conventionally `<base>.tmp` or `<base>.prm` (doppler writes `<base>.hdr`), and
all of them work, as does handing `Reader` the `.det` directly:

```python
with Reader("cap.hdr") as r:          # the header, not cap.det
    assert r.file_type == "blue"
    assert r.num_samples == len(x)    # from the HCB's data_size
    y = r.read(len(x))                # ...but the samples come from cap.det

assert (y == x).all()
```

## Real-time streaming (`SampleClock` + `StreamSink`)

For a live feed, pace a `Composer.stream` against wall-clock with a
`SampleClock` and publish each block over NATS with a `StreamSink`. A
`doppler.stream` `Subscriber` receives the frames with their `fs`/`fc` header.
Requires a [`nats-server`](../install/broker.md) reachable at the endpoint (plain `nats-server` is
enough for this PUB/SUB feed):

<!-- docs-snippet: skip=blocking NATS publish/paced recv; see stream tests -->

```python
from doppler.stream import Subscriber
from doppler.wfm import Composer, SampleClock, Segment, StreamSink, qpsk, tone

scene = Segment.sum(qpsk(sps=8, snr=20, snr_mode="esno"),
                    tone(freq=1.2e5, level=-12),
                    fs=500_000, num_samples=80_000)
sink = StreamSink("nats://127.0.0.1:4222/feed", sample_type="cf64")   # see note below
sub = Subscriber("nats://127.0.0.1:4222/feed")
with SampleClock(fs=500_000) as clock:
    for block in Composer([scene]).stream(block=4096):
        sink.send(block, 500_000, 2.4e9)
        clock.pace(len(block))             # throttle to fs
        samples, hdr = sub.recv(timeout_ms=50)
    print(clock.samples, clock.underruns, clock.max_lateness)
sink.drain(5000)    # wait for the server; raises if the tail did not arrive
sink.close()
sub.close()
```

> [!NOTE]
> **Every wire type decodes on both faces.**
>
> A `doppler.stream` subscriber decodes each type `StreamSink` can emit —
> `cf32` (the default), `cf64`, `ci8`, `ci16`, `ci32` — the same set a C
> `dp_sub_*` subscriber reads. The note that stood here described a
> Python-side decode gap that had already been closed.

## Reproduce

```sh
pip install "doppler-dsp[examples]"   # matplotlib + scipy, once
python -m doppler.examples.wfm_io_demo          # the four-file type figure (.png)
python -m doppler.examples.wfm_realtime_stream  # paced NATS publish + recv stats
```

See the [Python composer API](../guide/wfmgen/python.md#compose-multi-segment-composition-writers-and-a-nats-sink)
for the full `Writer` / `Reader` surface.

## See also

- [Guide: Output & file types](../guide/wfm-io/writing.md#file-types) — the
    flag/parameter reference for the four file types shown here.
- [Guide: Streaming](../guide/wfmgen/scenes.md#streaming-real-time-pacing) — real-time pacing for the
    NATS sink used above.
