/**
 * @file costas_core.h
 * @brief Costas carrier-tracking loop (integer-NCO de-rotation + PI loop).
 *
 * A continuous BPSK carrier-recovery loop: per sample it de-rotates the input
 * with the integer-phase `lo` NCO (carrier wipe-off); every `tsamps` samples it
 * dumps the coherent integrate-and-dump accumulator, runs a decision-directed
 * Costas phase discriminator, filters the error through the active loop filter
 * -- the embedded 2nd-order @ref dp_loop_filter_state_t every loop starts on,
 * or, after dp_costas_set_order(), the 3rd-order StateFilter, which also
 * tracks the carrier's rate and holds a frequency ramp with no steady phase
 * error -- and steers the NCO frequency + phase.  It tracks a
 * small *residual* carrier offset (the bulk Doppler is removed upstream by FFT
 * acquisition); the steering NCO is `lo`, so the phase is bounded and exactly
 * reproducible (no double-accumulator drift).
 *
 * The block API (dp_costas_steps) is the Python face; the JM_FORCEINLINE
 * dp_costas_wipeoff()/dp_costas_update() are the C composition API a
 * despreader / tracking channel inlines into its own sample loop.
 *
 * Lifecycle: `dp_costas_create -> (steps / configure / reset)* -> dp_costas_destroy`,
 * or embed by value with dp_costas_init().
 *
 * Set `bn_fll > 0` to enable FLL assist (a wide-pull-in frequency-lock loop
 * aiding the PLL) for large or fast-moving residuals; `bn_fll = 0` is a pure
 * Costas PLL.
 *
 * @code
 * dp_costas_state_t *c = dp_costas_create(0.05, 0.707, 0.01, 64, 0.0);
 * float _Complex sym[16];
 * size_t k = dp_costas_steps(c, rx, rx_len, sym, 16);  // one prompt per symbol
 * double f = c->nco.norm_freq;                       // tracked residual
 * dp_costas_destroy(c);
 * @endcode
 */
#ifndef DP_COSTAS_CORE_H
#define DP_COSTAS_CORE_H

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
#ifdef __cplusplus
extern "C" {
#endif

/** @brief Numerical guard added to |P| in the discriminator and lock
 *  metric so a zero prompt cannot divide by zero (not tunable). */
#define DP_COSTAS_EPS 1e-12f
/** @brief EMA smoothing factor (per symbol) for the |Re P|/|P| lock
 *  metric, the input to the lock detector. */
#define DP_COSTAS_LOCK_ALPHA 0.1

/**
 * @brief Telemetry attachment: a borrowed context + this object's probe
 *        ids.  NULL ctx (the default) means detached — every probe site
 *        is then a single predicted-not-taken branch per symbol.  Zeroed
 *        in state blobs and preserved across set_state
 *        (DP_DEFINE_POD_STATE_TLM).
 */
typedef struct {
    dp_tlm_t *ctx;     /**< NULL = detached                        */
    int32_t id_lock;   /**< "<prefix>.lock" — lock-metric EMA      */
    int32_t id_e;      /**< "<prefix>.e"    — PLL discriminator    */
    int32_t id_freq;   /**< "<prefix>.freq" — the integrator alone */
    int32_t id_locked; /**< "<prefix>.locked" — lockdet flag 0/1   */
    int32_t id_nco;    /**< "<prefix>.nco" — the complete loop-filter
                            output, integrator plus proportional term
                            (dp_costas_get_nco_freq()), cycles/sample */
    int32_t id_freq_rate; /**< "<prefix>.freq_rate" — publishes the
                            norm_rate property (dp_costas_get_norm_rate()):
                            the third-order filter's rate, cycles/sample^2;
                            0 at order 2 */
    int32_t id_order;  /**< "<prefix>.order" — publishes the order property
                            (dp_costas_get_order()), 2 or 3 */
    dp_tlm_event_t symbol; /**< A symbol was dumped: the probes' enable. */
} dp_costas_tlm_t;

/**
 * @brief Costas loop state.
 *
 * Allocate with dp_costas_create(), or embed by value and dp_costas_init().
 * The carrier NCO (`nco`) and PI loop (`lf`) are public sub-components so the
 * inline composition helpers can drive them; treat the integrate-and-dump and
 * diagnostic fields as internal.
 *
 * Two loop filters are held and one is active (`order`, set by
 * dp_costas_set_order()): `lf`, the second-order loop every Costas starts
 * on, and `sf`, a third-order StateFilter that also holds the carrier's
 * rate, so it tracks a frequency ramp with no steady phase error
 * (docs/design/costas.md section 3). `lf` always carries the retained
 * `bn` and `zeta`; at order 3 `sf` runs at the same `bn`.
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
    float _Complex acc;       /**< running coherent I&D accumulator.        */
    size_t acc_n;            /**< samples accumulated into `acc`.          */
    float _Complex prev;      /**< previous symbol's prompt (FLL cross).    */
    int have_prev;           /**< prev valid (skip FLL on the 1st symbol). */
    /** The 4 bytes the compiler would put before the double, named so
     *  dp_costas_init zeroes them: the blob is the struct whole, and a
     *  stack-built loop copied into a receiver otherwise carried 4 stack
     *  bytes into its blob. The layout and size are unchanged. */
    int32_t _pad;
    double lock_metric;      /**< EMA of |Re P|/|P| (1 = locked).          */
    dp_lockdet_state_t lock;    /**< decision rule on lock_metric: thresholds
                                  + verify counters, stepped per symbol.   */
    double last_error;       /**< last PLL discriminator (loop stress).    */
    dp_costas_tlm_t tlm; /**< live telemetry attachment; zeroed in blobs */
    /* The third-order filter and the order sit LAST, after every field the
       per-sample loop touches (nco, tsamps, acc, acc_n): appended here they
       leave each of those at the offset it had before order 3 existed, so
       the order-2 loop's memory layout is the one it always had. */
    dp_state_filter_state_t sf; /**< 3rd-order loop (frequency and rate); all
                                     zero until order 3 is first selected.  */
    int32_t order;              /**< the active filter: 2 (`lf`) or 3 (`sf`);
                                     0 only in the all-zero Costas: one
                                     never initialised, as a receiver holds
                                     its spare loops (tsamps 0) until it
                                     seeds them, which round-trips as is.  */
    int32_t _pad_order;         /**< written 0: the struct is the blob.       */
} dp_costas_state_t;

