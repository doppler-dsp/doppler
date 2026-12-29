---
description: "the end-to-end DSSS burst walkthrough: a train sent from one frame description on all three wfmgen faces, then Correlator -> refine -> BurstDemod behind one push(), the same answer at every block size"
---

# DsssBurstReceiver — the Composed Burst Chain

<p class="github-only">
GitHub shows this page without the code it includes.
<a href="https://doppler-dsp.github.io/doppler/gallery/dsss-burst-receiver/">Read it on the documentation site</a>.
</p>

![Four bursts decoded at their exact samples, the same answer at every block size, and every per-burst read-back checked against the scene](../assets/dsss_burst_receiver_demo.png)

The composed form of `Correlator -> refine -> BurstDemod` (the
`Correlator` being the burst search, `framing="burst"`), the burst DSSS
receive chain, in one C object:
[`DsssBurstReceiver`][doppler.dsss.DsssBurstReceiver]. Its continuous counterpart is
[`DsssReceiver`](dsss-receiver.md). Each stage on its own is its API page:
[`Correlator`][doppler.correlation.Correlator],
[`BurstDemod`][doppler.dsss.BurstDemod].

This page is the end-to-end walkthrough: a frame **description**, the burst
train `wfmgen` transmits from it on all three of its faces, the receiver,
and the frames checked against the same description. It ends with a BER
curve. What composing the stages buys is not fewer lines.

## What the hand-off actually costs

Between acquisition and demodulation sits arithmetic that every caller was
redoing, and getting subtly wrong:

- acquisition reports an **end** anchor and a code phase **modulo one code
    period**. Neither is a burst start, and recovering one from the other is
    the `refine` stage — a search over whole code periods either side.
- one preamble raises **several** detections. Coalescing them is a rule
    about a span, not a loop the caller writes.
- the bin→frequency fold was restated at four call sites in three mutually
    inconsistent ways before it became
    [`dp_fftfreq()`](../c-api/index.md).

## One description, three faces, one capture

The frame is a **description**: its fields in wire order, and the CRC stage
with the span it covers. It is written twice in the script, once as the
JSON that `wfmgen --frame` reads and a scene's `"frame"` key holds, and
once as a [`FrameDesc`][doppler.wfm.FrameDesc], by the same names:

<!-- docs-snippet: skip=an excerpt whose names (SYNC_SPEC, PAYLOAD_SPEC) live in the example's namespace; the script itself is executed on every push by `make test-examples-python` -->

```python
--8<-- "src/doppler/examples/dsss_burst_receiver_demo.py:description"
```

The burst train is one `type="dsss"` segment played four times, rendered on
every face `wfmgen` has: Python objects with `frame=` taking the
`FrameDesc`, a JSON scene with the description under `"frame"`, and the
command line with `--frame spread.json`. The three captures are asserted
**byte-identical**, so whichever door a capture came in by, it is the same
samples. The `FrameDesc` handed to the transmitter is the object the frames
are checked against at the end.

<!-- docs-snippet: skip=an excerpt whose names (desc, FRAME, GAP) live in the example's namespace; the script itself is executed on every push by `make test-examples-python` -->

```python
--8<-- "src/doppler/examples/dsss_burst_receiver_demo.py:faces"
```

The command it runs, as printed by the script:

```text
wfmgen --type dsss --fs 2000000 --snr 12 --snr-mode esno --seed 1 --sps 2
       --acq-code 'pn:255:8:1*5' --data-code pn:31:5:3 --frame spread.json
       --repeats 4 --off 6020 -o train.cf32
```

