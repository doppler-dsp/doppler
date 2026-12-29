---
description: "a frame as a list of fields and a list of stages, each carrying the span it covers: why a pipeline cannot express the one thing CCSDS's stages disagree about, and what an outer code reports on the receive side that a CRC cannot"
---

# A CCSDS CADU, as a Frame Description

<p class="github-only">
GitHub shows this page without the code it includes.
<a href="https://doppler-dsp.github.io/doppler/gallery/ccsds-link/">Read it on the documentation site</a>.
</p>

![what an outer code repairs, and what it refuses](../assets/ccsds_link_demo.png)

A frame is a list of **fields** that appear on the wire and a list of
**stages** that transform them — each stage carrying the **span it covers**.
CCSDS is not a mode this library switches into; it is a configuration of that
description, in the same way `dp_CCSDS_TM_CONV` configures a convolutional code
and `dp_CCSDS_TM_RS` configures a Reed-Solomon one.

Three fields and three covers is the whole of it:

```text
fields:  [ ASM | Transfer Frame | R-S check symbols ]

stages:  outer (R-S)     covers { frame, check }      starts behind the marker
         randomiser      covers { frame, check }      starts behind the marker
         inner (conv)    covers { ASM, frame, check } marker INCLUDED
```

## Why a span and not an order

The stages disagree about what they cover, and that disagreement is the one
thing no individual kernel can be wrong about:

| stage                 | covers the ASM? | 131.0-B-3 §           |
| --------------------- | --------------- | --------------------- |
| Reed-Solomon (outer)  | no              | 9.5.1, 9.2.1.5        |
| pseudo-randomiser     | no              | 10.3.2, 10.3.4 note 1 |
| convolutional (inner) | **yes**         | 3.2.1, 9.2.1.4        |