/**
 * @brief Initialise a Costas loop in place (no allocation).
 *
 * The by-value counterpart to dp_costas_create(): a tracking channel that embeds
 * a dp_costas_state_t initialises it here.  Seeds the NCO at @p init_norm_freq and
 * the loop integrator to the matching per-symbol frequency so de-rotation is
 * correct from the first sample.
 *
 * @param s               State to initialise.  Must be non-NULL.
 * @param bn              Loop noise bandwidth, normalised to the symbol rate.
 * @param zeta            Damping factor (1.0 = critical; 0.707 usual).
 * @param init_norm_freq  Seed carrier frequency, cycles/sample.
 * @param tsamps          Samples per symbol (the integrate-and-dump period).
 * @param bn_fll          FLL-assist bandwidth (0 = pure PLL).
 *
 * Unguarded, as the by-value path: the caller checks (bn, zeta) with
 * dp_loop_filter_params_ok() first. Outside it the loop's gains go NaN
 * (doppler#2103).
 */
void dp_costas_init(dp_costas_state_t *s, double bn, double zeta,
                 double init_norm_freq, size_t tsamps, double bn_fll);

/**
 * @brief Per-sample carrier wipe-off: de-rotate @p x by the NCO, advance it.
 *
 * `x * conj(dp_lo_step(nco))` — strips the (tracked) carrier ahead of the
 * matched-filter integrate-and-dump.  Inline, zero call overhead.
 *
 * @param s  Costas state.  Must be non-NULL.
 * @param x  One input sample.
 * @return The de-rotated sample to feed the integrator.
 *
 * @note C only, with dp_costas_update(): the bodies call dp_lo_step() and the
 *   C99 complex library (crealf, cabsf), which C++ does not have
 *   (dp_complex.h, "From C++"). A C++ caller uses dp_costas_steps().
 */
#ifndef __cplusplus
JM_FORCEINLINE JM_HOT float _Complex
dp_costas_wipeoff(dp_costas_state_t *s, float _Complex x)
{
    return x * conjf(dp_lo_step(&s->nco));
}

/**
 * @brief Per-symbol carrier update: discriminator -> loop filter -> steer NCO.
 *
 * Runs the decision-directed BPSK Costas discriminator on the prompt @p P,
 * filters it, and writes the new frequency (dp_lo_set_norm_freq) plus a
 * proportional phase nudge into the NCO.  Updates the lock metric and
 * last_error (the instantaneous loop stress).  Inline for composition.
 *
 * @param s  Costas state.  Must be non-NULL.
 * @param P  The dumped integrate-and-dump prompt for this symbol.
 */
