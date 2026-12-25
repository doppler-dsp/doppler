---
description: "Measure a BER, SER or FER you can defend: stop on errors, detect the alignment, assert on the interval's lower limit, and read EVM against the right floor."
---

# Measuring an Error Rate

[`doppler.ber`][doppler.ber] is the **instrument** for an error rate. An error rate
is a measurement, and like any measurement it can be confidently wrong — this
module owns the three things that make it defensible, so no caller has to
re-derive them:

1. **Is the window SETTLED?** — `ber_settle_syms` and
    `ber_settle_from`.
1. **Have enough ERRORS been counted?** — `BerMeter` stops on
    an error target, not a symbol count.
1. **Does the answer make sense?** — `ber_evm_db`,
    `ber_evm_scatter_floor_db`, `ber_evm_ideal_db` and
    `ber_theory_ser` cross-check it against measurements
    that cannot fail the same way.

See the worked example in the gallery:
[Measuring an Error Rate, Defensibly](../gallery/ber-awgn.md).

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

### When `align()` refuses

A refusal is a result: these symbols do not show where they sit in the truth.
It never means "use the nearest lag". `align_refusal` names the check that
failed:

| `align_refusal`  | what it means                                | what to do                                                              |
| ---------------- | -------------------------------------------- | ----------------------------------------------------------------------- |
| `"too_short"`    | too little to judge a peak by                | more symbols, a marker of 8 or more, or a wider `lag_span`              |
| `"not_detected"` | the peak does not clear the false-alarm gate | a longer marker, or a wider search: the table above says which you need |
| `"at_edge"`      | the peak is on the edge of the search        | a wider `lag_span`: the true lag may be outside it                      |
| `"ambiguous"`    | another lag is nearly as good                | a marker that does not repeat itself: `marker_place()` finds one        |

Data often opens with an idle pattern or a run of one symbol, which looks the
same at many lags. `t0=met.marker_place(rx)` puts the marker on the first
stretch that can fix an alignment, or answers -1 when there is none.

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

**A marker with a pattern is outside the stated rate.** The false-alarm rate
holds for a marker that looks random at every other lag, as data and PN codes
do. An alternating preamble agrees with itself two symbols away almost as well
as at the true lag. It can show that a signal is there, but not which repeat
you are looking at.

## The interval is exact — assert on `lo`

`ser()`, `ber()` and `interval()` return a `BerInterval` record with fields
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
coherent bound, and `BerMeter.loss` gives the same with its interval:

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
where they do. `ber_lock_window` takes them all, one row a flag: `at` is where
the last one came up to stay, and `changes` counts any flag moving after that.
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


GAP, LONGEST, BIT_ERROR_RATE = 275, 100, 7.7e-4  # BPSK at 7 dB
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
