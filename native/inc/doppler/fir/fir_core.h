/**
 * @file fir_core.h
 * @brief Direct-form FIR filter — real-tap and complex-tap variants.
 *
 * Two constructors select the tap type at creation time:
 *
 *   dp_fir_create()      — complex CF32 taps (general case)
 *   dp_fir_create_real() — real float taps   (1 FMA/tap; use for real-valued
 * designs)
 *
 * All execute functions accept CF32 input and write CF32 output.
 * The internal scratch buffer (delay + input) is allocated lazily on the
 * first execute call and grown as needed.
 *
 * @code
 * float taps[63] = { ... };
 * dp_fir_state_t *fir = dp_fir_create_real(taps, 63);
 * float _Complex out[4096];
 * dp_fir_execute(fir, signal, 4096, out);
 * dp_fir_destroy(fir);
 * @endcode
 */
#ifndef DP_FIR_CORE_H
#define DP_FIR_CORE_H

#include "doppler/clib_common.h"
#include "doppler/dp_state.h"
#include "doppler/jm_perf.h"

#include "doppler/dp_complex.h"
#include <stddef.h>

#ifdef __cplusplus
extern "C"
{
#endif

  /**
   * @brief Direct-form FIR filter state (opaque to callers; use the API).
   *
   * Exactly one of @c taps / @c rtaps is non-NULL, chosen by the
   * constructor. Config (taps, num_taps) is fixed at create; the delay line
   * is the only running state; the scratch buffer is a reusable workspace.
   */
  typedef struct
  {
    /** Complex tap copy, num_taps long; NULL for a real-tap filter. Config,
     *  set by dp_fir_create(). */
    float _Complex *taps;
    /** Real tap copy, num_taps long; NULL for a complex-tap filter. Config,
     *  set by dp_fir_create_real(). */
    float *rtaps;
    /** Delay line: the last num_taps - 1 inputs, oldest first. Running
     *  state, written by every execute/dp_fir_step call and zeroed by
     *  dp_fir_reset(); NULL when num_taps == 1. */
    float _Complex *delay;
    /** Workspace laid out `[delay | input | zero pad]`; allocated on the
     *  first dp_fir_execute() and grown (never shrunk) as blocks grow. */
    float _Complex *scratch;
    /** Allocated length of @c scratch in complex samples (0 until the
     *  first dp_fir_execute()). */
    size_t scratch_cap;
    /** Filter length in taps (>= 1). Config, fixed at create. */
    size_t num_taps;
  } dp_fir_state_t;

  /**
   * @brief Single-sample direct-form FIR step (inline composition API).
   *
   * Filters one sample and advances the delay line: returns
   * `y = sum_k h[k] * x[n-k]` and shifts @p x into the length-`num_taps-1`
   * delay line (dropping the oldest sample). This is the per-sample counterpart
   * to dp_fir_execute() — a tracking receiver inlines it into its own sample loop
   * (e.g. a matched filter feeding a symbol-timing loop) where dp_fir_execute()'s
   * block interface cannot. It mirrors dp_fir_execute()'s real-tap scalar
   * accumulation term for term, so a dp_fir_step() stream matches dp_fir_execute() to
   * within floating-point rounding: equal in exact arithmetic; a contracted FMA
   * can differ by ~1 ULP across translation units, and dp_fir_execute() on a
   * multi-sample block can differ a little more from SIMD reassociation. Cost is
   * `num_taps` MACs plus an O(num_taps) delay-line shift per sample.
   *
   * @note **Real-tap filters only** (dp_fir_create_real). Pulse-shape matched
   *   filters — RRC, raised-cosine, integrate-and-dump — are real-valued, which
   *   is the streaming use case this serves; a complex-tap variant would add a
   *   complex MAC branch and is left until a consumer needs it.
   *
   * @param s  Real-tap filter state (dp_fir_create_real).  Must be non-NULL.
   * @param x  One input sample.
   * @return The filtered output sample.
   *
   * @note C only: the body uses the C99 complex library, which C++ does not
   *   have (dp_complex.h, "From C++"). A C++ caller uses dp_fir_execute().
   */
#ifndef __cplusplus
  JM_FORCEINLINE JM_HOT float _Complex
  dp_fir_step (dp_fir_state_t *s, float _Complex x)
  {
    size_t               M = s->num_taps;
    const float _Complex *d = s->delay;  /* length M-1 (NULL when M == 1) */
    const float         *h = s->rtaps;  /* real taps (dp_fir_create_real)   */
    float                re = 0.0f, im = 0.0f;
    for (size_t k = 0; k < M; k++)
      {
        float _Complex cf = (k == 0) ? x : d[M - 1 - k];
        re += h[k] * crealf (cf);
        im += h[k] * cimagf (cf);
      }
    if (M > 1)
      {
        float _Complex *dl = s->delay; /* shift left, append x as newest */
        for (size_t i = 0; i + 2 < M; i++)
          dl[i] = dl[i + 1];
        dl[M - 2] = x;
      }
    return CMPLXF (re, im);
  }
#endif /* !__cplusplus */

  /**
   * @brief Create a FIR filter from complex CF32 tap coefficients.
   * Implements a direct-form FIR convolution: `y[n]` = sum_k `h[k]`*`x[n-k]`.
   * The tap array is copied at creation; the caller may free it afterward.
   * Use dp_fir_create_real() instead when all imaginary parts are zero —
   * that path costs 1 FMA/tap versus 2 FMA + permute + mul here.
   * @param taps     Array of taps_len CF32 coefficients (I+jQ each), copied.
   * @param taps_len Filter length (>= 1).
   * @return Heap-allocated state, or NULL on allocation failure.
   * @code
   * >>> import numpy as np
   * >>> from doppler.filter import FIR
   * >>> taps = np.array([0.25+0j, 0.5+0j, 0.25+0j], dtype=np.complex64)
   * >>> fir = FIR(taps)
   * >>> fir.num_taps
   * 3
   * >>> fir.is_real
   * False
   * @endcode
   */
  dp_fir_state_t *dp_fir_create (const float _Complex *taps, size_t taps_len);

  /**
   * @brief Create a FIR filter from real float tap coefficients.
   *
   * Real taps cost 1 FMA/tap instead of 2 FMA + permute + mul.
   * Use for filters designed with e.g. scipy.signal.firwin.
   *
   * @param taps      Pointer to num_taps real tap coefficients (copied).
   * @param num_taps  Filter length (>= 1).
   * @return Heap-allocated state, or NULL on allocation failure.
   */
  dp_fir_state_t *dp_fir_create_real (const float *taps, size_t num_taps);

  /**
   * @brief Zero the delay line; preserve taps and scratch capacity.
   * After a reset the filter behaves identically to a freshly constructed
   * instance of the same length, without paying the allocation cost again.
   * Call this between unrelated signal segments to prevent inter-segment
   * leakage through the delay line.
   * @param state Filter state. Must be non-NULL.
   * @code
   * >>> import numpy as np
   * >>> from doppler.filter import FIR
   * >>> taps = np.array([0.25+0j, 0.5+0j, 0.25+0j], dtype=np.complex64)
   * >>> fir = FIR(taps)
   * >>> x = np.array([1+0j, 0+0j, 0+0j], dtype=np.complex64)
   * >>> _ = fir.execute(x)
   * >>> fir.reset()
   * >>> y = fir.execute(x)
   * >>> [round(float(v.real), 4) for v in y]
   * [0.25, 0.5, 0.25]
   * @endcode
   */
  void dp_fir_reset (dp_fir_state_t *state);

  /* Serializable state (standard bytes interface; see dp_state.h): the delay
   * line (num_taps-1 samples) after the envelope; taps/scratch are config. */
  /** State-blob magic ("FIR_") checked by dp_fir_set_state(). */
#define DP_FIR_STATE_MAGIC DP_FOURCC ('F', 'I', 'R', '_')
  /** State-blob layout version; bumped whenever the payload changes. */
#define DP_FIR_STATE_VERSION 1u

  /** @brief Bytes dp_fir_get_state() writes for @p state (envelope + payload).
   *  @param state Filter state. Must be non-NULL.
   *  @return sizeof(dp_state_hdr_t) + (num_taps - 1) * sizeof(float _Complex);
   *          just the header when num_taps == 1. */
  size_t dp_fir_state_bytes (const dp_fir_state_t *state);
  /** @brief Serialize @p state's delay line into @p blob.
   *  @param state Filter state. Must be non-NULL.
   *  @param[out] blob  Destination of at least dp_fir_state_bytes(state)
   *               bytes. */
  void dp_fir_get_state (const dp_fir_state_t *state, void *blob);
  /** @brief Restore the delay line from @p blob (same num_taps).
   *  The taps are not in the blob: restore into a filter built with the same
   *  taps, or the output continues with the new filter's response.
   *  @param state Filter state to overwrite. Must be non-NULL.
   *  @param[in] blob  Blob from dp_fir_get_state() on a filter of the same
   *               length.
   *  @return DP_OK, or DP_ERR_INVALID if the blob's envelope rejects (wrong
   *          magic, version, endianness or size); @p state is then
   *          unchanged. */
  int dp_fir_set_state (dp_fir_state_t *state, const void *blob);

  /**
   * @brief Release all heap resources owned by the filter state.
   * Frees the tap array, delay line, and scratch buffer, then the state
   * struct itself.  Passing NULL is a no-op.  The Python wrapper calls
   * this automatically in __del__ and __exit__; call it explicitly only
   * when you want deterministic resource release before GC.
   * @param state Filter state from dp_fir_create() or dp_fir_create_real(),
   *              or NULL.
   * @code
   * >>> import numpy as np
   * >>> from doppler.filter import FIR
   * >>> taps = np.array([0.25+0j, 0.5+0j, 0.25+0j], dtype=np.complex64)
   * >>> with FIR(taps) as fir:
   * ...     y = fir.execute(1.0+0j)
   * ...     y.dtype
   * dtype('complex64')
   * @endcode
   */
  void dp_fir_destroy (dp_fir_state_t *state);

  /**
   * @brief Number of tap coefficients supplied at creation.
   * The filter length M; the delay line holds M - 1 samples. For a
   * linear-phase (symmetric) design the group delay is (M - 1) / 2 samples.
   * @param state Filter state. Must be non-NULL.
   * @return Filter length in taps (>= 1).
   * @code
   * >>> import numpy as np
   * >>> from doppler.filter import FIR
   * >>> taps = np.array([0.25+0j, 0.5+0j, 0.25+0j], dtype=np.complex64)
   * >>> FIR(taps).num_taps
   * 3
   * @endcode
   */
  size_t dp_fir_get_num_taps (const dp_fir_state_t *state);

  /**
   * @brief True when the filter was created with real-valued tap coefficients.
   * Real-tap filters (dp_fir_create_real) use a cheaper inner loop: 1 FMA/tap
   * versus the 2 FMA + lane permute required for complex multiplication.
   * Use this flag to confirm which constructor path was used at runtime.
   * @param state Filter state. Must be non-NULL.
   * @return 1 if built by dp_fir_create_real(), 0 if by dp_fir_create().
   * @code
   * >>> import numpy as np
   * >>> from doppler.filter import FIR
   * >>> taps = np.array([0.25+0j, 0.5+0j, 0.25+0j], dtype=np.complex64)
   * >>> FIR(taps).is_real
   * False
   * @endcode
   */
  int dp_fir_get_is_real (const dp_fir_state_t *state);

  /**
   * @brief The filter's response to a constant input: the sum of its taps.
   *
   * Computed from the stored coefficients, so a caller — or a gate — can ask
   * what gain this filter contributes without running a signal through it. A
   * complex-tap filter's DC response is itself complex; this returns its real
   * part, which is the whole answer for the real-tap case that unity-gain
   * questions are usually about.
   *
   * @param state State. Must be non-NULL.
   * @return Sum of the taps (real part for a complex-tap filter).
   *
   * @code
   * float h[3] = { 0.25f, 0.5f, 0.25f };
   * dp_fir_state_t *f = dp_fir_create_real (h, 3);
   * printf ("%.4f\n", dp_fir_dc_gain (f));   // 1.0000
   * dp_fir_destroy (f);
   * @endcode
   */
  double dp_fir_dc_gain (const dp_fir_state_t *state);

  /**
   * @brief Always 0 -- FIR is a 1:1 transform, not a bounded-capacity one.
   *
   * dp_fir_execute() always writes exactly n_in samples; there is no
   * call-independent upper bound smaller than the input length for this
   * function to report. An `out=` buffer must be sized to exactly
   * `len(x)`, not to this function's return value.
   *
   * @param state Filter state (unused).
   * @return 0, always.
   */
  size_t dp_fir_execute_max_out (dp_fir_state_t *state);

  /**
   * @brief Filter n_in CF32 samples and write the results to out.
   * Each output sample is the inner product of the tap vector with the
   * current delay line.  The delay line is updated with each input sample
   * so state carries over across successive calls — process frames of any
   * size without gaps or overlap.  The scratch buffer is grown lazily on
   * the first call and reused on subsequent calls of the same size.
   * @param state Filter state (delay line + taps).
   * @param in    Input array of n_in CF32 samples.
   * @param n_in  Number of input samples to process.
   * @param out   Output buffer; caller must provide space for n_in CF32 values.
   * @return      Number of output samples written: n_in on success; 0 if any
   *              pointer is NULL, n_in is 0, or growing the scratch buffer
   *              fails (state is then unchanged).
   * @code
   * >>> import numpy as np
   * >>> from doppler.filter import FIR
   * >>> taps = np.array([0.25+0j, 0.5+0j, 0.25+0j], dtype=np.complex64)
   * >>> fir = FIR(taps)
   * >>> x = np.array([1+0j, 0+0j, 0+0j], dtype=np.complex64)
   * >>> y = fir.execute(x)
   * >>> y.dtype
   * dtype('complex64')
   * >>> y.shape
   * (3,)
   * >>> [round(float(v.real), 4) for v in y]
   * [0.25, 0.5, 0.25]
   * @endcode
   */
  size_t dp_fir_execute (dp_fir_state_t *state, const float _Complex *in, size_t n_in,
                      float _Complex *out);

#ifdef __cplusplus
}
#endif

#endif /* FIR_CORE_H */
