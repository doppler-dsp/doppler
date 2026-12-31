---
description: "the carrier loop that needs no data: what one update does, the third order it can switch to, and how it holds a frequency through a fade"
---

# CarrierNda

`CarrierNda` tracks a carrier without knowing the data on it. It raises an
arm sum to the `M`-th power, which removes the modulation, and steers an NCO
on what is left. [mpsk.md §3](mpsk.md#3-carrier-recovery) derives that
discriminator. This page is about the loop behind it: its two orders, and
what it does while there is no signal.

It has two callers. `steps()` runs the whole loop, a sample at a time, and is
the Python face. A receiver that forms its own arm sum calls
`dp_carrier_nda_update()` once an update instead, and
`dp_carrier_nda_hold()` when it has none. The asynchronous DSSS receiver is
that caller, with an update each code period.

## 1. Why a third order

A second-order loop follows a frequency ramp with a steady phase error,
`x / ki`, and when the signal stops it holds the frequency it had. A ramp of
`R` Hz/s then takes the signal `R·T` Hz away in a fade of `T` seconds. A
third-order loop has no steady error on a ramp, and its estimate of the
ramp carries the frequency through the fade. `StateFilter`, its own
certified object, is that filter
([loop-filter.md §13](loop-filter.md#13-what-is-preserved-and-the-embedding-cost)).

It is a choice, and the second order stays the default, for two reasons:

- A third-order loop has a **lower gain edge**: below about a quarter of its
    nominal gain it is unstable, and a second-order loop has no such edge. A
    detector's slope falls with the signal, so whether a fade reaches the edge
    is measured ([§5](#5-the-detectors-slope-and-the-lower-edge)).
- A failed pull-in leaves its rate wrong, and a wrong rate moves the
    frequency for as long as it is held.

## 2. Shape

As [Costas](costas.md#3-the-second-loop-order) has it: both filters held, one
active.

- `dp_carrier_nda_state_t` gains `dp_state_filter_state_t sf` and
    `int order`, at its end, so the second-order loop's layout does not move.
- `create()` and `init()` do not change. A loop starts at order 2 with `sf`
    all zero.
- `dp_carrier_nda_set_order (s, order, bn)` switches a live loop. It carries
    the frequency both ways, starts the rate at 0 going up, drops it coming
    down, and refuses with nothing changed.
- `norm_rate` is a writable property, in cycles per sample per sample. It is
    refused at order 2, which holds no rate. A write is a new mark at the
    present frequency.
- `dp_carrier_nda_set_rate_average (s, t_avg)` sets how long the held rate is
    averaged, in updates. It is refused at order 2.
- `bn` retunes both filters or neither.

**Units.** `lf` keeps its estimate in cycles an update, by folding `1/2π`
into its gains. `sf` takes the error itself in cycles, `loop_error / 2π`,
and keeps the gains `StateFilter` designed. Its own predicates and figures
(`state_ok`, `loop_bandwidth`, `coast_noise`, `coast_lag`) then apply to it
as they are, and `coast_noise()` answers in cycles an update.

**The update period** is set first, then the order. `set_update_period()` is
refused at order 3, where a rate and an average would have to be rescaled
with it, and no caller changes the period of a running loop.

## 3. Hold and coast belong to the filter

The rule an embedder follows is the filter's: **exactly one of `update()` or
`hold()` each update period.** The asynchronous receiver does so already, and
no call is added.

| call               | order 2, unchanged                  | order 3                                                                  |
| ------------------ | ----------------------------------- | ------------------------------------------------------------------------ |
| `update()`         | steps `lf`                          | `sf` steps on the error                                                  |
| `hold()`, running  | runs the NCO on the estimate        | `sf` steps on an error of 0: the frequency moves by the rate             |
| `hold_here()`      | copies the estimate and the lock    | marks the filter, and copies the lock                                    |
| `set_coast(1)`     | returns to the copy, stops the lock | the same, to where the mark's line is **now**                            |
| `hold()`, coasting | runs the NCO on the estimate        | `sf` coasts one update                                                   |
| `set_coast(0)`     | runs on                             | runs on from the coasted frequency, its rate held ([§6](#6-coming-back)) |

**The mark's line keeps moving.** The filter advances the marked frequency by
the marked rate on every step and every coast. The loop therefore keeps no
time of its own, and never learns how long a fade was.

**The failing case.** One fade can end a coast and start another: a flag
rises for a moment on noise or on a signal still too weak. The loop runs in
between, on an error that means little, and may leave a frequency far off. If
the second coast begins from what the loop then holds, it carries that error
to the end of the fade. Here it returns to the mark's line, which the updates
in between advanced and did not steer. A test makes that fade, and the same
loop with the second coast begun from its present estimate is its control.

**A caller who never marks gets this too.** At order 3 a coast with no
`hold_here()` before it marks where it starts. That mark is good until the loop
is back, when the held rate of [§6](#6-coming-back) is let go, and the next
coast makes its own. At order 2 nothing changes: each coast starts from where the
loop is.

**`update()` during a coast** does what `hold()` does. A caller that keeps
updating still gives the filter its one tick a period.

## 4. Where the averaged rate starts

The held rate is an average. One that starts at the seeded rate forgets it
only as `exp (-n·t / t_avg)`, so a coast soon after lock would run on much of
the seed. `StateFilter`'s average grows instead: its weight starts at 1 and
falls as `1/n` to its own value, so until `t_avg` is reached the average is
the plain mean of the rates found since the seed
([loop-filter.md §16](loop-filter.md#16-mark-coast-and-seed)). On a steady
ramp, a coast from a wrong seed then ends nearer the carrier; `carrier_nda_fade.c start` prints both starts, against how long the loop had been locked.

**What the average costs.** On a rate that changes at `J`, the held rate is
late by the averaging time, and a coast of `T` misses by about
`J·(t_avg + T/2)·T`. A longer average has less noise and more of this.
`coast_noise()` and `coast_lag()` are the two terms, and the caller's largest
`J` picks between them.

**What the mark takes in.** The flags fall some time after the signal does,
and the loop runs on noise until then. `coast_noise()` takes that as its `d`
updates. The detector's error on noise alone is not a small Gaussian one, so
the harness runs the fades with this detector and the flags' own delays.

**On a steep ramp the caller gives the rate.** The loop pulls in on a slow ramp
from no rate at all, and on a fast one never. The ramp to compare is in `bn²`
cycles an update squared. At the CCSDS 415 point a steered pass is 0.03 of
those and needs nothing; an overhead one is 1.4 to 1.9, and the loop has to be told.
`carrier_nda_fade.c told` runs the fade with the exact rate, one 10 % off, one
100 Hz/s off, and none, which is the failing case. A receiver's hand-over
measures the rate, so it has one to give.

## 5. The detector's slope, and the lower edge

The error is divided by a signal power averaged over many updates. For the
length of that average a fade lowers the slope by the fade itself: a quarter
of the power, a quarter of the slope. The margin is that slope over `K_low`, which
`dp_state_filter_stable()` gives at the loop's delay and gains.
[The report](https://github.com/doppler-dsp/doppler/blob/v0.96.0/src/doppler/track/tests/validation/carrier_nda/results.md), §2.14, has the slope for each denominator and each `M`.

- **At `M` = 2** the unit form has the margin at the CCSDS 415 point. A deep
    fade takes it under the edge, and the deepest keep it there once the
    average has followed. The loop needs time to run away, and a coast ends
    it first: at order 3 a fade is coasted, never run through.
- **At `M` of 4 and 8** the detector's own loss at a low `Es/N0` is what takes
    the slope under the edge, with no fade. The third order needs a stronger
    arm sum there than the second does.

The loop cannot see its own slope, so order 3 is not refused: the header says
where the edge is.

## 6. Coming back

A coast ends a few hertz off, and the loop must pull that in. At order 3 a
pull-in that slips also moves the rate, and the loop can then run away from a
signal that is there. So a loop back from a coast **holds its rate**: it steps
with `StateFilter`'s `step_held()`, a second-order loop on a known ramp, with
no lower edge and no rate to spoil.

**When the hold ends is the loop's to say**, because the loop knows its lock:
at lock, or after `5/bn` updates, whichever is first. The limit is there for a
held rate that is itself wrong. Such a loop trails by `x / ki`, may never
declare lock, and would hold the wrong rate for good; released, it learns the
right one. The count travels in the blob, so a split inside the hold resumes
bit for bit.

Neither rule wins everywhere, which is why there are both. An error in the
rate of the opposite sign to the frequency's is where the free loop learns a
wrong rate. One of the same sign, once it is large, is where an endless hold
never pulls in, and where the hold with its limit loses more than the free
loop does. [The report](https://github.com/doppler-dsp/doppler/blob/v0.96.0/src/doppler/track/tests/validation/carrier_nda/results.md), §2.16, has the two side by side, with
the row where it turns.

## 7. The blob, the probes, the bindings

- The blob is version 9: it gains `sf` and `order`, both checked before
    anything is written. A parent keeps its version, and refuses an older blob
    by its size.
- Two probes: `.freq_rate`, the rate in use, and `.freq_rate_held`, the one a coast
    would run on. Both read 0 at order 2.
- Python: `set_order()`, `order`, `norm_rate`, `set_rate_average()`.

## 8. What holds it

**Order 2 is unchanged.** Every present test stays as it is, and the outputs
of `CarrierNda`, `MpskReceiver` and the asynchronous receiver are compared
bit for bit with the commit before. `bench-ab` times all three.

**Order 3, in C, each with the break that turns it red:**

- no steady error on a ramp, where order 2 holds `x / ki`;
- the switch, both ways, and every refusal, with nothing changed;
- a coast on a ramp ends on the ramp, and the second coast of [§3](#3-hold-and-coast-belong-to-the-filter);
- the hold on the way back ends at lock and at its limit, no sooner;
- a blob split inside a coast, or inside the hold after it, resumes bit for bit.

**The harness**, `native/validation/carrier_nda_fade.c`, runs the loop with its
real detector, at the CCSDS 415 numbers and `Es/N0` of 4 dB and up. The report
reads its short run, and `make validate-c` makes the full one:

- the slope and the margin of [§5](#5-the-detectors-slope-and-the-lower-edge);
- pull-in from a frequency and a rate error, [§6](#6-coming-back);
- cycle slips, and the steady error on a ramp;
- fades of 6, 8, 10 and 12 dB and total, 0.3 and 0.5 s long, with the flags'
    delays as inputs, each with the count of coasts it took.

The receiver's own fades, with its real flags, are the receiver's to certify
([#982](https://github.com/doppler-dsp/doppler/issues/982)).

## 9. What the embedder must do

**The code follows the carrier through a coast.** A despreader's code rate is
aided by the carrier's frequency. If that aid stops while the carrier coasts
on a ramp, the code drifts by `½·R·(chip rate / carrier)·T²` chips, and at the
415 numbers half a second is enough to lose it. The loop reports its coasted
frequency on every `hold()`. The embedder must pass it on each period, not
only on an update.

## 10. Stability: analysis and design

Everything here is about the third order. The second-order loop has no lower
gain edge, and its margins are in
[loop-filter.md §12](loop-filter.md#12-the-domain-the-stability-bound-and-the-gain-a-loop-may-have).

### 10.1 The loop, and its delay

The loop is the detector, the filter and the NCO. The filter answers for its
own margins (`StateFilter.margins(delay)`); the detector's part is its slope,
which is the loop's gain, and its delay.

**The delay is the embedder's to measure.** An arm averaged over one update,
with the control spread over the next, is a delay of exactly 0.5. A window that
ends early, or an update made after the window closed, adds to that. With the
loop frozen and the carrier a known offset off, the phase of each arm sum says
when the arm's middle was, and so gives the delay of every update.

**How long it takes to settle.** `settle_time` says so at the order in use, with the
arm's own delay counted, and `dp_carrier_nda_settle_time()` for an embedder with
a longer one. A third-order loop takes over twice as long as a second-order one of the same
bandwidth ([loop-filter.md §14](loop-filter.md#14-closed-forms-a-caller-sizes-from)).

### 10.2 The gain's whole range

The unit form's slope is not one number. Its average lags, so a fade lowers the
slope at once, the average then brings part of it back, and the signal's return
raises it above 1 until the average has followed. At an arm SNR of 3 dB:

| fade, dB | as it begins | once settled | as it ends |
| -------- | ------------ | ------------ | ---------- |
| 0        | 0.98         | 0.98         | 0.98       |
| 1        | 0.78         | 0.91         | 1.15       |
| 2        | 0.62         | 0.83         | 1.31       |
| 3        | 0.49         | 0.74         | 1.48       |
| 4        | 0.39         | 0.66         | 1.64       |
| 6        | 0.25         | 0.50         | 1.95       |
| 8        | 0.16         | 0.36         | 2.21       |

At `bn*t` of 0.01 or less the filter is proved stable with its gain anywhere
from 0.40 to 2 and its delay anywhere to 3 updates, both changing at every
update in any way
([loop-filter.md §12.2](loop-filter.md#122-a-gain-and-a-delay-that-change)). So
**fades of 3 dB may come and go at any pace**, with the delay moving too, and the
mean loop stays stable. The proof takes the slope for the gain: the noise about
that slope is what the jitter and the slips measure.

The error itself is bounded. The unit form never divides by less than the
update's own power over 13.8 (`DP_CARRIER_NDA_DEN_STEP`), so one strong sample
after a fade cannot throw the loop.

At `M` of 4 and 8 the limiter has no average, so its slope follows the signal
and never passes 1. It starts lower, at 0.66, and is still over 0.40
after a fade of 3 dB from an arm SNR of 10 dB at `M` = 4 and of 16 dB at `M` = 8.

**The limiter at `M` = 2 has less room.** It is `CarrierNda`'s default form. At an
arm SNR of 3 dB it starts at 0.57, and a fade of 3 dB takes it to 0.37. That is
under the 0.40 above, but its slope never passes 1, and with the gain held under
1.2 the range is proved from 0.364. So 3 dB is all it has at that SNR: 4 dB takes
it to 0.31, out of the proved range though still over the edge of a gain that
stands still.

### 10.3 Deeper fades, and the coast

A deeper fade takes the slope out of the proved range, and past 6 dB under the
still edge of 0.25. The loop needs time to run away, and the coast ends it
first. What the coast then does for stability is not its length but its start:
**it begins from the mark, not from where the loop is.** Whatever the loop did
between the signal's fall and the flag's is dropped, as the frequency and the
rate return to the mark's line. An embedder marks only while locked, so no
coast hands its error to the next, and its rules need no least tracking time
between two coasts.

Without that rule the tracking between two coasts would have to be long enough
to win back what a coast loses. At `bn*t` 0.01 a coast of 10 loop times (`1/bn`)
would need up to 25 loop times of tracking at a gain of 0.5 or more, and up to
10.5 at 0.8 or more.

**A coast that a refinement ends is a new start.** The loop is seeded, and
nothing of the cycle before it is left.

**Coasting and holding are open loops.** The error grows in both, as it must with
no detector. The held rate's return ([§6](#6-coming-back)) is a second-order
loop, stable at every gain down to zero, and lasts at most `5/bn` updates.

**The two rates are not in the loop.** The averaged rate and the rate a hold
returns with are read by a coast and by a return, and neither feeds the
detector while the loop tracks. The average is a stable first-order one, so it
adds nothing that could run away.

### 10.4 Which detector

A detector with a steeper slope at low SNR looks like the answer to the lower
edge. `native/validation/carrier_nda_detectors.c` compares seven, each with a
slope of 1 on a clean signal. At `M` = 2, an arm SNR of 3 dB and `bn*t` 0.01,
*kept* is how many of 200 draws were on the same lock point after a fade that
lasted 10 loop times, **with no coast**, with the 95 % interval in per cent:

| detector                     | slope | loss, dB | jitter | kept, 8 dB  | kept, 12 dB |
| ---------------------------- | ----- | -------- | ------ | ----------- | ----------- |
| limiter                      | 0.57  | 1.18     | 4.4°   | 170 (79–89) | 103 (45–58) |
| **unit, as shipped**         | 0.98  | 1.02     | 4.7°   | 193 (93–98) | 82 (34–48)  |
| angle, `arg(z^M)/M`          | 0.86  | 1.99     | 5.0°   | 134 (60–73) | 43 (16–28)  |
| limiter over its slope       | 1.00  | 1.21     | 4.8°   | 164 (76–87) | 29 (10–20)  |
| angle over its slope         | 1.00  | 2.01     | 5.2°   | 79 (33–46)  | 4 (1–5)     |
| decision-directed            | 0.77  | 1.59     | 4.7°   | 158 (73–84) | 50 (20–31)  |
| the same, averaged amplitude | 0.95  | 0.46     | 4.3°   | 183 (87–95) | 40 (15–26)  |

*Loss* is against the best an estimate can do, `1/(2 SNR)`.

- **A steeper slope is not a better fade.** *Slope* is the one before the fade. A
    division that keeps it up through the fade raises the noise with the signal:
    at 12 dB the limiter over its slope keeps 29 where the limiter keeps 103, and
    the angle over its slope 4 where the angle keeps 43. The unit form
    starts as steep, and falls to 0.36 in the 8 dB fade
    ([10.2](#102-the-gains-whole-range)).
- **The limiter and the unit form trade places.** At 8 dB the unit form keeps
    more, at 12 dB the limiter does: the smaller gain it falls to follows less of
    the noise.
- **With a coast little of this is left**, because the detector is not used while
    the loop coasts. What remains is the time before the flag falls, and the
    return. Over a fade of 3 loop times the limiter and the unit form keep 198
    or more of 200 even at 12 dB, and the angle form 169. On the return the
    angle form is the better one from far off: at 6 dB and two bandwidths
    off it pulls in 173 of 200 (81–91), the unit form 111 (49–62).
- **The unit form's clamp stays.** It holds the settled slope at 0.36 in an 8 dB
    fade, `(g/(g+1))·((g_d+1)/g_d)` with `g` the faded SNR and `g_d` the design's.
    A design SNR 12 dB lower lets the slope up, and keeps 41 of 200 through the
    12 dB fade where the shipped one keeps 82.
- **At `M` of 4 and 8** the limiter keeps the most locks in nearly every fade and
    is the slowest to pull in. At `M` = 4 and 8 dB it keeps 88 of 200 through
    8 dB, the angle form 41. One bandwidth off at 10 dB it pulls in 79, the
    angle form 144.

So the shipped detectors stay.

### 10.5 What none of this covers

The analysis is of the linear loop. A cycle slip, a pull-in from outside the
detector's range and a false lock are outside it, and are measured:
[the report](https://github.com/doppler-dsp/doppler/blob/v0.96.0/src/doppler/track/tests/validation/carrier_nda/results.md), §2.3, §2.14 to §2.17.
