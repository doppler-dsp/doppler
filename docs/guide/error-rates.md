---
description: "Measure a BER, SER or FER you can defend: stop on errors, detect the alignment, assert on the interval's lower limit, and read EVM against the right floor."
---

# Measuring an Error Rate

<p class="github-only">
GitHub shows this page without the code it includes.
<a href="https://doppler-dsp.github.io/doppler/guide/error-rates/">Read it on the documentation site</a>.
</p>

Give [`BerMeter`][doppler.ber.BerMeter] what was sent and what was received,
and call `measure()`. It finds where the one sits in the other, counts the
errors, and says whether to believe the count:

```pycon
>>> import numpy as np
>>> from doppler.ber import BerMeter
>>> rng = np.random.default_rng(1)
>>> sent = rng.integers(0, 2, 20_000, dtype=np.uint8)
>>> noise = rng.normal(size=(2, 20_000)) * 0.45
>>> rx = np.roll(1 - 2.0 * sent, 7) + noise[0] + 1j * noise[1]  # 7 late
>>> met = BerMeter(m=2)
>>> met.set_truth(sent)
>>> rep = met.measure(rx.astype(np.complex64))
>>> met.verdict, met.lag
('ok', -7)
>>> rep.errors >= 100, rep.ber_lo < rep.ber < rep.ber_hi
(True, True)

```

Nothing else is needed. If you know the Es/N0, pass it, and the report also has
the theory (`theory_ser`, `theory_ber`) and the dB lost against it (`loss_db`,
from `loss_lo` to `loss_hi`):

```pycon
>>> met.reset()
>>> esn0_db = -10 * np.log10(2 * 0.45**2)
>>> rep = met.measure(rx.astype(np.complex64), esn0_db=esn0_db)
>>> rep.loss_lo < 0.0 < rep.loss_hi  # nothing is lost in this channel
True

```

The result is a [`BerReport`][doppler.ber.BerReport]. It has the symbol error
rate too (`ser`, from `ser_lo` to `ser_hi`), and two readings that need no truth:
`evm_db` and `snr_db`.

**`measure()` accumulates.** Call it once a burst, with `set_truth()` before
each, until `met.enough`, which is `target_errors` symbols wrong. `reset()`
starts again. `report()` is the last report without another burst.

