/**
 * @file mpsk_rx_loops.h
 * @brief The two loops an M-PSK receiver closes, independent of its front end.
 *
 * Everything a receiver does *after* its down-converter emits a terminal-stage
 * output: the symbol-timing loop, the carrier loop, and the slicer/demapper
 * state. It owns no filter, no NCO and no
 * cascade — it consumes matched-filtered outputs and produces the two control
 * values that steer whatever produced them.
 *
 * ```
 *   front end (Ddc / Ddcr)                    dp_mpsk_rx_loops_t
 *   ─────────────────────                     ───────────────
 *   LO mix ─ cascade ─ matched filter ──y──>  carrier disc ──> freq_ctrl ─┐
 *      ^                    ^                 timing TED  ──> rate_ctrl ─┤
 *      └────────────────────┴──────────────────────────────────────────── ┘
 * ```
 *
 * That split is the whole reason two receiver types cost barely more than one.
 * MpskReceiver drives a `Ddc` (complex input) and MpskReceiverR drives a
 * `Ddcr` (real input, halfband R2C front end); both call the same
 * dp_mpsk_rx_take_output() on every output their front end emits, so the loops
 * are one implementation rather than two peers that can drift apart. The
 * timing half is literally RateSync's — @ref dp_ratesync_loop_t, embedded here
 * — so a fix to the TED or its normaliser reaches RateSync and both receivers
 * at once.
 *
 * ## One discriminator, on the symbol strobe
 *
 * The carrier loop runs the M-th-power NDA error (@ref dp_carrier_nda_disc) on
 * the on-time strobe, from the first symbol to the last. Only that sample is a
 * constellation point — the other terminal outputs fall between symbols, where
 * the matched filter is averaging two of them, so their M-th power carries ISI
 * rather than carrier phase.
 *
 * This costs less than it appears to. The strobe fires every `m_out`-th output
 * whatever the timing loop currently believes, so the NDA loop still pulls in
 * before timing lock — it just does so on one consistent phase of the pulse
 * instead of all of them.
 *
 * There is no second, decision-directed discriminator to hand over to. One sat
 * behind an opt-in flag until doppler#877, and measurement is why it is gone:
 * across the ten paired cells where it engaged at all it moved 99% of the
 * recovered symbols — by up to 0.37 on a unit-radius constellation — while
 * changing the symbol error rate by a mean factor of 0.9999, t = 0.28. That is
 * scatter, not a gain. A live branch that buys nothing measurable can only be
 * a source of divergence between two receivers that should agree, so NDA is
 * what this receiver does rather than what it does first (docs/design/mpsk.md
 * §3.3).
 *
 * ## Units
 *
 * `bn_carrier` and the timing loop's `bn` are both normalised to the **symbol
 * rate**, so one setting means the same thing at every input rate — the same
 * argument RateSync makes for referencing its control to the terminal stage.
 * The discriminators produce a phase error in radians; `freq_ctrl` must be
 * cycles per sample **at the LO's own rate**, which is the input rate for a
 * complex front end and half it for a real one (the halfband decimates before
 * the LO). Each receiver reports its own `lo_sps` for that reason, and the
 * conversion lives in `freq_scale`.
 */
#ifndef DP_MPSK_RX_LOOPS_H
#define DP_MPSK_RX_LOOPS_H

#include "doppler/agc/agc_core.h"
#include "doppler/viterbi/viterbi_core.h"
#include "doppler/carrier_nda/carrier_nda_core.h" /* dp_carrier_nda_disc            */
#include "doppler/clib_common.h"
#include "doppler/dp_state.h"
#include "doppler/jm_perf.h"
#include "doppler/lockdet/lockdet_core.h"
#include "doppler/loop_filter/loop_filter_core.h"
#include "doppler/mpsk/mpsk_core.h"
#include "doppler/ratesync/ratesync_core.h" /* dp_ratesync_loop_t — the timing half */
#include "doppler/dp_tlm/dp_tlm_core.h"
#include "doppler/dp_complex.h"
#include <math.h>