Every run of bits is a [Field](../guide/wfmgen/fields.md): the codes are
`pn:255:8:1` and `pn:31:5:3`, one period of each m-sequence, and the
payload is `pn:96:7:5`. The `*5` on the preamble is its repetition; a scene
has no separate `acq_reps`. The reference for every `type="dsss"` key is
[DSSS bursts](../guide/wfmgen/waveforms.md#dsss-bursts).

## Four properties, each asserted

The example is a gate, not an illustration: it exits non-zero if any of
these stops being true.

### 1. Block size does not change the answer

The same capture is pushed whole, then in 64 KiB, 8 KiB, 1000 and
333-sample blocks — the smallest **31x shorter than a single burst**. All
five decode
the same four bursts at the same samples, with `dropped == 0`.

```python
--8<-- "src/doppler/examples/dsss_burst_receiver_demo.py:decode"
```

That is not free. It is what the history ring and the internally sliced
push are for, and it was broken in three separate places at once
([#1008](https://github.com/doppler-dsp/doppler/issues/1008)): an early
return that never looked at `x`, a `break` that left the tail unwritten,
and a discard that did not count. A block carrying several bursts lost all
but the first.

### 2. A burst split across two calls is held, not lost

Feed half a burst and `push()` returns nothing — deliberately. A burst is
returned when it is **complete**, not when it is guessed at. Feed the rest
and it comes out whole, bit-exact, wherever the split fell.

<!-- docs-snippet: skip=an excerpt whose names (capture, truth, payload) live in the example's namespace; the script itself is executed on every push by `make test-examples-python` -->

```python
--8<-- "src/doppler/examples/dsss_burst_receiver_demo.py:split"
```

`pending` is how you can tell the difference between "nothing here" and "I
am holding one". **Read it before you stop feeding a stream**: closing a
file or a socket while it is non-zero discards a burst that would have
decoded, and no other read-back distinguishes that case from an empty
capture — `dropped` counts look-back abandoned with a burst, `n_bursts`
counts what was demodulated, and a truncated burst is neither.

### 3. Leave `min_gap` between bursts

The dead air a caller has to leave between bursts, edge to edge, is
`min_gap`, which the object derives (`refine_span + reps·code_period − burst_len`, floored at zero). `refine_span` is the reach over which two
detections count as one preamble. It bounds start-to-start separation, so
it is not a gap. With `carrier_hz` set, `min_gap` is a few samples more,
because a burst's length then moves with its Doppler. Both are properties to
read rather than constants to assume. The demo places its bursts **at** `min_gap`, with no margin,
because that guarantee is what it asserts: every burst decodes, at its
exact sample, at every block size:

<!-- docs-snippet: skip=an excerpt whose names (BURST_LEN, receiver) live in the example's namespace; the script itself is executed on every push by `make test-examples-python` -->

```python
--8<-- "src/doppler/examples/dsss_burst_receiver_demo.py:spacing"
```

Where the loss starts depends on where each burst falls against the search's
dwells, so the boundary is not a single sample; `min_gap` is the separation
the object guarantees. Measured at this geometry over 40 random lead
offsets (doppler#1514), every burst spaced at `min_gap` decoded at its exact
sample. One run also returned a fifth frame, from the noise after the last
burst: a false alarm at the configured `pfa`, with its sync word and payload
wrong and `frame_valid = 0`. The receiver stops at decisions, so a caller
separates bursts from false alarms by that flag. The demo does.

Below `min_gap` there is no promise, but the bound is conservative here.
Since the capture emits in stream order
([#1527](https://github.com/doppler-dsp/doppler/issues/1527)), bursts at an
eighth of it still decode 4 of 4, at every block size. Whether `min_gap`
should come down is
[#1530](https://github.com/doppler-dsp/doppler/issues/1530). Both spans were internal until
[#1011](https://github.com/doppler-dsp/doppler/issues/1011) — the only way
to learn the minimum spacing was to read the C, and the header's own
formula for it was 2.4x low.

### 4. Every read-back, checked against the scene

One `push()` can complete several bursts, and the scalar properties
(`rx.cn0_dbhz_est` and friends) describe only the **last** one. `events()`
hands back the same fields *per burst*, and between them they are the
object's entire diagnostic surface:

| field                | what it is                                  | what it is checked against here                          |
| -------------------- | ------------------------------------------- | -------------------------------------------------------- |
| `preamble_start`     | exact stream position of the preamble       | the burst's true start, sample for sample                |
| `doppler_hz_est`     | signed coarse Doppler, from the search grid | must sit inside the bin that contains the truth          |
| `doppler_res_hz`     | that grid's bin width                       | `fs / (sf * spc)` — `acq` transforms `sf*spc` verbatim   |
| `cn0_dbhz_est`       | C/N0 **lower bound** implied by the hit     | `Es/N0 + 10·log10(Rs)` of the scene that was generated   |
| `est_freq_hz`        | residual frequency after refine + demod     | a hundredth of one search bin — and it beats that by far |
| `est_rate_hz`        | chirp-rate estimate                         | zero, because `max_rate=0` switches that axis **off**    |
| `demod_cn0_dbhz`     | C/N0 **measured** on the decoded symbols    | the scene's own C/N0, from the other side of the bound   |
| `demod_timing_chips` | burst-start error the demod removed         | a fraction of a chip — acquisition resolves to a sample  |
| `frame_valid`        | every check in the frame came out good      | 1, on every burst                                        |

A row also has what that check counted: `checked`, `units`, `ok`, `corrected`
and `symbols`, as `FrameDesc.check()` names them.
[The margin](#the-margin-shows-before-it-is-gone) uses them.

<!-- docs-snippet: skip=an excerpt whose names (results, capture, truth) live in the example's namespace; the script itself is executed on every push by `make test-examples-python` -->

```python
--8<-- "src/doppler/examples/dsss_burst_receiver_demo.py:probes"
```

The bottom two panels of the figure are those rows plotted. The left one is
the reason the chain does not stop at acquisition: the search grid can only
promise half a bin — **1961 Hz** at this geometry — and refine plus demod
resolve the residual to a few hertz, three orders of magnitude
inside it. The right one puts the quality read-backs beside the scene that
produced them: the C/N0 estimate lands within about a decibel of the
scene's **57.1 dB-Hz** on every burst, from a bound that is allowed to be
pessimistic and must not run hot.

Three of these are easy to misread, so the example asserts them rather than
mentioning them:

- **`est_rate_hz == 0` is a configuration fact, not a measurement.** This
    receiver was built with `max_rate=0.0`, so the chirp axis is not
    searched. A caller who wants a rate has to ask for one.
- **`cn0_dbhz_est` and `demod_cn0_dbhz` are the same quantity from
    opposite sides.** Acquisition's is a lower bound from the hit and is
    allowed to be pessimistic; the demodulator's is measured on the decoded
    symbols and is asked to land on the scene. The example asserts the bound
    from below and the measurement from both sides, which is why they are
    plotted on one axis.
- **`demod_timing_chips` is not an error report.** Acquisition resolves a
    burst start to one SAMPLE, so a residual fraction of a chip is
    structural. The demodulator removes the whole samples, measures the
    rest, and takes the loss back out of `demod_cn0_dbhz` — the field says
    how much was corrected. A magnitude AT half a chip means the search
    saturated and the C/N0 is a floor (doppler#1304).

## The receiver stops at hard and soft decisions

The receiver holds the frame's description. It takes the sync word and the
length from it, and `frame_valid` is the description's own `check()`: its
stages are undone on a copy, and every check has to come out good. That verdict
decides whether a window owns its span
([#1181](https://github.com/doppler-dsp/doppler/issues/1181)). The fields, the
stages and what each covers live in the description, one layer up, and the
receiver carries no framing policy of its own
([#1022](https://github.com/doppler-dsp/doppler/issues/1022)).

So the chain is three objects, each knowing one thing:

| layer    | object                                 | knows                                                    |
| -------- | -------------------------------------- | -------------------------------------------------------- |
| physical | `DsssBurstReceiver`                    | the codes, the sync word, and how many symbols follow it |
| frame    | `wfm.FrameDesc` / `Frame`              | the fields, the stages, and what each covers             |
| codes    | `coding.Viterbi`, `coding.ReedSolomon` | the arithmetic a stage calls                             |

`push()` returns **`frame_syms` bits per burst** — the frame as received,
sync word first — and `llrs()` returns the same decisions as soft values.
They are never repaired. Undoing the frame is a separate call, on the
same description the transmitter was given:

<!-- docs-snippet: skip=an excerpt whose names (ref_bits, desc) live in the example's namespace; the script itself is executed on every push by `make test-examples-python` -->

```python
--8<-- "src/doppler/examples/dsss_burst_receiver_demo.py:deframe"
```

- **A frame that nothing checks** still decodes, but it is never
    `frame_valid`, and its event has `units == 0`: *carries no check* is not
    *the check failed*. A randomizer alone checks nothing. The cost is that an
    unprotected burst never suppresses a detection inside its own span
    ([D3](../design/rx-frame-description.md#10-decided)).
- **A randomiser** round-trips when both descriptions carry it; a receiver
    that does not derandomise gets bits the CRC rejects rather than a
    silently wrong payload.
- **An outer code REPAIRS** inside `deframe()`: read the payload from what
    that returns, `read_field_bits(deframe(frame), "payload")`. Measured on this chain: eight injected bit errors reach the
    payload when the description has no `rs` stage, and are gone when it
    has one.

### The margin shows before it is gone

A CRC says right or wrong. An outer code also says how much it had to repair,
and the event carries it. Here is one frame with a Reed-Solomon code, which
repairs up to 16 wrong octets, at three noise levels:

<!-- docs-snippet: skip=an excerpt whose names (coded, receiver settings) live in the example's namespace; the script itself is executed on every push by `make test-examples-python` -->

```python
--8<-- "src/doppler/examples/dsss_burst_receiver_demo.py:margin"
```

```text
Es/N0   12 dB   valid 1   1/1 codewords good    0 repaired
Es/N0    6 dB   valid 1   1/1 codewords good    4 repaired
Es/N0    3 dB   valid 0   0/1 codewords good    0 repaired
```

The first two frames are both valid. Only `symbols` tells them apart: the
second is spending its margin. The third had more wrong octets than the code
can repair, so it repaired none, and `ok` says so.

What the receiver gained by giving all that up is that it can be pointed at
*any* frame: it needs a template to correlate and a length to slice, and
nothing else.

## Soft bits, for whatever decodes them

`push()` returns hard bits; `llrs()` returns the same decision seen a
second way, one value per frame symbol:

<!-- docs-snippet: skip=a two-line excerpt whose names (rx, x) belong to a caller's own stream; the identity it shows is executed by `test_the_soft_bits_are_the_hard_ones_seen_a_second_way` -->

```python
bits = rx.push(x)                    # hard, per burst, frame rows
llr = rx.llrs(rx.llrs_max_out(1))    # soft, same order, same rows
```

The convention is `mpsk_soft_demap`'s — positive means bit 0, so
`(llr < 0)` reproduces exactly the bits `push()` returned, which the tests
assert rather than assume. A hard decision costs roughly **2 dB** of the
coding gain a soft-input decoder exists to deliver, and until recently that
number was computed and freed one line before the slicer.

They are **scaled**, not raw: `2·a·r/n0`, with `n0` estimated from the
symbols themselves (after derotation the real axis carries the signal and
the imaginary axis carries noise alone). A Viterbi would not care — it is
invariant to a positive scale — but LLRs from different bursts are not
comparable without one, and the scaled version is a measurement in its own
right: every 6 dB of Es/N0 multiplies it by about four (measured 17.9 →
67.2 → 259.2 at 6, 12 and 18 dB).

The **inner code** is the one stage nothing here undoes yet: it covers the
sync word, so a hard-decision correlator cannot find a coded frame at all
and frame sync would have to run after the Viterbi. The soft bits it needs
now exist; the ordering does not.

## The same thing in C

The [C example](https://github.com/doppler-dsp/doppler/blob/v0.95.0/native/examples/dsss_burst_receiver_demo.c)
demonstrates the same sections and prints the same numbers,
because both build their capture from **one wfmgen scene** through the same
engine — `dp_wfm_compose_create()` in C, `Composer`/`Segment` in Python.
Neither tiles a preamble, spreads a frame, appends a CRC or draws noise.
(The per-burst estimates of the read-back section are the one place the two
faces differ in the last decimal: the payload bits are drawn differently, so
the noise the estimator sees is not the same realisation. Every check the two
apply is the same one, derived the same way from the scene.)

What the C face shows that the Python one cannot is the part the binding
does for you: the lifecycle you manage yourself, and that the output buffer
is **the caller's** — sized from `push_max_out()` on the block being
pushed, not from `payload_len`, because one call may complete several
bursts.

## Why the preamble is 255 chips, not 511

`acq` transforms `sf * spc` **verbatim**: the code-axis correlation is
circular, so zero-padding the replica or the epoch would change the
correlation rather than interpolate it. An m-sequence is `2^n - 1` chips —
31, 127, 511, 2047 — every one prime or near-prime, which is the worst case
for an FFT. At 127 chips and `spc=4` that is 508 = 2²·**127**, and
pocketfft falls back to Bluestein: **9.70 µs against 0.75 µs** for a smooth
length, and 21 MSa/s against 52 end to end.

255 chips at `spc=2` is 510 = 2·3·5·17 — smooth, **and** twice the
autocorrelation ratio of the 127-chip code. Better on both axes rather than
a trade.

Rounding to 512 is the trap: no binary code of that length has good
periodic autocorrelation (an extended m-sequence gives 8.0; the best of a
4000-code random search reached 10.7), and this object's own
[certification](https://github.com/doppler-dsp/doppler/blob/v0.95.0/src/doppler/dsss/tests/validation/dsss_burst_receiver/results.md)
brackets what that costs — ratio 31 found every burst offset, 1.07 lost
50% of them.

## BER vs Eb/N0, through one `Plan`

![DSSS burst BER against Eb/N0: measured points with 99% intervals on coherent BPSK and the sync-phase-limited curve](../assets/dsss_burst_ber_demo.png)

The last step is the receiver's performance: a Monte Carlo of bit error
rate against Eb/N0, scored against theory. The burst carries **a sync word
and PN data, nothing else** — a `FrameDesc` of `[sync | data]` with no CRC —
and the transmit bits and
the scoring truth come from one Field string through `wfm.field_bits`. The
script is its own gate,
[`dsss_burst_ber_demo.py`](https://github.com/doppler-dsp/doppler/blob/v0.95.0/src/doppler/examples/dsss_burst_ber_demo.py),
so the sweep's runtime (about 2 s by default) stays out of the sections
above.

**The stimulus is one `Plan`.** The scene is one dsss source, so
`Composer(type="dsss", …)` takes it directly. With `snr_mode="ebno"`, `snr`
is the Eb/N0 of one data bit, and `plan.at(ebn0, seed)` takes the same
number: there is no conversion to an over-fs SNR anywhere. The Plan renders
the burst's signal once and draws fresh noise per trial. Its contract is
asserted before anything is measured: at the scene's own Eb/N0 and the
anchor seed, a draw is a full compose of the same scene, byte for byte.

<!-- docs-snippet: skip=an excerpt of the example's module scope (ACQ, SYNC, receiver() are defined above it); the script itself is executed on every push by `make test-examples-python` -->

```python
--8<-- "src/doppler/examples/dsss_burst_ber_demo.py:plan"
```

**One receiver serves every trial.** Constructing one solves its detection
design each time, which is most of a trial's cost. `reset()` keeps the design
and clears the stream, and a reset receiver decodes a draw exactly as a fresh
one does — asserted on the output and on every event:

<!-- docs-snippet: skip=an excerpt of the example's module scope (plan, receiver() are defined above it); the script itself is executed on every push by `make test-examples-python` -->

```python
--8<-- "src/doppler/examples/dsss_burst_ber_demo.py:reuse"
```

**Each point stops on errors**, as in
[Measuring an Error Rate, Defensibly](ber-awgn.md): 100 bit errors and at
least 20 bursts, because errors inside one burst share that burst's phase
estimate and are not independent. A point that has not reached its target
inside ten times the trials theory needs is not quoted. The window scored
is the one the receiver decoded at the burst's true start. A trial without
one is counted as a miss, not as errors, so the BER is conditional on
acquisition.

<!-- docs-snippet: skip=an excerpt that runs inside the example's namespace (plan, receiver, PAYLOAD); the script itself is executed on every push by `make test-examples-python` -->

```python
--8<-- "src/doppler/examples/dsss_burst_ber_demo.py:measure"
```

**The margin is derived, not fitted.** `BurstDemod` has no tracking loop.
Its carrier phase comes from the complex peak of the 13-symbol sync
correlation. That estimate's error has variance `1 / (2·13·Eb/N0)`, and it
scales the decision by `cos φ`. Averaging BPSK's `Q` over that error gives
the BER this receiver must reach: about 0.2 dB worse than ideal at 0 dB,
and shrinking as `1/(Eb/N0)`.

<!-- docs-snippet: skip=an excerpt of the example's module scope; the script itself is executed on every push by `make test-examples-python` -->

```python
--8<-- "src/doppler/examples/dsss_burst_ber_demo.py:margin"
```

Every point's 99% interval has to overlap the band between the two curves.
Its `hi` must reach ideal BPSK, because a receiver cannot beat coherent
detection, so a point below it means the Eb/N0 axis is wrong. Its `lo`
must reach the sync-limited curve, or the receiver has a loss its phase
estimate does not explain. The run also asserts that every trial drew
distinct noise, and that misses stay within the `pd = 0.999` the
acquisition was designed for.

<!-- docs-snippet: skip=an excerpt of main(), whose names (points, meter) are its locals; the script itself is executed on every push by `make test-examples-python` -->

```python
--8<-- "src/doppler/examples/dsss_burst_ber_demo.py:assert"
```

Measured once with `--full` (0–8 dB, at least 1000 errors and 20 bursts
per point: 6892 bursts, 52 s), no burst was missed. The loss against
ideal BPSK, read off each measured rate, was:

| Eb/N0 (dB) | 0    | 1    | 2    | 3    | 4    | 5    | 6    | 7    | 8    |
| ---------- | ---- | ---- | ---- | ---- | ---- | ---- | ---- | ---- | ---- |
| loss (dB)  | 0.18 | 0.31 | 0.01 | 0.15 | 0.08 | 0.03 | 0.03 | 0.05 | 0.02 |

Only the 1 dB interval excludes ideal BPSK. Every interval reaches the
sync-limited curve. The default run is five of these points at 100 errors
(218 bursts, about 2 s).

**Limits.** The payload is the same in every trial, because a Plan caches
the signal and only the noise varies. It is a BER and not an FER, because
there is no frame to check.

## Related pages

- [Spread frames on `--type dsss`](../guide/wfmgen/waveforms.md#on-type-dsss) — the reference for a description on a dsss source
- [DsssReceiver](dsss-receiver.md) — the continuous counterpart
- [DSSS Acquisition: Pd/Pfa](dsss-acq-characterization.md) — the search stage characterised
