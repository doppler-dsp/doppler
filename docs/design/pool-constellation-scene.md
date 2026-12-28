---
description: "the pool's scene: real satellite orbits on one code over a pool of ten receivers at the 415.1-B-1 point, how often two of them meet in code phase, and the truth the pool is scored against"
---

# Pool constellation scene

This page is an example of how CCSDS 415.1 holds up with several satellites in
view on one code. It is built only from the published standard and public orbit
data, so anyone can repeat it.

The orbits are those of Starlink satellites, from public data. Only the orbits are
theirs: the signals are simulated, at the CCSDS 415.1-B-1 point on 2.2 and 2.8 GHz
carriers, and nothing here describes what those satellites send.

It models no particular mission. The results are what this example shows, not
requirements. Where it finds an odd case, the case is described and not fixed here.

There are two programs. One counts, from the orbits alone, how often two
satellites meet in code phase ([§3](#3-how-often-two-meet)). The other puts a
window of the same satellites on the air, runs the pool on it, and scores every
receiver against the truth ([§4](#4-ten-minutes-over-the-pool)).

## 1. The satellites

- **Orbits:** 375 satellites, drawn at random from the 9,072 that operate between
    460 and 500 km in the [public element sets][gp] of 2026-12-27. Each is a
    circular orbit fitted to a day of its set, over a turning Earth. Against the
    full orbit model it is 4.3 km off in range in the middle and 14.1 km at most,
    at 35° latitude.
- **Every satellite transmits on every pass**, from 10° up and down to 10° again,
    with one power for all. Es/N0 is 4 dB for the highest orbit at 10°, the
    receiver's design point, and rises as the range closes.
- **The station** is at 35° latitude. `--lat` moves it.
- **Which 375:** seed 11 of `scripts/starlink_orbits.py`, near the middle of 20
    random draws in the number in view and in crossings a pass.

The two tables behind this are in `native/validation/data/`: the 375 orbits, and
the timing errors of [§2](#2-what-the-steering-leaves). `scripts/starlink_orbits.py` makes both. The element sets
themselves are not in the repository. The script downloads the day's once and keeps
them, as [CelesTrak asks][policy].

## 2. What the steering leaves

The link is steered from a predicted orbit, and what matters is how far along the
track the prediction is wrong. A prediction that is `dt` seconds early or late
leaves `f(t) - f(t - dt)`.

- **Where `dt` comes from:** the [public sets][gp] against
    [CelesTrak's supplemental sets][sup], which are "Derived from latest Starlink
    ephemeris data from SpaceX's public data repository". For sets 0.43 days old
    the difference is 0.19 s in the middle, 0.74 s for one in ten and 2.85 s for
    one in a hundred. At 0.93 days it is 0.52, 1.46 and 4.72 s.
- **The signs are kept.** Part of the error is common to all satellites (the middle
    is +0.13 s and +0.43 s), and between two of them a common part cancels.
- **What it is not:** it is one day's snapshot, against sets fitted to the
    operator's predictions and not to where the satellites were.
- **Two published measurements** are of the same size. [Halferty et al.][halferty]
    timed 61 satellites in 353 observations and found 0.3 ± 0.28 s, mostly along
    the track. [Jankovic] compared 501 satellites and found a median
    position error of about 1 km at 6 hours and 38 km at 7 days.

**Outside the specification.** A few errors are so large that a pass leaves the
±1,500 Hz the link is specified for. Those satellites stay on the air and are
counted apart.

**The code phases are random.** Each satellite's code starts at a phase of its own
draw. That matters because two satellites are told apart by code phase: had they
all started together, they would meet far more often, and the model would have
decided it and not the link. From there the leftover Doppler moves the code, since
[one timebase drives both](async-dsss-receiver.md#16-code-and-carrier-are-coherent-the-data-is-not):
1,000 Hz is 1.46 chips a second.

## 3. How often two meet

Two satellites **cross** from when their code phases come within one chip until
they are two chips apart. Its length is the time within a chip, and a crossing is
**slow** over 5 s. A pair that drifts just past a chip and turns back crosses once.
During one, a receiver cannot tell the two apart by code, so losing one of them for
that time is physics and not a fault.

`validate_async_dsss_pool_constellation` counts it over 100 days, with ten draws of
errors and phases: 1.67 million passes a row. On average 7.05 satellites are in view.
Ten or more are for 17.8% of the time, and 21 is the most.

Crossings a pass, with the satellites outside the specification left out:

| prediction error | crossings, 2.2 GHz | crossings, 2.8 GHz | slow, 2.2 GHz | slow, 2.8 GHz |
| ---------------- | ------------------ | ------------------ | ------------- | ------------- |
| ±0.03 s          | 0.029              | 0.033              | 0.028         | 0.032         |
| ±0.1 s           | 0.067              | 0.082              | 0.065         | 0.079         |
| 0.43 days old    | 0.202              | 0.240              | 0.121         | 0.129         |
| 0.93 days old    | 0.348              | 0.400              | 0.140         | 0.130         |

So with a prediction about half a day old, one pass in eight has a slow crossing.
How long the slow ones last, in seconds:

| prediction error | 2.2 GHz: median | 95%   | longest | 2.8 GHz: median | 95%   | longest |
| ---------------- | --------------- | ----- | ------- | --------------- | ----- | ------- |
| ±0.03 s          | 73.2            | 224.3 | 453.1   | 61.5            | 198.1 | 453.1   |
| ±0.1 s           | 27.5            | 109.6 | 453.1   | 22.2            | 92.5  | 453.1   |
| 0.43 days old    | 11.5            | 57.4  | 418.2   | 10.5            | 49.4  | 418.2   |
| 0.93 days old    | 8.5             | 36.4  | 291.5   | 8.1             | 33.7  | 256.4   |

Of the passes, 0.9% leave the specification's span at 2.2 GHz and 1.4% at 2.8 GHz
when the prediction is 0.43 days old, and 2.5% and 3.9% when it is 0.93. None do at
the two fixed errors.

- **A better prediction makes slow crossings rarer but longer**: less is left to
    pull two satellites apart.
- **The counts are not independent.** The ten draws of errors and phases share the
    same orbits.

**A known limit: a false lock.** A satellite can cross another's code phase while
their carriers are 1,500 Hz apart, half the symbol rate. The receiver on the first
can then settle on the second at the wrong carrier
([the receiver's page](async-dsss-receiver.md) has the case). The count takes a
crossing as a chance of it when the two are within 15 Hz of 1,500 and the one being
tracked is at least 2 dB the weaker. That is a chance and not a lock: a candidate
need not become a false lock. One would end at the latest when the first satellite
sets, so the table has the time from the crossing to that.

| prediction error | carrier | chances | one in how many passes | time to the first one's set: median | 95%   | longest |
| ---------------- | ------- | ------- | ---------------------- | ----------------------------------- | ----- | ------- |
| 0.43 days old    | 2.2 GHz | 36      | 46,000                 | 83 s                                | 174 s | 194 s   |
| 0.43 days old    | 2.8 GHz | 47      | 36,000                 | 94 s                                | 176 s | 210 s   |
| 0.93 days old    | 2.2 GHz | 132     | 13,000                 | 124 s                               | 204 s | 244 s   |
| 0.93 days old    | 2.8 GHz | 210     | 8,000                  | 86 s                                | 188 s | 214 s   |

At the two fixed errors there are none.

## 4. Ten minutes over the pool

`make validate-async-pool-windows` runs the pool on ten-minute windows of the
constellation, at both carriers and at 4 and 14 dB. Each window is picked by a
rule and none by its result:

- **typical**: a time drawn at random, whatever is in view then;
- **busy**: of the windows that start each minute, the one at the 95% point of the
    average number in view;
- **slow50 and slow95**: with the slow crossing of median length in its middle, and
    with the one at the 95% point.

A window's report has two figures that belong together: the share of the time a
satellite is held with `locked` while it is not waiting for a receiver, and the
share of the time it waits for one. The first counts all the time a receiver is
free, also the 0.6 s or so that each satellite already up takes to be found when the
window opens with a cold pool. **The wait comes from having ten receivers and
not from the tracking**, so the report also prints how much of it fell while ten or
fewer were up. A user with more satellites in view builds the pool with
more, up to 16.

**The typical window is the one to read first**: with 4.6 satellites up, none
waited, and together they were held with `locked` for 99.0 to 99.7% of their time. The
busy and slow windows are picked to be hard.

| Window  | GHz | Es/N0, dB | Up   | Held, % | Waiting, % | Waiting with ten or fewer up, s | Right  | Inverted | Another's | Nobody's |
| ------- | --- | --------- | ---- | ------- | ---------- | ------------------------------- | ------ | -------- | --------- | -------- |
| typical | 2.2 | 4         | 4.6  | 98.98   | 0.00       | 0.0                             | 8,093  | 0        | 0         | 3        |
| typical | 2.2 | 14        | 4.6  | 99.57   | 0.00       | 0.0                             | 8,140  | 0        | 0         | 0        |
| typical | 2.8 | 4         | 4.6  | 99.58   | 0.00       | 0.0                             | 7,654  | 0        | 0         | 2        |
| typical | 2.8 | 14        | 4.6  | 99.69   | 0.00       | 0.0                             | 8,079  | 0        | 0         | 2        |
| busy    | 2.2 | 4         | 10.4 | 99.49   | 9.63       | 1.0                             | 16,651 | 0        | 0         | 8        |
| busy    | 2.2 | 14        | 10.4 | 99.65   | 9.66       | 1.0                             | 16,675 | 0        | 0         | 4        |
| busy    | 2.8 | 4         | 10.4 | 99.44   | 9.62       | 1.0                             | 16,645 | 0        | 0         | 8        |
| busy    | 2.8 | 14        | 10.4 | 99.63   | 9.65       | 1.0                             | 16,670 | 0        | 0         | 4        |
| slow50  | 2.2 | 4         | 7.7  | 97.84   | 4.34       | 0.3                             | 12,821 | 0        | 0         | 12       |
| slow50  | 2.2 | 14        | 7.7  | 98.48   | 4.38       | 0.3                             | 12,926 | 0        | 0         | 1        |
| slow50  | 2.8 | 4         | 12.4 | 99.32   | 22.24      | 0.6                             | 17,160 | 0        | 0         | 15       |
| slow50  | 2.8 | 14        | 12.4 | 99.55   | 22.25      | 0.6                             | 17,208 | 0        | 0         | 5        |
| slow95  | 2.2 | 4         | 8.1  | 98.28   | 0.91       | 0.7                             | 14,006 | 0        | 0         | 5        |
| slow95  | 2.2 | 14        | 8.1  | 98.91   | 0.97       | 0.7                             | 14,069 | 0        | 0         | 12       |
| slow95  | 2.8 | 4         | 10.0 | 97.74   | 3.55       | 2.3                             | 16,795 | 0        | 0         | 5        |
| slow95  | 2.8 | 14        | 10.0 | 97.99   | 3.58       | 2.3                             | 16,832 | 0        | 0         | 6        |

"Up" is the average number, and Es/N0 is that of the highest orbit at 10°. The
last four columns count windows of 1,000 symbols that a receiver sent out with
`locked` up, by whose bits they are. No receiver tracked on nothing real in any run,
other than the third of a second or so it takes to let go of a satellite that has set.

- **Three runs held under 98%**: slow50 at 2.2 GHz and 4 dB, 97.84%, and slow95 at
    2.8 GHz, 97.74% and 97.99%. Crossings are the main reason: 75, 105 and 97 s
    without `locked` beside another satellite.
- **"Nobody's" windows match no satellite**, and the program does not print when
    each one was. Of the 27 in slow50 at 4 dB, 2 were in a crossing and 2 neither in
    one nor before an end. The other 23 fell on stays that had a crossing or an end,
    time unknown. This is
    [#4187](https://github.com/doppler-dsp/doppler/issues/4187).
- **Two kinds of machine:** typical and slow50 ran on x86-64, busy and slow95 on
    ARM64. Busy at 2.2 GHz and 4 dB ran on both, with the same figures to the last
    digit shown.

**A satellite outside the specification** is on the air like the others, and it
shows what such a transmitter does to its neighbors: its code moves past theirs
quickly, and at a crossing it can cost them their receivers.

**The gaps.** The sources share one frame clock, so their code-only gaps, 275
symbols in each 1,000, line up at the source. Each satellite joins the frame less
its own path delay when it rises, and that delay is then kept for the pass.

## 5. Twelve passes, by design

The same program without `--window` runs a made-up schedule, in which every pass is
the same and the number up is fixed. It asks what the constellation seldom shows in
a short time: a rise just after a set, with every receiver taken.

### 5.1 Who rises when

- **The first ten** rise a tenth of a pass apart, each 0 to 3 s late by its own
    draw.
- **The 11th** rises 0 to 1.5 s after the 1st sets, so it can find the departed
    emitter's receiver still held: the pool ships with a 0.3 s hold.
- **The 12th** rises 2.5 to 3 s after the 2nd sets, when that receiver is free.

Never more than ten are up. The scene lasts about 1,400 s at 2.2 GHz and 1,655 s
at 2.8.

### 5.2 The geometry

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

### 5.3 The gaps and the code phases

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

## 6. The render

Each emitter is a `dp_air_test.h` scene of its own, with no noise, and the noise
is one more. They are rendered on any number of threads and summed in one fixed
order, so the stream is the same bytes at every thread count. An emitter is
rendered only while it is up.

`--from` and `--to` cut a window out of the scene. The pool is cold there, and
the emitters already up are on the air from the first sample, at the scene's own
level, Doppler and code phase (to a quarter of a chip).

## 7. How a receiver is scored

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

## 8. What it prints

CSV blocks, each with its header row:

- **geometry**: the pass and the part of the scene that ran, without `--window`.
- **window**: with `--window`, the two shares of [§4](#4-ten-minutes-over-the-pool) and the number in view; how
    long satellites waited, and how much of that with ten or fewer up; and the
    windows of bits that were right, inverted, another satellite's and nobody's. Then,
    for each satellite, the time it was up and what it was without `locked` for: a
    slot (no receiver on it and none free), its first pickup, or a crossing. That
    of those already up when the window opens is printed apart. The pool's speed
    on the machine it ran on is last.
- **emitters**: rise, set and `dt`; where in the shared frame it rose, and
    whether that was in the gap; the time from its rise to a receiver found on it,
    to tracking, and to `locked`; the share of its time held, and held with
    `locked`; its longest time up without `locked`, and when that began; how long
    it was up with no receiver on it and none free; and its windows of bits right
    and inverted.
- **tenures**: one row a receiver, from seed to release: which emitter it held,
    how it ended, the time it was on nothing real, the time it stayed after its
    emitter set, and whose bits it sent.
- **reuse**, without `--window`: for each set, when the receiver was freed, and when the next emitter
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

## 9. What `--check` holds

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
- a part cut out of the twelve passes opens on their code phases;
- a window of the constellation has the count's own code phases, to the quarter of
    a chip a start can be set to, and its carriers and levels;
- one emitter alone on the real pool: it is held, and its own bits come back
    upright.

The count's own `--check` holds that every pass is found, and once; that the mean
number in view is what the orbits alone give; that the crossings are the ones a walk
in small steps finds, and as many as the Doppler moves codes past.

## 10. A figure the ghost report uses

`validate_async_dsss_pool_ghosts --alone` measures how closely a receiver's
reported carrier follows a lone emitter's at Es/N0 4 dB: the 99th percentile of
each tenure's largest error, from one second in. Over 340 tenures a carrier it
is 2.76 Hz at 2.2 GHz and 2.50 Hz at 2.8. It is stable from 299 tenures, the
fewest whose largest value bounds a 99th percentile with 95% confidence
(`0.99^N <= 0.05`). This scene's scorer does not use it.

## 11. What a step costs

`make bench-pool` times the pool on two moments of this scene, at each carrier:

- **typical**: the mean number of satellites up at 35 degrees, read from the
    orbits, timed from when all of them are held. The receivers left over keep the
    search running;
- **practical worst**: one satellite fewer than the receivers, from the pool's
    first sample. It is the most that can be up while the search never stops, and
    finding them all is inside the time. When every receiver is taken the search
    ends and the load falls.

Each row gives the throughput, the buffer a real-time stream needs, and the
slowest step. A step's time is the median of three passes over the same signal, and
the buffer is the most signal that waits when steps of those times arrive at
11 MSa/s. A row is refused when a pass does not hold every satellite and keep them
all. The moment is the first draw of a fixed seed. `make bench-pool MOMENTS=12`
times that many draws instead and prints how far they spread, with the slowest step
of any single pass.

The same rows are in the published benchmarks, so `make bench-ab` compares two
commits on them.

## References

- [CelesTrak, Starlink element sets][gp]: the orbits ([§1](#1-the-satellites), [§2](#2-what-the-steering-leaves)).
- [CelesTrak, supplemental element sets][sup]: the timing errors ([§2](#2-what-the-steering-leaves)).
- [CelesTrak, usage policy][policy]: why the sets are not kept here ([§1](#1-the-satellites)).
- [Halferty et al., MNRAS 516, 1502, 2022][halferty]: measured timing errors ([§2](#2-what-the-steering-leaves)).
- [Jankovic, 2026][jankovic]: position errors with age ([§2](#2-what-the-steering-leaves)).

[gp]: https://celestrak.org/NORAD/elements/gp.php?GROUP=starlink&FORMAT=csv
[halferty]: https://doi.org/10.1093/mnras/stac2080
[jankovic]: https://arxiv.org/abs/2605.19850
[policy]: https://celestrak.org/usage-policy.php
[sup]: https://celestrak.org/NORAD/elements/supplemental/
