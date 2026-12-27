---
description: "the pool's scene: twelve satellite passes on one code over a pool of ten receivers at the 415.1-B-1 point, the truth they are scored against, and what the report prints"
---

# Pool constellation scene

Twelve satellites pass over one receiver pool, all on one code. Each rises and
sets while others are up, with the level and the leftover Doppler its pass
gives. The scene says, for every one of the pool's ten receivers, what it holds
against what is really on the air. It is a report on the pool as it ships:
nothing the pool does is asserted, and no rule for the pool is proposed here.

It is one validator, `native/validation/async_dsss_pool_scene.c`, over the
shared test headers `dp_air_test.h`, `dp_pass_test.h` and `dp_s415_test.h`.

## 1. The parts

A schedule says who rises when ([§2](#2-who-rises-when)), a render puts it on the air ([§4](#4-the-render)), and a
scorer
holds every receiver against the truth ([§6](#6-how-a-receiver-is-scored)). `--check` tests all three
([§8](#8-what-check-holds)); a whole scene is run by hand.

## 2. Who rises when

- **The first ten** rise a tenth of a pass apart, each 0 to 3 s late by its own
    draw.
- **The 11th** rises 0 to 1.5 s after the 1st sets, so it can find the departed
    emitter's receiver still held: the pool ships with a 0.3 s hold.
- **The 12th** rises 2.5 to 3 s after the 2nd sets, when that receiver is free.

Never more than ten are up. The scene lasts about 1,400 s at 2.2 GHz and 1,655 s
at 2.8.

## 3. Two assumptions about the sources

- **They share one frame clock**, so the code-only gaps, 275 symbols in each
    1,000, line up. An emitter that rises joins the frame where it then is, less
    its path delay. The scene header sets a frame's start once, and its channel
    carries only the leftover Doppler, so the delay is the one at the emitter's
    rise and does not follow its range. Every pass rises at the mask, so in the
    scene the gaps line up to a symbol. On the link, two emitters' gaps would
    differ by up to 5.3 ms (16 symbols) at 2.2 GHz and 5.9 ms (18) at 2.8 GHz, of a
    92 ms gap.
- **They do not share a code phase.** It is drawn for each emitter. All passes
    rise at the same range, so a common start would put every emitter on one code
    phase, which would come from the model and not from the link.

## 4. The render

Each emitter is a `dp_air_test.h` scene of its own, with no noise, and the noise
is one more. They are rendered on any number of threads and summed in one fixed
order, so the stream is the same bytes at every thread count. An emitter is
rendered only while it is up.

`--from` and `--to` cut a window out of the scene. The pool is cold there, and
the emitters already up are on the air from the first sample, at the scene's own
level, Doppler and code phase (to a chip).

## 5. The geometry

Every emitter of a scene flies the same pass, one of the table's in
[§1.8](async-dsss-receiver.md#18-the-dynamics-the-receiver-is-specified-for):
a circular orbit whose raw Doppler rate peaks at exactly 400 Hz/s, above a 10°
mask. The scene takes the pass with the widest range sweep its carrier has.

|                               | 2.2 GHz         | 2.8 GHz           |
| ----------------------------- | --------------- | ----------------- |
| altitude                      | 850 km          | 1,050 km          |
| highest elevation             | 71.0°           | 76.3°             |
| rise to set                   | 663 s           | 785 s             |
| slant range, closest to mask  | 893 to 2,468 km | 1,076 to 2,857 km |
| level at the mask, Es/N0      | 4 dB            | 4 dB              |
| level at the closest approach | 12.8 dB         | 12.5 dB           |

**Level.** Es/N0 is `4 dB + 20 log10(mask range / range)`. The floor, 4 dB
(38.77 dB-Hz), is the design point, met at rise and at set. There is no power
offset between emitters. `--esn0` sets another level at the mask for all of
them, and the report prints it: at `--esn0 14` the closest approach is at 22.8
and 22.5 dB. The stream is complex float, so no level clips.

**Not covered: one transmitter power for every altitude.** Each pass is at the
floor at its own mask. If one power had to serve all altitudes, a low satellite
would arrive stronger than this scene shows.

**The leftover Doppler.** The link is steered from an ephemeris that is `dt`
early or late, so what arrives is `f(t) - f(t - dt)`. `dt` is drawn for each
emitter over the range that keeps this within ±1,500 Hz, ±3.75 s here.

## 6. How a receiver is scored

The scorer reads the truth and each receiver's public status after every group
of 16 code periods, about 5 ms, which is the pool's own control step.

- **Holding.** A receiver holds an emitter when it tracks within one chip of the
    emitter's code phase, the pool's own duplicate distance. Between two emitters
    that near, the closer carrier decides, and the time is printed as shared.
- **What it sends out** is checked apart from that. Each 1,000 symbols are
    compared with the bits of every emitter that is up, at a latency up to 250
    symbols that is detected on a marker, in either sign. They are an emitter's when
    at most 10% differ. It
    says whose bits they are; it is not an error rate.
- **The truth's code phase** drifts by about 0.1 chip over a pass
    (`DP_AIR_CONVERTER_DRIFT`), small against the one chip.

## 7. What it prints

CSV blocks, each with its header row:

- **geometry**: the pass and the window.
- **emitters**: rise, set and `dt`; where in the shared frame it rose, and
    whether that was in the gap; the time from its rise to a receiver found on it,
    to tracking, and to `locked`; the share of its time held, and held with
    `locked`; its longest time up without `locked`, and when that began; how long
    it was up with no receiver on it and none free; and its windows of bits right
    and inverted.
- **tenures**: one row a receiver, from seed to release: which emitter it held,
    how it ended, the time it was on nothing real, the time it stayed after its
    emitter set, and whose bits it sent.
- **reuse**: for each set, when the receiver was freed, and when the next emitter
    rose, was found and was `locked`.
- **crossings**: below.

**Crossings.** The leftover Doppler moves each code phase by up to about 520
chips over a pass at 2.2 GHz and 635 at 2.8, so two emitters that are both up
come within one chip some 14 to 16 times a scene. On one code they then overlap
completely, and losing one for that time is physics, not a fault. What the block
prints is the recovery: how long they were within a chip, which receiver was
dropped and how, whether it had `locked` up just before and whether the one kept
did, how long after they part each is held with `locked` again,
whether a receiver ended on the other emitter, by code phase and by its bits,
and whether its `locked` ever fell on the way. A crossing with no release prints
the same row.

## 8. What `--check` holds

The instrument, never the pool's results:

- the schedule, over five draws a carrier: ten up at most, the leftover Doppler in
    the span, the 11th soon after a set, and the 12th past the 0.3 s hold;
- the stream: the same bytes on 1, 3 and 8 threads, equal to one
    `dp_air_test.h` scene of the same emitters, and every emitter at one place in
    its frame;
- the scorer, on made-up records with one right answer each: a receiver on
    nothing real, one on the wrong emitter, a receiver kept past its emitter's set,
    one released and seeded again in a single step, and crossings with a drop, with
    an exchange and with neither;
- a window cut out of a scene opens on the scene's code phases;
- one emitter alone on the real pool: it is held, and its own bits come back
    upright.

## 9. A figure the ghost report uses

`validate_async_dsss_pool_ghosts --alone` measures how closely a receiver's
reported carrier follows a lone emitter's at Es/N0 4 dB: the 99th percentile of
each tenure's largest error, from one second in. Over 340 tenures a carrier it
is 2.76 Hz at 2.2 GHz and 2.50 Hz at 2.8. It is stable from 299 tenures, the
fewest whose largest value bounds a 99th percentile with 95% confidence
(`0.99^N <= 0.05`). This scene's scorer does not use it.