JM_FORCEINLINE JM_HOT void
dp_costas_update(dp_costas_state_t *s, float _Complex P)
{
    float reP = crealf(P), imP = cimagf(P);
    float aP = cabsf(P) + DP_COSTAS_EPS;
    double e = (double)(((reP >= 0.0f) ? imP : -imP) / aP);
    s->last_error = e;
    /* FLL assist: a decision-directed cross-product frequency discriminator
     * has a far wider linear range than the phase discriminator, so it pulls
     * the loop's frequency integrator onto a large/moving residual the bare
     * PLL cannot. Both prompts are data-wiped (multiplied by their Re sign)
     * so a BPSK bit flip between symbols does not corrupt the cross product.
     * The result (~Delta-phase per symbol, rad) nudges integ directly. */
    if (s->k_fll > 0.0 && s->have_prev)
    {
        float rpr = crealf(s->prev), ipr = cimagf(s->prev);
        float sc = (reP >= 0.0f) ? 1.0f : -1.0f;
        float sp = (rpr >= 0.0f) ? 1.0f : -1.0f;
        float ic = reP * sc, qc = imP * sc;       /* data-wiped current */
        float ip = rpr * sp, qp = ipr * sp;       /* data-wiped previous */
        float cross = ip * qc - qp * ic;          /* Im(conj(prev)*cur) */
        float apr = cabsf(s->prev) + DP_COSTAS_EPS;
        double freq_err = (double)cross / ((double)aP * (double)apr);
        s->lf.integ += s->k_fll * freq_err;
    }
    s->prev = P;
    s->have_prev = 1;
    /* The active filter (dp_costas_set_order). The FLL above writes lf only:
     * order 3 refuses bn_fll > 0, so k_fll is 0 there. */
    double integ, kp;
    if (s->order == 3)
    {
        (void)dp_state_filter_step(&s->sf, e);
        integ = s->sf.integ;
        kp    = s->sf.kp;
    }
    else
    {
        dp_loop_filter_step(&s->lf, e);
        integ = s->lf.integ;
        kp    = s->lf.kp;
    }
    /* per-symbol freq estimate (rad/symbol) -> rad/sample -> cycles/sample */
    double car_w = integ / (double)s->tsamps;
    dp_lo_set_norm_freq(&s->nco, car_w / (2.0 * M_PI));
    /* proportional phase nudge: kp*e radians -> cycles -> uint32 phase
     * delta, via the one shared primitive (a bare truncating cast here
     * is UB on a negative value -- see dp_nco_norm_freq_to_inc()'s own doc).
     * */
    s->nco.phase += dp_nco_norm_phase_to_word ((kp * e) / (2.0 * M_PI));
    /* lock metric: |Re|/|P| EMA (1 = phase-locked BPSK, ~0 = no carrier) */
    double inst = (double)(fabsf(reP) / aP);
    s->lock_metric += DP_COSTAS_LOCK_ALPHA * (inst - s->lock_metric);
    /* verify-counted decision on the smoothed metric (lockdet_core.h):
     * hysteresis keeps a metric grazing the threshold from chattering
     * `locked`. Inline POD step — no call, one branch per symbol. */
    (void)dp_lockdet_step(&s->lock, s->lock_metric);
}
#endif /* !__cplusplus */

/**
 * @brief Create a Costas instance.
 *
 * @param bn              Loop noise bandwidth (default 0.05), of the
 *                        closed loop given a unit-slope detector (see
 *                        LoopFilter). The detector's slope is 1 per radian
 *                        at every signal level and falls below 1 as the SNR
 *                        per symbol falls (about 0.6 at 0 dB for BPSK), so
 *                        the delivered loop is narrower at low SNR.
 * @param zeta            Damping factor (default 0.707).
 * @param init_norm_freq  Seed carrier frequency, cycles/sample (default 0.0).
 * @param tsamps          Samples per symbol (default 64).
 * @param bn_fll          FLL-assist bandwidth (default 0.0 = pure PLL).
 * @return Heap-allocated state, or NULL if (bn, zeta) fails
 *         dp_loop_filter_params_ok(), if @p bn_fll fails
 *         dp_loop_filter_fll_bn_ok(), or on allocation failure.
 * @note Caller must call dp_costas_destroy() when done.
 */
dp_costas_state_t *dp_costas_create(double bn, double zeta, double init_norm_freq, size_t tsamps, double bn_fll);

/**
 * @brief Destroy a Costas instance and release all memory.
 * @param state  May be NULL.
 */
void dp_costas_destroy(dp_costas_state_t *state);

/**
 * @brief Re-seed the loop to its create-time frequency/phase; keep config.
 *
 * Drops the lock and rewinds the NCO, loop integrator and integrate-and-dump
 * accumulators to the create-time seed frequency, while retaining the
 * configured loop bandwidth, damping, lock-detector thresholds and loop
 * order. At order 3 the rate is zeroed as well.  Reprocess
 * the same input after a reset and the output is bit-identical.
 *
 * @param state  Must be non-NULL.
 * @code
 * >>> import numpy as np
 * >>> from doppler.track import Costas
 * >>> tsamps = 16
 * >>> rng = np.random.default_rng(3)
 * >>> bits = rng.integers(0, 2, 1500) * 2 - 1
 * >>> sig = np.repeat(bits.astype(np.complex64), tsamps)
 * >>> k = np.arange(len(sig))
 * >>> rx = (sig * np.exp(2j * np.pi * 0.002 * k)).astype(np.complex64)
 * >>> c = Costas(bn=0.05, zeta=0.707, tsamps=tsamps)
 * >>> _ = c.steps(rx)
 * >>> round(c.norm_freq, 4) != 0.0     # loop pulled onto the residual
 * True
 * >>> c.reset()
 * >>> c.norm_freq                       # back to the create-time seed
 * 0.0
 * >>> c.lock_metric
 * 0.0
 *
 * @endcode
 */