**Leave the pull-in out.** A receiver's first symbols, before its loops settle,
are worse than the rest, and nothing in them says so. Pass the first symbol to
score as `start`: see [When the link locked](#when-the-link-locked-and-whether-it-held).

**A burst needs 456 symbols before the first one that is scored**, and
`rep.least` is the shortest burst that would have done. A shorter one is
refused, never guessed at.

### The verdict

`verdict` is the first reason not to believe the report, and `rep.ok` is 1 when
there is none:

| `verdict`        | what it means                                                         | what to do                                                                                            |
| ---------------- | --------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------- |
| `"refused"`      | a burst did not align, so its symbols are in no rate                  | read `align_refusal`, [below](#when-align-refuses). `rep.refused` and `rep.measured` count the bursts |
| `"no_symbols"`   | nothing was scored                                                    | a longer burst                                                                                        |
| `"evm_too_good"` | the symbols are cleaner than the Es/N0 you gave allows                | check the Es/N0: per symbol or per bit, one rail or both                                              |
| `"beats_theory"` | fewer errors than any receiver can make at that Es/N0                 | the same                                                                                              |
| `"snr_off"`      | the Es/N0 read off the symbols (`rep.snr_db`) is not the one you gave | the same, or the receiver loses signal                                                                |
| `"scattered"`    | the symbols are not where the noise alone would put them              | look for a carrier that is not recovered                                                              |
| `"few_errors"`   | under `target_errors` so far                                          | more bursts. The interval already says how little is known                                            |

**`"ok"` is not proof of a steady constellation at low Es/N0.** Where the noise
is as wide as a decision sector, up to about 0 dB at BPSK, 7 dB at QPSK and
12 dB at 8PSK, a spinning one looks the same as a still one. Its error rate gives it away: near
chance, `(m - 1) / m`.

**`"beats_theory"` waits until it is sure.** It is wrong once in a million
reports, so the rate has to be well under the theory: 71 % under with 10 errors
counted, 36 % with 100 and 14 % with 1,000. That counts on errors that fall
independently. Where they come in pairs, as after differential decoding, it is
wrong up to once in about 1,000.

### Which tool answers which question

| you want                                    | use                                                                                                       |
| ------------------------------------------- | --------------------------------------------------------------------------------------------------------- |
| the error rate of received symbols          | `BerMeter.measure()`                                                                                      |
| the frame error rate of a link with a check | `FrameMeter`, [below](#the-fourth-metric-needs-no-truth-and-still-sees-a-false-lock)                      |
| both, on short frames                       | [A framed signal, end to end](#a-framed-signal-end-to-end)                                                |
| an interval on errors you counted yourself  | `ber_confidence()`                                                                                        |
| an interval on a detection or lock rate     | [`detection.det_rate_interval`][doppler.detection.det_rate_interval]                                      |
| dB lost, from a rate                        | `ber_loss_db()`                                                                                           |
| the theory's rate, or the Es/N0 for a rate  | `ber_theory_ser()`, `ber_theory_ber()`, `ber_esn0_db_for_ser()`; `ber_qfunc()` is the Gaussian tail alone |
| where to start counting                     | `ber_lock_window()`, or `ber_settle_syms()` where a receiver has no flags                                 |
| each step by hand                           | `set_truth()`, `align()`, `score()`, then `ser()` and `ber()`                                             |

In C the calls are the same, `dp_ber_meter_measure()` and
`dp_frame_meter_add()`:
`native/examples/error_rate_demo.c` runs both. Two pages of the gallery show them on a figure:
[Measuring an Error Rate, Defensibly](../gallery/ber-awgn.md) and
[A Frame Error Rate You Can Quote](../gallery/frame-error-rate.md).

## Stop on errors, not on symbols

Under **inverse binomial sampling** — fix the number of errors `r`, let the
symbol count `N` be the random variable — the relative standard error is
`1/sqrt(r)`, a function of the error count **alone**. The error target *is* the
precision, chosen up front and independent of the rate about to be measured.

Stop on a fixed symbol count instead and precision depends on the very quantity
under test, degrading silently as the rate falls: 20 000 symbols at a SER of
1e-3 yields ~20 errors and ~22% relative error, which reads as real
seed-to-seed variation in a receiver and is not.

```pycon
>>> from doppler.ber import BerMeter, ber_theory_ser, ber_esn0_db_for_ser
>>> round(ber_esn0_db_for_ser(4, 1e-3), 2)      # QPSK's SER=1e-3 anchor
10.35
>>> round(ber_theory_ser(2, 10 ** 0.96), 7)     # BPSK at 9.6 dB
9.7e-06

```

## The alignment is detected, never searched

`BerMeter.align()` correlates a **known marker** — a sync word, one period of
a spreading code, or (in a simulation, where truth exists) a stretch of the
truth sequence — and gates the correlation peak on a false-alarm probability.
That probability, `pfa`, is for the whole search and holds at any `lag_span`:
the noise floor is measured on the other lags searched, and the gate allows
for how few they are. A narrow search therefore needs a longer marker. With
these, in symbols, about 99 in 100 good records align at the default `pfa` of
1e-6:

--8<-- "src/doppler/detection/tests/validation/detection/results.md:marker-length"

8PSK takes QPSK's lengths. The QPSK and 8PSK lengths are for no noise, so a
noisy record needs a longer marker, as the two BPSK columns show. The
defaults, 256 symbols over ±200 lags, leave plenty. With a shorter marker than
the table's, expect good records to be refused.

It deliberately does **not** search for the lag and rotation that minimise the
error count. That search is an optimisation over the answer rather than a
measurement of the receiver, and it fails both ways: a wide search on a short
window finds a lucky low-error alignment on garbage, and a narrow one misses the
true alignment on a healthy stream and reports chance. `align()` returns `False`
when the marker cannot identify an alignment, and the marker's own symbols are
excluded from scoring so they cannot also flatter the rate.

Take the marker from data. A stretch of code alone, such as the gap a CCSDS 415
frame opens with, is the same symbol throughout and marks no position.

### When `align()` refuses

A refusal is a result: these symbols do not show where they sit in the truth.
It never means "use the nearest lag". `align_refusal` names the check that
failed:

| `align_refusal`  | what it means                                                                                        | what to do                                                              |
| ---------------- | ---------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------- |
| `"too_short"`    | too little to judge a peak by                                                                        | more symbols, a marker of 8 or more, or a wider `lag_span`              |
| `"not_detected"` | the peak does not clear the false-alarm gate                                                         | a longer marker, or a wider search: the table above says which you need |
| `"at_edge"`      | the peak is on the edge of the search                                                                | a wider `lag_span`: the true lag may be outside it                      |
| `"no_marker"`    | no stretch of the symbols, at this marker length and search, can fix an alignment (from `measure()`) | a longer marker, symbols that do not repeat, or a longer burst          |
| `"ambiguous"`    | another lag is nearly as good                                                                        | a marker that does not repeat itself: `marker_place()` finds one        |
| `"wrong_truth"`  | no truth is installed, or not the one this alignment came from                                       | `set_truth()` with that one, or `align()` again                         |

Data often opens with an idle pattern or a run of one symbol, which looks the
same at many lags. `t0=met.marker_place(rx)` puts the marker on the first
stretch that can fix an alignment, or answers -1 when there is none.

A meter saved with `get_state()` keeps its counts and its alignment, and not
the truth, which is yours. Call `set_truth()` on the restored one with the same
symbols and it goes on scoring.

If a longer marker over a wider search still refuses, the data is not in the
symbols. Look at the receiver, not at the meter.

```pycon
>>> import numpy as np
>>> from doppler.ber import BerMeter
>>> rng = np.random.default_rng(0)
>>> truth = rng.integers(0, 2, size=1000).astype(np.uint8)
>>> rx = (1.0 - 2.0 * truth).astype(np.complex64)       # clean BPSK, lag 0
>>> met = BerMeter(m=2)
>>> met.set_truth(truth)
>>> met.align(rx, t0=300, n_marker=64, lag_span=8)      # too few lags
0
>>> met.align_refusal
'not_detected'
>>> met.align(rx, t0=300, n_marker=64, lag_span=64)     # the same marker
1

```

**How close the call was** is on the meter. `align_ok` is the answer and
`align_margin_db` how far the peak (`align_stat`, in thresholds) is over the
gate, and `phase` is the rotation it found. `align_runner_db` is how far it is over the next best lag, and
`align_saturated` is 1 where it sat on the edge. A marker that repeats, given as
`period`, is found `align_occurrences` times, and `align_slips` counts the ones
whose phase disagrees: cycle slips. `skipped` counts the symbols left out of the
rate, the marker's own among them.

**A marker with a pattern is outside the stated rate.** The false-alarm rate
holds for a marker that looks random at every other lag, as data and PN codes
do. An alternating preamble agrees with itself two symbols away almost as well
as at the true lag. It can show that a signal is there, but not which repeat
you are looking at.

## The interval is exact — assert on `lo`

`ser()`, `ber()` and `interval()` return a `RateInterval` record with fields
`p_hat`, `lo`, `hi`, `rel`, `conf`, `errors`, `symbols`. The limits are the
**exact** Gamma/chi-square interval for inverse binomial sampling, not a normal
approximation, so they stay honest down to a single error; the quantiles come
from [`detection.det_threshold_noncoherent`][doppler.detection.det_threshold_noncoherent], doppler's own
inverse regularized incomplete gamma, rather than a second numeric kernel.

Two things the fixed-`N` habit gets wrong and this does not: the naive `r/N` is
**biased** (the unbiased estimator is `(r-1)/(N-1)`), and the interval is
asymmetric. **Compare the interval's lower limit `lo` against a spec, never
`p_hat`** — that is the form counting noise cannot flake.

Counts gathered without a meter get the same interval from `ber_confidence`.
No limit is above one, and with no errors the upper limit still holds:

```pycon
>>> from doppler.ber import ber_confidence
>>> r = ber_confidence(errors=0, symbols=10_000)
>>> r.p_hat, r.lo, round(r.hi, 5)
(0.0, 0.0, 0.00046)

```

**A fixed number of trials is the other experiment.** A detection rate, or the
share of runs that locked, has the trials chosen beforehand. Use
[`detection.det_rate_interval`][doppler.detection.det_rate_interval] there:

```pycon
>>> from doppler.detection import det_rate_interval
>>> r = det_rate_interval(successes=97, trials=100)
>>> r.p_hat, round(r.lo, 3), round(r.hi, 3)
(0.97, 0.915, 0.99)

```

## Say it in dB

An error rate twice the theory's says little: near the curve's steep end it is
a fraction of a dB. `ber_loss_db` gives the Es/N0 a receiver loses against the
coherent bound, and `BerMeter.loss` gives the same with its interval,
as a [`BerLoss`][doppler.ber.BerLoss]:

```pycon
>>> from doppler.ber import ber_loss_db
>>> round(ber_loss_db(m=2, esn0_db=7.0, ser=2e-3), 2)
0.83
>>> ber_loss_db(m=2, esn0_db=7.0, ser=0.0)  # no errors: not a loss of 0 dB
nan

```

## When the link locked, and whether it held

A receiver hands out every symbol from the start of tracking, and you choose
which to count. Its lock flags are a guide to how reliable they are, and rise
some time after the symbols are good. For the rate of a settled link, start
where they do. With a receiver that decides the sign from the frame, as
[`AsyncDsssReceiver`](dsss-receivers.md) does, wait for `polarity_known` as
well: before it, every bit may be inverted. `ber_lock_window` takes them all, one row a flag, with the number of rows as
`n_flags`: `at` is where
the last one came up to stay, and `changes` counts any flag moving after that, the
first time at `first_change`. `which` is the flag that came up last. The result
is a [`BerLockWindow`][doppler.ber.BerLockWindow].
A link with `changes` above 0 did not hold, however good its error rate looks.

```pycon
>>> import numpy as np
>>> from doppler.ber import ber_lock_window
>>> flags = np.zeros((2, 5000), np.uint8)
>>> flags[0, 400:] = 1  # timing
>>> flags[1, 900:] = 1  # carrier
>>> w = ber_lock_window(flags, n_flags=2)
>>> w.at, w.changes
(900, 0)

```

Without lock flags, start at `ber_settle_syms()`: the symbols that loops of the
bandwidths you give need to settle. With both, start at the later of the two.
`ber_settle_from()` is that choice for a timing and a carrier flag, and
`ber_lock_symbol()` is where a single flag came up to stay. It answers -1 for a
flag that never did: then there is no settled window to measure.

## The EVM floor is M-dependent

`ber_evm_scatter_floor_db` gives what a
*completely destroyed* constellation reads: `2 - 2 sin(pi/M)/(pi/M)`, i.e.
**−1.4 dB at BPSK, −7.0 at QPSK, −12.9 at 8PSK**. The familiar "a scattered
constellation reads about 0 dB" is the BPSK limit only — at 8PSK a stream with
no carrier recovery at all reads the same −12.9 dB a perfectly healthy 13 dB
link does. **State any fixed EVM threshold against this floor, never against
zero.** Not to be confused with the *noise* floor `-(Es/N0)`.

```pycon
>>> from doppler.ber import ber_evm_scatter_floor_db
>>> [round(ber_evm_scatter_floor_db(m), 2) for m in (2, 4, 8)]
[-1.39, -7.0, -12.92]

```

Its counterpart at the other end is the *noise* floor, and that is not quite
`-(Es/N0)` either. `ber_evm_db` scales its window to unit total power, signal
plus noise, so an ideal stream reads `2 - 2 sqrt(r/(1+r))` with `r = Es/N0`:
`ber_evm_ideal_db`. Measure a receiver's EVM **loss** against it. Measured
against `-(Es/N0)`, a perfect receiver at 5 dB already reads 0.9 dB better than
the reference, and that much real loss would hide.

```pycon
>>> from doppler.ber import ber_evm_ideal_db
>>> [round(ber_evm_ideal_db(e), 2) for e in (20.0, 10.0, 5.0)]
[-20.03, -10.31, -5.91]

```

## The fourth metric needs no truth and still sees a false lock

`BerMeter` scores symbols against truth. `FrameMeter` scores **frames**, and it
is the one metric in the set that survives on a real capture *and* catches the
failure an M-PSK receiver is most prone to.

The other three fail differently, which is why all four are reported together:

| metric                   | needs truth | sees a stable false lock |
| ------------------------ | ----------- | ------------------------ |
| EVM (`ber_evm_db`)       | no          | **no**                   |
| M2M4 (`snr.snr_m2m4_db`) | no          | **no**                   |
| BER / SER (`BerMeter`)   | **yes**     | yes                      |
| **FER (`FrameMeter`)**   | **no**      | **yes**                  |

Under a stable false lock the constellation is stationary, so a self-referenced
EVM and a blind M2M4 both read clean. A CRC-checked frame does not: it either
checks or it does not, and no payload truth is consulted to find out.

Two counting rules carry the meaning, and each fails silently if reversed. A
frame whose sync was never **detected** is an error — score only the frames you
managed to find and the FER *improves* as the receiver gets worse at finding
them. A frame carrying **no** CRC is not an error when its sync was found, or
the number measures the frame format rather than the receiver; pass
`dp_frame_crc_ok()`'s `-1` straight through and that is handled. The two
failure modes stay separately countable through `fer()` and `sync_miss()`,
because "the sync word is too short at this Es/N0" and "the demodulator is
making bit errors" are different repairs.

`FrameMeter` stops on an ERROR target for the same reason `BerMeter` does, and
that is not cosmetic: it hands back `dp_ber_confidence`'s exact interval, which is
the inverse-binomial one. Using it under a fixed-frame-count rule would be the
wrong sampling model.

```pycon
>>> from doppler.ber import FrameMeter
>>> met = FrameMeter(target_errors=4)
>>> for i in range(20):
...     met.add(sync_ok=1, crc=0 if i % 5 == 0 else 1)
>>> met.frames, met.crc_passed, met.errors
(20, 16, 4)
>>> fer = met.fer()
>>> round(fer.p_hat, 3), fer.lo < fer.p_hat < fer.hi
(0.158, True)

```

## A framed signal, end to end

For the frames and their error rate alone, use `FrameReader`: it finds them,
reads their length, checks them and counts, as [Reading Frames](reading-frames.md)
shows. This section is for the **bit error rate beside it**, which needs the
bad frames too.

A receiver on the air has no truth to line up with. It finds each frame from
the bits it knows beforehand, reads the length, and checks the CRC. Measure it
the same way and the frame error rate is the one a user gets.

The example is a CCSDS 415.1-B-1 burst: an alternating run of 128 bits, a
16-bit start word, then a transfer frame of any length with a 16-bit check.
Such a frame can be shorter than 100 bits, so take care over four things:

- **Search for every bit you know**: the run, the start word and the header up
    to its virtual channel, 166 in all.
- **Give the search a `span`** as long as the run, since a run looks like
    itself two bits later ([why](detection.md#a-marker-that-repeats)).
- **Use the symbols from the start of tracking**, before the receiver reports
    `locked` too. A frame there can be good, and its check says whether it is.
- **Never move the frame to make its check pass.** A frame whose check fails
    is an error. Trying other places until one passes would hide it.

```python
import numpy as np

from doppler.ber import BerMeter, FrameMeter
from doppler.ccsds import ccsds415_point
from doppler.detection import SyncFinder
from doppler.wfm import STAGE_CRC16, FrameDesc


def bits(value, n):
    return np.array([value >> i & 1 for i in reversed(range(n))], np.uint8)


RUN = np.array([1, 0] * 64, np.uint8)
START = bits(0xEB90, 16)
HEADER = bits(0x080A81, 22)  # version to virtual channel
KNOWN = np.concatenate([RUN, START, HEADER])


def frame(octets, data=None):
    """A frame of so many octets; without data, its layout alone."""
    d = FrameDesc()
    d.add_field("opening", np.concatenate([RUN, START]))
    d.add_field("header", HEADER)
    d.add_field("length", bits(octets - 1, 10))
    d.add_field("sequence", bits(0, 8))
    if data is None:
        d.add_data("data", 8 * (octets - 7))
    else:
        d.add_field("data", data)
    d.add_derived("check", 16)
    d.add_stage_over(STAGE_CRC16, "header", "check")
    d.build()
    return d


GAP = ccsds415_point().code_only_sym  # 275 symbols of the code alone
LONGEST, BIT_ERROR_RATE = 100, 7.7e-4  # BPSK at 7 dB
rng = np.random.default_rng(415)
finder = SyncFinder(KNOWN)
allowed = finder.max_errors_for(GAP + 144 + 8 * LONGEST, pfa=1e-6)
meter = FrameMeter(target_errors=100)
expected = []
bit_errors = bits_read = flipped = 0

while not meter.enough:
    # One burst through a channel that flips bits, and half the time all.
    octets = int(rng.integers(8, LONGEST + 1))
    data = rng.integers(0, 2, 8 * (octets - 7), dtype=np.uint8)
    sent = np.concatenate([np.zeros(GAP, np.uint8), frame(octets, data).bits()])
    noise = rng.random(sent.size) < BIT_ERROR_RATE
    received = sent ^ noise ^ (rng.random() < 0.5)
    flipped += np.count_nonzero(noise[GAP + 144 :])
    expected.append(1 - (1 - BIT_ERROR_RATE) ** (8 * octets))

    # The receiver's side: only what it knows.
    hit = finder.find(received, allowed, span=RUN.size)
    if not hit.found:
        meter.add(sync_ok=0, crc=0)
        continue
    rx = received[hit.offset :] ^ hit.inverted
    length = int(rx[KNOWN.size :][:10] @ (1 << np.arange(10)[::-1])) + 1
    fits = 8 <= length and 144 + 8 * length <= rx.size
    checks = fits and frame(length).crc_ok(rx[: 144 + 8 * length]) == 1

    # The truth judges the place, and does nothing else.
    meter.add(sync_ok=1, crc=int(checks and hit.offset == GAP))

    # Bit errors, read where the frame was found. A missing bit is an error.
    want = sent[GAP + 144 :]
    got = rx[144:][: want.size]
    bit_errors += want.size - np.count_nonzero(got == want[: got.size])
    bits_read += want.size

ber = BerMeter(m=2).interval(bit_errors, bits_read)
assert bit_errors == flipped  # every flip counted, and nothing else

rate = meter.fer()
assert meter.sync_detected == meter.frames  # none missed
assert rate.lo < np.mean(expected) < rate.hi
```

The two ways to lose a frame stay apart: `meter.sync_miss()` is the frames
never found, and `meter.fer()` is those and the ones that failed their check.

**Quote the bit error rate with the frame error rate.** `ber` is counted where
each frame was found, never at a place chosen for the fewest errors. A frame
that was not found has no bits to count, so only `meter` shows that it was
lost.

**State the false-frame rate for the whole search.** `pfa=1e-6` covers every
offset in both polarities, for random bits. The run's own repeats are a second
rate, predicted at 2 in ten billion for these 166 bits at 4 dB. The check is
a further 1 in 65,536 on top, but it is not a reason to loosen the search.

On a real capture, drop the last comparison: everything else needs no truth.
Contributors measuring a receiver inside doppler start from
[Framed records](../dev/contributing/measuring-a-receiver.md#framed-records).
