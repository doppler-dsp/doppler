---
description: "FrameReader: push bits, get frames. Any length, either sign, no block size, with the frame error rate counted on the way."
---

# Reading Frames

You have the bits a demodulator decided. `FrameReader` gives you the frames in
them. Give it the description of the frame, the same one the transmitter used,
and push the bits as they come:

```python
import numpy as np

from doppler.wfm import Ccsds415Frame, FrameReader

# What was sent: three CCSDS 415.1-B-1 frames of 3, 40 and 7 octets.
rng = np.random.default_rng(1)
data = [rng.integers(0, 2, 8 * octets, np.uint8) for octets in (3, 40, 7)]
bits = np.concatenate([Ccsds415Frame(d.size // 8).bits(d) for d in data])

reader = FrameReader(Ccsds415Frame(1))
for i in range(reader.push(bits)):
    assert np.array_equal(reader.frame_data(i), data[i])
```

There is no search to run first, no length to give and no block size to pick.
A frame comes out with its last bit, however the stream was cut.

- **Any length.** A 415 frame says its own length in its header, so one
    description reads them all. The octets you give it (`1` above) do not
    matter here.
- **Either sign.** A receiver that locks half a turn off gives every bit
    complemented. The reader sees it at the marker and turns the frame over.
- **Only good frames.** One whose check fails is counted, not given out. A
    frame that has no check is given out with `units` 0.

## What a frame says about itself

`frames()` is a table with a row for each frame of the last `push()`:

```python
f = reader.frames()
assert f["data_bits"].tolist() == [24, 320, 56]
assert f["passed"].all()
assert not f["inverted"].any()
```

| column                   | what it is                                                 |
| ------------------------ | ---------------------------------------------------------- |
| `at`                     | where the marker starts, in bits pushed so far             |
| `n_bits`, `data_bits`    | the frame's length, and its data's                         |
| `inverted`               | 1 when it arrived complemented                             |
| `passed`                 | 1 when its check passed                                    |
| `checked`, `units`, `ok` | stages undone, checks made, and how many were good         |
| `corrected`, `symbols`   | codewords a block code repaired, and the symbols that took |

**Read a header field** from the whole frame, which `frame_bits()` gives with
its errors repaired:

```python
assert Ccsds415Frame(1).read_field(reader.frame_bits(0), "scid") == 42
```

**Watch the margin.** On a frame with a Reed-Solomon code, one with 0 symbols
repaired and one with 80 both pass, and only `symbols` tells them apart. It
rises as the signal gets weaker, long before the first frame is lost.

**See a slip.** For frames that follow each other, the next one is `n_bits`
further on. If it is not, bits were lost or gained between them:

```python
assert (np.diff(f["at"].astype(int)) == f["n_bits"][:-1]).all()
```

The rows, `frame_data()` and `frame_bits()` are those of the last `push()`.
What they return is yours to keep.

## The frame error rate

The reader counts as it goes, and needs to know nothing of what was sent:

```python
stream = np.tile(bits, 100)
stream ^= (rng.random(stream.size) < 1e-3).astype(np.uint8)
reader.reset()
reader.push(stream)
reader.end()  # nothing more comes: count the last one too, if it failed

rate = reader.fer()
assert reader.good_frames + reader.bad_frames > 280
assert rate.lo < rate.p_hat < rate.hi  # with its 99 % interval
```

**It reads low, most of all for short frames on a weak signal.** A frame whose
marker was missed was never seen, and one with a damaged length can hide the
frames behind it. For 415 frames of 8 octets it reads 43 % low at an Es/N0 of
4 dB and 26 % at 6 dB; for 64 octets or more, at most 2 %.

**The interval covers chance alone**, not the frames the reader cannot see. For
short frames on a weak signal take the rate as a lower bound: there it was 0.32
where 0.56 were lost. When you know how many were sent, as on a test bench,
`good_frames` gives the exact figure:

```python
sent = 300
lost = sent - reader.good_frames
assert lost >= reader.bad_frames
```