void dp_costas_reset(dp_costas_state_t *state);

/** Probes of a Costas loop: the columns of its row. */
#define DP_COSTAS_TLM_COLS 7

/**
 * @brief The telemetry row of the symbol just dumped.
 *
 * What a kernel leaves of a symbol: the fields as the loop holds them, a
 * column for each probe in the order of dp_costas_tlm_cols(), which names and
 * converts them after the kernel. An object that runs this part inside its own
 * loop puts them in its own row.
 *
 * @param s  Must be non-NULL.
 * @param v  Receives ::DP_COSTAS_TLM_COLS values.
 */
JM_FORCEINLINE void
dp_costas_tlm_row(const dp_costas_state_t *s, double *v)
{
    v[0] = s->lock_metric;
    v[1] = s->last_error;
    v[2] = s->nco.norm_freq;
    v[3] = s->lock.locked;
    v[4] = 0.0; /* .nco and .order are made after the kernel */
    v[5] = s->sf.rate;
    v[6] = 0.0;
}

/**
 * @brief Name the columns dp_costas_tlm_row() left and convert them to the
 *        probes' units, in place.
 *
 * @param s       Must be non-NULL.
 * @param id      Receives the probe id of each column.
 * @param v       The first row's first Costas column.
 * @param stride  Values from one row to the next.
 * @param n       Rows.
 */
void dp_costas_tlm_cols(const dp_costas_state_t *s, int32_t *id, double *v,
                        size_t stride, size_t n);

/**
 * @brief Report the symbol just dumped: a block of one event.
 *
 * For a caller that steps the loop itself, once a symbol. On an enable of its
 * own the event is on the first sample of the last dp_tlm_event_take().
 *
 * @param s  Must be non-NULL; detached, this does nothing.
 */
void dp_costas_tlm_flush(const dp_costas_state_t *s);

/* ── Serializable state (standard bytes interface; see dp_state.h) ──────────
 * Pointer-free POD struct (embedded NCO + loop filter + I&D accumulators), so
 * a whole-struct snapshot resumes the loop exactly. */
/** @brief State-blob magic for the Costas loop (FourCC "CSTS"). */
#define DP_COSTAS_STATE_MAGIC DP_FOURCC('C', 'S', 'T', 'S')
/** @brief State-blob layout version (v4 added the third-order filter and the
 *  active order; v3 the lockdet decision rule). */
#define DP_COSTAS_STATE_VERSION 7u /* v7: the telemetry attachment's event, zero in the blob (#4164); v6: StateFilter's mark (#4144); v5: LockDet's stated rates (#4046); v4: sf + order */

/**
 * @brief Serialized-state byte size.
 * @param state  Must be non-NULL (its contents do not affect the size).
 * @return Bytes: the dp_state_hdr_t envelope plus the whole struct.
 */
size_t dp_costas_state_bytes(const dp_costas_state_t *state);
/**
 * @brief Serialize the full loop state into @p blob.
 *
 * A whole-struct snapshot (config, NCO, loop filter, I&D accumulator,
 * lock detector) with the telemetry attachment zeroed.
 *
 * @param state  Must be non-NULL.
 * @param blob   Caller-owned buffer of at least dp_costas_state_bytes()
 *               bytes.
 */
void dp_costas_get_state(const dp_costas_state_t *state, void *blob);
/**
 * @brief Restore a state written by dp_costas_get_state().
 *
 * Restores every field, config included, but keeps the receiver's own
 * telemetry attachment. The payload is decoded into a temporary and
 * checked first, so on rejection @p state is untouched.
 *
 * @param state  Must be non-NULL.
 * @param blob   Blob from dp_costas_get_state().
 * @return DP_OK, or DP_ERR_INVALID on a magic, version, endian or size
 *         mismatch or a payload the object's check refuses.
 */
int dp_costas_set_state(dp_costas_state_t *state, const void *blob);

/**
 * @brief Output capacity hint for dp_costas_steps(): always 0.
 *
 * The output is one prompt per @c tsamps inputs, so it never exceeds the
 * input length; size @p out to the input length. A partial symbol carries
 * across calls, so a block of `n` samples emits `(acc_n + n) / tsamps`
 * prompts (integer division), up to one more than `n / tsamps`; a prompt
 * past @p max_out still steers the loop but is dropped.
 *
 * @param state  Unused.
 * @return 0 (no state-derived bound).
 */
size_t dp_costas_steps_max_out(dp_costas_state_t *state);

