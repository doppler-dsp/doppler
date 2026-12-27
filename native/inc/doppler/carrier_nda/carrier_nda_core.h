/**
 * @file carrier_nda_core.h
 * @brief Non-data-aided (NDA) M-th-power carrier-tracking loop.
 *
 * A carrier-recovery loop that locks **without data and without symbol
 * timing** — the cold-start / acquisition counterpart to the decision-directed
 * @ref dp_carrier_mpsk_state_t loop. Per sample it de-rotates the input with the
 * integer-phase @ref dp_lo_state_t NCO (carrier wipe-off); it filters the
 * de-rotated samples through a free-running I/Q **boxcar moving average** of
 * `sps/n` samples (one output per input sample — no rate change), and on every
 * sample runs the
 * **M-th-power** phase discriminator, filters the error through an embedded
 * @ref dp_loop_filter_state_t, and steers the NCO frequency + phase.
 *
 * Raising the arm sample `z` to the Mth power strips the
 * M-PSK data modulation, leaving M times the carrier phase — so the
 * discriminator is
 * **independent of the data symbols and of symbol timing**. That is what lets
 * it acquire a bare/unmodulated carrier, or a modulated carrier before timing
 * lock. It is the M-fold-ambiguous acquisition aid; a decision-directed loop
 * gives the low-jitter steady state (resolve the M-fold ambiguity downstream).
 *
 * The M-th power is computed by **repeated complex squaring**
 * (`z²`→`z⁴`→`z⁸`) of the **unit-magnitude** sample `z/|z|`. Each level yields
 * a phase error and a lock signal:
 *   - `phase_error` = `Im((z/|z|)^M)` scaled by `1, ½, ¼` for M = 2, 4, 8 —
 * the scale normalizes the phase-detector gain so the S-curve slope at lock is
 * 2 for every M (one `bn` behaves identically across M).
 *   - `lock_signal`  = `Re((z/|z|)^M)` — the M-th power of a **limited**
 * sample, so it is bounded in ±1 and its H0 variance is 1/2 for **every** M.
 * ~1 when phase-locked, zero-mean with no carrier. That M-independence is what
 * makes one `lock_thresh` mean one Pfa at every order; the threshold chain is
 * derived above `DP_CARRIER_NDA_LOCK_ALPHA`. Its EMA (`lock`) is the carrier
 * lock metric. See `docs/design/mpsk.md` §4.2, "Limiting — what makes the
 * threshold a Pfa", for the derivation.
 *
 * The block API (dp_carrier_nda_steps) is the Python face and emits the
 * de-rotated sample stream; the JM_FORCEINLINE
 * dp_carrier_nda_wipeoff()/_arm_step()/_steer() are the same loop's three
 * steps as a C composition API, for a caller that runs the loop inside its own
 * sample loop.
 *
 * @note **The input SCALE does not matter, and there is no AGC here.** The
 * discriminator divides out its own amplitude law (`|z|^M`) exactly, so both
 * outputs — and with them the loop gain — are invariant to input scale over
 * the whole float range: measured identical to 6.5e-7 relative from an
 * amplitude of 1e-5 to 1e15, at every M -- a few float eps, which is the
 * rounding floor a float detector has and not a level dependence. The
 * measurement is test_carrier_nda_core.c section 9; this file carried a
 * tighter 5e-7 that the test itself had already corrected, so the number
 * here now comes from the thing that runs it. This loop used to embed a slow arm
 * AGC whose only job was to manufacture `|z| = 1` so a raw `Im(z^M)` would
 * behave; that condition no longer has to be manufactured, and the AGC is
 * gone. A receiver needs exactly one AGC, for its own signal path, and not
 * one per detector (`docs/design/mpsk.md` §3.2, "The NDA discriminator +
 * lock signal").
 *
 * **SCALE is not Es/N0, and only the first of them is invariant here.**
 * Section 9 scales a clean phasor, so it holds signal and noise in the same
 * ratio; that is homogeneity of degree zero, plus — the reason the test
 * earns its place — a float-RANGE gate, since forming `|z|^M` at the end
 * instead returns 0 below `|z| = 0.032` and NaN above 1e4 at M = 8. It says
 * nothing about level relative to NOISE, and it should not be read as
 * though it did: per-sample division by the instantaneous `|s+n|` is a hard
 * limiter, so the S-curve slope genuinely does depend on Es/N0. That
 * dependence is measured, as loop SNR against the un-normalised form across
 * 0–20 dB and every M, in `docs/design/mpsk.md` §3.2 — the penalty is real
 * at 0–3 dB, where the link cannot be closed anyway, and from ~6 dB up
 * normalising is equal or better. This distinction was read the other way
 * once (gh-795), which is why it is spelled out rather than implied.
 *
 * @par The acquisition contract — two bounds, and only one of them is loud
 * A caller must start the residual carrier inside a window, and there are two
 * separate limits on that window. Which one binds decides whether a violation
 * is obvious or silent, so both belong here rather than only in the design of
 * whatever composes this.
 *
 * **Loop capture, roughly `k * bn / M`.** Where pull-in is prompt and
 * predictable: `k` is 1/4 for settling within `2/bn` samples (the validation
 * report's §2.5 seeding rule), and a residual inside `bn/M` settles within
 * `5/bn`. This is the tighter bound at every shipped setting and it is
 * the one a caller normally meets. Violating it is LOUD: the tracked
 * frequency walks and `locked` never asserts, which is unmistakable in
 * telemetry.
 *
 * **The aliasing ceiling, `1/(2M)` cycles per sample.** The discriminator
 * runs once per input sample, so an M-th power folds when the residual
 * advances more than half a cycle per update -- i.e. at a residual of
 * `1/(2M)` cyc/sample, with stable false locks spaced `1/M` apart. The
 * M-fold ambiguity is therefore a FREQUENCY ambiguity as well as a phase
 * one. Violating this is SILENT and it is this object's worst failure mode:
 * the loop sits still at the wrong frequency and reports a healthy lock
 * statistic -- measured on QPSK at a residual of one quarter the update
 * rate, tracked frequency 2e-6 against a true 0.03125 and a lock statistic
 * of +0.83 against the ~1.0 a real lock reads. Nothing self-referenced
 * detects it: the constellation is stationary, so EVM and blind M2M4 both
 * look clean. It takes an external frequency reference, a sync word, or a
 * coarse estimate seeded through `init_norm_freq`.
 *
 * **Both scale as `1/M`,** so an 8PSK caller needs four times tighter tuning
 * than BPSK at the same bandwidth. See `docs/design/mpsk.md` §3.4 and §3.5.
 *
 * @par Update rate is the lever, and a composer owns it
 * The ceiling is linear in the rate the discriminator updates at, and nothing
 * else in the loop depends on that rate -- so it is free margin for whoever
 * picks it. Stepping this object per input sample, which is what
 * dp_carrier_nda_steps does, is the widest setting available and puts the
 * ceiling tens of times beyond loop capture. A composer that instead taps a
 * DECIMATED stream inherits a proportionally tighter ceiling: at two samples
 * per symbol it falls to one symbol rate over M, which is the regime the QPSK
 * false lock above was measured in. The rule for a composition is to choose
 * the tap so the ceiling stays clear of loop capture at every M it supports,
 * which makes the silent failure structurally unreachable and leaves only the
 * loud one.
 *
 * @par What `bn` means
 * `bn` (with `zeta`) is the closed loop's: the discriminator's slope at lock,
 * 2 at every M, is divided out before the loop filter
 * (dp_carrier_nda_loop_error(), #3224), so `bn` is the loop's noise bandwidth
 * and `zeta` its damping whenever the discriminator's gain is its high-SNR
 * value. Measured, test_carrier_nda_core.c section 18: 1.00 to 1.04 of `bn`
 * at every M and denominator. At finite SNR the gain falls by what each
 * denominator gives, and the loop's bandwidth and damping with it:
 *   - the limiter (the default): its gain falls with the SNR at the
 *     discriminator (0.62 at 3.8 dB a look); there `bn` is the design value
 *     of a loop that runs narrower;
 *   - the averaged form: `gamma/(gamma + 1)` at update SNR gamma;
 *   - the unit form: 1, while the caller's noise power holds.
 * Until #3224 the slope went undivided and the loop ran about 1.67 times
 * wider than `bn` said, at a damping near 1.0.
 *
 * @par Options for a composer that updates once a block
 * A composer that runs the loop on its own integrate-and-dump (a despreader's
 * window sum once a code period, say) drives it through the composition API,
 * dp_carrier_nda_wipeoff() once a sample and dp_carrier_nda_update() once a
 * sum, and sets up to three options, each off by default, so
 * dp_carrier_nda_steps() and every existing caller are unchanged:
 *   - **the update period**, dp_carrier_nda_set_update_period(): `bn` becomes
 *     per update and the loop's command is spread over the samples of an
 *     update, as `Costas` does;
 *   - **the denominator**, dp_carrier_nda_set_denominator(): the phase error
 *     over an average of `|z|^2` (the averaged form, gain `gamma/(gamma+1)`),
 *     or over that average less the caller's noise power, clamped (the unit
 *     form, gain 1), in place of the per-update limiter;
 *   - **a block lock**, dp_carrier_nda_set_block_lock(): the ratio of sums
 *     `R = sum(I^2 - Q^2) / sum(I^2 + Q^2)` over a block, against the exact
 *     Beta threshold at a Pfa, in place of the per-sample EMA.
 * The two M-th-power options are derived at M = 2 only and refused at 4 and
 * 8, whose laws are not derived. The derivation and the numbers at the
 * 415.1-B-1 point are docs/design/async-dsss-receiver.md, "The
 * pre-despread carrier loop" (in §4.10, the tracking stage).
 *
 * @par The third order
 * dp_carrier_nda_set_order() puts a @ref dp_state_filter_state_t behind the
 * discriminator in place of the second-order filter, which is the default. The
 * loop then follows a frequency ramp with no steady error and carries it
 * through a dropout. Its owner makes exactly one dp_carrier_nda_update() or
 * dp_carrier_nda_hold() every update period: those are its clock. It has a
 * lower gain edge, which the second order has not, so a detector gain far
 * under 1 makes it unstable. docs/design/carrier-nda.md has the design.
 *
 * @par What `n` costs
 * `n` sets the arm window to `sps / n` samples, and the window is not free:
 * the arm averages across data transitions, so its coherent gain after the
 * M-th power falls as the window widens. For the half-symbol arm (`n = 2`)
 * the gain is `1/2 + 1/(M+1)` -- 5/6 at BPSK, 7/10 at QPSK, 11/18 at 8PSK --
 * against unity for a constant-modulus input. A caller choosing `n` is
 * choosing a sensitivity loss, and the validation report is the evidence for
 * what each choice costs.
 *
 * @code
 * // QPSK NDA carrier loop, 8 samples/symbol, 2-sample moving-average arm
 * dp_carrier_nda_state_t *c = dp_carrier_nda_create(0.01, 0.707, 0.0, 8, 4, 4);
 * float _Complex derot[1024];
 * size_t k = dp_carrier_nda_steps(c, rx, rx_len, derot, 1024);
 * double f = dp_carrier_nda_get_norm_freq(c); // tracked carrier (cyc/sample)
 * dp_carrier_nda_destroy(c);
 * @endcode
 */
#ifndef DP_CARRIER_NDA_CORE_H
#define DP_CARRIER_NDA_CORE_H

