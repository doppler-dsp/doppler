/**
 * @file boxcar_core.h
 * @brief Boxcar (rectangular) moving-average filter — cf32, fixed window.
 *
 * A sliding-window moving average over the last `len` complex samples: one
 * output per input sample (no rate change). Each step adds the new sample and
 * subtracts the sample leaving the window, so it is O(1) per sample regardless
 * of window length (a running window sum, not a re-summed convolution). The
 * output is the window mean times an optional output `gain`: `gain·(Σ window)/
 * len`. Because the step must multiply by `1/len` anyway, the gain is folded
 * into a single cached `scale = gain/len`, so applying it is free — a
 * composing loop (e.g. a carrier arm with an AGC) can push its gain into the
 * boxcar and avoid a second multiply.
 *
 * The delay ring is a **fixed in-struct array** (`DP_BOXCAR_MAX_LEN`), so the
 * state is pointer-free POD: it embeds by value into a composing object (a
 * carrier loop's I/Q arm, a smoother ahead of a detector) and serializes as a
 * whole-struct snapshot. A window longer than `DP_BOXCAR_MAX_LEN` is rejected at
 * create/init time. (A bounded window sum also stays numerically clean —
 * unlike a never-reset CIC integrator-comb, whose integrator drifts in float.)
 *
 * Until the ring fills (the first `len-1` samples after a reset) the ring
 * holds zeros, so the average is taken over a partial window and the output
 * ramps in.
 *
 * @code
 * >>> import numpy as np
 * >>> from doppler.filter import MovingAverage
 * >>> ma = MovingAverage(2)              # 2-sample window, unit gain
 * >>> ma.steps(np.ones(3, np.complex64)).real.tolist()
 * [0.5, 1.0, 1.0]
 * >>> ma2 = MovingAverage(2, gain=2.0)   # gain folded into the mean
 * >>> ma2.steps(np.ones(3, np.complex64)).real.tolist()
 * [1.0, 2.0, 2.0]
 * @endcode
 */
#ifndef DP_BOXCAR_CORE_H
#define DP_BOXCAR_CORE_H