/**
 * @brief De-rotate a cf32 block with the carrier NCO, integrate-and-dump each
 * symbol, and emit one decision-directed Costas prompt per symbol.
 *
 * The streaming Python face of the loop.  For every input sample it wipes the
 * (tracked) carrier off @p x with the integer-phase NCO, sums the result into
 * the coherent integrate-and-dump accumulator, and on each symbol boundary
 * (one every tsamps samples) dumps the accumulator as the prompt, runs the
 * BPSK Costas discriminator to steer the NCO frequency and phase, and appends
 * the mean-scaled prompt to the output.  Loop state carries across calls, so a
 * long capture can be fed block by block; exactly one prompt symbol comes out
 * per tsamps input samples.
 *
 * @param state    Costas state.  Must be non-NULL.
 * @param x        Input samples, one complex baseband sample each.
 * @param x_len    Number of input samples in @p x.
 * @param out      Prompt-symbol output buffer.
 * @param max_out  Capacity of @p out, in symbols.
 * @return Number of prompt symbols written to @p out (one per @c tsamps input
 *         samples). On the Python face this is the recovered-symbol array.
 * @code
 * >>> import numpy as np
 * >>> from doppler.track import Costas
 * >>> tsamps = 16
 * >>> rng = np.random.default_rng(1)
 * >>> bits = rng.integers(0, 2, 4000) * 2 - 1
 * >>> sig = np.repeat(bits.astype(np.complex64), tsamps)
 * >>> k = np.arange(len(sig))
 * >>> rx = (sig * np.exp(2j * np.pi * 0.003 * k)).astype(np.complex64)
 * >>> c = Costas(bn=0.05, zeta=0.707, tsamps=tsamps)
 * >>> sym = c.steps(rx)             # one prompt per tsamps samples
 * >>> sym.shape
 * (4000,)
 * >>> round(c.norm_freq, 4)         # pulled onto the 0.003 residual
 * 0.003
 * >>> c.lock_metric > 0.9
 * True
 *
 * @endcode
 */
size_t dp_costas_steps(dp_costas_state_t *state, const float _Complex *x, size_t x_len, float _Complex *out, size_t max_out);

/**
 * @brief Recompute the loop-filter gains for a new (@p bn, @p zeta) without
 * disturbing the frequency/phase estimate.
 *
 * Re-derives the PI coefficients from the loop bandwidth and damping and
 * installs them live.  The NCO frequency, phase and loop integrator are left
 * untouched, so a converged loop keeps tracking straight through the re-tune —
 * narrow the bandwidth once pulled in for lower phase jitter, or widen it to
 * chase a faster-moving residual.
 *
 * @param state  Costas state.  Must be non-NULL.
 * @param bn     Loop noise bandwidth, normalised to the symbol rate.
 * @param zeta   Damping factor (1.0 = critical; 0.707 usual).
 * @code
 * >>> from doppler.track import Costas
 * >>> c = Costas(bn=0.05, zeta=0.707, init_norm_freq=0.01, tsamps=16)
 * >>> c.configure(0.02, 1.0)              # narrow the loop, over-damp
 * >>> (round(c.bn, 3), round(c.norm_freq, 3))  # new gains, est kept
 * (0.02, 0.01)
 *
 * @endcode
 * At order 3 both filters are retuned and both keep their estimates
 * (frequency, and the third-order filter's rate); zeta reaches only the
 * second-order filter, which has the damping argument.
 *
 * @return `DP_OK`, or `DP_ERR_INVALID` for a (bn, zeta) outside
 *         dp_loop_filter_params_ok(), or at order 3 a bn outside
 *         dp_state_filter_params_ok() at `t = 1` (bn up to 0.12); a refusal
 *         changes nothing, so the bandwidth the getter reports is always
 *         the one the loop runs (doppler#2112).
 */
int dp_costas_configure(dp_costas_state_t *state, double bn, double zeta);
/**
 * @brief PLL loop noise bandwidth currently in use.
 * @param state  Must be non-NULL.
 * @return bn, normalized to the symbol rate: the create() value or the last
 *         one dp_costas_configure() / dp_costas_set_bn() accepted.
 */
double dp_costas_get_bn(const dp_costas_state_t *state);
/** @brief Retune bn, keeping zeta: dp_costas_configure()'s refusal and status.
 *  As a writable property a refusal raises ValueError and the value stays
 *  put (doppler#1987).
 *  @param state  Must be non-NULL.
 *  @param val    New loop noise bandwidth, normalized to the symbol rate.
 *  @return DP_OK, or DP_ERR_INVALID if (val, zeta) fails
 *          dp_loop_filter_params_ok(), or at order 3 val fails
 *          dp_state_filter_params_ok() at `t = 1` (bn up to 0.12); nothing
 *          changes. */
int dp_costas_set_bn(dp_costas_state_t *state, double val);
/**
 * @brief Tracked carrier frequency: the NCO frequency register.
 *
 * Holds the active loop filter's integrator (the frequency memory); it
 * excludes the proportional term. At order 2 it lags a frequency ramp by
 * the Type-II ramp error (see dp_costas_get_nco_freq()); at order 3, which
 * holds the rate, it does not.
 *
 * @param state  Must be non-NULL.
 * @return Frequency in cycles/sample; the seed frequency before the first
 *         symbol is dumped.
 */
