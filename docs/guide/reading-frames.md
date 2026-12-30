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
reader.end()  # nothing more comes: a frame cut short counts as bad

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
where 0.56 were lost. On a test bench you know what was sent, and can have
[the true rate](#the-true-rates-on-a-test-bench).

[A Frame Error Rate You Can Quote](../gallery/frame-error-rate.md) does this
over a range of Es/N0. If you find and check frames your own way, count them
with [`FrameMeter`](error-rates.md#the-fourth-metric-needs-no-truth-and-still-sees-a-false-lock).

**A passed check is not a proof.** A CRC of 16 bits lets one damaged frame in
65,536 through. Noise pushed for a long time, or a very weak signal, will give
one some day.

## The bit error rate

Every 415 frame has 403 bits in front of its data that everyone knows: the gap
and the acquisition sequence. The reader compares them, so it can tell the bit
error rate of a live signal, again without knowing what was sent:

```python
rate = reader.ber()
assert rate.lo < 1e-3 < rate.hi  # the rate the bits were damaged at
assert rate.symbols > 100_000  # known bits compared, in 300 frames
```

It takes about 30 frames for 100 errors at an Es/N0 of 4 dB, and 1,300 at 8 dB.
Bad frames count as well as good ones.

- **No estimate is NaN, never 0.** That is so before the first frame, and for a
    frame with fewer than 64 known bits ahead of its marker.
- **It is the rate of the bits you push.** Behind a Viterbi that is the rate
    after decoding, whose errors come in bursts, so the interval is too narrow.
- **It sees the frames that were found.** In a fade those are the better ones,
    so it reads low there. It also does when more than 1 bit in 20 is wrong; the
    weakest 415 signal the receiver is made for, 4 dB, has 1 in 80.

A gap shorter than described, a first frame or a lost one do no harm. The
reader finds out how much of the run is there, and leaves out what it is not
sure of. So `symbols` grows by 403 for a frame behind a good one, and by 320
for a first frame or one behind a lost one.

## The true rates, on a test bench

`fer()` and `ber()` work on a live signal, and see only the frames that were
found. Where the test signal is yours, say what is sent. The reader then
compares every frame with it, bad ones included, and notices the missing ones.

**If the data is a PN sequence**, as test equipment sends it, its length is all
there is to say:

```python
from doppler.wfm import PN, Ccsds415Frame, FrameReader

pn = PN(seed=1, length=9, lfsr="fibonacci")  # the PN9 of ITU-T O.150
sent = Ccsds415Frame(64)
frames = [sent.bits(pn.generate(64 * 8)) for _ in range(200)]
frames[50][:] = 0  # one that never arrives
stream = np.concatenate(frames)
stream ^= (rng.random(stream.size) < 1e-3).astype(np.uint8)

reader = FrameReader(sent)
reader.set_truth_pn(9)
reader.push(stream)
reader.end()  # decides the newest frames too

fer, ber = reader.true_fer(), reader.true_ber()
assert ber.lo < 1e-3 < ber.hi
assert fer.symbols == 200  # the missing one is in it
assert fer.errors == 200 - reader.good_frames
```

There is no seed to give and nothing to line up: the reader finds where the
sequence stands, its sign, and which of the two forms of `PN` it is. Reception
may start anywhere in it.

**If the data is your own**, give each frame's, in the order sent and before its
last bits are pushed:

```python
reader = FrameReader(sent)
for _ in range(20):
    data = rng.integers(0, 2, 64 * 8, np.uint8)
    reader.add_truth(data)
    reader.push(sent.bits(data))
reader.end()
assert reader.true_fer().errors == 0
assert reader.truth_counts().good == 20
```

**Look at `truth_counts()` as well.** The rates cover the frames whose place
could be told. Two counts say when there are others:

| count      | what it means                                                                            |
| ---------- | ---------------------------------------------------------------------------------------- |
| `unplaced` | good frames that fit nothing you said was sent; all of them, if the sequence is another  |
| `gaps`     | how often the number of missed frames could not be told, as after a break in a PN stream |

- **No estimate is NaN, never 0**, as before the first frame that is placed.
- **`compared()` has a row for each frame** the last push decided, with its
    number and how many of its data bits were wrong.
- **`true_ber()` is the rate of the data, after decoding.** It leaves out the
    frames that were missed, which have no bits to compare.
- **A frame of your own with no known bits ahead of its marker:** use
    `add_truth()` on a weak signal. With a PN sequence `true_ber()` stays
    right, but where bits are wrong 1 frame in 4,000 or more is compared at the
    wrong place, so do not rely on `compared()`'s `at`.
- **`reset()` and `set_state()` forget what was sent.** Say it again after them.

[Frames against the truth](../design/frame-truth.md) says how a frame is told
from its neighbors, and where that ends.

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

## When a signal goes away

Call `end()`. A frame under way counts as bad, and nothing of it is joined to
what comes next. `at` goes on counting.

To move the work to another process, save the reader in the middle of a frame
and [go on there](state-serialization.md): the frame still comes out.

## See also

- [`FrameReader`][doppler.wfm.FrameReader], every call.
- [How it decides what is a frame](../design/async-receiver-frame.md#reading-frames-from-the-stream).
- What it was measured to do:
    `src/doppler/wfm/tests/validation/frame_reader/results.md`.
