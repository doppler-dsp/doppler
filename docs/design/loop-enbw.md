---
description: "The noise bandwidth a tracking loop delivers: the formula for a known gain and delay, the multisine for a driven linear loop, and the twin loop for a loop under noise"
---

# The noise bandwidth a loop delivers

A loop's `bn` is a promise: the one-sided noise bandwidth, as a fraction of
the symbol rate, that its gains are derived from
([loop-filter.md](loop-filter.md)). What the loop delivers is another number,
for three reasons that stack:

1. **The discrete loop is a little wider** than the continuous loop `bn`
    describes, by a known law.
1. **The detector's slope `K` and the loop's delay** change the open-loop gain,
    so a detector at `K = 0.8` of nominal runs a narrower loop.
1. **Under noise a detector is not one slope.** The strobe sits at the
    jitter's spread across the S-curve, so what the loop does is set by the
    curve averaged over that spread, and, where the curve is not straight,
    not by any single gain.

This page states what the library gives to measure each one, which to use
when, their conventions, and the evidence behind the numbers. The dated runs
are in the [measurement record](loop-enbw-measurements.md).

## Which to use

| You have                                                         | Use                                                                                                 | It measures                                                            |
| ---------------------------------------------------------------- | --------------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------- |
| a loop whose gain `K` and delay you know, or want to choose      | `dp_loop_filter_delivered_bandwidth(bn, zeta, k, delay)`, or `LoopFilter.noise_bandwidth(k, delay)` | the exact `Bn` of the linear discrete loop; no measurement             |
| a linear loop you can drive with a timing modulation             | `dp_loop_bn()` with `dp_loop_multisine()`                                                           | `Bn` from the loop's measured transfer function                        |
| a loop under noise, whose detector is not linear over the jitter | `dp_loop_bn_twin()`                                                                                 | `Bn` from the timing difference of a noisy loop and its noiseless twin |

All three return the **one-sided** noise bandwidth in cycles per symbol (per
update, for the formula): the integral of `|H(f)|^2` over `f` from 0 to 1/2,
the convention of a loop's own `bn`. A loop that delivers its `bn` returns a
number a little above it (below).

## The formula: a known gain and delay

`dp_loop_filter_delivered_bandwidth(bn, zeta, k, delay)` integrates the
discrete loop's own transfer function. With `u = exp(-j 2 pi f)`, the filter's
gains `kp` and `ki`, a detector of slope `k` and a delay of `delay` updates
between the oscillator and the detector,

```text
L(u) = k u^(1 + delay) [kp (1 - u) + ki] / (1 - u)^2,   H = L / (1 + L)
Bn   = integral of |H(f)|^2 over f in [0, 1/2]
```

It takes `bn` normalized to the update rate (a loop updating once per symbol:
the symbol rate) and returns cycles per update. `LoopFilter.noise_bandwidth()`
reads the object's own `bn`, `zeta` and `t` and answers in `bn`'s units. A
fractional `delay` enters as the phase factor `u^delay` (magnitude 1); it is
the loop's response to a half-update delay, not a simulable one. The code's
own delay, for RateSync, is `delay = 0` in this convention: the error at one
strobe controls the next symbol's outputs.

| Claim                                                                                     | Number                                                                | Printed by                              |
| ----------------------------------------------------------------------------------------- | --------------------------------------------------------------------- | --------------------------------------- |
| At `k = 1`, `delay = 0` it exceeds `bn` by the fraction `16 zeta^2 / (4 zeta^2 + 1)^2 bn` | `1.00444 bn` at `bn` 0.005, zeta 0.707                                | `validate_loop_filter_noise_bw --check` |
| It equals the loop's impulse response (Parseval)                                          | within 1e-4 at `k` 1, 0.8, 0.5; `delay` 0, 1, 2; two `zeta`; two `bn` | `test_loop_filter_core`                 |
| A half-gain loop at zeta 0.707 is `(2k + 1) / 3 bn` (the continuous closed form)          | within 3% at `k = 0.5`                                                | `test_loop_filter_core`                 |
| At `k = 0.8`, `delay` 0, 1: exact `Bn`                                                    | `0.004348`, `0.004406` (bn 0.005)                                     | `validate_loop_enbw --kat`              |

Its test is shown to fail when `k` is dropped, when the delay is dropped,
when `u^(1 + delay)` is taken as `u^delay`, and when the factor 1/2 of the
one-sided integral is dropped (each sabotage red).

## The multisine: a driven linear loop

`dp_loop_bn()` drives the loop with `dp_loop_multisine()`, a timing
modulation periodic in `L` with energy at every bin 1 to `L/2` and Schroeder
phases, reads the tracked timing in `records` independent records, and
averages the complex ratio `H = Y / X` per bin:

```text
|H_k|^2 = | mean_s H_s,k |^2 - var_s (H_s,k) / S
Bn T    = (1/L) [ 1/2 + sum_{k=1}^{L/2-1} |H_k|^2 + 1/2 |H_{L/2}|^2 ]
```

The second line is the trapezoid on bins 0 to `L/2` with `H(0) = 1` known (a
type-2 loop). The interval is a leave-one-record-out jackknife, `t` on
`records - 1`. It reads nothing of the loop: any loop that can be driven and
read goes through the same arrays. Its limits: the loop must be linear at the
drive's amplitude (measure at `A` and `2A`), `L` at least `10 / bn`, and the
first `10 / bn` samples of a record are discarded. Its test is a known
canonical loop: `test_loop_bn`.

A loop whose detector is not linear over its jitter fails the linearity
check. It is what the twin loop is for.

## The twin loop: a loop under noise

