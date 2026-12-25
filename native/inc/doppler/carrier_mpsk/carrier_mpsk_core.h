/**
 * @file carrier_mpsk_core.h
 * @brief M-PSK carrier-tracking loop (integer-NCO de-rotation + decision PLL).
 *
 * The M-ary generalization of the Costas loop (costas_core.h): per sample it
 * de-rotates the input with the integer-phase `lo` NCO (carrier wipe-off); every
 * `tsamps` samples it dumps the coherent integrate-and-dump prompt, runs a
 * **decision-directed M-PSK** phase discriminator, filters the error through an
 * embedded 2nd-order @ref dp_loop_filter_state_t, and steers the NCO frequency +
 * phase. It tracks a small *residual* carrier (bulk Doppler is removed upstream
 * by acquisition); the steering NCO is `lo`, so the phase is bounded and exactly
 * reproducible.
 *
 * The discriminator slices the prompt to the nearest constellation point
 * `ahat = dp_mpsk_slice(P, m)` and uses `e = Im(P * conj(ahat)) / |P|`
 * (= sin of the phase error near lock). At @p m = 2 this reduces *exactly* to
 * the BPSK Costas discriminator. An optional decision-directed cross-product
 * **FLL assist** (`bn_fll > 0`) widens the frequency pull-in.
 *
 * The loop locks to one of @p m phases — an **M-fold ambiguity** on absolute
 * phase. Resolve it downstream with differential demapping (mpsk_diff_demap) or
 * a sync word; this loop only recovers the carrier and emits the prompts.
 *
 * The block API (dp_carrier_mpsk_steps) is the Python face; the JM_FORCEINLINE
 * dp_carrier_mpsk_wipeoff()/dp_carrier_mpsk_update() are the C composition API
 * a receiver inlines into its own sample loop.
 *
 * @code
 * // QPSK carrier loop, 64 samples/symbol, FLL-assisted
 * dp_carrier_mpsk_state_t *c = dp_carrier_mpsk_create(0.05, 0.707, 0.0, 64, 0.01, 4);
 * float _Complex sym[16];
 * size_t k = dp_carrier_mpsk_steps(c, rx, rx_len, sym, 16);
 * double f = c->nco.norm_freq;                 // tracked residual carrier
 * dp_carrier_mpsk_destroy(c);
 * @endcode
 */
#ifndef DP_CARRIER_MPSK_CORE_H
#define DP_CARRIER_MPSK_CORE_H