double dp_costas_get_norm_freq(const dp_costas_state_t *state);
/** @brief Effective NCO frequency command (loop-filter output = integrator +
 * proportional), cycles/sample. Mean rides a ramp with no lag, unlike the
 * integrator-only get_norm_freq.
 * @param state  Must be non-NULL.
 * @return norm_freq + kp * last_error / (2 pi tsamps), in cycles/sample;
 *         equals the seed frequency before the first symbol. */
double dp_costas_get_nco_freq(const dp_costas_state_t *state);

/**
 * @brief The carrier phase the NCO will apply @p ahead samples from now,
 *        with no loop update in between.
 *
 * The phase dp_costas_wipeoff() de-rotates the next sample by is the NCO's
 * accumulator; @p ahead samples later it is that plus @p ahead
 * increments, in the NCO's own 32-bit arithmetic, so the answer is exact
 * for every sample before the next dp_costas_update(). A composition that
 * carries samples not yet wiped asks this for the phase at the newest
 * sample it holds, which is what a caller comparing against the truth at
 * that sample needs.
 *
 * @param state  Must be non-NULL.
 * @param ahead  Samples from the next one to be wiped (0 = that one).
 * @return Phase in cycles, in [0, 1).
 */
double dp_costas_get_nco_phase_ahead(const dp_costas_state_t *state,
                                     size_t ahead);
/**
 * @brief Re-seed the loop at a new carrier frequency.
 *
 * Not a gentle nudge: it resets the loop filter, re-initializes the NCO
 * (phase included) at @p val, clears the integrate-and-dump accumulator,
 * the lock metric and the lock decision, and makes @p val the frequency a
 * later dp_costas_reset() returns to. It keeps the loop order; at order 3
 * it zeroes the rate.
 *
 * @param state  Must be non-NULL.
 * @param val    New carrier frequency, cycles/sample. Taken as given, as
 *               every frequency is: a NaN gives a NaN loop, not a refusal.
 */
void dp_costas_set_norm_freq(dp_costas_state_t *state, double val);
/**
 * @brief Lock-metric EMA: |Re P|/|P| smoothed by DP_COSTAS_LOCK_ALPHA.
 * @param state  Must be non-NULL.
 * @return Value from 0 to 1; near 1 when phase-locked, ~2/pi with no
 *         carrier; 0 after create/reset until the first symbol.
 */
double dp_costas_get_lock_metric(const dp_costas_state_t *state);
/**
 * @brief Last PLL discriminator output, the loop stress.
 * @param state  Must be non-NULL.
 * @return sign(Re P) * Im P / |P|, about the phase error in radians when
 *         small, between -1 and 1; 0 before the first symbol.
 */
double dp_costas_get_last_error(const dp_costas_state_t *state);
/**
 * @brief FLL-assist bandwidth.
 * @param state  Must be non-NULL.
 * @return bn_fll, normalized to the symbol rate; 0 means pure PLL.
 */
double dp_costas_get_bn_fll(const dp_costas_state_t *state);
/**
 * @brief Set the FLL-assist bandwidth live; the FLL gain becomes 4 * @p val.
 *
 * A value outside dp_loop_filter_fll_bn_ok() (negative, NaN, or one whose
 * gain overflows) is refused and nothing changes.
 *
 * @param state  Must be non-NULL.
 * Refused too when @p val > 0 at order 3: a first-order frequency pull
 * into a loop that holds a rate is a different loop from the one
 * StateFilter's stability range was derived for, and it has not been
 * measured (docs/design/costas.md section 3.2).
 *
 * @param val    FLL bandwidth, normalized to the symbol rate (0 = off).
 * @return DP_OK, or DP_ERR_INVALID when @p val is refused: outside
 *         dp_loop_filter_fll_bn_ok(), or positive at order 3.
 */
int dp_costas_set_bn_fll(dp_costas_state_t *state, double val);

/**
 * @brief Select the active loop filter on a live loop: order 2 (the PI
 *        loop every Costas starts on) or order 3 (StateFilter, which also
 *        tracks the carrier's rate), at loop bandwidth @p bn.
 *
 * What carries across (docs/design/costas.md section 3.2):
 * - 2 to 3: the third-order filter is initialised at @p bn and takes the
 *   frequency estimate `lf.integ`; its rate starts at 0
 *   (dp_costas_set_norm_rate() seeds one).
 * - 3 to 2: the PI loop takes the third-order filter's frequency estimate;
 *   the rate is dropped.
 * - Either way, and to the same order: `lf` is retuned to (@p bn, the
 *   retained zeta), keeping its estimate; the NCO's phase and frequency,
 *   the lock metric and decision, the FLL's previous prompt and the
 *   integrate-and-dump are untouched, so the NCO frequency is continuous.
 *
 * Costas never chooses the order; the embedder does.
 *
 * @param state  Must be non-NULL.
 * @param order  2 or 3.
 * @param bn     Loop noise bandwidth per update: in
 *               dp_loop_filter_params_ok() at the retained zeta, and at
 *               order 3 also in dp_state_filter_params_ok() at `t = 1`,
 *               which bounds it at 0.12.
 * @return DP_OK, or DP_ERR_INVALID with nothing changed for another order,
 *         a @p bn outside those domains, or order 3 while bn_fll > 0.
 *
 * @code
 * >>> from doppler.track import Costas
 * >>> c = Costas(bn=0.05, zeta=0.707, init_norm_freq=0.01, tsamps=16)
 * >>> c.set_order(3, 0.02)
 * >>> c.order, round(c.norm_freq, 6), c.bn  # the estimate carries across
 * (3, 0.01, 0.02)
 * >>> c.norm_rate = 1e-9                    # seed the carrier's rate
 * >>> round(c.norm_rate * 1e9, 9)
 * 1.0
 * >>> c.set_order(2, 0.05)                  # back to the PI loop
 * >>> c.order, c.norm_rate                  # the rate is dropped
 * (2, 0.0)
 *
 * @endcode
 */
