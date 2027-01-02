/**
 * @file async_dsss_receiver_core.h
 * @brief Composed continuous DSSS receiver: Acquisition -> hand-off ->
 *        carrier refine -> carrier_nda/Dll/RateConverter/
 *        MpskReceiver track, one object.
 *
 * Unlike `DsssReceiver`, which goes straight from an acquisition hit to
 * tracking on the hit's coarse Doppler estimate, this object refines the
 * estimate between the two, closing the low-Es/N0 pull-in gap a coarse-only
 * estimate leaves at large static Doppler offsets. Its design of record is
 * docs/design/async-dsss-receiver.md: the receiver (§1-§4) and its place
 * in an AsyncDsssPool (§5-§9). The despreader, the states and the release under it are
 * docs/design/async-dsss-receiver.md. Its states are the
 * `DP_ASYNC_DSSS_RX_*` values below, also `status().state`:
 *
 *   - **searching** (the start): samples feed the
 *     embedded continuous search (the `Correlator` flavor). A hit is made
 *     into a seed by
 *     `dp_correlator_build_handoff()` and taken through
 *     `dp_async_dsss_receiver_seed()`, and the unconsumed tail of the same
 *     call goes straight on. The refine chain is an LO set to
 *     the hit's Doppler, with no loop (`dp_lo_mix_down()`), feeding a
 *     collection `Dll` whose
 *     `dp_dll_lookback_segments(refine_max_error_db)` windows oversample
 *     each epoch -- the asynchronous data's residual carrier rides a
 *     ~symbol_rate-wide spectrum a single per-epoch dump would alias (see
 *     `refine_max_error_db` on `dp_async_dsss_receiver_create()`). One
 *     estimator reads those dumps, chosen at create:
 *       - the **fine estimate** (`fine_on`: M = 2 and a design that meets its
 *         probability under the cap, dp_async_dsss_receiver_fine_design()):
 *         the dumps' squared sums, given to PolynomialPhaseEstimator at the
 *         end of the dwell;
 *       - else `CarrierAcquisition`, behind a `RateConverter` to its rate.
 *     A receiver with the fine estimate builds and runs neither of those two
 *     (doppler#4006).
 *   - **refining**: samples feed the refine chain until it decides; then the
 *     live tracking chain is built FRESH, from the hand-off's chip phase
 *     advanced by the clock dilation over the refine (not wherever the
 *     refine-stage `Dll` drifted) and the refined Doppler. It starts a whole
 *     number of code periods from the hand-off, at sample `ceil(k * period)`
 *     (the fraction carried in its phase), on the same input sample at any
 *     chunking (doppler#2974).
 *       - With the fine estimate the dwell is a count of code periods, `k` the
 *         fewest that hold it (`refine_dwell_periods`), and it decides when
 *         that many have been fed. The refine runs in blocks of `tsamps` whole
 *         samples, so where the period has a fraction it decides up to `k` of
 *         them short of the start, and waits for it, still refining. Where the
 *         estimate is not above its noise threshold the seed is refused and
 *         the receiver searches again from that sample (doppler#3791).
 *       - Without it, `CarrierAcquisition` decides, ready or giving up, up to
 *         its chain's lag past its own estimate of where it stopped, `k` the
 *         whole periods that hold its blocks. Where it gives up the receiver
 *         tracks the seed's own Doppler.
 *     The receiver keeps its last refine samples in a ring sized at create for
 *     that lag (`refine_hist_cap`), and the start is read from it when it is
 *     behind the call. A start older than the ring holds starts the live chain
 *     at the first whole period the ring still holds, the same at any
 *     chunking. Only `CarrierAcquisition`'s refine can meet that, where its
 *     `Dll` drifts on noise. The ring is held for the receiver's lifetime,
 *     and carried in every blob, a pool member's included.
 *   - **tracking**: the pre-despread carrier loop (`dp_lo_mix_down`/
 *     `dp_carrier_nda_update`) -> `Dll` -> `RateConverter` -> `MpskReceiver`.
 *     The carrier loop is carrier_nda at M = 2. It updates once a code
 *     period on the Dll's despread window sum (`adr_track_period()`): the
 *     look-back's window does not span a data transition, and its M = 2
 *     error `Im(w^2)` removes the data with no sign decision. The error is
 *     divided by the window's signal power (the unit denominator: the
 *     averaged `|w|^2` less the Dll's window noise), and the lock is the
 *     ratio of sums of `I^2 - Q^2` over `I^2 + Q^2` on blocks sized by
 *     det_ratio_lock_len() (docs/design/async-dsss-receiver.md, "The
 *     loop's lock statistic"). It removes the coupled Doppler (offset and
 *     500 Hz/s ramp) before despreading, so `MpskReceiver` is left a small
 *     residual. A pure PLL: no FLL.
 *   - **lost**: the emitter is gone. Without `reacquire`, entered from
 *     tracking when BOTH lock flags have been down, without a break, for
 *     longer than `fade_hold_s` (docs/design/async-dsss-receiver.md §10,
 *     §11.2); the loops stop and samples are discarded until `reset()`.
 *     `fade_hold_s = 0` (the default) never enters
 *     it. With `reacquire` the release is symbol lock alone and returns the
 *     receiver to searching instead, so it never reads lost
 *     (docs/design/async-dsss-receiver.md §10). While the hold time
 *     runs the
 *     loops HOLD rather than run on noise: the carrier the rate it had with
 *     both flags up, the code the rate that carrier gives it, or with
 *     `carrier_freq_hz` 0 the rate its own loop had with both flags up
 *     (dp_dll_set_coast(); docs/design/async-dsss-receiver.md §10;
 *     docs/design/async-dsss-receiver-measurements.md §12.19, doppler#1271),
 *     so a departed emitter's receiver stands where the emitter left it, and
 *     neither sweeps onto a neighbour's code nor restarts its release clock on
 *     one it followed. One flag down is a degrade: reported, and the loops
 *     run, which is what rides out two live emitters crossing each other's
 *     code phase.
 *
 *     So a signal that drops out for 1 s is tracked again when it returns,
 *     with `carrier_freq_hz` set, at the design C/N0 or above, and however
 *     soon after a lock or a return the dropout starts. At the 415.1-B-1
 *     point and its design C/N0, 1,000 of 1,000 came back at 2.2 and 2.8
 *     GHz (at least 99.6%, 95% Wilson), a carrier ramp of 11 Hz/s and a
 *     chip rate 0.01 chips a second off the carrier's among them. Not
 *     claimed: a longer dropout, where a ramp the held carrier misses
 *     walks the code off with the square of the time; a signal below the
 *     design C/N0; and any dropout with `carrier_freq_hz` 0. The loop then
 *     holds a rate it is still pulling in, so a dropout in the first half
 *     second after a lock often does not come back: give the carrier if you
 *     know it.
 *
 * `dp_async_dsss_receiver_seed()` hands a searching receiver a detection
 * from outside: the record its own hit would have produced (a hit is a seed
 * the object makes for itself). It refuses on a receiver that already holds
 * one, so a hold is never silently overwritten.
 *
 * The refine and track stages share ONE carrier-wipe scratch/carry buffer
 * set (`car_wiped_buf`/`car_carry_buf`/`car_carry_len`, sized
 * `tsamps = code_len*spc`); they never run concurrently. The carry holds
 * 0..tsamps-1 live samples (a full period is processed at once, and
 * set_state refuses tsamps); the blob packs its fixed tsamps region last,
 * the live samples then zeros.
 *
 * @code
 * // 3 Mcps, 2,100 sym/s, BPSK at 2 samples a chip; a one-epoch search.
 * const double chip_rate           = 3.0e6;
 * const double symbol_rate         = 2100.0;
 * const double sample_rate         = 6.0e6;  // 2 samples a chip
 * const int    m                   = 2;      // BPSK
 * const double cn0_dbhz            = 55.0;
 * const double pfa                 = 1e-3;
 * const double pd                  = 0.9;
 * const double doppler_uncertainty = 100.0;  // Hz, one-sided
 * const size_t segments = 4, sps = 8;
 * const int    differential        = 0;
 * const double refine_max_error_db = 0.5;    // the refine_* tuning
 * const size_t refine_sps = 4, refine_n_fft = 64, refine_zero_pad = 8;
 * const double refine_margin_db    = 14.0;
 * const bool   refine_sequential   = false;
 * const size_t refine_max_blocks   = 100000;
 * const double carrier_freq_hz     = 0.0;    // 0 = aiding off
 * const double fade_hold_s      = 0.0;    // 0 = never lost
 * const bool   reacquire           = false;  // lost waits for reset()
 * const dp_wfm_frame_desc_t *frame = NULL;   // symbols only: D = 1
 * const double doppler_rate        = 0.0;
 * const bool   refine              = true;   // D = 1 needs the refine
 *
 * dp_async_dsss_receiver_state_t *rx = dp_async_dsss_receiver_create (
 *     code, code_len, chip_rate, symbol_rate, sample_rate, m, cn0_dbhz, pfa,
 *     pd, doppler_uncertainty, segments, sps, differential,
 *     refine_max_error_db, refine_sps, refine_margin_db, refine_n_fft,
 *     refine_zero_pad, refine_sequential, refine_max_blocks, carrier_freq_hz,
 *     fade_hold_s, reacquire, frame, doppler_rate, refine, -1, 0, 0.0);
 * float _Complex syms[4096];
 * size_t n = dp_async_dsss_receiver_steps(rx, x, x_len, syms, 4096);
 * dp_async_dsss_receiver_destroy(rx);
 * @endcode
 */
#ifndef DP_ASYNC_DSSS_RECEIVER_CORE_H
#define DP_ASYNC_DSSS_RECEIVER_CORE_H

#include "doppler/RateConverter/RateConverter_core.h"
#include "doppler/correlator/correlator_core.h"
#include "doppler/carrier_acq/carrier_acq_core.h"
#include "doppler/cic/cic_core.h"
#include "doppler/carrier_nda/carrier_nda_core.h"
#include "doppler/ppe/ppe_core.h"
#include "doppler/lo/lo_core.h"
#include "doppler/dll/dll_core.h"
#include "doppler/dp_state.h"
#include "doppler/hbdecim/hbdecim_core.h"
#include "doppler/lockdet/lockdet_core.h"
#include "doppler/mpsk_receiver/mpsk_receiver_core.h"
#include "doppler/resamp/resamp_core.h"
#include "doppler/resample/resample_core.h"
#include "doppler/dp_complex.h"
#include <stdbool.h>
#include <stddef.h>
#include "doppler/psd/psd_core.h"
#include "doppler/detection/detection_core.h"
#include "doppler/spectral/spectral_core.h"
#include "doppler/fft/fft_core.h"
#include "doppler/acc_trace/acc_trace_core.h"
#include "doppler/doppler_channel/doppler_channel_core.h"
#include "doppler/dp_tlm/dp_tlm_core.h"
#include "doppler/loop_filter/loop_filter_core.h"
#include "doppler/state_filter/state_filter_core.h"
#include "doppler/ccsds/ccsds_415.h"
#include "doppler/correlation/correlation_core.h"
#include "doppler/lock_combine/lock_combine_core.h" /* jm:depends_on lock_combine */
#include "doppler/frame_reader/frame_reader_core.h" /* jm:depends_on frame_reader */
#include "doppler/frame_meter/frame_meter_core.h" /* jm:depends_on frame_meter */
#include "doppler/wfm/wfm_frame.h" /* jm:header doppler/wfm/wfm_frame.h */
#include "doppler/ccsds/ccsds_415_frame.h" /* jm:header doppler/ccsds/ccsds_415_frame.h */

