---
description: "the record behind RateSync's timing design page: the runs and comparisons its sections rest on"
---

# RateSync timing — the measurement record

The dated record behind [RateSync's timing design page](ratesync-timing.md),
under the same section numbers.

## 9.2 The derivative detector against Gardner, on random data (2026-12-01 UTC)

**What it is.** A throwaway local prototype, phase 1's exploratory run: it
answers why the derivative detector is worth building. It isn't committed,
and it certifies nothing.

**How it was run.**

- The code: #3491 at `7df339976`, with no library change; the detector
    option from a local, unpushed commit (`bda855d14`) on the machine that
    ran it; the sweep, another local change on top of it, in
    `timing_loop_noise`.
- The signal: random BPSK on the rectangle at 8 samples a symbol.
- The loop: RateSync at `m` 8 and nominal `bn` 0.005, Gardner and the
    derivative detector on the same data and noise, both started aligned.
- 8 runs of 100,000 symbols a point; the first `20 / bn` symbols are left
    out; the variance is taken about each run's own mean.
- The command: `validate_timing_loop_noise --sweep-ml 0.005`, where
    `--sweep-ml` is the local option that writes the CSV. The code stays
    local.
- The data, harness and plot script, by SHA-256: `var_bn005.csv`
    94ec04782f01130c81ff116fe646b996f6f3a47eac08cf375c157c196f15954d,
    `var_harness_local.c`
    ce1061b8af29bd6a129b0389de82263dd408fd04d5e9e35b82a5d91fc7ce8632,
    `plot_var.py`
    8c8d4f6f4ffeeca201c92d1ee039debf6a4826e946d910a9c8e60c68ff6a6f95.
- The machine and compiler: aarch64 Linux, GCC 15.2.0, Release; the
    validator's own options are
    `-O3 -funroll-loops -fno-fast-math -ffp-contract=off`.
- The start: both detectors start at a transmit timing offset `tau` of
    0.25, which `find_lock` chose: of the 8 whole-sample offsets it tries,
    it is where the noiseless output is largest (mean |symbol| 1.000000).
    Each point uses `seed_of(20)` to `seed_of(27)` for both detectors.

**How each figure is computed.**

- Each variance in the table is the mean of the 8 runs' variances. In a
    run, the timing error is taken from that run's mean over its first
    2,000 scored symbols, wrapped to +-0.5, and its variance is taken
    about its own mean.
- Each dB difference is the mean, over the 8 paired runs, of
    10·log10(Gardner's variance / the derivative's). Its +- is one
    standard error: the sample standard deviation of those 8 differences
    over √8. Being a mean of per-run dB values, it isn't exactly 10·log10 of
    the two variance columns; here they differ by 0.01 dB or less.
- A run counts as a slip if its timing error's largest distance from its
    first-2,000 mean, before wrapping, is 0.5 symbol or more.
- Both means are over the scored symbols, after the first `20 / bn` =
    4,000 are left out.

**What it found.** Timing variance in symbols², and how far the
derivative's is below Gardner's, with one standard error:

| Es/N0 (dB) | Gardner  | derivative | derivative below Gardner (dB) |
| ---------- | -------- | ---------- | ----------------------------- |
| 0          | 1.025e-2 | 7.342e-4   | not used: Gardner slipped 7/8 |
| 2          | 3.950e-3 | 3.923e-4   | +10.03 +- 0.06                |
| 4          | 1.952e-3 | 2.305e-4   | +9.28 +- 0.07                 |
| 6          | 1.067e-3 | 1.459e-4   | +8.64 +- 0.06                 |
| 8          | 6.182e-4 | 9.877e-5   | +7.96 +- 0.06                 |
| 10         | 3.704e-4 | 7.128e-5   | +7.16 +- 0.06                 |
| 12         | 2.265e-4 | 5.396e-5   | +6.23 +- 0.06                 |
| 14         | 1.403e-4 | 4.211e-5   | +5.23 +- 0.10                 |
| 16         | 8.758e-5 | 3.447e-5   | +4.06 +- 0.11                 |
| 18         | 5.493e-5 | 2.907e-5   | +2.77 +- 0.10                 |
| 20         | 3.455e-5 | 2.581e-5   | +1.27 +- 0.11                 |
| 22         | 2.178e-5 | 2.457e-5   | -0.52 +- 0.10                 |
| 24         | 1.373e-5 | 2.344e-5   | -2.32 +- 0.10                 |
| 26         | 8.668e-6 | 2.301e-5   | -4.24 +- 0.10                 |
| 28         | 5.471e-6 | 2.313e-5   | -6.26 +- 0.10                 |
| 30         | 3.455e-6 | 2.282e-5   | -8.20 +- 0.09                 |

The derivative detector didn't slip at any level; Gardner didn't slip from
2 dB up. The derivative's variance levels off near 2.3e-5 symbol². It is
lower than Gardner's at every step from 2 to 20 dB and higher from 22 to
30 dB; 0 dB isn't compared, because Gardner slipped there.

**Its limits.**

- The variance is about each run's mean, so a steady offset isn't in it.
- Neither loop's delivered bandwidth was measured: the comparison is at
    the same `bn` setting, not at the same delivered bandwidth.
- It tests tracking only: both loops start aligned, so nothing here is
    about start-up.
- One plan: the rectangle at a whole number of samples a symbol, edges on
    the sample boundaries, `m` 8.
- No clock error (rate 1) and unit amplitude; no estimator, code-only
    stretch, carrier, AGC or receiver.
- The signal and noise come from the shared `dp_tx_test.h` and
    `dp_rng_test.h`. The timing error is measured by `timing_loop_noise`'s
    own code, not by a shared helper. The sweep doesn't run that harness's
    checks and has no known bad case. The harness's normal `--check`, on
    Gardner, passed on the same build; it doesn't check the derivative
    detector or the sweep.

## 9.2 The test point against the loop inside AsyncDsssReceiver (2026-12-01 UTC)

**These results don't cover AsyncDsssReceiver.** Its timing loop always
uses Gardner and can't run the derivative detector today. The standalone
setup below is the one the derivative detector's tests use; it tests that
setup, and nothing here certifies it or the receiver. Read from the code at
#3491's head `5da1ea982`; a later receiver plan connects the two.

| item                         | standalone test point                                                                                   | inside AsyncDsssReceiver (through MpskReceiver)                                                                                                                                                                                        |                      |
| ---------------------------- | ------------------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | -------------------- |
| detector                     | `RATESYNC_TED_DERIVATIVE` (`ratesync_core.h:144`)                                                       | `RATESYNC_TED_GARDNER`, fixed at the loop's init and at every step (`mpsk_receiver_core.c:422-424`, `:549-551`); MpskReceiver's create takes no detector                                                                               | different            |
| what the detector reads      | the strobe, its derivative bank's output and `cu` (`ratesync_loop_take_pair`)                           | the front end passes NULL for the pair (`mpsk_receiver_core.h:597-600`) and `ratesync_loop_take_output` passes `dy = 0`, `cu = 0` (`ratesync_core.h:1054-1057`)                                                                        | different            |
| pulse and arms               | the rectangle on the symbol-scaled optimum arms, `RC_ARM_SYMBOL`; the slope from the converter's tables | the rectangle through `dp_ddc_create_matched`, on sampled arms (`ddc_core.c:78-82`); Gardner's slope (`async_dsss_receiver_core.c:657-658`)                                                                                            | different            |
| before the loop              | the stream straight into the matched filter                                                             | carrier wipe-off, the despreader's partials (default 4 a code period), a RateConverter up to `sps` times the symbol rate, then MpskReceiver's Ddc (`async_dsss_receiver_core.c:585-586`, `:631-632`, `:1283-1296`)                     | different            |
| `sps`, `m`                   | 8, 8                                                                                                    | `sps` 8 at the 415 defaults (`ccsds_415.h:197`); `m` derived, 8 at `sps` 8 or more (`async_dsss_receiver_core.c:71-73`)                                                                                                                | same at the defaults |
| `bn`, damping, normalization | 0.005, 0.707, a symbol an update                                                                        | `ASYNC_DSSS_RX_DEMOD_BN_TIMING` 0.005, `ASYNC_DSSS_RX_DEMOD_ZETA` 0.707 (`async_dsss_receiver_core.h:453-456`), the same loop init                                                                                                     | same                 |
| level                        | unit symbol amplitude; RateSync has no AGC                                                              | an AGC in the cascade, `bn` 0.05 x 0.005 (`mpsk_receiver_core.c:443-447`), leveling signal plus noise                                                                                                                                  | different            |
| start-up                     | RateSync's estimator, 128 symbols, seeds the loop                                                       | no acquisition and no seed: the loop starts from reset, tracking, after its fill; the chain is rebuilt at reset, a seed, the refine hand-over and `configure_chain_raw` (`async_dsss_receiver_core.c:2044`, `:2221`, `:2702`, `:2970`) | different            |
| lock                         | `avgs` 133, threshold 0.311, `n_up` 2, `n_down` 6                                                       | the same defaults, not reconfigured                                                                                                                                                                                                    | same                 |
| lifecycle and presence       | acquiring, tracking, coasting                                                                           | acquisition off, so always tracking; the lock is reported only                                                                                                                                                                         | not used             |
| other                        | none                                                                                                    | the carrier loop (`bn` 0.01) acts on every strobe; the loop filter's telemetry is attached                                                                                                                                             | receiver only        |

**Not found in the code:** the number of partials a symbol at the 415
point (no constant gives it; about 4.2 is an outside estimate, not from the
code), and the AGC's effect on the timing loop's gain at 4 dB.

The pieces a later plan would use exist but aren't connected:
`dp_ddc_execute_ctrl_push_pair` and `dp_ddcr_execute_ctrl_push_pair`
(`ddc_core.h:542`, `ddcr_core.h:585`), and `dp_mpsk_rx_loops_init`'s
detector argument (`mpsk_rx_loops.h:478`).
