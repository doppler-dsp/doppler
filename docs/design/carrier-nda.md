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
    refused at order 2, which holds no rate, and for a rate that is not finite.
    A write is a new mark at the present frequency.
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
[The report](https://github.com/doppler-dsp/doppler/blob/v0.94.0/src/doppler/track/tests/validation/carrier_nda/results.md), §2.14, has the slope for each denominator and each `M`.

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
loop does. [The report](https://github.com/doppler-dsp/doppler/blob/v0.94.0/src/doppler/track/tests/validation/carrier_nda/results.md), §2.16, has the two side by side, with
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