#include "doppler/clib_common.h"
#include "doppler/dp_state.h"
#include "doppler/jm_perf.h"
#include "doppler/lo/lo_core.h"
#include "doppler/loop_filter/loop_filter_core.h"
#include "doppler/mpsk/mpsk_core.h"
#include <math.h>
#ifdef __cplusplus
extern "C" {
#endif

/** @brief Guard added to |P| in the discriminator so a zero prompt cannot
 *         divide by zero (not tunable). */
#define DP_CARRIER_MPSK_EPS 1e-12f
/** @brief Per-symbol EMA weight of the decision-aligned lock metric
 *         (status diagnostic; ~10-symbol time constant). */
#define DP_CARRIER_MPSK_LOCK_ALPHA 0.1

/**
 * @brief M-PSK carrier loop state.
 *
 * Allocate with dp_carrier_mpsk_create(), or embed by value and
 * dp_carrier_mpsk_init(). The carrier NCO (`nco`) and PI loop (`lf`) are public
 * sub-components so the inline composition helpers can drive them; treat the
 * integrate-and-dump and diagnostic fields as internal.
 */
typedef struct {
    dp_lo_state_t nco;          /**< integer carrier NCO (uint32 phase).      */
    dp_loop_filter_state_t lf;  /**< 2nd-order carrier PI loop (PLL).         */
    size_t tsamps;           /**< samples per symbol (integrate-and-dump). */
    double seed_norm_freq;   /**< create-time carrier freq, for reset.     */
    double bn;               /**< PLL loop noise bandwidth (retained).     */
    double zeta;             /**< damping factor (retained).               */
    double bn_fll;           /**< FLL-assist bandwidth (0 = pure PLL).     */
    double k_fll;            /**< derived FLL gain (per-symbol freq pull).  */
    int m;                   /**< constellation order M (2, 4, 8).         */
    float _Complex acc;       /**< running coherent I&D accumulator.        */
    size_t acc_n;            /**< samples accumulated into `acc`.          */
    float _Complex prev;      /**< previous *data-wiped* prompt (FLL cross). */
    double prev_abs;         /**< |previous prompt| (FLL normalization).   */
    int have_prev;           /**< prev valid (skip FLL on the 1st symbol). */
    double lock_metric;      /**< EMA of Re(P conj a)/|P| (1 = locked).    */
    double last_error;       /**< last PLL discriminator (loop stress).    */
} dp_carrier_mpsk_state_t;

/**
 * @brief Initialise an M-PSK carrier loop in place (no allocation).
 *
 * Seeds the NCO at @p init_norm_freq and the loop integrator to the matching
 * per-symbol frequency so de-rotation is correct from the first sample.
 *
 * @param s               State to initialise.  Must be non-NULL.
 * @param bn              Loop noise bandwidth, normalised to the symbol rate.
 * @param zeta            Damping factor (1.0 = critical; 0.707 usual).
 * @param init_norm_freq  Seed carrier frequency, cycles/sample.
 * @param tsamps          Samples per symbol (the integrate-and-dump period);
 *                        0 is taken as 1.
 * @param bn_fll          FLL-assist bandwidth (0 = pure PLL).
 * @param m               Constellation order M (2, 4, 8); not validated
 *                        here.
 *
 * Unguarded, as the by-value path: the caller checks (bn, zeta) with
 * dp_loop_filter_params_ok() first. Outside it the loop's gains go NaN
 * (doppler#2103).
 */
void dp_carrier_mpsk_init(dp_carrier_mpsk_state_t *s, double bn, double zeta,
                       double init_norm_freq, size_t tsamps, double bn_fll,
                       int m);

/**
 * @brief Per-sample carrier wipe-off: de-rotate @p x by the NCO, advance it.
 *
 * `x * conj(dp_lo_step(nco))` — strips the (tracked) carrier ahead of the
 * matched-filter integrate-and-dump.  Inline, zero call overhead.
 *
 * @param s  Carrier loop state.  Must be non-NULL.
 * @param x  One input sample.
 * @return The de-rotated sample to feed the integrator.
 */
#ifndef __cplusplus
/* C only: the body uses the C99 complex library, which C++ does not have
   (dp_complex.h, "From C++"). A C++ caller uses dp_carrier_mpsk_steps(). */
JM_FORCEINLINE JM_HOT float _Complex
dp_carrier_mpsk_wipeoff(dp_carrier_mpsk_state_t *s, float _Complex x)
{
    return x * conjf(dp_lo_step(&s->nco));
}
#endif /* !__cplusplus */

/**
 * @brief Per-symbol carrier update: decision discriminator -> loop -> NCO.
 *
 * Slices the prompt @p P to the nearest M-PSK point `ahat`, forms the
 * decision-directed phase error `e = Im(P conj(ahat)) / |P|`, optionally runs a
 * decision-directed cross-product FLL on the data-wiped prompts, filters, and
 * steers the NCO frequency + a proportional phase nudge.  Updates the lock
 * metric (decision-aligned `Re(P conj(ahat))/|P|`) and last_error.  Inline.
 *
 * @param s  Carrier loop state.  Must be non-NULL.
 * @param P  The dumped integrate-and-dump prompt for this symbol.
 */
#ifndef __cplusplus
/* C only: the body uses the C99 complex library, which C++ does not have
   (dp_complex.h, "From C++"). A C++ caller uses dp_carrier_mpsk_steps(). */
JM_FORCEINLINE JM_HOT void
dp_carrier_mpsk_update(dp_carrier_mpsk_state_t *s, float _Complex P)
{
    float _Complex ahat;
    dp_mpsk_slice(P, s->m, &ahat);          /* nearest unit constellation point */
    float _Complex d = P * conjf(ahat);   /* data-wiped prompt (carrier only) */
    double aP = (double)cabsf(P) + DP_CARRIER_MPSK_EPS;
    double e = (double)cimagf(d) / aP;   /* sin(phase error) near lock */
    s->last_error = e;
    /* FLL assist: a cross-product frequency discriminator on the data-wiped
     * prompts has a far wider linear range than the phase discriminator, so it
     * pulls the frequency integrator onto a large/moving residual the bare PLL
     * cannot. Wiping by the decision conj(ahat) removes the M-PSK data phase,
     * so a symbol change between symbols does not corrupt the cross product. */
    if (s->k_fll > 0.0 && s->have_prev)
    {
        /* Im(conj(prev) * d): the carrier rotation between the two prompts. */
        float cross = crealf(s->prev) * cimagf(d) - cimagf(s->prev) * crealf(d);
        double freq_err = (double)cross / (aP * s->prev_abs);
        s->lf.integ += s->k_fll * freq_err;
    }
    s->prev = d;
    s->prev_abs = aP;
    s->have_prev = 1;
    dp_loop_filter_step(&s->lf, e);
    /* per-symbol freq estimate (rad/symbol) -> rad/sample -> cycles/sample */
    double car_w = s->lf.integ / (double)s->tsamps;
    dp_lo_set_norm_freq(&s->nco, car_w / (2.0 * M_PI));
    /* proportional phase nudge: kp*e radians -> cycles -> uint32 phase
     * delta, via the one shared primitive (a bare truncating cast here
     * is UB on a negative value -- see dp_nco_norm_freq_to_inc()'s own doc).
     * */
    s->nco.phase += dp_nco_norm_phase_to_word ((s->lf.kp * e) / (2.0 * M_PI));
    /* lock metric: Re(P conj(ahat))/|P| EMA (1 = phase-locked, ~0 = no carrier) */
    double inst = (double)crealf(d) / aP;
    s->lock_metric += DP_CARRIER_MPSK_LOCK_ALPHA * (inst - s->lock_metric);
}
#endif /* !__cplusplus */

/**
 * @brief Create an M-PSK carrier loop instance.
 *
 * @param bn              Loop noise bandwidth (default 0.05), of the
 *                        closed loop given a unit-slope detector (see
 *                        LoopFilter). The detector's slope is 1 per radian
 *                        at every signal level and falls below 1 as the SNR
 *                        per symbol falls (about 0.6 at 0 dB for BPSK, and
 *                        near 0 at 6 dB for 8-PSK), so the delivered loop is
 *                        narrower at low SNR.
 * @param zeta            Damping factor (default 0.707).
 * @param init_norm_freq  Seed carrier frequency, cycles/sample (default 0.0).
 * @param tsamps          Samples per symbol (default 64); 0 is refused.
 * @param bn_fll          FLL-assist bandwidth (default 0.0 = pure PLL).
 * @param m               Constellation order M, 2/4/8 (default 4 = QPSK).
 * @return Heap-allocated state, or NULL if @p m is not 2, 4 or 8, if
 *         @p tsamps is 0, if (bn, zeta) fails dp_loop_filter_params_ok(),
 *         if @p bn_fll fails dp_loop_filter_fll_bn_ok(), or on allocation
 *         failure.
 * @note Caller must call dp_carrier_mpsk_destroy() when done.
 */
dp_carrier_mpsk_state_t *dp_carrier_mpsk_create(double bn, double zeta, double init_norm_freq, size_t tsamps, double bn_fll, int m);

/**
 * @brief Destroy an M-PSK carrier loop instance and release all memory.
 * @param state  May be NULL.
 */
void dp_carrier_mpsk_destroy(dp_carrier_mpsk_state_t *state);

/**
 * @brief Re-seed the loop to its create-time frequency/phase; keep config.
 *
 * Returns the NCO to the seed carrier passed at construction, zeroes the
 * integrate-and-dump accumulator, the FLL history, and the lock/error
 * diagnostics, and re-primes the loop integrator to the matching per-symbol
 * frequency — the exact state a fresh dp_carrier_mpsk_create() leaves. The tuning
 * (bn, zeta, bn_fll, tsamps, m) is untouched. Call it at a capture boundary so
 * a lock reached on one segment does not bias an unrelated next one.
 *
 * @param state  Must be non-NULL.
 * @code
 * >>> import numpy as np
 * >>> from doppler.mpsk import mpsk_map
 * >>> from doppler.track import CarrierMpsk
 * >>> rng = np.random.default_rng(1)
 * >>> sig = np.repeat(
 * ...     mpsk_map(rng.integers(0, 4, 100).astype(np.uint8), 4),
 * ...                 16).astype(np.complex64)
 * >>> rx = (sig * np.exp(2j * np.pi * 0.003 * np.arange(len(sig)))
 * ...       ).astype(np.complex64)
 * >>> c = CarrierMpsk(bn=0.04, zeta=0.707, init_norm_freq=0.0,
 * ...                 tsamps=16, bn_fll=0.02, m=4)
 * >>> _ = c.steps(rx)
 * >>> round(c.norm_freq, 3)   # loop pulled onto the residual carrier
 * 0.003
 * >>> c.reset()               # back to the create-time seed
 * >>> round(c.norm_freq, 3)
 * 0.0
 *
 * @endcode
 */
void dp_carrier_mpsk_reset(dp_carrier_mpsk_state_t *state);

/* ── Serializable state (standard bytes interface; see dp_state.h) ──────────
 * Pointer-free POD struct, so a whole-struct snapshot resumes the loop exactly.
 */
/** @brief Envelope magic ("CMPK") identifying a CarrierMpsk state blob. */
#define DP_CARRIER_MPSK_STATE_MAGIC DP_FOURCC('C', 'M', 'P', 'K')
/** @brief Layout version of the CarrierMpsk state blob. */
#define DP_CARRIER_MPSK_STATE_VERSION 1u

/**
 * @brief Serialized-state byte size.
 * @param state  Must be non-NULL (the size does not depend on it).
 * @return `sizeof(dp_state_hdr_t) + sizeof(dp_carrier_mpsk_state_t)`.
 */
size_t dp_carrier_mpsk_state_bytes(const dp_carrier_mpsk_state_t *state);
/**
 * @brief Serialize the full loop state (config and running) into @p blob.
 * @param state  Must be non-NULL.
 * @param[out] blob  Caller-owned buffer of at least
 *                   dp_carrier_mpsk_state_bytes() bytes.
 */
void dp_carrier_mpsk_get_state(const dp_carrier_mpsk_state_t *state, void *blob);
/**
 * @brief Restore the full loop state (config and running) from @p blob.
 * @param state  Must be non-NULL.
 * @param blob   A blob produced by dp_carrier_mpsk_get_state().
 * @return DP_OK, or DP_ERR_INVALID if the envelope rejects (state then
 *         unchanged).
 */
int dp_carrier_mpsk_set_state(dp_carrier_mpsk_state_t *state, const void *blob);

/**
 * @brief Output capacity hint for dp_carrier_mpsk_steps().
 *
 * steps() emits at most one prompt per input sample, so the binding sizes
 * the buffer to the input length; this returns the "caller sizes it"
 * sentinel.
 *
 * @param state  Unused; may be any value.
 * @return Always 0.
 */
size_t dp_carrier_mpsk_steps_max_out(dp_carrier_mpsk_state_t *state);

/**
 * @brief Track the residual carrier over a block, one prompt per symbol.
 *
 * The block form of the inline wipeoff/update pair: for each input sample it
 * de-rotates by the carrier NCO and accumulates the coherent
 * integrate-and-dump; every @c tsamps samples it dumps the prompt, runs the
 * decision-directed M-PSK discriminator (slice to the nearest constellation
 * point, error `Im(P conj(ahat))/|P|`, plus the optional cross-product FLL
 * assist), filters the error, and steers the NCO frequency and phase. Exactly
 * one de-rotated prompt is emitted per completed symbol; a trailing partial
 * symbol is carried in the accumulator to the next call, so a stream can be
 * fed in blocks of any length with no seam.
 *
 * The loop locks to one of @c m carrier phases — an M-fold ambiguity on the
 * absolute constellation orientation. Resolve it downstream (differential
 * demapping or a sync word); this call only recovers the carrier and returns
 * the prompts. At @c m = 2 it is exactly the BPSK Costas loop.
 *
 * @param state    Carrier loop state (mutated). Must be non-NULL.
 * @param x        Input block, one complex baseband sample per element.
 * @param x_len    Number of input samples.
 * @param out      Prompt output buffer.  Each prompt is the I&D sum
 *                 divided by @c tsamps (the mean de-rotated sample).
 * @param max_out  Capacity of @p out, in symbols.  Symbols completed once
 *                 it is full still steer the loop but are not written.
 * @return Number of prompts written: one per completed integrate-and-dump
 *         period, `(carried + x_len) / tsamps` where `carried` is the
 *         partial symbol held from the previous call, capped at
 *         @p max_out.  From Python, the prompt array.
 * @code
 * >>> import numpy as np
 * >>> from doppler.mpsk import mpsk_map
 * >>> from doppler.track import CarrierMpsk
 * >>> rng = np.random.default_rng(0)
 * >>> sps = 16
 * >>> labels = rng.integers(0, 4, 400).astype(np.uint8)
 * >>> sig = np.repeat(mpsk_map(labels, 4), sps).astype(np.complex64)
 * >>> k = np.arange(len(sig))
 * >>> rx = (sig * np.exp(2j * np.pi * 0.002 * k)).astype(np.complex64)
 * >>> c = CarrierMpsk(bn=0.04, zeta=0.707, init_norm_freq=0.0,
 * ...                 tsamps=sps, bn_fll=0.02, m=4)
 * >>> prompts = c.steps(rx)          # one prompt per symbol
 * >>> prompts.shape
 * (400,)
 * >>> round(c.norm_freq, 4)       # tracked the residual carrier 0.002
 * 0.002
 * >>> round(c.lock_metric, 2)        # decision-aligned lock metric -> 1
 * 1.0
 *
 * @endcode
 */
size_t dp_carrier_mpsk_steps(dp_carrier_mpsk_state_t *state, const float _Complex *x, size_t x_len, float _Complex *out, size_t max_out);

/**
 * @brief Recompute the loop gains for a new (bn, zeta); keep the estimate.
 *
 * Re-derives the proportional/integral gains of the embedded 2nd-order loop
 * filter for the new noise bandwidth and damping, leaving the running
 * frequency and phase estimate (the NCO and the loop integrator) untouched — a
 * live lock survives a re-tune. Use it to widen the loop for fast pull-in and
 * then narrow it for low-jitter tracking, mid-stream.
 *
 * @param state  Must be non-NULL.
 * @param bn     Loop noise bandwidth, normalised to the symbol rate.
 * @param zeta   Damping factor (1.0 = critical; 0.707 usual).
 * @code
 * >>> from doppler.track import CarrierMpsk
 * >>> c = CarrierMpsk(bn=0.02, zeta=0.707, init_norm_freq=0.01,
 * ...                 tsamps=16, bn_fll=0.0, m=4)
 * >>> round(c.bn, 3)
 * 0.02
 * >>> c.configure(bn=0.05, zeta=1.0)   # widen the loop mid-stream
 * >>> round(c.bn, 3)
 * 0.05
 * >>> round(c.norm_freq, 3)            # frequency estimate preserved
 * 0.01
 *
 * @endcode
 * @return `DP_OK`, or `DP_ERR_INVALID` for a (bn, zeta) outside
 *         dp_loop_filter_params_ok(); a refusal changes nothing, so the
 *         bandwidth the getter reports is always the one the loop runs
 *         (doppler#2112).
 */
int dp_carrier_mpsk_configure(dp_carrier_mpsk_state_t *state, double bn, double zeta);
/**
 * @brief PLL loop noise bandwidth in force, normalised to the symbol rate.
 * @param state  Must be non-NULL.
 * @return The last bn accepted by create, configure or set_bn.
 */
double dp_carrier_mpsk_get_bn(const dp_carrier_mpsk_state_t *state);
/** @brief Retune bn, keeping zeta: dp_carrier_mpsk_configure()'s refusal and status.
 *  As a writable property a refusal raises ValueError and the value stays
 *  put (doppler#1987).
 *  @param state  Must be non-NULL.
 *  @param val    New loop noise bandwidth, normalised to the symbol rate.
 *  @return `DP_OK`, or `DP_ERR_INVALID` (nothing changed) for a value
 *          outside dp_loop_filter_params_ok(). */
int dp_carrier_mpsk_set_bn(dp_carrier_mpsk_state_t *state, double val);
/**
 * @brief Current carrier-NCO frequency estimate, cycles/sample.
 * @param state  Must be non-NULL.
 * @return The seed frequency until the first symbol completes, then the
 *         loop's tracked estimate.
 */
double dp_carrier_mpsk_get_norm_freq(const dp_carrier_mpsk_state_t *state);
/**
 * @brief Re-seed the loop at a new carrier frequency.
 *
 * Not a nudge: it replaces the create-time seed (so a later reset()
 * returns here), resets the loop filter, re-primes its integrator to
 * @p val, and clears the I&D accumulator, FLL history and lock/error
 * diagnostics.  Tuning (bn, zeta, bn_fll, tsamps, m) is kept.
 *
 * @param state  Must be non-NULL.
 * @param val    New seed carrier frequency, cycles/sample.
 */
void dp_carrier_mpsk_set_norm_freq(dp_carrier_mpsk_state_t *state, double val);
/**
 * @brief Decision-aligned lock metric.
 *
 * EMA (weight DP_CARRIER_MPSK_LOCK_ALPHA per symbol) of `Re(P conj(ahat))/|P|`:
 * near 1 when phase-locked, near 0 with no carrier.  A status
 * diagnostic, not a decision.
 *
 * @param state  Must be non-NULL.
 * @return The metric; 0 after create, reset or set_norm_freq.
 */
double dp_carrier_mpsk_get_lock_metric(const dp_carrier_mpsk_state_t *state);
/**
 * @brief Last PLL phase-discriminator output, `Im(P conj(ahat))/|P|`.
 *
 * Roughly sin(phase error), dimensionless; a measure of loop stress.
 *
 * @param state  Must be non-NULL.
 * @return The last symbol's error; 0 after create, reset or set_norm_freq.
 */
double dp_carrier_mpsk_get_last_error(const dp_carrier_mpsk_state_t *state);
/**
 * @brief FLL-assist bandwidth (0 = pure PLL).
 * @param state  Must be non-NULL.
 * @return The value from create or the last set_bn_fll.
 */
double dp_carrier_mpsk_get_bn_fll(const dp_carrier_mpsk_state_t *state);
/**
 * @brief Set the FLL-assist bandwidth, live; the loop estimate is kept.
 *
 * Re-derives the FLL gain as 4 * @p val; 0 is a pure PLL.  A value outside
 * dp_loop_filter_fll_bn_ok() (negative, NaN, or one whose gain overflows)
 * is refused and nothing changes.
 *
 * @param state  Must be non-NULL.
 * @param val    New FLL-assist bandwidth, normalised to the symbol rate.
 * @return DP_OK, or DP_ERR_INVALID when @p val is refused.
 */
int dp_carrier_mpsk_set_bn_fll(dp_carrier_mpsk_state_t *state, double val);
/**
 * @brief Constellation order M.
 * @param state  Must be non-NULL.
 * @return 2, 4 or 8 (fixed at create).
 */
int dp_carrier_mpsk_get_m(const dp_carrier_mpsk_state_t *state);
#ifdef __cplusplus
}
#endif

#endif /* CARRIER_MPSK_CORE_H */