Those section numbers are **B-3's**, the issue this component was written
against; 131.0-B-6 (April 2026) is current and renumbered them without
changing what they say
([gh-865](https://github.com/doppler-dsp/doppler/issues/865)).

9.2.1.5 states both halves in one sentence — *"the ASM shall be encoded by the
inner code but not by the outer code"* — and 10.3.4's first NOTE states the
third outright: *"The ASM was not randomized and is not derandomized."*

So a pipeline is the representation that **cannot** express this. A chain of
optional transforms applied to "the frame" is right at three stage boundaries
and wrong at the fourth — and wrong in the direction that still encodes, still
decodes against a receiver of your own construction, and syncs to nothing.
A span makes the disagreement a value a test can assert.

The rule generalises past CCSDS, which is why the flags are not named after
it. A marker, a preamble and a sync word are all things a receiver **finds**,
so all three must look the same in every frame; the data group is what gets
coded and scrambled. CCSDS states that for its own ASM, and the reason it
gives is exactly as true of a Barker sync word.

## Describing one

```python
--8<-- "src/doppler/examples/ccsds_link_demo.py:cadu"
```

`FrameDesc` is `Frame`'s deferred flavor: the same constructor, but it stops
before materialising so the fields are a starting point you extend. Empty
arrays begin from nothing.

## From the command line

The same description, handed to `wfmgen` as a file — the form a scene's
`"frame"` key holds. Depth 5, so the payload is `223 × 5` octets and the
outer code's parity `32 × 5`:

```json title="cadu5.json"
{
  "fields": [
    {"name": "asm", "spec": "0x1ACFFC1D"},
    {"name": "payload", "spec": "pn:8920:15"},
    {"name": "rs_parity", "bits": 1280, "derived_by": 1}
  ],
  "stages": [
    {"kind": "rs", "first_field": 1, "n_fields": 2, "depth": 5},
    {"kind": "randomise", "first_field": 1, "n_fields": 2, "depth": 1},
    {"kind": "conv", "first_field": 0, "n_fields": 3,
     "emit_num": 2, "emit_den": 1}
  ]
}
```

```sh
wfmgen --type bits --modulation bpsk --frame cadu5.json \
       --sps 1 -o cadu.cf32
```

The randomiser's `depth` names **which** generator: `1` is 131.0-B-6
10.4.1's 131071-bit sequence, which the standard requires, and `2` is
10.4.2's 255-bit one, kept for backward compatibility only. The two are
**not interchangeable on the air**, so the description carries which was
used and `--record` writes the description whole — `--from-file` on that
record reproduces the samples byte for byte.

A payload off the `223 × I` grid is **refused, not padded** — virtual fill is
not implemented ([gh-813](https://github.com/doppler-dsp/doppler/issues/813)),
and a silently padded codeblock is the wrong length for the receiver it was
aimed at. Every key the file takes is in
[Coded frames](../guide/wfmgen/waveforms.md#coded-frames-frame-file).

## What the receive side buys — the plot

A contiguous burst of `B` symbols lands as `ceil(B / I)` errors in each
codeword, so interleaving depth `I` trades **no rate at all** for an `I`-fold
longer correctable burst. At `I = 5` and `E = 16` the boundary is exactly 80
symbols.

**Top panel** — symbol errors repaired, green while the frame survives and red
once it does not. The ramp is the outer code spending its budget one symbol at
a time.

**Bottom panel** — units still good, and it is what keeps the top panel
honest. Past 80 the repair count **falls**, and on its own that would read as
"less damage". It is the opposite: a refused codeword is not repaired at all,
so it contributes nothing to the height. The step down from 5 to 0 is what
actually happened.

```text
   80 symbols  5/5 units good   80 repaired  ok
   81 symbols  4/5 units good   64 repaired  REFUSED
   82 symbols  3/5 units good   48 repaired  REFUSED
   83 symbols  2/5 units good   32 repaired  REFUSED
   84 symbols  1/5 units good   16 repaired  REFUSED
   85 symbols  0/5 units good    0 repaired  REFUSED
```

Each symbol past the boundary costs exactly one more codeword, because a
contiguous burst visits the codewords in rotation — so the failure is
**graded**, not a cliff. The last row is five refused codewords. The
randomiser is undone and counts no unit, because it cannot find an error.

That gradation is the point. A CRC reports one bit — right or wrong. An outer
code reports **how much of its budget it spent**, so a margin being consumed
is visible long before it is lost:

```text
clean frame        : 5/5 ok, 0 repaired
   80 symbols  5/5 units good   80 repaired  ok
```

Both lines "pass". Only one of them is healthy: the first spent none of its
budget, the second spent all 80 symbols of it and had nothing left. A CRC
cannot tell those apart, and the difference is the whole margin.

`check()` needs the description and the received bits and **no payload truth
at all**, so it works on a real capture — which is what makes a truth-free
frame error rate possible on a coded link:
[`FrameReader.fer()`](../guide/reading-frames.md#the-frame-error-rate).

## Where the inner code went

`check()` reports `checked = 2` of `stages = 3` for a fully coded
description, and reports the convolutional stage as **not checked** rather
than as passed. That is deliberate and the two are different answers.

A Viterbi decoder is streaming and emits its decisions `depth` bits late, so
the bits of one frame are not a function of that frame's symbols alone — and
the marker that says where a frame *starts* is only readable once the inner
code has been undone. Frame checking therefore begins after the inner decode
and after frame synchronisation.

[`FrameReader`](../guide/reading-frames.md#coded-frames) does both. Give it the
whole description, as above, and push what the decoder puts out. It finds each
marker, undoes the randomiser and the outer code, and says in `symbols` what
each good frame cost:

```text
reader: a good frame, 0 symbols repaired
reader: a good frame, 80 symbols repaired
```

The third frame of the demo, with 81 bad symbols, is counted and not given out.

## See also

- [A Frame as a Description](../design/frame-description.md) — the design, its
    falsification targets, and the two rules that fell out of prototyping
- [Reading frames from the stream](../design/async-receiver-frame.md#reading-frames-from-the-stream)
    — how the reader decides what is a frame
- [The Viterbi Decoder](../design/viterbi.md) — the inner code, its traceback
    depth, and the node synchronization it needs first
- [Reed-Solomon](../design/reed-solomon.md) — the outer code as a description,
    and the two offsets a textbook omits
