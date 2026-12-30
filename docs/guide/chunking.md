---
description: "Work through a recording or a signal of any length in chunks: the loop, the proof that the split changes nothing, and how large a chunk should be (Python and C)."
---

# Large Data in Chunks

<p class="github-only">
GitHub shows this page without the code it includes.
<a href="https://doppler-dsp.github.io/doppler/guide/chunking/">Read it on the documentation site</a>.
</p>

**Make the object once, then call it on one chunk after another.** It remembers
where it was, so the outputs together are, bit for bit, what one call on
everything gives ([a few things differ](#what-is-different)). Start with chunks
of **65,536 samples**.

```python
from doppler.ddc import DDC
from doppler.source import AWGN

CHUNK = 65_536

source = AWGN(seed=1)                    # any signal, of any length
ddc = DDC(norm_freq=-0.1, rate=0.25)     # made once, before the loop
for _ in range(10):
    y = ddc.execute(source.generate(CHUNK))
```

Do this even when everything would fit in memory. One call on 16 million samples
is slower than the same work in chunks, and takes over 200 times the memory
([the table](#how-large-a-chunk)).

## A signal doppler makes

`Composer.stream()` hands a scene out in chunks. Here they go straight to a file:

```python
from doppler.wfm import Composer, Segment, Writer

FS = 1e6  # samples a second

scene = Composer(Segment("qpsk", fs=FS, freq=100e3, sps=8, snr=15,
                         num_samples=1_000_000))
with Writer("recording.blue", FS, file_type="blue") as w:
    for x in scene.stream():
        w.write(x)
```

`scene.compose()` would build all of it in memory first. For one source without a
scene, call `Synth.steps(n)` again and again: each call gives the next `n`
samples.

## A recording from a file

`Reader.stream()` hands a file out in chunks, and the loop ends with the file:

```python
from doppler.wfm import Reader

ddc = DDC(norm_freq=-0.1, rate=0.25)
with (
    Reader("recording.blue") as r,
    Writer("channel.blue", r.fs * ddc.rate, file_type="blue") as w,
):
    for x in r.stream():
        w.write(ddc.execute(x))
```

The last chunk is shorter than the others and needs nothing special. You can stop
early: the next `stream()` or `read()` goes on from there. Ctrl-C comes out of the
loop as `KeyboardInterrupt`, and the `with` closes both files.

For a file that something is still writing, loop over `r.stream(follow=True)`. It
hands out what has arrived and waits for more, until the writer closes a BLUE file
or you stop it. `r.ending` says which.

[Reading captures](wfm-io/reading.md) has the file types, and how to start in the
middle of a recording.

## The split changes nothing

The same samples go in at once, and then cut in three ways. The outputs have to
be equal in every bit:

```python
import numpy as np

from doppler.filter import FIR
from doppler.resample import RateConverter

with Reader("recording.blue") as r:
    x = r.read(300_001)

rng = np.random.default_rng()
cuts = {
    "chunks of 4,096": np.arange(4_096, len(x), 4_096),
    "chunks of 777": np.arange(777, len(x), 777),
    "random sizes": np.sort(rng.integers(0, len(x), 100)),
}
objects = {
    "FIR": lambda: FIR(np.hanning(63).astype(np.float32)),
    "DDC": lambda: DDC(norm_freq=-0.1, rate=0.25),
    "RateConverter": lambda: RateConverter(0.37),
}
for name, make in objects.items():
    whole = make().execute(x)
    for how, at in cuts.items():
        obj = make()
        pieces = [obj.execute(chunk) for chunk in np.split(x, at)]
        assert np.array_equal(np.concatenate(pieces), whole)
        print(f"{name:14}{how:17}the same bits")
```

A receiver has a search and several loops inside, and the same holds for its
symbols and its frames:

```python
from doppler.ccsds import ccsds415_point
from doppler.dsss import Ccsds415Receiver
from doppler.wfm import PN, Ccsds415Frame, Gold, Synth

SAMPLES_A_CHIP = 2
SECONDS = 0.9
FRAMES = 10
FRAME_OCTETS = 2  # of data in each frame

point = ccsds415_point()
fs = SAMPLES_A_CHIP * point.chip_rate
code = Gold().generate(point.code_len)
sent = Synth(
    type="dsss", fs=fs, sps=SAMPLES_A_CHIP, symbol_rate=point.symbol_rate,
    data_code=code, frame=Ccsds415Frame(FRAME_OCTETS),
    data=PN(length=9).generate(FRAMES * 8 * FRAME_OCTETS),
).steps(int(SECONDS * fs))

one_call = Ccsds415Receiver(code, sample_rate=fs)
symbols = one_call.steps(sent)

chunked = Ccsds415Receiver(code, sample_rate=fs)
pieces = [chunked.steps(chunk)
          for chunk in np.split(sent, np.arange(CHUNK, len(sent), CHUNK))]

assert np.array_equal(np.concatenate(pieces), symbols)
assert chunked.good_frames == one_call.good_frames > 0
```

[#1896](https://github.com/doppler-dsp/doppler/issues/1896) lists the objects
that have no test of it yet: check before you rely on it, as above.

## How large a chunk

65,536 samples, and `stream()` uses that unless you give it another number. This is
a loop that reads a recording, tunes it and writes it back, at each size, on one
x86 laptop:

| Chunk, samples | Speed, MS/s | Memory, MiB |
| -------------: | ----------: | ----------: |
|             64 |          52 |   under 0.1 |
|          1,024 |         128 |   under 0.1 |
|          4,096 |         140 |         0.1 |
|     **65,536** |         158 |         2.1 |
|        262,144 |         155 |          10 |
|      1,048,576 |         129 |          46 |
|     16,777,216 |         121 |         449 |

- **A small chunk costs time**: much of it goes into making the calls.
- **A large chunk costs memory**, and is slower again from about a million
    samples.
- **In between it hardly matters.** Take a smaller chunk if you need results
    sooner: at 1 MS/s, 65,536 samples are 66 ms of signal.

`make bench-chunk-size`, in a source checkout, prints this table for your
machine.

## What goes wrong

- **A new object for every chunk.** Each one starts from nothing, so every chunk
    begins with a disturbance and a jump in phase:

    ```python
    chunks = np.split(x[:300_000], 4)
    one = DDC(norm_freq=-0.1, rate=0.25)
    right = np.concatenate([one.execute(c) for c in chunks])
    wrong = np.concatenate(
        [DDC(norm_freq=-0.1, rate=0.25).execute(c) for c in chunks]
    )
    assert not np.allclose(wrong, right, atol=0.1)
    ```

- **`reset()` between chunks.** It does the same. Use it before a new signal.

- **Leaving out the last chunk because it is short.** The end of the recording
    is lost.

- **Keeping every output in a list.** Then the output fills the memory instead of
    the input. Write each one out, or keep only the figure you need from it.

## What is different

| What                                                                                              | What to do                                                                                                                                                                    |
| ------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `FFT`, `ToneMeasure`: one call is one answer                                                      | Give them the whole block they need. For a long signal, [`PSD`](spectral-psd.md) averages its spectrum and [`Spectrogram`](spectrogram.md) gives every row. Both take chunks. |
| [`AGC`][doppler.agc.AGC] updates its gain every `decim` samples, 8 by default                     | Use chunks of a multiple of `decim`, such as 65,536: then it is bit for bit the same. A call that ends in between updates the gain early.                                     |
| [`Specan`][doppler.analyzer.Specan] is a display: one call gives one spectrum at most, the newest | Give it about one window of samples at a time. For a measurement over the whole signal use [`PSD`](spectral-psd.md).                                                          |
| An index you find in an output, with `np.argmax` say                                              | It counts from the start of that output. Add the lengths of the ones before it.                                                                                               |
| `Ddcr`, the down-converter for real samples, `LO.mix_down` and `CarrierMpsk`                      | Their outputs are equal only within rounding ([#3752](https://github.com/doppler-dsp/doppler/issues/3752) for `Ddcr`). Compare them with `np.allclose`.                       |
| [`Despreader`](dsss-receivers.md#despreader-continuous-tracking-receiver)                         | The last bits of its prompts depend on the split. Cut the stream the same way when you need the same bits.                                                                    |
| The next stage needs an exact size, and the chunks differ                                         | Put a [ring buffer](ring-buffers.md) in between.                                                                                                                              |

## The same in C

Size the output buffer once, for the largest chunk, with the object's own
`_max_out()`. The loop then allocates nothing. `DP_STREAM_BLOCK` in `doppler/wfm/wfm_stream.h` is
the size `stream()` uses:

```c
--8<-- "native/examples/chunking_demo.c"
```

## See also

- [Ring Buffers](ring-buffers.md): the signal arrives on another thread.
- [State Serialization](state-serialization.md): stop after a chunk and go on in
    another process.
- [Threads](threads.md): one core is not enough.