int dp_costas_set_order(dp_costas_state_t *state, int order, double bn);

/**
 * @brief The active loop filter's order: 2 (the PI loop) or 3
 *        (StateFilter), as dp_costas_set_order() selected it.
 * @param state  Must be non-NULL.
 * @return 2 or 3.
 */
int dp_costas_get_order(const dp_costas_state_t *state);

/**
 * @brief Seed the third-order filter's carrier rate, as
 *        dp_costas_set_norm_freq() seeds the frequency.
 *
 * @p val is the rate of the carrier frequency in cycles per sample per
 * sample: `R / fs^2` for `R` Hz/s at a sample rate `fs`. It is stored as
 * the filter's own rate, `2 pi val tsamps^2` radians per update per update.
 *
 * @param state  Must be non-NULL.
 * @param val    Carrier rate, cycles/sample^2, taken as given, as
 *               set_norm_freq takes a frequency.
 * @return DP_OK, or DP_ERR_INVALID with nothing changed at order 2 (that
 *         loop holds no rate).
 */
int dp_costas_set_norm_rate(dp_costas_state_t *state, double val);

/**
 * @brief The carrier's rate the third-order filter holds, in cycles per
 *        sample per sample (`R / fs^2` for `R` Hz/s at a sample rate `fs`).
 * @param state  Must be non-NULL.
 * @return The rate, cycles/sample^2; 0 at order 2, which holds none.
 */
double dp_costas_get_norm_rate(const dp_costas_state_t *state);

/**
 * @brief Re-tune the carrier lock detector's thresholds and verify counts.
 *
 * The always-on lock decision steps a verify-counted detector
 * (lockdet_core.h) on the |Re P|/|P| lock-metric EMA once per dumped
 * symbol: `locked` flips up after @p n_up consecutive symbols with the
 * metric above @p up_thresh and drops after @p n_down consecutive symbols
 * below @p down_thresh. The defaults derive from the metric's own H0
 * statistics — with no carrier, |Re P|/|P| = |cos(theta)| for a uniform
 * theta, whose mean is 2/pi (~0.637) and per-symbol std ~0.31; the
 * DP_COSTAS_LOCK_ALPHA = 0.1 EMA reduces that to ~0.071, so the default
 * declare threshold 0.85 sits ~3 sigma above the no-carrier mean, with
 * the drop threshold at 0.78 for level hysteresis and 8-up/32-down verify
 * counts for time hysteresis (declare fast, drop reluctantly — the EMA
 * already correlates adjacent looks, so the counts guard against
 * band-edge dwell rather than compounding i.i.d. probabilities). A live
 * lock survives the re-tune; the in-flight verify run restarts.
 *
 * @param state        Costas state.  Must be non-NULL.
 * @param up_thresh    Declare threshold on the lock-metric EMA.
 * @param down_thresh  Drop threshold (<= up_thresh for level hysteresis).
 * @param n_up         Consecutive above-threshold symbols to declare;
 *                     clamped to >= 1.
 * @param n_down       Consecutive below-threshold symbols to drop;
 *                     clamped to >= 1.
 * @code
 * >>> from doppler.track import Costas
 * >>> c = Costas(bn=0.05, zeta=0.707, tsamps=64)
 * >>> c.locked
 * False
 * >>> c.configure_lock(0.9, 0.8, 4, 16)   # tighter declare, faster drop
 *
 * @endcode
 */
void dp_costas_configure_lock(dp_costas_state_t *state, double up_thresh,
                           double down_thresh, uint32_t n_up,
                           uint32_t n_down);

/** @brief Current carrier lock decision (1 = locked, 0 = not), from the
 *         verify-counted detector on the lock-metric EMA (see
 *         dp_costas_configure_lock).
 *  @param state  Must be non-NULL.
 *  @return 1 when locked, 0 otherwise (0 after create/reset). */
int dp_costas_get_locked(const dp_costas_state_t *state);