#ifdef __cplusplus
extern "C"
{
#endif

  /** @brief Matched-filter pulse shape. Aliases of the cascade's own
   *  vocabulary so one set of names covers the whole family. */
  enum
  {
    DP_MPSK_RX_PULSE_IANDD = DP_RC_PULSE_IANDD, /**< rectangular / NRZ. */
    DP_MPSK_RX_PULSE_RRC   = DP_RC_PULSE_RRC /**< root-raised cosine.       */
  };

/* THE RECEIVER HAS EXACTLY ONE AGC, and it is the front-end cascade's
 * (dp_RateConverter_enable_agc). One, not none and not one per detector: it
 * levels the SIGNAL PATH, and both loops run on that path, so it sits inside
 * BOTH of them. There is no SECOND AGC in front of either detector, because
 * each divides out its own contribution -- dp_carrier_nda_disc() by its own
 * amplitude law |z|^M, the timing detector by its own slope. A detector that
 * divides out what it contributed does not need a loop upstream manufacturing
 * the condition it assumed, and one AGC per detector is how you end up with
 * level loops in series, correcting each other's excursions.
 *
 * The two detectors depend on the level differently, and only one of them
 * depends on it at all: the TED's slope is a construct-time constant for a
 * unit-amplitude stream, so a level error is a loop-gain error outright,
 * while the carrier discriminator is scale-invariant and sees only the AGC's
 * dynamics. Serving both is why the bandwidth is sized against both.
 *
 * `bn_agc_ratio` sets that one AGC's bandwidth as a fraction of the SLOWEST
 * loop it feeds -- the minimum of bn_carrier and bn_timing, not either one
 * alone, because the AGC is a shared element of both control loops. A loop
 * whose bandwidth is 0 is off: it steers nothing for the AGC to disturb, so
 * the other one sets the bandwidth.
 * DP_MPSK_RX_AGC_BW_RATIO is the default. The RATIO, not the number,
 * is the part that is not negotiable: let an AGC approach the bandwidth of a
 * loop it feeds and it starts correcting the excursions that loop is itself
 * producing, and the two integrate against each other. The level is a slow
 * property of the channel, not a disturbance to reject at loop speed.
 *
 * It is a construction parameter rather than a constant because the right
 * separation depends on how fast the channel's LEVEL moves against how fast
 * its phase and timing do -- a property of the link, not of this code. It is
 * validated to (0, 1) at construction: at 1 the AGC is exactly as fast as the
 * loop it feeds and past that it is faster, so construction refuses rather
 * than warns. dp_mpsk_rx_agc_bn() is the one place that computes it, and
 * test_agc_is_slower_than_both_loops pins it.
 *
 * The ratio was abandoned here once, on an argument neither half of which
 * survives. "Never converges over a realistic burst" is a cold-START
 * complaint about a loop that now starts at unity and walks -- a ramp the
 * loops downstream can follow, where a seeded STEP taken off a signal that
 * has not arrived is a shock they cannot (see rc_agc_tap() in
 * RateConverter_core.c for that measurement). And it sized a CONTINUOUS
 * receiver's loop against a burst budget; this object is continuous by
 * design, and a receiver built for bursts would take feed-forward estimates
 * rather than lean on loops at all. */
/* Default `bn_agc_ratio`: 20x slower than the slowest loop the AGC feeds.
 *
 * Not carrier_nda's 0.01, and the difference is measured rather than
 * stylistic. That AGC sat directly on a discriminator input and only ever had
 * to track drift; this one has to CORRECT a cold level, and at 0.01 it cannot
 * do so inside a realistic burst -- a 40 dB correction takes ~1/(4*bn_agc)
 * = 2500 symbols, so a 4000-symbol record still shows EVM tracking input
 * level. Measured across two decades of input level (EVM spread, complex /
 * real): 4.70 / 4.39 dB at 0.01, 0.17 / 0.06 dB at 0.05, 0.13 / 0.03 at 0.2.
 * 0.05 is the first value that is flat, and it is still 20x below the loops
 * it feeds, which is what the separation is actually for.
 *
 * Raising it further buys nothing measurable and spends stability margin. */
/** Default AGC-to-slowest-loop bandwidth ratio (0.05, i.e. 20x slower);
 *  what `bn_agc_ratio = 0` derives to. */
#define DP_MPSK_RX_AGC_BW_RATIO 0.05

/* Power-detector EMA coefficient for that one AGC (agc_core's `alpha`): how
 * hard |y|^2 is smoothed before the dB loop filter sees it. Distinct from the
 * loop bandwidth above -- alpha sets what the AGC BELIEVES the level is,
 * bn_agc sets how fast it acts on that belief.
 *
 * This lived in carrier_nda as CARRIER_NDA_AGC_ALPHA until gh-657 retired
 * that object's arm AGC; both receivers were reaching across to a carrier
 * loop's private constant for a cascade AGC's detector, which outlived the
 * reason. The value is unchanged, so the receivers are bit-identical across
 * that move. */
/** Power-detector EMA coefficient of the front-end AGC (dimensionless,
 *  per AGC update). */
#define DP_MPSK_RX_AGC_ALPHA 0.01

  /**
   * @brief Front-end AGC loop bandwidth: @p ratio times the slower loop.
   *
   * The one place the AGC bandwidth is computed. It is sized against the
   * slower loop because the AGC sits inside both. A loop with a bandwidth
   * of 0 is off and is left out. With both off there is nothing to be slower
   * than and the answer is 0, which the cascade's enable_agc declines,
   * leaving the receiver un-levelled.
   *
   * @param bn_carrier  Carrier loop noise bandwidth, normalized to the
   *                    symbol rate; 0 for off.
   * @param bn_timing   Timing loop noise bandwidth, normalized to the
   *                    symbol rate; 0 for off.
   * @param ratio       `bn_agc_ratio`, in (0, 1).
   * @return `ratio` times the smaller of the bandwidths that are not 0, in
   *         their units; 0 when both are 0.
   */
  JM_FORCEINLINE double
  dp_mpsk_rx_agc_bn (double bn_carrier, double bn_timing, double ratio)
  {
    if (!(bn_carrier > 0.0))
      return ratio * bn_timing;
    if (!(bn_timing > 0.0))
      return ratio * bn_carrier;
    double slowest = bn_carrier < bn_timing ? bn_carrier : bn_timing;
    return ratio * slowest;
  }

/* Default matched-filter bank arms — the timing resolution is 1/this of an
 * output period. What a composing C caller (the DSSS receivers) passes when it
 * has no reason to want anything else. It is NOT the MpskReceiver default:
 * that is `num_phases = 0`, which derives DP_MPSK_RX_NUM_PHASES_DEFAULT (64).
 * */
/** Bank arms the composed C callers (async DSSS receiver, tests, validation
 *  harnesses) pass explicitly: 1024. */
#define DP_MPSK_RX_NUM_PHASES 1024u

/* Default terminal outputs per symbol — where an I&D matched filter reaches
 * the coherent bound (see dp_mpsk_receiver_create's @p m_out for the
 * measurements). Same role as DP_MPSK_RX_NUM_PHASES above: what a composing C
 * caller passes when it has no reason to want anything else, so the composed
 * receivers do not each carry their own copy of the number.
 * The Python MpskReceiver default is `m_out = 0` (objects/mpsk_receiver.toml),
 * which derives 8 at any `sps >= 8` via dp_mpsk_rx_derive_m_out(). */
/** Terminal outputs per symbol a composing C caller uses by default: 8. */
#define DP_MPSK_RX_M_OUT_DEFAULT 8

/* ── Derived construction parameters (doppler#644, design/mpsk.md §8) ──────
 *
 * §8's principle is that **the caller states the link, not the loops**. Four
 * of the constructor's parameters are not design axes at all — they are a
 * constant, a false-alarm probability and two rates the object already knows —
 * so the receiver derives them and REPORTS them back, on the same argument as
 * `RateConverter.stages`: a caller who can read what was chosen can check it.
 *
 * **Zero means derive.** Each parameter keeps its place in the signature, so
 * a caller who wants to pin one still can; passing 0 — which every one of
 * these validators previously REJECTED, so no working call site can be
 * relying on it — asks the object for its own answer. That is what makes this
 * additive rather than a break.
 *
 * These live here, beside the loop bandwidths, because BOTH twins need them
 * and a rule that exists twice is a rule free to drift.
 */

/**
 * @brief Terminal outputs per symbol, derived: the largest even count in
 *        2..8 the caller's own rate constraint allows.
 *
 * Even by construction (the Gardner detector needs an on-time strobe and a
 * transition gate `m_out/2` back), capped at 8 because that is where an I&D
 * matched filter reaches the coherent bound — past it the extra outputs buy
 * nothing. The floor matters more than the cap: at low oversampling the
 * shipped constant 8 is simply not available, and `m_out = 2` with
 * `pulse="iandd"` degenerates the matched filter to a two-tap sum that barely
 * opens the eye (measured lock statistic −0.34, acquisition failing about half
 * the time). Deriving it is what stops a caller pairing a rate and an `m_out`
 * that cannot work together.
 *
 * **It is parameterised by the CONSTRAINT, not by the rate**, because the two
 * twins do not share one. The complex path requires `sps >= m_out`; the real
 * path requires `sps > 2*m_out`, strictly, because Ddcr needs a decimation
 * ratio below 0.5. design/mpsk.md §8 states the real rule as
 * `min(8, 2*floor(sps/4))` and that rule contradicts the constructor it feeds:
 * at `sps = 8` it yields 4 (needs `8 > 8`) and at `sps = 16` it yields 8
 * (needs `16 > 16`) — both REJECTED by `dp_mpsk_receiver_create_real()`. A
 * derivation whose answer cannot be built is worse than a default, so the
 * bound is passed in and honoured here.
 *
 * @param cap    Upper bound on `m_out` from the caller's constraint: `sps` for
 *               the complex twin, `sps/2` for the real one.
 * @param strict Non-zero when the bound is strict (`m_out < cap`) rather than
 *               inclusive (`m_out <= cap`) — the real twin's case.
 * @return An even count in 2..8, or 0 when the bound cannot carry even 2 — a
 *         refusal, not a clamp, because a receiver that cannot hand the
 *         detector two outputs per symbol has nothing to detect with.
 */
JM_FORCEINLINE size_t
dp_mpsk_rx_derive_m_out (double cap, int strict)
{
  double lim = strict ? nextafter (cap, 0.0) : cap;
  double h   = floor (lim / 2.0); /* m_out = 2*h */
  if (!(h >= 1.0))
    return 0u;
  return (h >= 4.0) ? 8u : (size_t)(2.0 * h);
}

/**
 * @brief Is @p m_out a terminal-output count a chain bounded by @p cap can
 *        be built with? The validity rule dp_mpsk_rx_derive_m_out() derives
 *        inside, ONE home for both.
 *
 * Inside dp_ratesync_m_ok() (even, 2..8) and within the caller's rate
 * bound, inclusive or strict exactly as dp_mpsk_rx_derive_m_out() reads it, so
 * every count the derivation returns passes and a count it could not have
 * returned for a larger `cap` still passes when it fits. It is NOT a
 * divisibility rule: `m_out` need not divide `sps`. MpskReceiver's create
 * asks it, and so do both DSSS receivers' configure_chain_raw(), so a
 * receiver's own derived `n` is always one its configure accepts (#2650;
 * the divisor check they carried was a survivor of the retired NDA-arm
 * `n`).
 *
 * @param cap    Upper bound from the caller's constraint: `sps` for the
 *               complex twin, `sps/2` for the real one.
 * @param m_out  Candidate terminal outputs per symbol.
 * @param strict Non-zero when the bound is strict (`m_out < cap`), the real
 *               twin's case.
 * @return 1 when @p m_out is valid, else 0 (a NaN @p cap is refused).
 */
JM_FORCEINLINE int
dp_mpsk_rx_m_out_ok (double cap, size_t m_out, int strict)
{
  if (!dp_ratesync_m_ok (m_out))
    return 0;
  return strict ? cap > (double)m_out : cap >= (double)m_out;
}

/** @brief Loop damping, derived: `1/sqrt(2)`, underdamped (1.0 is critical).
 *
 * A constant, not a computation — nothing in this receiver moves the optimal
 * damping, and both loops already share one value. It is a parameter only
 * because it was once thought to be one. */
#define DP_MPSK_RX_ZETA_DEFAULT 0.70710678118654752

/** @brief Matched-filter bank arms, derived: the measured saturation point.
 *
 * 64 against a shipped 1024 — a 16x bank for no measurable gain. The arms set
 * the fractional-timing resolution to 1/N of an output period, and the
 * measurement (design/mpsk.md §8) finds it saturating at 64 on RRC and inert
 * at every value on I&D. */
#define DP_MPSK_RX_NUM_PHASES_DEFAULT 64u

/** @brief AGC bandwidth ratio, derived: 20x slower than the slowest loop it
 * feeds. The RATIO is the part that is not negotiable (see the block above);
 * the value is `DP_MPSK_RX_AGC_BW_RATIO`, and it is a parameter only because
 * the right separation depends on how fast the channel's LEVEL moves against
 * its phase and timing. Zero asks for the default rather than being rejected.
 * */
#define DP_MPSK_RX_AGC_RATIO_DEFAULT DP_MPSK_RX_AGC_BW_RATIO

/** @brief Lock threshold, derived: `sigma_H0 * eta(Pfa)` at `Pfa = 5e-6`.
 *
 * `0.1132 * 4.4159 = 0.4999`, which is the 0.5 that shipped — so this row
 * changes no behaviour and is here because a number that was picked and a
 * number that was derived look identical until one of them has to move. The
 * limited statistic reads ~1.0 at lock for EVERY M (§4), so no per-M
 * correction is carried.
 *
 * ## It is sized against H0 alone, and that bounds where it means anything
 *
 * `sigma_H0 * eta(Pfa)` is a FALSE-ALARM threshold: it answers "how high must
 * the statistic be before noise alone rarely reaches it". The other half of a
 * detector's sizing — how often the statistic clears it when the receiver IS
 * locked — depends on Es/N0, and "reads ~1.0 at lock" carried no Es/N0 with
 * it until this block. Measured over the scored window, at the geometry the
 * standard battery uses (`docs/design/rx-test.md`; the duty cycles are in the
 * standard record, `dp_rx_result_t::lock_duty`):
 *
 * | Es/N0 (BPSK) |            | `locked` duty | statistic > 0 |
 * | ------------ | ---------- | ------------- | ------------- |
 * | 6.79 dB      | SER = 1e-3 | **100 %**     | 100 %         |
 * | +1 dB        |            | 69 %          | 100 %         |
 * | 0 dB         |            | **24 %**      | 100 %         |
 * | −3 dB        |            | 0.2 %         | 95 %          |
 *
 * At 0 dB the loops are tracking — the statistic is positive throughout, and
 * a concatenated link over that same record delivers **error-free frames**
 * (`docs/design/fec-receive.md` §8). What refuses is the threshold.
 *
 * **So this default is an UNCODED-link indicator.** A caller running below
 * its own SER = 1e-3 anchor — which is where forward error correction exists
 * to put you — must not gate on `dp_mpsk_receiver_get_locked()`. Pass a
 * threshold sized for the link, or gate on something that works there: frame
 * synchronization, or the node-sync statistic (`dp_node_sync_score`), which in
 * lock reads the channel symbol error rate directly.
 *
 * doppler#835 carries the measurement and the options; nothing here has
 * changed behaviour, because a threshold that moves silently is worse than
 * one whose scope is written down. */
#define DP_MPSK_RX_LOCK_THRESH_DEFAULT 0.4999

/* Carrier lock rule (see dp_mpsk_rx_loops_init's lock_thresh doc). Declare fast,
 * drop reluctantly: 8 straight above-threshold symbols declare lock, and 32
 * straight below the 0.8x drop threshold withdraw it. The asymmetry reflects
 * what the indicator is FOR — a caller sizing a measurement window wants the
 * declaration promptly, and wants a momentary dip in a noisy statistic not to
 * retract it. Nothing inside the receiver reads it: it steers no loop and
 * gates no output, so a wrong reading costs a caller its window and costs the
 * demodulator nothing. */
/** Carrier lock drop threshold as a fraction of the declare threshold. */
#define DP_MPSK_RX_LOCK_DOWN 0.8
/** Consecutive above-threshold symbols that declare carrier lock. */
#define DP_MPSK_RX_LOCK_N_UP 8u
/** Consecutive below-drop-threshold symbols that withdraw carrier lock. */
#define DP_MPSK_RX_LOCK_N_DOWN 32u



  /**
   * @brief Telemetry attachment for the receiver's own seven probes.
   *
   * The lock EMA, four carrier-loop probes and the recovered symbol's I and
   * Q; the timing loop's probes ride its own attachment inside
   * dp_ratesync_loop_t. Probe ids are valid only while `ctx` is non-NULL.
   */
  typedef struct
  {
    dp_tlm_t *ctx;         /**< NULL = detached                        */
    int32_t   id_lock;     /**< "<prefix>.lock"     — carrier lock EMA */
    int32_t   id_e;        /**< "<prefix>.car.e"    — carrier disc     */
    int32_t   id_freq;     /**< "<prefix>.car.freq" — integrator only  */
    int32_t   id_nco;      /**< "<prefix>.car.nco"  — the SUM that
                                actually drives the LO                */
    int32_t   id_locked;   /**< "<prefix>.car.locked" — lockdet flag   */
    /* The recovered symbol itself, as two scalars. A telemetry record
       carries one `float`, so a complex value cannot be one probe; pairing
       them by the sample index the format already stamps is the only way to
       put the OUTPUT in a capture beside the loop state that produced it.
       Without these a filed capture shows every internal and not the thing
       they exist to produce -- no constellation, and no EVM or error rate
       recomputable from the evidence (doppler#846). */
    int32_t id_sym_i; /**< "<prefix>.sym.i" — recovered symbol, real  */
    int32_t id_sym_q; /**< "<prefix>.sym.q" — recovered symbol, imag  */
    /** A composer's own probes on the symbol, -1 without one: the carrier
     *  lock's flag, its ratio, and that ratio's two sums. It registers them
     *  after the attach. */
    int32_t id_block[4];
    dp_tlm_event_t symbol; /**< A symbol came out: both loops' enable. */
  } dp_mpsk_rx_tlm_t;

  /**
   * @brief The receiver's loops: timing, carrier, demapper.
   */
  typedef struct
  {
    dp_ratesync_loop_t timing; /**< the shared timing loop -> rate_ctrl.    */

    /* ── carrier loop ────────────────────────────────────────────────── */
    dp_loop_filter_state_t car_lf;  /**< 2nd-order carrier PI loop.          */
    double freq_ctrl;   /**< carrier command now applied, cycles/sample at
                             the LO's own rate.                           */
    double freq_scale;  /**< loop-filter output -> freq_ctrl; rad/symbol
                             to cycles per LO sample, set once at init.   */
    double car_error;   /**< last carrier phase discriminator (stress).   */
    double lock;        /**< EMA of the carrier lock signal.              */
    dp_lockdet_state_t car_lock;   /**< de-chattered binary carrier lock.    */
    uint32_t blk_len;   /**< block lock: symbols a block; 0 = the EMA.
                             Set once by the owner's create().             */
    uint32_t blk_n;     /**< symbols in the current block.                */
    double   blk_num;   /**< sum of I^2 - Q^2 in it.                      */
    double   blk_den;   /**< sum of I^2 + Q^2 in it.                      */

    /* ── config (restored by the owner's create(), never packed) ─────── */
    int    m;          /**< constellation order M (2, 4, 8).             */
    double sps;        /**< samples per symbol at the receiver's input.  */
    double lo_sps;     /**< samples per symbol at the LO's own rate.     */
    size_t m_out;      /**< terminal outputs per symbol.                 */
    double bn_carrier; /**< carrier loop noise bandwidth (per symbol).   */
    double bn_agc_ratio; /**< AGC bandwidth as a fraction of the slowest
                              loop; see dp_mpsk_rx_agc_bn().                 */
    double zeta;       /**< damping factor for both loops.               */

    /* ── carrier lock indicator ──────────────────────────────────────── */
    size_t  sym_count; /**< symbols emitted; also dates `lock_time`.     */
    int64_t lock_time; /**< sym_count when carrier lock was first
                            declared, or -1 if never. Running state.     */

    /* ── demapper ────────────────────────────────────────────────────── */
    int           differential;  /**< bits(): differential demap.        */
    int           have_prev_idx; /**< differential: prev_idx valid.      */
    unsigned      prev_idx;      /**< differential: prev sliced index.   */
    float _Complex sym_rot;       /**< exp(j*phi0): NDA grid -> slicer.   */

    dp_mpsk_rx_tlm_t tlm; /**< live attachment; zeroed in state blobs.      */
  } dp_mpsk_rx_loops_t;

  /* ------------------------------------------------------------------
   * Lifecycle
   * ------------------------------------------------------------------ */

  /**
   * @brief Initialise the loops in place (no allocation).
   *
   * @param l             Loops to initialise. Must be non-NULL.
   * @param m             Constellation order M (2, 4, 8).
   * @param sps           Samples per symbol at the receiver's input.
   * @param lo_sps        Samples per symbol at the LO's own rate: `sps` for a
   *                      complex front end, `sps/2` for a real one, whose
   *                      halfband decimates before the LO.
   * @param m_out         Terminal outputs per symbol (even, >= 2).
   * @param bn_carrier    Carrier loop noise bandwidth, per symbol.
   * @param zeta          Damping factor for both loops.
   * @param bn_timing     Timing loop noise bandwidth, per symbol.
   * @param ted           A DP_RATESYNC_TED_* detector.
   * @param lock_thresh   Declare threshold for the carrier lock indicator,
   *                      on the lock EMA; the drop threshold sits at
   *                      DP_MPSK_RX_LOCK_DOWN x it, and both directions are
   *                      verify-counted. The EMA's
   *                      H0 sd is DP_CARRIER_NDA_LOCK_NORM_SD (0.1132) for
   *                      every M, so this divided by that is the threshold in
   *                      noise sigmas and its per-look Pfa is Q(that) — 0.5 is
   *                      4.42 sigma, Pfa 5e-6. See carrier_nda_core.h.
   * @param differential  bits(): differential (rotation-invariant) demap.
   * @param bn_agc_ratio  Scales the front end's AGC off the SLOWEST of the
   *                      loops that are on; must be in (0, 1). See
   *                      dp_mpsk_rx_agc_bn().
   */
  void dp_mpsk_rx_loops_init (dp_mpsk_rx_loops_t *l, int m, double sps,
                           double lo_sps, size_t m_out, double bn_carrier,
                           double zeta, double bn_timing, double bn_agc_ratio,
                           int ted, double lock_thresh, int differential);

  /**
   * @brief How many times per symbol the carrier loop updates.
   *
   * Always 1: the discriminator reads the on-time strobe, one output per
   * symbol. It is the loop filter's update rate, which
   * dp_mpsk_rx_config_carrier() sizes the filter against.
   *
   * @param l  Loops (unused).
   * @return 1.0 carrier-loop updates per symbol.
   */
  JM_FORCEINLINE double
  dp_mpsk_rx_updates_per_symbol (const dp_mpsk_rx_loops_t *l)
  {
    (void)l;
    /* The discriminator reads the on-time strobe, which is one output per
       symbol, so the carrier loop updates once per symbol. Kept as a function
       rather than folded into the caller because it is the quantity
       dp_mpsk_rx_config_carrier() sizes the loop filter against, and naming it
       is what makes that sizing legible. */
    return 1.0;
  }

  /**
   * @brief Size the carrier loop filter for its update rate.
   *
   * Called once, by dp_mpsk_rx_loops_init(). Designs the loop filter from
   * `bn_carrier` (normalized to the symbol rate) and `zeta` at
   * dp_mpsk_rx_updates_per_symbol() updates per symbol, and sets `freq_scale`,
   * which turns the filter's phase command into cycles per LO sample.
   *
   * @param l  Loops whose `bn_carrier`, `zeta` and `lo_sps` are already set.
   *           Must be non-NULL.
   */
  void dp_mpsk_rx_config_carrier (dp_mpsk_rx_loops_t *l);

  /** @brief Re-seed both loops to their post-init state; keep configuration.
   *  @param l  Must be non-NULL. */
  void dp_mpsk_rx_loops_reset (dp_mpsk_rx_loops_t *l);

  /** @brief Start the carrier lock again: no statistic, no block, unlocked.
   *  @param l  Must be non-NULL. */
  void dp_mpsk_rx_lock_reset (dp_mpsk_rx_loops_t *l);

  /** @brief Tracked carrier offset in cycles/sample at the LO's rate — the
   *  loop's own estimate, excluding the front end's configured centre.
   *
   *  The carrier loop filter's integrator scaled by `freq_scale`; the
   *  proportional term is excluded. Positive means the carrier sits above
   *  the centre the LO is tuned to. 0.0 after init and reset.
   *  @param l  Loops. Must be non-NULL.
   *  @return Tracked offset, cycles/sample at the LO's rate. */
  double dp_mpsk_rx_freq_est (const dp_mpsk_rx_loops_t *l);

  /** @brief Overwrite the tracked carrier offset (cycles/sample at the LO's
   *  rate) so the next output de-rotates by exactly @p val.
   *
   *  Rewrites the loop filter's integrator to `val / freq_scale` (0 when
   *  `freq_scale` is not positive) and the applied command to `-val`.
   *  @param l    Loops. Must be non-NULL.
   *  @param val  New offset, cycles/sample at the LO's rate. */
  void dp_mpsk_rx_set_freq_est (dp_mpsk_rx_loops_t *l, double val);

  /* ------------------------------------------------------------------
   * Execute
   * ------------------------------------------------------------------ */

  /**
   * @brief Filter a carrier phase error and update `freq_ctrl`.
   *
   * **The negation is load-bearing.** A DDC mixes with its LO directly
   * (`x * dp_lo_step_ctrl(...)`), where carrier_nda's older loop mixed with
   * the conjugate (`x * conjf(dp_lo_step_ctrl(...))`), so the same physical
   * de-rotation is the opposite sign on this port. Without it the loop is
   * positive feedback and the M-th-power S-curve's stable and unstable
   * equilibria swap: the receiver locks *hard* onto the half-way grid, timing
   * and symbol count look perfect, and the only tell is the carrier lock
   * metric sitting at a steady **negative** value (-0.48 for QPSK, where +0.62
   * is a real lock) while every symbol lands on a decision boundary.
   *
   * @param l   Loops. Must be non-NULL. Writes `car_error` and `freq_ctrl`.
   * @param pe  Carrier phase error from the discriminator, radians.
   */
  JM_FORCEINLINE JM_HOT void
  dp_mpsk_rx_steer (dp_mpsk_rx_loops_t *l, double pe)
  {
    l->car_error = pe;
    /* The discriminator's slope (2 at lock, every M) divided out where
       carrier_nda divides it, so bn_carrier is the closed loop's (#3224). */
    l->freq_ctrl = -dp_loop_filter_step (&l->car_lf, dp_carrier_nda_loop_error (pe))
                   * l->freq_scale;
  }

  /**
   * @brief Run the NDA discriminator on one on-time strobe.
   *
   * Computes the M-th-power phase error and lock statistic, updates the lock
   * EMA and its indicator, and steers the carrier loop. There is no AGC here:
   * the discriminator divides out `|z|^M`, so it is amplitude-blind.
   *
   * The discriminator, its lock EMA and the steer all run on every sample it
   * is handed, from the first strobe to the last. Nothing gates them: `lock`
   * is an indicator the caller reads, not an input the loop obeys.
   *
   * @param l        Loops.
   * @param z        The on-time strobe.
   */
#ifndef __cplusplus
  /* C only: calls dp_carrier_nda_disc(), which is C only (dp_complex.h, "From
     C++"). A C++ caller uses dp_mpsk_receiver_steps(). */
  JM_FORCEINLINE JM_HOT void
  dp_mpsk_rx_disc (dp_mpsk_rx_loops_t *l, float _Complex z)
  {
    /* No AGC here, and none is wanted: dp_carrier_nda_disc() normalises by its
       own |z|^M, so the discriminator is amplitude-blind on both outputs.
       The receiver's one AGC lives in the front-end cascade, where it serves
       the signal path rather than a detector. */
    double pe, lk;
    dp_carrier_nda_disc (z, l->m, &pe, &lk);
    int looked = 1;
    if (l->blk_len) /* one decision a block, on the ratio of sums */
      looked = dp_carrier_nda_block_step (z, l->blk_len, &l->blk_n,
                                          &l->blk_num, &l->blk_den, &l->lock);
    else
      l->lock += DP_CARRIER_NDA_LOCK_ALPHA * (lk - l->lock);
    /* First declaration dates `lock_time`, and only the first: a drop and
       re-acquire does not restamp it, because the question a caller is
       asking is "how long did this receiver take to lock", not "when did it
       last hold". Reset clears it back to -1. */
    if (looked && dp_lockdet_step (&l->car_lock, l->lock) && l->lock_time < 0)
      l->lock_time = (int64_t)l->sym_count;
    dp_mpsk_rx_steer (l, pe);
  }
#endif /* !__cplusplus */


  /**
   * @brief Fold one terminal-stage output into both loops.
   *
   * The receiver's whole per-output body, shared verbatim by the complex- and
   * real-input types. On an on-time strobe it writes the recovered symbol and
   * returns 1.
   *
   * @param l    Loops. Must be non-NULL.
   * @param y    One matched-filtered output from the front end.
   * @param sym  Receives the recovered symbol when the return is 1.
   * @param ted  A DP_RATESYNC_TED_* detector — pass a literal for
   *             a specialised (branch-free) instantiation.
   * @return 1 if this output was an on-time strobe, 0 otherwise.
   */
#ifndef __cplusplus
  /* C only: calls dp_ratesync_loop_take_output() and dp_mpsk_rx_disc(), which
     are C only (dp_complex.h, "From C++"). A C++ caller uses
     dp_mpsk_receiver_steps(). */
  JM_FORCEINLINE JM_HOT int
  dp_mpsk_rx_take_output (dp_mpsk_rx_loops_t *l, float _Complex y, float _Complex *sym,
                       int ted)
  {
    float _Complex on;
    if (!dp_ratesync_loop_take_output (&l->timing, y, &on, ted))
      return 0;

    /* The carrier discriminator sees the ON-TIME STROBE and nothing else.
       The OTHER terminal outputs sit between symbols, where the matched
       filter is averaging two different ones, so they are not constellation
       points at all; their M-th power is ISI, not carrier phase. Feeding them
       in costs nothing visible at QPSK (the loop averages through it) and is
       fatal at 8PSK, whose decision margin is +-pi/8: measured 0.85 symbol
       error rate, i.e. chance, against 0 on the strobe alone. */

    /* The discriminator reads the ON-TIME STROBE: the cleanest input there
       is, and the only node already matched to the signal. It acts on every
       strobe from the first, locked or not.

       It depends on symbol timing, and that costs nothing where it would
       matter most. A carrier with its modulation off is SAMPLING-PHASE
       INVARIANT -- every sample is the same constellation point -- so the
       M-th-power discriminator does not care which phase the timing loop
       nominated, which is why NDA is the implicit answer when there is no
       data to be aided by (docs/design/mpsk.md §3.3).

       An earlier revision gated the steer and the AGC seed on the timing
       loop's lock detector, on the grounds that a pre-lock strobe
       is an arbitrary phase of the pulse and its M-th power is nothing in
       particular. The reasoning is sound and the transient is real (measured
       QPSK, sps = 8, Es/N0 20 dB, 5 seeds: the timing loop declares at symbol
       185 on average, range 132-265, and across that window the carrier lock
       statistic swings between -0.947 and +0.888 where a settled lock reads
       +0.906 — a statistic ranging over nearly its whole span, sign included,
       is proof the input is not a constellation). But the gate was
       measured and it does not buy what it was supposed to: across a 24-cell
       sweep it changed exactly one cell, and the reason it looked helpful was
       that it made carrier acquisition easier to MEASURE, not easier to
       achieve — with the steer frozen until timing declares, the carrier's
       transient starts from a known instant.

       Gating the steer on the timing loop hid that behind a coupling the
       caller could neither see nor override, for one cell of a 24-cell
       sweep. */
    dp_mpsk_rx_disc (l, on);

    /* The NDA loop's stable points are the 0-grid (z^m = +1), but the QPSK
       constellation sits on the pi/4-offset grid, so a raw strobe would land
       every symbol on a decision boundary. Rotating the SYMBOL rather than the
       matched filter's input is both correct and cheaper: the matched filter's
       taps are real, so a rotation commutes through it, and this way it costs
       one multiply per symbol instead of one per input sample — while the
       discriminator above still sees the unrotated stream it locks. */
    float _Complex y_rot = on * l->sym_rot;

    l->sym_count++;
    *sym = y_rot;
    return 1;
  }
#endif /* !__cplusplus */

  /**
   * @brief Fold one front end's burst of outputs into both loops.
   *
   * The whole per-sample body below the front end, and the reason the receiver
   * is one object with two `step` entry points rather than two types: a
   * complex DDC and a real DDCR differ in what they hand over, and in nothing
   * they hand it to. Both entry points reduce to this call, so "the loops
   * behave identically regardless of front end" is a property of one function
   * rather than a claim about two copies of one.
   *
   * @param l      Loops. Must be non-NULL.
   * @param ys     The terminal-stage outputs the front end just produced.
   * @param n      How many.
   * @param y_out  Receives the recovered symbol when the return is 1.
   * @param ted    A DP_RATESYNC_TED_* detector — pass a literal
   *               for a specialised (branch-free) instantiation.
   * @param pos    NULL, or each output's place, parallel to @p ys (the
   *               strobe-time probe's, doppler#3177). Pass NULL as a literal
   *               and the bookkeeping folds away.
   * @param pos_out  With @p pos: receives the emitted symbol's `pos[oi]`.
   * @return 1 if a symbol was emitted (into @p y_out), 0 otherwise.
   */
#ifndef __cplusplus
  /* C only: calls dp_mpsk_rx_take_output(), which is C only (dp_complex.h,
     "From C++"). A C++ caller uses dp_mpsk_receiver_steps(). */
  JM_FORCEINLINE JM_HOT int
  dp_mpsk_rx_fold (dp_mpsk_rx_loops_t *l, const float _Complex *ys, size_t n,
                float _Complex *y_out, int ted, const double *pos,
                double *pos_out)
  {
    int emitted = 0;
    for (size_t oi = 0; oi < n; oi++)
      {
        const int took = dp_mpsk_rx_take_output (l, ys[oi], y_out, ted);
        if (pos && took)
          *pos_out = pos[oi];
        emitted |= took;
      }
    return emitted;
  }
#endif /* !__cplusplus */

  /** @brief Slice one recovered symbol to its log2(M) hard bits (LSB-first).
   *
   *  Coherent mode emits the slicer's Gray label. Differential mode emits
   *  the Gray code of the index difference from the previous symbol (the
   *  first symbol after reset is differenced against index 0) and updates
   *  `prev_idx`.
   *  @param l     Loops. Must be non-NULL; `prev_idx` is updated in
   *               differential mode.
   *  @param y     Recovered (rotated) symbol, as emitted by
   *               dp_mpsk_rx_take_output().
   *  @param bits  Receives log2(M) bytes, each 0 or 1, LSB first; room for
   *               3 is always enough.
   *  @return The bit count written to @p bits: 1, 2 or 3. */
  int dp_mpsk_rx_symbol_to_bits (dp_mpsk_rx_loops_t *l, float _Complex y,
                              uint8_t *bits);

  /* ------------------------------------------------------------------
   * Telemetry
   * ------------------------------------------------------------------ */

  /** Probes of both loops: the columns of a symbol's row, this loop set's
   *  seven, then the timing loop's, then a composer's four. */
#define DP_MPSK_RX_TLM_COLS (7 + DP_RATESYNC_TLM_COLS + 4)

  /** @brief The telemetry row of the symbol just recovered, both loops'.
   *
   *  What a kernel leaves of a symbol: the fields as the loops hold them, a
   *  column for each probe in the order of dp_mpsk_rx_tlm_cols(), which names
   *  and converts them after the kernel.
   *  @param l  Must be non-NULL.
   *  @param y  The symbol, for "<prefix>.sym.i/.q".
   *  @param v  Receives ::DP_MPSK_RX_TLM_COLS values.
   *
   *  @note C only: the body calls crealf() and cimagf(), which C++ does not
   *    have (dp_complex.h, "From C++"). C++ uses dp_mpsk_rx_tlm_flush(). */
#ifndef __cplusplus
  JM_FORCEINLINE void
  dp_mpsk_rx_tlm_row (const dp_mpsk_rx_loops_t *l, float _Complex y, double *v)
  {
    v[0] = l->lock;
    v[1] = l->car_error;
    v[2] = l->car_lf.integ;
    v[3] = l->freq_ctrl;
    v[4] = l->car_lock.locked;
    v[5] = crealf (y);
    v[6] = cimagf (y);
    dp_ratesync_loop_tlm_row (&l->timing, v + 7);
    v += 7 + DP_RATESYNC_TLM_COLS;
    v[0] = l->car_lock.locked;
    v[1] = l->lock;
    v[2] = l->blk_num;
    v[3] = l->blk_den;
  }
#endif /* !__cplusplus */

  /** @brief Name the columns dp_mpsk_rx_tlm_row() left and convert them to
   *         the probes' units, in place.
   *  @param l       Must be non-NULL.
   *  @param id      Receives the probe id of each column.
   *  @param v       The first row's first column of these loops.
   *  @param stride  Values from one row to the next.
   *  @param n       Rows. */
  void dp_mpsk_rx_tlm_cols (const dp_mpsk_rx_loops_t *l, int32_t *id,
                            double *v, size_t stride, size_t n);

  /** @brief Report the symbol just recovered, both loops': a block of one
   *         event.
   *
   *  For a caller that steps the loops itself, once a symbol. On an enable
   *  of its own the event is on the first sample of the last
   *  dp_tlm_event_take().
   *  @param l  Must be non-NULL; detached, this does nothing.
   *  @param y  The symbol, emitted as "<prefix>.sym.i/.q". */
  void dp_mpsk_rx_tlm_flush (const dp_mpsk_rx_loops_t *l, float _Complex y);

  /** @brief Attach (or detach) telemetry across both loops; see
   *  dp_mpsk_receiver_set_telemetry(), which forwards here.
   *
   *  Registers seven probes under @p prefix and the timing loop's under
   *  "<prefix>.sync". Every name is built before anything registers.
   *  @param l       Loops. Must be non-NULL.
   *  @param tlm     Telemetry context (borrowed; must outlive the
   *                 attachment), or NULL to detach both loops.
   *  @param prefix  Probe-name prefix; NULL means "rx".
   *  @param decim   Emit every decim-th symbol; >= 1.
   *  @return DP_OK, or DP_ERR_INVALID when a name is too long or the probe
   *          table is full (nothing is left attached). */
  int dp_mpsk_rx_set_telemetry (dp_mpsk_rx_loops_t *l, dp_tlm_t *tlm,
                             const char *prefix, uint32_t decim);

  /** @brief dp_mpsk_rx_set_telemetry() on an enable of the owner's; see
   *  dp_mpsk_receiver_set_telemetry_on(), which forwards here.
   *  @param l       As there.
   *  @param tlm     As there.
   *  @param prefix  As there.
   *  @param decim   As there.
   *  @param enable  The owner's enable, 0 for the block's, or DP_TLM_OWN.
   *  @return As there. */
  int dp_mpsk_rx_set_telemetry_on (dp_mpsk_rx_loops_t *l, dp_tlm_t *tlm,
                                   const char *prefix, uint32_t decim,
                                   int enable);

/* ── Serializable state — the loops alone (nested by every owner) ──────────
 * Envelope, the carrier/demapper running scalars, then the timing
 * loop's and the carrier loop filter's self-validating sub-blobs. Config is
 * restored by the owner's create(). */
/** State-blob envelope magic for the loops ("MRXL"). */
#define DP_MPSK_RX_LOOPS_STATE_MAGIC DP_FOURCC ('M', 'R', 'X', 'L')
/* v3: `agc_seeded` became a COUNTER (the AGC seed averages
 * MPSK_RX_AGC_SEED_SAMPS samples instead of taking one), so the flags word
 * carries it in bits 8..15 where v2 held a single "seeded" bit. The blob's
 * SIZE is unchanged — the counter reuses spare bits of an existing u64 — so
 * only the version distinguishes them, and it must, since a v2 blob's bit 2
 * read as a count would resume a seeded receiver mid-seeding and corrupt its
 * gain. Rejected rather than reinterpreted, per the envelope rule.
 * v4: the seed's running mean (`agc_seed_pwr`) is packed. v3 accumulated it
 * in `car_agc.p_avg`, which is the DETECTOR's average of OUTPUT power — so
 * the loop filter was handed an error equal to the whole seeded gain and
 * integrated it (measured: 13.4 dB of further excursion on a 4x-hot input).
 * The mean now has its own field, p_avg is seeded to the reference, and the
 * blob grows by one double.
 * v5: the carrier AGC is GONE -- dp_carrier_nda_disc() normalises by its own
 * |z|^M, so the receiver has exactly one AGC and it lives in the front-end
 * cascade. The blob loses that AGC's sub-blob and both seed scalars.
 * v6: the Costas ARM is gone (gh-768) -- there is no free-running boxcar to
 * pack, so the blob loses that child entirely. It also gains `lock_time`, the
 * symbol at which carrier lock was first declared, which is running state and
 * so has to survive a hand-off. Two shape changes at once, one version.
 * v7: the acquisition/tracking handover is gone (doppler#877) -- the blob
 * loses that lock detector's `cnt`/`locked` pair and the `tracking` bit of
 * the flags word, so `have_prev_idx` moves down to bit 0. The surviving
 * `car_lock` detector is an indicator, not a discriminator switch. */
/** State-blob layout version for the loops. */
#define DP_MPSK_RX_LOOPS_STATE_VERSION 10u /* v10: the timing loop's settle test (#4098); v9: the block lock (#4040); v8: LockDet's stated rates (#4046) */

  /** @brief Bytes dp_mpsk_rx_loops_get_state() writes.
   *  @param l  Loops. Must be non-NULL.
   *  @return Envelope + running scalars + timing-loop child + carrier
   *          loop-filter child, in bytes. */
  size_t dp_mpsk_rx_loops_state_bytes (const dp_mpsk_rx_loops_t *l);
  /** @brief Serialize the loops' mutable state into @p blob.
   *  @param l     Loops. Must be non-NULL.
   *  @param blob  Destination, at least dp_mpsk_rx_loops_state_bytes()
   *               bytes, caller-owned. */
  void dp_mpsk_rx_loops_get_state (const dp_mpsk_rx_loops_t *l, void *blob);
  /** @brief Restore the loops' mutable state from @p blob.
   *
   *  Validates the outer envelope, restores the timing-loop child, then the
   *  carrier loop-filter child, and only then commits the loops' own
   *  scalars.
   *  @param l     Loops. Must be non-NULL.
   *  @param blob  Source blob from dp_mpsk_rx_loops_get_state().
   *  @return DP_OK, or DP_ERR_INVALID if any envelope rejects. A rejection
   *          by the carrier loop-filter child leaves the timing loop
   *          already restored. */
  int dp_mpsk_rx_loops_set_state (dp_mpsk_rx_loops_t *l, const void *blob);

#ifdef __cplusplus
}
#endif

#endif /* DP_MPSK_RX_LOOPS_H */