#include "doppler/boxcar/boxcar_core.h"
#include "doppler/clib_common.h"
#include "doppler/dp_state.h"
#include "doppler/jm_perf.h"
#include "doppler/lo/lo_core.h"
#include "doppler/lockdet/lockdet_core.h"
#include "doppler/loop_filter/loop_filter_core.h"
#include "doppler/state_filter/state_filter_core.h"
#include "doppler/dp_tlm/dp_tlm_core.h"
#include <math.h>
#include "doppler/telemetry/telemetry_core.h"
#include "doppler/detection/detection_core.h"
#ifdef __cplusplus
extern "C"
{
#endif

/** @brief Numerical guard on the arm sample's power |z|^2: at or below it
 *  (or NaN) the discriminator outputs 0 for both phase error and lock
 *  signal (not tunable). */
#define DP_CARRIER_NDA_EPS 1e-12
/** @brief 1/(2*pi): rad -> cycles scale folded into the loop gains so the
 *  loop filter outputs the NCO control in cycles/sample. */
#define DP_CARRIER_NDA_INV_2PI 0.15915494309189535 /* 1 / (2*pi) */
/* ── The lock statistic, and where its threshold comes from ──────────────
 *
 * `lock_signal = Re((z/|z|)^M)` -- the M-th power of a LIMITED sample. Both
 * outputs are limited now (the phase error kept the raw |z|^M weighting until
 * the detector was made to normalise by its own amplitude law), but the two
 * paths wanted it for different reasons: the phase error to keep the loop
 * gain out of the input's hands, the lock signal to be a detector you can put
 * a number on:
 *
 *   - **Bounded.** Each look is Re(e^{j M theta}) in [-1, 1], so the EMA is too.
 *     The raw form is unbounded and, at M = 8, |z|^8 on Gaussian noise gives it
 *     an sd of 137 per look against a value of 1.0 at lock.
 *   - **M-independent.** Under H0 (no carrier) theta is uniform, so
 *     Var[Re(e^{j M theta})] = 1/2 for EVERY M. One threshold is one Pfa at
 *     every constellation order -- which is the property that makes a single
 *     `lock_thresh` mean one thing, and which the unlimited statistic does not
 *     have at any scaling.
 *   - **Detectable.** Measured d' = (mu_H1 - mu_H0)/sd_H0 post-EMA, raw vs
 *     limited, at Es/N0 = 10 / 20 dB: BPSK 5.70/6.21 -> 7.95/8.75,
 *     QPSK 1.50/1.78 -> 5.81/8.47, 8PSK 0.02/0.04 -> 1.76/7.52. The limiter
 *     costs H1 (it discards the |z|^M boost at low SNR) and wins anyway,
 *     everywhere, because it cuts H0's variance by far more than it cuts H1.
 *     With the raw form only BPSK ever clears a 1e-3 Pfa, so no Pfa-derived
 *     threshold existed for M >= 4 at all.
 *
 * The chain, all three numbers derived rather than picked:
 *
 *   alpha  = det_ema_alpha(0.0, 15.9 dB) = 0.05  -> N_eff = (2-a)/a = 39 looks
 *   sd_H0  = sqrt(1/2 * alpha/(2-alpha))  = 0.1132   (analytic; measured 0.1132)
 *   thresh = eta * sd_H0, eta from the Pfa budget
 *
 * The shipped up-threshold of 0.5 is eta = 4.416, i.e. a per-look Pfa of
 * 5e-6 -- so the long-standing default turns out to BE the Pfa-derived value
 * once the statistic is M-independent. It was only ever meaningful at BPSK
 * before: the same 0.5 was eta = 0.9 at QPSK and eta = 0.02 at 8PSK. That
 * threshold lives in carrier_nda_core.c as CARRIER_NDA_LOCK_DEFAULT_UP and is
 * not visible from here, so read it back off a constructed instance rather
 * than assuming this paragraph -- which is what test_carrier_nda_core.c
 * section 15 does when it pins the chain.
 *
 * ── The verify count is NOT sized by that Pfa, and must not be ───────────
 *
 * Everything above sizes a PER-LOOK threshold, and compounding it over n_up
 * consecutive looks assumes those looks are independent. They are not. The
 * EMA above has N_eff = 39, so its output stays correlated for roughly that
 * many samples, and this detector steps once per sample -- a verify count
 * shorter than N_eff is counting one look several times. Measured directly
 * against a noise-only input: n_up = 8, the value the composing receiver uses
 * on this same statistic, false-locked 4 trials in 30; n_up = 64 was the
 * smallest count clean over 300. The shipped default is 64, and 64 > N_eff is
 * the reason it holds rather than a coincidence -- carrier_nda_core.c carries
 * the full trial table. Anyone retuning DP_CARRIER_NDA_LOCK_ALPHA moves N_eff
 * and therefore the floor under n_up. See `docs/design/lock-detect.md` section
 * 3, which owns this failure mode across every detector in the tree.
 */
/** @brief EMA smoothing (per sample) for the lock metric: alpha =
 * det_ema_alpha(0.0, 15.9), giving
 * N_eff = (2-alpha)/alpha = 39 effective looks (>= the 30-look floor). */
#define DP_CARRIER_NDA_LOCK_ALPHA 0.05
/** @brief Analytic H0 sd of the limited lock statistic AFTER the EMA above:
 * sqrt(Var_look * alpha/(2-alpha)) with Var_look = 1/2 exactly, for every M.
 * A threshold of `eta * this` has per-look Pfa = Q(eta). */
#define DP_CARRIER_NDA_LOCK_NORM_SD 0.11322770341445956

/** @brief The discriminator's slope at lock, error per radian of carrier
 *  phase, at every M: `sin 2 theta` at M = 2 and the {1, 1/2, 1/4} scale
 *  that makes it 2 at 4 and 8 too. **What has slope 2** is the raw
 *  discriminator output: dp_carrier_nda_disc(), `last_error`, the `.e` probe
 *  and dp_carrier_nda_get_last_error(). **What the filter is handed** has
 *  slope 1: a loop filter's gains assume the rest of its loop has unit
 *  gain (dp_loop_filter_init()), so the error reaches the filter divided by
 *  this, through dp_carrier_nda_loop_error(), and `bn` and `zeta` are then the
 *  closed loop's (#3224). */
#define DP_CARRIER_NDA_DISC_SLOPE 2.0

/** @brief The discriminator's error as a unit-slope loop takes it: divided
 *  by DP_CARRIER_NDA_DISC_SLOPE. The one place every loop on this
 *  discriminator scales it -- dp_carrier_nda_steer() and MpskReceiver's
 *  dp_mpsk_rx_steer() -- so `bn` means the closed loop's noise bandwidth at
 *  high SNR for every M (#3224). Dividing by 2 is exact.
 *  @param pe  The discriminator's output.
 *  @return The error in radians of carrier phase, slope 1 at lock. */
JM_FORCEINLINE double
dp_carrier_nda_loop_error (double pe)
{
  return pe / DP_CARRIER_NDA_DISC_SLOPE;
}

/** @brief The denominator in force (the state's `den`, which
 *  dp_carrier_nda_set_denominator() derives from its arguments): the
 *  update's own `|z|^2`, a per-update limiter (the default, and the one
 *  dp_carrier_nda_disc() computes). Gain `E[1/(1 + n/A)]`, falling with SNR.
 *  */
#define DP_CARRIER_NDA_DEN_LIMITER 0
/** @brief An average of `|z|^2` (an EMA, booted as a cumulative mean). Its
 *  mean is signal plus noise, so the gain is `gamma/(gamma + 1)` at update
 *  SNR gamma. M = 2 only. */
#define DP_CARRIER_NDA_DEN_AVERAGED 1
/** @brief That average less the caller's noise power, clamped between
 *  avg * gamma_d/(gamma_d + 1) and avg, with gamma_d the design update SNR:
 *  gain 1 where the estimate holds, never above the design point's, never
 *  the averaged form's sign. M = 2 only. */
#define DP_CARRIER_NDA_DEN_UNIT 2
/** @brief The averaged and unit denominators' floor, as a fraction of the
 *  update's own `|z|^2`: the denominator is never under `|z|^2 / this`, so
 *  the error 2IQ over it, at most `|z|^2` over it, is never past this in
 *  magnitude. Derived from a chosen rate, 1e-6: on noise alone `|z|^2` over
 *  its mean is exponential, `P(|z|^2 > x mean) = e^-x`, so x = -ln(1e-6)
 *  engages the floor on one update in 10^6. With a signal the unit form
 *  compares `|z|^2` with the signal's power `A^2` (its denominator's
 *  value), the noncentral chi-square tail `Q_1(sqrt(2 gamma),
 *  sqrt(2 x gamma))` at update SNR gamma: at the 415.1-B-1 floor's window
 *  sums, 2.6e-9 at gamma 2.397 (2.2 GHz) and 1.3e-7 at 1.884 (2.8 GHz),
 *  under the noise-only rate; the averaged form, against `A^2 + N`, 7e-14
 *  and 3e-12. Printed by test_carrier_nda_core.c's 17c through
 *  dp_marcum_q(). Otherwise it engages only on a level step the running
 *  average has not yet followed (a burst, a gain step upstream), which the
 *  quotient would hand the loop unbounded. */
#define DP_CARRIER_NDA_DEN_STEP 13.815510557964274
/** @brief How long a third-order loop that comes back from a coast holds its
 *  rate when lock does not come, in units of `1/bn` updates: the loop's normal
 *  pull-in time ("The acquisition contract" above). Held longer, a rate far
 *  off keeps the loop from ever pulling in; not held at all, the pull-in
 *  itself spoils the rate (native/validation/carrier_nda_fade.c). */
#define DP_CARRIER_NDA_BACK_BN 5.0
/** @brief The largest block a block lock takes, updates. Its threshold is
 *  dp_det_threshold_f()'s F(len, len) quantile, a bisection on a continued
 *  fraction capped at 300 terms. Against scipy's `f.isf`, the threshold r it
 *  gives holds to 1e-9 relative at 1e7 and fails outright between 2e8 and
 *  5e8 (r even turns negative at 2^31). A block of 1e7 code periods is
 *  about 50 minutes at the 415.1-B-1 point. */
#define DP_CARRIER_NDA_BLOCK_MAX_LEN 10000000u

  /**
   * @brief Telemetry attachment: a borrowed context + this object's probe
   *        ids.  NULL ctx (the default) means detached — the probe site is
   *        then a single predicted-not-taken branch per block loop.  Zeroed
   *        in state blobs and preserved across set_state
   *        (DP_DEFINE_POD_STATE_TLM).
   */
  typedef struct
  {
    dp_tlm_t *ctx;       /**< NULL = detached                          */
    int32_t   id_lock;   /**< "<prefix>.lock" — lock-signal EMA        */
    int32_t   id_e;      /**< "<prefix>.e"    — M-th-power phase error */
    int32_t   id_freq;   /**< "<prefix>.freq" — tracked carrier freq   */
    int32_t   id_locked; /**< "<prefix>.locked" — lockdet flag 0/1     */
    int32_t   id_nco;    /**< "<prefix>.nco" — the full NCO command    */
    int32_t   id_rate;   /**< "<prefix>.freq_rate" — the rate in use   */
    int32_t   id_rate_held; /**< "<prefix>.freq_rate_held" — a coast's */
    dp_tlm_event_t update; /**< The loop updated: the probes' enable.  */
  } dp_carrier_nda_tlm_t;

  /**
   * @brief NDA M-th-power carrier loop state.
   *
   * Allocate with dp_carrier_nda_create(), or embed by value and
   * dp_carrier_nda_init(). The carrier NCO (`nco`) and PI loop (`lf`) are public
   * sub-components so a composing receiver can drive the same NCO; treat the
   * arm accumulator and the diagnostics as internal.
   */
  typedef struct
  {
    dp_lo_state_t          nco; /**< integer carrier NCO (uint32 phase).      */
    dp_loop_filter_state_t lf;  /**< 2nd-order carrier PI loop.               */
    size_t              sps; /**< samples per symbol.                      */
    int                 m;   /**< constellation order M (2, 4, 8).         */
    int                 n;   /**< sets the MA window (= a 1/n-symbol box).  */
    size_t arm_len;          /**< moving-average window length (= sps / n). */
    double seed_norm_freq;   /**< create-time carrier freq, for reset.     */
    double bn;               /**< PLL loop noise bandwidth (retained).     */
    double zeta;             /**< damping factor (retained).               */
    dp_boxcar_state_t arm;      /**< I/Q boxcar moving-average arm (sps/n).    */
    double         lock;     /**< EMA of the lock signal (1 = locked).     */
    double         last_error; /**< last phase discriminator (loop stress).  */
    double          ctl_cyc; /**< NCO control (cyc/sample) for next wipeoff.*/
    dp_lockdet_state_t lockdet; /**< decision rule: thresholds + verify
                                  counters stepped on `lock` each sample
                                  (mirrors MpskReceiver's own pre-existing
                                  handover step on this same statistic).   */
    /* The composer's options (all off by default; see "Options for a
       composer" at the top). */
    double t_upd;     /**< samples a loop update (1 = every sample).      */
    double den_alpha; /**< the averaged power's EMA weight a update.      */
    double den_gamma; /**< the unit form's design update SNR, linear.     */
    double pow_avg;   /**< running average of |z|^2 (averaged, unit).     */
    double pow_n;     /**< updates averaged so far: the boot's mean.      */
    int32_t  den;     /**< DP_CARRIER_NDA_DEN_*: what divides the error.     */
    uint32_t blk_len; /**< block lock: updates a block (0 = the EMA).     */
    uint32_t blk_n;   /**< updates in the current block.                  */
    uint32_t held_blk_n; /**< the hold point: blk_n.                      */
    uint32_t held;    /**< 1 once dp_carrier_nda_hold_here() marked one, 2
                           for a third-order coast's own, else 0.        */
    uint32_t coast;   /**< 1 while the loop is held. (Six 32-bit fields
                           fill three words, so a whole-struct blob has no
                           padding between them.)                       */
    double   blk_thr; /**< its threshold on R (exact Beta, at blk_pfa).   */
    double   blk_pfa; /**< the false-alarm rate the threshold is for.    */
    double   blk_num; /**< sum of I^2 - Q^2 in the current block.        */
    double   blk_den; /**< sum of I^2 + Q^2 in the current block.         */
    /* The hold point: what an update writes, as dp_carrier_nda_hold_here()
       found it. Zero until then. */
    double held_integ;   /**< lf.integ, cycles an update.                 */
    double held_pow_avg; /**< pow_avg.                                    */
    double held_pow_n;   /**< pow_n.                                      */
    double held_blk_num; /**< blk_num.                                    */
    double held_blk_den; /**< blk_den.                                    */
    double held_lock;    /**< lock.                                       */
    double held_error;   /**< last_error.                                 */
    dp_carrier_nda_tlm_t
        tlm; /**< live telemetry attachment; zeroed in blobs */
    /* The third order, at the end so that the second-order loop's layout does
       not move. */
    dp_state_filter_state_t sf; /**< the third-order filter, in cycles an
                                     update; all zero at order 2.          */
    int32_t  order;  /**< the filter in use: 2 (`lf`) or 3 (`sf`).         */
    uint32_t back_n; /**< coming back from a coast with the rate held: 1 + the
                          updates made so; 0 when the rate is not held.    */
  } dp_carrier_nda_state_t;


  /**
   * @brief One look of the block lock: the ratio of sums over disjoint
   * blocks, `R = sum(I^2 - Q^2) / sum(I^2 + Q^2)`, M = 2.
   *
   * On noise `(R + 1) / 2` is Beta(len / 2, len / 2), so the threshold is
   * exact (dp_det_ratio_threshold()). This loop's block lock and
   * MpskReceiver's are both this.
   *
   * @param z     The sample, any scale.
   * @param len   Looks a block, >= 1.
   * @param n     Looks in the block so far; back to 0 when it ends.
   * @param num   Its numerator so far, the same.
   * @param den   Its denominator so far, the same.
   * @param ratio Written when a block ends: its R, 0 for a block of zeros.
   * @return 1 when this look ends a block, else 0.
   */
#ifndef __cplusplus
  JM_FORCEINLINE int
  dp_carrier_nda_block_step (float _Complex z, uint32_t len, uint32_t *n,
                          double *num, double *den, double *ratio)
  {
    const double i = (double)crealf (z), q = (double)cimagf (z);
    *num += i * i - q * q;
    *den += i * i + q * q;
    if (++*n < len)
      return 0;
    *ratio = *den > 0.0 ? *num / *den : 0.0;
    *n     = 0;
    *num = *den = 0.0;
    return 1;
  }
#endif /* !__cplusplus */

  /**
   * @brief The M-th-power discriminator on an arm sample, normalized by its
   * own amplitude law.
   *
   * Runs the repeated-squaring recursion `z²`→`z⁴`→`z⁸` on the **unit-
   * magnitude** sample `z/|z|` and writes the phase error (= scaled
   * `Im((z/|z|)^M)`) and the lock signal (`Re((z/|z|)^M)`). Both outputs are
   * therefore invariant to the input's scale, which is what lets this loop
   * run with no AGC in front of it — see the amplitude note at the top of
   * this file, and docs/design/mpsk.md §3.2, "The NDA discriminator + lock
   * signal", for the squaring-loss measurement that says normalizing is
   * equal or better from ~6 dB Es/N0 up: loop SNR against the raw form,
   * 4e5 samples per point, tabulated over 0–20 dB and M = 2/4/8.
   *
   * @param z      Arm moving-average sample (any scale; only its phase is
   *               used).
   * @param m      Constellation order (2, 4, 8).
   * @param pe     Receives the phase error.
   * @param lock   Receives the lock signal.
   */
#ifndef __cplusplus
  /* C only: the body uses the C99 complex library, which C++ does not have
     (dp_complex.h, "From C++"). A C++ caller uses dp_carrier_nda_steps(). */
  JM_FORCEINLINE void
  dp_carrier_nda_disc (float _Complex z, int m, double *pe, double *lock)
  {
    /* BOTH outputs normalise by the detector's OWN amplitude law, |z|^M.
     *
     * A discriminator's raw output is the phase error multiplied by things it
     * did not choose, and amplitude is the largest of them: Im(z^M) scales as
     * A^M, so a 2x level error is 4x loop gain at BPSK and 256x at 8PSK. Only
     * the detector can divide that out, and it can do it exactly -- |z|^M is a
     * power of p for every M supported here, so it costs one divide and no
     * sqrt. This is the same rule the timing detector follows (a TED
     * normalises by its own slope, dp_symsync_ted_slope()), applied to its
     * sibling.
     *
     * At |z| = 1 this is identical to the un-normalised form, so the S-curve
     * slope -- and with it the meaning of bn -- is unchanged from when an
     * upstream AGC was manufacturing that condition. What changes is that it
     * no longer HAS to be manufactured: an AGC ahead of this detector existed
     * only to make |z| = 1 true, and a receiver now needs exactly one AGC,
     * for its own signal path, not one per detector.
     *
     * DIVIDE ONCE, AT THE FIRST SQUARING -- not once per M at the end. The
     * pair (Re(z^2), Im(z^2))/p IS the unit vector (z/|z|)^2, and every later
     * squaring of a unit vector is a unit vector, so after that one divide
     * nothing in this function ever exceeds 1 in magnitude. Dividing at the
     * end instead means forming |z|^M explicitly, and BOTH ends of that
     * overflow the float range the AGC used to keep us away from: measured on
     * the |z|^8 form, M = 8 returned exactly 0 below |z| = 0.032 (the eps
     * guard, applied to |z|^8, trips at 1e-12^(1/8)) and NaN at |z| = 1e5
     * (|z|^8 = 1e40 > FLT_MAX, then inf/inf) -- and a NaN here poisons the
     * loop filter and the NCO permanently. With the divide hoisted, the guard
     * is on p alone and means the same thing at every M, and the outputs are
     * scale-invariant from 1e-5 to 1e15 (max 6.5e-7 relative, at M = 8 and
     * the top of that range). At |z| = 1 the
     * two forms agree to 1.8e-7 over a full phase sweep, so the S-curve slope
     * -- and with it the meaning of bn -- is unchanged either way.
     *
     * The cascade runs in float: the unit-magnitude intermediates are all
     * O(1) and float's ~1e-7 relative error is far below what the loop
     * tolerates. Keeping it in float avoids the float->double conversions on
     * this loop-carried critical path; only the two outputs (which feed the
     * double loop filter) promote. */
    float i = crealf (z);    /* raw I, any scale */
    float q = cimagf (z);    /* raw Q            */
    float p = i * i + q * q; /* |z|^2            */
    /* Written !(p > eps) so a NaN input yields zero rather than a NaN error
       fed to the loop filter. */
    if (!(p > DP_CARRIER_NDA_EPS))
      {
        *pe = *lock = 0.0;
        return;
      }
    float rp = 1.0f / p;
    float bl = (i * i - q * q) * rp; /* Re((z/|z|)^2) */
    float be = (2.0f * i * q) * rp;  /* Im((z/|z|)^2) */
    if (m == 2)
      {
        *pe   = be; /* Im((z/|z|)^2) */
        *lock = bl; /* Re((z/|z|)^2) */
        return;
      }
    float ql = bl * bl - be * be; /* Re((z/|z|)^4)     */
    float qe = be * bl;           /* Im((z/|z|)^4) / 2 */
    if (m == 4)
      {
        *pe   = qe;
        *lock = ql;
        return;
      }
    /* Im((z/|z|)^8) / 4. */
    float pe8 = qe * ql;
    /* Re(u^8) = Re(u^4)^2 - Im(u^4)^2, and `qe` is HALF of Im(u^4) -- that
     * half being the deliberate {1, 1/2, 1/4} phase-error scaling which
     * equalises the S-curve slope across M. So reconstructing Re(u^8) from it
     * needs the 2 squared back: ql*ql - (2*qe)^2. Without the 4 the statistic
     * is Re(u^4)^2 - Im(u^4)^2/4, which is NOT Re(u^8) and, unlike it, is not
     * zero-mean on noise -- E[Re(u^4)^2] = E[Im(u^4)^2] for circular noise, so
     * the shortfall leaves a positive residual of (3/4)E[Im(u^4)^2]. Measured
     * on unit-power complex Gaussian noise, 4e5 samples: mean +8.94 without
     * the 4, -0.11 with it (and bit-identical to Re(z^8) computed directly).
     * The value AT LOCK is +1.0000 either way, which is why this hid: it
     * corrupted only the noise-only tail, i.e. exactly the false-alarm
     * behaviour a lock detector is thresholded on. */
    *pe   = pe8;                      /* Im((z/|z|)^8) / 4 */
    *lock = ql * ql - 4.0f * qe * qe; /* Re((z/|z|)^8)     */
  }
#endif /* !__cplusplus */

  /**
   * @brief Initialise an NDA carrier loop in place (no allocation).
   *
   * @param s               State to initialise.  Must be non-NULL.
   * @param bn              Loop noise bandwidth, cycles/sample (per-sample
   * loop).
   * @param zeta            Damping factor (1.0 = critical; 0.707 usual).
   * @param init_norm_freq  Seed carrier frequency, cycles/sample.
   * @param sps             Samples per symbol.
   * @param n               MA window divisor: window = sps/n samples (sps % n
   * == 0, sps/n <= DP_BOXCAR_MAX_LEN).
   * @param m               Constellation order M (2, 4, 8).
   *
   * Unguarded, as the by-value path: the caller checks (bn, zeta) with
   * dp_loop_filter_params_ok() first. Outside it the loop filter is not
   * written at all -- config_loop refuses and changes nothing -- so an
   * in-place init leaves the gains and bn/zeta unset, since seed() zeroes
   * integ (doppler#2103).
   */
  void dp_carrier_nda_init (dp_carrier_nda_state_t *s, double bn, double zeta,
                         double init_norm_freq, size_t sps, int n, int m);

  /**
   * @brief Per-sample carrier wipe-off: de-rotate @p x by the NCO, advance it.
   * @param s  Carrier loop state.  Must be non-NULL.
   * @param x  One input sample.
   * @return The de-rotated sample to feed the moving-average arm.
   */
#ifndef __cplusplus
  /* C only: the body uses the C99 complex library, which C++ does not have
     (dp_complex.h, "From C++"). A C++ caller uses dp_carrier_nda_steps(). */
  JM_FORCEINLINE JM_HOT float _Complex
  dp_carrier_nda_wipeoff (dp_carrier_nda_state_t *s, float _Complex x)
  {
    /* De-rotate through the NCO's control port: the LO advances by its centre
     * frequency (phase_inc) plus the loop's last control (ctl_cyc, set by
     * dp_carrier_nda_steer). The LO owns the phase accumulation and scaling.
     * */
    return x * conjf (dp_lo_step_ctrl (&s->nco, s->ctl_cyc));
  }
#endif /* !__cplusplus */

  /**
   * @brief Slide the moving-average arm by one sample; discriminate the
   * output.
   *
   * The arm is a free-running boxcar **moving average** of the last `arm_len`
   * de-rotated samples — one output per input sample, **no rate change** (not
   * a decimating integrate-and-dump). It updates the running window sum in
   * O(1) (add @p d, subtract the sample leaving the window), runs the
   * M-th-power discriminator on the window average, writes @p pe and @p lock,
   * and returns 1 every call.
   *
   * @param s     Carrier loop state.  Must be non-NULL.
   * @param d     One de-rotated sample (from dp_carrier_nda_wipeoff).
   * @param pe    Receives the phase error.
   * @param lock  Receives the lock signal.
   * @return Always 1 (one discriminator output per input sample).
   */
#ifndef __cplusplus
  /* C only: the body uses the C99 complex library, which C++ does not have
     (dp_complex.h, "From C++"). A C++ caller uses dp_carrier_nda_steps(). */
  JM_FORCEINLINE JM_HOT int
  dp_carrier_nda_arm_step (dp_carrier_nda_state_t *s, float _Complex d, double *pe,
                        double *lock)
  {
    /* Slide the boxcar moving average by one sample (unit gain — pure I/Q
     * average) and discriminate it directly. There is no AGC on this path and
     * none is wanted: dp_carrier_nda_disc normalises by its own amplitude law,
     * so the loop gain is already amplitude-invariant and a second level loop
     * in series would only add its own transient to correct. */
    dp_carrier_nda_disc (dp_boxcar_step (&s->arm, d), s->m, pe, lock);
    return 1;
  }
#endif /* !__cplusplus */

  /* Documented at its own place below; dp_carrier_nda_update() calls it. */
  void dp_carrier_nda_hold (dp_carrier_nda_state_t *state);

  /**
   * @brief dp_carrier_nda_steer() with the loop's order given.
   *
   * For a loop over samples that reads the order once, outside: with a
   * constant 2 none of the third order's code is in it.
   *
   * @param s      Carrier loop state.  Must be non-NULL.
   * @param pe     Phase error from the NDA discriminator.
   * @param order  The loop's own order, dp_carrier_nda_get_order().
   */
  JM_FORCEINLINE JM_HOT void
  dp_carrier_nda_steer_at (dp_carrier_nda_state_t *s, double pe, int order)
  {
    s->last_error = pe;
    if (order == 3)
      {
        const double e
            = dp_carrier_nda_loop_error (pe) * DP_CARRIER_NDA_INV_2PI;
        if (s->back_n
            && (s->lockdet.locked
                || (double)(s->back_n - 1u) * s->bn >= DP_CARRIER_NDA_BACK_BN))
          s->back_n = 0u;
        if (s->back_n)
          {
            s->back_n++;
            s->ctl_cyc = dp_state_filter_step_held (&s->sf, e) / s->t_upd;
          }
        else
          s->ctl_cyc = dp_state_filter_step (&s->sf, e) / s->t_upd;
        return;
      }
    /* The PI loop filter output (integ + kp*pe) is the NCO frequency command.
     * config_loop folds the rad->cycle constant (1/2*pi) into kp/ki, so the
     * output is already in cycles/sample — store it directly as the control
     * the next wipeoff feeds to the LO's control port (no per-sample
     * conversion). The LO does the cycles->phase scaling and phase
     * accumulation, so the loop never touches the integer phase. The loop
     * filter is init'd with t = 1 (the MA arm updates every sample), so bn is
     * cycles/sample and n-invariant — n only sets the window length. lf.integ
     * is thus the carrier frequency correction in cycles/sample (read back by
     * dp_carrier_nda_get_norm_freq). */
    s->ctl_cyc = dp_loop_filter_step (&s->lf, dp_carrier_nda_loop_error (pe))
                 / s->t_upd;
  }

  /**
   * @brief Steer the NCO with a phase error through the loop filter.
   *
   * Filters @p pe and stores the PI filter's output (`integ + kp*pe`, in
   * cycles an update) spread over the update's `t_upd` samples, cycles a
   * sample, as the frequency control the next dp_carrier_nda_wipeoff() feeds
   * the LO. At the default `t_upd` of 1 the division is exact and the
   * control is the filter's output.
   *
   * At order 3 the state filter takes the error, in cycles, in place of the PI
   * filter. After a coast it does so with its rate held, until lock is
   * declared or for DP_CARRIER_NDA_BACK_BN `/ bn` updates.
   *
   * @param s   Carrier loop state.  Must be non-NULL.
   * @param pe  Phase error from the NDA discriminator
   *   (dp_carrier_nda_arm_step).
   */
  JM_FORCEINLINE JM_HOT void
  dp_carrier_nda_steer (dp_carrier_nda_state_t *s, double pe)
  {
    dp_carrier_nda_steer_at (s, pe, s->order);
  }

  /**
   * @brief dp_carrier_nda_update() with the loop's order given, as
   * dp_carrier_nda_steer_at().
   *
   * @param s         Carrier loop state.  Must be non-NULL.
   * @param z         The update's arm sample (any scale).
   * @param noise_pw  The noise power in @p z's own units.
   * @param order     The loop's own order, dp_carrier_nda_get_order().
   */
#ifndef __cplusplus
  JM_FORCEINLINE JM_HOT void
  dp_carrier_nda_update_at (dp_carrier_nda_state_t *s, float _Complex z,
                            double noise_pw, int order)
  {
    if (s->coast)
      {
        if (order == 3)
          dp_carrier_nda_hold (s);
        return;
      }
    double pe, lk;
    dp_carrier_nda_disc (z, s->m, &pe, &lk);
    if (s->den != DP_CARRIER_NDA_DEN_LIMITER)
      {
        /* M = 2 only (set_denominator refuses the rest): Im(z^2) = 2IQ over
           the average power, or over the average less the noise, clamped
           between the design point's signal share and the average itself.
           Formed in double: the products are of the caller's scale. */
        const double i = (double)crealf (z), q = (double)cimagf (z);
        const double p = i * i + q * q;
        s->pow_n += 1.0;
        const double w = 1.0 / s->pow_n > s->den_alpha ? 1.0 / s->pow_n
                                                       : s->den_alpha;
        s->pow_avg += w * (p - s->pow_avg);
        double a2 = s->pow_avg;
        if (s->den == DP_CARRIER_NDA_DEN_UNIT)
          {
            const double lo = s->pow_avg * s->den_gamma / (s->den_gamma + 1.0);
            a2              = s->pow_avg - noise_pw;
            a2              = a2 < lo ? lo : a2 > s->pow_avg ? s->pow_avg : a2;
          }
        /* Never under the update's own power over DP_CARRIER_NDA_DEN_STEP, so
           |pe| <= |z|^2 / a2 <= DP_CARRIER_NDA_DEN_STEP whatever the average
           lags. */
        if (a2 < p / DP_CARRIER_NDA_DEN_STEP)
          a2 = p / DP_CARRIER_NDA_DEN_STEP;
        pe = a2 > 0.0 ? 2.0 * i * q / a2 : 0.0;
      }
    if (s->blk_len)
      {
        if (dp_carrier_nda_block_step (z, s->blk_len, &s->blk_n, &s->blk_num,
                                    &s->blk_den, &s->lock))
          (void)dp_lockdet_step (&s->lockdet, s->lock);
      }
    else
      {
        s->lock += DP_CARRIER_NDA_LOCK_ALPHA * (lk - s->lock);
        (void)dp_lockdet_step (&s->lockdet, s->lock);
      }
    dp_carrier_nda_steer_at (s, pe, order);
  }
#endif /* !__cplusplus */

  /**
   * @brief One loop update on a caller's integrate-and-dump @p z: the
   * discriminator with the configured denominator, the configured lock
   * statistic, and the steer.
   *
   * The composition API's update, for a caller that forms its own arm (a
   * despread window sum, once a code period) and calls
   * dp_carrier_nda_wipeoff() once a sample in between. With every option at
   * its default it is exactly dp_carrier_nda_steps()'s per-sample update:
   * dp_carrier_nda_disc() on @p z, the lock EMA and its decision, the steer.
   *
   * A held loop (dp_carrier_nda_set_coast()) takes no update: the call does
   * nothing at order 2, and what dp_carrier_nda_hold() does at order 3.
   *
   * - **The error** is `Im(z^M)` over the configured denominator: `|z|^M`
   *   (the limiter, dp_carrier_nda_disc()), the running average of `|z|^2`
   *   (averaged, M = 2), or that average less @p noise_pw, clamped
   *   (unit, M = 2). The running average takes @p z before it divides, and
   *   boots as a cumulative mean: the weight is the larger of 1/n and
   *   `den_alpha`.
   * - **The lock** is the EMA of `Re((z/|z|)^M)` and its decision, or, with
   *   a block lock set, the ratio of sums over the block, decided once a
   *   block against its threshold.
   *
   * @param s         Carrier loop state.  Must be non-NULL.
   * @param z         The update's arm sample (any scale).
   * @param noise_pw  The noise power in @p z's own units (`E|n|^2` of one
   *                  update), read by the unit denominator only; pass 0
   *                  otherwise.
   */
#ifndef __cplusplus
  JM_FORCEINLINE JM_HOT void
  dp_carrier_nda_update (dp_carrier_nda_state_t *s, float _Complex z,
                      double noise_pw)
  {
    dp_carrier_nda_update_at (s, z, noise_pw, s->order);
  }
#endif /* !__cplusplus */

  /**
   * @brief Create an NDA carrier loop instance.
   *
   * @param bn              Loop noise bandwidth (default 0.01), of the
 *                        closed loop at high SNR; it falls with the SNR
 *                        per arm as the discriminator's gain does.
   * @param zeta            Damping factor (default 0.707).
   * @param init_norm_freq  Seed carrier frequency, cycles/sample (default
   * 0.0).
   * @param sps             Samples per symbol (default 8).
   * @param n               MA window divisor: window = sps/n (default 4;
   * sps%n==0).
   * @param m               Constellation order M, 2/4/8 (default 4 = QPSK).
   * @return Heap-allocated state, or NULL on invalid args / allocation
   * failure.
   * @note Caller must call dp_carrier_nda_destroy() when done.
   */
  dp_carrier_nda_state_t *dp_carrier_nda_create (double bn, double zeta,
                                           double init_norm_freq, size_t sps,
                                           int n, int m);

  /**
   * @brief Destroy an NDA carrier loop instance and release all memory.
   * @param state  May be NULL.
   */
  void dp_carrier_nda_destroy (dp_carrier_nda_state_t *state);

  /**
   * @brief Re-seed the loop to its create-time frequency/phase; keep config.
   *
   * Restores the object to its post-create state: the carrier NCO is reset to
   * the seed frequency it was constructed with (init_norm_freq) with zero
   * phase, the moving-average arm, the loop-filter integrator and the lock
   * EMA are cleared, and the lock detector is dropped. The configured (bn, zeta), the
   * arm geometry (sps, n) and the constellation order m are preserved, so the
   * same object can re-acquire a fresh capture.
   *
   * @param state  Must be non-NULL.
   * @code
   * >>> import numpy as np
   * >>> from doppler.track import CarrierNda
   * >>> c = CarrierNda(bn=0.01, zeta=0.707, init_norm_freq=0.0,
   * ...                sps=8, n=4, m=4)
   * >>> rng = np.random.default_rng(0)
   * >>> k = np.arange(40000)
   * >>> x = (np.exp(2j * np.pi * 0.001 * k) + 0.05 * (
   * ...      rng.standard_normal(k.size)
   * ...      + 1j * rng.standard_normal(k.size))).astype(np.complex64)
   * >>> _ = c.steps(x)
   * >>> round(c.norm_freq, 4), round(c.lock, 2)   # acquired the carrier
   * (0.001, 0.99)
   * >>> c.reset()
   * >>> round(c.norm_freq, 4), round(c.lock, 2)   # back to seed, unlocked
   * (0.0, 0.0)
   *
   * @endcode
   */
  void dp_carrier_nda_reset (dp_carrier_nda_state_t *state);

  /** Probes of the carrier loop: the columns of its row. */
#define DP_CARRIER_NDA_TLM_COLS 7

  /**
   * @brief The telemetry row of the update just made.
   *
   * What a kernel leaves of an update: the fields as the loop holds them, a
   * column for each probe in the order of dp_carrier_nda_tlm_cols(), which
   * names and converts them after the kernel. An object that runs this loop
   * inside its own puts them in its own row.
   *
   * @param s  Must be non-NULL.
   * @param v  Receives ::DP_CARRIER_NDA_TLM_COLS values.
   */
  JM_FORCEINLINE void
  dp_carrier_nda_tlm_row (const dp_carrier_nda_state_t *s, double *v)
  {
    v[0] = s->lock;
    v[1] = s->last_error;
    v[2] = s->order == 3 ? s->sf.integ : s->lf.integ;
    v[3] = s->lockdet.locked;
    v[4] = s->ctl_cyc;
    v[5] = s->sf.rate;
    v[6] = s->sf.rate_avg;
  }

  /**
   * @brief Name the columns dp_carrier_nda_tlm_row() left and convert them to
   *        the probes' units, in place.
   *
   * @param s       Must be non-NULL.
   * @param id      Receives the probe id of each column.
   * @param v       The first row's first column of this loop.
   * @param stride  Values from one row to the next.
   * @param n       Rows.
   */
  void dp_carrier_nda_tlm_cols (const dp_carrier_nda_state_t *s, int32_t *id,
                                double *v, size_t stride, size_t n);

  /**
   * @brief Report the update just made: a block of one event.
   *
   * For a caller that steps the loop itself. On an enable of its own the event
   * is on the first sample of the last dp_tlm_event_take(). Records
   * "<prefix>.lock" (the lock-signal EMA), "<prefix>.e" (the M-th-power
   * phase discriminator — the loop stress), "<prefix>.freq" (the tracked
   * carrier, NCO centre + integrated correction, cycles/sample) and
   * "<prefix>.locked" (the verify-counted lockdet decision, 0/1) and
   * "<prefix>.nco" (the full NCO command, centre plus `integ + kp*e` spread
   * over the update, cycles/sample: dp_carrier_nda_get_nco_freq()), and at
   * order 3 "<prefix>.freq_rate" and "<prefix>.freq_rate_held", 0 at order 2.
   * A composer that updates once a block calls this once an update; summed
   * over the update's samples, `.nco` is the phase the LO advanced by.
   *
   * @param s  Must be non-NULL; detached, this does nothing.
   */
  void dp_carrier_nda_tlm_flush (const dp_carrier_nda_state_t *s);

  /**
   * @brief Attach (or detach) a telemetry context and register the carrier
   * loop's probes on it.
   * Registers seven probes, a record of each at every update, which is every
   * input sample (use @p decim to thin the stream): "<prefix>.lock"
   * (the lock statistic: the EMA, ~1 when phase-locked, or the last block's
   * R), "<prefix>.e" (the M-th-power phase discriminator — the loop
   * stress), "<prefix>.freq" (the tracked carrier frequency,
   * cycles/sample), "<prefix>.locked" (the verify-counted lockdet decision,
   * 0/1), "<prefix>.nco" (the full NCO command, cycles/sample),
   * "<prefix>.freq_rate" (the rate in use, cycles/sample^2) and
   * "<prefix>.freq_rate_held" (the averaged one a mark would take, the same
   * unit); the last two are 0 at order 2.  Passing NULL detaches.
   * Setup path, never hot: call before the producer thread starts
   * stepping; the context is borrowed and must outlive the attachment
   * (SPSC rules in dp_tlm/dp_tlm_core.h).
   * @param state  Must be non-NULL.
   * @param tlm    Telemetry context to attach, or NULL to detach.
   * @param prefix Probe-name prefix, e.g. "car" or "rx.car".
   * @param decim  Emit every decim-th update; >= 1.
   * @return DP_OK, or DP_ERR_INVALID when the probe table cannot take all
   *         seven probes (the attach fails whole; everything stays
   *         detached).
   * @code
   * >>> import numpy as np
   * >>> from doppler.track import CarrierNda
   * >>> from doppler.telemetry import Telemetry
   * >>> tlm = Telemetry(1 << 14)
   * >>> c = CarrierNda(bn=0.01, sps=8, n=4, m=4)
   * >>> c.set_telemetry(tlm, "car", decim=8)
   * >>> sorted(tlm.probe_names)
   * ['car.e', 'car.freq', 'car.freq_rate', 'car.freq_rate_held', 'car.lock', 'car.locked', 'car.nco']
   * >>> x = np.exp(2j * np.pi * 0.005 * np.arange(4096)).astype(
   * ...     np.complex64)
   * >>> _ = c.steps(x)
   * >>> recs = tlm.read()
   * >>> len(recs[recs["probe"] == tlm.probe_id("car.e")]) == 4096 // 8
   * True
   *
   * @endcode
   */
  int dp_carrier_nda_set_telemetry (dp_carrier_nda_state_t *state, dp_tlm_t *tlm,
                                 const char *prefix, uint32_t decim);

  /**
   * @brief dp_carrier_nda_set_telemetry() for a CarrierNda inside another
   *        object: its probes go on an enable that object registered.
   *
   * See dp_dll_set_telemetry_on(), which it is the same as; a composer that
   * updates the loop itself (dp_carrier_nda_update()) fills
   * dp_carrier_nda_tlm_row() into its own rows.
   *
   * @param state  Must be non-NULL.
   * @param tlm    Telemetry context to attach, or NULL to detach.
   * @param prefix Probe-name prefix, as there.
   * @param decim  Emit every decim-th update; >= 1.
   * @param enable The composer's enable, 0 for the block's, or DP_TLM_OWN for
   *               what dp_carrier_nda_set_telemetry() does.
   * @return As dp_carrier_nda_set_telemetry(); also DP_ERR_INVALID on an
   *         enable the context never issued.
   */
  int dp_carrier_nda_set_telemetry_on (dp_carrier_nda_state_t *state,
                                       dp_tlm_t *tlm, const char *prefix,
                                       uint32_t decim, int enable);

  /**
   * @brief Re-tune the carrier lock detector's geometry directly.
   *
   * Full lockdet control, mirroring dp_costas_configure_lock(): a split
   * declare/drop threshold pair on the lock-signal EMA (level hysteresis)
   * and both verify counts (time hysteresis). Defaults (0.5/0.4, 64 up /
   * 32 down) start from MpskReceiver's own carrier lock-indicator
   * thresholds, but size n_up independently: `lock` is
   * a fast per-sample EMA, so consecutive looks are highly autocorrelated
   * and MpskReceiver's own n_up=8 does not compound the false-declare
   * rate the way it would for independent looks (direct Monte Carlo
   * against a noise-only, no-carrier input found real false locks at
   * n_up=8; n_up=64 was the smallest verify count that reliably
   * eliminated them -- see carrier_nda_core.c's CARRIER_NDA_LOCK_DEFAULT_*
   * comment for the exact trial data). A live lock survives the re-tune;
   * the in-flight verify run restarts. It re-tunes the EMA's rule: with a
   * block lock set (dp_carrier_nda_set_block_lock()), it returns to the EMA
   * first, so block_thresh and the rule in force never disagree.
   *
   * @param state        Must be non-NULL.
   * @param up_thresh    Declare threshold on the lock-signal EMA.
   * @param down_thresh  Drop threshold; choose <= up_thresh for level
   *                     hysteresis.
   * @param n_up         Consecutive above-threshold samples to declare;
   *                     clamped >= 1.
   * @param n_down       Consecutive below-threshold samples to drop;
   *                     clamped >= 1.
   * @code
   * >>> from doppler.track import CarrierNda
   * >>> c = CarrierNda(bn=0.01, sps=8, n=4, m=4)
   * >>> c.locked
   * False
   * >>> c.configure_lock(0.6, 0.5, 16, 64)   # tighter declare, slower drop
   *
   * @endcode
   */
  void dp_carrier_nda_configure_lock (dp_carrier_nda_state_t *state,
                                   double up_thresh, double down_thresh,
                                   uint32_t n_up, uint32_t n_down);

  /** @brief Current lock decision (1 = locked, 0 = not), with the
   *         configured verify-count / hysteresis rule applied (see
   *         dp_carrier_nda_configure_lock).
   *  @param state  Must be non-NULL.
   *  @return 1 when locked, 0 otherwise (0 after create/reset). */
  int dp_carrier_nda_get_locked (const dp_carrier_nda_state_t *state);

  /**
   * @brief Set the loop's update period: @p t_upd samples a loop update.
   *
   * For a composer that updates the loop once a block (dp_carrier_nda_update()
   * once a sum, dp_carrier_nda_wipeoff() once a sample). The loop is designed
   * per update: `bn` becomes the noise bandwidth times the update period
   * (`B_L * t_upd / fs`), and the filter's output, a frequency in cycles an
   * update, is spread over the update's samples (dp_carrier_nda_steer()). The
   * frequency readouts follow. The configured `bn` and `zeta` are kept. On a
   * running loop the integrator, which holds cycles an update, is rescaled by
   * the new period over the old, so the tracked frequency (cycles a sample)
   * and the command held for the next sample are unchanged by the call; the
   * NCO and the lock are not touched.
   *
   * dp_carrier_nda_steps() runs the loop once a sample, so it is defined at
   * the default 1 only: at any other period it writes nothing and returns 0.
   *
   * @param state  Must be non-NULL.
   * @param t_upd  Samples an update, finite and >= 1 (it may be fractional:
   *               a code period of 2,750.4 samples).
   * @return DP_OK, or DP_ERR_INVALID (nothing changes) for a period that is
   *         not finite or under 1, and at order 3: set the period first, then
   *         the order.
   * @code
   * >>> import numpy as np
   * >>> from doppler.track import CarrierNda
   * >>> c = CarrierNda(bn=0.012, sps=8, n=1, m=2)
   * >>> c.set_update_period(3500.0)   # once a code period of 3,500 samples
   * >>> len(c.steps(np.ones(8, dtype=np.complex64)))   # steps() is per sample
   * 0
   *
   * @endcode
   */
  int dp_carrier_nda_set_update_period (dp_carrier_nda_state_t *state,
                                        double                  t_upd);

  /**
   * @brief Choose what divides the phase error: the update's power averaged
   * with weight @p alpha, less the caller's noise power when @p gamma_d is
   * set.
   *
   * One parametrization covers the three forms:
   *   - `alpha = 1, gamma_d = 0`: one update's own `|z|^2`, the limiter (the
   *     default; dp_carrier_nda_disc()'s arithmetic, exactly);
   *   - `alpha < 1, gamma_d = 0`: the average, the averaged form;
   *   - `gamma_d > 0`: the average less the noise, clamped between the
   *     design point's signal share, `avg * gamma_d/(gamma_d + 1)`, and the
   *     average itself, the unit form.
   * At update SNR `gamma` the limiter's gain falls with the SNR, the averaged
   * form's is `gamma/(gamma + 1)`, and the unit form's is 1 while the
   * caller's noise power holds (dp_carrier_nda_update()). The clamp keeps the
   * unit form's gain at most the design point's 1, and its sign the
   * average's, at boot or when the noise estimate is off.
   *
   * Every form but the limiter is derived at M = 2 only and refused at M = 4
   * and 8. Setting a form clears the running average; the loop's other state
   * is untouched.
   *
   * @param state    Must be non-NULL.
   * @param alpha    The average's EMA weight an update, in (0, 1]: 1/256 at
   *                 the 415.1-B-1 point, 1 for the limiter.
   * @param gamma_d  The design update SNR, linear: > 0 for the unit form,
   *                 0 otherwise.
   * @return DP_OK, or DP_ERR_INVALID (nothing changes) for an @p alpha
   *         outside (0, 1], a @p gamma_d negative or not finite, or a form
   *         other than the limiter at an M other than 2.
   * @code
   * >>> from doppler.track import CarrierNda
   * >>> c = CarrierNda(bn=0.01, sps=8, n=1, m=2)
   * >>> c.set_denominator(1.0 / 256.0, 2.4)   # the unit form, gamma_d 3.8 dB
   * >>> c.set_denominator(1.0, 0.0)           # back to the limiter
   *
   * @endcode
   */
  int dp_carrier_nda_set_denominator (dp_carrier_nda_state_t *state,
                                      double alpha, double gamma_d);

  /**
   * @brief Decide the lock on a block: the ratio of sums over @p len
   * updates, against the exact threshold at @p pfa.
   *
   * `R = sum(I^2 - Q^2) / sum(I^2 + Q^2)` over a block of updates, dumped
   * once a block. On noise alone `(R + 1)/2` is exactly `Beta(len/2,
   * len/2)`: the block's own total power is the noise reference, so the
   * threshold needs no noise estimate. It is that law's upper @p pfa point,
   * through dp_det_threshold_f() (`R > r` is `X/Y > (1 + r)/(1 - r)` for
   * `X, Y` chi-square on @p len degrees). The decision takes @p n_up blocks
   * above it to declare and @p n_down below it to drop (one threshold, time
   * hysteresis only). `lock` then reads the last block's R.
   *
   * @p len 0 returns to the per-sample EMA and its default rule
   * (dp_carrier_nda_configure_lock()'s). M = 2 only. Either way the lock
   * decision restarts unlocked, and the block in progress is cleared.
   *
   * @param state   Must be non-NULL.
   * @param len     Updates a block, 2 to DP_CARRIER_NDA_BLOCK_MAX_LEN; or 0
   *                for the EMA.
   * @param pfa     The false-alarm rate a block, in (0, 1/2): at 1/2 or
   *                more the threshold is at or under 0 and the lock declares
   *                on noise as often as not.
   * @param n_up    Blocks above the threshold to declare; clamped >= 1.
   * @param n_down  Blocks below it to drop; clamped >= 1.
   * @return DP_OK, or DP_ERR_INVALID (nothing changes) for an M other than
   *         2, a @p len of 1 or past DP_CARRIER_NDA_BLOCK_MAX_LEN, or a @p pfa
   *         out of range.
   * @code
   * >>> from doppler.track import CarrierNda
   * >>> c = CarrierNda(bn=0.012, sps=8, n=1, m=2)
   * >>> c.set_block_lock(31, 1e-3, 2, 3)
   * >>> round(c.block_thresh, 3)   # the Beta(15.5, 15.5) upper 1e-3 point
   * 0.518
   *
   * @endcode
   */
  int dp_carrier_nda_set_block_lock (dp_carrier_nda_state_t *state,
                                     uint32_t len, double pfa, uint32_t n_up,
                                     uint32_t n_down);

  /** @brief The block lock's threshold on R (0 when the EMA decides).
   *  @param state  Must be non-NULL.
   *  @return The threshold set_block_lock() derived, or 0. */
  double dp_carrier_nda_get_block_thresh (const dp_carrier_nda_state_t *state);

  /** @brief Samples between two decisions of the block lock.
   *
   *  A block's updates times the update period: what dp_lockdet_set_rates()
   *  asks for as `interval`, to size the verify counts in time.
   *  @param state  Must be non-NULL.
   *  @return The samples; 0 when the EMA decides, whose decisions repeat one
   *          another and are not sized by a count.
   *  @code
   *  >>> from doppler.track import CarrierNda
   *  >>> c = CarrierNda(bn=0.005, m=2)
   *  >>> c.lock_interval
   *  0.0
   *  >>> c.set_update_period(3500.0)
   *  >>> c.set_block_lock(34, 1e-3, 3, 7)
   *  >>> c.lock_interval
   *  119000.0
   *
   *  @endcode */
  double dp_carrier_nda_get_lock_interval (const dp_carrier_nda_state_t *state);

  /**
   * @brief How long this loop takes to settle from a phase step with a
   *        detector delay the owner states, in samples.
   *
   * dp_state_filter_loop_settle_time() of the filter in use, at the 2 % every
   * object's `settle_time` is read at (DP_LOOP_FILTER_SETTLE_EPS). For an
   * owner whose own sums delay the error: dp_carrier_nda_get_settle_time()
   * knows this object's arm alone.
   *
   * @param state  Must be non-NULL.
   * @param delay  Detector delay in updates, >= 0, as
   *               dp_state_filter_loop_stable() takes it: 0.5 for a sum over
   *               one update period.
   * @return The samples; infinity for a loop that is off or not stable.
   */
  double dp_carrier_nda_settle_time (const dp_carrier_nda_state_t *state,
                                     double delay);

  /** @brief Samples until the loop has settled from a phase step.
   *
   *  From then on its phase error stays within 2 % of the step
   *  (DP_LOOP_FILTER_SETTLE_EPS), at either order and with the arm's delay
   *  counted. With an update period set, the arm is taken as a sum over that
   *  period. It is the loop's answer near lock and with a strong signal: a
   *  frequency error to pull in from comes on top, and at a low SNR the
   *  discriminator's gain falls and the loop is slower.
   *  @param state  Must be non-NULL.
   *  @return The samples; infinity when `bn` is 0.
   *  @code
   *  >>> from doppler.track import CarrierNda
   *  >>> c = CarrierNda(bn=0.005, sps=8, n=4, m=4)
   *  >>> c.settle_time
   *  518.0
   *  >>> c.set_order(3, 0.005)
   *  >>> c.settle_time
   *  1122.0
   *
   *  @endcode */
  double dp_carrier_nda_get_settle_time (const dp_carrier_nda_state_t *state);

  /** @brief The lock decision's rule (thresholds and verify counts).
   *  @param state  Must be non-NULL.
   *  @return The rule the lock detector holds. */
  dp_lockdet_rule_t
  dp_carrier_nda_get_lock_rule (const dp_carrier_nda_state_t *state);

  /**
   * @brief Hold the loop: the NCO runs on the integrator alone until the
   *        next update.
   *
   * dp_carrier_nda_steer() commands `(integ + kp*e) / t_upd` cycles a sample,
   * and dp_carrier_nda_wipeoff() applies that command every sample until the
   * next update: the proportional term `kp*e` is spread over the update's
   * `t_upd` samples, a phase step of `kp*e` in all. A composer that stops
   * updating (a coast, or a period whose update it skips) would otherwise go
   * on applying that step every update interval, a frequency bias of `kp*e
   * / t_upd` for as long as it holds. This sets the command to `integ /
   * t_upd`, the integrator's frequency, as a coast should run. The
   * integrator, the lock and the NCO's phase are unchanged; the next update
   * steers as usual.
   *
   * At order 3 it is also the filter's update without a measurement, so the
   * frequency moves on by the rate: call it once every period that has no
   * dp_carrier_nda_update().
   *
   * @param state  Must be non-NULL.
   */
  void dp_carrier_nda_hold (dp_carrier_nda_state_t *state);

  /**
   * @brief Mark the point a coast returns to: this frequency, and the
   *        averages and the lock's block as they are.
   *
   * Call while the loop is known to be on its signal. The updates between
   * the last mark and the loss were made on noise, and set_coast() undoes
   * them. A retune of the update period carries the mark with it. A new
   * seed, a reset, or a new denominator or lock drops it.
   *
   * At order 3 the mark is a frequency and a rate, and it moves on by that
   * rate every period, so a coast goes back to where the marked ramp is now.
   * Writing `norm_rate` is a new mark too, at the present frequency.
   *
   * @param state  Must be non-NULL.
   * @code
   * >>> import numpy as np
   * >>> from doppler.track import CarrierNda
   * >>> x = np.exp(2j * np.pi * 0.01 * np.arange(4000)).astype(np.complex64)
   * >>> loop = CarrierNda(bn=0.01, sps=8, n=4, m=2)
   * >>> for block in np.split(x, 4):        # as the samples arrive
   * ...     _ = loop.steps(block)
   * ...     if loop.locked:                 # still on the signal: mark it
   * ...         loop.hold_here()
   * >>> loop.locked, round(loop.norm_freq, 4)
   * (True, 0.01)
   *
   * @endcode
   */
  void dp_carrier_nda_hold_here (dp_carrier_nda_state_t *state);

  /**
   * @brief Hold the loop through a dropout, or run it (the default).
   *
   * On entry the loop goes back to the last hold_here(), if there is one,
   * and the NCO runs at that integrator's frequency from the phase it has now:
   * the phase at the mark is old, and going back to it would throw away the
   * phase the signal returns on. While held the
   * carrier is still wiped off, and no update is made, so the lock has no new
   * evidence: it is down, and needs its whole count to declare again.
   *
   * At order 3 the frequency goes on along the marked rate, one
   * dp_carrier_nda_hold() or dp_carrier_nda_update() a period. When the coast
   * ends the loop pulls in with that rate held, until lock is declared or for
   * DP_CARRIER_NDA_BACK_BN `/ bn` updates. A second coast in the same dropout
   * is the first one continued: what the loop did in between is dropped. That
   * holds without a hold_here() too: a coast then marks where it starts, and
   * the mark lasts until the loop is back, by lock or by that many updates.
   *
   * Setting the value it already has changes nothing.
   *
   * @param state  Must be non-NULL.
   * @param coast  True to hold, False to run. C: nonzero or 0.
   * @code
   * >>> import numpy as np
   * >>> from doppler.track import CarrierNda
   * >>> x = np.exp(2j * np.pi * 0.01 * np.arange(4000)).astype(np.complex64)
   * >>> rng = np.random.default_rng(1)
   * >>> noise = rng.standard_normal(4000).astype(np.complex64)
   * >>> loop = CarrierNda(bn=0.01, sps=8, n=4, m=2)
   * >>> _ = loop.steps(x)
   * >>> loop.locked, round(loop.norm_freq, 4)
   * (True, 0.01)
   * >>> loop.hold_here()                    # on the signal: mark it
   * >>> good = loop.norm_freq
   * >>> _ = loop.steps(noise)               # it is gone, and the loop walks
   * >>> loop.norm_freq == good
   * False
   * >>> loop.set_coast(True)
   * >>> _ = loop.steps(noise)               # held: no walk
   * >>> loop.norm_freq == good, loop.locked
   * (True, False)
   * >>> loop.set_coast(False)               # it is back
   *
   * @endcode
   */
  void dp_carrier_nda_set_coast (dp_carrier_nda_state_t *state, int coast);

  /**
   * @brief Choose the loop's order: 2, the default, or 3.
   *
   * On a live loop. The tracked frequency and the hold point's go with it;
   * the rate starts at 0 going to order 3 and is dropped going to 2. At the
   * order it already has it is a retune to @p bn. Order 3's bandwidth is
   * @p bn too, and `zeta` does not apply to it.
   *
   * Order 3 is unstable when the detector's gain is under about a quarter of
   * its nominal one, and nothing refuses that. At `m` of 4 and 8 noise alone
   * lowers it so far: the arm sum's SNR has to be above 4.5 dB at 4 and
   * 10.6 dB at 8, which at the CCSDS 415.1 point is an Es/N0 of 5.8 and
   * 11.9 dB. At `m` of 2 with a known SNR it is stable at that point's 4 dB,
   * with 10 dB to spare. `carrier_nda_fade.c need` prints the three.
   *
   * The rate starts at 0, and on a steep ramp the loop does not find it by
   * itself: give it with dp_carrier_nda_set_norm_rate(), which has the
   * figures.
   *
   * @param state  Must be non-NULL.
   * @param order  2 or 3.
   * @param bn     Loop noise bandwidth, as dp_carrier_nda_set_bn().
   * @return DP_OK, or DP_ERR_INVALID (nothing changes) for another order, or
   *         a @p bn either filter refuses: at order 3 it has a largest value,
   *         DP_STATE_FILTER_BNT_MAX.
   * @code
   * >>> import numpy as np
   * >>> from doppler.track import CarrierNda
   * >>> n = np.arange(20000)
   * >>> x = np.exp(2j * np.pi * (0.001 * n + 0.5 * 2e-7 * n**2))  # a ramp
   * >>> c = CarrierNda(bn=0.005, sps=8, n=4, m=2)
   * >>> _ = c.steps(x[:4000].astype(np.complex64))
   * >>> c.set_order(3, 0.005)
   * >>> _ = c.steps(x[4000:].astype(np.complex64))
   * >>> c.order, round(c.norm_rate, 9)     # it has found the ramp
   * (3, 2e-07)
   * >>> abs(c.last_error) < 1e-4           # and follows it with no error
   * True
   *
   * @endcode
   */
  int dp_carrier_nda_set_order (dp_carrier_nda_state_t *state, int order,
                                double bn);

  /** @brief The loop's order.
   *  @param state  Must be non-NULL.
   *  @return 2 or 3. */
  int dp_carrier_nda_get_order (const dp_carrier_nda_state_t *state);

  /**
   * @brief Give a third-order loop the rate its carrier moves at.
   *
   * It is the rate a coast runs on until the loop has found one of its own,
   * and the average behind that starts over. The frequency is kept, and it is
   * the hold point from here on, with this rate.
   *
   * **On a steep ramp the loop has to be told.** With no rate given it finds
   * a slow one by itself and never a fast one. At the CCSDS 415.1 point it
   * pulls in on 29 Hz/s, which is 0.03 `bn`^2 cycles an update squared, and
   * not on the 1,334 and 1,697 Hz/s of an overhead pass, 1.4 and
   * 1.9 `bn`^2. There, a rate within 10 % is enough, and so is one within
   * 100 Hz/s:
   * `carrier_nda_fade.c told` prints the losses.
   *
   * @param state  Must be non-NULL.
   * @param val    Cycles per sample per sample: `R / fs^2` for R Hz/s, taken
   *               as given, as set_norm_freq takes a frequency.
   * @return DP_OK, or DP_ERR_INVALID (nothing changes) at order 2, which has
   *         no rate.
   */
  int dp_carrier_nda_set_norm_rate (dp_carrier_nda_state_t *state, double val);

  /** @brief The rate the loop has found, cycles per sample per sample.
   *  @param state  Must be non-NULL.
   *  @return The rate; 0 at order 2. */
  double dp_carrier_nda_get_norm_rate (const dp_carrier_nda_state_t *state);

/** @brief The fastest carrier a third-order loop finds by itself, with no
 *  frequency error, in units of `bn`^2 cycles an update squared.
 *  dp_carrier_nda_start_share() has the evidence. */
#define DP_CARRIER_NDA_START_RATE 0.1
/** @brief The largest frequency error a loop at `m` = 2 pulls in from without
 *  a slip, on a steady carrier, in units of `bn` cycles an update.
 *  dp_carrier_nda_start_share() has the evidence. */
#define DP_CARRIER_NDA_START_FREQ 0.38

  /**
   * @brief How much of what a third-order loop can start from two errors
   *        use up between them: up to 1 it pulls in, past 1 it may not.
   *
   * For an owner that starts the loop from an estimate, to decide whether the
   * estimate has to give the rate as well (dp_carrier_nda_set_norm_rate()).
   * A rate and a frequency error share one budget:
   *
   *     |rate| / (DP_CARRIER_NDA_START_RATE bn^2)
   *         + |freq| / (DP_CARRIER_NDA_START_FREQ bn)
   *
   * Each at its own limit is not enough: together they are a share of 2, and
   * starts are lost there. Measured at `m` = 2 with the SNR-true denominator
   * (dp_carrier_nda_set_denominator()) and a phase variance of 1/200 rad^2,
   * at `bn` from 0.0074 to 0.04: `carrier_nda_fade.c norate 1000` lost none
   * of 1,000 starts at any share up to 1. A start inside the budget pulls in;
   * it may slip a cycle on the way, before the loop's lock is declared. Nothing
   * is claimed for `m` of 4 or 8, or for a noisier loop.
   *
   * @param bn    Loop noise bandwidth, > 0, as dp_carrier_nda_set_order()
   *              takes it.
   * @param rate  The rate the loop is not told, cycles an update squared.
   * @param freq  The error of the frequency it starts at, cycles an update.
   * @return The share, >= 0.
   * @code
   * #include "doppler/carrier_nda/carrier_nda_core.h"
   * #include <stdio.h>
   * int main (void)
   * {
   *   const double bn = 0.01;
   *   printf ("%.2f\n", dp_carrier_nda_start_share (bn, 5e-6, 1.9e-3));
   *   return 0;  // prints 1.00: half of each
   * }
   * @endcode
   */
  double dp_carrier_nda_start_share (double bn, double rate, double freq);

/** @brief The share of a second-order loop's noise-free limit that it starts
 *  on and holds with noise. dp_carrier_nda_max_norm_rate() has the evidence.
 */
#define DP_CARRIER_NDA_HOLD_SHARE 0.5

  /**
   * @brief The steepest steady rate a second-order loop starts on and holds.
   *
   * A second-order loop follows a ramp from a phase that is off by a steady
   * angle (dp_carrier_nda_rest_phase()), and its discriminator gives no more
   * than `1/m` radians of error. Past `slope * ki / m` it has no angle to rest
   * at and slips without end; with noise it slips sooner. This is
   * DP_CARRIER_NDA_HOLD_SHARE of that:
   *
   *     DP_CARRIER_NDA_HOLD_SHARE * slope * ki / m
   *
   * The share is measured at `m` = 2 with the SNR-true denominator
   * (dp_carrier_nda_set_denominator()) and a phase variance of 1/200 rad^2,
   * at `bn` from 0.0074 to 0.04. `carrier_nda_fade.c hold` prints it: no slip
   * in 300 runs of 600 s, and no start lost of 4,000 that began within
   * 0.1 `bn` of the carrier. That is the loop's alone: an owner's lock flags
   * may need a lower rate. Nothing is claimed for `m` of 4 or 8, or for a
   * noisier loop. A third-order loop follows a steady rate with
   * no angle and has no limit.
   *
   * @param state  Must be non-NULL.
   * @param slope  The detector's slope over the one the loop is designed for,
   *               > 0: 1 where the signal and the noise are what
   *               dp_carrier_nda_set_denominator() was told, less where the
   *               owner's arm sum loses some of the signal.
   * @return Cycles per sample per sample, as dp_carrier_nda_set_norm_rate()
   *         takes them; infinity at order 3.
   * @code
   * #include "doppler/carrier_nda/carrier_nda_core.h"
   * #include <stdio.h>
   * int main (void)
   * {
   *   dp_carrier_nda_state_t *c
   *       = dp_carrier_nda_create (0.01, 0.707, 0.0, 8, 1, 2);
   *   const double top = dp_carrier_nda_max_norm_rate (c, 1.0);
   *   printf ("%.3f\n", dp_carrier_nda_rest_phase (c, top, 1.0));
   *   dp_carrier_nda_destroy (c);
   *   return 0;  // prints 0.262: 15 degrees
   * }
   * @endcode
   */
  double dp_carrier_nda_max_norm_rate (const dp_carrier_nda_state_t *state,
                                       double slope);

  /**
   * @brief How far off the signal's phase a loop rests on a steady rate.
   *
   * A second-order loop rests where its discriminator's mean output is the
   * rate over `ki`: `asin (m |rate| / (slope ki)) / m`. A lock statistic
   * formed on the loop's output is lower by `cos (m angle)`, so an owner sizes
   * its locks for it. A third-order loop rests at 0.
   *
   * @param state  Must be non-NULL.
   * @param rate   Cycles per sample per sample, as
   *               dp_carrier_nda_set_norm_rate() takes them.
   * @param slope  As dp_carrier_nda_max_norm_rate() takes it.
   * @return The angle's size, radians; NaN for a rate with nowhere to rest.
   */
  double dp_carrier_nda_rest_phase (const dp_carrier_nda_state_t *state,
                                    double rate, double slope);

  /**
   * @brief Average the rate a coast runs on, over @p t_avg updates.
   *
   * dp_state_filter_set_rate_average() on the loop's filter; 0, which is
   * where set_order() starts it, averages nothing. A long average has less
   * noise and is later on a rate that changes. dp_state_filter_coast_noise()
   * and dp_state_filter_coast_lag() on `sf` give both, in cycles an update.
   *
   * @param state  Must be non-NULL.
   * @param t_avg  Updates; finite and >= 0.
   * @return DP_OK, or DP_ERR_INVALID (nothing changes) at order 2 or for a
   *         @p t_avg the filter refuses.
   * @code
   * >>> import numpy as np
   * >>> from doppler.track import CarrierNda
   * >>> rng = np.random.default_rng(3)
   * >>> n = np.arange(20000)
   * >>> x = np.exp(2j * np.pi * (0.001 * n + 0.5 * 2e-7 * n**2))  # a ramp
   * >>> x += 0.5 * (rng.normal(size=n.size) + 1j * rng.normal(size=n.size))
   * >>> c = CarrierNda(bn=0.005, sps=8, n=4, m=2)
   * >>> c.set_order(3, 0.005)
   * >>> c.set_rate_average(4000.0)
   * >>> _ = c.steps(x.astype(np.complex64))
   * >>> now = c.norm_rate                  # the rate in use, noise and all
   * >>> c.set_coast(True)                  # a coast runs on the average
   * >>> abs(c.norm_rate - 2e-7) < abs(now - 2e-7) / 2
   * True
   *
   * @endcode
   */
  int dp_carrier_nda_set_rate_average (dp_carrier_nda_state_t *state,
                                       double                  t_avg);

  /**
   * @brief Wipe the carrier off a block of samples between two updates.
   *
   * dp_carrier_nda_wipeoff() for a composer that updates once a block, by
   * dp_lo_mix_down(): the NCO ends on the same phase word, and each output is
   * within one step of the NCO's phase table of the exact product.
   *
   * @param state  Must be non-NULL.
   * @param x      @p n input samples.
   * @param n      How many: at most those left before the next update.
   * @param out    @p n output samples; must not overlap @p x.
   */
  void dp_carrier_nda_wipeoff_block (dp_carrier_nda_state_t *state,
                                     const float _Complex *x, size_t n,
                                     float _Complex *out);

  /**
   * @brief The carrier phase the NCO will apply @p ahead samples from now,
   *        with no loop update in between.
   *
   * dp_carrier_nda_wipeoff() advances the NCO by its centre increment plus
   * the loop's control, both fixed between updates, so @p ahead samples on
   * the phase word is that sum @p ahead times, in the NCO's own 32-bit
   * arithmetic: exact for every sample before the next update. A
   * composition holding samples not yet wiped asks this for the phase at
   * the newest one.
   *
   * @param state  Must be non-NULL.
   * @param ahead  Samples from the next one to be wiped (0 = that one).
   * @return Phase in cycles, in [0, 1).
   */
  double dp_carrier_nda_get_nco_phase_ahead (const dp_carrier_nda_state_t *state,
                                             size_t ahead);

/* ── Serializable state (standard bytes interface; see dp_state.h) ──────────
 * Pointer-free POD struct, so a whole-struct snapshot resumes the loop
 * exactly.
 */
/** @brief State-blob magic for CarrierNda (FourCC "CNDA"). */
#define DP_CARRIER_NDA_STATE_MAGIC DP_FOURCC ('C', 'N', 'D', 'A')
/** @brief State-blob layout version (v6: the composer's options). */
#define DP_CARRIER_NDA_STATE_VERSION                                          \
  10u /* v10: the telemetry attachment's event, zero in the blob (#4164); v9: the third order (#4145); v8: the hold point (#4098); v7: LockDet's stated rates (#4046); v6: the update period, the        \
        denominator, the block lock and their running sums; v5: the arm AGC                                                \
        is gone -- dp_carrier_nda_disc                                        \
        \ normalises by its own |z|^M (gh-657) */

  /**
   * @brief Serialized-state byte size.
   * @param state  Must be non-NULL (its contents do not affect the size).
   * @return Bytes: the dp_state_hdr_t envelope plus the whole struct.
   */
  size_t dp_carrier_nda_state_bytes (const dp_carrier_nda_state_t *state);
  /**
   * @brief Serialize the full loop state into @p blob.
   *
   * A whole-struct snapshot (config, NCO, loop filter, boxcar arm, lock
   * EMA and detector) with the telemetry attachment zeroed.
   *
   * @param state  Must be non-NULL.
   * @param blob   Caller-owned buffer of at least
   *               dp_carrier_nda_state_bytes() bytes.
   */
  void dp_carrier_nda_get_state (const dp_carrier_nda_state_t *state, void *blob);
  /**
   * @brief Restore a state written by dp_carrier_nda_get_state().
   *
   * Restores every field, config included, but keeps the receiver's own
   * telemetry attachment. The payload is decoded into a temporary and
   * checked first, so on rejection @p state is untouched.
   *
   * @param state  Must be non-NULL.
   * @param blob   Blob from dp_carrier_nda_get_state().
   * @return DP_OK, or DP_ERR_INVALID on a magic, version, endian or size
   *         mismatch or a payload the object's check refuses.
   */
  int dp_carrier_nda_set_state (dp_carrier_nda_state_t *state, const void *blob);

  /**
   * @brief Output capacity hint for dp_carrier_nda_steps(): always 0.
   *
   * The output is one sample per input, so size @p out to the input
   * length.
   *
   * @param state  Unused.
   * @return 0 (no state-derived bound).
   */
  size_t dp_carrier_nda_steps_max_out (dp_carrier_nda_state_t *state);

  /**
   * @brief De-rotate a cf32 block with the recovered carrier and return the
   * de-rotated stream (one output per input sample).
   *
   * Runs the non-data-aided carrier loop over the block: each sample is
   * wiped off by the integer-phase NCO, the de-rotated sample slides the I/Q
   * moving-average arm, and the M-th-power discriminator (which strips the
   * M-PSK data modulation) steers the NCO frequency and phase. Because the
   * discriminator is data- and timing-independent, this acquires the carrier
   * with no symbol timing and no data present — a bare carrier, or a modulated
   * carrier before timing lock. It resolves to one of m carrier phases (M-fold
   * ambiguity, resolved downstream). Read norm_freq for the tracked carrier
   * (cycles/sample) and lock for the carrier lock metric.
   *
   * @param state    Must be non-NULL.
   * @param x        Input samples (average power at or below unity).
   * @param x_len    Number of input samples.
   * @param out      De-rotated samples, one per input.
   * @param max_out  Capacity of @p out.
   * @return Number of de-rotated samples written to @p out (equals @p x_len);
   *         0, with nothing written, when an update period other than 1 is
   *         set (dp_carrier_nda_set_update_period()).
   * @code
   * >>> import numpy as np
   * >>> from doppler.track import CarrierNda
   * >>> c = CarrierNda(bn=0.01, zeta=0.707, init_norm_freq=0.0,
   * ...                sps=8, n=4, m=4)
   * >>> rng = np.random.default_rng(0)
   * >>> k = np.arange(40000)
   * >>> x = (np.exp(2j * np.pi * 0.001 * k) + 0.05 * (
   * ...      rng.standard_normal(k.size)
   * ...      + 1j * rng.standard_normal(k.size))).astype(np.complex64)
   * >>> y = c.steps(x)                 # de-rotated toward DC
   * >>> y.shape[0]
   * 40000
   * >>> round(c.norm_freq, 4)          # tracked carrier, cycles/sample
   * 0.001
   * >>> c.lock > 0.5                    # carrier lock metric, ~1 at lock
   * True
   *
   * @endcode
   */
  size_t dp_carrier_nda_steps (dp_carrier_nda_state_t *state, const float _Complex *x,
                            size_t x_len, float _Complex *out, size_t max_out);
  /**
   * @brief Tracked carrier frequency: the NCO centre plus the loop's
   * integrated correction (integrator only, smoothed), spread over the
   * update period.
   *
   * Under a frequency ramp a second-order loop's lags the true carrier by the
   * Type-II ramp error, and a third-order one's does not; see
   * dp_carrier_nda_get_nco_freq() for the full command.
   *
   * @param state  Must be non-NULL.
   * @return Frequency in cycles/sample; the seed frequency until the loop
   *         has run.
   */
  double dp_carrier_nda_get_norm_freq (const dp_carrier_nda_state_t *state);
  /** @brief Instantaneous NCO frequency command = centre + full loop-filter
   * output (integ + kp*e), cycles/sample. Mean rides a ramp with no lag;
   * variance is the loop stress. See the impl for the estimator-vs-command
   * distinction.
   * @param state  Must be non-NULL.
   * @return Frequency in cycles/sample; the seed frequency until the loop
   *         has run. */
  double dp_carrier_nda_get_nco_freq (const dp_carrier_nda_state_t *state);
  /**
   * @brief Re-seed the loop at a new carrier frequency.
   *
   * Not a gentle nudge: it resets the loop filter, re-initializes the NCO
   * (phase included) at @p val, clears the moving-average arm, the lock
   * EMA and the lock decision, and makes @p val the frequency a later
   * dp_carrier_nda_reset() returns to. At order 3 it also puts the rate back
   * to 0, so write the frequency first and `norm_rate` after it.
   *
   * @param state  Must be non-NULL.
   * @param val    New carrier centre frequency, cycles/sample.
   */
  void   dp_carrier_nda_set_norm_freq (dp_carrier_nda_state_t *state, double val);
  /**
   * @brief Lock-signal EMA: Re((z/|z|)^M) smoothed per sample by
   * DP_CARRIER_NDA_LOCK_ALPHA.
   * @param state  Must be non-NULL.
   * @return Value from -1 to 1; ~1 at lock, zero-mean (sd
   *         DP_CARRIER_NDA_LOCK_NORM_SD) with no carrier; 0 after
   *         create/reset.
   */
  double dp_carrier_nda_get_lock (const dp_carrier_nda_state_t *state);
  /**
   * @brief Last phase error from the M-th-power discriminator, raw.
   *
   * Im((z/|z|)^M) scaled by 1, 1/2, 1/4 for M = 2, 4, 8, which equalizes
   * the S-curve slope across M at DP_CARRIER_NDA_DISC_SLOPE (2); with an
   * averaged or unit denominator, 2IQ over that denominator, slope 2 at
   * unit amplitude. This is the discriminator's output, as the `.e` probe
   * reads it, NOT what the loop filter is handed: the filter takes it
   * divided by the slope, dp_carrier_nda_loop_error(), slope 1.
   *
   * @param state  Must be non-NULL.
   * @return Dimensionless error, bounded in magnitude by 1 with the limiter
   *         and by DP_CARRIER_NDA_DEN_STEP with the averaged or unit
   *         denominator; 0 before the first sample.
   */
  double dp_carrier_nda_get_last_error (const dp_carrier_nda_state_t *state);
  /**
   * @brief Loop noise bandwidth currently in use.
   * @param state  Must be non-NULL.
   * @return bn per update, cycles an update: cycles/sample at the default
   *         update period of 1. The create() value or the last one
   *         dp_carrier_nda_set_bn() accepted.
   */
  double dp_carrier_nda_get_bn (const dp_carrier_nda_state_t *state);
  /** @brief Retune bn, keeping zeta. A bn outside dp_loop_filter_params_ok()
   *  is refused (`DP_ERR_INVALID`) and changes nothing: the gains, their
   *  rad->cycle scale and the reported bn all stay (doppler#2112). As a
   *  writable property a refusal raises ValueError (doppler#1987).
   *  @param state  Must be non-NULL.
   *  @param val    New loop noise bandwidth, cycles/sample.
   *  @return DP_OK, or DP_ERR_INVALID if refused (nothing changes). */
  int    dp_carrier_nda_set_bn (dp_carrier_nda_state_t *state, double val);
  /**
   * @brief Constellation order the discriminator strips.
   * @param state  Must be non-NULL.
   * @return M: 2, 4 or 8, fixed at create.
   */
  int    dp_carrier_nda_get_m (const dp_carrier_nda_state_t *state);
  /**
   * @brief Arm-window divisor: the moving average spans sps / n samples.
   * @param state  Must be non-NULL.
   * @return n, fixed at create.
   */
  int    dp_carrier_nda_get_n (const dp_carrier_nda_state_t *state);
  /**
   * @brief Samples per symbol the arm window is sized from.
   * @param state  Must be non-NULL.
   * @return sps, in samples, fixed at create.
   */
  size_t dp_carrier_nda_get_sps (const dp_carrier_nda_state_t *state);
#ifdef __cplusplus
}
#endif

#endif /* CARRIER_NDA_CORE_H */
