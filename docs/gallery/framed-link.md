---
description: "framed BPSK/QPSK from one FrameDesc, received by MpskReceiver, read by FrameReader."
---

# A Framed Link, Checked by Its Description

<p class="github-only">
GitHub shows this page without the code it includes.
<a href="https://doppler-dsp.github.io/doppler/gallery/framed-link/">Read it on the documentation site</a>.
</p>

One `FrameDesc` describes a frame — a sync word, a payload, a CRC-16 — and
that same description is used on both ends of the link. wfmgen builds the
waveform from it; `MpskReceiver` recovers the symbols; `FrameReader`, given the
same description, finds and checks every frame. Nothing about the frame is
written twice.

The example runs BPSK and QPSK at Es/N0 = 14 dB with a carrier offset the
receiver has to remove, 200 frames of 48 payload bits each.

## What it shows

**Phase ambiguity is resolved by the sync word.** A carrier loop settles on
one of `M` equivalent phases (two for BPSK, four for QPSK) and cannot tell
which. Half a turn complements every bit, and the reader undoes that by itself.
A quarter turn it cannot see, so QPSK gets two readers, and the one that finds
good frames has the right one.

**Every frame after the lock transient passes, with the right payload.** The
first frames are lost while the loops settle — 1 of 200 for BPSK and 4 of
200 for QPSK, which has half the symbols per bit, on the run printed by the
script. The last one's end is still in the receiver's filter when the stream
stops. The script allows the loops `SETTLE = 12` frames; after that every frame
comes out in turn, each where the one before it ends.

**The check is a real detector.** One flipped bit keeps a frame back. At 4 dB
Es/N0 more than half the frames are damaged and fail, and none comes out with a
payload that was never sent.

The script asserts all of this and exits non-zero if any claim breaks. Its C
twin is `native/examples/framed_link_demo.c`.

## The code

```python
--8<-- "src/doppler/examples/framed_link_demo.py:link"
```

## Related

- [Reading Frames](../guide/reading-frames.md) — `FrameReader`, from the start.
- [M-PSK Receiver](mpsk-receiver.md) — the receiver used here.
- [`FrameDesc`](../guide/wfmgen/python.md#framedesc-the-same-frame-deferred) — the description both ends share.