`dp_loop_bn_twin()` takes the timing difference `d = tau_noisy - tau_clean`
of two identical loops, seeded identically (true timing and rate,
acquisition off) on the same data, one with noise and one without. The data
pattern's jitter is common to both and cancels. A linear loop has `H(0) = 1`,
so the density of `d` at `f = 0` is `S_d(0) = S_w / K^2` (`S_w` the detector
noise, `K` the gain) and the variance is `var(d) = (S_w / K^2) 2 Bn T`:

```text
Bn T = var(d) / (2 S_d(0))
```

**No gain is in it.** It is a property of `d`'s spectrum alone, the
noise-bandwidth definition, so it reads what the loop does, linear or not.
`S_d(0)` is the **two-sided** density at `f = 0` per symbol, the long-run
variance `sum_k gamma(k)`, by batch means: per record, `b` times the sample
variance of the means of its `n / b` batches (the batch-mean average
removed, divisor `batches - 1`). With the one-sided density the 1/2 would
drop out. `var(d)` is about the record mean, divisor `n - 1`. The interval
is a leave-one-record-out jackknife of the ratio.

Given the open pair too (the detector output of the noisy minus the noiseless
loop, both **open**, so the loop does not move), the same batch means give
`S_w(0)` and `k_pair = sqrt(S_w(0) / S_d(0))`, the loop's small-signal gain
averaged as the loop sees it.

| Claim                                                                                                                                | Number                                                                                                                                                     | Printed by                                                                                            |
| ------------------------------------------------------------------------------------------------------------------------------------ | ---------------------------------------------------------------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------- |
| On a known loop (the real filter, no detector, `K = 0.8`, white and MA(1) input, delay 0 and 1) the estimate recovers the exact `Bn` | 3 of 4 cases inside the 95% interval; the fourth (MA(1), delay 0) misses by 1.3 half-widths                                                                | `validate_loop_enbw --kat`                                                                            |
| The largest \`                                                                                                                       | S_d - truth                                                                                                                                                | / truth`at the headline batch (80 /`bn\`) over those cases                                            |
| The estimator's own bias against `S_w / K^2`                                                                                         | `S_d` reads +0.6% high at a batch of 80 / `bn` (+1.2% at 40 / `bn`, +4% at 10 / `bn`): `Bn` reads that much low; not corrected (`DP_LOOP_BN_TWIN_BIAS_80`) | `validate_loop_enbw --kat` (the exact expected batch-means value is printed beside each batch length) |
| Two ways to be wrong are caught                                                                                                      | no factor 1/2: `Bn` doubles, outside the interval; `S_w` from `var(w)`: `k_pair` 0.59 against 0.80 on MA(1)                                                | `validate_loop_enbw --kat`; `test_loop_bn_twin` asserts both                                          |

**The plateau flag.** `plateau` is 1 when `|S(b) - S(b/2)|` is at most 2% of
`S(b/2)`: the estimate has stopped moving with the batch length. At a few
percent statistical size the difference's own noise is as large as 2%, so a
0 can be noise-driven. It means *cannot be told resolved*, and the number is
reported as not resolved, not corrected.

**Sizing.** A batch of 40 to 80 / `bn` symbols and about 9,000 batches give a
3% half-width on `Bn` (about 140 s a phase here). The records are `n = 400 / bn` symbols, 10 batches of 80 / `bn` a record.

**What it assumes.** The noisy loop stays near the noiseless one (check
`max |d|` against the detector's linear range), and the detector noise is
white over the loop's band for `k_pair` (the ratio of the density at the loop's
5 `bn` to its value at 0 is printed per cell by the run below).

## The noise bandwidth of the derivative detector, measured

The numbers for the derivative-bank timing detector (RateSync's
`ted="derivative"`) at 4 and 7 dB, per edge phase, are in
[RateSync timing, section 9.2](ratesync-timing.md#92-the-detectors), with the
dated runs in the [measurement record](loop-enbw-measurements.md). The
headline: the delivered `Bn` ranges from 0.61 to 1.02 of `bn` by phase at 4
dB. Where the S-curve is smooth (Gardner; the derivative at front_o 1, 5, 6)
it equals the bandwidth of a linear loop at the jitter-averaged gain; at
front_o 0, 3, 4, 7 it is 0.25 to 0.4 of `bn` lower, with a large nonlinear
residual. The cause is open
([#3562](https://github.com/doppler-dsp/doppler/issues/3562)).

## Reproducing it

The harness is `native/validation/loop_enbw.c`, built by `make build BUILD_TARGET=validate_loop_enbw`. Its modes, each printing the numbers above:

```text
validate_loop_enbw --kat                        the twin chain's known answer
validate_loop_enbw --twin <0|1> <dB> <front_o>  one twin-loop cell (1 = Gardner)
validate_loop_enbw --keff <0|1> <dB> <front_o> <S_w> <sigma>
                                                one K_eff cell, sized from S_w, sigma
validate_loop_enbw --phases                     per-phase jitter and the verdict
validate_loop_enbw --jitter                     the closed-loop jitter rows
validate_loop_enbw --analytic | --pilot | --rates | --probe | --diag
                                                the earlier stages (record)
```

## The C API and the gaps

`dp_loop_bn_twin()` and `dp_loop_bn()` have no Python binding yet: the
declaration jm needs (a records x n array with scalar companions, an optional
array, a returned record) is
[just-makeit#3037](https://github.com/just-buildit/just-makeit/issues/3037),
and
[doppler#3563](https://github.com/doppler-dsp/doppler/issues/3563) owns the
Python face. `LoopFilter.noise_bandwidth()` is bound.