[A Frame Error Rate You Can Quote](../gallery/frame-error-rate.md) does this
over a range of Es/N0. If you find and check frames your own way, count them
with [`FrameMeter`](error-rates.md#the-fourth-metric-needs-no-truth-and-still-sees-a-false-lock).

**A passed check is not a proof.** A CRC of 16 bits lets one damaged frame in
65,536 through. Noise pushed for a long time, or a very weak signal, will give
one some day.

## Your own frame

Any [`FrameDesc`](wfmgen/python.md#framedesc-the-same-frame-deferred) with a
marker will do. This one has a length field, so its frames may be of any
length up to 255 octets:

```python
from doppler.wfm import STAGE_CRC16, FrameDesc, field_bits


def describe(octets, data=None):
    d = FrameDesc()
    d.add_field("sync", field_bits("0x1ACFFC1D"))
    d.add_field("version", field_bits("0x5"))
    d.add_derived("length", 8)
    if data is None:
        d.add_data("data", 8 * octets)
    else:
        d.add_field("data", data)
    d.add_derived("crc", 16)
    d.set_count("length", "data", "data", unit_bits=8)
    d.add_stage_over(STAGE_CRC16, "version", "crc")
    d.set_fixed("version")
    return d


payload = rng.integers(0, 2, 8 * 25, np.uint8)
tx = describe(25, payload)
tx.build()

reader = FrameReader(describe(1))
assert reader.push(tx.bits()) == 1
assert np.array_equal(reader.frame_data(0), payload)
```

- **The marker** is the last field of fixed bits ahead of what the stages
    cover. Where that does not tell, `set_marker("sync")` names it.
- **`set_fixed("version")`** says that field never changes. A start with other
    bits there is no frame, which keeps false ones out.
- **The length field** has to stand ahead of the data, and only a CRC may
    cover it: the reader needs it before the frame has ended.

**Errors in the marker.** Left alone, `max_errors` is -1, and the reader works
out how many wrong bits to allow: as few as it can while still finding the
marker as surely as CCSDS finds its 16 bits with one wrong. A long marker needs
few, and then hardly ever starts a frame in noise. `reader.max_errors` shows
the number:

```python
assert reader.max_errors == 3  # for these 32 bits; 1 for the 16 of EB90
```

| marker  | errors allowed | starts in random bits, one in |
| ------- | -------------- | ----------------------------- |
| 16 bits | 1              | 1,928                         |
| 24 bits | 2              | 28,000                        |
| 32 bits | 3              | 390,000                       |
| 64 bits | 6              | 110,000,000,000               |

A marker that looks like itself a few bits further on, such as `AAAA`, is
refused, since it cannot give a place.

## Coded frames

A description may have a Reed-Solomon or a BCH code and a randomizer. The reader undoes
them, and gives out what they covered.

**A convolutional code comes off first**, because it covers the marker too.
Decode the symbols with [`Viterbi`](channel-coding.md) and push what comes out.
You can pass the description that has the convolutional stage in it: the reader
leaves that stage out, does not count it in `checked`, and it is the last one,
`desc.n_stages() - 1`.

## QPSK

A receiver on QPSK can lock a quarter turn off as well, which no sign can
repair. Give each of the two quarter turns a reader of its own, and keep the one
with good frames, as [A Framed Link](../gallery/framed-link.md) does.

## Frames straight from a receiver

`AsyncDsssReceiver`, `AsyncDsssPool` and the two `Ccsds415` classes have a
reader inside. `Ccsds415Receiver` and `Ccsds415Pool` read the 415 frame; give
`AsyncDsssReceiver` or `AsyncDsssPool` the description of any other as `frame`.
Ask the receiver for its frames after each `steps()`:

```text
rx = Ccsds415Receiver(code)
symbols = rx.steps(x)
for i, f in enumerate(rx.frames()):
    use(rx.frame_data(i), f["at"])      # `at` is the input sample here

rx.end()                                # the recording is over
for i, f in enumerate(rx.frames()):     # once more: the last frame
    use(rx.frame_data(i), f["at"])
rx.fer()
```

- **`at` is the input sample** where the marker began, not a count of bits.
- **Several signals:** in the pool the receiver's number comes first,
    `pool.frames(i)` and `pool.frame_data(i, k)`. Its counts go on when it is
    given another signal.
- **When the recording is over, call `end()`** and read `frames()` once more.
    A frame's last symbols are still in the receiver when its last sample has
    gone in, and `end()` brings them out. A frame the recording stops in is in
    no count: nobody can say whether it would have been good. The pool has one
    `end()` for all its receivers.
- **A signal that goes away** needs no `end()`: the receiver lets go by itself.
    A frame under way then counts as bad: it was sent and did not arrive. The
    noise before it lets go adds a bad frame nobody sent once in about 60
    losses.
- **`fer()` is a lower limit.** A frame whose start was missed is in no count.
- **No frame:** `frame=None` gives symbols only.

## When a signal goes away

Call `end()`. Nothing of a frame under way is joined to what comes next, and it
is in no count. `at` goes on counting.

To move the work to another process, save the reader in the middle of a frame
and [go on there](state-serialization.md): the frame still comes out.

## See also

- [`FrameReader`][doppler.wfm.FrameReader], every call.
- [Frames](../design/frames.md#what-do-you-want-to-do): which call does what,
    and [how the reader decides what is a frame](../design/frames.md#a-continuous-signal).
- What it was measured to do:
    `src/doppler/wfm/tests/validation/frame_reader/results.md`.
