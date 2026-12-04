---
description: "The record behind the noise-bandwidth page: the runs, their commits and numbers, in the order they happened, defects and reruns included"
---

# The noise bandwidth a loop delivers: the measurement record

The dated record behind [the noise-bandwidth page](loop-enbw.md). The page
states what is; this one says how each number was got, including what went
wrong. Everything is `native/validation/loop_enbw.c` on #3491 unless it says
otherwise, built with `make build BUILD_TARGET=validate_loop_enbw`, run on
x86_64 Linux (WSL2), GCC, Release, at `nice 10`. Each run is one iteration:
its rule was written before it ran, and a result was reported, not
re-tuned. A rerun is listed as one, with its cause.

## 1. The step-response routes failed (2026-11)

Two step-response measurements of the derivative loop's bandwidth, and
`timing_loop_noise`'s bandwidth check, failed their own tests
([#3525](https://github.com/doppler-dsp/doppler/issues/3525)). That is why
the bandwidth is measured here by routes that do not need a step to settle:
the multisine (`dp_loop_bn`, commit `35b6142c2`), the open-loop S-curve gain,
and the twin loop.

## 2. The open-loop S-curve route (2026-12-04)

The plan: measure the detector's slope `K` by sliding the strobe through the
eye in an open loop (bn 0, seeded at the true timing and rate, acquisition
off), then `Bn = Bn(K, d)` exactly from the discrete loop.

- **The channel's constant rate** (`--rates`, commit `fce0ede46`): realized
    over requested within 1e-6 from +-100 to +-10,000 ppm. It failed the 1e-3
    rule at +-1 ppm (ratios 1.002575, 1.002809), resolution-limited by the
    interpolation ripple (8e-5 symbol rms) over a drift of 2 samples; not
    rerun, and nothing below 100 ppm is swept.
- **The probe** (`--probe`): `bn = 0` is legal (`kp = ki = 0`, loop open:
    `max |ctrl - ctrl_0| = 0`); `ctrl_rate_max` 4 against `term_rate` 1, so a
    command of +-10,000 ppm is 0.253 of the limit. The derivative's -10,000 ppm
    did not run (the stream's slack at a clock 1% slow, the
    [#3559](https://github.com/doppler-dsp/doppler/issues/3559) family); the
    fast pair is +-5,000 ppm.
- **The pilot** (`--pilot`) **was defective**: its K(0.02) reference was NaN
    at 1/64-symbol bins, so the window rule kept its default. Declared
    defective, the rule corrected (OLS on the raw samples, refusing loudly with
    no reference, self-tested) and the pilot rerun once.
- **Step 0** (`--analytic`): the Gardner S-curve matches the analytic one
    (the tables' arm-average); the derivative has a spike in the S-curve
    within |tau| < 0.02 (K about 1 inside, 0.75 outside) that the tables'
    arm-average does not show: filed as
    [#3561](https://github.com/doppler-dsp/doppler/issues/3561) and
    [#3562](https://github.com/doppler-dsp/doppler/issues/3562).

## 3. The closed-loop jitter, and its dependence on the edge phase

- **Jitter v1** (`--jitter`, `49a9b3af4`'s predecessors): the derivative at
    4 dB read 0.0177 against the counted sweep's 0.01616.
- **The reconciliation** (commit `557f22ebe`): the counted sweep's configuration
    through this harness reproduces its 12 saved per-run rms with worst
    difference 0. One factor at a time from it (clock to 0, seeded start,
    12,000-symbol records, pad `k mod 8`): none resolved alone; all four
    together +0.0017 +- 0.0011. Attribution not resolved at the affordable size.
- **Jitter v2** (`49a9b3af4`): 128 records a row with pad and `front_o` both
    drawn (all 64 positions twice): the derivative at 4 dB 0.0158 (per-record
    rms) / 0.01635 (pooled), now inside the counted value. By `front_o`: 0.01799
    0.01612 0.01768 0.02118 0.01621 0.01311 0.01277 0.01436 (pad: no structure);
    clean: 0.00460 0.00527 0.01088 0.00466 0.00269 0.00110 0.00117 0.00265, a
    tenfold range. Gardner shows none.
- **The per-column statistics and the finer phase** (`1edfca2d2`,
    `--phases`): the `front_o` effect on the derivative at 4 dB, max - min
    0.0083, bootstrap 95% [0.0071, 0.0095], one-way ANOVA F(7, 120) = 35.8, p =
    1.5e-26; pad as the control p = 0.97; correlation across pads 0.80. The
    finer grid (front 128/16, 16 phases) FAILS the V4 check: its even phases do
    not reproduce the 64/8 columns, so 128/16 is a different front end
    (a different averaging length), reported beside and never merged. Odd phases
    sit off the interpolation of their even neighbours in 2 of 8 (4 dB) and 3 of
    8 (clean).
- **The worst-phase verdict** (rule written before the run: PASS if every
    phase's family-wise upper bound plus `B = 3.18e-4` is under 0.0159, FAIL if
    any lower bound minus `B` is over it; the MVP's own pooled rms, Bonferroni
    `t`): FAIL at the grid points. 64/8: `front_o` 2 and 3 fail (0.01768
    [0.0169, 0.0184], 0.02118 [0.0191, 0.0231]); 128/16 fails independently
    (worst `front_o` 12, 0.02054). The maximum between grid points is not
    covered. The MVP's phase-average, 0.016164 [0.016039, 0.016288], stands as
    the average.

## 4. The twin loop

- **The known-answer test, first run** (commit `14d6e5bb8`, `--kat`): not all
    pass (two white-noise cases missed by about one half-width, one-sided);
    both sabotages red. Cause found: the noise came from a 32-bit xorshift whose
    period (4.3e9) is shorter than the draws (1.3e9 words in 200 records): about
    60 record pairs expected to overlap, so the intervals were too narrow. The
    earlier jitter, phases, pilot and step-0 runs draw their noise and data from
    `dp_awgn` (xoshiro256++) through `indep` and were not affected.

- **The rerun, once, rule unchanged** (commit `abd9d7b91`, `dp_awgn`, one stream
    a record, the exact batch-means expectation printed): 3 of 4 pass (white
    delay 0, 1; MA(1) delay 1); MA(1) delay 0 misses (`Bn` 0.004268 +- 0.000060
    against 0.004348, 1.3 half-widths; `k_pair` 1.1). Carried per the declared
    fallback: a systematic of 1.6% (the largest `|S_d - truth| / truth` at 80 /
    `bn`) in quadrature with every twin interval. The estimator's own bias
    against `S_w / K^2`: +0.6% at 80 / `bn`, +1.2% at 40 / `bn`, +4% at 10 /
    `bn`.

- **The detector run** (commit `842ac7ef9`, `--twin`, logs `rs4db-twin/`): 890
    closed pairs and 80 open pairs a cell, 0 excluded (no slips). `Bn / bn` for
    the derivative at 4 dB by `front_o` 0 to 7: 0.642 0.921 0.848 0.607 0.637
    1.015 1.004 0.770 (+-0.02 to 0.04 combined; the plateau was not reached at 0,
    4, 5, so those three are unresolved), average 0.805; at 7 dB: 0.694 0.896
    0.808 0.533 1.018 1.021 1.010 0.979, average 0.870; Gardner at 4 dB pooled
    0.907 +- 0.031. The pre-declared prediction for the derivative at 4 dB
    (0.83 to 0.93) is refuted on the average. The plateau tolerance (2%) was set
    below its own noise at the 3% size (the four unresolved cells' differences
    are inside their half-widths, signs mixed); the declared rule stands.

- **Checks on the run**: `sqrt(var(d) + clean jitter^2)` reproduces the jitter run
    per `front_o` within 0.003; the detector noise is white at every derivative
    cell (lag 1 -0.01 to -0.06, flat within 1% to 5 `bn`); Gardner's is not
    (lag 1 -0.25), and its route-(b) correction is +0.7%. The 4 -> 7 dB change
    in `Bn` is not explained by the change in `k_pair` at `front_o` 3, 4, 7.

- **A CI-only defect in the twin test** (found on `42ff93bde`'s Ubuntu build,
    fixed after): `test_loop_bn_twin` returned NaN for every case there and passed
    on the author's machine. Cause, reproduced by setting the integrator to NaN:
    `dp_loop_filter_init()` does not touch `integ`, so a loop-filter state on the
    stack started each record from whatever the stack held (zero here, NaN on the
    runner). Fixed at the cause: the state is zero-initialised and `integ = 0`
    set explicitly at the start of every record, in the twin test, in
    `test_loop_bn` (the same pattern) and in the header example; the test now
    asserts the result is finite and has a control that starts the records from a
    NaN integrator and expects the NaN.

## 5. The K_eff stage (commits `f0a3021e2`, `2af333387`, `--keff`)

`K_eff = - mean (s_i p'(e_i))` over +-400 ppm slides (sample-wise, the
derivative on the jitter's kernel density, `h = max (0.25 sd, 0.0005)`),
sized before the run from the twin's `S_w(0)` and jitter, bootstrap 95%. Four
7 dB cells (`front_o` 4 to 7) first failed on the harness' own 2,000-record
cap (they size to about 2,800) and ran once with the cap at 4,000.

| derivative, 4 dB, `front_o` | 0     | 1     | 2     | 3     | 4     | 5     | 6     | 7     |
| --------------------------- | ----- | ----- | ----- | ----- | ----- | ----- | ----- | ----- |
| `K_eff`                     | 0.832 | 0.875 | 0.875 | 0.817 | 0.984 | 1.017 | 1.018 | 1.002 |
| `Bn(K_eff) / bn`            | 0.891 | 0.920 | 0.920 | 0.881 | 0.993 | 1.016 | 1.017 | 1.006 |
| twin `Bn / bn`              | 0.642 | 0.920 | 0.847 | 0.607 | 0.636 | 1.015 | 1.004 | 0.770 |
| `var(u) / var(K_eff j)`     | 0.17  | 0.02  | 0.02  | 0.18  | 0.16  | 0.01  | 0.01  | 0.09  |

At 7 dB the twin is below `Bn(K_eff)` at `front_o` 0, 2, 3 and 7 and agrees at
1, 4, 5, 6. Gardner agrees (0.907 against 0.903). `K_eff` and the MMSE gain
differ by more than the interval at every cell, so the reading uses `K_eff`
only. Alignment (`z0 - m` beyond 0.002) is flagged at 4 dB `front_o` 0, 2, 3
and 7 dB `front_o` 2, not corrected. The loop is not linear at the
jitter-averaged gain at the disagreeing phases; the cause is open
([#3562](https://github.com/doppler-dsp/doppler/issues/3562)), split among the
nonlinear residual, off-eye detector noise and residual pattern terms.

## 6. What was not run

The open-pair detector noise sampled off the eye (a start-offset option in
`rs_run`), the residual `r = d - H * w`, the structure between the 8 phases of
the 64/8 front end (integer starts only), the Python face of `dp_loop_bn_twin`
([#3563](https://github.com/doppler-dsp/doppler/issues/3563)), and any limit
on the delivered bandwidth.
