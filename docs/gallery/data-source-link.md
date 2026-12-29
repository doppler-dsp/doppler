---
description: "a data source sent one chunk per burst, received by DsssBurstReceiver, and read back byte for byte with the same FrameDesc."
---

# A Message Over DSSS, Received and Deframed

<p class="github-only">
GitHub shows this page without the code it includes.
<a href="https://doppler-dsp.github.io/doppler/gallery/data-source-link/">Read it on the documentation site</a>.
</p>

A message is split into 48-bit chunks, one chunk per frame, and each frame
is spread into a DSSS burst. `DsssBurstReceiver` finds every burst; the
**same** `FrameDesc` the transmitter was given then checks each frame and
returns its chunk. The message comes back from the capture alone — there is
no hand-slicing of bit positions and no second copy of the frame layout.

## What it shows

**The run is exactly the frames.** The message's bits are the segment's
`data`, the description `[sync | data:48 | crc16]` says how each frame is
made, and the short last chunk is padded from `fill`. No `num_samples` is
given: the run length is the frames', derived.

**The receiver is built from the description.** The sync word and the frame
length are the description's, so the receiver finds all six bursts at their
exact samples, and `FrameDesc.check` passes every frame's CRC-16.

**The message comes back byte for byte.** `FrameDesc.read_field_bits` reads
each frame's payload by its name. Concatenated, the chunks reproduce the
message, and the spare bits of the last frame are the fill.

**The check is a real detector:** one flipped payload bit fails it.

**No frame reader is needed here.** The receiver hands back one whole frame
for each burst, so there is nothing to find. In a stream of bits,
[`FrameReader`](../guide/reading-frames.md) finds each frame and checks it.

The script asserts all of this and exits non-zero if any claim breaks. Its C
twin is `native/examples/data_source_link_demo.c`.

## The code

```python
--8<-- "src/doppler/examples/data_source_link_demo.py:link"
```

```python
--8<-- "src/doppler/examples/data_source_link_demo.py:deframe"
```

## Related

- [DSSS Burst Receiver](dsss-burst-receiver.md) — the receiver used here.
- [A Framed Link, Checked by Its Description](framed-link.md) — the same idea
    for BPSK and QPSK.
