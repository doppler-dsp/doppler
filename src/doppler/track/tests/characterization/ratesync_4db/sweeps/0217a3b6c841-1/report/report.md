# RateSync's timing at Es/N0 4 dB

## Result

**The 0.0159 symbol claim is not met** at Es/N0 4 dB. Derivative detector: rms 0.01616 symbol over 300 signals, one-sided 95% bounds 0.01604 to 0.01629; verdict **UNDECIDED**, against the provisional timing reference, B 0.000318. **Both bounds are above 0.0159.** The verdict is UNDECIDED rather than FAIL only because of B: the lower bound less B is 0.01572.

Gardner on the same signals at the same `bn`: rms 0.04168 symbol (no verdict).

| detector | rms, symbols | decision-error loss, dB (95%) | held | slips | outputs out of tracking | latest valid, inputs (limit) |
| --- | --- | --- | --- | --- | --- | --- |
| derivative | 0.01616 | 0.0469 (0.0438 to 0.0504) | 300 of 300 | 0 | 0 | 10387 (32227) |
| gardner | 0.04168 | 0.1730 (0.1700 to 0.1765) | 300 of 300 | 0 | 0 | 10385 (32227) |

Random data only; unchanging symbols are an open limit. Timing is scored after the planned settling time, not proven settled. A count of no slips can't see what the record doesn't hold (below). The loss has no limit.

_The Result section was added after the counted result was seen. It only restates `runs.csv` and `verdict.csv`; the tables, labels and figure below are made as they were at the sweep's commit._

**Read these first.**

- Every verdict against 0.0159 symbol is **against the provisional timing
    reference**.
- Every 4 dB result is for **random data only, and unchanging symbols are an
    open limit**.
- Timing is scored **after the planned settling time; not proven settled**.
- "No slips" says the symbols' recorded places step by one from the first
    valid output. It can't see what the record doesn't hold: a first valid
    place more than half a symbol out starts the count on the wrong symbol
    (the end of each run is checked against its data for that), and a place is
    only as good as the readout.
- The derivative ("ML") detector is **not certified**, and nothing here says
    it is at 4 dB. **No claim is made about its loop bandwidth**
    ([#3525](https://github.com/doppler-dsp/doppler/issues/3525)): it is
    compared with Gardner only at the same `bn` setting.

300 signals of 180000 symbols, each run once a detector, on commit `0217a3b6c841` (x86_64, cc (Ubuntu 15.2.0-16ubuntu1) 15.2.0). Averaged rectangle, 8 samples a symbol, `m` 8, `bn` 0.005, clock error uniform within +-1 ppm, started by the estimator.

## Failed runs

None of the 600 runs failed.

## Timing verdict (derivative)

**UNDECIDED**, against the provisional timing reference: rms 0.01616 symbol over 300 signals, offset included, one-sided 95% bounds 0.01604 to 0.01629; B 0.000318, limit 0.0159. PASS is upper + B <= limit, FAIL is lower - B > limit. Symbols whose readout isn't held: 0.

## Timing error per signal, symbols rms

Gardner has no verdict; it is on the same signals at the same `bn`.

| detector | least | median | most | signals over the limit |
| --- | --- | --- | --- | --- |
| derivative | 0.01295 | 0.01612 | 0.02053 | 189 of 300 |
| gardner | 0.03880 | 0.04162 | 0.04423 | 300 of 300 |

![per-signal rms](rms.png)

## Start, slips and lock

| detector | held | slips | outputs out of tracking | symbols missing | latest valid, inputs (limit) | level at 4 dB |
| --- | --- | --- | --- | --- | --- | --- |
| derivative | 300 of 300 | 0 | 0 | 0 | 10387 (32227) | 300 of 300 |
| gardner | 300 of 300 | 0 | 0 | 0 | 10385 (32227) | 300 of 300 |

(What a count of no slips can't see is said at the top.)

## Decision-error loss

No limit. Errors are counted by the error instrument (`dp_ber_measure()`), which aligns by correlation. The loss is the Es/N0 delivered at the scored symbols, as the level check measured it, less the Es/N0 an ideal coherent BPSK receiver needs for the same error rate; the interval is the error count's, 95% two-sided, and takes the errors as independent.

| detector | errors / symbols | error rate | delivered Es/N0, dB | loss, dB | interval, dB |
| --- | --- | --- | --- | --- | --- |
| derivative | 690817 / 53558908 | 0.01290 | 3.9998 | 0.0469 | 0.0438 to 0.0504 |
| gardner | 750113 / 53557709 | 0.01401 | 3.9998 | 0.1730 | 0.1700 to 0.1765 |

## Observation

Seen in the figure, not claimed: the derivative's per-signal rms spreads
widest near 0 ppm (about 0.013 to 0.021) and narrows toward +-1 ppm;
Gardner's doesn't. Cause not established
([#3530](https://github.com/doppler-dsp/doppler/issues/3530)).

## The start threshold

Each run starts from the built-in estimator: 128-symbol attempts until an
estimate's quality is 0.100306 or more. Its model-only false-start rate is
1.0116 alpha_d by importance sampling (seed 0x15A10003, 95% CI 1.0043 to
1.0189); the [#3371](https://github.com/doppler-dsp/doppler/issues/3371)
noise test has not run. It holds only under these three conditions:

1. 8 samples a symbol, the rectangle pulse and 128 symbols. Any other needs
    its own threshold.
2. The noise at RateSync's input is white circular complex Gaussian. Here it
    is added after the front end's average and decimation.
3. alpha_d is a false-start probability per 128-symbol block, not per run.

## Finding: the jitter limit alone can't see a loop that is too slow

In development, with the derivative detector's scale halved (a sabotage, not
a configuration), the loop gain halved and the jitter fell: the short check's
rms went from 0.01581 to 0.01306 symbol and its verdict from UNDECIDED to
PASS. Doubled, it rose to 0.02146 and failed. A limit on jitter rewards a
narrower loop, and the delivered bandwidth isn't measured
([#3525](https://github.com/doppler-dsp/doppler/issues/3525)). The halved
scale is caught by `test_derivative_scale_is_the_tables` and
`test_derivative_settles_reduced`, not by these runs. A jitter limit needs a
bandwidth or settling partner.

## What runs where

The C harness (`native/validation/timing_loop_noise.c`) judges every run.
`ctest` runs its short check and the four C tests of its parts on every pull
request. Under ThreadSanitizer only the four C tests run: the short check is
labelled `sweep`, which sanitizer runs skip. RateSync's start from the
estimator runs under ThreadSanitizer in
`test_derivative_started_by_the_estimator` and `test_lifecycle`. The 300
signals run only on purpose, `make validate-ratesync-4db-sweep`; this report
is made from their saved folder.
