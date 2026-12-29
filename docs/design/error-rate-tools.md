---
description: "Why the error-rate module has the tools it has: one call that measures, the parts behind it, and which are C only"
---

# The error-rate tools

`doppler.ber` measures how often a receiver is wrong. This page says which
tools it needs, where each one lives, and what is still unknown
([#4110](https://github.com/doppler-dsp/doppler/issues/4110)). How to use
them is the guide, [Measuring an Error Rate](../guide/error-rates.md).

## 1. Use cases

| who                                    | has                                            | wants                                             |
| -------------------------------------- | ---------------------------------------------- | ------------------------------------------------- |
| a user with a receiver in a simulation | recovered symbols, the symbols sent, the Es/N0 | the error rate, and whether to believe it         |
| a user comparing receivers             | the same                                       | dB lost against theory, with its interval         |
| a user with a framed link              | which frames were found, and each check        | the frame error rate                              |
| a user of a lock flag                  | the flags a receiver publishes                 | when to start counting, and whether the lock held |
| a test or a report                     | successes in a fixed number of trials          | an interval on that rate                          |
| this repository's harnesses            | all of the above                               | the same tools, with no second copy               |

## 2. Rules

- **The shortest call comes first.** Every length, span and false-alarm rate
    has a default. No call needs one.
- **An answer or a refusal.** A tool that cannot answer says so and why. It
    never returns a number that looks like a measurement.
- **One implementation, in C.** A test helper that a user needs moves into the
    library, and the helper then calls it.
- **Nothing is searched for the best score.** The alignment is detected on a
    marker, and the symbols that fixed it are not scored.

## 3. The one call

`BerMeter.measure(rx)` takes a burst whose truth is installed. The truth is
whatever the user knows was sent: in a simulation all of it, on the air the
bits known beforehand. The call places a marker, aligns, and scores the known
symbols the marker did not use. It accumulates over bursts, as `score()` does.

It returns a `BerReport`: the symbol and bit error rates with their intervals,
the EVM and the blind Es/N0. `report()` gives the same without another burst.
The verdict is the first reason not to believe the number, or `ok`. It is a
name, so it is a property of the meter, `met.verdict`, and `rep.ok` is its yes
or no: a record cannot hold a name yet.

**A refused burst stays in the report.** Its symbols are not in the rate, so
the report counts the bursts measured and the bursts refused, and any refusal
is a verdict of its own, `refused`, whatever the bursts after it did. Without
that, three refusals in ten end on a good burst and read `ok`.

**Nothing else is required.** What is optional, and what it is when left out:

| argument   | left out                                                                                                                           |
| ---------- | ---------------------------------------------------------------------------------------------------------------------------------- |
| `esn0_db`  | no theory and no loss in the report, and the verdict does not use them. Given, the report has both                                 |
| `start`    | 0, the first symbol: the receiver's pull-in is then scored. See below                                                              |
| `pfa`      | 1e-6, the chance that unrelated symbols align, over the whole search                                                               |
| `lag_span` | 200 symbols either side. The largest delay on record is the 34 symbols `ber/ber_core.h` tells of, and a search that clips it fails |
| `n_marker` | 256 symbols                                                                                                                        |

**With `start` left out, the pull-in is scored.** The call cannot tell a
receiver that is still settling from a bad one, so it does not guess a start.
The report repeats the `start` it used, and the header says how to leave the
pull-in out: pass the later of `ber_lock_window(flags, n_flags).at`, where the receiver
publishes lock flags, and `ber_settle_syms()` of its loop bandwidths.
`dp_ber_settle()` of the test helper is that choice, and the harnesses keep it
there: it is one `max` over the two.

**The least length.** The marker lies one `lag_span` past `start`, so that the
search has symbols on both sides, and only what follows the marker is scored.
At the defaults and no lag, that is from symbol 456 on. A burst that ends
before it has nothing to score and is refused, and `least` is the length it
needed.

**It detects the lag or it refuses.** A burst with no detected alignment is not
scored, and the verdict says why. It is never scored at a guessed lag.

It is `dp_ber_measure()` and `dp_ber_report()` of `native/tests/dp_ber_test.h`,
moved. The tests then call the library, and the helper keeps no copy.

## 4. The parts

| tool                                 | question                                       | today                              | becomes                                                     |
| ------------------------------------ | ---------------------------------------------- | ---------------------------------- | ----------------------------------------------------------- |
| `dp_ber_qfunc()`                     | the Gaussian tail                              | C only                             | bound                                                       |
| `dp_ber_lock_all()`                  | when did every flag come up and stay up        | C only, an array of pointers       | `ber_lock_window()`, over a 2-D array, one row a flag       |
| `dp_ber_lock_transitions()`          | does the lock then hold                        | C only                             | the same call                                               |
| `dp_ber_confidence()`                | an interval on counts gathered elsewhere       | a method, `BerMeter.interval()`    | also a function                                             |
| implementation loss                  | dB lost against theory                         | two Python copies and one in tests | `dp_ber_loss_db()`, and `BerMeter.loss()` with its interval |
| `dp_ber_marker_place()`              | which stretch of the data can fix an alignment | test helper                        | library, used by `measure()`; a method for the rest         |
| why `align()` refused                | what to change                                 | text in a test helper              | `BerMeter.align_refusal`, a name                            |
| `dp_ber_meter_set_align()`           | score a second buffer at a detected alignment  | C only                             | C only, see below                                           |
| `dp_ber_meter_detect()`              | `align()` that keeps nothing                   | C only                             | C only, see below                                           |
| interval on a fixed number of trials | a detection or lock rate                       | one C copy and one Python copy     | `dp_det_rate_interval()`, in `detection`                    |

**Two stay C only.** `dp_ber_meter_set_align()` installs a lag from outside.
In Python that would be the way to score at a lag somebody searched for, which
the module exists to prevent. Nobody needs it:

- To detect on one buffer and score another, call `align()` on the first and
    `score()` on the second.
- Short framed records, such as 415's, are the case that looks as if it needs
    one: the frame's own bits give its place, and the errors are wanted there.
    By then the user has decided bits, their place and their polarity, all from
    `SyncFinder`. Counting is one comparison, and `BerMeter.interval()` gives
    the interval. `BerMeter` has nothing left to align. The guide's example
    runs this route:
    [A framed signal, end to end](../guide/error-rates.md#a-framed-signal-end-to-end).
    A frame that is not found is not in the bit error rate, so `FrameMeter`
    counts it as lost and the two are quoted together.

`dp_ber_meter_detect()` is `align()` without the memory, and nothing outside
the meter calls it.

**Two intervals, for two experiments.** `RateInterval` is for a run that stops
on an error count. A run of a fixed number of trials needs another: the Wilson
score interval, which keeps its coverage at no successes and at all successes.
It is not about bit errors, so it lives in `detection`, beside the Pd and Pfa
functions whose results it is quoted with. It takes a confidence, not a normal
quantile. Each header says in one line why the other exists.

**No limit is above one.** `RateInterval` treats errors as rare, and at 1 error in
3 its upper limit was above that
([#4120](https://github.com/doppler-dsp/doppler/issues/4120)). It now stops at
one. No true rate lies higher, so the cap takes nothing from its coverage.

**An alignment belongs to its truth.** A lag says where the symbols sit in one
sequence and means nothing in another. The meter keeps the length and CRC-32 of
the truth an alignment came from, and scores against no other: `align_refusal`
is then `wrong_truth`. A saved meter carries both with its alignment, and not
the truth, which can be any length and is the caller's.

**The loss has no answer outside the curve.** It is NaN with no errors, as
`ber_esn0_db_for_ser()` is. One of the two copies it replaces returned 0 dB
there, which reads as a perfect receiver. Its interval is the rate's own
interval read through the curve, so with no errors the upper limit still holds.

## 5. What keeps it so

A check in `make lint` compares three lists:

- every public `dp_ber_*`, `dp_ber_meter_*` and `dp_frame_meter_*` function
    against the bindings;
- every name in `doppler.ber`, and every `BerMeter` and `FrameMeter` member,
    against the guides;
- each against a list of exceptions, where every line has a reason and a line
    that is no longer needed fails.

## 6. What the verdict costs

A check that calls a good receiver wrong is as bad as none. Each limit is
therefore measured on ideal streams, and the
[`ber_meter` report](../dev/contributing/validation-log.md) prints the numbers
(`make validate-py VALIDATORS=src/doppler/ber/tests/validation/ber_meter/validate.py`).

- **The EVM is held against `ber_evm_ideal_db()`, within 2 dB.** The test
    helper held it against `-Es/N0`, within 1 dB. An ideal BPSK stream at 4 dB
    reads 1.2 dB better than that, so it was called impossible, and an ideal
    QPSK stream at 7 dB was called scattered. Decision errors pull an ideal
    reading up to 0.8 dB further, which is why the limit is not 1 dB.
- **The blind Es/N0 may be 3 dB off**, over five times its spread on 544
    symbols of BPSK at 4 dB.
- **A rate is impossible at 1 chance in a million.** The report's own 99 %
    interval lies wholly under the truth in 1 report of 200, so it cannot be
    the check. The price is power: with 100 errors counted, the rate has to be
    36 % under the theory to be called impossible, where the interval said so
    at 22 %. It is the alignment's rate, one constant (`DP_BER_SYNC_PFA`): both
    say how often the meter may be wrong about a good stream, and nothing asks
    for the two to differ.
- **A spinning constellation is not seen at low Es/N0**: up to about 0 dB at
    BPSK, 7 dB at QPSK and 12 dB at 8PSK, where the noise is as wide as a sector. No reading
    without truth can see it there. The error rate does, and the header and the
    guide say so.

**A good burst is refused** at low Es/N0 when it is short. At BPSK and 0 dB,
about 1 in 20 of the shortest that can be scored, 457 symbols, and none of
1,000. At -2 dB, about 1 in 3 and 1 in 20.

`ber`, `ber_meter` and `frame_meter` had C tests and no validation report. This
work brings the first `ber_meter` report. `FrameMeter` gains no claim of its
own: its interval is this one, and is certified there.

## 7. Order

1. The functions: Q, loss, the two intervals, the lock window.
1. The alignment: marker placement and the reason for a refusal.
1. `measure()`, with the report.
1. The guide, the C and Python examples of `BerMeter` and `FrameMeter`, the
    three scripts that carry their own copies, and the check of
    [What keeps it so](#5-what-keeps-it-so).
