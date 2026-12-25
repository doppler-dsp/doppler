/**
 * @file farrow_core.h
 * @brief Farrow fractional-delay interpolator — linear / parabolic / cubic.
 *
 * A selectable-order Lagrange interpolator in Farrow (Horner-in-µ) form — the
 * lean alternative to a full polyphase resampler when all you need is a
 * fractional-delay tap for a timing loop. All three orders share one 4-tap
 * delay line and interpolate at the SAME point — between the two middle taps —
 * so the **group delay is 2 samples regardless of order**, which keeps a driving
 * symbol-timing loop order-agnostic. Push input samples with dp_farrow_push();
 * evaluate the output at a fractional offset µ ∈ `[0,1)` with dp_farrow_eval(). The
 * fractional offset is meant to come from an integer timing NCO (the post-wrap
 * accumulator value), so the timing stays drift-free while only the
 * interpolation itself is floating point.
 *
 * order: 0 = linear (2-tap Lagrange), 1 = parabolic (4-tap symmetric
 *        piecewise-parabolic Farrow, α = 0.5), 2 = cubic (4-tap cubic Lagrange).
 *        All three are symmetric about the interpolation point, so the phase
 *        (delay) response is linear — no timing bias. Linear and cubic are
 *        exact for degree 1 and 3 polynomials; the piecewise-parabolic trades
 *        exactness for a flatter magnitude response than linear at no delay
 *        cost.
 *
 * Lifecycle: dp_farrow_create -> (push / eval / reset)* -> dp_farrow_destroy, or embed
 * by value with dp_farrow_init().
 *
 * @code
 * dp_farrow_state_t f;
 * dp_farrow_init(&f, DP_FARROW_CUBIC);
 * for (size_t i = 0; i < n; i++) dp_farrow_push(&f, x[i]);
 * float _Complex y = dp_farrow_eval(&f, 0.3f);   // x interpolated 0.3 past tap[1]
 * @endcode
 */
#ifndef DP_FARROW_CORE_H
#define DP_FARROW_CORE_H

