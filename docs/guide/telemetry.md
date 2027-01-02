---
description: "Watch an object's internals while it runs: probes, records and decimation, lossless captures, the event log, threading and TLM16 over the wire."
---

# Telemetry

Scalar telemetry taps for running DSP objects, backed by `dp_tlm`
(`native/inc/doppler/dp_tlm/dp_tlm_core.h`): a named probe registry plus a
lock-free SPSC record ring. Instrumented objects attach a `Telemetry`
context and publish scalars (loop stress, AGC gain, lock metrics) from
their hot loops at *event* rate — one predicted-not-taken branch per event
when detached, one 16-byte ring write when attached, drop-and-count on
overrun so a slow reader can never stall the DSP thread. Design:
[Telemetry](../design/telemetry.md).

Source:
[`src/doppler/telemetry/__init__.py`](https://github.com/doppler-dsp/doppler/blob/v0.96.0/src/doppler/telemetry/__init__.py)

<a id="cost"></a>

## What it costs

**Nobody watching: next to nothing.** An object runs the same machine code
whether or not a context is attached, so its output is the same to the bit. An
unwatched one stores a few numbers an event and asks once a block whether
anybody wants them.

**Watching has a price**, paid only while a context is attached. In percent
fewer input samples a second, with every probe on and the records read:

| object                                              | every event  | `last`, 10,000 | `next`, 10,000 | `next`, 1.1 M |
| --------------------------------------------------- | ------------ | -------------- | -------------- | ------------- |
| `SymbolSync`, 4 a symbol                            | 18.4 to 21.6 | 3.8 to 8.4     | 0.0 to 0.1     | 0.0 to 0.1    |
| `SymbolSync`, 8 a symbol                            | 12.8 to 21.6 | 3.2 to 5.8     | 0.1 to 0.2     | 0.0           |
| `RateSync`                                          | 19.1 to 22.5 | 3.8 to 5.2     | 0.0 to 0.5     | 0.0 to 0.1    |
| `MpskReceiver`                                      | 12.2 to 14.9 | 4.2 to 9.4     | 0.1 to 0.8     | 0.0 to 0.7    |
| `MpskReceiverR`, real input                         | 11.3 to 13.6 | 2.4 to 7.0     | 0.2 to 0.5     | 0.1 to 0.2    |
| `Costas`                                            | 5.5 to 10.2  | 2.2 to 5.0     | 0.5 to 0.9     | 0.0 to 0.1    |
| `Dll`                                               | 6.0 to 7.2   | 2.5 to 3.2     | 0.6 to 0.7     | 0.0 to 0.1    |
| `Despreader`                                        | 3.2 to 4.2   | 1.3 to 2.1     | 0.5 to 0.8     | 0.0 to 0.1    |
| `AsyncDsssReceiver`, 415.1-B-1 at 2.2 GHz           | 8.1 to 11.4  | 7.0 to 10.9    | 5.2 to 7.1     | 1.8 to 2.6    |
| `AsyncDsssReceiver`, 415.1-B-1 at 2.8 GHz           | 9.2 to 12.6  | 8.0 to 12.1    | 5.4 to 7.3     | 2.0 to 3.0    |
| `AsyncDsssPool`, one receiver, 415.1-B-1 at 2.8 GHz | 9.5 to 12.8  | 8.0 to 11.8    | 5.6 to 7.8     | 2.0 to 3.1    |
| the same, four receivers on one worker              | 8.9 to 12.2  | 7.4 to 11.2    | 5.0 to 6.8     | 2.1 to 3.3    |
| the same, four receivers on four workers            | 10.8 to 14.2 | 8.3 to 11.6    | 6.2 to 8.1     | 2.4 to 3.2    |

**Leave `"next"` on at a slow [cadence](#cadence), for a display or a log.** The
object then works out only the values it writes. At the 11 million samples a
second of CCSDS 415.1-B-1, a row every 1.1 M samples is 10 rows a second, and
one every 10,000 is 1,100. `last`, `min`, `max` and `mean` have to see
each event, however slow their rows are, so most of their price stays.

**That costs the 415 receiver up to 3.2 %**, the highest of four runs on two
machines, and a pool of them up to 3.3 %, whatever its size and its number of
workers. This is one run, by compiler and carrier
(the median, and the 10th to the 90th percentile):

| build           | receiver, 2.2 GHz  | receiver, 2.8 GHz  | pool of 1, 2.8 GHz |
| --------------- | ------------------ | ------------------ | ------------------ |
| GCC, portable   | 1.8 % (1.6 to 2.2) | 2.0 % (1.8 to 2.5) | 2.0 % (1.8 to 2.4) |
| GCC, native     | 2.5 % (2.1 to 2.5) | 2.8 % (2.6 to 3.0) | 2.6 % (2.5 to 3.0) |
| Clang, portable | 2.6 % (2.2 to 2.9) | 3.0 % (2.7 to 3.6) | 2.8 % (2.6 to 3.2) |
| Clang, native   | 2.5 % (2.2 to 2.9) | 2.8 % (2.6 to 3.5) | 3.0 % (2.9 to 3.2) |

This is the price of the slow cadence only. To record every event, take the first
column above. There a pool on four workers costs about 2 points more than on one:
each record is copied once more, into the one ring.

Each figure is the median of eight links of one program, with the library's
parts in another order each, for that alone moves a loop by a few percent. They
ran on an AMD Ryzen AI 9 465, a core for each worker, in blocks of 65,536
samples; the ranges above are over four builds, GCC and Clang, portable and
native, and those of the pools over three machines too. From a
build tree of the library, this prints the figures of your build:

```text
build/native/validation/validate_dp_tlm_cost
```

## `Telemetry`

`Telemetry(ring_records=16384)` — ring capacity in records. Any size from 1
up, and `.capacity` is exactly that number.

| Member                                       | Purpose                                                                                     |
| -------------------------------------------- | ------------------------------------------------------------------------------------------- |
| `probe(name, decim=1)`                       | Register (idempotent by name); emit every `decim`-th event                                  |
| `probe_id(name)`                             | Name → id (`KeyError` if unknown)                                                           |
| `probe_names`                                | Full `name -> id` map (a **property**, not a call)                                          |
| `emit(id, v)`                                | Producer-side record (Python events / tests)                                                |
| `set_cadence(name, samples, sampler="last")` | Put a probe, or all under a prefix, on [a cadence](#cadence)                                |
| `flush()`                                    | Write the windows a cadence has completed; a capture's `close()` does it                    |
| `set_now(n)`                                 | Give the input index of the next block's first sample                                       |
| `read(n=0)`                                  | Drain into a structured array — `0` means everything available; non-blocking, consumer side |
| `emitted(id)`                                | Records written for one probe (post-decimation, post-drop)                                  |
| `dropped`                                    | Ring-overrun count (monotonic)                                                              |
| `capacity`, `probe_count`                    | Introspection                                                                               |
| `_capsule`                                   | The `dp_tlm_t *` attach point for instrumented objects                                      |

`read()` returns a NumPy structured array with dtype
`[("n", "<u8"), ("value", "<f4"), ("probe", "<u2"), ("flags", "<u2")]` —
16 bytes per row, the exact C record layout.

`n` is the input sample the object was taking when the event was observed, on the
index `set_now()` gives. For an object that does not observe its events yet it
is the first sample of the block the event was in.
[The table of objects](#instrumented-objects) says which.

An object hands its records over a stretch at a time: 64 events, or what its call
had left. So a thread that reads while another runs sees them in groups.

## `Capture` and `MemoryCapture` — losslessness you can prove

`read()` drains whatever is *currently* in the ring, and the ring drops on
overrun so the DSP thread can never stall. That is right for the emit path
and useless as an answer to "did I get everything?". A capture answers it,
and does so by arithmetic rather than by a ring size you were asked to
guess:

> No probe emits more than once per input sample, so a block of `N` inputs
> emits at most `probe_count * N` records, plus the same for the samples an
> object holds from earlier blocks. Size the ring to that bound and
> drain it to empty at every block boundary, and it **cannot** overflow.

`set_now()` already sits at the top of your block loop, so an existing
`set_now / steps / read` loop becomes lossless by opening a capture and
changing nothing else.

| Constructor                                | Where the records go                               |
| ------------------------------------------ | -------------------------------------------------- |
| `MemoryCapture(tlm, block_samples, clock)` | Accumulated in memory; read back with `.records()` |
| `Capture(tlm, block_samples, path, clock)` | Straight to `path`; the file **is** the capture    |

| Member                                                          | Purpose                                                                         |
| --------------------------------------------------------------- | ------------------------------------------------------------------------------- |
| `records(n=0)`                                                  | The captured records as a structured array (`MemoryCapture` only)               |
| `read_dict(n=0, index=False, blocks=None, seconds=False, fs=0)` | `{name: values}`, or with samples, seconds or timestamps (`MemoryCapture` only) |
| `write_csv(path, probes=None, seconds=False, fs=0)`             | [A table](#csv): input samples on the left, probes as columns                   |
| `MemoryCapture.load(path)`                                      | A filed capture, read back into memory                                          |
| `block()`                                                       | Explicit boundary; `set_now()` does this for you                                |
| `close()`                                                       | Final drain and verdict — **raises if anything was dropped**                    |
| `count`                                                         | Records captured so far                                                         |
| `dropped`                                                       | Records lost by *this* capture (latched at open); non-zero means a hole         |

`block_samples` is the largest number of input samples between two
boundaries — the step of your own block loop, not a buffer size to tune.
Over-stating it costs only memory; under-stating it is the one way to lose
a record.

Four things are worth knowing before you use it:

- **Ctrl+C does not cut a write to the disk short.** A `Capture` finishes the
    records it is writing first, so a file never has a hole.
- **Attach every probe first.** The ring is sized from the probe table, so
    opening before anything is registered gives a bound of zero and a
    `ValueError` that says so.
- **A hole raises, on every exit path.** `close()` reports the verdict and
    so does the destructor, which means a `with` block raises rather than
    swallowing a corrupt capture. A capture with a hole is not a smaller
    capture, it is a wrong one.
- **`Capture` has no `records()`.** In file mode the file is the capture;
    an `AttributeError` says that, where an empty array would read as
    "nothing was captured".

A file capture writes raw 16-byte records with no framing, plus a `<path>-meta` JSON sidecar carrying the probe
table, the event and the cadence of each probe, the counters and the time
base. `read_capture(path)` reads both and gives each probe's values by name;
with `index=True`, each value's input sample too. The time base is **borrowed** from
the pipeline's `wfm.SampleClock` rather than restated — two copies of a
time base drift, and the one written into a file is the copy nobody can
correct afterwards.

```python
import numpy as np

from doppler.agc import AGC
from doppler.telemetry import MemoryCapture, Telemetry
from doppler.wfm import SampleClock

BLOCK = 4096
x = (0.05 * np.ones(8 * BLOCK)).astype(np.complex64)

tlm = Telemetry(1 << 12)
agc = AGC()
agc.set_telemetry(tlm, "agc", 1)  # probes first: they set the bound

with MemoryCapture(tlm, BLOCK, SampleClock(1e6)) as cap:
    for i in range(0, len(x), BLOCK):
        tlm.set_now(i)  # drains the block just finished
        agc.steps(x[i : i + BLOCK])
# Leaving the block closed the capture, and would have raised if a record was
# lost. What it holds can still be read.
recs, dropped = cap.records(), cap.dropped

# Every gain update the AGC made, none missing, each with the sample index
# it happened at — which is what "lossless" buys over a polled read().
assert dropped == 0
assert len(recs) > 0
print(f"{len(recs)} records, gain {recs['value'][0]:.1f} -> "
      f"{recs['value'][-1]:.1f} dB")
```

<a id="cadence"></a>

## A cadence: every probe on the same rows

Probes report on events of their own: a code loop once a code period, a timing
loop once a symbol. Their records have no samples in common, and thinning each
by a count does not give them any. A cadence does. `set_cadence("rx", 10_000)`
puts every probe under `rx` on rows at input sample 0, 10,000, 20,000 and so on.
Call it after the object's `set_telemetry()`; the object needs to know nothing.

Each row says something about the events since the row before, up to and on it:

| `sampler=` | The record                          | Its name       |
| ---------- | ----------------------------------- | -------------- |
| `"last"`   | the latest value, as of that sample | the probe's    |
| `"min"`    | the least                           | `<probe>.min`  |
| `"max"`    | the greatest                        | `<probe>.max`  |
| `"mean"`   | the mean over the events            | `<probe>.mean` |

Ask for several with commas, `"last,min"`. A mean says nothing of a phase that
wraps. Two more stand alone:

| `sampler=` | The record                                                     |
| ---------- | -------------------------------------------------------------- |
| `"next"`   | the first value on the row's sample or after it, at the row    |
| `"change"` | each value that differs from the one before, on its own sample |

**`"next"` is the one to watch with for long.** An object knows before an event
that nobody wants it, and works nothing out; the others need to see every event.

<a id="states"></a>

**A state or a flag is on `"change"` from the start**, whatever the `decim` or
the cadence of its prefix: `.state`, each `.locked`, `.coast` and others. So no
drop is missed between two rows, and a receiver that holds its lock for an hour
writes the flag once. The first value is always written, and closing a capture
writes the last once more. To have a flag at every event instead, name it:
`set_decim("rx.sym.locked", 1)`.

You can put any other value on `"change"` too. That costs the price of every
event, also for the probes beside it that are on `"next"`: an object looks at
its flags for next to nothing, and has to work a value out.

If a change finds the ring full it counts as dropped, and the flag is written at
the next event that finds room. So a reader that fell behind is not left with an
old `locked`.

A row's record is written when the first event after it comes, and there is none
where no event came. For `last`, `next` and `change` that means the value still
holds; the others had nothing to report.

Only a cadence puts probes on common rows. A `decim` counts events, and two
probes on different events, as a code loop's periods and its steers, keep
different samples however they are thinned.

**A row is exact for a probe on an event of its own.** For one on the block, the
value is its block's last one, so shorter blocks give a finer row, and there are
never more rows than blocks. [The table](#instrumented-objects) says which is
which. An AGC is on the block, and on a constant input its row at sample 0 is
the gain at the end of the first block:

```python
import numpy as np

from doppler.agc import AGC
from doppler.telemetry import Telemetry


def rows(block):
    tlm = Telemetry(1 << 14)
    agc = AGC()
    agc.set_telemetry(tlm, "agc", 1)
    tlm.set_cadence("agc", 1024)
    x = np.full(16384, 0.125 + 0j, dtype=np.complex64)
    for i in range(0, x.size, block):
        tlm.set_now(i)
        agc.steps(x[i : i + block])
    tlm.flush()
    r = tlm.read()
    r = r[r["probe"] == tlm.probe_id("agc.gain_db")]
    return r["n"].tolist(), r["value"]


n, gain = rows(4096)  # four blocks, so four rows
assert n == [0, 4096, 8192, 12288]
assert abs(gain[0] - 18.0618) < 1e-3  # dB, 4,095 samples too late

n, gain = rows(1)
assert n[:3] == [0, 1024, 2048]
assert abs(gain[0] - 0.0022) < 1e-3
```

<a id="at"></a>

## A flag over its metric: `at=`

Two probes that report at different times don't plot against each other as they
come. `read_dict(at="rx.lock")` gives every probe one value for each record of
`rx.lock`, and a flag's is the one it holds there. `read_capture()` takes `at=`
too:

```python
from doppler.telemetry import Capture, Telemetry, read_capture

tlm = Telemetry()
lock, locked = tlm.probe("rx.lock"), tlm.probe("rx.locked")
tlm.set_cadence("rx.locked", 1, "change")
with Capture(tlm, 64, "lock.tlm", None):
    for k, metric in enumerate([0.25, 0.5, 1.0, 0.75]):
        tlm.set_now(64 * k)
        tlm.emit(lock, metric)
        tlm.emit(locked, float(metric > 0.5))

assert read_capture("lock.tlm")["rx.locked"].tolist()[:2] == [0.0, 1.0]
rows = read_capture("lock.tlm", at="rx.lock")
assert rows["rx.lock"].tolist() == [0.25, 0.5, 1.0, 0.75]
assert rows["rx.locked"].tolist() == [0.0, 0.0, 1.0, 1.0]
```

To draw a flag by itself, draw steps:
`ax.step(n, locked, where="post")`.

<a id="csv"></a>

## As a table: `write_csv()`

`capture.write_csv("rx.csv")` writes the input sample on the left and a column
for each probe, in memory or from a file. `probes="rx.state,rx.code"` picks
probes and prefixes, in that order.

```python
import numpy as np

from doppler.agc import AGC
from doppler.telemetry import MemoryCapture, Telemetry

x = np.full(4096, 0.125 + 0j, dtype=np.complex64)

tlm = Telemetry()
agc = AGC()
agc.set_telemetry(tlm, "agc", 1)
tlm.set_cadence("agc", 1024)
with MemoryCapture(tlm, 256, None) as cap:
    for i in range(0, len(x), 256):
        tlm.set_now(i)
        agc.steps(x[i : i + 256])

cap.write_csv("agc.csv")
rows = open("agc.csv").read().splitlines()
assert rows[0].startswith("sample,agc.")
assert [r.split(",")[0] for r in rows[1:]] == ["0", "1024", "2048", "3072"]
```

- There is a row where some probe has a record, so with a cadence shorter than
    the time between events the sample column has gaps.
- A cell is empty where its probe has no record at that sample. A probe on
    `last`, `next` or `change`, as every state and flag is, is the exception: it
    is a register, and its cell holds the value it has, from its first record on.
- **A register holds its value after a signal is gone, too**, when the loops it
    described are released. Write the receiver's state or lock probe beside it:
    that is the column that tells.

<a id="seconds"></a>

## In seconds

A record holds a whole input sample, and the sample rate turns it into time.
Ask for it when you read: `read_dict(seconds=True)` and `read_capture(path, seconds=True)` give `(t, values)`, and `write_csv(path, seconds=True)` puts a
`seconds` column beside `sample`. The rate is the capture's clock's; without a
clock give `fs`. Nothing is lost on the way: `round(t * fs)` is the sample.

```python
from doppler.telemetry import MemoryCapture, Telemetry
from doppler.wfm import SampleClock

tlm = Telemetry()
probe = tlm.probe("rx.snr_db")
with MemoryCapture(tlm, 4096, SampleClock(1e6)) as cap:
    for k in range(3):
        tlm.set_now(k * 4096)
        tlm.emit(probe, 12.0 + k)

t, snr = cap.read_dict(seconds=True)["rx.snr_db"]
assert t.tolist() == [0.0, 0.004096, 0.008192]
cap.write_csv("snr.csv", seconds=True)
assert open("snr.csv").read().splitlines()[2] == "4096,0.004096,13"
```

This is the time at the nominal rate, from sample 0. For the time of day, or a
long run, use timestamps.

## Timestamps

A sample clock is never exactly at its nominal rate, so one timestamp at the
start of a run drifts away from it: 11 samples a second at 11 MSa/s and 1 ppm.
Keep each block's own, and give the rows when you read. Each event is then
stamped through the block that holds it:

```python
from doppler.telemetry import Capture, Telemetry, read_capture
from doppler.wfm import SampleClock

tlm = Telemetry()
probe = tlm.probe("rx.snr_db")
blocks = []  # (first input sample, nanoseconds)
with Capture(tlm, 4096, "rx.tlm", SampleClock(1e6)):
    for k in range(3):
        blocks.append((k * 4096, 1_000_000_000 + k * 4_096_004))
        tlm.set_now(k * 4096)
        tlm.emit(probe, 12.0 + k)

t, snr = read_capture("rx.tlm", blocks=blocks)["rx.snr_db"]
assert t.astype("int64").tolist() == [ns for _, ns in blocks]
```

`None` in place of the nanoseconds says that nobody knows the time of that
block; its events are then `NaT`.

## `EventLog` — the run's events, as SigMF annotations

Telemetry is a time series at thousands of records a second. A run's
**events** are the opposite shape: a handful a minute, each one a fact
about a *span* of the sample stream — an emitter seeded at sample
48 000, tracking from there, lost 40 seconds later. SigMF already has a
vocabulary for exactly that, so an event is an annotation:
`core:sample_start`, `core:sample_count`, and the holder's own fields
under a `doppler:` namespace.

A `.sigmf-meta` is one JSON document, which a run cannot keep rewriting
for hours, so the two jobs are kept apart. During the run each event is
one JSON object on one line of a flat file, flushed as it is written —
tail it live, and a crash costs at most the event being written. At
`finalize()` those lines become the `annotations` array of a proper
sidecar, built by the same emitter every other doppler sidecar goes
through, so `global` and `captures` come out spelled identically.

| Member                                      | Purpose                                                |
| ------------------------------------------- | ------------------------------------------------------ |
| `field(name, value)`                        | Stage a number for the next event, as `doppler:<name>` |
| `field_str(name, value)`                    | Stage a string for the next event                      |
| `append(start, label, sample_count=0, …)`   | Write one event and consume the staged fields          |
| `set_dataset(name)` / `set_telemetry(path)` | Name the sample file and the record file, once per run |
| `finalize(meta_path, …)`                    | Write the `.sigmf-meta` sidecar; the log stays open    |
| `close()`, `count`                          | Final verdict on the writes; events appended so far    |

Three rules decide what reaches the document, and all three are the same
rule: **state what is known, omit what is not.**

- **A span of 0 is an instant**, and `core:sample_count` is left out. A
    written `0` would claim a measured span of nothing.
- **Absolute frequency edges need the channel's centre**, which a BLUE
    header carries and a NATS frame does not. Give `EventLog` an `fc` and
    an event's band becomes `core:freq_lower_edge` / `upper_edge`; leave
    it unknown and the offset and width are still recorded as
    `doppler:freq_hz` / `doppler:bandwidth_hz`, so nothing you knew is
    lost and nothing you did not is invented.
- **A run nobody recorded is `core:metadata_only`**, SigMF's own word for
    it, rather than a missing `core:dataset` key a reader has to
    interpret.

```python
import json
import tempfile
from pathlib import Path

from doppler.telemetry import EventLog

d = Path(tempfile.mkdtemp())

log = EventLog(d / "run.events", fc=2.4e9)
log.set_dataset("capture.sigmf-data")
log.set_telemetry("run.tlm")

log.field("emitter", 3)
log.field("cn0_db_hz", 47.5)
log.field_str("state", "tracking")
log.append(48_000, "seeded", bandwidth_hz=4.0e6)

log.field("emitter", 3)
log.append(4_048_000, "lost", sample_count=1024)

log.finalize(str(d / "run.sigmf-meta"), fs=1.0e7)
log.close()

meta = json.loads((d / "run.sigmf-meta").read_text())
first = meta["annotations"][0]
assert first["core:sample_start"] == 48_000
assert first["doppler:emitter"] == 3
assert first["core:freq_upper_edge"] == 2.4e9 + 2.0e6
assert "core:sample_count" not in first  # an instant, not a span
assert meta["global"]["doppler:telemetry"]["path"] == "run.tlm"
```

**A telemetry record says where an event goes.** Its sample is the input sample
on which the event happened, so it is the annotation's `sample_start` in a
recording of the same input, whatever blocks the input came in. Here a receiver
searches a recording, and its changes of state are written beside it:

```python
import json

import numpy as np

from doppler.dsss import AsyncDsssReceiver
from doppler.source import AWGN
from doppler.telemetry import EventLog, MemoryCapture, Telemetry
from doppler.wfm import PN, Gold, Synth

fs, chips, symbols = 6.138e6, 3.069e6, 2700.0
code = Gold().generate(1023)
synth = Synth(
    type="dsss",
    fs=fs,
    sps=2,
    data_code=code.tobytes(),
    symbol_rate=symbols,
    data=PN(length=15).generate(400).tobytes(),
)
x = AWGN(seed=2, amplitude=1.0).generate(600_000)
x[100_000:] += synth.steps(500_000)  # a signal from sample 100,000 on
x.tofile("rx.sigmf-data")

rx = AsyncDsssReceiver(
    code,
    chip_rate=chips,
    symbol_rate=symbols,
    sample_rate=fs,
    doppler_uncertainty=500.0,
    cn0_dbhz=55.0,  # a strong signal, so it locks within its 80 ms
    frame=None,  # symbols only
)
tlm = Telemetry()
rx.set_telemetry(tlm, "rx")
with MemoryCapture(tlm, 10_000, None) as cap:
    for i in range(0, len(x), 10_000):
        tlm.set_now(i)
        rx.steps(x[i : i + 10_000])

log = EventLog("rx.events")
log.set_dataset("rx.sigmf-data")
n, state = cap.read_dict(index=True)["rx.state"]
for k in np.flatnonzero(np.diff(state)) + 1:
    log.append(int(n[k]), ["searching", "refining", "tracking"][int(state[k])])
log.finalize("rx.sigmf-meta", fs=fs)
log.close()

notes = json.load(open("rx.sigmf-meta"))["annotations"]
assert [a["core:label"] for a in notes] == ["refining", "tracking"]
assert notes[0]["core:sample_start"] > 100_000
```

One sidecar therefore indexes all three products of a run — the samples,
the events, the telemetry — each in the format that suits its rate. A
finalize does not end the log: a run that lasts hours can emit a sidecar
an hour and keep appending.

## Instrumented objects

Every tracking loop, the AGC, and the searchers and receivers built from
them expose `set_telemetry(tlm, prefix, decim=1)`; compositions forward the
attach to their embedded loops under a dotted sub-prefix. `None` detaches
everything the attach armed.

<a id="event-sample"></a>

**A record's `n` is the input sample the object was taking when it observed the
event**: the one that completed the symbol, the code period or the dwell,
however the input was cut into blocks. Behind a decimation by `D` a symbol comes
out up to `D - 1` inputs after its strobe, the same number each time the same
input comes. When the symbol was sent is another question, and the filters'
delay is part of the answer. Give `set_now()` the index of each block's first
sample, and `n` is on your index; without it the object counts from the attach.

A state or a flag has a record [when it changes](#states), whatever the event
rate beside it. The last column says where that holds: `n` is the input sample of the **event**
itself, or the first sample of the **block** it was reported in. An `AGC` is on
the block, alone or inside another object.

In C, a caller that steps an object by hand and calls its `_tlm_flush()` attaches
with `_set_telemetry_on(…, 0)`, for the block's index, or latches an enable of
its own.

| Object                       | Probes under `<prefix>`                                                                                                                                                                                                                                                                                                     | Event rate                                                                                                                                                                                                                  | `n` is of the                  |
| ---------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------ |
| `agc.AGC`                    | `.gain_db`, `.level_db`                                                                                                                                                                                                                                                                                                     | per gain update (amortized)                                                                                                                                                                                                 | block                          |
| `track.Costas`               | `.lock`, `.e`, `.freq`, `.locked`, `.nco`, `.freq_rate`, `.order`                                                                                                                                                                                                                                                           | per dumped symbol                                                                                                                                                                                                           | event                          |
| `track.Dll`                  | `.e`, `.rate`, `.lock`, `.locked`, `.nco`, `.prompt_amp`, `.offset_pwr`, `.early`, `.late`                                                                                                                                                                                                                                  | per code epoch                                                                                                                                                                                                              | event                          |
| `track.CarrierNda`           | `.lock`, `.e`, `.freq`, `.locked`, `.nco`, `.freq_rate`, `.freq_rate_held`                                                                                                                                                                                                                                                  | per sample — use `decim`                                                                                                                                                                                                    | event                          |
| `track.SymbolSync`           | `.e`, `.freq`, `.rate`, `.lock`, `.locked`                                                                                                                                                                                                                                                                                  | per recovered symbol                                                                                                                                                                                                        | event                          |
| `track.RateSync`             | `.e`, `.ctrl`, `.rate`, `.lock`, `.locked`, `.mu`, `.prop`, `.integ`                                                                                                                                                                                                                                                        | per recovered symbol                                                                                                                                                                                                        | event                          |
| `track.MpskReceiver`         | `.lock`; `.car.e`, `.car.freq`, `.car.locked`, `.car.nco`; `.sync.*` (`RateSync`'s eight); `.sym.i`, `.sym.q`; `.agc.gain_db`, `.agc.level_db`                                                                                                                                                                              | per recovered symbol; `.agc.*` per gain update                                                                                                                                                                              | event; `.agc.*` block          |
| `track.MpskReceiverR`        | as `MpskReceiver`                                                                                                                                                                                                                                                                                                           | as `MpskReceiver`                                                                                                                                                                                                           | event; `.agc.*` block          |
| `track.BpskReceiver`         | as `MpskReceiver`                                                                                                                                                                                                                                                                                                           | as `MpskReceiver`                                                                                                                                                                                                           | event; `.agc.*` block          |
| `dsss.Despreader`            | `.car.*` (Costas) + `.code.*` (DLL)                                                                                                                                                                                                                                                                                         | per code period                                                                                                                                                                                                             | event                          |
| `correlation.Correlator`     | `.stat`, `.gate`, `.noise`, `.peak`, `.row`, `.col`, `.n_peaks`, `.n_held`, `.conc`, `.hit`                                                                                                                                                                                                                                 | per decided dwell                                                                                                                                                                                                           | event                          |
| `acquire.CarrierAcquisition` | `.stat`, `.thr`, `.hz`, `.n`, `.ready`                                                                                                                                                                                                                                                                                      | per tested block of its transform                                                                                                                                                                                           | event                          |
| `dsss.AsyncDsssReceiver`     | `.state`, `.handover_hz`, `.refused`, `.release`, `.acq.fill`, `.phase.car`, `.phase.code`; `.sym.lock`, `.sym.locked`; `.despread.i`, `.despread.q`; `.cn0`; `.car.*` (`CarrierNda`), `.code.*` (DLL), `.demod.*` (`MpskReceiver`), `.acq.*` (`Correlator`); `.epoch.n`, `.had_lock`, `.coast`, `.hold`, `.polarity_known` | `.acq.fill`, `.phase.*` and `.epoch.n` once a code period; `.sym.lock` per emitted symbol, `.despread.*` one or more a code period, `.cn0` per decision of the code lock, each child at its own rate; the others are states | event; `.demod.agc.*` block    |
| `dsss.Ccsds415Receiver`      | as `AsyncDsssReceiver`                                                                                                                                                                                                                                                                                                      | as `AsyncDsssReceiver`                                                                                                                                                                                                      | event; `.demod.agc.*` block    |
| `dsss.AsyncDsssPool`         | `.r0.*`, `.r1.*` and on, each as `AsyncDsssReceiver`                                                                                                                                                                                                                                                                        | as `AsyncDsssReceiver`                                                                                                                                                                                                      | event; `.r*.demod.agc.*` block |
| `dsss.Ccsds415Pool`          | as `AsyncDsssPool`                                                                                                                                                                                                                                                                                                          | as `AsyncDsssReceiver`                                                                                                                                                                                                      | event; `.r*.demod.agc.*` block |

`resample.RateConverter` has no row because it has no `set_telemetry()` in
Python: the only probes it carries are its AGC's, and the receiver that builds
it reports them, as `MpskReceiver`'s `.agc.*`.

The `.agc.*` probes, `.demod.agc.*` among them, are on the first sample of the
block they came with, not on their event's: the AGC runs inside the resampler,
which has no telemetry clock of its own.

A pool runs its receivers a group of code periods at a time, so the last samples
of a push wait for the next one. Their records are still on their own samples, with
`set_now()` before each push and without.

`AsyncDsssReceiver`'s `.state` is its lifecycle as the C integer: 0
searching, 1 refining, 2 tracking, 3 idle (a pooled receiver holding
nothing), 4 lost. `.handover_hz` is the
Doppler its chain was built from, not the live carrier, which
`status().doppler_hz` reads; `.car.freq` and `.car.nco` are the carrier
loop's own view of it in cycles a sample at the input rate. The demodulator's
carrier loop is off, so `.demod.car.freq` and `.demod.car.nco` are absent, as
they are on any `MpskReceiver` built with `bn_carrier=0`. The
[lifecycle gallery page](../gallery/async-dsss-receiver-lifecycle.md)
captures them and reads the rows back.

The decision probes pair with their statistic probes by design:
`Dll`'s `.locked` is the verify-counted
[lock-detector](../guide/detection.md#lock-verification) output next to
the `.lock` CFAR statistic it is judging, and `MpskReceiver`'s
`.car.locked` is the carrier loop's lock decision next to the `.lock` carrier
metric — plot the pair, [with `at=`](#at), and you see exactly where the declare/drop rule
fired, without re-deriving thresholds consumer-side.

`RateSync`'s `.mu` (also `MpskReceiver`'s `.sync.mu`) is the odd one out:
every other timing probe is an *error* or a *correction*, while `.mu` is
the timing NCO's own phase — the terminal resampler's accumulator, in
`[0, 1)` output periods, so the polyphase arm the last output read is
`mu * num_phases`. It answers a question the error signals cannot: a
steady `.mu` means the loop has settled on a sampling phase, one that
slews and wraps means a residual *rate* error still unabsorbed (one wrap
is one output period of slip), and hash means the loop is being driven by
something that is not a timing error. Read it alongside `.e` and `.ctrl`
and the three give cause, response, and result.

## Threading model

The ring is single-producer / single-consumer: everything that emits
(attached objects stepping, `emit`/`set_now`) stays on one producer
thread; `read()`/`dropped` may run on one other thread. Register all
probes before the producer starts.

`AsyncDsssPool` and `Ccsds415Pool` run their receivers on several threads and still take
one context: the thread that calls `push()` is the producer. The number of workers changes
no record, no order and nothing a full ring drops.

## Example — watching the AGC gain converge

Instrumented objects expose `set_telemetry(tlm, prefix, decim=1)`; the
AGC registers `"<prefix>.gain_db"` and records the loop-filter integrator
once per gain-update event:

```python
import numpy as np

from doppler.agc import AGC
from doppler.telemetry import Telemetry

tlm = Telemetry(1 << 14)
agc = AGC(ref_db=0.0, loop_bw=0.0025, alpha=0.05)
agc.set_telemetry(tlm, "agc", decim=1)

x = np.full(4096, 0.125 + 0j, dtype=np.complex64)  # quiet input
agc.steps(x)

recs = tlm.read()
gain = recs[recs["probe"] == tlm.probe_id("agc.gain_db")]["value"]
assert len(gain) == 4096 // agc.decim  # one record per control update
assert gain[-1] > gain[0]  # commanded gain rises toward the reference
assert tlm.dropped == 0
```

## Over the wire — TLM16 frames

Telemetry crosses processes as `TLM16` frames on the NATS wire layer: a
C pipeline drains its ring with the `dp_tlm_sink_*` helper
(`stream/tlm_sink.h`, in the optional `libdoppler_stream`
component), and a Python producer publishes `read()` output directly.
Either way, `Subscriber.recv()` decodes the frame back into the exact
`read()` dtype:

This needs a NATS broker on `:4222` ([NATS Broker](../install/broker.md)
installs and runs one).

<!-- docs-snippet: broker=publishes and receives one TLM16 frame over NATS; needs a broker on :4222 -->

```python
import time
from doppler.stream import Publisher, Subscriber, TLM16

pub = Publisher("nats://127.0.0.1:4222/tlm", TLM16)
sub = Subscriber("nats://127.0.0.1:4222/tlm")
time.sleep(0.5)  # core NATS drops a frame sent before the subscription lands

pub.send(recs)  # the structured array read above, verbatim (read() drains)
recs, hdr = sub.recv(timeout_ms=2000)
assert hdr["kind"] == TLM16  # telemetry is a frame kind; format stays 0
assert recs.dtype.names == ("n", "value", "probe", "flags")
```

## Example — probes, records, decimation

Python-side producers emit named probes through the same ring:

```python
from doppler.telemetry import Telemetry

tlm = Telemetry(1 << 12)
snr = tlm.probe("rx.snr_db", decim=1)
for block in range(4):
    tlm.set_now(block * 4096)
    tlm.emit(snr, 12.0 + block)

recs = tlm.read()
assert recs["n"].tolist() == [0, 4096, 8192, 12288]
assert recs["value"].tolist() == [12.0, 13.0, 14.0, 15.0]
```

`Telemetry.stats()` returns a `TelemetryStats` record by value: the counters the ring keeps.

## Sample type and endian names

`STYPE` and `ENDIAN` list the strings `EventLog.finalize()` takes for
`sample_type=` and `endian=`, in C enum order (a name's index is its C
value):

```pycon
>>> from doppler.telemetry import STYPE, ENDIAN
>>> STYPE.index("ci16"), ENDIAN
(3, ('le', 'be'))

```