#include "doppler/clib_common.h"
#include "doppler/dp_state.h"
#include "doppler/jm_perf.h"
#ifdef __cplusplus
extern "C"
{
#endif

  /** Maximum window length in samples (64). The delay ring is a fixed
   * in-struct array so the state stays pointer-free POD (embed-by-value +
   * whole-struct serialization). dp_boxcar_create() rejects a longer window
   * (returns NULL); dp_boxcar_init() clamps it to this value. */
#define DP_BOXCAR_MAX_LEN 64

  /**
   * @brief Boxcar moving-average state (cf32).
   *
   * Pointer-free POD. Allocate with dp_boxcar_create(), or embed by value and
   * dp_boxcar_init(). The accumulator and ring are internal; read `len`/`gain`
   * for the configured window and output gain.
   */
  typedef struct
  {
    size_t len;        /**< window length (1 .. DP_BOXCAR_MAX_LEN).         */
    size_t pos;        /**< ring write index (0 .. len-1).               */
    double inv_len;    /**< cached 1 / len.                              */
    double gain;       /**< output gain applied to the mean.            */
    float  scale;      /**< cached (float)(gain / len) — the per-sample
                            applied multiply.                            */
    float _Complex acc; /**< running sum over the window.                 */
    float _Complex ring[DP_BOXCAR_MAX_LEN]; /**< delay line.                 */
  } dp_boxcar_state_t;

  /**
   * @brief Slide the window by one sample; return the gained moving average.
   *
   * O(1): add @p x, drop the sample leaving the window, return
   * `acc · scale` (= `gain · acc / len`) — one multiply.
   *
   * @param s  Boxcar state. Must be non-NULL.
   * @param x  One input sample.
   * @return The gained window mean after admitting @p x.
   * @code
   * >>> from doppler.filter import MovingAverage
   * >>> ma = MovingAverage(2)   # 2-sample sliding window, unit gain
   * >>> [round(ma.step(v).real, 4) for v in (1 + 0j, 3 + 0j, 3 + 0j)]
   * [0.5, 2.0, 3.0]
   *
   * @endcode
   */
  JM_FORCEINLINE JM_HOT float _Complex
  dp_boxcar_step (dp_boxcar_state_t *s, float _Complex x)
  {
    s->acc += x - s->ring[s->pos];
    s->ring[s->pos] = x;
    if (++s->pos >= s->len)
      s->pos = 0;
    return s->acc * s->scale;
  }

  /**
   * @brief A boxcar state a blob may carry: a window that fits, a write
   *        index inside it.
   *
   * dp_boxcar_step() writes `ring[pos]` BEFORE it wraps `pos`, so a `pos`
   * at or past `DP_BOXCAR_MAX_LEN` writes past the struct, and a `len` above it
   * lets `pos` walk there (#2142). set_state, and any composition that
   * embeds a boxcar by value, refuses a snapshot this rejects.
   *
   * The all-zero state (`len == 0`, `pos == 0`) passes: an embedding holds
   * it until its init runs, and it round-trips like any other. Stepping it
   * writes `ring[0]` only.
   *
   * @param s  Decoded boxcar state. Must be non-NULL.
   * @return Non-zero when `len <= DP_BOXCAR_MAX_LEN` and `pos` is below `len`
   *         (below 1 when `len` is 0).
   */
  JM_FORCEINLINE int
  dp_boxcar_state_ok (const dp_boxcar_state_t *s)
  {
    return s->len <= DP_BOXCAR_MAX_LEN && s->pos < (s->len ? s->len : 1);
  }

  /**
   * @brief Set the output gain; refresh the cached scale.
   * @param s     Boxcar state. Must be non-NULL.
   * @param gain  New output gain (folded into `scale = gain / len`).
   */
  JM_FORCEINLINE void
  dp_boxcar_set_gain (dp_boxcar_state_t *s, double gain)
  {
    s->gain  = gain;
    s->scale = (float)(gain * s->inv_len);
  }

  /**
   * @brief Current output gain.
   * @param s  Boxcar state. Must be non-NULL.
   * @return The gain last set by dp_boxcar_init(), dp_boxcar_create() or
   *         dp_boxcar_set_gain() (a linear multiplier on the window mean).
   */
  JM_FORCEINLINE double
  dp_boxcar_get_gain (const dp_boxcar_state_t *s)
  {
    return s->gain;
  }

  /**
   * @brief Initialise a boxcar in place (no allocation).
   * @param s     State to initialise. Must be non-NULL.
   * @param len   Window length in samples; clamped to
   *              `[1, DP_BOXCAR_MAX_LEN]` (0 becomes 1).
   * @param gain  Output gain (folded into the averaging scale).
   */
  void dp_boxcar_init (dp_boxcar_state_t *s, size_t len, double gain);

  /**
   * @brief Create a boxcar instance.
   * @param len   Window length (1 .. DP_BOXCAR_MAX_LEN; default 4).
   * @param gain  Output gain (default 1.0).
   * @return Heap state, or NULL when @p len is 0 or above DP_BOXCAR_MAX_LEN,
   *         or on allocation failure.
   * @note Caller must call dp_boxcar_destroy() when done.
   */
  dp_boxcar_state_t *dp_boxcar_create (size_t len, double gain);

  /** @brief Destroy a boxcar instance. @param s May be NULL. */
  void dp_boxcar_destroy (dp_boxcar_state_t *s);

  /**
   * @brief Clear the window (zero the ring and the running sum); keep the
   *        configured length and gain.
   *
   * Returns the filter to its just-constructed state: the delay ring and the
   * running window sum are zeroed while @c len and @c gain are preserved, so
   * the next @c len-1 outputs ramp in over a partial window exactly as they did
   * on a fresh instance. Call it at a segment boundary so samples from one
   * capture do not average into an unrelated next one.
   *
   * @param s  Boxcar state. Must be non-NULL.
   * @code
   * >>> import numpy as np
   * >>> from doppler.filter import MovingAverage
   * >>> ma = MovingAverage(2)                         # 2-sample window
   * >>> _ = ma.steps(np.ones(4, np.complex64))        # fill the window
   * >>> ma.reset()                                    # clear it
   * >>> round(ma.step(1 + 0j).real, 4)                # ramps in from empty
   * 0.5
   *
   * @endcode
   */
  void dp_boxcar_reset (dp_boxcar_state_t *s);

  /**
   * @brief Filter a block: write the gained moving average of each sample.
   *
   * Applies dp_boxcar_step() to each input sample in turn, so the window sum and
   * ring carry across the block exactly as they would sample by sample — a
   * stream can be processed in frames of any size with no seam. Immediately
   * after a reset the first @c len-1 outputs average over a partial (still
   * filling) window and ramp in.
   *
   * @param s    Boxcar state. Must be non-NULL.
   * @param x    Input samples.
   * @param out  Output (gained window means); may alias @p x.
   * @param n    Number of samples.
   * @code
   * >>> import numpy as np
   * >>> from doppler.filter import MovingAverage
   * >>> ma = MovingAverage(3)                          # 3-sample window
   * >>> x = np.ones(5, np.complex64)                   # unit step input
   * >>> [round(v, 4) for v in ma.steps(x).real.tolist()]
   * [0.3333, 0.6667, 1.0, 1.0, 1.0]
   *
   * @endcode
   */
  void dp_boxcar_steps (dp_boxcar_state_t *s, const float _Complex *x,
                     float _Complex *out, size_t n);

  /* ── Serializable state (standard bytes interface; see dp_state.h)
   * ────────── Pointer-free POD struct, so a whole-struct snapshot resumes
   * exactly. */
/** FourCC type tag ("BOXC") stamped in a boxcar state blob's header. */
#define DP_BOXCAR_STATE_MAGIC DP_FOURCC ('B', 'O', 'X', 'C')
/** Layout version of the boxcar state blob; a mismatch is rejected. */
#define DP_BOXCAR_STATE_VERSION 1u

  /**
   * @brief Serialized-state byte size.
   * @param s  Boxcar state (unused: the size is fixed).
   * @return `sizeof(dp_state_hdr_t) + sizeof(dp_boxcar_state_t)`; the same
   *         for every instance.
   */
  size_t dp_boxcar_state_bytes (const dp_boxcar_state_t *s);
  /**
   * @brief Serialize the full state into @p blob.
   *
   * Writes the envelope header and a whole-struct snapshot (window length,
   * gain, ring, running sum and write index).
   *
   * @param s     Boxcar state. Must be non-NULL.
   * @param blob  Destination; at least dp_boxcar_state_bytes() bytes.
   */
  void dp_boxcar_get_state (const dp_boxcar_state_t *s, void *blob);
  /**
   * @brief Restore state from a blob written by dp_boxcar_get_state().
   *
   * The whole struct, including the configured length and gain, is replaced
   * by the snapshot, but only when it is one dp_boxcar_state_ok() accepts:
   * the payload is decoded into a temporary first, so nothing is changed if
   * the envelope or the payload is refused.
   *
   * @param s     Boxcar state to overwrite. Must be non-NULL.
   * @param blob  Source blob of dp_boxcar_state_bytes() bytes.
   * @return DP_OK, or DP_ERR_INVALID if the envelope (magic, version,
   *         endianness, size) does not match or the payload is refused.
   */
  int dp_boxcar_set_state (dp_boxcar_state_t *s, const void *blob);

#ifdef __cplusplus
}
#endif

#endif /* BOXCAR_CORE_H */
