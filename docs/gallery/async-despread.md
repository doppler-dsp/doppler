---
description: "Dll(segments) despreading a Doppler-dilated code on an asynchronous data clock, unaided and with the carrier's rate aid."
---

# Streaming Async Despreader

<p class="github-only">
GitHub shows this page without the code it includes.
<a href="https://doppler-dsp.github.io/doppler/gallery/async-despread/">Read it on the documentation site</a>.
</p>

![Code lock statistic and loop filter output, unaided and aided, at this link's Doppler and at an inflated one, and the despread output](../assets/async_despread_demo.png)

A [`track.Dll`][doppler.track.Dll] with `segments > 1` is the despreader of
a DSSS link whose data clock is asynchronous to its code. It takes a
carrier-wiped stream, removes the spreading code, and emits `segments` despread
samples per code period. Those samples carry the symbol clock to the next stage,
a symbol-timing loop.

Two things make the asynchronous case different:

- **A data transition lands in most code periods.** Summed coherently across a
    transition, a period's correlation cancels. So the loop splits each period
    into partials and steers on the one-period window its look-back finds free
    of a transition.
- **The code clock is dilated by the same motion that shifts the carrier.** A
    carrier offset `f` on a carrier `fc` is a code-rate ratio `f/fc`. The
    carrier estimate that wipes the carrier, divided by `fc`, is also the
    code-rate aid, [`Dll.set_rate_aid`](../guide/tracking-loops.md). Aided, the loop
    carries only what the estimate missed, so it can stay narrow.

The link is the CCSDS 415.1-B-1 forward link at the low end of its band,
2.2 GHz: a 1,023-chip Gold code at 3.21 Mcps, asynchronous BPSK at 3,000 symbols
a second, captured at 11 MSa/s. That is 3.42 samples a chip, and `Dll` takes it
as it is: neither a chip nor a code period need be a whole number of samples.
Its numbers are read from
[`ccsds415_point()`][doppler.ccsds.ccsds415_point]. The page runs at 10 dB
Es/N0, 6 dB above the link's 4 dB floor, so that the symbols can be read by eye.
It shows how the loop behaves and does not certify it.

The page runs the link twice, unaided and aided, at two Dopplers:

- **0.7 ppm, this link's Doppler**: the 1,500 Hz edge of the link's Doppler
    uncertainty on the 2.2 GHz carrier, which dilates the code by 2.2 chips/s.
- **5 ppm, inflated** to about seven times this link's, 16 chips/s, to show what
    the aid is for.

## What the runs show

- **At this link's Doppler, both loops hold lock.** Unaided, the loop filter
    output settles at the dilation, read up to one NCO step high (below): the
    loop carries it. Aided, it settles at zero, read the same way, because the
    aid carries it.
- **At the inflated Doppler, only the aided loop holds.** Unaided, the narrow
    loop must pull in the whole dilation, and the transient takes it off the code
    within tens of milliseconds. Its lock statistic falls to the noise and stays
    there. Aided, the loop holds as it does at 0.7 ppm.
- **The filter output reads high by up to one NCO step.** The code NCO commands
    its rate in whole phase-increment steps of `SF·spc/2³²` chips per chip, 0.82
    ppm here, and truncates. A settled filter output therefore sits between the
    rate the loop carries and one step above it. One step is more than this
    link's whole Doppler, so the code loop's rate is not how to measure the
    Doppler. The carrier estimate is.
- **The output is the data.** A locked loop emits the data symbols along one
    axis, four samples per code period and 4.19 per symbol, so each symbol's
    sign spans four or five samples. Its power along that axis stands above its
    power across it by up to the link budget's `1 + 2·SNR` per output sample.
    It reads below the budget because a sample straddling a data flip loses
    amplitude. The loop that lost the code puts out noise, with the two about
    equal.

The script prints this run's numbers: the settled filter outputs, when the
unaided loop lost the inflated Doppler, and the output's power along its axis
against across it. That ratio is the eigenvalues of the output's I/Q second
moments, so it does not depend on the carrier phase. Four bounds come from the
object and the link, not the draw:

- the output rate;
- the settled filter output, between the carried rate and one NCO step above it,
    with a quarter step either side for the noise left in its mean;
- at 0.7 ppm, the unaided filter output less the aided one, which is the dilation
    within a quarter step. This is the one that shows the aid at work there: a
    step is more than the dilation, so an unaided loop also passes the bound
    above;
- the output's power along one axis, with half the budget as the line.

Which loops held lock is this run's
outcome, and the script asserts it for this run.

## How it works

The emitter is [`wfm.Synth`][doppler.wfm.Synth] in continuous DSSS mode,
on nominal frequency, with its own PRBS payload, at two samples a chip.
[`resample.RateConverter`][doppler.resample.RateConverter] takes it to the
capture's rate.
[`impairment.DopplerChannel`][doppler.impairment.DopplerChannel] applies the motion
from one parameter: it dilates every clock in the stream and shifts the carrier
to match. The noise is [`source.AWGN`][doppler.source.AWGN] at the Es/N0.

```python
--8<-- "src/doppler/examples/async_despread_demo.py:signal"
```

The despreader is configured for the link. `bn` is narrow, for a quiet code
phase. The lock detector is sized the way `AsyncDsssReceiver` sizes its own:
given the symbol period, its looks are coherent over the transition-free part of
a symbol, `det_n_noncoh` gives the looks a decision needs for 0.99 detection at
the C/N0, and `det_verify_count` gives the drop count. At its defaults, one
look per despread sample, the flag drops on a loop that holds the code:
measured on the receiver, a few times a second at Es/N0 10.7 dB and 96% of the
time at 5.7 dB
([§12.3](../design/async-dsss-receiver-measurements.md#123-what-was-measured-2026-09-02-step-6-the-release)).

One carrier estimate wipes the carrier and, divided by the carrier frequency, is
the rate aid. The loop starts at the code phase acquisition reports, to one
sample. The converter and the channel delay the stream by 28.5 samples, which is
8.32 chips. The code phase runs opposite to the delay, so the loop starts 28
samples back, at `SF − 8.18`, and pulls in the last seventh of a chip. Unaided,
the loop filter also has the dilation to take up, which is its climb over the
first couple of hundred milliseconds in the upper filter-output panel.

```python
--8<-- "src/doppler/examples/async_despread_demo.py:track"
```

The checks run on one row per push of 4,096 samples, about 1.2 code periods, and
on the despread output:

```python
--8<-- "src/doppler/examples/async_despread_demo.py:validate"
```

## Reading it when it does not behave

Read `locked` first: the code loop's lock flag. Then read `lock_stat`, the
statistic the flag thresholds, and then `code_rate − 1`, the loop filter output.
A filter output that walks away while `lock_stat` falls is a loop asked to carry
more rate than its bandwidth allows: aid it, or widen `bn`. A `lock_stat` that
grazes the threshold on a loop whose filter output is steady is a detector sized
for a higher C/N0 than the link has.

## What you're seeing

1. **Code lock statistic** (left). Unaided in orange, aided in blue, against the
    lock threshold. At 0.7 ppm the two traces nearly coincide. At 5 ppm
    the unaided statistic falls to the noise early in the run, and the aided one
    stays where it was at 0.7 ppm.
1. **Loop filter output** (right), `code_rate − 1` in ppm, per push and as
    a 30 ms mean. The dashed line is the dilation. Each shaded band is where a
    loop reads when it carries its rate: from that rate to one NCO step above it,
    orange from the dilation and blue from zero. At 5 ppm the unaided output climbs
    toward the dilation, loses the code before it gets there, and wanders.
1. **The despread output** (bottom): about fourteen symbols of the aided loop's
    output at 0.7 ppm, from the settled half. I carries the data, in runs of
    four or five samples per symbol and longer where neighbors share a sign,
    and Q is noise about zero. The data lands on I only because this demo
    wipes the carrier with the channel's exact offset and the channel adds no
    carrier phase. With an estimated carrier, the data sits at whatever
    residual phase the estimate leaves, which the receiver's Costas loop
    ahead of the Dll is there to remove. This stream is what a symbol-timing
    loop takes next.

## Reproduce

```sh
pip install "doppler-dsp[examples]"   # matplotlib + scipy, once
python -m doppler.examples.async_despread_demo out.png
```

The C twin is
[`async_despread_demo.c`](https://github.com/doppler-dsp/doppler/blob/v0.94.0/native/examples/async_despread_demo.c).
It runs the same link at the same two Dopplers, with the same emitter, noise
seed and loop, and checks the same physics, so it prints the same numbers as
this page's run. It also shows what the binding hides: the emitter's and the
loop's full settings, and the buffers the caller owns.

The design is in [the async DSSS receiver design](../design/async-dsss-receiver.md),
section 3. The [lock-detection guide](../guide/lock-detection.md) covers how the
`Dll`'s lock detector fits alongside every other loop's.

Source: [`async_despread_demo.py`](https://github.com/doppler-dsp/doppler/blob/v0.94.0/src/doppler/examples/async_despread_demo.py).