/** @brief The rule the carrier lock decision is made by: the lock metric's
 *         declare and drop levels and their verify counts, as
 *         dp_costas_configure_lock() last set them.
 *  @param state  Must be non-NULL.
 *  @return The rule (dp_lockdet_rule()). */
dp_lockdet_rule_t dp_costas_get_lock_rule(const dp_costas_state_t *state);

/**
 * @brief Attach (or detach) a telemetry context and register the carrier
 * loop's probes on it.
 * Registers seven probes, emitted once per dumped symbol and further
 * thinned by decim: "<prefix>.lock" (the |Re P|/|P| lock-metric EMA, 1 =
 * phase-locked), "<prefix>.e" (the PLL discriminator output — the loop
 * stress), "<prefix>.freq" (the NCO's frequency register, which holds the
 * loop filter's integrator: the loop's frequency memory, cycles/sample),
 * "<prefix>.locked" (the verify-counted lock decision, 0/1 — see
 * dp_costas_configure_lock) and "<prefix>.nco" (the complete loop-filter
 * output, the integrator plus the proportional term, cycles/sample —
 * dp_costas_get_nco_freq(); its mean rides a frequency ramp with no lag,
 * where ".freq" lags by the loop's ramp error), "<prefix>.freq_rate" (the
 * norm_rate property: the third-order filter's rate, cycles/sample^2 —
 * dp_costas_get_norm_rate(); a loop's complete output includes every
 * integrator) and "<prefix>.order" (the order property, 2 or 3, so a
 * capture shows when a switch happened). Both are registered and emitted
 * at either order, ".freq_rate" reading exactly 0 at order 2, which holds
 * no rate: the order can change on a live, attached loop
 * (dp_costas_set_order()), so a probe present only at order 3 would make
 * the probe table depend on when the attach happened. Passing NULL
 * detaches.
 *
 * A record's `n` is the input sample whose arrival completed the symbol,
 * whatever blocks the input came in: the probes are on the enable
 * "<prefix>.symbol", numbered from the attach, and from a reset or a
 * restored state on.
 * "<prefix>.locked" is a flag and is recorded when it changes, not at every
 * symbol (dp_tlm_probe_state()).
 * Setup path, never hot:
 * call before the producer thread starts stepping; the context is
 * borrowed and must outlive the attachment (SPSC rules in
 * dp_tlm/dp_tlm_core.h).
 * @param state  Must be non-NULL.
 * @param tlm    Telemetry context to attach, or NULL to detach.
 * @param prefix Probe-name prefix, e.g. "car" or "ch0.car"; at most 21
 *               characters, since "<prefix>.freq_rate" must fit the
 *               31-character probe name.
 * @param decim  Emit every decim-th symbol; >= 1.
 * @return DP_OK, or DP_ERR_INVALID when the prefix is longer than that or
 *         the probe table cannot take all
 *         seven probes (the attach fails whole; the object stays
 *         detached).
 * @code
 * >>> import numpy as np
 * >>> from doppler.track import Costas
 * >>> from doppler.telemetry import Telemetry
 * >>> tlm = Telemetry(1 << 12)
 * >>> c = Costas(bn=0.05, zeta=0.707, tsamps=64)
 * >>> c.set_telemetry(tlm, "car")
 * >>> sorted(tlm.probe_names)
 * ['car.e', 'car.freq', 'car.freq_rate', 'car.lock', 'car.locked', 'car.nco', 'car.order']
 * >>> x = np.ones(64 * 100, dtype=np.complex64)
 * >>> _ = c.steps(x)
 * >>> recs = tlm.read_dict()   # of a value, one per dumped symbol
 * >>> len(recs["car.e"]), len(recs["car.order"])
 * (100, 100)
 * >>> len(recs["car.locked"])   # of a flag, its first and each change
 * 2
 *
 * @endcode
 */
int dp_costas_set_telemetry(dp_costas_state_t *state, dp_tlm_t * tlm, const char * prefix, uint32_t decim);

/**
 * @brief dp_costas_set_telemetry() for a Costas inside another object: its probes
 *        go on an enable that object registered.
 *
 * See dp_dll_set_telemetry_on(), which it is the same as; a
 * composer that dumps the symbols itself (dp_costas_update()) fills
 * dp_costas_tlm_row() into its own rows.
 *
 * @param state  Must be non-NULL.
 * @param tlm    Telemetry context to attach, or NULL to detach.
 * @param prefix Probe-name prefix, as there.
 * @param decim  Emit every decim-th symbol; >= 1.
 * @param enable The composer's enable, 0 for the block's, or DP_TLM_OWN for
 *               what dp_costas_set_telemetry() does.
 * @return As dp_costas_set_telemetry(); also DP_ERR_INVALID on an enable the
 *         context never issued.
 */
int dp_costas_set_telemetry_on(dp_costas_state_t *state, dp_tlm_t *tlm,
                               const char *prefix, uint32_t decim, int enable);
#ifdef __cplusplus
}
#endif

#endif /* COSTAS_CORE_H */