#include "doppler/clib_common.h"
#include "doppler/jm_perf.h"
#include "doppler/dp_state.h"
#include "doppler/dp_complex.h"
#ifdef __cplusplus
extern "C" {
#endif

/** @brief Interpolator order, passed to dp_farrow_create() / dp_farrow_init().
    */
enum {
    DP_FARROW_LINEAR = 0,    /**< 2-tap linear interpolation between
                               `d[1]` and `d[2]`. */
    DP_FARROW_PARABOLIC = 1, /**< 4-tap symmetric piecewise-parabolic
                               Farrow, alpha = 0.5. */
    DP_FARROW_CUBIC = 2,     /**< 4-tap cubic Lagrange (the Python
                               default). */
};

/**
 * @brief Group delay in samples, identical for every order.
 *
 * All orders interpolate between tap `d[1]` and `d[2]`; `d[3]` is the newest
 * sample, so the interpolation point (at mu = 0) lags the newest input by
 * DP_FARROW_GROUP_DELAY samples.
 */
#define DP_FARROW_GROUP_DELAY 2u

/**
 * @brief Farrow interpolator state (4-tap delay line + order).
 *
 * Public so a timing loop can embed it by value; treat the delay line as
 * internal (drive it through dp_farrow_push / dp_farrow_eval).
 */
typedef struct {
    float _Complex d[4]; /**< delay line, `d[3]` newest.                */
    int order;          /**< DP_FARROW_LINEAR / _PARABOLIC / _CUBIC.      */
} dp_farrow_state_t;

/**
 * @brief Initialise in place: set order, clear the delay line.
 *
 * @param s      State to initialise (e.g. embedded by value).  Must be
 *               non-NULL.
 * @param order  DP_FARROW_LINEAR, DP_FARROW_PARABOLIC or DP_FARROW_CUBIC.  Not
 *               refused here (dp_farrow_create() is the checked door):
 *               dp_farrow_eval() reads any other value as cubic, so init
 *               stores exactly that.  The state then carries an order
 *               dp_farrow_state_ok() accepts, and a round trip of a
 *               stream built from an out-of-range order does not fail on
 *               restore.
 */
JM_FORCEINLINE void
dp_farrow_init (dp_farrow_state_t *s, int order)
{
    s->d[0] = s->d[1] = s->d[2] = s->d[3] = 0.0f;
    s->order = (order == DP_FARROW_LINEAR || order == DP_FARROW_PARABOLIC)
                   ? order
                   : DP_FARROW_CUBIC;
}

/**
 * @brief A Farrow state a blob may carry: one of the three orders.
 *
 * dp_farrow_create() refuses any other order, so a blob carrying one is
 * forged, not a state (#2142). dp_farrow_eval() would read it as cubic. Every
 * set_state that carries a Farrow, by itself or embedded, refuses it.
 *
 * @param s  Decoded Farrow state. Must be non-NULL.
 * @return Non-zero when `order` is DP_FARROW_LINEAR, _PARABOLIC or _CUBIC.
 */
JM_FORCEINLINE int
dp_farrow_state_ok (const dp_farrow_state_t *s)
{
    return s->order >= DP_FARROW_LINEAR && s->order <= DP_FARROW_CUBIC;
}

/**
 * @brief Push one input sample into the delay line (oldest drops out).
 *
 * @param s  State.  Must be non-NULL.
 * @param x  New input sample; becomes `d[3]`.
 */
JM_FORCEINLINE JM_HOT void
dp_farrow_push (dp_farrow_state_t *s, float _Complex x)
{
    s->d[0] = s->d[1];
    s->d[1] = s->d[2];
    s->d[2] = s->d[3];
    s->d[3] = x;
}

/**
 * @brief Interpolate at fractional offset @p mu ∈ `[0,1)` between `d[1]` and `d[2]`.
 *
 * Horner-in-µ evaluation of the order's Lagrange polynomial. µ = 0 returns
 * `d[1]` (= input at i - 2); µ → 1 returns `d[2]`.
 *
 * @param s   State.  Must be non-NULL.
 * @param mu  Fractional offset in `[0,1)`; values outside extrapolate.
 * @return The interpolated sample.  An order other than linear or
 *         parabolic is evaluated as cubic.
 */
JM_FORCEINLINE JM_HOT float _Complex
dp_farrow_eval (const dp_farrow_state_t *s, float mu)
{
    float _Complex d0 = s->d[0], d1 = s->d[1], d2 = s->d[2], d3 = s->d[3];
    if (s->order == DP_FARROW_LINEAR)
        return d1 + mu * (d2 - d1);
    if (s->order == DP_FARROW_PARABOLIC)
        {
            /* symmetric piecewise-parabolic (Farrow, α = 0.5): linear plus a
             * symmetric μ(μ-1) parabolic correction → no delay bias. */
            float _Complex u  = d0 - d1 - d2 + d3;
            float _Complex c2 = 0.5f * u;
            float _Complex c1 = (d2 - d1) - c2;
            return (c2 * mu + c1) * mu + d1;
        }
    /* cubic */
    float _Complex c3 = (1.0f / 6.0f) * (-d0 + 3.0f * d1 - 3.0f * d2 + d3);
    float _Complex c2 = 0.5f * (d0 - 2.0f * d1 + d2);
    float _Complex c1
        = (1.0f / 6.0f) * (-2.0f * d0 - 3.0f * d1 + 6.0f * d2 - d3);
    return ((c3 * mu + c2) * mu + c1) * mu + d1;
}

/**
 * @brief Create a Farrow interpolator.
 * @param order  0 = linear, 1 = parabolic, 2 = cubic; any other value is
 *               refused.  Python takes the string "linear", "parabolic"
 *               or "cubic" (default "cubic").
 * @return Heap-allocated state with a zeroed delay line, or NULL on an
 *         unknown @p order or allocation failure.
 * @note Caller must call dp_farrow_destroy() when done.
 */
dp_farrow_state_t *dp_farrow_create(int order);

/** @brief Destroy a Farrow interpolator.  @param state May be NULL. */
void dp_farrow_destroy(dp_farrow_state_t *state);

/**
 * @brief Clear the interpolator delay line; keep the order.
 *
 * Zeroes the 4-tap delay line so the next block starts from a filling
 * transient again, exactly as a freshly created interpolator would. The
 * order (linear / parabolic / cubic) is preserved, so the same object can be
 * reused across independent bursts without rebuilding the polynomial. Call it
 * between unrelated signal segments to stop the tail of one leaking into the
 * head of the next.
 *
 * @param state  Must be non-NULL.
 *
 * @code
 * >>> from doppler.resample import Farrow
 * >>> import numpy as np
 * >>> f = Farrow(order="cubic")
 * >>> _ = f.delay(np.ones(8, dtype=np.complex64), 0.25)  # leaves state
 * >>> f.reset()                                 # back to pristine
 * >>> x = np.arange(8, dtype=np.complex64)
 * >>> f.delay(x, 0.5)[3:].real.tolist()   # steady part: ramp - 1.5
 * [1.5, 2.5, 3.5, 4.5, 5.5]
 *
 * @endcode
 */
void dp_farrow_reset(dp_farrow_state_t *state);

/**
 * @brief Output capacity hint for dp_farrow_delay().
 *
 * delay() emits exactly one output per input sample, so the caller sizes
 * @p out to the input length; this returns the "caller sizes it" sentinel.
 *
 * @param state  Unused; may be any value.
 * @return Always 0.
 */
size_t dp_farrow_delay_max_out(dp_farrow_state_t *state);
/**
 * @brief Apply a constant fractional delay of @p mu samples to a CF32 block.
 *
 * Pushes each input sample through the delay line and evaluates the
 * interpolator at the same fixed offset, so the whole block is delayed by a
 * constant, non-integer amount. Output sample i is the input interpolated at
 * `i - group_delay + mu`, i.e. the stream shifted later by
 * `group_delay - mu` samples; the first @c group_delay outputs are the
 * delay-line filling transient and should be discarded. Because the offset is
 * held constant this is the open-loop use of the interpolator — a timing loop
 * instead steers @c mu per sample via dp_farrow_push()/dp_farrow_eval().
 *
 * @param state    Pointer to a valid dp_farrow_state_t.
 * @param x        CF32 input samples.
 * @param x_len    Number of input samples.
 * @param mu       Fractional delay in samples; the offset in `[0,1)` into the
 *                 interpolation interval (values outside extrapolate).
 * @param out      Output buffer; one output per input sample.
 * @param max_out  Capacity of @p out in samples.  Processing stops once it
 *                 is full: inputs past it are not pushed.
 * @return Number of samples written to @p out, `min(x_len, max_out)`;
 *         from Python, the CF32 output array (same length as @p x), each
 *         sample delayed by `group_delay - mu`.
 *
 * @code
 * >>> from doppler.resample import Farrow
 * >>> import numpy as np
 * >>> f = Farrow(order="cubic")
 * >>> x = np.arange(8, dtype=np.complex64)   # a ramp: exact interp
 * >>> y = f.delay(x, 0.5)                  # delay group_delay - 0.5
 * >>> [round(float(v.real), 4) for v in y]  # first 2 are transient
 * [0.0, -0.0625, 0.4375, 1.5, 2.5, 3.5, 4.5, 5.5]
 *
 * @endcode
 */
size_t dp_farrow_delay(dp_farrow_state_t *state, const float _Complex *x, size_t x_len, double mu, float _Complex *out, size_t max_out);
/**
 * @brief Group delay of the interpolator, in samples.
 *
 * The same for every order, since all three interpolate between the two
 * middle taps.
 *
 * @param state  Unused; may be any value.
 * @return DP_FARROW_GROUP_DELAY (2).
 */
size_t dp_farrow_get_group_delay(const dp_farrow_state_t *state);
/* ── Serializable state (standard bytes interface; see dp_state.h) ──────────
 * Whole-struct POD snapshot (pointer-free); the 4-tap delay line + order resume exactly into an
 * identically-built instance. */
/** @brief Envelope magic ("FRRW") identifying a Farrow state blob. */
#define DP_FARROW_STATE_MAGIC DP_FOURCC ('F', 'R', 'R', 'W')
/** @brief Layout version of the Farrow state blob. */
#define DP_FARROW_STATE_VERSION 1u
/**
 * @brief Size in bytes of the blob dp_farrow_get_state() writes.
 * @param state  Must be non-NULL (the size does not depend on it).
 * @return `sizeof(dp_state_hdr_t) + sizeof(dp_farrow_state_t)`.
 */
size_t dp_farrow_state_bytes (const dp_farrow_state_t *state);
/**
 * @brief Serialize the whole state struct (delay line and order).
 * @param state  Must be non-NULL.
 * @param[out] blob  Caller-owned buffer of at least dp_farrow_state_bytes()
 *                   bytes.
 */
void   dp_farrow_get_state (const dp_farrow_state_t *state, void *blob);
/**
 * @brief Restore the whole state struct (delay line and order) from
 *        @p blob.
 *
 * The envelope is validated first; on rejection @p state is unchanged.
 *
 * @param state  Must be non-NULL.
 * @param blob   A blob produced by dp_farrow_get_state().
 * @return DP_OK, or DP_ERR_INVALID if the magic, version, endianness or
 *         size in the envelope does not match.
 */
int    dp_farrow_set_state (dp_farrow_state_t *state, const void *blob);

#ifdef __cplusplus
}
#endif

#endif /* FARROW_CORE_H */