#ifdef __cplusplus
extern "C"
{
#endif

  /** The widest bandwidth the pre-despread carrier loop takes, per update
   * (a code period): the receiver's own is
   * dp_async_dsss_receiver_carrier_bn() at its design C/N0, which is this
   * value wherever the loop-SNR rule allows it and narrower where it does
   * not.
   *
   * 0.04 is the widest bandwidth this loop has been designed and measured
   * at. It binds only when the design C/N0 puts the loop-SNR rule above it.
   * At the 415.1-B-1 floor the rule (20 dB counting the squaring loss, a
   * phase variance of 1/200 rad^2) gives 0.00993 (2.2 GHz) and 0.00744
   * (2.8 GHz), dp_async_dsss_receiver_carrier_bn(). The measured phase
   * variance there is 0.00525 to 0.00527 rad^2 at 2.2 GHz and 0.00516 to
   * 0.00517 at 2.8 GHz, about 4.1 degrees rms (`# carrier_lock`'s
   * phase_var_meas). No ramp in the use case
   * needs the cap: the frequency ramp the receiver meets is
   * DP_CCSDS_415_R_ENV_HZ_S (11 Hz/s), whose lag at the rule's bandwidth is
   * 1.16 and 1.27 degrees, and 2.15 and 2.80 at the pass model's peak
   * rates, so the loop is noise-limited (validate_async_dsss_receiver_pullin
   * --design prints all of these). The 500 Hz/s of
   * docs/design/async-dsss-receiver.md is the pool's sizing point's rate
   * bound, which sizes the search engine's coherent depth, not this loop.
   * bn is the closed loop's noise bandwidth (carrier_nda divides out its
   * detector's slope, #3224). No FLL. */
#define DP_ASYNC_DSSS_RX_BN_CARRIER 0.04
/** How long a third-order carrier loop averages the rate it holds through a
 *  loss of signal, seconds (dp_carrier_nda_set_rate_average()): long enough
 *  that its noise does not carry a coast of half a second off, short enough
 *  that the largest change of rate of a low pass does not
 *  (`carrier_nda_fade.c fade 1000`). */
#define DP_ASYNC_DSSS_RX_CAR_RATE_AVG_S 0.3
/** The pre-despread carrier loop's least loop SNR at the design C/N0, dB
 *  (async-dsss-receiver.md §1.3): `rho S_L / (2 bn)` with `rho = C/N0 T`
 *  the update's SNR and `S_L = 1 / (1 + 1/(2 rho))` the M = 2 detector's
 *  squaring loss, which the 20 dB counts, so `bn <= rho S_L / 200`. */
#define DP_ASYNC_DSSS_RX_CARRIER_LOOP_SNR_DB 20.0
/** The pre-despread carrier loop's unit denominator: the EMA weight an
 *  update of the window sum's power (docs/design/async-dsss-receiver.md,
 *  "The averaging length": 81 / 64 ms at the floor, 10 to 12 times the
 *  loop's memory). */
#define DP_ASYNC_DSSS_RX_CAR_DEN_ALPHA (1.0 / 256.0)
/** The carrier detector's slope in this receiver, over the one its loop is
 *  designed for: the least read at 4 segments, at 2.2 and 2.8 GHz and 4, 7
 *  and 10 dB Es/N0 of the 415.1-B-1 point (`async_dsss_receiver_rate.c slope`
 *  prints them). It is lowest at the lowest SNR. The steepest `doppler_rate`
 *  a second-order loop is given rests on it, and is measured there and
 *  nowhere else. */
#define DP_ASYNC_DSSS_RX_CAR_SLOPE 0.8
/** The share of the steepest rate a second-order carrier loop holds
 *  (dp_carrier_nda_max_norm_rate()) that this receiver takes. The loop would
 *  stand more: it is the symbol lock's flag that a steeper rate drops, since
 *  the loop rests off the signal's phase. Measured at the 415.1-B-1 floor, at
 *  2.2 and 2.8 GHz (`async_dsss_receiver_rate.c hold`): no start lost, no
 *  slip and no flag down in 1,200 runs of 20 s, so at most 0.25 % of such
 *  runs have one, at 95 %. */
#define DP_ASYNC_DSSS_RX_FLAG_RATE_SHARE 0.625
/** What is left of that for a loop that starts from the search alone. The
 *  search's Doppler is half a dwell old and up to a row off, so the start
 *  fails before the hold does. The larger of 0.5 and 0.375 that lost none of
 *  2,400 starts of 20 s from the receiver's own search, at the 415.1-B-1
 *  floor and over 2.2 and 2.8 GHz (`async_dsss_receiver_rate.c search`): at
 *  most 0.12 % of such starts are lost, at 95 %, and only `reacquire` ends
 *  one that is. At 1 it loses about one start in ten (`past`). */
#define DP_ASYNC_DSSS_RX_SEARCH_RATE_SHARE 0.5
/** The carrier block lock's false-alarm rate a block, the code lock's. */
#define DP_ASYNC_DSSS_RX_CAR_LOCK_PFA 1e-3
/** The carrier block lock's detection probability a block at the design
 *  C/N0, the code lock's. */
#define DP_ASYNC_DSSS_RX_CAR_LOCK_PD 0.99
/** The code lock's false-alarm rate a decision. */
#define DP_ASYNC_DSSS_RX_CODE_LOCK_PFA 1e-3
/** How often one decision of each loop's lock misses on a good signal at 4 dB
 *  (docs/design/async-dsss-receiver.md, "The loops' locks"): counted by
 *  `validate_async_dsss_receiver_lock --one-test` at both 415.1 carriers, the
 *  worst, rounded up. The code and carrier blocks were sized for 0.01 and
 *  miss more often. The verify counts are sized from these, as if one miss
 *  said nothing of the next; the same run counts the misses that follow a
 *  miss. */
#define DP_ASYNC_DSSS_RX_CODE_LOCK_MISS 0.02
/** See DP_ASYNC_DSSS_RX_CODE_LOCK_MISS: the pre-despread carrier lock. */
#define DP_ASYNC_DSSS_RX_CAR_LOCK_MISS 0.06
/** See DP_ASYNC_DSSS_RX_CODE_LOCK_MISS: the demodulator's timing lock. */
#define DP_ASYNC_DSSS_RX_SYNC_LOCK_MISS 0.05
/** The pre-despread carrier loop's detector delay, updates, at @p segments
 *  Dll segments a code period: `2 - 1/segments`, a worst case and not a
 *  typical value. It is the delay of dp_state_filter_loop_bandwidth()'s
 *  model, past that model's own one-update loop (at delay 0 a control
 *  reaches the next update's detector). Two terms, each a bound:
 *  - **the window's age at the update**, under one update: the loop
 *    updates once a code period, at the period's end, on the window the
 *    Dll's look-back picked, and that window ends at most a period before
 *    the update (less than 1; the lag instrument's `lag.epoch_T`, the
 *    Dll's code phase at the update in periods, reads it);
 *  - **the look-back's borrow**: the window may start in the previous
 *    period, by at most `segments - 1` of its `segments` chunks (the
 *    candidate loop in dll_core.c, `best_widx <= w - 1`), so at most
 *    `(segments - 1)/segments` of a period.
 *  Their sum is under `1 + (segments - 1)/segments = 2 - 1/segments`:
 *  1.75 at the receiver's 4. The carrier lock is sized at the loop's
 *  delivered bandwidth at this delay (the delay widens it).
 *  dp_async_dsss_receiver_carrier_lock_n_noncoh(). */
#define DP_ASYNC_DSSS_RX_CAR_LOOP_DELAY(segments)                             \
  (2.0 - 1.0 / (double)(segments))
/** The pre-despread carrier loop's acquisition bound, Hz, at @p bn: half
 *  its noise bandwidth, `B_L / 2 = bn / (2 T)` (0.5 bn an update), T a
 *  code period; 97.8 Hz at 5 Mcps over Gold-1023 and bn 0.04. Empirical:
 *  a frequency step inside it pulls a second-order loop in within its
 *  normal lock time, about 5 / bn updates; past it the lock time is the
 *  pull-in's and grows (the lock-time rows of sweep-1b7312b09, on
 *  carrier_nda). It is not the no-slip reach, which the same sweep
 *  measures lower, 0.25 `B_L` at the 4 dB floor (unit form): a step at
 *  this bound may slip while it pulls in, and slips during pull-in are
 *  allowed. */
#define DP_ASYNC_DSSS_RX_CARRIER_PULLIN_HZ(bn, chip_rate, code_len)           \
  ((bn) * (chip_rate) / (2.0 * (double)(code_len)))
/** The least search depth, `coherent_bins`, a receiver built with `refine`
 *  false takes at carrier bandwidth @p bn: half the search's Doppler row,
 *  `chip_rate / (2 * code_len * coherent_bins)`, is then inside
 *  DP_ASYNC_DSSS_RX_CARRIER_PULLIN_HZ, which is `coherent_bins >= 1 / bn` at
 *  any chip rate (async-dsss-receiver.md §4.4): the ceiling of `1 / bn`,
 *  a reciprocal within 1e-9 of a whole number taken as that number (so
 *  bn 0.04 asks 25, and 1/25.4 asks 26). */
#define DP_ASYNC_DSSS_RX_NO_REFINE_MIN_BINS(bn)                               \
  ((size_t)ceil (1.0 / (bn) - 1e-9))

  /**
   * @brief The pre-despread carrier loop's bandwidth at a design C/N0: the
   *        loop-SNR rule (async-dsss-receiver.md §1.3), no wider than
   *        DP_ASYNC_DSSS_RX_BN_CARRIER.
   *
   * The loop updates once a code period, `T = code_len / chip_rate`, on a
   * coherent sum whose SNR is `rho = C/N0 T`. Its loop SNR, counting the
   * M = 2 detector's squaring loss `S_L = 1 / (1 + 1/(2 rho))`, is `rho S_L
   * / (2 bn)`, so DP_ASYNC_DSSS_RX_CARRIER_LOOP_SNR_DB of it asks `bn <= rho
   * S_L / 200`. The bandwidth is that, or DP_ASYNC_DSSS_RX_BN_CARRIER where
   * the rule allows more: the rule is a ceiling, and the release's 0.04 is
   * the widest the loop has been designed at. At the 415.1-B-1 floor (C/N0
   * 38.77 dB-Hz) it is 0.00993 at 2.2 GHz and 0.00744 at 2.8 GHz: 31.2 /
   * 29.8 Hz of loop noise bandwidth (`bn / T`) and an acquisition bound of
   * 15.6 / 14.9 Hz (DP_ASYNC_DSSS_RX_CARRIER_PULLIN_HZ), the two carriers
   * differing only through the squaring loss.
   * create() sizes the receiver's carrier loop with it, at `cn0_dbhz`.
   *
   * @param cn0_dbhz   Design C/N0, dB-Hz.
   * @param chip_rate  Chips per second, > 0.
   * @param code_len   Chips a code period, > 0.
   * @return The bandwidth, per update.
   * @code
   * #include "doppler/async_dsss_receiver/async_dsss_receiver_core.h"
   * #include <stdio.h>
   * int main (void)
   * {
   *   double chip = 2.2e9 * 31.0 / 21216.0;  // 415.1-B-1 at 2.2 GHz
   *   printf ("%.4f\n", dp_async_dsss_receiver_carrier_bn (38.77, chip, 1023));
   *   printf ("%.2f\n", dp_async_dsss_receiver_carrier_bn (70.0, chip, 1023));
   *   return 0;  // prints 0.0099 then 0.04
   * }
   * @endcode
   */
  double dp_async_dsss_receiver_carrier_bn (double cn0_dbhz, double chip_rate,
                                            size_t code_len);

  /**
   * @brief The steepest `doppler_rate` a receiver with a second-order carrier
   *        loop is built for.
   *
   * That is a receiver of a pool, and one with no refine to start a
   * third-order loop from. create() refuses a steeper one. It is
   * DP_ASYNC_DSSS_RX_FLAG_RATE_SHARE of what the loop holds at the detector's
   * slope here, DP_ASYNC_DSSS_RX_CAR_SLOPE, and
   * DP_ASYNC_DSSS_RX_SEARCH_RATE_SHARE of that where no fine estimate starts
   * the loop.
   *
   * On a steeper rate a start can fail to pull in. Such a start stays in
   * tracking, off the carrier, with its code flag up and its symbol flag
   * down. Only `reacquire` ends that, after `fade_hold_s`, with a new
   * search.
   *
   * @param cn0_dbhz   Design C/N0, dB-Hz.
   * @param chip_rate  Chips per second, > 0.
   * @param code_len   Chips a code period, > 0.
   * @param fine       Whether a fine estimate starts the loop: `refine` is on
   *                   and the design has one.
   * @return The rate, Hz/s.
   * @code
   * #include "doppler/async_dsss_receiver/async_dsss_receiver_core.h"
   * #include <stdio.h>
   * int main (void)
   * {
   *   double chip = 2.2e9 * 31.0 / 21216.0;  // 415.1-B-1 at 2.2 GHz
   *   for (int fine = 1; fine >= 0; fine--)
   *     printf ("%.0f\n", dp_async_dsss_receiver_max_doppler_rate (
   *                           38.77, chip, 1023, fine));
   *   return 0;  // prints 68 then 34
   * }
   * @endcode
   */
  double dp_async_dsss_receiver_max_doppler_rate (double cn0_dbhz,
                                                  double chip_rate,
                                                  size_t code_len, bool fine);

  /**
   * @brief The pre-despread carrier loop's phase variance at a design
   *        C/N0, the one the carrier lock is sized at.
   *
   * `B_d (1 + 1/(2 gamma)) / gamma` rad^2, `gamma = C/N0 T` the update's
   * SNR and `B_d` the bandwidth the loop delivers: the rule's bandwidth
   * (dp_async_dsss_receiver_carrier_bn()) through dp_loop_filter_init()'s
   * gains at the detector delay DP_ASYNC_DSSS_RX_CAR_LOOP_DELAY(segments) and
   * unit slope (dp_state_filter_loop_bandwidth()). The unit denominator's
   * error, divided by its slope, has variance `(1 + 1/(2 gamma)) /
   * (2 gamma)` an update, and the closed loop passes `2 B_d` of it. At the
   * 415.1-B-1 floor and 4 segments `B_d` is 1.059 / 1.044 times the rule's
   * at 2.2 / 2.8 GHz, where the rule's alone gives 1/200 rad^2; at third
   * order, through dp_state_filter_init()'s gains, 1.045 / 1.033. Its callers:
   * dp_async_dsss_receiver_carrier_lock_n_noncoh(), which sizes the lock
   * at it; validate_async_dsss_receiver_pullin --design's `# carrier_lock`
   * and `# carrier_lock_segments`, which print it; and the design page's
   * carrier-lock section, which quotes it.
   *
   * @param cn0_dbhz   Design C/N0, dB-Hz.
   * @param chip_rate  Chips per second, > 0.
   * @param code_len   Chips a code period, > 0.
   * @param segments   The Dll's segments a code period, >= 1.
   * @param order      The carrier loop's order, 2 or 3.
   * @return The variance, rad^2; NaN for an update SNR that is not finite
   *         and positive, segments 0, another order, or a loop not stable at
   *         that delay.
   */
  double dp_async_dsss_receiver_carrier_phase_var (double cn0_dbhz,
                                                   double chip_rate,
                                                   size_t code_len,
                                                   size_t segments, int order);

  /**
   * @brief The pre-despread carrier lock's non-coherent count at a design
   *        C/N0: the updates one lock decision sums.
   *
   * The lock is the ratio of sums of `I^2 - Q^2` over `I^2 + Q^2` over a
   * run of updates (one a code period), decided against its exact
   * threshold at Pfa DP_ASYNC_DSSS_RX_CAR_LOCK_PFA. The count is the least
   * whose decision detects at Pd DP_ASYNC_DSSS_RX_CAR_LOCK_PD
   * (dp_det_ratio_lock_len()) at the update SNR `gamma = C/N0 T` and the
   * loop's phase variance, dp_async_dsss_receiver_carrier_phase_var(): at
   * the bandwidth the loop delivers at its detector delay, wider than the
   * rule's by that delay. It is never so short that the threshold passes
   * DP_ASYNC_DSSS_RX_LOCK_UP (0.5, the symbol lock's level): 34 updates. A
   * strong signal needs only a few to detect, but the threshold on a few is
   * near 1, and the small steady phase lag of a Doppler ramp then held the
   * flag down on a signal that decodes. At the 415.1-B-1 floor (C/N0 38.77
   * dB-Hz), 4 segments,
   * it is 34 at 2.2 GHz and 43 at 2.8 GHz. It grows fast as C/N0 falls:
   * 712 at 30 dB-Hz at 2.8 GHz. 0 when the design's update SNR, C/N0 x T,
   * is too low for any
   * count up to DP_CARRIER_NDA_BLOCK_MAX_LEN to reach Pd, and
   * dp_async_dsss_receiver_create() refuses that design: raise cn0_dbhz.
   *
   * @param cn0_dbhz   Design C/N0, dB-Hz.
   * @param chip_rate  Chips per second, > 0.
   * @param code_len   Chips a code period, > 0.
   * @param segments   The Dll's segments a code period (create()'s), >= 1.
   * @param order      The carrier loop's order, 2 or 3.
   * @return The count, updates; 0 as above, for an update SNR that is not
   *         finite and positive, for segments 0, or for another order.
   */
  uint32_t dp_async_dsss_receiver_carrier_lock_n_noncoh (double cn0_dbhz,
                                                         double chip_rate,
                                                         size_t code_len,
                                                         size_t segments,
                                                         int order);

  /** The most work one fine estimate may ask for: the transform points
   *  PolynomialPhaseEstimator says it takes at most (dp_ppe_cost()). The
   *  estimate runs inside one call, so this is the longest a hand-over may
   *  hold up the receiver's caller.
   *
   *  The limit is chosen as a time: about 2 s on one x86-64 core, at 10 ns a
   *  point. That holds up to transforms of 2^17 points, where a point took 8
   *  to 12 ns when a pulse made the search transform every rate in full. A
   *  point of a longer transform takes longer, 17 to 20 ns at 2^23, so the
   *  longest take about twice the time (`validate_ppe_screen --size N R
   *  --pulse` prints it). A tone or noise takes far fewer points. A slower
   *  core takes longer over the same points: a four-core ARM board took 130
   *  to 475 ns a point. The 415.1-B-1 point asks for 16,384 or 32,768. */
#define DP_ASYNC_DSSS_RX_FINE_MAX_POINTS 200000000u

  /** The fine hand-over's design: the refine's squared pair sums, located by
   *  PolynomialPhaseEstimator, and the dwell that hands over inside the
   *  carrier loop's edge with probability `p_ho`. Every field is derived by
   *  dp_async_dsss_receiver_fine_design() (docs/design/async-dsss-receiver.md,
   *  "The hand-over: the M-th power of the refine's partial dumps"). */
  typedef struct
  {
    int    k;        /**< sums a code period: the smallest divisor of
                          refine_segments whose range K/(2MT) covers e. */
    double g;        /**< one sum's SNR, linear, with every loss.       */
    double gamma_sq; /**< one squared sum's SNR, linear.                */
    size_t blocks;   /**< the dwell, refine blocks.                     */
    size_t n_s;      /**< sums in the dwell.                            */
    double rho;      /**< the estimate's output SNR, linear: n_s gamma_sq. */
    double p_w;      /**< a wrong peak: noise reads higher elsewhere.   */
    double p_miss;   /**< the check refuses the right one.              */
    double thr_db;   /**< the check on snr_db: what noise alone passes at
                          pfa, dp_ppe_noise_design().                    */
    double sd_hz;    /**< the estimate's sd, Hz, once divided by M.     */
    double chirp_loss_db; /**< the tone's loss at max_rate 0 over the
                               rate-free dwell, at the design rate, dB.  */
    double max_rate; /**< the estimator's rate half-span, cycles a sum
                          squared: 0 when the chirp loss leaves the dwell
                          inside p_ho, else M rate (T/K)^2.              */
    size_t n_rate;   /**< the estimator's rate rows (1 when off).       */
    double start_share; /**< what starting the carrier loop without the rate
                             uses of what it can start from, at most 1
                             (dp_carrier_nda_start_share()): the design rate,
                             and the drift over half the dwell with 3 sd_hz.
                             0 with the rate axis on, which gives the loop
                             its rate.                                  */
    int too_costly;  /**< 1 when the design was refused because its estimate
                          would cover more than
                          #DP_ASYNC_DSSS_RX_FINE_MAX_POINTS, else 0. */
  } dp_async_dsss_receiver_fine_t;

  /**
   * @brief Design the fine hand-over at a design point: K, the dwell and
   *        its rates.
   *
   * One pair sum's SNR is `g = (gamma/K) rho^2/kappa (1 - eps)^2
   * sinc^2(e T / K)`, with `gamma = C/N0 T` (T a code period), the
   * replica's `rho^2/kappa` from the code's share of sign-changing
   * boundaries `p_flip` (`rho = 1 - p/4`, `kappa = 1 - p/3`), the code
   * error `eps` chips and the carrier error `e` Hz. Squared (M = 2) it is
   * `gamma_sq = c^2 g^2 / (4 g + 2 + v g^2)`, where a sum straddles a
   * symbol edge with probability `q = T symbol_rate / K`, `c = 1 - q/3`
   * and `v = 1 - 0.4 q - c^2`. Over a dwell of `D` refine blocks of
   * `block_s` seconds the estimate sees `n_s = K D block_s / T` sums at
   * `rho = n_s gamma_sq`, through PolynomialPhaseEstimator's Kaiser window
   * (50 dB), whose peak-bin share `p` and variance ratio `eta` are computed
   * from the window itself. The noise is counted in the cells the search is
   * worth, dp_ppe_noise_cells(): a wrong peak is `cells/2 exp(-p rho/2)`,
   * the cells read at the level `(a/2 + 1/(4 a))^2`, `a = sqrt(p rho)`:
   * about `p rho/4 + 1/4`. The check's level is `t`,
   * from dp_ppe_noise_design() at @p pfa, and it refuses the right peak
   * with `1 - Q1(sqrt(2 p rho), sqrt(2 t))`. The dwell is the least `D` at
   * which the two sum to at most `1 - p_ho`.
   *
   * **A strong signal's short dwell.** `snr_db` is the peak over the mean of
   * the whole spectrum, the tone's own lobe included. Over few sums the lobe
   * raises that mean by decibels and the mean scatters, so a strong signal
   * would be refused for being short. The miss counts both, `t` raised by
   * the lift and averaged over the scatter, for a dwell one code period of
   * sums short, the fewest the receiver can have.
   *
   * **The rate axis.** A carrier changing at `rate_hz_s` Hz/s puts a chirp
   * of `M rate (T/K)^2` cycles a sum squared on the tone. Over the dwell
   * found above, the window's coherent sum loses `chirp_loss_db` at
   * max_rate 0. The axis turns on exactly when that loss would leave the
   * dwell short of `p_ho`; the estimator then searches that half-span, its
   * chirp rates join the noise's cells in both terms, and the dwell is
   * designed again with them. Derived, not a threshold.
   *
   * It turns on too where the carrier loop could not start without the rate:
   * where `start_share` would pass 1. A strong signal's dwell is short enough
   * to lose no peak to the chirp, and the loop would still be handed the whole
   * rate as an error, and a frequency half a dwell old
   * ([#4130](https://github.com/doppler-dsp/doppler/issues/4130)).
   *
   * **What it may cost.** One estimate runs inside one call, and the
   * estimator says what it takes at most at the length the receiver buffers
   * (dp_ppe_cost()). A design whose estimate covers more than
   * #DP_ASYNC_DSSS_RX_FINE_MAX_POINTS points would stall its caller at every
   * hand-over, so it is refused with `too_costly` set. The points are
   * counted before anything is allocated.
   *
   * At the 415.1-B-1 floor (C/N0 38.77 dB-Hz, Gold-1023, 3,000 symbols a
   * second, refine_segments 10, e 3,000 Hz, eps 0.25, blocks of 5.33 ms,
   * pfa 1e-3) K is 5 and the dwell is 40 blocks at 2.2 GHz and 43 at 2.8
   * GHz, at p_ho 0.99; 30 / 33 at 0.9 and 49 / 52 at 0.999, with no rate.
   *
   * @param cn0_dbhz         Design C/N0, dB-Hz.
   * @param chip_rate        Chips a second, > 0.
   * @param code_len         Chips a code period, > 0.
   * @param p_flip           The code's share of sign-changing chip
   *                         boundaries, from 0 to 1.
   * @param symbol_rate      Data symbols a second, > 0.
   * @param m                Constellation order; the loss law is M = 2's.
   * @param refine_segments  The refine Dll's dumps a code period.
   * @param e_hz             The seed's design carrier error bound, Hz.
   * @param rate_hz_s        The carrier rate the receiver is designed to,
   *                         Hz/s, >= 0 (its doppler_rate).
   * @param eps_chip         The design code error, chips, in [0, 1).
   * @param block_s          One refine block, seconds.
   * @param pfa              The false-alarm rate the check's threshold is
   *                         set for, in (0, 1). What it delivers is
   *                         dp_ppe_noise_threshold_db()'s.
   * @param p_ho             The hand-over's probability, in (0, 1).
   * @param max_blocks       The longest dwell to consider.
   * @param out              Receives the design.
   * @return DP_OK; DP_ERR_INVALID for M other than 2, an argument out of
   *         range, no divisor of refine_segments that covers @p e_hz, no
   *         dwell up to @p max_blocks that reaches @p p_ho, or
   *         (@p out's `too_costly` set) none whose estimate is affordable.
   */
  int dp_async_dsss_receiver_fine_design (
      double cn0_dbhz, double chip_rate, size_t code_len, double p_flip,
      double symbol_rate, int m, size_t refine_segments, double e_hz,
      double rate_hz_s, double eps_chip, double block_s, double pfa,
      double p_ho, size_t max_blocks, dp_async_dsss_receiver_fine_t *out);
  /** The Dll's bn, per epoch whatever the steer rate (the symbol-period aid
   * steers once per symbol and keeps bn per epoch): DsssReceiver's value,
   * narrower than dp_dll_create()'s default 0.01 for noise immunity at the
   * low-Es/N0 floor. */
#define DP_ASYNC_DSSS_RX_DLL_BN 0.002
  /** The tracking Dll's early-late spacing, chips. */
#define DP_ASYNC_DSSS_RX_DLL_SPACING 0.5
  /* The damping of both Dlls this receiver builds, the tracker and the
   * refine collector, and the collector's early-late spacing, chips. Named
   * once because create() checks the very arguments each build site passes
   * (dp_dll_params_ok(), doppler#2103). */
  /** Damping factor of both Dlls (the tracker and the refine collector). */
#define DP_ASYNC_DSSS_RX_DLL_ZETA 0.707
  /** The refine-stage collection Dll's early-late spacing, chips. */
#define DP_ASYNC_DSSS_RX_REFINE_DLL_SPACING 0.5
  /* The demodulator, MpskReceiver, as the track chain builds it: its
   * carrier loop off (bn 0: the pre-despread loop is the one carrier
   * tracker), its loops' damping, its timing loop's bn (see the build site
   * in async_dsss_receiver_core.c), its lock threshold, and MpskReceiver's
   * default RRC arguments, which the integrate-and-dump pulse does not
   * read. Named once so a harness that builds the same demodulator alone
   * (native/validation/async_dsss_receiver_loss.c) cannot drift from it. */
  /** MpskReceiver's RRC roll-off argument (unused by its I&D pulse). */
#define DP_ASYNC_DSSS_RX_DEMOD_RRC_BETA 0.35
  /** MpskReceiver's RRC span argument, symbols (unused by its I&D pulse). */
#define DP_ASYNC_DSSS_RX_DEMOD_RRC_SPAN 8
  /** The damping factor of MpskReceiver's loops. */
#define DP_ASYNC_DSSS_RX_DEMOD_ZETA 0.707
  /** MpskReceiver's timing-loop bn, normalised to the symbol rate. */
#define DP_ASYNC_DSSS_RX_DEMOD_BN_TIMING 0.005
  /** MpskReceiver's carrier lock threshold. */
#define DP_ASYNC_DSSS_RX_DEMOD_LOCK_THRESH 0.3

/** Longest transition-free window the code-only reference detector scans,
 *  in decisions. configure_reference() scans min(window_len, this).
 *
 *  Why 126 and not the 275-symbol window: the span is the detection's
 *  latency ceiling, and the statistic is only as strong as the decisions it
 *  counts. A window is declared as soon as its transitions fall under the
 *  threshold, so it can land before the span is full: in the 415 capture at
 *  2.2 GHz it lands 85 symbols into the 275 code-only symbols, the ring then
 *  holding 37 data symbols of the frame before. It can never land later than
 *  126 symbols into the gap, a ring that is all gap. A longer span would
 *  detect no earlier at the design point and no more reliably; the threshold
 *  above sets the reliability. */
#define DP_ASYNC_DSSS_RX_REF_SPAN 126u
/** Decision error probability the reference threshold is sized at.
 *
 *  Derived from the committed floor: BPSK decision error at the 415 floor
 *  Es/N0 of 4 dB (linear 10^0.4) is Q(sqrt(2 * 10^0.4)) = 0.0125, the
 *  coherent theory that dp_ber_theory_ser(2, 10^0.4) returns. The value is
 *  that theory times 1.5, a declared margin for implementation loss, giving
 *  0.019. A higher true error grows the transition count of a true window,
 *  so the window is MISSED (the reference stays unresolved), not falsely
 *  declared. The rates at the threshold are printed by
 *  `dp_det_transition_tail(126, 0.019, 17, 0)` (false update) and
 *  `dp_det_transition_tail(126, 0.019, 17, 1)` (miss). Their values at the
 *  upper end, 0.024, are owed to the design page, which is not yet written. */
#define DP_ASYNC_DSSS_RX_REF_PE 0.019
/** Target false-update and miss probability of the reference threshold.
 *
 *  Declared, not derived: a per-window budget of 5e-4 on each side. At
 *  span 126 and Pe 0.019 it gives the threshold 17; the two error rates it
 *  is held to are printed by the two dp_det_transition_tail() calls above. */
#define DP_ASYNC_DSSS_RX_REF_TARGET 5e-4
/** The fraction of a window's total magnitude its summed real parts must
 *  reach before a window is declared: |sum| >= 0.5 * sum |re|.
 *
 *  Derived, at span 126 and Pe 0.019. The figures below are printed by
 *      python3 scripts/derive_ref_sign_fraction.py
 *  (the 1.203e-26, 2.228e-02 and 3.812e-20 lines). A true window's sign
 *  fraction sits
 *  near 1 - 2 Pe = 0.96; the probability it falls under 0.5 is 1.2e-26, so
 *  the fraction never refuses a true window. A random-data ring that passes
 *  the transition test exceeds 0.5 with probability 2.2e-2, so the fraction
 *  refuses 98% of the rings the transition count alone would declare; the
 *  false declaration rate per ring is 3.8e-20. A silent or balanced ring
 *  therefore never declares, whatever its transition count. */
#define DP_ASYNC_DSSS_RX_REF_SIGN_FRAC 0.5

/** Default floor on the refine's dwell, blocks: the floor dwell of
 *  docs/design/async-dsss-receiver-measurements.md §12.10 (77 Hz of
 *  CarrierAcquisition's estimate noise at 45 dB-Hz); see
 *  dp_async_dsss_receiver_set_refine_min_blocks(). */
#define DP_ASYNC_DSSS_RX_REFINE_MIN_BLOCKS 7u

/** Most threads a new receiver's search asks for, the calling one included;
 *  it asks for the online cores when there are fewer. A chosen number, not a
 *  derived one: a search of one-period dwells wakes its workers at the end
 *  of every code period, thousands of times a second, and a wide default
 *  takes cores from whatever runs beside the receiver.
 *  dp_async_dsss_receiver_set_threads() asks for any other count. */
#define DP_ASYNC_DSSS_RX_SEARCH_THREADS 4

/** Peaks the searcher reports per dwell (dp_correlator_set_max_peaks()): the list
 *  the receiver filters by exclusion, de-duplicates and ranks
 *  (dp_async_dsss_receiver_set_rank()). A rank is below this. */
#define DP_ASYNC_DSSS_RX_MAX_PEAKS 16u

/** Most code phases dp_async_dsss_receiver_set_exclusions() holds: one per
 *  signal another receiver tracks. */
#define DP_ASYNC_DSSS_RX_MAX_EXCLUSIONS 64u

/* The symbol lock: the ratio of sums of I^2 - Q^2 over I^2 + Q^2 on disjoint
 * blocks of emitted symbols, cos(2*phi) weighted by power (locked -> near
 * +1, noise -> 0). It is the demodulator's carrier lock, one test read under
 * two names. create() sizes the block and its counts from these: the shortest
 * block whose misses, two in a row, keep false drops to the budget
 * (docs/design/async-dsss-receiver.md, "The symbol lock"). */
/** The false-alarm rate a block of the symbol lock. */
#define DP_ASYNC_DSSS_RX_SYM_LOCK_PFA 3e-2
/** What the strobes carry under the signal's in-band Es/N0, dB: the
 *  demodulator's loss, no less than the symbol lock's own miss counts show at
 *  4 dB at both 415.1 carriers. Measured, its cause not known.
 *  `validate_async_dsss_receiver_lock --one-test` counts it and `--check`
 *  holds it. */
#define DP_ASYNC_DSSS_RX_DEMOD_LOSS_DB 0.6
/** How much oftener misses come in a run than one at a time would give: 1.75
 *  counted (43 pairs, 24.5 expected), taken as 2. The same two hold it. */
#define DP_ASYNC_DSSS_RX_SYM_LOCK_RUNS 2.0
/** The highest level a block lock may ask of its ratio: a shorter block
 *  detects a strong signal, but asks for more than a Doppler ramp's steady
 *  phase lag leaves. */
#define DP_ASYNC_DSSS_RX_LOCK_UP 0.5
/** False drops of `locked` on a good signal over DP_ASYNC_DSSS_RX_LOCK_SPAN_S,
 *  shared by its DP_ASYNC_DSSS_RX_LOCK_TESTS tests. */
#define DP_ASYNC_DSSS_RX_LOCK_DROP 1e-3
/** False declares of one flag on noise over DP_ASYNC_DSSS_RX_LOCK_SPAN_S. */
#define DP_ASYNC_DSSS_RX_LOCK_DECLARE 1e-2
/** The span the two are stated over, seconds. */
#define DP_ASYNC_DSSS_RX_LOCK_SPAN_S 600.0
/** Independent tests behind the five flags: symbol_locked and
 *  demod_carrier_locked are one. */
#define DP_ASYNC_DSSS_RX_LOCK_TESTS 4.0

/** @brief Where the last hand-over's Doppler came from (".ho_src" and
 *  dp_async_dsss_receiver_get_handover_source()): none since the last
 *  seed (searching or refining), the seed's own (with refine false, where
 *  the seed is the hand-over; or, on a receiver without the fine estimate,
 *  where CarrierAcquisition gave up), CarrierAcquisition's (§4.7), or the
 *  fine estimate's. A receiver with the fine estimate hands over from it or
 *  refuses the seed, and then reads none: it never reads
 *  DP_ASYNC_DSSS_RX_HO_DATA, nor DP_ASYNC_DSSS_RX_HO_SEED unless refine is
 *  false. */
#define DP_ASYNC_DSSS_RX_HO_NONE 0
/** @brief The hand-over took the seed's own Doppler. */
#define DP_ASYNC_DSSS_RX_HO_SEED 1
/** @brief The hand-over took CarrierAcquisition's: the fine estimate off. */
#define DP_ASYNC_DSSS_RX_HO_DATA 2
/** @brief The hand-over took the fine estimate: the refine's squared pair
 *  sums located by PolynomialPhaseEstimator, divided by M. */
#define DP_ASYNC_DSSS_RX_HO_FINE 3
/** The fine hand-over's probability, the dwell's target: a design choice,
 *  0.99 (docs/design/async-dsss-receiver.md, "The dwell, derived"). */
#define DP_ASYNC_DSSS_RX_FINE_P_HO 0.99

/** The state machine's values (`state` below, also the first byte of a
 * serialized blob's extra record). Searching -> refining -> tracking, and
 * seed() puts a searching receiver at refining; lost is reached from tracking by the release rule and left
 * only by reset(). With reacquire the release skips lost and goes straight
 * back to searching. */
/* SSOT: enum=async_dsss_rx_state */
typedef enum
{
  DP_ASYNC_DSSS_RX_SEARCHING = 0, /**< the embedded search is running. */
  DP_ASYNC_DSSS_RX_REFINING = 1, /**< the refine stage.                      */
  DP_ASYNC_DSSS_RX_TRACKING = 2, /**< the live chain holds the signal.       */
  DP_ASYNC_DSSS_RX_IDLE     = 3, /**< a pooled receiver waiting for a seed: it
                                   consumes samples and does not search
                                   (set_pooled(); docs/design/
                                   async-dsss-receiver.md §6). A blob that
                                   names it on a receiver that is not
                                   pooled is refused.                     */
  DP_ASYNC_DSSS_RX_LOST = 4,     /**< released, waiting for reset().         */
} dp_async_dsss_rx_state_t;

/**
 * @brief Composed receiver state.
 *
 * Every child is allocated at create() with a placeholder seed (phase 0,
 * no Doppler) and restarted in place by every seed, hand-over and reset():
 * a fixed shape, independent of `state`. Only a new grid
 * (configure_chain_raw()) replaces the live chain's. Treat all fields as
 * internal (use the getters).
 */
typedef struct
{
  dp_correlator_state_t *acq; /**< The embedded search. */

  /* Refine stage: an LO at the hit's Doppler and a collection Dll feeding
   * CarrierAcquisition via a RateConverter. Rebuilt on every real
   * acquisition hit and on reset(); otherwise untouched. */
  dp_lo_state_t refine_lo;             /**< The refine's LO, set to the
                                            hit's Doppler: no loop
                                            steers it.               */
  dp_dll_state_t *refine_dll;          /**< Owned refine-stage
                                            collection Dll.          */
  dp_RateConverter_state_t *refine_rc; /**< Owned resampler to
                                            CarrierAcquisition's
                                            rate; NULL with fine_on. */
  dp_carrier_acq_state_t *ca;          /**< Owned CarrierAcquisition
                                            instance; NULL with
                                            fine_on.                */
  size_t refine_segments;              /**< dp_dll_lookback_segments() result,
                                             computed once at create: config for
                                             refine_dll's layout, needed again by
                                             set_state's check. */
  uint64_t refine_samples_fed;         /**< Raw samples fed into the refine
                                             pipeline since it was last (re)built.
                                             At the hand-over, fed minus the
                                             live chain's start is the tail that
                                             goes straight on to it: this call's,
                                             and the ring's newest samples when
                                             the start is behind it. The clock
                                             dilation is taken over the live
                                             chain's start, the estimate from the
                                             refine's blocks, not over this. */
  uint64_t refine_periods;             /**< Code periods the refine stage has
                                            processed since the seed. It stops at
                                            the period the refine decides in, so
                                            it is the same whatever the block size
                                            (#2395). With fine_on it is the
                                            refine's clock. In the state blob
                                            (v28). */
  uint64_t refine_dwell_periods;       /**< With fine_on, the refine's dwell in
                                            whole code periods: it decides at
                                            refine_periods equal to this. Set by
                                            each seed, from the fine design's
                                            blocks and the floor then in effect;
                                            0 with fine_on false. In the state
                                            blob (v28). */
  /* Scratch, not state -- sized once per refine-chain (re)build (no
   * allocation in the steps() hot path): refine_dll's own emitted
   * partials, then refine_rc's resampled output (none with fine_on). */
  float _Complex *refine_dll_out_buf; /**< Owned scratch: refine_dll's
                                           partials.                 */
  size_t refine_dll_out_cap;          /**< Capacity of
                                           refine_dll_out_buf, samples. */
  uint64_t *refine_place;     /**< Owned scratch: the input sample each
                                   of refine_rc_out_buf's is on.     */
  float _Complex *refine_rc_out_buf;  /**< Owned scratch: refine_rc's
                                           resampled output.         */
  size_t refine_rc_out_cap;           /**< Capacity of
                                           refine_rc_out_buf, samples. */

  /* Track stage. The pre-despread carrier loop is carrier_nda at M = 2,
   * updated once a code period (its update period is the period's
   * samples) on the Dll's despread window sum, with the unit
   * denominator fed the Dll's window noise and the ratio-of-sums block
   * lock (see adr_seed_track_chain() and adr_track_period()). */
  dp_carrier_nda_state_t car;    /**< Track stage: pre-despread carrier
                                      loop, by value.                 */
  dp_dll_state_t           *dll; /**< Owned live tracking Dll.        */
  dp_RateConverter_state_t *rc;  /**< Owned resampler to the
                                      demodulator's sps*symbol_rate.  */
  dp_mpsk_receiver_state_t *rx;  /**< Owned post-despread demodulator
                                      (its carrier loop is off).      */
  /* Scratch, not state -- sized at every track-chain (re)build and never
   * in the steps() hot path (#1192, docs/design/async-dsss-receiver.md
   * §11.5): the live
   * Dll's partials for ONE code period, then rc's resampled output for
   * it. The chain runs a period at a time, so both are fixed by tsamps
   * and rc->rate; they only ever grow. */
  float _Complex *track_dll_out_buf; /**< Owned scratch: the live Dll's
                                          partials for one period.   */
  size_t track_dll_out_cap;          /**< Capacity of
                                          track_dll_out_buf, samples. */
  float _Complex *track_rc_out_buf;  /**< Owned scratch: rc's output
                                          for one period.            */
  size_t track_rc_out_cap;           /**< Capacity of
                                          track_rc_out_buf, samples.  */

  /* Shared carrier-wipe scratch/carry -- refine and track stages never
   * run concurrently and both wipe in whole `tsamps`-sample periods, so
   * one buffer set serves either. */
  size_t          tsamps; /**< code_len*spc -- one code period, samples. */
  float _Complex *car_wiped_buf; /**< Owned scratch: one carrier-wiped
                                      period, tsamps samples.       */
  float _Complex *car_carry_buf; /**< Owned carry of input not yet a
                                      whole period, tsamps capacity. */
  size_t car_carry_len;          /**< Running: live samples in the
                                      carry, 0..tsamps-1.            */

  /* Symbols a call produced past its out, delivered first by the next
   * call (#2469). The store has a fixed capacity so the blob keeps one
   * size per object, padded like the carry. */
  float _Complex *hold_buf;  /**< Owned: hold_cap held symbols.       */
  size_t          hold_len;  /**< Running: symbols held, <= hold_cap.  */
  size_t          hold_cap;  /**< Config: the most one call of a code
                                  period's samples can produce,
                                  dp_async_dsss_receiver_steps_max_out()
                                  at x_len tsamps with nothing held,
                                  derived at create. */
  float _Complex *steps_buf; /**< Owned scratch one call's symbols are
                                  produced into, grown on demand to the
                                  call's bound plus one. */
  size_t steps_cap;          /**< Capacity of steps_buf, symbols.     */
  size_t consumed;           /**< Inputs the last steps() took: its
                                  x_len, or 0 when it held its input
                                  back. Per-call, not in the blob. */

  /* Own copy of the spreading code (same rationale as DsssReceiver's
   * own copy -- neither dp_correlator_create_continuous() nor
   * dp_dll_create()'s borrow-vs-copy semantics are part of their public
   * contract). */
  uint8_t *code;     /**< Owned copy of the spreading code, 0/1 chips. */
  size_t   code_len; /**< Chips in @c code.                            */

  /* Config, the same for every seed. */
  double spc;         /**< Samples per chip, sample_rate / chip_rate:
                           at least one, not necessarily whole
                           (config).                               */
  int m;              /**< PSK order, 2 (config).                    */
  int differential;   /**< MpskReceiver's differential demap flag
                           (config).                               */
  size_t segments;    /**< The live-tracking Dll's partial correlations per
                            code period (refine_segments is the refine
                            collector's). */
  size_t sps;         /**< MpskReceiver's samples per symbol.             */
  int    n;           /**< MpskReceiver's terminal outputs per symbol
                           (`m_out`: even, 2..8).                         */
  double chip_rate;   /**< Chip rate, Hz (config).                   */
  double symbol_rate; /**< Data-symbol rate, Hz (config).            */
  double bn_carrier;  /**< Config: the pre-despread carrier loop's
                           bandwidth, dp_async_dsss_receiver_carrier_bn()
                           at cn0_dbhz, set by create() and restored by
                           it (not in the blob: cn0_dbhz has no mutator). */
  double car_gamma;   /**< Config: the carrier loop's update SNR at
                           cn0_dbhz, linear (C/N0 over a code period): the
                           unit denominator's clamp and the block lock's
                           sizing read it. Set and restored by create(). */
  int      car_order; /**< Config: the carrier loop's order: 3 where
                           doppler_rate is above 0 and the fine hand-over is
                           on, 2 otherwise and in a pool. Set by create();
                           a blob of the other order is refused. */
  uint32_t car_blk;   /**< Config: the carrier block lock's length, updates,
                           det_ratio_lock_len() at car_gamma and the loop's
                           jitter (0: no block reaches Pd, the EMA decides).
                           Set and restored by create(). */
  uint32_t car_up;    /**< Config: its blocks in a row to declare.       */
  uint32_t car_down;  /**< Config: its blocks in a row to drop.          */
  double   cn0_dbhz;  /**< Design C/N0 -- feeds both Acquisition's own
                            sizing and (derated) CarrierAcquisition's
                            design_snr on every refine-chain (re)build. */
  double pfa;         /**< Also CarrierAcquisition's own pfa.             */
  double pd;          /**< Also CarrierAcquisition's own pd.              */

  /* Refine-stage tuning, fixed at construction (see each on
   * dp_async_dsss_receiver_create(), which says which act only with the
   * fine estimate off). */
  double refine_max_error_db;       /**< Max async-lookback correlation
                                         loss sizing refine_segments,
                                         dB.                         */
  size_t refine_samples_per_symbol; /**< CarrierAcquisition's rate, in
                                         samples per symbol.         */
  double refine_design_margin_db;   /**< Derating of cn0_dbhz into
                                         CarrierAcquisition's
                                         design_snr, dB.             */
  size_t refine_n_fft;              /**< CarrierAcquisition's block
                                         size.                       */
  size_t refine_zero_pad;           /**< CarrierAcquisition's zero
                                         pad.                        */
  bool refine_sequential;           /**< CarrierAcquisition's
                                         sequential mode.            */
  size_t refine_max_n_blocks;       /**< Cap on the refine dwell,
                                         blocks.                     */
  size_t refine_min_blocks;         /**< Floor on the refine's dwell, in blocks
                                         (default 7). The refine's detection
                                         sizing needs fewer blocks the higher the
                                         C/N0, but the estimate the carrier chain
                                         must pull in from does not sharpen with
                                         it (#1265). Set with
                                         set_refine_min_blocks(), which carries
                                         the measurement. */
  double carrier_freq_hz; /**< nominal RF carrier, Hz; > 0 enables the
                               carrier->code rate aiding, 0 = off (config,
                               not running state -- restored by create). */

  int    state; /**< One of the DP_ASYNC_DSSS_RX_SEARCHING .. _LOST values.  */
  double fade_hold_s;         /**< Config: both flags down for longer
                                      than this is "gone"; 0 = never.  */
  uint64_t fade_hold_samples; /**< fade_hold_s at the input rate. */
  double   sample_rate;       /**< Config: the input rate, Hz.     */
  bool     reacquire;            /**< Config: release on symbol lock alone
                                      and reset to searching, never lost
                                      (see dp_async_dsss_receiver_create()). */
  bool refine;                   /**< Config: a seed refines its Doppler
                                      before tracking; false hands the
                                      seed straight to tracking (see
                                      dp_async_dsss_receiver_create()). */
  uint64_t state_samples;        /**< Running: samples fed since the
                                      current state was entered.       */
  double code_only_s;            /**< Config: the code-only window, seconds
                                      (create()'s; restored by create).        */
  double   doppler_rate; /**< Config: the searcher's rate bound, Hz/s. */
  uint64_t samples_in;   /**< Running: input samples fed since create.
                              Never reset: every receiver in a pool is
                              fed every sample from create, so this IS
                              the shared sample count the searchers'
                              dwells align to.                         */
  bool align_pending;    /**< Running: the searcher was reset and
                              discards search samples to the next
                              multiple of `coherent_bins * code_bins`
                              before its next dwell starts.           */

  /* The search's own rate. The engine runs at the rate where one code
   * period is dp_correlator_period_samples(code_len) samples (a power of two:
   * its transforms are that long); refine and tracking run at the
   * caller's. `srch_rs` resamples the input to it while searching and
   * is NULL when the caller already feeds that rate. Search sample j
   * since the resampler last restarted carries input index
   * `srch_origin + j / srch_ratio - dp_resamp_get_execute_delay()` (resamp's
   * own contract), which is how a hit's position is mapped back. */
  dp_resamp_state_t *srch_rs; /**< Owned search-path resampler, or
                                NULL at the search rate already.  */
  double          srch_ratio; /**< Search rate over input rate, as
                                   srch_rs runs it
                                   (dp_resamp_get_actual_rate()).    */
  float _Complex *srch_buf;   /**< Owned scratch: one call's input,
                                   resampled.                        */
  size_t   srch_cap;          /**< Capacity of srch_buf, samples.    */
  uint64_t *srch_place;       /**< Owned scratch: the input sample each
                                   of the search's is on, for its
                                   records; grown while attached.    */
  size_t   srch_place_cap;    /**< Capacity of srch_place.           */
  uint64_t srch_origin;       /**< Running: input index (of
                                   samples_in) the resampler last
                                   restarted at.                     */
  uint64_t srch_n;            /**< Running: search samples produced
                                   since srch_origin.                */
  /* The hand-off maps a hit to input index t, which the resampler's lag
   * puts a few samples BEHIND the call that reports it. The last
   * srch_hist_cap input samples are kept while searching, so the live
   * chain starts at ceil(t) exactly whatever the chunking (#2042's
   * invariance). Empty at the search rate. */
  float _Complex *srch_hist;     /**< Owned: the last input samples.  */
  size_t          srch_hist_cap; /**< ceil(resampler delay) + 3; 0 at
                                      the search rate.                */
  size_t srch_hist_len;          /**< Running: live samples held.     */
  size_t srch_warm;              /**< Search samples a restarted
                                      resampler fills with its filter's
                                      start-up: no dwell starts before
                                      them. 0 at the search rate.     */
  size_t rank;   /**< set_rank(): which surviving peak of a dwell the
                      search takes, 0 = the strongest.               */
  size_t n_excl; /**< set_exclusions(): code phases held.            */
  double excl[DP_ASYNC_DSSS_RX_MAX_EXCLUSIONS]; /**< those phases, chips,
                      in [0, code_len), the status() convention.     */
  uint64_t excl_at; /**< samples_in when they were set: the sample they
                        name, which a dwell decided later carries them
                        from.                                          */
  bool pooled;      /**< set_pooled(): not holding means idle, not
                         searching (§6 of the design page).        */
  size_t pick_want; /**< set_search_only(): picks a dwell reports
                         instead of seeding itself; 0 = a normal
                         receiver.                                  */
  size_t n_picks;   /**< Picks waiting for take_picks().           */
  double pick_phase[DP_ASYNC_DSSS_RX_MAX_PEAKS];     /**< each pick's code
                              phase, chips, at the sample after the call
                              that found it -- seed()'s convention for
                              a receiver fed the same samples.          */
  double   pick_doppler[DP_ASYNC_DSSS_RX_MAX_PEAKS]; /**< its Doppler, Hz. */
  double   pick_cn0[DP_ASYNC_DSSS_RX_MAX_PEAKS];     /**< its C/N0, dB-Hz. */
  uint64_t pick_at[DP_ASYNC_DSSS_RX_MAX_PEAKS];      /**< its phase's sample,
                                 samples_in at the end of that call:
                                 take_picks() carries the phase from there. */
  uint64_t refused_hits;           /**< Hits refused as seeds, and seeds
                                        the refine declined, since create
                                        or reset. In
                                        the blob with state_samples, so a
                                        resumed receiver's status matches an
                                        unbroken run's.                  */
  int ho_src;                      /**< DP_ASYNC_DSSS_RX_HO_*: which estimate
                                        the live chain was built from,
                                        NONE again at every seed. In the
                                        blob, so a resumed receiver reports
                                        the hand-over it made.           */
  uint64_t both_down_samples;      /**< Running: consecutive samples fed
                                        while tracking with BOTH lock
                                        flags down -- the release clock;
                                        lost keeps it counting. With
                                        reacquire it counts the symbol
                                        lock flag alone.                 */
  int had_lock;                    /**< Running: both lock flags have been
                                        up since the hand-over. After that
                                        both down holds both loops
                                        (dp_dll_set_coast,
                                        dp_carrier_nda_set_coast)
                                        so a departed emitter's
                                        receiver cannot free-run onto a
                                        neighbour's code (#1271).        */

  double seed_chip_phase;     /**< The seed's chip phase; the live
                                    chain starts from it advanced by
                                    the clock dilation over the
                                    refine, not from wherever the
                                    refine-stage Dll drifted.         */
  double seed_doppler_hz_est; /**< Original (unrefined) handoff Doppler
                                    estimate.                        */
  double doppler_hz_est;      /**< The seed's Doppler while refining;
                                    the refine's value once tracking.
                                    A refused hand-over zeroes both, as
                                    reset() does.                    */
  double cn0_dbhz_est;        /**< The seed's C/N0 estimate (its own
                                    hit's, or an outside seed's);
                                    nothing refreshes it.             */

  /* The symbol lock's size (the DP_ASYNC_DSSS_RX_SYM_LOCK_PFA note), which
   * every demodulator built takes. */
  uint32_t sym_blk;  /**< Config: symbols a block.                      */
  uint32_t sym_up;   /**< Config: blocks in a row to declare.           */
  uint32_t sym_down; /**< Config: blocks in a row to drop.              */

  /* Telemetry: the attach REQUEST, kept because a new grid
   * (configure_chain_raw()) replaces the loops -- those are attached
   * from here (dp_async_dsss_receiver_set_telemetry). Borrowed, and never
   * in a blob: a handle to the outside world is not state. */
  dp_tlm_t *tlm;                         /**< NULL = detached.          */
  char      tlm_prefix[DP_TLM_NAME_MAX]; /**< The attach's prefix.      */
  uint32_t  tlm_decim;                   /**< The attach's decimation.  */
  int32_t   tlm_state;      /**< "<prefix>.state" id, -1 detached.      */
  int32_t   tlm_handover;   /**< "<prefix>.handover_hz" id, -1 detached.*/
  int32_t   tlm_refused;    /**< "<prefix>.refused" id, -1 detached.    */
  int32_t   tlm_fine_hz;    /**< "<prefix>.ref_fine.hz" id.              */
  int32_t   tlm_fine_snr;   /**< "<prefix>.ref_fine.snr_db" id.          */
  int32_t   tlm_fine_n;     /**< "<prefix>.ref_fine.n" id.               */
  int32_t   tlm_fine_i;     /**< "<prefix>.ref_fine.i" id.               */
  int32_t   tlm_fine_q;     /**< "<prefix>.ref_fine.q" id.               */
  int32_t   tlm_fine_fill;  /**< "<prefix>.ref_fine.fill" id.            */
  int32_t   tlm_fine_thr;   /**< "<prefix>.ref_fine.thr_db" id.          */
  int32_t   tlm_acq_fill;   /**< "<prefix>.acq.fill" id.                 */
  /* The fine hand-over (dp_async_dsss_receiver_fine_design()). Config,
     set and restored by create(): fine_on, fine, fine_cap, fine_ppe.
     Running, in the blob: fine_n and fine_buf. */
  int                           fine_on;  /**< 0 where the design refuses.  */
  dp_async_dsss_receiver_fine_t fine;     /**< the design at create.        */
  dp_ppe_state_t               *fine_ppe; /**< Owned, sized fine_cap.       */
  float _Complex               *fine_buf; /**< Owned: the squared sums.     */
  size_t                        fine_cap; /**< sums the dwell can produce.  */
  size_t                        fine_n;   /**< sums so far this refine.     */
  double  fine_hz;        /**< the last fine estimate, Hz (NAN: none).       */
  double  fine_snr_db;    /**< its snr_db.                                   */
  int32_t tlm_phase_car;  /**< "<prefix>.phase.car" id, -1 detached.  */
  int32_t tlm_phase_code; /**< "<prefix>.phase.code" id, -1 detached. */
  int32_t tlm_cn0;        /**< "<prefix>.cn0" id, -1 detached.        */
  int32_t tlm_ho_src;     /**< "<prefix>.ho_src" id, -1 detached.     */
  int32_t tlm_had_lock;   /**< "<prefix>.had_lock" id, -1 detached.   */
  int32_t tlm_coast;      /**< "<prefix>.coast" id, -1 detached.      */
  int32_t tlm_hold;       /**< "<prefix>.hold" id, -1 detached.       */
  int32_t tlm_release;    /**< "<prefix>.release" id, -1 detached.    */

  /* The live chain starts a whole number of periods from the hand-off, and
   * CarrierAcquisition's refine decides up to its chain's lag past that, so
   * the start can lie in input an earlier call already passed (#2974). The
   * last refine_hist_cap refine samples are kept, a ring, so the start is
   * reached at any chunking. The cap is the most the refine decides past
   * its estimate, from the configuration at create: how far the refine
   * RateConverter's output count can trail its input
   * (dp_RateConverter_get_count_lag(), in partials of code_len * spc /
   * refine_segments samples each; 0 with fine_on, which has no
   * RateConverter), plus one partial of Dll framing, one
   * code period of the estimate's round-up and one tsamps block of the
   * refine's own. Running state: it travels in the blob (v17). Held for
   * the receiver's lifetime, up to ~38 KiB (Gold-1023 at 2 samples a
   * chip). Last in the struct, so every field the search and tracking
   * touch keeps the offset it had before the ring. */
  float _Complex *refine_hist;      /**< Owned ring, refine_hist_cap. */
  size_t          refine_hist_cap;  /**< Config: derived at create.   */
  size_t          refine_hist_len;  /**< Running: samples held.       */
  size_t          refine_hist_head; /**< Running: the next write.     */

  /** Owned: where each symbol sits on the input clock
   * (async_dsss_receiver_private.h). */
  struct dp__adr_strobes *strobes;
  /** Owned: the frame reader and its newest symbol's place; NULL: none. */
  struct dp__adr_frames *frames;
  /* The epoch count, "<prefix>.epoch.n" (doppler#4079).
   * Telemetry scratch, never in a blob: it runs only while attached. */
  int32_t tlm_epoch_n; /**< "<prefix>.epoch.n" id, -1 detached.        */
  int64_t ep_n;        /**< The last placed epoch's number.            */
  int64_t ep_last;     /**< The last number reported, placed or not.   */
  double  ep_t;        /**< Where that placed epoch closed, an
                            input-sample time.                         */
  int ep_free;         /**< 1: no despreader runs and the count is on
                            the nominal period; 2: one has started and
                            closed nothing yet; 0: on its closes.      */
  dp_tlm_event_t tlm_call; /**< A call: what counts the input.         */
  dp_tlm_event_t tlm_period;   /**< A tracked period begins.            */
  dp_tlm_event_t tlm_epoch;    /**< An epoch closes.                    */
  dp_tlm_event_t tlm_sum;      /**< The refine has one more sum.        */
  dp_tlm_event_t tlm_estimate; /**< It has made its estimate.           */
  dp_tlm_event_t tlm_status;   /**< A nominal code period begins, or the
                                    state changes.                      */
  uint64_t tlm_due;            /**< The next period's first sample.     */
  int      tlm_state_was;      /**< The state last reported.            */
  int      tlm_parts;          /**< 1: with the phases, 2: the fill.    */
  double   tlm_said[5];        /**< The status's states, as reported.   */
  unsigned tlm_flags;          /**< The period's flags, as reported.    */
  int32_t tlm_pol_known; /**< "<prefix>.polarity_known" id, -1 detached. */
  dp_tlm_event_t tlm_desp; /**< A sum of the period's despread signal. */
  int32_t tlm_desp_i;    /**< "<prefix>.despread.i" id, -1 detached.   */
  int32_t tlm_desp_q;    /**< "<prefix>.despread.q" id, -1 detached.   */
  dp_tlm_event_t tlm_decided; /**< The code lock has decided.          */
  uint64_t cn0_seen;     /**< The decisions reported.                  */
  int64_t *refine_at;  /**< Owned: track_at's, for the refine's Dll.   */
  int64_t tlm_off;     /**< The context's index less the receiver's own
                            count of input samples, for this call.     */
  int64_t *track_at;   /**< Owned: the input sample each of the live
                            Dll's outputs closed on, from the period's
                            first; track_dll_out_cap of them.          */
  uint64_t *track_place; /**< Owned: the context's index of the partial
                            that brought each of rc's outputs;
                            track_rc_out_cap of them.                  */
  uint64_t call_in0;   /**< The steps() call's first sample, absolute:
                            the record's stamp, by the convention every
                            once-a-call probe here keeps.              */

  /* The code-only reference (configure_reference(), v25). Applied to the
   * wrapper's output, so held and tracked symbols are both covered. Last
   * in the struct, so every field above keeps its offset. */
  size_t ref_win;           /**< Config: window_len, 0 = off (a reject
                                 key in the blob).                     */
  size_t ref_span;          /**< Config: min(window_len, REF_SPAN), the
                                 decisions scanned.                    */
  size_t ref_k;             /**< Config: transition threshold at
                                 ref_span.                             */
  float _Complex *ref_buf;  /**< Owned ring of ref_span raw outputs.   */
  size_t          ref_len;  /**< Running: ring entries filled.         */
  size_t          ref_head; /**< Running: next write.                  */
  int             ref_pol;  /**< Running: +1, or -1 when the window
                                 summed negative (the flip applied).   */
  int    ref_known;         /**< Running: 1 when a window has been found
                                 since the symbol flag last rose.      */
  size_t ref_trans;         /**< Running: adjacent decision pairs that
                                 differ among the live entries. Derived
                                 from the ring on set_state().          */

  /* What a seed restores, sized once. */
  size_t refine_det_blocks; /**< Config: the dwell CarrierAcquisition's
                                 detection sizing asks for, blocks,
                                 before the floor and the cap. Set by
                                 create(); 0 with fine_on, which has no
                                 such sizing.                         */
  /* The live Dll's code-lock rule as sized for the grid, which every
   * seed restores. Derived with the grid, so not in the blob. */
  dp_lockdet_rule_t code_rule;       /**< Its levels and counts.        */
  size_t            code_n_looks;    /**< Its looks a decision.         */
  double            code_lock_alpha; /**< Its noise reference's EMA.    */
} dp_async_dsss_receiver_state_t;

  /**
   * @brief Receive the CCSDS 415.1-B-1 link and read its frames:
   *        `AsyncDsssReceiver(code)` is the whole call.
   *
   * Every other argument changes something about that link: its rates, its
   * carrier and Doppler, its frame, or how the receiver searches and lets go.
   * The receiver starts out searching.
   *
   * The `refine_*` defaults are sized to close the specification's 4-5 dB,
   * 500 Hz/s combined scenario as they are; a power user can override each
   * one.
   *
   * Three of them, `refine_design_margin_db`, `refine_zero_pad` and
   * `refine_sequential`, are CarrierAcquisition's alone, and act only where
   * the refine runs it: where the fine estimate is off, which is M other than
   * 2 or a design with no dwell under the cap. With the fine estimate on they
   * change nothing.
   *
   * The call runs the search and the fine estimate once each on zeros, so that
   * the first use of their memory is paid here and not by the push that ends
   * the first dwell or the one that starts tracking (doppler#4048). At the
   * CCSDS 415.1-B-1 point that is about a fifth of the call: 47 ms with it and
   * 39 without at 2.2 GHz, 56 and 45 at 2.8 GHz, on one x86-64 machine (the
   * benchmark's `create[...]` rows). To start over, reset() a receiver rather
   * than create another. Where the fine estimate searches chirp rates, its
   * run starts its threads (set_threads()); the search's starts none. Nothing
   * a caller can read is changed by either.
   *
   * @param code                       Spreading code, one 0/1 chip per
   *                                   element (0 -> +1, 1 -> -1 BPSK; only
   *                                   the low bit is used, so pass 0/1, not
   *                                   +/-1).
   * @param code_len                   Chips in `code`.
   * @param chip_rate                  Chip rate, Hz. 0 takes the CCSDS
   *                                   415.1-B-1 one, 31/21216 of
   *                                   @p carrier_freq_hz, and is refused
   *                                   without a carrier.
   * @param symbol_rate                Data-symbol rate, Hz: finite, > 0,
   *                                   at most `chip_rate`, and at most
   *                                   2^20 Dll partials per symbol at
   *                                   `segments`.
   * @param sample_rate                The rate of the samples pushed,
   *                                   Hz: any ratio to @p chip_rate of
   *                                   at least one. 0 is two samples a
   *                                   chip, or DP_CCSDS_415_FS where
   *                                   @p chip_rate is 0 too. Refine and
   *                                   tracking run at this rate. The
   *                                   search runs at it too when one code
   *                                   period is a whole number of samples
   *                                   (dp_correlator_search_period()); a
   *                                   fractional period is resampled, for
   *                                   the search alone, to a power of
   *                                   two.
   * @param m                          PSK order: 2 (BPSK). Any other is
   *                                   refused, and @p why names it: QPSK
   *                                   and 8PSK are not supported yet
   *                                   (doppler#4159). For those, despread
   *                                   the signal and give the result to
   *                                   MpskReceiver, which decodes both.
   * @param cn0_dbhz                   Design C/N0, dB-Hz; 0 is an Es/N0
   *                                   of 4 dB at @p symbol_rate. It
   *                                   feeds BOTH the embedded search's
   *                                   own sizing AND (derated by
   *                                   `refine_design_margin_db`)
   *                                   CarrierAcquisition's `design_snr`,
   *                                   AND the fine estimate's dwell.
   * @param pfa                        Acquisition false-alarm target;
   *                                   default 1e-3. Also CarrierAcquisition's
   *                                   own `pfa`.
   * @param pd                         Acquisition detection-probability
   *                                   target; default 0.9. Also
   *                                   CarrierAcquisition's own `pd`.
   * @param doppler_uncertainty        One-sided Doppler search half-range,
   *                                   Hz; default 100.0.
   * @param segments                   Live-tracking Dll's own segments;
   *                                   default 4.
   * @param sps                        MpskReceiver's samples/symbol;
   *                                   default 8.
   * @param differential                MpskReceiver's differential demap;
   *                                   default 0 (coherent). It acts in
   *                                   MpskReceiver's bits(), which this
   *                                   object does not offer, so steps()'
   *                                   symbols are the same either way
   *                                   (#2471).
   * @param refine_max_error_db        Max tolerable async-lookback
   *                                   correlation-power loss driving the
   *                                   refine-stage collection Dll's
   *                                   coherent-I&D window count via
   *                                   dp_dll_lookback_segments(). Oversampling
   *                                   the epoch is required for the
   *                                   asynchronous data: the residual
   *                                   carrier rides a ~symbol_rate-wide
   *                                   data-modulated spectrum, so segments>1
   *                                   (the default yields 10)
   *                                   samples it above Nyquist; segments=1
   *                                   undersamples and aliases it. Default
   *                                   0.5.
   * @param refine_samples_per_symbol  With `refine_n_fft`, the refine's
   *                                   block, its unit of time: `refine_n_fft
   *                                   / refine_samples_per_symbol` symbols
   *                                   (16 by default, 5.33 ms at 3 ksym/s).
   *                                   Also CarrierAcquisition's operating
   *                                   rate, this * symbol_rate; default 4.
   * @param refine_design_margin_db    Fine estimate off only: derating of
   *                                   cn0_dbhz before CarrierAcquisition's
   *                                   design_snr; default 14.0.
   * @param refine_n_fft               With `refine_samples_per_symbol`, the
   *                                   refine's block. Also
   *                                   CarrierAcquisition's own block size;
   *                                   default 64.
   * @param refine_zero_pad            Fine estimate off only:
   *                                   CarrierAcquisition's own zero_pad;
   *                                   default 8.
   * @param refine_sequential          Fine estimate off only:
   *                                   CarrierAcquisition's sequential
   *                                   mode; default false -- its early
   *                                   per-block test fires on far too
   *                                   little averaging at the specification's Es/N0
   *                                   floor (as few as 4 blocks, 150-200+
   *                                   Hz off), so false waits the full
   *                                   design_snr-derived dwell.
   * @param refine_max_n_blocks        Cap on the dwell, blocks, with either
   *                                   estimator (the fine estimate is off
   *                                   where its design needs more), and
   *                                   CarrierAcquisition's give-up cap in
   *                                   sequential mode; default 100000.
   * @param carrier_freq_hz            Nominal RF carrier frequency, Hz,
   *                                   enabling carrier->code aiding; 0.0
   *                                   (default) = off. When > 0, the coupled
   *                                   code-rate Doppler
   *                                   (carrier_offset/carrier_freq) is fed to
   *                                   the tracking Dll via dp_dll_set_rate_aid()
   *                                   so the code loop rides a dilated clock
   *                                   the discriminator alone can't pull in
   *                                   at low SNR. Set to the receiver's own
   *                                   downlink RF frequency for a
   *                                   physically-coupled Doppler capture.
   *                                   Coupled, it is above half the sample
   *                                   rate (dp_correlator_carrier_freq_ok()).
   * @param fade_hold_s             Release rule: both lock flags down,
   *                                   continuously, for longer than this
   *                                   many seconds puts the receiver in
   *                                   the lost state (see get_lost()).
   *                                   Size it past the longest fade the
   *                                   link must ride. The clock also runs
   *                                   from the first tracking sample,
   *                                   when neither flag is up yet, so a
   *                                   hand-off that never locks is
   *                                   released too. Until the first lock
   *                                   the interval is longer by the symbols
   *                                   the symbol lock needs to declare
   *                                   (get_sym_lock_rule()'s run of blocks),
   *                                   so a short one still lets it, and a
   *                                   track that never locks is released
   *                                   that much later than this. Default
   *                                   0.0 = never -- the exit is then
   *                                   reset().
   * @param reacquire                  Release on symbol lock alone, and
   *                                   search again by itself. With it set,
   *                                   the release clock counts samples of
   *                                   tracking with the SYMBOL lock flag
   *                                   down (code lock is not consulted),
   *                                   and when it passes fade_hold_s the
   *                                   receiver resets itself to searching
   *                                   instead of entering lost: it never
   *                                   waits for reset(). A pool of
   *                                   receivers that are always online
   *                                   uses it. The clock runs from the
   *                                   first tracking sample, as above, so
   *                                   a track that never locks (a noise
   *                                   false alarm) is released too; size
   *                                   fade_hold_s past the loops' pull-in,
   *                                   or a slow lock is released before it
   *                                   comes. Requires a
   *                                   fade_hold_s of at least one input
   *                                   sample, since a release that never
   *                                   fires would never search again; a
   *                                   blob in the lost state is refused by
   *                                   set_state(). Default false: the
   *                                   release rule above.
   * @param frame        What a frame of the signal looks like, or NULL for
   *                     symbols only. The receiver copies it, and reads the
   *                     frames out of its own symbols: frames(),
   *                     frame_data() and fer(). The gap a frame opens with
   *                     is code alone, and is used twice. It sets how deep
   *                     the search goes: `code_only_epochs =
   *                     floor(gap / symbol_rate * chip_rate / code_len) - 1`
   *                     (at least 1), and `coherent_bins = D`, at most
   *                     `(code_only_epochs + 1)/2`, rounded down to a
   *                     7-smooth length (dp_correlator_create_continuous()).
   *                     And it gives the symbols their sign, as
   *                     dp_async_dsss_receiver_configure_reference() does,
   *                     where it is long enough to: they can turn over once,
   *                     when the sign is decided, so read
   *                     `polarity_known`. NULL, or a frame with no
   *                     gap: D = 1, and the symbols' sign is not known.
   * @param doppler_rate  Doppler rate in Hz/s, >= 0 and finite, that the
   *                      slow-time depth is bounded against: at most
   *                      `f_epoch / sqrt(2 * doppler_rate)` epochs
   *                      (dp_correlator_create_continuous()). Default 0: the
   *                      window is the only bound. Above 0, with @p refine,
   *                      it also makes the carrier loop third order, which
   *                      follows a steady rate with no lag, and the refine
   *                      searches the rate wherever the loop could not start
   *                      without it. A faster carrier than this is outside
   *                      what the receiver is built for. With no refine to
   *                      start it, the loop is second order, and a rate
   *                      steeper than
   *                      dp_async_dsss_receiver_max_doppler_rate() is refused.
   * @param refine  Whether a seed refines its Doppler before tracking. True
   *                (the default): a seed enters refining, the residual is
   *                estimated over the refine's dwell, and tracking starts
   *                from the refined Doppler (the `refine_*` parameters).
   *                False: a seed builds the tracking chain at once, at the
   *                seed's own sample, from the seed's code phase and
   *                Doppler; the receiver goes from searching (or idle) to
   *                tracking and never reads refining, and the `refine_*`
   *                parameters are unused. The Doppler handed over is the
   *                search's: the block's mean, within one Doppler row of
   *                it, since the peak is one of the rows bracketing it and
   *                at a near tie noise decides which, not always the nearer
   *                one; so within a row plus `doppler_rate` times half the
   *                dwell (`coherent_bins` code periods) of the Doppler at
   *                the hand-over sample. Past half a row, the carrier loop
   *                meets it outside its budgeted edge, and its lock time is
   *                the pull-in's, not the budget's (the design page, §2.3).
   *                False is sized on the nearer row: it is accepted only
   *                while half the search's Doppler row, `chip_rate /
   *                (2 * code_len * coherent_bins)`, is inside the carrier
   *                loop's acquisition bound,
   *                DP_ASYNC_DSSS_RX_CARRIER_PULLIN_HZ: that is
   *                `coherent_bins >= DP_ASYNC_DSSS_RX_NO_REFINE_MIN_BINS(bn)`,
   *                with `bn` the receiver's carrier bandwidth
   *                (dp_async_dsss_receiver_carrier_bn()): 25 at 0.04, at any
   *                chip rate. A receiver configured outside it (a one-epoch
   *                search, D = 1, among them) is refused, and a blob in the
   *                refining state is refused by set_state(). The name is a
   *                placeholder (async-dsss-receiver.md §4.4).
   * @param max_errors     Leave it at -1. Most wrong bits a frame's marker
   *                       may have and still be found; -1 works it out from
   *                       the frame. dp_frame_reader_create()'s.
   * @param target_errors  Leave it at 0. Bad frames after which `enough`
   *                       reads true; 0 is #DP_BER_TARGET_ERRORS.
   * @param conf           Leave it at 0. Confidence of fer()'s interval; 0 is
   *                       #DP_BER_CONF. With @p frame NULL, a value given
   *                       for any of these three is refused.
   * @param why    Where a refusal's sentence goes: it names the argument,
   *               the value given and what is taken instead. NULL when the
   *               object is built. Good until
   *               this thread's next refusal. May be NULL.
   * @return A new receiver, searching; NULL on an invalid argument,
   *         including reacquire with a fade_hold_s under one sample,
   *         refine false with coherent_bins under 25, a @p doppler_rate a
   *         second-order carrier loop cannot hold, with refine a fine
   *         hand-over whose estimate would cover more than
   *         #DP_ASYNC_DSSS_RX_FINE_MAX_POINTS points
   *         (dp_async_dsss_receiver_fine_design()'s `too_costly`), and a
   *         symbol shorter than a code period (`symbol_rate * code_len >
   *         chip_rate`): the pre-despread carrier loop forms its error,
   *         once a code period, from one coherent sum over the code-period
   *         window the Dll's look-back picks (dp_dll_get_window_sum()),
   *         which is free of data transitions only while a symbol spans a
   *         code period (async-dsss-receiver.md §4.4).
   * @code
   * >>> import numpy as np
   * >>> from doppler.dsss import AsyncDsssReceiver
   * >>> from doppler.wfm import Gold
   * >>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
   * >>> rx = AsyncDsssReceiver(code, chip_rate=3.069e6, symbol_rate=2700.0,
   * ...                        sample_rate=6.138e6, doppler_uncertainty=500.0,
   * ...                        frame=None)
   * >>> (rx.tracking, rx.refining, rx.lost)       # searching
   * (0, 0, 0)
   *
   * With `refine` false a seed goes straight to tracking; that needs a
   * search at least 1 / bn code periods deep (bn the carrier loop's;
   * DP_ASYNC_DSSS_RX_NO_REFINE_MIN_BINS), here from a frame that opens with
   * 270 symbols, 0.1 s, of code alone:
   *
   * >>> from doppler.wfm import Ccsds415Frame
   * >>> fast = AsyncDsssReceiver(code, chip_rate=3.069e6, symbol_rate=2700.0,
   * ...                          sample_rate=6.138e6, doppler_uncertainty=500.0,
   * ...                          frame=Ccsds415Frame(gap_sym=270),
   * ...                          refine=False)
   * >>> fast.coherent_bins
   * 150
   * >>> fast.seed(chip_phase=512.25, doppler_hz_est=-150.0, cn0_dbhz_est=48.0)
   * >>> (fast.tracking, fast.refining, fast.doppler_hz)
   * (1, 0, -150.0)
   * >>> try:                                       # one epoch deep: refused
   * ...     AsyncDsssReceiver(code, chip_rate=3.069e6, symbol_rate=2700.0,
   * ...                       sample_rate=6.138e6, frame=None, refine=False)
   * ... except ValueError:
   * ...     print("refused")
   * refused
   *
   * @endcode
   */
  dp_async_dsss_receiver_state_t *dp_async_dsss_receiver_create_why (
      const uint8_t *code, size_t code_len, double chip_rate,
      double symbol_rate, double sample_rate, int m, double cn0_dbhz,
      double pfa,
      double pd, double doppler_uncertainty, size_t segments, size_t sps,
      int differential, double refine_max_error_db,
      size_t refine_samples_per_symbol, double refine_design_margin_db,
      size_t refine_n_fft, size_t refine_zero_pad, bool refine_sequential,
      size_t refine_max_n_blocks, double carrier_freq_hz,
      double fade_hold_s, bool reacquire, const dp_wfm_frame_desc_t *frame,
      double doppler_rate, bool refine, int max_errors, size_t target_errors,
      double conf, const char **why);

  /**
   * @brief dp_async_dsss_receiver_create_why() without the sentence: the same
   *        receiver, and NULL in the same cases.
   *
   * @param code,code_len           The code and its length, chips.
   * @param chip_rate,symbol_rate,sample_rate  The rates, Hz.
   * @param m                       PSK order: 2 (BPSK).
   * @param cn0_dbhz,pfa,pd         The design point.
   * @param doppler_uncertainty     Half the searched span, Hz.
   * @param segments,sps            The tracking chain's grid.
   * @param differential            Differential demap.
   * @param refine_max_error_db,refine_samples_per_symbol  The refine's.
   * @param refine_design_margin_db,refine_n_fft,refine_zero_pad  The refine's.
   * @param refine_sequential,refine_max_n_blocks  The refine's.
   * @param carrier_freq_hz         The carrier, Hz; 0 for none.
   * @param fade_hold_s,reacquire  The release rule.
   * @param frame                   What a frame looks like; NULL for none.
   * @param doppler_rate            The Doppler rate bound, Hz/s.
   * @param refine                  Refine before tracking.
   * @param max_errors,target_errors,conf  The frame reader's; -1, 0 and 0
   *                                leave them alone.
   * @return The receiver, or NULL where dp_async_dsss_receiver_create_why()
   *         refuses.
   */
  dp_async_dsss_receiver_state_t *dp_async_dsss_receiver_create (
      const uint8_t *code, size_t code_len, double chip_rate,
      double symbol_rate, double sample_rate, int m, double cn0_dbhz,
      double pfa,
      double pd, double doppler_uncertainty, size_t segments, size_t sps,
      int differential, double refine_max_error_db,
      size_t refine_samples_per_symbol, double refine_design_margin_db,
      size_t refine_n_fft, size_t refine_zero_pad, bool refine_sequential,
      size_t refine_max_n_blocks, double carrier_freq_hz,
      double fade_hold_s, bool reacquire, const dp_wfm_frame_desc_t *frame,
      double doppler_rate, bool refine, int max_errors, size_t target_errors,
      double conf);

  /**
   * @brief Receive the CCSDS 415.1-B-1 link and read its frames, with only
   *        the settings that link leaves open.
   *
   *        It is built for the specification
   *        point: 3,000 symbols a second by default, a +/-1,500 Hz search,
   *        Doppler rate R_env, the code-only opening of a frame as the gap,
   *        and the chip rate the carrier sets. The carrier lock is designed
   *        at the Es/N0 4 dB floor whatever level the signal arrives at,
   *        since a receiver is built once, for its weakest signal. From
   *        when every lock flag is up and the polarity is declared, until
   *        a cycle or symbol slip, the bit error rate of its data symbols
   *        is within 1 dB of the BPSK bound Q(sqrt(2 Es/N0)): at 99%
   *        confidence at each of 2.2 and 2.8 GHz and Es/N0 4, 5, 6 and
   *        7 dB, with the carrier moving at R_env, in an 11 or 12 MSa/s
   *        capture; at another rate it is not measured. The code-only
   *        opening of a frame, which reads closer to the bound, is not
   *        counted. How often and how soon it locks, and how often it
   *        slips, are no part of that figure. Every method is
   *        AsyncDsssReceiver's, and the numbers are
   *        doppler/ccsds/ccsds_415.h's.
   *
   * It is the `Ccsds415Receiver` view: dp_async_dsss_receiver_create() with
   * the arguments dp_ccsds_415_rx() fills, the one table of them, its chip
   * rate dp_ccsds_415_chip_rate() at @p carrier_freq_hz. It is the receiver
   * the harnesses measure at this point
   * (docs/design/async-dsss-receiver-measurements.md), the loss by
   * `validate_async_dsss_receiver_ber`. It reads the point's frame,
   * dp_ccsds_415_frame_default(), and holds on for #DP_CCSDS_415_FADE_HOLD_S
   * when the signal disappears, then searches again by itself;
   * dp_async_dsss_receiver_set_fade_hold_s() changes that time. For another
   * frame, or any other setting, build an AsyncDsssReceiver.
   *
   * @param code             The mission's spreading code, one chip a
   *                         byte (0/1): 1,023 chips, the point's Gold code
   *                         length. Any other length is refused.
   * @param code_len         Its length; must be #DP_CCSDS_415_SF.
   * @param carrier_freq_hz  The carrier, F_fwd: 2.2 to 2.8 GHz at the
   *                         point. It sets the chip rate and the carrier
   *                         loop's code aid. Built from
   *                         DP_CCSDS_415_RX_FC_MIN() at @p symbol_rate
   *                         to #DP_CCSDS_415_RX_FC_MAX at @p sample_rate.
   * @param sample_rate      The rate of the samples steps() is fed, complex
   *                         samples a second: 11 MSa/s (#DP_CCSDS_415_FS)
   *                         by default. The error rate above is
   *                         measured at 11 and 12 MSa/s.
   * @param symbol_rate      Data symbols a second; the point is tested at
   *                         #DP_CCSDS_415_SYM_TEST, the default. It sets the
   *                         design C/N0, 4 dB of Es/N0 at this rate. The
   *                         most is one a code period; the least is what
   *                         the Doppler's rate leaves the loops: with a
   *                         pre-compensated signal about 300 to 3,100 at
   *                         2.2 GHz, and 350 to 3,950 at 2.8 GHz. Without
   *                         pre-compensation the least is higher.
   * @param precompensated   Whether the transmitter takes the pass's Doppler
   *                         out (true, the default), leaving at most
   *                         #DP_CCSDS_415_SPAN_HZ and
   *                         #DP_CCSDS_415_R_ENV_HZ_S. False builds the
   *                         receiver for the whole Doppler of a pass from
   *                         350 km up, seen above 10 degrees:
   *                         #DP_CCSDS_415_RAW_SPAN_PPM of the carrier, moving
   *                         #DP_CCSDS_415_RAW_RATE_PPM_S of it a second. That
   *                         has no oscillator error in it, at either end: a
   *                         signal pushed past the span is not searched for.
   *                         A caller with such an error builds an
   *                         AsyncDsssReceiver and adds it to
   *                         `doppler_uncertainty`, which widens the search.
   *                         The receiver's own oscillator moves the carrier
   *                         and not the code, so its error also makes the
   *                         carrier's aid to the code wrong, by the error
   *                         times `chip_rate / carrier_freq_hz`. The error
   *                         rate above is measured with it true.
   * @param why              Set to the refusal's sentence; may be NULL.
   * @return The receiver, or NULL with @p why set: dp_ccsds_415_rx()'s
   *         refusals (the code's length, the sample rate, the symbol rate,
   *         the carrier's window).
   *
   * @code
   * >>> import numpy as np
   * >>> from doppler.dsss import Ccsds415Receiver
   * >>> from doppler.wfm import Gold
   * >>> code = np.asarray(Gold().generate(1023), np.uint8)
   * >>> rx = Ccsds415Receiver(code, carrier_freq_hz=2.2e9)
   * >>> Ccsds415Receiver(code[:511])
   * Traceback (most recent call last):
   * ...
   * ValueError: the code must be 1,023 chips: the point's Gold code ...
   * @endcode
   */
  dp_async_dsss_receiver_state_t *dp_async_dsss_receiver_create_ccsds415 (
      const uint8_t *code, size_t code_len, double carrier_freq_hz,
      double sample_rate, double symbol_rate, bool precompensated,
      const char **why);

  /**
   * @brief Change how long the receiver holds on when its signal
   *        disappears: `fade_hold_s`, while it runs.
   *
   * A clock already counting goes on and is held to the new time, so a shorter
   * one may let go at the next sample. The value is saved with the state.
   *
   * @param state        Must be non-NULL.
   * @param fade_hold_s  Seconds, finite and >= 0; at least one input sample
   *                     with `reacquire` on.
   * @return `DP_OK`, or `DP_ERR_INVALID` with nothing changed.
   */
  int dp_async_dsss_receiver_set_fade_hold_s (dp_async_dsss_receiver_state_t *state,
                                              double fade_hold_s);

  /** @brief The hold time in force, seconds: `fade_hold_s`.
   *  @param state Must be non-NULL.
   *  @return create()'s value, or the last one set. */
  double dp_async_dsss_receiver_get_fade_hold_s (
      const dp_async_dsss_receiver_state_t *state);

  /** @brief Wrong bits a frame's marker may have and still be found.
   *  @param state Must be non-NULL.
   *  @return The number used, never the -1 that asks for it to be worked out;
   *          -1 where the receiver reads no frames. */
  int dp_async_dsss_receiver_get_max_errors (
      const dp_async_dsss_receiver_state_t *state);

  /** @brief Bad frames after which `enough` reads true.
   *  @param state Must be non-NULL.
   *  @return The number in force; 0 where no frames are read. */
  size_t dp_async_dsss_receiver_get_target_errors (
      const dp_async_dsss_receiver_state_t *state);

  /** @brief Confidence of fer()'s interval.
   *  @param state Must be non-NULL.
   *  @return The number in force; 0 where no frames are read. */
  double dp_async_dsss_receiver_get_conf (
      const dp_async_dsss_receiver_state_t *state);

  /** @brief Destroy a receiver and release every child.
   *  @param state May be NULL. */
  void dp_async_dsss_receiver_destroy (dp_async_dsss_receiver_state_t *state);

  /**
   * @brief Return to the searching state.
   * Resets the embedded search and restarts the refine-stage chain
   * and the live tracking chain from their
   * placeholder seed (phase 0, no Doppler). A receiver that has locked
   * cannot be "reset back to tracking the same signal," only back to
   * searching -- every object's reset() semantics in this codebase.
   * @param state Must be non-NULL.
   * @code
   * >>> import numpy as np
   * >>> from doppler.dsss import AsyncDsssReceiver
   * >>> from doppler.wfm import Gold
   * >>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
   * >>> rx = AsyncDsssReceiver(code, chip_rate=3.069e6, symbol_rate=2700.0,
   * ...                        sample_rate=6.138e6, doppler_uncertainty=500.0,
   * ...                        frame=None)
   * >>> rx.reset()                 # abort any lock, hunt from scratch
   * >>> (rx.tracking, rx.refining, rx.chip_phase)   # all cleared
   * (0, 0, 0.0)
   *
   * @endcode
   */
  void dp_async_dsss_receiver_reset (dp_async_dsss_receiver_state_t *state);

  /**
   * @brief Attach (or detach) a telemetry context across the receiver's
   *        loops, and register the receiver's own lifecycle and
   *        symbol-lock decision.
   *
   * A record's sample is the input sample on which what it reports happened,
   * whatever blocks the input came in; dp_tlm_set_now() gives a block's first
   * sample its number. What is reported once a call is only the AGC of the
   * demodulator, ".demod.agc.*", on the call's first sample.
   *
   * The receiver's status, under the prefix, once a code period of its
   * nominal length, counted from its first sample, and again at each change of
   * state, on the last sample before it. While it searches, a period is
   * reported once no hit can reach back to it, so up to a push or two after
   * its samples went in, and with its own sample all the same:
   * - "<prefix>.state" -- the state on that sample, the
   *   DP_ASYNC_DSSS_RX_* value: 0 searching, 1 refining, 2 tracking, 3 idle
   *   (a pooled receiver holding nothing), 4 lost
   *   (status().state);
   * - "<prefix>.handover_hz" -- the Doppler the chain was built from, Hz
   *   (dp_async_dsss_receiver_get_doppler_hz()): 0 before a seed, the seed's
   *   while refining, the refined value from the hand-over on, and 0 again after a refused hand-over or a
   *   reset(), which return the receiver to searching (idle in a pool). A
   *   record is a
   *   float, so it resolves about 0.5 Hz near 5 MHz. Not the live carrier:
   *   status().doppler_hz reads that, and ".car.freq" and ".car.nco" are
   *   the carrier loop's own view of it, in cycles a sample at the input
   *   rate, so times chip_rate * spc for Hz;
   * - "<prefix>.refused" -- the hits refused as seeds and the seeds the
   *   refine declined, so far (status().refused_hits);
   * - "<prefix>.ho_src" -- which estimate the live chain was built from,
   *   a DP_ASYNC_DSSS_RX_HO_* value (0 none since the seed, 1 the seed's,
   *   2 CarrierAcquisition's, 3 the fine estimate's);
   * - "<prefix>.ref_fine.hz", ".snr_db", ".thr_db", ".n" -- the fine
   *   hand-over's estimate (Hz, against the seed), its peak-to-mean, the
   *   threshold that is checked against and how many sums it was made of,
   *   once at the refine's decision, whether or not the check passed;
   * - "<prefix>.acq.fill" -- how much of the search's current dwell is in,
   *   0 to 1, while searching: it falls back when a dwell is decided, which
   *   is when the ".acq" records come;
   * - "<prefix>.cn0" -- the C/N0 while tracking, dB-Hz, once per decision of
   *   the code lock, on the sample that closed the code period it was made
   *   in. It is "<prefix>.code.lock" in dB-Hz and not a second reading: the
   *   two rise and fall together. dp_dll_get_sample_snr() is the ratio, with
   *   its spread, and dp_det_snr_to_cn0() puts it over the sample rate. It is
   *   the signal as despread, so it goes down with a fade and through a coast;
   *   an estimate of 1 Hz or less, which noise alone gives about half the
   *   time, reads 0. The seed's own estimate is in status().cn0_dbhz_est;
   * - "<prefix>.phase.car" -- the pre-despread carrier NCO's phase on the
   *   record's sample, cycles in [0, 1), exact: the loop steers only at a
   *   period's end. Only while tracking;
   * - "<prefix>.phase.code" -- the code NCO's prompt phase on the record's
   *   sample, chips, exact to within a code-loop update inside the period.
   *   Only while tracking. It is the
   *   code NCO's word, the START of a sample's dwell; the Dll takes its
   *   prompt at the dwell's CENTRE, half an increment later
   *   (dp_dll_tap_base(), dp_nco_dwell_center(): the zero-order-hold rule). So
   *   a prompt on the continuous code phase reads here half a sample
   *   BEFORE it (0.5 chip_rate / fs chips), with no correlation lost --
   *   measured in the pull-in captures, -0.186 chip at 2.69 samples a
   *   chip (0.500 sample) and -0.148 at 3.42 (0.505).
   *
   * A caller who knows the transmitted carrier and code phase on that sample
   * subtracts the two phases for the loops' true errors -- the stress the
   * discriminator outputs ".car.e" and ".code.e" only estimate.
   *
   * The axis every stage shares is the code epoch:
   * - "<prefix>.epoch.n" -- the number of each code period, from the first
   *   sample after the attach, on the sample that closed it. While the receiver
   *   searches the count runs on the nominal period; while it refines or
   *   tracks each close is where the running despreader's code NCO wrapped,
   *   so the number follows the emitter's code, Doppler and all. A number is
   *   the distance from the last placed close in nominal periods, not one
   *   more than the last: where a despreader starts, at a seed and at a
   *   hand-over, it can skip one, and at a hand-over repeat one. A close that
   *   cannot be placed (the hand-over moved the code across its wrap) takes the
   *   next number. The count starts over at an
   *   attach, a reset() and a set_state(), and is not in the blob. A record
   *   is a float, so the number is exact to 2^24, over an hour at 4,000
   *   epochs a second.
   *
   * Every other record is the same with and without a set_state() in between,
   * when the telemetry is attached before it, but for one: a reset(), a pool's
   * included, or a seed() of the caller's own is not told when the state was
   * taken before the next sample. The next code period's status has the new
   * state, and ".polarity_known" goes without its 0. A seed a pool gave is
   * told, but not the reset() it may have given the same receiver just before.
   *
   * A record belongs to the first epoch that closes on its sample or later.
   * The code loop's are on the sample that closes one; a symbol, asynchronous
   * to the code, is on the sample of the partial sum it came out with. That is
   * when the receiver finished it, on the grid of its partials, each a code
   * period / `segments` long, and not the sample it was sent on: it was sent
   * earlier, by the filters' delay.
   *
   * While the receiver refines, once a sum and in order:
   * - "<prefix>.ref_fine.i" and ".ref_fine.q" -- the despread sums the fine
   *   estimate is made from, before they are squared, in units of the refine
   *   Dll's running output level. An epoch has as many as the fine design
   *   chose (dp_async_dsss_receiver_fine_t::k), each the mean of an equal
   *   share of the refine Dll's segments, and the k-th record in the epoch's
   *   group is sum k: Ccsds415Receiver has 5, each the mean of 2 of its 10
   *   segments. A dwell longer than the estimate keeps
   *   (".ref_fine.n") used its last ones;
   * - "<prefix>.ref_fine.fill" -- how much of the refine's dwell is in, 0 to
   *   1, once an epoch.
   *
   * Each loop reports under the prefix, at its own update rate:
   * - "<prefix>.car" -- the chip-domain carrier loop
   *   (dp_carrier_nda_set_telemetry(): ".lock", ".e", ".freq", ".locked",
   *   ".nco"; ".e" is the raw discriminator, slope 2, so twice the phase
   *   error in radians near lock, and ".lock" the last block's ratio of
   *   sums), once per carrier update: once a code
   *   period. While it coasts nothing is measured, and only ".freq" and
   *   ".locked" are reported, once a code period, each the value held;
   * - "<prefix>.code" -- the code loop (dp_dll_set_telemetry(): ".e",
   *   ".rate", ".lock", ".locked", ".nco", the lock statistic's two terms
   *   ".prompt_amp" and ".offset_pwr", and the correlation beside the prompt,
   *   ".early" and ".late"), once per code period (with the symbol aid on, the
   *   last steer held);
   * - "<prefix>.code.steer" -- the code loop's filter at each steer of the
   *   symbol aid (dp_dll_set_steer_telemetry(): ".e", ".prop", ".integ",
   *   ".ctrl", ".aid"), the loop's own cadence;
   * - "<prefix>.demod" -- the symbol-domain demodulator
   *   (dp_mpsk_receiver_set_telemetry(): its lock, the symbols' phase error
   *   ".demod.car.e" and its flag ".demod.car.locked", its timing loop, the
   *   symbols, its AGC), once per recovered symbol (the AGC's
   *   pair once per gain update);
   * - "<prefix>.acq" -- the acquisition engine
   *   (dp_correlator_set_telemetry()), once per decided dwell;
   * - "<prefix>.rc" -- the rate converter between the code loop and the
   *   demodulator (dp_RateConverter_set_telemetry()). It reports only an
   *   AGC, and this receiver builds it without one, so it registers no
   *   probes;
   * - "<prefix>.sym.lock" and "<prefix>.sym.locked" -- the receiver's own
   *   symbol-lock metric (dp_async_dsss_receiver_get_lock_metric()) and
   *   its decision (dp_async_dsss_receiver_get_symbol_locked()), the one its
   *   users act on, once per emitted symbol; "<prefix>.sym.num" and
   *   "<prefix>.sym.den", the two sums of the block now filling (0 at
   *   a block's end, when their ratio becomes ".sym.lock"), on the same
   *   symbols;
   * - "<prefix>.despread.i" and ".despread.q" -- the despread signal while
   *   tracking, after the carrier is taken off and before the demodulator, in
   *   units of the code loop's running output level: the sums a code period
   *   that ".ref_fine.i" and ".q" are while refining, each the mean of an
   *   equal share of the loop's segments and on the sample that closed it; a
   *   segment each where the refine makes no such sums. A phase jump turns
   *   them, a residual carrier spins them, and data flips their sign. They go
   *   on through a coast;
   * - "<prefix>.ref" -- CarrierAcquisition's
   *   (dp_carrier_acq_set_telemetry(): ".stat", ".thr", ".hz", ".n",
   *   ".ready"), once per tested block while refining: registered only on a
   *   receiver whose refine runs it, the fine estimate off.
   * - "<prefix>.state", "<prefix>.handover_hz", "<prefix>.refused",
   *   "<prefix>.ho_src", "<prefix>.phase.car" and
   *   "<prefix>.phase.code" -- the lifecycle (a dp_async_dsss_rx_state_t),
   *   the Doppler the chain was built from (Hz), the refused hits, the
   *   hand-over's source (DP_ASYNC_DSSS_RX_HO_*) and, while tracking, the
   *   loops' NCO phases (cycles, chips), with the status;
   * - "<prefix>.had_lock", "<prefix>.coast" and "<prefix>.hold" -- the
   *   loop control the receiver decides once a code period from the code
   *   and symbol flags, each 0 or 1: whether both have been up together
   *   since the seed (from then on the loops coast rather than run free),
   *   whether this period coasts (both down: the carrier restored to its
   *   hold point's frequency, running on from the phase it has, the code
   *   loop dead-reckoning -- one decision drives both loops), and whether
   *   this period re-marked the code loop's hold point (both up; always 0
   *   with carrier_freq_hz set, where the seed's stays; the carrier's moves
   *   whenever both are up); once per code period while tracking;
   * - "<prefix>.polarity_known" -- whether the sign of the symbols is known,
   *   0 or 1 (dp_async_dsss_receiver_get_polarity_known()), as each period
   *   begins; always 0 with the reference off; once per code period while
   *   tracking, and with the change of state after a reset();
   * - "<prefix>.release" -- the release clock: how long both flags have
   *   been down (the symbol flag alone with reacquire), as a fraction of
   *   the hold time, so the receiver is released once it passes 1; 0 while a
   *   flag is up and when there is no release rule. With the status, and
   *   on the last sample of the code period that released it.
   *
   * The states and flags among these are looked at that often and recorded
   * when they change (dp_tlm_probe_state()): ".state", ".handover_hz",
   * ".refused", ".ho_src", ".had_lock", ".coast", ".hold", ".release",
   * ".polarity_known" and every ".locked". Between two records the value is as
   * it was. To have each at every event, set its decimation to 1 after the
   * attach (dp_tlm_set_decim()). While every other probe of the receiver is on
   * the sampler ``next`` (dp_tlm_set_cadence()) the values between two rows
   * are not worked out.
   *
   * The carrier and code loops report their filters two ways: ".car.freq"
   * and ".code.rate" are the integrators, each loop's frequency memory,
   * which a coast holds; ".car.nco" and ".code.nco" are the complete commands
   * the NCOs run at, the proportional term (and the code loop's carrier
   * aid) included. ".demod.sync.rate" is the timing loop's output, and ".e"
   * is each discriminator's input to its filter.
   *
   * The attachment is a REQUEST kept on the receiver: a seed restarts the
   * loops it holds, attached as they are, and a new grid's loops
   * (configure_chain_raw()) are attached again under the same names (so the
   * same probe ids). Records are therefore continuous
   * across re-seeds, and a reset keeps the attachment too.
   *
   * Setup path, never hot; the context is borrowed and must outlive the
   * attachment, and the receiver must step on one thread (SPSC rules in
   * dp_tlm/dp_tlm_core.h). Passing NULL detaches every loop.
   *
   * @param state  Must be non-NULL.
   * @param tlm    Telemetry context to attach, or NULL to detach.
   * @param prefix Probe-name prefix; NULL means "rx".
   * @param decim  Emit every decim-th event on each probe; >= 1.
   * @return DP_OK, or DP_ERR_INVALID on decim 0, a prefix too long for
   *         some probe's name -- refused before anything registers on @p
   *         tlm, because the loops are first attached to a scratch context
   *         that finds the refusal -- or a probe table with no room for
   *         every probe (found the same way, from the names the scratch
   *         holds); DP_ERR_MEMORY when the attach cannot allocate, its
   *         scratch context or a loop's own (the searcher builds one). Every refusal leaves @p tlm's table untouched and the
   *         receiver as it was: detached, or still on its previous context
   *         under its previous prefix.
   * @code
   * >>> import numpy as np
   * >>> from doppler.dsss import AsyncDsssReceiver
   * >>> from doppler.telemetry import Telemetry
   * >>> from doppler.wfm import Gold
   * >>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
   * >>> rx = AsyncDsssReceiver(code, chip_rate=3.069e6, symbol_rate=2700.0,
   * ...                        sample_rate=6.138e6, doppler_uncertainty=500.0,
   * ...                        frame=None)
   * >>> tlm = Telemetry(1 << 12)
   * >>> rx.set_telemetry(tlm, "rx")
   * >>> sorted(p for p in tlm.probe_names if p.startswith(("rx.car",
   * ...                                                    "rx.code")))
   * ['rx.car.e', 'rx.car.freq', 'rx.car.freq_rate', 'rx.car.freq_rate_held', 'rx.car.lock', 'rx.car.locked', 'rx.car.nco', 'rx.code.e', 'rx.code.early', 'rx.code.late', 'rx.code.lock', 'rx.code.locked', 'rx.code.nco', 'rx.code.offset_pwr', 'rx.code.prompt_amp', 'rx.code.rate', 'rx.code.steer.aid', 'rx.code.steer.ctrl', 'rx.code.steer.e', 'rx.code.steer.integ', 'rx.code.steer.prop']
   * >>> sorted(p for p in tlm.probe_names if p.startswith(("rx.s", "rx.h",
   * ...                                                    "rx.refu")))
   * ['rx.had_lock', 'rx.handover_hz', 'rx.ho_src', 'rx.hold', 'rx.refused', 'rx.state', 'rx.sym.den', 'rx.sym.lock', 'rx.sym.locked', 'rx.sym.num']
   * >>> sorted(p for p in tlm.probe_names if p.startswith(("rx.p", "rx.cn")))
   * ['rx.cn0', 'rx.phase.car', 'rx.phase.code', 'rx.polarity_known']
   * >>> sorted(p for p in tlm.probe_names if p.startswith("rx.ref"))
   * ['rx.ref_fine.fill', 'rx.ref_fine.hz', 'rx.ref_fine.i', 'rx.ref_fine.n', 'rx.ref_fine.q', 'rx.ref_fine.snr_db', 'rx.ref_fine.thr_db', 'rx.refused']
   * >>> sorted(p for p in tlm.probe_names if p.startswith("rx.ep"))
   * ['rx.epoch.n']
   * >>> rx.set_telemetry(None, "rx")      # detach
   *
   * @endcode
   */
  int dp_async_dsss_receiver_set_telemetry (
      dp_async_dsss_receiver_state_t *state, dp_tlm_t *tlm, const char *prefix,
      uint32_t decim);

  /**
   * @brief The capacity that lets the next steps() call on @p x_len samples
   *        deliver everything it can: the symbols held, plus the most the
   *        call can produce.
   *
   * Sized to this, a call never holds and never refuses its input
   * (dp_async_dsss_receiver_steps()), which is how the Python binding
   * calls it. The most a call can produce, `P(x_len)`, is bounded by the
   * chain's structure, not by the nominal rate:
   *
   * - the call runs at most `x_len + H` samples through the tracking
   *   chain, `H = max(tsamps - 1, refine_hist_cap, srch_hist_cap)`: the
   *   carry, or at a hand-over the refine ring's tail or the search
   *   history's;
   * - the live Dll emits at most dp_dll_steps_max_out() of them, its own
   *   bound, which carries its rate headroom;
   * - the RateConverter emits at most `ceil(ratio x n) + 1` of `n`
   *   partials (`ratio = sps x symbol_rate / (segments x chip_rate /
   *   code_len)`, fixed by configuration), and MpskReceiver at most one
   *   symbol per input;
   * - a hand-over restarts the Dll and the RateConverter with fresh phases,
   *   one more close and one more output: `ceil(segments x ratio) + 1`. A
   *   call holds at most `N` of them: one, and with `reacquire` one more
   *   for every `fade_hold_s` the call is long, since a signal handed over
   *   inside the call is let go only past that.
   *
   * So `P(x_len) = ceil(ratio x dp_dll_steps_max_out(dll, x_len + H)) +
   * 1 + N x (ceil(segments x ratio) + 1)`. It is 0 in a state that cannot reach
   * the chain within a call: a search-only receiver
   * (dp_async_dsss_receiver_set_search_only()) reports its hits and never
   * seeds, a pooled receiver waits idle for a seed given between calls, and
   * lost leaves only through reset(); so such a receiver consumes into any
   * @p out, 0 included. A Debug build holds the bound to the chain: a call
   * that produces more than it aborts (#2469).
   *
   * So it grows with the call: with its samples, and with `reacquire` by
   * one hand-over's few symbols for each `fade_hold_s`. Ask again before a
   * longer call; the answer for one length holds for every shorter one.
   *
   * @param state  Must be non-NULL.
   * @param x_len  Input samples the call will be given.
   * @return Held symbols plus `P(x_len)`; SIZE_MAX if that overflows.
   */
  size_t dp_async_dsss_receiver_steps_max_out (
      dp_async_dsss_receiver_state_t *state, size_t x_len);

  /**
   * @brief Inputs the last dp_async_dsss_receiver_steps() call took: its
   *        @p x_len, or 0 when it held its input back.
   *
   * Per-call, not in the blob: 0 after create and reset.
   *
   * @param state  Must be non-NULL.
   * @return Input samples the last call consumed.
   */
  size_t dp_async_dsss_receiver_get_consumed (
      const dp_async_dsss_receiver_state_t *state);

  /**
   * @brief The code-only reference's window: the `window_len` the last
   *        dp_async_dsss_receiver_configure_reference() took, 0 when off.
   *
   * In the blob (a reject key), so a restore reads back the window it was
   * saved with.
   *
   * @param state  Must be non-NULL.
   * @return Code-only symbols at a frame's start; 0 when the reference is
   *         off.
   */
  size_t dp_async_dsss_receiver_get_window_len (
      const dp_async_dsss_receiver_state_t *state);

  /**
   * @brief Whether the sign of the outputs is known: a code-only window has
   *        been read since the symbol lock came up.
   *
   * A signal that is lost can come back half a turn off, so this goes to 0
   * when the symbol lock (`symbol_locked`) falls, however briefly. It is 1
   * again with the first window whose symbols all came after that flag rose,
   * which is the rule for the first lock too.
   *
   * While it is 0 the symbols go on coming out, with the last sign found
   * (none before the first), and may be inverted. No lock flag waits for it.
   *
   * @param state  Must be non-NULL.
   * @return 1 while the sign is known, else 0; always 0 with the reference
   *         off.
   */
  int dp_async_dsss_receiver_get_polarity_known (
      const dp_async_dsss_receiver_state_t *state);

  /**
   * @brief The polarity the outputs are flipped by: +1, or -1 when the
   *        window summed negative.
   *
   * Reads +1 before any window is found, when nothing is flipped, and the
   * last one found while dp_async_dsss_receiver_get_polarity_known() is 0.
   *
   * @param state  Must be non-NULL.
   * @return +1 or -1.
   */
  int dp_async_dsss_receiver_get_polarity (
      const dp_async_dsss_receiver_state_t *state);

  /**
   * @brief Stream raw cf32 samples; emit demodulated symbols once tracking.
   *
   * **No symbol is dropped** while the code loop stays within its rate
   * headroom (dp_dll_steps_max_out(): twice nominal); a loop past it, as one
   * acquiring can be, drops partials inside the Dll, before they reach this
   * receiver. Symbols held by an earlier call are delivered first, in
   * order. A call consumes its input only when nothing stays held after that
   * and its symbols fit: `P(x_len)` (see
   * dp_async_dsss_receiver_steps_max_out()) is at most the room left in
   * @p out plus the store, which holds what one call of a code period can
   * produce. What does not fit in @p out is held for the next call. A call
   * that cannot consume returns what it delivered and takes nothing:
   * dp_async_dsss_receiver_get_consumed() reads 0, and the caller calls again
   * with the same @p x. A C caller that sizes @p out below
   * dp_async_dsss_receiver_steps_max_out() for a call longer than a code
   * period meets this every time, so it must check consumed() or size
   * @p out from that function, as the Python binding does.
   *
   * Drives the state machine. It emits nothing while
   * searching or refining (an empty return is normal, not an error): a hit
   * seeds the refine chain, which sharpens the coarse Doppler estimate, and
   * only once it has decided is the live tracking chain built and
   * demodulation begins. A hit inside a call
   * hands the rest of the call straight to the refine chain, so no sample is
   * dropped there; at the refine's end, what the refine did not consume of the
   * last call goes on to the live chain. Accepts any block size; state
   * carries across calls, so a capture can be fed in frames of any length with
   * no seam. Lost (after the release rule fires) consumes the samples and emit nothing, so the feeding loop is the
   * same in every state; while tracking, the release clock runs on the two
   * lock flags after every code period, or on the symbol lock flag alone with
   * `reacquire` (see `fade_hold_s`). A release inside a call hands the rest of
   * the call to the search, so nothing depends on how the input is cut into
   * calls. Tracking emits symbols whether or
   * not they are data: a noise false alarm can reach tracking and emit
   * until the release rule lets it go -- or, at the default fade_hold_s
   * of 0, until reset() -- and symbol lock (`symbol_locked`) is what says the
   * symbols are a signal's, so read it rather than the count (#2439).
   * Under the specification's coupled offset + 500 Hz/s Doppler ramp the pre-despread
   * carrier loop removes the full carrier dynamics before the code loop, so the
   * recovered constellation lands cleanly on the BPSK real axis.
   *
   * @param state    Must be non-NULL.
   * @param x        Input cf32 samples.
   * @param x_len    Number of input samples.
   * @param out      Output symbols; caller provides @p max_out capacity.
   * @param max_out  Output capacity. steps() never writes past it; symbols
   *                 past it are held and delivered by the next call.
   *                 dp_async_dsss_receiver_steps_max_out() for @p x_len is
   *                 always enough.
   * @return Number of symbols written: held ones first, then this call's;
   *         0 while searching, refining or lost with nothing held, or before
   *         a full symbol's worth of input.
   * @code
   * >>> import numpy as np
   * >>> from doppler.dsss import AsyncDsssReceiver
   * >>> from doppler.wfm import Gold
   * >>> sf, chip, sym, spc = 1023, 3.069e6, 2700.0, 2
   * >>> fs, te, tsym = chip * spc, sf * spc, chip * spc / sym
   * >>> code = np.asarray(Gold().generate(sf)).astype(np.uint8)
   * >>> csign = np.where(code & 1, -1.0, 1.0)
   * >>> rng = np.random.default_rng(21)
   * >>> n = int(600 * tsym) + 4 * te            # 600 async BPSK symbols
   * >>> idx = np.arange(n)
   * >>> data = (rng.integers(0, 2, 604) * 2 - 1).astype(float)
   * >>> si = np.clip((idx / tsym).astype(int), 0, 603)
   * >>> t = idx / fs
   *
   * DSSS chips on a carrier sweeping at 500 Hz/s — the ramp the async
   * receiver has to track:
   *
   * >>> sig = (data[si] * csign[(idx // spc) % sf]
   * ...        * np.exp(1j * 2 * np.pi * 0.5 * 500.0 * t * t))
   * >>> cn0 = 20.0 + 10 * np.log10(sym)         # Es/N0 = 20 dB
   * >>> sigma = np.sqrt(fs / 10 ** (cn0 / 10))
   * >>> pre = 5 * te                            # noise-only lead-in
   * >>> noise = (sigma / np.sqrt(2)) * (rng.standard_normal(pre + n)
   * ...          + 1j * rng.standard_normal(pre + n))
   * >>> x = (np.concatenate([np.zeros(pre), sig]).astype(np.complex64)
   * ...      + noise.astype(np.complex64))
   * >>> rx = AsyncDsssReceiver(
   * ...     code, chip_rate=chip, symbol_rate=sym, sample_rate=fs,
   * ...     cn0_dbhz=cn0, doppler_uncertainty=500.0, frame=None)
   * >>> syms = [rx.steps(x[p:p + te]) for p in range(0, len(x) - te, te)]
   * >>> syms = np.concatenate([s for s in syms if len(s)])
   * >>> rx.tracking                  # searched, refined, now tracking
   * 1
   * >>> len(syms) > 300              # symbols recovered under the ramp
   * True
   *
   * Nearly all the energy lands on I, so the BPSK phase is resolved:
   *
   * >>> bool(np.mean(syms.real**2) > 10 * np.mean(syms.imag**2))
   * True
   *
   * @endcode
   */
  size_t dp_async_dsss_receiver_steps (dp_async_dsss_receiver_state_t *state,
                                    const float _Complex *x, size_t x_len,
                                    float _Complex *out, size_t max_out);

  /**
   * @brief Rows dp_async_dsss_receiver_frames() has ready.
   * @param state  Must be non-NULL.
   * @return The number of rows.
   */
  size_t dp_async_dsss_receiver_frames_max_out (
      const dp_async_dsss_receiver_state_t *state);

  /**
   * @brief The good frames that ended in the last steps() call, one row each.
   *
   * The rows are FrameReader's, with one difference: `at` is the input
   * sample the frame's marker begins at, counted from the first sample the
   * receiver was given. It is counted back from the frame's last symbol and
   * is as good as the timing loop: a small part of a symbol, more in a
   * frame that arrives while the loop is still pulling in.
   *
   * A frame is given out by the call that brings its last symbol, whole and
   * checked, whatever the calls were cut into, and also when steps() still
   * holds that symbol because @p out was full. Frames are read from the first
   * tracked symbol on: `locked` does not have to be up.
   *
   * @code
   * >>> import numpy as np
   * >>> from doppler.ccsds import ccsds415_chip_rate
   * >>> from doppler.dsss import AsyncDsssReceiver
   * >>> from doppler.wfm import Ccsds415Frame, Gold, Synth
   * >>> code, frame = Gold().generate(1023), Ccsds415Frame(2)
   * >>> fs = 2 * ccsds415_chip_rate(2.2e9)
   * >>> data = np.unpackbits(np.frombuffer(b"ABCDEFGH", np.uint8))
   * >>> tx = Synth(type="dsss", fs=fs, sps=2, symbol_rate=3000.0,
   * ...            data_code=code, frame=frame, data=data)
   * >>> rx = AsyncDsssReceiver(code, frame=frame, sample_rate=fs)
   * >>> _ = rx.steps(tx.steps(int(0.9 * fs)))    # the first frame passes
   * >>> f = rx.frames()
   * >>> f["data_bits"].tolist()
   * [16, 16, 16]
   * >>> np.round(np.diff(f["at"]) * 3000 / fs).tolist()    # in symbols
   * [491.0, 491.0]
   * @endcode
   *
   * @param state    Must be non-NULL.
   * @param n        Ignored: every row is returned.
   * @param out      Receives the rows.
   * @param max_out  Capacity of @p out in rows.
   * @return Rows written, 0 for a receiver with no frame. They are valid until
   *         the next steps(), reset() or set_state().
   */
  size_t dp_async_dsss_receiver_frames (
      const dp_async_dsss_receiver_state_t *state, size_t n,
      dp_frame_reader_row_t *out, size_t max_out);

  /**
   * @brief Room for the data of any frame of the last steps(), in bits.
   * @param state  Must be non-NULL.
   * @return The length of the longest.
   */
  size_t dp_async_dsss_receiver_frame_data_max_out (
      const dp_async_dsss_receiver_state_t *state);

  /**
   * @brief A frame's payload: the bits of its data field, decoded.
   *
   * @code
   * >>> import numpy as np
   * >>> from doppler.ccsds import ccsds415_chip_rate
   * >>> from doppler.dsss import AsyncDsssReceiver
   * >>> from doppler.wfm import Ccsds415Frame, Gold, Synth
   * >>> code, frame = Gold().generate(1023), Ccsds415Frame(2)
   * >>> fs = 2 * ccsds415_chip_rate(2.2e9)
   * >>> data = np.unpackbits(np.frombuffer(b"ABCDEFGH", np.uint8))
   * >>> tx = Synth(type="dsss", fs=fs, sps=2, symbol_rate=3000.0,
   * ...            data_code=code, frame=frame, data=data)
   * >>> rx = AsyncDsssReceiver(code, frame=frame, sample_rate=fs)
   * >>> _ = rx.steps(tx.steps(int(0.9 * fs)))    # the first frame passes
   * >>> [np.packbits(rx.frame_data(i)).tobytes() for i in range(3)]
   * [b'CD', b'EF', b'GH']
   * @endcode
   *
   * @param state    Must be non-NULL.
   * @param i        The frame's row in dp_async_dsss_receiver_frames().
   * @param out      Receives the bits, one per byte.
   * @param max_out  Capacity of @p out.
   * @param why      On refusal, receives a static sentence; may be NULL.
   * @return Bits written, or 0 with @p why set: the last steps() gave out no
   *         such frame, the receiver has no frame or its frame no data field,
   *         or @p out is too short.
   */
  size_t dp_async_dsss_receiver_frame_data (
      const dp_async_dsss_receiver_state_t *state, size_t i, uint8_t *out,
      size_t max_out, const char **why);

  /**
   * @brief Room for any whole frame of the last steps(), in bits.
   * @param state  Must be non-NULL.
   * @return The length of the longest.
   */
  size_t dp_async_dsss_receiver_frame_bits_max_out (
      const dp_async_dsss_receiver_state_t *state);

  /**
   * @brief The whole frame, decoded, in the description's own layout.
   *
   * It is ready for the description's `read_field()`, and must not go through
   * its `check()` or `deframe()` again. The bits ahead of the marker are the
   * description's, not the signal's.
   *
   * @code
   * >>> import numpy as np
   * >>> from doppler.ccsds import ccsds415_chip_rate
   * >>> from doppler.dsss import AsyncDsssReceiver
   * >>> from doppler.wfm import Ccsds415Frame, Gold, Synth
   * >>> code, frame = Gold().generate(1023), Ccsds415Frame(2)
   * >>> fs = 2 * ccsds415_chip_rate(2.2e9)
   * >>> data = np.unpackbits(np.frombuffer(b"ABCDEFGH", np.uint8))
   * >>> tx = Synth(type="dsss", fs=fs, sps=2, symbol_rate=3000.0,
   * ...            data_code=code, frame=frame, data=data)
   * >>> rx = AsyncDsssReceiver(code, frame=frame, sample_rate=fs)
   * >>> _ = rx.steps(tx.steps(int(0.9 * fs)))    # the first frame passes
   * >>> frame.read_field(rx.frame_bits(0), "scid")
   * 42
   * @endcode
   *
   * @param state    Must be non-NULL.
   * @param i        The frame's row in dp_async_dsss_receiver_frames().
   * @param out      Receives the bits, one per byte.
   * @param max_out  Capacity of @p out.
   * @param why      On refusal, receives a static sentence; may be NULL.
   * @return Bits written, or 0 with @p why set: the last steps() gave out no
   *         such frame, the receiver has no frame, or @p out is too short.
   */
  size_t dp_async_dsss_receiver_frame_bits (
      const dp_async_dsss_receiver_state_t *state, size_t i, uint8_t *out,
      size_t max_out, const char **why);

  /**
   * @brief The description that dp_async_dsss_receiver_frame_bits()'s frames
   *        are laid out by: dp_wfm_frame_desc_field() reads a field of one.
   *
   * It is the constructor's, without a convolutional stage, which is undone by
   * then. With a length field, a frame of another length needs
   * dp_wfm_frame_desc_resize() on a copy.
   *
   * @param state  Must be non-NULL.
   * @return The description, owned by the receiver; NULL for one made without
   *         a frame.
   */
  const dp_wfm_frame_desc_t *dp_async_dsss_receiver_frame_desc (
      const dp_async_dsss_receiver_state_t *state);

  /**
   * @brief Frame error rate of the frames found, with its exact interval.
   *
   * dp_frame_reader_fer() over everything received since creation or the last
   * reset(), across losses of signal. Frames whose marker was missed are not
   * in it, so take it as a lower limit. A signal that is lost adds to it: the
   * frame under way counts as bad.
   *
   * @code
   * >>> import numpy as np
   * >>> from doppler.ccsds import ccsds415_chip_rate
   * >>> from doppler.dsss import AsyncDsssReceiver
   * >>> from doppler.wfm import Ccsds415Frame, Gold, Synth
   * >>> code, frame = Gold().generate(1023), Ccsds415Frame(2)
   * >>> fs = 2 * ccsds415_chip_rate(2.2e9)
   * >>> data = np.unpackbits(np.frombuffer(b"ABCDEFGH", np.uint8))
   * >>> tx = Synth(type="dsss", fs=fs, sps=2, symbol_rate=3000.0,
   * ...            data_code=code, frame=frame, data=data)
   * >>> rx = AsyncDsssReceiver(code, frame=frame, sample_rate=fs)
   * >>> _ = rx.steps(tx.steps(int(0.9 * fs)))    # the first frame passes
   * >>> r = rx.fer()
   * >>> (r.errors, r.symbols)      # none bad of three
   * (0, 3)
   * @endcode
   *
   * @param state  Must be non-NULL.
   * @return The rate with its interval; 0 to 1 while no frame was counted.
   */
  dp_rate_interval_t dp_async_dsss_receiver_fer (
      const dp_async_dsss_receiver_state_t *state);

  /**
   * @brief The recording is over: bring out what is still inside, and make
   *        good_frames, bad_frames and fer() final.
   *
   * A frame's last symbols are still in the receiver when its last sample has
   * gone in. This brings them out, so read frames() once more after it: it
   * has the frames that came out, as after steps(). A frame that failed its
   * check waits in no count until no good one can cover its start; it counts
   * as bad now. One the recording cut short is in no count: nobody can say
   * whether it would have been good.
   *
   * The receiver then lets go of the signal, as when it is lost: it searches
   * again, or with `reacquire` off stays lost until reset(), and the counts
   * go on. The last symbols go to the frames only, not to the caller, and
   * nothing of this is in the telemetry. When no signal is held there is
   * nothing to bring out, and a search starts afresh.
   *
   * @code
   * >>> import numpy as np
   * >>> from doppler.ccsds import ccsds415_chip_rate
   * >>> from doppler.dsss import AsyncDsssReceiver
   * >>> from doppler.wfm import Ccsds415Frame, Gold, Synth
   * >>> code, frame = Gold().generate(1023), Ccsds415Frame(2)
   * >>> fs = 2 * ccsds415_chip_rate(2.2e9)
   * >>> data = np.unpackbits(np.frombuffer(b"ABCDEFGH", np.uint8))
   * >>> tx = Synth(type="dsss", fs=fs, sps=2, symbol_rate=3000.0,
   * ...            data_code=code, frame=frame, data=data)
   * >>> rx = AsyncDsssReceiver(code, frame=frame, sample_rate=fs)
   * >>> n = int(4 * frame.nbits / 3000 * fs)     # four frames, no more
   * >>> _ = rx.steps(tx.steps(n))
   * >>> len(rx.frames())
   * 2
   * >>> rx.end()
   * >>> np.packbits(rx.frame_data(0)).tobytes()  # the last one
   * b'GH'
   * >>> rx.good_frames, rx.bad_frames
   * (3, 0)
   * @endcode
   *
   * @param state  Must be non-NULL.
   */
  void dp_async_dsss_receiver_end (dp_async_dsss_receiver_state_t *state);

  /**
   * @brief Frames given out whose check passed.
   * @param state  Must be non-NULL.
   * @return The count since creation or the last reset().
   */
  size_t dp_async_dsss_receiver_get_good_frames (
      const dp_async_dsss_receiver_state_t *state);

  /**
   * @brief Frames found whose check failed. One is counted once no good frame
   *        can cover its start: at most one longest frame after it.
   * @param state  Must be non-NULL.
   * @return The count since creation or the last reset().
   */
  size_t dp_async_dsss_receiver_get_bad_frames (
      const dp_async_dsss_receiver_state_t *state);

  /**
   * @brief Non-zero once `target_errors` bad frames have been counted, enough
   *        for dp_async_dsss_receiver_fer() to be a good estimate.
   * @param state  Must be non-NULL.
   * @return 0 or 1.
   */
  int dp_async_dsss_receiver_get_enough (
      const dp_async_dsss_receiver_state_t *state);

  /**
   * @brief Take a detection from outside and start refining from it.
   *
   * The hand-off of docs/design/async-dsss-receiver.md §2.2: the
   * three numbers a searcher's hit carries that this receiver uses --
   * `dp_correlator_handoff_t`'s `chip_phase`, `doppler_hz_est` and `cn0_dbhz_est` --
   * exactly as its own hit would have produced them (`steps()` calls this on
   * its own hit). `chip_phase` is the code's
   * instantaneous phase in chips, Dll's convention, at the FIRST sample of
   * the next `steps()` call; dp_correlator_build_handoff() makes it from a hit's
   * lag. The refine chain is restarted from the seed and the state becomes
   * refining; the unconsumed tail is the caller's to feed.
   *
   * Accepted is not tracked: with the fine hand-over on, a seed that
   * its check does not confirm is refused at the refine's
   * decision, counted in status().refused_hits, and the receiver goes back
   * to searching (idle, in a pool), where seed() is accepted again. A
   * false alarm ends that way, and so does a signal that has gone. A real
   * signal can too: the fine hand-over is designed to miss at most
   * 1 - DP_ASYNC_DSSS_RX_FINE_P_HO of them at the design C/N0, and misses more
   * below it. The search restarts at the sample tracking would have
   * started from, and its first dwell at the next block boundary
   * (dp_async_dsss_receiver_get_coherent_bins()); from there it is the
   * search any receiver on that stream runs. What the refine used, and
   * what lies before the boundary, is not searched. A caller that seeds
   * from its own search watches for that state. An estimator's check can pass on noise, each at
   * a rate designed to be the receiver's `pfa`; such a seed is
   * tracked until the release rule frees the receiver. With `refine`
   * false, or on a receiver with no fine hand-over (`m` other than 2), the
   * seed is tracked without being confirmed.
   *
   * Refused (`DP_ERR_INVALID`, nothing changes) on a receiver that is not
   * waiting for one -- refining, tracking or lost -- because "assigned once"
   * is a property of the object, not of the caller's bookkeeping; `reset()`
   * releases it. Accepted while searching: an outside hit simply beats the
   * receiver's own. Also refused
   * outside the seed domain, dp_async_dsss_receiver_seed_ok().
   *
   * @param state          Must be non-NULL.
   * @param chip_phase     Code phase at the next sample, chips, in
   *                       `[0, code_len)`.
   * @param doppler_hz_est Coarse Doppler estimate, Hz (the refine stage
   *                       sharpens it).
   * @param cn0_dbhz_est   The hit's C/N0 estimate, dB-Hz; reported back by
   *                       get_cn0_dbhz_est(), unchanged until reset().
   * @return `DP_OK`, or `DP_ERR_INVALID` when refused.
   * @code
   * >>> import numpy as np
   * >>> from doppler.dsss import AsyncDsssReceiver
   * >>> from doppler.wfm import Gold
   * >>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
   * >>> rx = AsyncDsssReceiver(code, chip_rate=3.069e6,
   * ...                        symbol_rate=2700.0, sample_rate=6.138e6,
   * ...                        frame=None)
   * >>> rx.seed(chip_phase=512.25, doppler_hz_est=-1500.0,
   * ...         cn0_dbhz_est=48.0)
   * >>> (rx.refining, rx.doppler_hz, rx.cn0_dbhz_est)
   * (1, -1500.0, 48.0)
   *
   * Already assigned -- refused until reset():
   *
   * >>> rx.seed(0.0, 0.0, 48.0)      # doctest: +ELLIPSIS
   * Traceback (most recent call last):
   *     ...
   * ValueError: seed refused: ...
   * >>> rx.reset()
   *
   * A chip phase must be inside the code, `[0, code_len)`:
   *
   * >>> rx.seed(1023.0, 0.0, 48.0)   # doctest: +ELLIPSIS
   * Traceback (most recent call last):
   *     ...
   * ValueError: seed refused: ...
   *
   * @endcode
   */
  int dp_async_dsss_receiver_seed (dp_async_dsss_receiver_state_t *state,
                                double chip_phase, double doppler_hz_est,
                                double cn0_dbhz_est);

  /**
   * @brief The seed domain: whether `(chip_phase, doppler_hz_est)` is one
   *        dp_async_dsss_receiver_seed() accepts, and one a live receiver can
   *        hold.
   *
   * `chip_phase` must be finite and inside `[0, code_len)`, and
   * `doppler_hz_est` must be strictly inside `(-fs/2, fs/2)`, where `fs` is
   * `chip_rate * spc`. A Doppler at or past half the sample rate is not
   * reportable (dp_correlator_carrier_freq_ok() relies on this bound), and a seed
   * there sent the hand-off's phase to NaN (doppler#2103).
   *
   * seed() refuses by this predicate, set_state() restores the seed fields
   * only inside it, the searching receiver's hit path does not seed from a
   * hit it fails, and the hand-over holds the REFINED Doppler to it too: a
   * seed in range whose residual carries it to or past fs/2 is refused at
   * the hand-over, counted in refused_hits, and the receiver searches
   * again (idle, in a pool, for the pool's search to re-seed) rather than
   * track a Doppler it cannot report. A seed inside the domain can still be
   * declined by the refine (dp_async_dsss_receiver_seed()). It reads only the
   * receiver's fixed config (code length, chip rate, spc), so any receiver
   * built from the same config gives the same answer.
   *
   * @param state          Must be non-NULL.
   * @param chip_phase     Code phase, chips.
   * @param doppler_hz_est Doppler estimate, Hz.
   * @return 1 inside the seed domain, 0 outside it (a NaN is outside).
   */
  int dp_async_dsss_receiver_seed_ok (const dp_async_dsss_receiver_state_t *state,
                                      double chip_phase,
                                      double doppler_hz_est);

  /**
   * @brief One consistent picture of what the receiver is doing, by value.
   *
   * The status record of docs/design/async-dsss-receiver.md §11.3: a
   * holder -- the controller of docs/design/async-dsss-receiver.md §8 --
   * reads it on demand, because the exclusions it hands the other
   * receivers are keyed on this receiver's CURRENT code phase, not on its
   * seed, and gets every field from one call between `steps()` calls,
   * rather than assembling a picture from the one-at-a-time getters. It is
   * a read of live state, not `get_state()`: the bytes triplet resumes the
   * receiver elsewhere, this
   * describes it here. Its `doppler_hz` is the live carrier (the
   * carrier loop's), where get_doppler_hz() reports the estimate the chain was
   * built from. No timestamp: the counters are in input samples, and the
   * holder, which owns the sample clock, stamps them
   * (docs/design/async-dsss-receiver.md §11.3).
   */
  typedef struct
  {
    int state; /**< DP_ASYNC_DSSS_RX_SEARCHING .. _LOST -- where it is.      */
    double doppler_hz; /**< Where the emitter is NOW: the carrier loop's
                            estimate, Hz (the seed while refining,
                            0 while searching, frozen where it was when
                            lost).
                            Only as good as `locked`: with the carrier
                            unlocked, the loop free-runs and this wanders. */
    double chip_phase; /**< Code phase, chips, at the sample after the
                            last one fed: the live Dll's, carried over
                            the partial period the chain holds; while
                            refining, the seed's advanced by the clock
                            dilation since (what the hand-over starts
                            from), so a refining receiver's signal can be
                            excluded too.                              */
    double code_rate;  /**< The Dll's code rate, chips per nominal chip
                            (~1.0 at lock), without the carrier aid; a
                            coasting Dll's is its held rate.            */
    double cn0_dbhz_est; /**< C/N0 estimate, dB-Hz (the seed's).            */
    int    code_locked;  /**< Presence flag: the Dll's lock detector.        */
    int    locked;       /**< A guide to how reliable the delivered
                              symbols are. It has latency: those after it
                              rises are deemed reliable, some before it may
                              be as well, and some just before it falls may
                              not be. Tracking, with
                              `code_locked`, `carrier_locked`,
                              `demod_carrier_locked`, `symbol_locked` and
                              `sync_locked` all up. It says so of a signal
                              at or above `cn0_dbhz`; a weaker one can
                              decode with this at 0. With a frame that
                              opens with a gap, take the bits once
                              `polarity_known` is up as well, or take
                              frames(), which needs neither.             */
    int    symbol_locked; /**< The symbol detector alone, on
                              `lock_metric`: what the release and the coast
                              act on, with `code_locked`.                */
    int    carrier_locked; /**< The pre-despread carrier loop's lock
                                detector (the NDA tracker),
                                dp_carrier_nda_get_locked(). 0 in a
                                coast, where it gets no new look.        */
    int    demod_carrier_locked; /**< The demodulator's carrier lock
                                detector: the symbol lock by another name,
                                its own carrier loop being off,
                                dp_mpsk_receiver_get_locked(); 0 with no
                                demodulator built.                       */
    int    sync_locked;  /**< The demodulator's timing (sync) lock
                              detector, dp_mpsk_receiver_get_sync_locked(),
                              once the loop's rate has settled too
                              (dp_ratesync_settle_rule()).
                              Only a symbol that differs from the one
                              before shows the rate, so on a signal that
                              repeats one symbol from the start this
                              stays 0, and `locked` with it. 0 with no
                              demodulator built. With
                              `symbol_locked`, `code_locked`, `carrier_locked` and
                              `demod_carrier_locked`, the five flags the
                              error-rate window opens on, each read as
                              up only while `state` is tracking: the
                              flags of a receiver searching or refining
                              are not its link's (dp_ber_lock_all();
                              async-dsss-receiver.md, "The error-rate
                              window").
                              It is the slowest of the five: at the 415.1
                              point and 4 dB it comes up 408 ms after the
                              hand-over (the median; the longest of 80 draws
                              took 892 ms). When the signal goes it falls
                              with the coast, about 45 ms on, though its
                              detector alone would take about 260 ms: in a
                              coast the loop runs on noise, and the rate has
                              to settle again on the signal that returns.
                              Read `locked` or `symbol_locked` for a loss:
                              about 30 ms, at worst 47 and 59 ms of 160
                              measured.                                  */
    double lock_metric;  /**< cos(2*phi) over the symbols, drives `symbol_locked`. */
    double lock_threshold; /**< `symbol_locked` declares strictly above this. */
    double car_last_error; /**< Pre-despread loop's residual, rad (slope 1). */
    double mpsk_last_error; /**< Post-despread carrier residual, rad.       */
    uint64_t state_samples; /**< Input samples since `state` was entered.   */
    uint64_t both_down_samples; /**< Input samples both flags have been down
                                     without a break (the release clock);
                                     in lost it keeps counting -- samples
                                     since the flags dropped. With
                                     reacquire, the symbol lock flag's
                                     clock alone.                         */
    uint64_t refused_hits;      /**< Hits refused as seeds by the seed domain
                                     (a Doppler at or past fs/2), and seeds
                                     the refine declined because neither
                                     estimator found a signal, since create
                                     or reset. The search went on over each
                                     one's tail.                          */
    uint64_t carrier_lock_n_noncoh; /**< The carrier lock's non-coherent
                                     count, the updates one decision sums
                                     (dp_async_dsss_receiver_get_carrier_lock_n_noncoh()):
                                     fixed at create.                     */
    int polarity_known; /**< The symbols' sign is known, so they are not
                             inverted:
                             dp_async_dsss_receiver_get_polarity_known().
                             `locked` does not wait for it. Always 0 with
                             the reference off
                             (dp_async_dsss_receiver_configure_reference()). */
  } dp_async_dsss_receiver_status_t;

  /**
   * @brief Read the status record, by value: the state; where the emitter
   *        is now (the live carrier), its chip phase, code rate and C/N0;
   *        the five lock flags with the symbol-lock metric and threshold; both
   *        carrier residuals; and the two clocks in input samples (since
   *        the state was entered; both flags down without a break).
   *
   * Cheap and allocation-free: every field is a read of live state. The
   * one-at-a-time getters report the same fields, `doppler_hz` apart (see
   * the record), and the three loop flags past `locked` are published here
   * alone; this is the face a controller reads. No timestamp: the
   * clocks are in input samples, and the holder, which owns the sample
   * clock, stamps the record.
   *
   * @param state Must be non-NULL.
   * @return The record, by value.
   * @code
   * >>> import numpy as np
   * >>> from doppler.dsss import AsyncDsssReceiver
   * >>> from doppler.wfm import Gold
   * >>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
   * >>> rx = AsyncDsssReceiver(code, chip_rate=3.069e6,
   * ...                        symbol_rate=2700.0, sample_rate=6.138e6,
   * ...                        frame=None)
   * >>> st = rx.status()
   * >>> (st.state, st.doppler_hz, st.code_locked, st.locked)   # searching
   * (0, 0.0, 0, 0)
   * >>> (st.carrier_locked, st.demod_carrier_locked, st.sync_locked)
   * (0, 0, 0)
   * >>> rx.seed(chip_phase=100.0, doppler_hz_est=-250.0, cn0_dbhz_est=50.0)
   * >>> st = rx.status()
   * >>> (st.state, round(st.doppler_hz, 6), st.cn0_dbhz_est)  # refining
   * (1, -250.0, 50.0)
   * >>> _ = rx.steps(np.zeros(2046, np.complex64))
   * >>> rx.status().state_samples                             # since seed
   * 2046
   *
   * @endcode
   */
  dp_async_dsss_receiver_status_t dp_async_dsss_receiver_status (
      const dp_async_dsss_receiver_state_t *state);

  /** @brief 1 once the release rule has fired: both lock flags were down,
   * continuously, for longer than `fade_hold_s` while tracking -- an
   * emitter that left, or a seed that never locked. The loops have stopped
   * and samples are consumed and discarded; the holder releases the
   * assignment and calls reset(). 0 in every other state, and always 0
   * with `fade_hold_s = 0`.
   * @param state  Must be non-NULL.
   * @return 1 in the lost state, else 0. */
  int dp_async_dsss_receiver_get_lost (const dp_async_dsss_receiver_state_t *state);

  /**
   * @brief Pin the embedded search's grid directly.
   * Forwards to `dp_correlator_configure_search_raw()` -- the escape hatch under
   * this object's `symbol_rate`-driven auto-sizing, for a power user who
   * wants a specific `(doppler_bins, n_noncoh)`. The pin replaces the whole
   * auto-sized grid, the window-tiled search included. Only meaningful
   * while searching; the search does not run again until the next
   * `reset()`.
   *
   * @param state         Must be non-NULL.
   * @param doppler_bins  The coherent depth to pin, in `[1, reps]`: 1, as
   *                      the receiver's continuous engine has `reps = 1`.
   * @param n_noncoh      Non-coherent looks accumulated per grid cell
   *                      (1..256); more looks buys sensitivity at the cost
   *                      of dwell, replacing the auto-sized count.
   * @return 0 on success; DP_ERR_INVALID on an invalid grid, DP_ERR_MEMORY
   *         on a failed allocation (see dp_correlator_configure_search_raw).
   * @code
   * >>> import numpy as np
   * >>> from doppler.dsss import AsyncDsssReceiver
   * >>> from doppler.wfm import Gold
   * >>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
   * >>> rx = AsyncDsssReceiver(code, chip_rate=3.069e6, symbol_rate=2700.0,
   * ...                        sample_rate=6.138e6, doppler_uncertainty=500.0,
   * ...                        frame=None)
   * >>> rx.configure_search_raw(doppler_bins=1, n_noncoh=16)  # pin it
   * >>> rx.refining                # still searching, on the pinned grid
   * 0
   *
   * @endcode
   */
  int dp_async_dsss_receiver_configure_search_raw (
      dp_async_dsss_receiver_state_t *state, size_t doppler_bins,
      size_t n_noncoh);

  /**
   * @brief Floor the refine's dwell at @p n_blocks, whatever the detection
   *        sizing asks
   *        (docs/design/async-dsss-receiver-measurements.md §12.16,
   *        #1265).
   *
   * A block is `refine_n_fft / refine_samples_per_symbol` symbols of time (16
   * by default, 5.33 ms at 3 ksym/s).
   *
   * With the fine estimate on, the dwell is that estimate's design or this
   * floor, whichever is the longer, rounded up to whole code periods. At
   * the CCSDS 415.1-B-1 point the design is 41 blocks at 2.2 GHz and 44 at
   * 2.8 GHz, so the default floor does nothing there. A longer floor
   * waits longer; the estimate is still of the latest dwell the design asks
   * for.
   *
   * With it off, CarrierAcquisition's dwell is sized for DETECTION at the
   * derated C/N0 (`cn0_dbhz - refine_design_margin_db`), so it shortens as the
   * C/N0 rises -- two blocks at 45 dB-Hz with the shipped margin -- while the
   * noise of the estimate it hands the tracking chain does not shorten
   * with it: 210 Hz at two blocks against a chain that pulls in from a few
   * hundred, so one hand-over in sixty landed outside and tracked the code
   * with the carrier never locked. Seven blocks (the default and the
   * floor dwell of docs/design/async-dsss-receiver-measurements.md §12.10)
   * hold the estimate to 77 Hz.
   *
   * Applied to the next seed -- a receiver already refining keeps its
   * dwell. A mutator's value, so it travels in the state blob (#2022).
   * `n_blocks` of 0 removes the floor; the value is clamped by
   * `refine_max_n_blocks` where that cap is lower.
   *
   * @param state     Must be non-NULL.
   * @param n_blocks  The floor, blocks.
   * @return `DP_OK`.
   * @code
   * >>> from doppler.dsss import AsyncDsssReceiver
   * >>> rx = AsyncDsssReceiver(code=[1, 0, 1, 1, 0, 0, 1], chip_rate=1e6,
   * ...                        symbol_rate=1e6 / 28.0, sample_rate=4e6, cn0_dbhz=60.0,
   * ...                        frame=None)
   * >>> rx.refine_min_blocks                     # the default floor
   * 7
   * >>> rx.set_refine_min_blocks(12)
   * >>> rx.refine_min_blocks
   * 12
   *
   * @endcode
   */
  int dp_async_dsss_receiver_set_refine_min_blocks (
      dp_async_dsss_receiver_state_t *state, size_t n_blocks);

  /**
   * @brief Set the workers the searcher fans its Doppler tiles across.
   *
   * Forwards to dp_correlator_set_threads() on the receiver's searcher, and
   * at the hand-over to dp_ppe_set_threads() on the fine estimate. Where that
   * searches chirp rates, create() has already started it at the default
   * count; another count's threads start at the next hand-over. Both are
   * bit-identical at every count, so this changes the cost of a steps() call
   * and nothing about its output.
   *
   * A new receiver asks for four threads (DP_ASYNC_DSSS_RX_SEARCH_THREADS), or
   * the online cores when there are fewer, so a searching receiver may keep
   * up to four cores awake. The searcher's workers start at the first
   * steps() call, so set to 1 before that it never starts any. The fine
   * estimate's, where create() started them, stay idle until the next
   * hand-over takes the new count. 0 asks for every online core.
   *
   * A pool that steps its receivers in parallel sets each one to 1. A
   * mutator's value, so it travels in the state blob (#2022), in one place: the searcher's own
   * blob, as the request, which dp_correlator_set_state() applies through
   * dp_correlator_set_threads(). A pool's 1 restores as 1 everywhere; a
   * writer's 0 restores as 0, which the reader runs on its own online
   * cores. The default travels as the count its writer asked for: a 2 from
   * a two-core machine stays 2 on a larger one, and a 4 stays 4 on a
   * smaller one, until this is called there. Setup path; not while another
   * thread is inside steps().
   *
   * @param state Must be non-NULL.
   * @param n     Thread count; 0 = online cores, 1 = serial.
   * @return `DP_OK`. The count actually running is
   *         dp_async_dsss_receiver_get_threads(); a searcher with one
   *         Doppler tile always runs 1.
   * @code
   * >>> from doppler.dsss import AsyncDsssReceiver
   * >>> rx = AsyncDsssReceiver(code=[1, 0, 1, 1, 0, 0, 1], chip_rate=1e6,
   * ...                        symbol_rate=1e6 / 28.0, sample_rate=4e6, cn0_dbhz=60.0,
   * ...                        frame=None)
   * >>> 1 <= rx.threads <= 4     # the default
   * True
   * >>> rx.set_threads(1)
   * >>> rx.threads
   * 1
   *
   * @endcode
   */
  int dp_async_dsss_receiver_set_threads (
      dp_async_dsss_receiver_state_t *state, int n);

  /**
   * @brief Take the @p rank-th surviving peak of a dwell, not the strongest.
   *
   * The searcher reports up to @ref DP_ASYNC_DSSS_RX_MAX_PEAKS peaks per
   * dwell, strongest first. The receiver drops every peak within one chip
   * (circularly) of a stronger one, so one signal's neighbouring cells hold
   * one place; then every peak a stronger signal's own sidelobes could
   * explain; then every peak within one chip of an excluded code phase
   * (set_exclusions()). The survivors are ranked from 0. A dwell with no
   * peak at this rank hands nothing off and the search goes on.
   *
   * The sidelobe rule, per cell: a strong signal's list also holds its
   * code's Doppler-offset sidelobes, up to dp_correlator_dsl_db() below it and
   * hundreds of chips from its phase (design acq-surface.md §8). A peak
   * counts as a second signal only if its test_stat exceeds what the
   * stronger signals' sidelobes can read AT ITS CELL by more than the
   * detector's own gate (dp_correlator_gate_stat()). Each stronger signal reads
   * its statistic on its own lag (dp_correlator_hit_t::test_stat_peak) times the
   * code's cross-ambiguity from it to this cell (dp_correlator_sidelobe_ratio()),
   * which reaches dp_correlator_dsl_db() only at the worst cells. The bound is
   * the strongest of these; on a deep block (get_coherent_bins() > 1) it
   * is the sum over the stronger signals on the peak's own Doppler row,
   * modulo the epoch rate, when that is larger, since their fixed sidelobes
   * can stack on one cell, and each is floored at dp_correlator_dsl_db() until a
   * strong signal's data splatter is modelled (doppler#2730). So the range
   * does not narrow with the number of signals on the air (doppler#2554),
   * and a sidelobe passes only when the noise on it alone would have
   * cleared the gate, the rate the search already runs at. A second
   * signal is taken well past dp_correlator_dsl_db() below a stronger one at
   * most cells: on a one-epoch search, measured, in every stream to 10 dB
   * below and in a fifth of them at 20 dB (design async-dsss-receiver.md
   * §7.2, the near-far limit). The model is one clean code period: when a
   * data transition falls inside the stronger signal's epoch -- common,
   * 55% of epochs at the specification's 1.8 epochs a symbol -- its
   * sidelobes read far above it at some cells (20.4 dB at one, measured by
   * native/validation/acq_emitter_floor.c), and only the gate stands
   * between them and a false second signal. Over the operating range the
   * gate held (the near-far sweep, data on both, took no sidelobe); past
   * it, or on a one-epoch search of a much stronger signal, it is not
   * bounded (doppler#2734). Searchers
   * that share a stream and its block grid (get_coherent_bins()) and hold
   * ranks 0..k-1 therefore take k different signals in one dwell. Takes
   * effect at the next dwell. A mutator's value, so it travels in the state
   * blob (#2022).
   *
   * @param state Must be non-NULL.
   * @param rank  0 (the strongest, the default) to
   *              @ref DP_ASYNC_DSSS_RX_MAX_PEAKS - 1.
   * @return `DP_OK`; `DP_ERR_INVALID` (rank unchanged) past the list.
   * @code
   * >>> from doppler.dsss import AsyncDsssReceiver
   * >>> rx = AsyncDsssReceiver(code=[1, 0, 1, 1, 0, 0, 1], chip_rate=1e6,
   * ...                        symbol_rate=1e6 / 28.0, sample_rate=4e6, cn0_dbhz=60.0,
   * ...                        frame=None)
   * >>> rx.set_rank(1)
   * >>> rx.rank
   * 1
   *
   * @endcode
   */
  int dp_async_dsss_receiver_set_rank (dp_async_dsss_receiver_state_t *state,
                                       size_t rank);

  /** @brief Which surviving peak of a dwell the search takes; 0 = the
   *  strongest. Set with dp_async_dsss_receiver_set_rank().
   *  @param state  Must be non-NULL.
   *  @return The rank, 0 to DP_ASYNC_DSSS_RX_MAX_PEAKS - 1. */
  size_t dp_async_dsss_receiver_get_rank (
      const dp_async_dsss_receiver_state_t *state);

  /**
   * @brief Code phases the search must not take: signals another receiver
   *        already tracks.
   *
   * Replaces the list. A peak within one chip, circularly, of any of them is
   * dropped from a dwell's list at any Doppler, before ranking
   * (set_rank()). Phases are chips in status().chip_phase's convention, at
   * the sample after the last one fed when they are set, and are folded
   * into [0, code_len); a dwell decided calls later carries them from that
   * sample to its own. An empty list (the default) excludes
   * nothing. A tracking receiver is not affected: the list applies to its
   * next search. A mutator's value, so it travels in the state blob
   * (#2022).
   *
   * @param state       Must be non-NULL.
   * @param phases      Code phases, chips; finite. May be NULL when
   *                    @p phases_len is 0.
   * @param phases_len  At most @ref DP_ASYNC_DSSS_RX_MAX_EXCLUSIONS.
   * @return `DP_OK`; `DP_ERR_INVALID` (list unchanged) on a non-finite
   *         phase or too many.
   * @code
   * >>> import numpy as np
   * >>> from doppler.dsss import AsyncDsssReceiver
   * >>> rx = AsyncDsssReceiver(code=[1, 0, 1, 1, 0, 0, 1], chip_rate=1e6,
   * ...                        symbol_rate=1e6 / 28.0, sample_rate=4e6, cn0_dbhz=60.0,
   * ...                        frame=None)
   * >>> rx.set_exclusions(np.array([2.5, 9.0]))   # 9 folds to 2
   * >>> rx.n_exclusions
   * 2
   *
   * @endcode
   */
  int dp_async_dsss_receiver_set_exclusions (
      dp_async_dsss_receiver_state_t *state, const double *phases,
      size_t phases_len);

  /** @brief Code phases set_exclusions() holds.
   *  @param state  Must be non-NULL.
   *  @return Count, 0 to DP_ASYNC_DSSS_RX_MAX_EXCLUSIONS. */
  size_t dp_async_dsss_receiver_get_n_exclusions (
      const dp_async_dsss_receiver_state_t *state);

  /** @brief Workers the searcher runs, the calling thread included; 1 =
   *  serial. At most four on a new receiver; set with
   *  dp_async_dsss_receiver_set_threads().
   *  @param state  Must be non-NULL.
   *  @return The embedded search's thread count, >= 1. */
  int dp_async_dsss_receiver_get_threads (
      const dp_async_dsss_receiver_state_t *state);

  /**
   * @brief The searcher's slow-time depth D: epochs per coherent dwell.
   *
   * Derived at create from the gap `frame` opens with and `doppler_rate`
   * (dp_async_dsss_receiver_create()); 1 without a code-only window. Every
   * restarted search -- reset(), a release with `reacquire`, a refused
   * hand-over, configure_search_raw() -- starts its next dwell on a
   * multiple of `D * code_len * spc` input samples counted from create: the
   * receiver discards input up to that boundary first, at most one block.
   * Receivers fed the same stream from create therefore search on the same
   * block grid.
   *
   * @param state Must be non-NULL.
   * @return D, >= 1.
   * @code
   * >>> import numpy as np
   * >>> from doppler.dsss import AsyncDsssReceiver
   * >>> from doppler.wfm import Ccsds415Frame, Gold
   * >>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
   * >>> rx = AsyncDsssReceiver(code, chip_rate=3.069e6, symbol_rate=2700.0,
   * ...                        sample_rate=6.138e6, doppler_uncertainty=500.0,
   * ...                        frame=None)
   * >>> rx.coherent_bins                  # no code-only window
   * 1
   * >>> rx = AsyncDsssReceiver(code, chip_rate=3.069e6, symbol_rate=2700.0,
   * ...                        sample_rate=6.138e6, doppler_uncertainty=500.0,
   * ...                        frame=Ccsds415Frame(gap_sym=170))
   * >>> rx.coherent_bins                  # 187 epochs: 94, run 7-smooth
   * 90
   *
   * @endcode
   */
  size_t dp_async_dsss_receiver_get_coherent_bins (
      const dp_async_dsss_receiver_state_t *state);

  /**
   * @brief The carrier lock's non-coherent count this receiver was built
   *        with, dp_async_dsss_receiver_carrier_lock_n_noncoh() at its
   *        `cn0_dbhz`.
   *
   * A decision sums that many updates, one a code period. The flag declares
   * after the fewest decisions in a row that keep its false declares on
   * noise to DP_ASYNC_DSSS_RX_LOCK_DECLARE over DP_ASYNC_DSSS_RX_LOCK_SPAN_S
   * (1e-2 over 600 s), at DP_ASYNC_DSSS_RX_CAR_LOCK_PFA a decision: the
   * `n_up` of dp_async_dsss_receiver_get_car_lock_rule(). So the carrier
   * flag's least time to declare is this count times the code period times
   * `n_up`, which the application holds against its own lock-time
   * allocation.
   *
   * @param state  Must be non-NULL.
   * @return The count, updates (never 0: create() refuses that).
   */
  size_t dp_async_dsss_receiver_get_carrier_lock_n_noncoh (
      const dp_async_dsss_receiver_state_t *state);

  /**
   * @brief Re-tune the live-tracking Dll's code-lock detector directly.
   * Forwards to `dp_dll_configure_lock_raw()` on the live tracking Dll (the
   * one behind `get_code_locked()`), NOT the refine-stage collection Dll. It
   * retunes the pass the receiver is in: every start of the chain (a seed,
   * the hand-over, reset() or configure_chain_raw()) puts back the rule
   * sized for the grid, so call it once tracking.
   * The detector is the hysteretic lockdet over the DLL's per-N-look CFAR
   * statistic — the levels and verify counts trade declare latency against
   * false-alarm rate.
   *
   * The rule this replaces is sized when the chain is built, from rates the
   * application chooses, by the detection module and not here: the
   * non-coherent count by dp_det_n_noncoh() (at the detection and
   * false-alarm probabilities, and the design C/N0) and the drop count by
   * dp_det_verify_count() (at its miss probability and false-drop budget),
   * handed to dp_dll_configure_lock(). The values are set in
   * adr_build_track_chain() (async_dsss_receiver_core.c); this header does
   * not restate them.
   *
   * @param state        Must be non-NULL.
   * @param up_thresh    CFAR-statistic level to declare code lock (hit
   *                     when the statistic exceeds it).
   * @param down_thresh  Level below which a look is a miss; choose
   *                     <= @p up_thresh for level hysteresis.
   * @param n_looks      Looks per decision — the DLL's non-coherent
   *                     integration depth feeding one statistic.
   * @param alpha        EMA smoothing coefficient on the lock statistic
   *                     (0..1); smaller is smoother/slower.
   * @param n_up         Consecutive hits required to declare lock.
   * @param n_down       Consecutive misses required to drop lock.
   * @code
   * >>> import numpy as np
   * >>> from doppler.dsss import AsyncDsssReceiver
   * >>> from doppler.wfm import Gold
   * >>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
   * >>> rx = AsyncDsssReceiver(code, chip_rate=3.069e6, symbol_rate=2700.0,
   * ...                        sample_rate=6.138e6, doppler_uncertainty=500.0,
   * ...                        frame=None)
   * >>> rx.configure_lock_raw(up_thresh=0.4, down_thresh=0.2, n_looks=20,
   * ...                       alpha=0.1, n_up=5, n_down=3)
   * >>> rx.tracking                       # undone at the next hand-over
   * 0
   *
   * @endcode
   */
  void dp_async_dsss_receiver_configure_lock_raw (
      dp_async_dsss_receiver_state_t *state, double up_thresh,
      double down_thresh, size_t n_looks, double alpha, uint32_t n_up,
      uint32_t n_down);

  /**
   * @brief Resolve the 180 degree ambiguity from a known code-only window.
   *
   * A frame opens with `window_len` code-only symbols (the code alone,
   * data bit 0), whose truth the receiver knows. The carrier can lock at
   * either 0 or pi, so the demodulated payload may arrive inverted. This
   * finds the window in the output: the decisions of the most recent
   * `min(window_len, 126)` symbols are counted for transitions, and a count
   * below the threshold sized by dp_det_transition_threshold() at a
   * decision error of 0.019 and a 5e-4 target declares a window. The
   * polarity is the sign of the summed real parts over that same span, and
   * the receiver's outputs from there on are multiplied by it. The window is
   * data bit 0, which the library's 1 - 2b map reads +1, so a window that
   * sums negative is an inverted lock. It is recomputed at every detection
   * and held in between. Until the first one the outputs are unflipped.
   * Losing the symbol lock starts the search for a window over
   * (dp_async_dsss_receiver_get_polarity_known()).
   *
   * A decision is one output of the receiver, which emits one output per
   * symbol.
   *
   * The bound. The receiver knows only "a data-free window of N symbols", so
   * it cannot tell a code window from payload with the same run, and it does
   * not try: any run of identical decisions at least `span` long is taken as
   * a window. Three cases follow from that.
   *  - A run of zeros is harmless: it reads as the gap does, so the polarity
   *    it sets is the one the frame had.
   *  - A run of ones of at least `span` decisions inverts the output until
   *    the next window is declared.
   *  - Random payload has about half its pairs transitioning, far above the
   *    threshold, and never declares.
   * The span is the design choice that sets how long a run it takes, so it
   * is measured, not argued. Gating the declaration on the frame position
   * was considered and refused: it needs the frame period, which varies with
   * the data length and the user's framing, and it would tie the receiver to
   * one frame layout.
   *
   * @code
   * >>> import numpy as np
   * >>> from doppler.dsss import AsyncDsssReceiver
   * >>> from doppler.wfm import Gold
   * >>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
   * >>> rx = AsyncDsssReceiver(code, chip_rate=3.069e6, symbol_rate=2700.0,
   * ...                        sample_rate=6.138e6, doppler_uncertainty=500.0,
   * ...                        frame=None)
   * >>> rx.configure_reference(window_len=275)  # the 415 frame's window
   * >>> rx.configure_reference(window_len=0)    # and off again
   * @endcode
   *
   * @param state       Must be non-NULL.
   * @param window_len  Code-only symbols at a frame's start: 0 switches the
   *                    reference off (the default). Otherwise the window is
   *                    refused when no transition count meets the target at
   *                    its span, min(window_len, 126). Every window of 43 or
   *                    more is taken, and 1 is always refused; the windows
   *                    below 43 are the threshold's answer and are not a
   *                    contract. The 415 frame passes
   *                    DP_CCSDS_415_CODE_ONLY_SYM (275).
   * @return `DP_OK`, or `DP_ERR_INVALID` for a refused window (nothing is
   *         changed then, and window_len keeps its last accepted value).
   */
  int dp_async_dsss_receiver_configure_reference (
      dp_async_dsss_receiver_state_t *state, size_t window_len);

  /**
   * @brief Pin the live-tracking despread/resample/demod grid directly.
   * The escape hatch for the composition-specific knob: `segments` (the
   * live Dll's tracking parameter) and `sps`/`n` (MpskReceiver's samples
   * and terminal outputs per symbol) are independently overridable,
   * still bridged by a freshly-sized `RateConverter` and never coupled to
   * each other. While searching/refining it re-pins the grid used to build
   * the next tracking chain; once tracking it rebuilds `dll`/`rc`/`rx` in
   * place, allocating every replacement before adopting it, and re-seeds
   * the rebuilt chain from the carrier status() reports, so a retune keeps the signal
   * it was tracking.
   *
   * The new grid is checked as create() checked the first, before anything
   * is rebuilt, and refused with the receiver left on its prior grid: the
   * Dll's domain at @p segments, @p sps >= 2, a symbol period of at most
   * 2^20 Dll partials, which the Dll's aid would otherwise refuse mid-build
   * (doppler#2103), and an @p n MpskReceiver would refuse (#2421). Still an
   * abort: an allocation failure in the rebuild (doppler#2112).
   *
   * @param state     Must be non-NULL.
   * @param segments  Live-tracking Dll segments per code period.
   * @param sps       MpskReceiver samples per symbol (the resample target),
   *                  >= 2.
   * @param n         MpskReceiver's terminal outputs per symbol (`m_out`):
   *                  inside dp_ratesync_m_ok() (even, 2..8) and at most
   *                  @p sps -- dp_mpsk_rx_m_out_ok(), the rule create()'s own
   *                  derived `n` satisfies, so get_n() always re-applies
   *                  (doppler#2650). It need not divide @p sps.
   * @return 0 on success, -1 on a grid refused as above.
   * @code
   * >>> import numpy as np
   * >>> from doppler.dsss import AsyncDsssReceiver
   * >>> from doppler.wfm import Gold
   * >>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
   * >>> rx = AsyncDsssReceiver(code, chip_rate=3.069e6, symbol_rate=2700.0,
   * ...                        sample_rate=6.138e6, doppler_uncertainty=500.0,
   * ...                        frame=None)
   * >>> rx.configure_chain_raw(segments=6, sps=8, n=8)  # re-pin the chain
   * >>> rx.segments                       # tracking grid updated in place
   * 6
   *
   * @endcode
   */
  int dp_async_dsss_receiver_configure_chain_raw (
      dp_async_dsss_receiver_state_t *state, size_t segments, size_t sps,
      int n);

  /** @brief 1 once the live tracking chain is built and demodulating; 0 in
   *  every other state.
   *  @param state  Must be non-NULL.
   *  @return 1 in the tracking state, else 0. */
  int    dp_async_dsss_receiver_get_tracking (
      const dp_async_dsss_receiver_state_t *state);
  /** @brief 1 while refining: the carrier estimate's dwell; 0 in every
   *  other state.
   *  @param state  Must be non-NULL.
   *  @return 1 in the refining state, else 0. */
  int    dp_async_dsss_receiver_get_refining (
      const dp_async_dsss_receiver_state_t *state);
  /** @brief The HAND-OVER's Doppler, Hz: what the live chain was built
   *  from, frozen for the track's whole tenure -- the seed's while
   *  refining, the refine's estimate from the hand-over on. It does not
   *  follow the carrier: under a 400 Hz/s ramp it is 400 Hz stale a
   *  second later. Where the emitter is now is status().doppler_hz, a
   *  field of the same name with the other meaning.
   *  @param state  Must be non-NULL.
   *  @return Doppler, Hz; 0 after create, reset() or a refused
   *          hand-over. */
  double dp_async_dsss_receiver_get_doppler_hz (
      const dp_async_dsss_receiver_state_t *state);
  /** @brief The seed's C/N0 estimate, dB-Hz, unchanged until reset().
   *  @param state  Must be non-NULL.
   *  @return C/N0, dB-Hz; 0 after create and reset(). */
  double dp_async_dsss_receiver_get_cn0_dbhz_est (
      const dp_async_dsss_receiver_state_t *state);
  /** @brief The C/N0 now, dB-Hz, while tracking: the code lock's newest
   *  reading, the number the "<prefix>.cn0" probe reports, with or without
   *  telemetry. One reading is noisy, so show a mean of several. The seed's
   *  own estimate, which stays as it was, is cn0_dbhz_est.
   *  @param state  Must be non-NULL.
   *  @return C/N0, dB-Hz; 0 when not tracking, before the code lock's first
   *          decision, and for a reading of 1 Hz or less, which noise alone
   *          gives about half the time. */
  double dp_async_dsss_receiver_get_cn0_dbhz_now (
      const dp_async_dsss_receiver_state_t *state);
  /** @brief The live-tracking Dll's partial correlations per code period.
   *  @param state  Must be non-NULL.
   *  @return Segments; set at create or by configure_chain_raw(). */
  size_t dp_async_dsss_receiver_get_segments (
      const dp_async_dsss_receiver_state_t *state);
  /** @brief MpskReceiver's samples per symbol.
   *  @param state  Must be non-NULL.
   *  @return Samples per symbol; set at create or by
   *          configure_chain_raw(). */
  size_t dp_async_dsss_receiver_get_sps (const dp_async_dsss_receiver_state_t *state);
  /** @brief MpskReceiver's terminal outputs per symbol (even, 2..8).
   *  @param state  Must be non-NULL.
   *  @return Outputs per symbol; set at create or by
   *          configure_chain_raw(). */
  int    dp_async_dsss_receiver_get_n (const dp_async_dsss_receiver_state_t *state);
  /** @brief The code phase, chips, at the sample after the last one fed,
   *  in the Dll's instantaneous convention -- the mirror of
   *  dp_correlator_hit_t::code_phase's correlation-lag convention
   *  (dp_correlator_build_handoff()). Tracking, it is the live Dll's phase
   *  carried over the partial period the chain holds (it runs whole
   *  periods), so it names the same sample a search's picks are carried to
   *  at any sample rate (#3063). While refining there is no live Dll: it is
   *  the seed's phase advanced by the clock dilation since, the phase the
   *  hand-over starts the live chain from.
   *  @param state  Must be non-NULL.
   *  @return Code phase, chips. */
  double dp_async_dsss_receiver_get_chip_phase (
      const dp_async_dsss_receiver_state_t *state);
  /** @brief The Dll's code rate, chips per nominal chip (~1.0 at lock),
   *  without the carrier aid; a coasting Dll reports its held rate.
   *  @param state  Must be non-NULL.
   *  @return Code rate, chips per nominal chip. */
  double dp_async_dsss_receiver_get_code_rate (
      const dp_async_dsss_receiver_state_t *state);
  /** @brief The carrier lock statistic of the MpskReceiver this receiver
   *  tracks with: the EMA of its M-th-power lock signal, near 1 when locked
   *  and near 0 on noise.
   *  @param state  Must be non-NULL.
   *  @return The MpskReceiver's lock statistic. */
  double dp_async_dsss_receiver_get_lock (
      const dp_async_dsss_receiver_state_t *state);
  /** @brief A guide to the reliability of the delivered symbols: tracking,
   *  with all five lock flags up (code, carrier, demodulator carrier, symbol,
   *  and timing with its rate settled).
   *
   *  It has latency. Symbols after the flag rises are deemed reliable, and
   *  some before it may be as well. On the way down each lock needs a run of
   *  failed checks before it drops, so symbols just before the flag falls may
   *  already be bad. It holds nothing back: every symbol comes out from the
   *  start of tracking, and which to use is the caller's choice.
   *
   *  With a frame that opens with a gap, take the bits once `polarity_known`
   *  is up as well, or take frames(), which needs neither.
   *
   *  It is a statement about signals at or above the `cn0_dbhz` given to
   *  create(), where every flag's test is sized: set that to the weakest
   *  signal expected. A weaker signal can decode with this at 0; read the
   *  flags one by one in dp_async_dsss_receiver_status(). It is reported and
   *  acts on nothing: the release and the coast act on the symbol and code
   *  flags.
   *
   *  It falls with the first flag that falls, so a signal that vanishes is
   *  reported by the symbol lock, in about 30 ms at the 415.1 point (the
   *  median at 3,000 symbols a second, 4 and 10 dB; the longest of 160 took
   *  47 ms). One loop that loses lock while
   *  the symbols stay good is reported later, by its own flag: about 45 ms
   *  for the code, 75 ms for the carrier and 260 ms for the timing, the run
   *  of misses each needs
   *  (docs/design/async-dsss-receiver.md, "`locked`: one answer from the
   *  five"). In a stretch without transitions the timing flag holds its last
   *  answer.
   *
   *  Symbols come out from the hand-over on, and this confirms them later:
   *  the timing flag is last, 0.4 s after the hand-over at 4 dB (0.9 s the
   *  longest of 80 draws) and 0.3 s at 10 dB (0.43 s the longest), counted by
   *  `validate_async_dsss_receiver_lock --one-test`. Most symbols in between
   *  are good, and an early few may be a symbol out of place.
   *
   *  It is as careful after a fade: the timing rate settles again on the
   *  returned signal, so this is back about 0.2 s after a fade of 50 to
   *  100 ms, and 0.3 to 0.6 s after 250 ms to 1 s (medians, 4 and 10 dB; the
   *  longest of 1,600 took 1.25 s). The symbols come out meanwhile
   *  (`validate_async_dsss_receiver_lock --fades`).
   *  @param state  Must be non-NULL.
   *  @return 1 while all five are up, else 0. */
  int dp_async_dsss_receiver_get_locked (
      const dp_async_dsss_receiver_state_t *state);
  /** @brief The symbol lock's flag: get_lock_metric() over
   *  get_lock_threshold() for a run of blocks, and under it for another to
   *  drop (dp_async_dsss_receiver_get_sym_lock_rule() has both runs). The
   *  flag the release rule and a pool's holder act on.
   *
   *  It is the status record's `demod_carrier_locked` too: one test, two
   *  names, always equal, a coast included. So `locked` is four independent
   *  tests in five fields.
   *
   *  When the signal goes, it drops in about 30 ms at the 415.1 point (the
   *  median), and within three blocks, 39 ms, in about 94 losses in 100; in
   *  the rest a block of noise
   *  passed, and it waits for a new run of misses (59 ms the longest of 160
   *  measured).
   *  @param state  Must be non-NULL.
   *  @return 1 while symbol lock is declared, else 0. */
  int dp_async_dsss_receiver_get_symbol_locked (
      const dp_async_dsss_receiver_state_t *state);
  /** @brief Binary code-lock flag from the live tracking Dll's own
   * verify-counted (pfa-tuned) lock detector — the fundamental DSSS "am I
   * despreading" lock, de-chattered by up/down hysteresis.
   *
   * This is the flag 415.1-B-1 §7.4.1's "short-code PN lock" names: its
   * acquisition requirement, PN lock with probability at least 0.9 within
   * 20 s of the signal's arrival, anywhere in +/-1,500 Hz of best lock, is
   * read on it (validate_async_dsss_receiver_pullin). Its full sweep
   * (docs/design/async-dsss-receiver-measurements/final-9ce208250/) locks
   * every draw within 20 s: in the static cells, 60 of 60, a 95% Wilson
   * lower limit of 0.94, so the requirement is demonstrated there; in the
   * +/-11 Hz/s cells, 26 to 34 of as many, lower limits 0.87 to 0.90, so
   * it is not refuted. Its `--check` asserts not refuted, on one draw.
   * @param state  Must be non-NULL.
   * @return 1 while code lock is declared, else 0. */
  int dp_async_dsss_receiver_get_code_locked (
      const dp_async_dsss_receiver_state_t *state);
  /** @brief Symbols a track emits before its loops have settled: where a
   * steady-state measurement of a track's symbols may start.
   *
   * The pre-despread carrier loop's settle time
   * (dp_carrier_nda_settle_time(), at this receiver's update period and
   * detector delay) in symbols, plus the timing loop's
   * (dp_mpsk_receiver_get_settle_time(); the demodulator's own carrier loop
   * is off and adds nothing). They add because the timing loop has nothing to
   * work on until the carrier is on its axis. Known at create(), and the same
   * before a hand-over as after it. Counted from the first symbol
   * a track emits, which is the hand-over, since nothing is emitted while
   * the receiver searches and refines; a track taken up after a release
   * starts the count again. The symbol lock (`symbol_locked`) declares inside
   * this span, while the timing is still pulling in, so a
   * decode scored from the flag counts the pull-in's errors.
   * @param state  Must be non-NULL.
   * @return Symbols, from the first one of a track. */
  double dp_async_dsss_receiver_get_settle_time (
      const dp_async_dsss_receiver_state_t *state);
  /** @brief The pre-despread carrier loop's last phase error (rad): the
   * residual carrier phase the loop (which de-rotates before the Dll) is not
   * nulling, as its loop filter takes it -- carrier_nda's discriminator
   * divided by its slope (dp_carrier_nda_loop_error()), so radians near lock.
   * The ".car.e" probe is the raw discriminator, twice this.
   * @param state  Must be non-NULL.
   * @return Phase error, radians. */
  double dp_async_dsss_receiver_get_car_last_error (
      const dp_async_dsss_receiver_state_t *state);
  /** @brief The pre-despread carrier loop's output = NCO frequency
   * command, cycles/sample of the front-end (chip_rate*spc) rate.
   * @param state  Must be non-NULL.
   * @return NCO command, cycles/sample at chip_rate * spc. */
  double dp_async_dsss_receiver_get_car_nco_freq (
      const dp_async_dsss_receiver_state_t *state);
  /** @brief The demodulator's carrier phase discriminator (rad): the phase
   * left on the last symbol, which the pre-despread loop did not remove. No
   * loop acts on it.
   * @param state  Must be non-NULL.
   * @return Phase error, radians. */
  double dp_async_dsss_receiver_get_mpsk_last_error (
      const dp_async_dsss_receiver_state_t *state);
  /** @brief Symbol-lock metric: the last whole block's sum of `I^2 - Q^2`
   * over its sum of `I^2 + Q^2`, cos(2*phi) weighted by power (near +1
   * locked, near 0 on noise). Drives `symbol_locked`.
   * @param state  Must be non-NULL.
   * @return The metric, in -1..+1; reset when the track chain is built. */
  double dp_async_dsss_receiver_get_lock_metric (
      const dp_async_dsss_receiver_state_t *state);
  /** @brief The lock-metric threshold `symbol_locked` is declared strictly above
   * and dropped under: the ratio noise passes once in 1 /
   * DP_ASYNC_DSSS_RX_SYM_LOCK_PFA blocks, never over DP_ASYNC_DSSS_RX_LOCK_UP.
   * @param state  Must be non-NULL.
   * @return The threshold. */
  double dp_async_dsss_receiver_get_lock_threshold (
      const dp_async_dsss_receiver_state_t *state);

  /** @brief The rules behind the receiver's five lock decisions, each its
   *         levels and verify counts (dp_lockdet_rule_t), for a caller that
   *         draws a lock statistic beside the line it is decided against.
   *
   * - sym: the symbol-lock decision (`symbol_locked`) on the lock metric,
   *   its counts in blocks and its level dp_det_ratio_threshold();
   *   telemetry ".sym.lock". The demod rule is the same one;
   * - car: the pre-despread carrier loop's decision on its lock metric
   *   (dp_carrier_nda_get_lock_rule()); ".car.lock";
   * - code: the Dll's decision on its statistic R
   *   (dp_dll_get_lock_rule()), as configure_lock_raw() last retuned it on
   *   the Dll held now; ".code.lock";
   * - demod, demod_sync: the demodulator's carrier and timing decisions
   *   (dp_mpsk_receiver_get_lock_rule(), _get_sync_lock_rule());
   *   ".demod.lock" and ".demod.sync.lock".
   *
   * The tracking chain is restarted at every hand-over, so read them after
   * it; each start sets the same rules.
   * @param state  Must be non-NULL.
   * @return The rule. */
  dp_lockdet_rule_t dp_async_dsss_receiver_get_sym_lock_rule (
      const dp_async_dsss_receiver_state_t *state);
  /** @brief The carrier loop's lock rule; see
   *         dp_async_dsss_receiver_get_sym_lock_rule().
   * @param state  Must be non-NULL.
   * @return The rule. */
  dp_lockdet_rule_t dp_async_dsss_receiver_get_car_lock_rule (
      const dp_async_dsss_receiver_state_t *state);
  /** @brief The code loop's lock rule; see
   *         dp_async_dsss_receiver_get_sym_lock_rule().
   * @param state  Must be non-NULL.
   * @return The rule. */
  dp_lockdet_rule_t dp_async_dsss_receiver_get_code_lock_rule (
      const dp_async_dsss_receiver_state_t *state);
  /** @brief The demodulator's carrier lock rule; see
   *         dp_async_dsss_receiver_get_sym_lock_rule().
   * @param state  Must be non-NULL.
   * @return The rule. */
  dp_lockdet_rule_t dp_async_dsss_receiver_get_demod_lock_rule (
      const dp_async_dsss_receiver_state_t *state);
  /** @brief The demodulator's timing lock rule; see
   *         dp_async_dsss_receiver_get_sym_lock_rule().
   * @param state  Must be non-NULL.
   * @return The rule. */
  dp_lockdet_rule_t dp_async_dsss_receiver_get_demod_sync_lock_rule (
      const dp_async_dsss_receiver_state_t *state);

  /** @brief Which estimate the live chain's Doppler came from:
   *         DP_ASYNC_DSSS_RX_HO_NONE until a hand-over, then _SEED, _DATA or
   *         _FINE (the refine's choice), or _SEED at the seed itself with
   *         refine false; NONE again at the next seed that refines.
   * @param state  Must be non-NULL.
   * @return One of the DP_ASYNC_DSSS_RX_HO_* values. */
  int dp_async_dsss_receiver_get_handover_source (
      const dp_async_dsss_receiver_state_t *state);

  /* ── Serializable state (standard bytes interface; see dp_state.h) ──────
   * Composition: acq + refine_lo + refine_dll + (refine_rc + ca, with the
   * fine estimate off) + car + dll + rc + rx, a shape fixed at
   * create; segments/sps/n/
   * refine_segments are the layout key. */

  /**
   * @brief The receiver's own fields in its state blob, after the
   *        envelope and before the children.
   *
   * Written whole by dp_async_dsss_receiver_get_state(); every field
   * mirrors the dp_async_dsss_receiver_state_t field of the same name.
   */
  typedef struct
  {
    uint8_t  state;        /**< dp_async_dsss_rx_state_t value.             */
    uint8_t  had_lock;     /**< v4: both flags have been up; the loops
                                coast. */
    uint8_t  _pad[6]; /**< eight NAMED bytes with the two above:
                           unnamed padding is indeterminate in a
                           designated initialiser, and a blob that
                           carried it would not round-trip byte for byte
                           under every compiler. */
    double   seed_chip_phase;     /**< The seed's chip phase, chips.     */
    double   seed_doppler_hz_est; /**< The seed's Doppler, Hz.           */
    double   doppler_hz_est;      /**< Seed or refined Doppler, Hz.      */
    double   cn0_dbhz_est;        /**< The seed's C/N0, dB-Hz.           */
    uint64_t segments;        /**< Layout key: must match the receiver. */
    uint64_t sps;             /**< Layout key: must match the receiver. */
    uint64_t n;               /**< Layout key: must match the receiver. */
    uint64_t refine_segments; /**< Layout key: must match the receiver. */
    uint64_t refine_samples_fed; /**< Raw samples fed to the refine chain. */
    uint64_t car_carry_len;   /**< Live carry samples, < tsamps.        */
    uint64_t state_samples;   /**< Samples since the state was entered. */
    uint64_t both_down_samples; /**< The release clock, samples.        */
    uint64_t refused_hits; /**< v8: the searching hits refused as seeds. */
    uint64_t refine_min_blocks; /**< v9: set_refine_min_blocks()'s value, a
                                     mutator's, so it travels (#2022). */
    uint64_t samples_in;    /**< v12: input samples since create.        */
    uint64_t align_pending; /**< v12: 0 or 1, a dwell alignment owed.    */
    uint64_t rank;          /**< v13: set_rank()'s value (#2022).        */
    uint64_t n_excl;        /**< v13: set_exclusions()'s count ...       */
    double   excl[DP_ASYNC_DSSS_RX_MAX_EXCLUSIONS]; /**< ... and phases, the
                                 unused tail zeroed.                     */
    uint64_t srch_origin;   /**< v14: the search resampler's origin, an
                                 input index.                            */
    uint64_t srch_n;        /**< v14: search samples since it.           */
    uint64_t srch_hist_len; /**< v14: the hand-off history's live count. */
    uint64_t pooled;        /**< v15: set_pooled()'s value (#2022).      */
    uint64_t pick_want;     /**< v15: set_search_only()'s value.         */
    uint64_t n_picks;       /**< v15: picks not yet taken ...            */
    double   pick_phase[DP_ASYNC_DSSS_RX_MAX_PEAKS]; /**< ... their phases, */
    double   pick_doppler[DP_ASYNC_DSSS_RX_MAX_PEAKS]; /**< Dopplers and    */
    double   pick_cn0[DP_ASYNC_DSSS_RX_MAX_PEAKS];     /**< C/N0s, the unused
                                 tails zeroed.                           */
    uint64_t refine_hist_cap; /**< v17: layout key, the hand-over ring's
                                   size; must match the receiver.       */
    uint64_t refine_hist_len; /**< v17: the ring's live count, always
                                   min(refine_samples_fed, cap); packed
                                   oldest first after the carry.        */
    uint64_t excl_at; /**< v18: the sample the exclusions name.          */
    uint64_t pick_at[DP_ASYNC_DSSS_RX_MAX_PEAKS]; /**< v18: each pick's
                                   sample, the unused tail zeroed.      */
    uint64_t ho_src; /**< v19: DP_ASYNC_DSSS_RX_HO_*, refused past 3 (v23). */
    uint64_t fine_n; /**< v23: the fine hand-over's sums so far, at most
                          fine_cap; the buffer follows the refine ring. */
    uint64_t hold_cap; /**< v24: layout key, the store's capacity
                            (#2469); the store follows the fine buffer,
                            hold_cap symbols. */
    uint64_t hold_len; /**< v24: symbols held, at most hold_cap; the rest
                            of the store packed as zeros. */
    uint64_t ref_win;   /**< v25: layout key, configure_reference()'s
                             window_len; must match the receiver.         */
    uint64_t ref_len;   /**< v25: ring entries filled, at most ref_span.   */
    uint64_t ref_head;  /**< v25: the ring's next write.                   */
    int64_t  ref_pol;   /**< v25: +1 or -1.                                */
    uint64_t ref_known; /**< v25: 1 once a window has been found.          */
    uint64_t refine_periods; /**< v28: code periods refined since the seed;
                                  with the fine estimate, the refine's
                                  clock, checked against the samples fed. */
    uint64_t refine_dwell_periods; /**< v28: the fine estimate's dwell, whole
                                        code periods; 0 with it off. */
    uint64_t place_n; /**< v39: partials since the hand-over; their places
                           follow this struct, by partial.             */
    uint64_t place_rc_out; /**< v39: the rate converter's outputs since.   */
    double   place_wrap_t; /**< v39: the code clock's last wrap, an input
                                sample; NaN until one is seen.          */
    double fade_hold_s; /**< v40: set_fade_hold_s()'s value. */
  } dp_async_dsss_receiver_extra_t;

/** @brief Envelope magic ("ADRX") identifying an AsyncDsssReceiver blob. */
#define DP_ASYNC_DSSS_RECEIVER_STATE_MAGIC DP_FOURCC ('A', 'D', 'R', 'X')
/** @brief Layout version of the AsyncDsssReceiver blob (history below). */
#define DP_ASYNC_DSSS_RECEIVER_STATE_VERSION 40u /* v40: the frame reader (#4214); v39: where each symbol sits on the input clock (#4214); v38: the held symbols have their sign already (#982); v37: the demodulator's carrier loop is off (#982), so an older blob, whose demodulator brings its loop back, is refused; v36: the carrier's hold point is the carrier's own (#4098); v35: the timing rate's hold is the timing loop's own (#4098); v34: v31's count is gone (#4090); v33: the timing rate's hold, and the symbol lock's sums are the demodulator's (#4040); v32: LockDet's stated rates (#4046); v31: the code periods run since the hand-over or the last hold (#4055); v28: the refine's carrier wipe-off is an LO ('LO' child for refine_lo), its Costas loop gone, and with the fine estimate its clock is packed and refine_rc and ca are not children (#4006); v27: the demodulator's timing loop reads one rail (#3132), so an older loop's state is refused here, before any child; v26: the demodulator's timing loop is DTTL, its detector packed as a reject key; v25: the code-only reference's window, ring, phase and polarity (configure_reference); v24: the held symbols' store (#2469); v23: the fine hand-over's buffer and count (ho_src 3); v22: the pre-despread carrier loop is carrier_nda ('CNDA' children for car and car_held); v21: the squared-stream refine estimator reverted, its fields gone (79fa50cfe); v20: no threads, the search's own blob carries set_threads()'s request (#3055); v19: the squared-stream refine estimator (§4.7); v18: the exclusions' and picks' samples; v17: the refine hand-over's ring (#2974); v16: the search child is the correlator's search flavor ('CORL', #2752 3.4b); v15: pooled, search-only picks; v14: the search resampler and its origin; v13: rank, exclusions; v12: samples_in, the dwell alignment, threads; v11: no cell mode; v10: the dll children grew (output level, #2495); v9: refine_min_blocks; v8: refused_hits; v7: no hand-off flavor; v6: the cell pull-in */

  /**
   * @brief Size in bytes of the blob dp_async_dsss_receiver_get_state()
   *        writes.
   *
   * Envelope + dp_async_dsss_receiver_extra_t + every child's blob + a fixed
   * tsamps-sample carry region + the hand-over ring (refine_hist_cap
   * samples); fixed for a given configuration.
   *
   * @param state  Must be non-NULL.
   * @return Blob size, bytes.
   */
  size_t dp_async_dsss_receiver_state_bytes (
      const dp_async_dsss_receiver_state_t *state);
  /**
   * @brief Serialize the receiver: its own fields, then each child, then
   *        the carrier carry (live samples, zero-padded to tsamps).
   *
   * Scratch buffers and the telemetry attachment are not carried.
   *
   * @param state  Must be non-NULL.
   * @param[out] blob  Caller-owned buffer of at least
   *                   dp_async_dsss_receiver_state_bytes() bytes.
   */
  void   dp_async_dsss_receiver_get_state (
      const dp_async_dsss_receiver_state_t *state, void *blob);
  /**
   * @brief Restore a blob written by dp_async_dsss_receiver_get_state().
   *
   * The envelope, the layout keys (segments, sps, n, refine_segments),
   * the state value, the seed, rank, exclusions, thread count and the
   * refine's clock (its dwell one a floor can give, its count the one the
   * samples fed make) and the code periods run (no more than the samples fed
   * while tracking hold) are all checked before any child is decoded; a
   * refusal there changes nothing.
   * The children are then restored in order, so a child that rejects its
   * sub-blob leaves the children before it already restored.  Restores
   * set_threads()'s value by calling dp_correlator_set_threads().
   *
   * @param state  Must be non-NULL; built with the same configuration.
   * @param blob   A blob produced by dp_async_dsss_receiver_get_state().
   * @return `DP_OK`, or `DP_ERR_INVALID` if the blob is refused.
   */
  int dp_async_dsss_receiver_set_state (dp_async_dsss_receiver_state_t *state,
                                     const void *blob);

#ifdef __cplusplus
}
#endif

#endif /* ASYNC_DSSS_RECEIVER_CORE_H */
