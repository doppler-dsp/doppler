/**
 * @file fft2d_core.h
 * @brief Per-instance 2-D FFT using pocketfft directly.
 *
 * Holds two pocketfft plans — one CF64, one CF32 — for an ny × nx row-major
 * transform.  Input and output arrays are flat buffers of length ny*nx;
 * the Python wrapper class reshapes them.  nthreads is accepted for API
 * compatibility but ignored.
 *
 * Lifecycle:
 * @code
 * dp_fft2d_state_t *fft = dp_fft2d_create(64, 64, -1, 1);
 * double _Complex out[64 * 64];
 * dp_fft2d_execute_cf64(fft, in, 64 * 64, out, 64 * 64);
 * dp_fft2d_destroy(fft);
 * @endcode
 */
#ifndef DP_FFT2D_CORE_H
#define DP_FFT2D_CORE_H

#include "doppler/clib_common.h"
#include "doppler/pocketfft/pocketfft.h"

#ifdef __cplusplus
extern "C"
{
#endif

  /**
   * @brief 2-D FFT engine state: two fixed ny x nx plans plus scratch.
   *
   * Every field is set by dp_fft2d_create() and immutable afterward,
   * except the lazily allocated @c work_trunc.  Allocate with
   * dp_fft2d_create(); free with dp_fft2d_destroy().
   */
  typedef struct
  {
    pocketfft_plan *plan_f64; /**< CF64 2-D plan. */
    pocketfft_plan *plan_f32; /**< CF32 2-D plan. */
    size_t ny;                /**< Row count.     */
    size_t nx;                /**< Column count.  */
    int sign;                 /**< -1 forward, +1 inverse. */
    /** Scratch for a short `out`.  A pocketfft 2-D plan is fixed at
     *  ny*nx and writes the whole surface, so it cannot be pointed at a
     *  smaller buffer; a truncating call transforms here and copies the
     *  prefix.  Sized for the widest element (CF64) so one buffer serves
     *  both plans, and allocated lazily -- max_out is ny*nx on every
     *  sized call, which is everything the Python binding does. */
    double _Complex *work_trunc;
  } dp_fft2d_state_t;

  /**
   * @brief Allocate a reusable 2-D FFT engine for a fixed ny×nx grid.
   * Two pocketfft 2-D plans are built at construction time — one CF64, one
   * CF32.  All execute calls accept and return flat row-major arrays of
   * length ny*nx; the Python layer may reshape them with .reshape(ny, nx).
   * @p nthreads is accepted for API parity but ignored.
   * Threads: the execute calls release the Python GIL, so independent
   * instances run in parallel from Python threads. One instance is NOT
   * safe to share between threads: two concurrent calls on it race on
   * its plan and scratch. Use one instance per thread (just-makeit#3073
   * tracks refusing a concurrent call instead).
   *
   * @param ny        Number of rows (outer dimension).
   * @param nx        Number of columns (inner dimension).
   * @param sign      -1 for the forward DFT, +1 for the inverse DFT.
   * @param nthreads  Accepted for API compatibility; ignored.
   * @return Heap-allocated state, or NULL if allocation or either plan
   *         build fails.  Free with dp_fft2d_destroy().
   * @code
   * >>> from doppler.spectral import FFT2D
   * >>> import numpy as np
   * >>> fft2d = FFT2D(ny=4, nx=4, sign=-1, nthreads=1)
   * >>> fft2d.ny, fft2d.nx, fft2d.sign
   * (4, 4, -1)
   * >>> x = np.zeros(16, dtype=np.complex64); x[0] = 1.0
   * >>> out = fft2d.execute_cf32(x)
   * >>> out.shape, out.dtype
   * ((16,), dtype('complex64'))
   * >>> bool(np.allclose(out, 1.0))
   * True
   * @endcode
   */
  dp_fft2d_state_t *dp_fft2d_create (size_t ny, size_t nx, int sign, int nthreads);

  /** @brief Destroy and free an fft2d instance. @param state May be NULL. */
  void dp_fft2d_destroy (dp_fft2d_state_t *state);

  /**
   * @brief No-op reset (plans are immutable after creation).
   * @param state  Unused; may be any value.
   */
  void dp_fft2d_reset (dp_fft2d_state_t *state);

  /**
   * @brief Output capacity dp_fft2d_execute_cf64() needs.
   * @param state  Must be non-NULL.
   * @return ny * nx samples.
   */
  size_t dp_fft2d_execute_cf64_max_out (dp_fft2d_state_t *state);

  /**
   * @brief Compute an out-of-place 2-D DFT on a double-precision complex grid.
   * @p in is a flat row-major CF64 array of length ny*nx.  The output is
   * written to the caller-supplied @p out buffer (also ny*nx); the two must
   * not alias.  The transform is unnormalised.
   *
   * @param state  Allocated FFT2D engine (non-NULL).
   * @param in     Flat row-major CF64 input, length ny*nx.
   * @param n_in   Number of input samples; must equal ny*nx; else REFUSED.
   * @param out    Flat row-major CF64 output, length >= ny*nx (caller-allocated).
   * @param max_out Capacity of @p out in samples.  Normally ny*nx; if it is
   *                smaller the first max_out samples of the transform are
   *                written and the rest is discarded.
   * @return min(ny*nx, max_out) samples.
   *          If @p n_in is not the required length the call is REFUSED with
   *          nothing read, written or counted: SIZE_MAX in C, ValueError
   *          in Python (#1925).
   * @code
   * >>> from doppler.spectral import FFT2D
   * >>> import numpy as np
   * >>> fft2d = FFT2D(ny=4, nx=4, sign=-1)
   * >>> x = np.zeros(16, dtype=np.complex128); x[0] = 1.0
   * >>> out = fft2d.execute_cf64(x)
   * >>> out.shape, out.dtype
   * ((16,), dtype('complex128'))
   * >>> bool(np.allclose(out, 1.0))
   * True
   * @endcode
   */
  size_t dp_fft2d_execute_cf64 (dp_fft2d_state_t *state, const double _Complex *in,
                             size_t n_in, double _Complex *out,
                             size_t max_out);

  /**
   * @brief Output capacity dp_fft2d_execute_cf32() needs.
   * @param state  Must be non-NULL.
   * @return ny * nx samples.
   */
  size_t dp_fft2d_execute_cf32_max_out (dp_fft2d_state_t *state);

  /**
   * @brief Compute an out-of-place 2-D DFT on a single-precision complex grid.
   * Single-precision variant of dp_fft2d_execute_cf64().  Accepts and returns
   * flat row-major CF32 arrays of length ny*nx.  Output is unnormalised;
   * @p in and @p out must not alias.
   *
   * @param state  Allocated FFT2D engine (non-NULL).
   * @param in     Flat row-major CF32 input, length ny*nx.
   * @param n_in   Number of input samples; must equal ny*nx; else REFUSED.
   * @param out    Flat row-major CF32 output, length >= ny*nx (caller-allocated).
   * @param max_out Capacity of @p out in samples.  Normally ny*nx; if it is
   *                smaller the first max_out samples of the transform are
   *                written and the rest is discarded.
   * @return min(ny*nx, max_out) samples.
   *          If @p n_in is not the required length the call is REFUSED with
   *          nothing read, written or counted: SIZE_MAX in C, ValueError
   *          in Python (#1925).
   * @code
   * >>> from doppler.spectral import FFT2D
   * >>> import numpy as np
   * >>> fft2d = FFT2D(ny=4, nx=4, sign=-1)
   * >>> x = np.zeros(16, dtype=np.complex64); x[0] = 1.0
   * >>> out = fft2d.execute_cf32(x)
   * >>> out.shape, out.dtype
   * ((16,), dtype('complex64'))
   * >>> bool(np.allclose(out, 1.0))
   * True
   * @endcode
   */
  size_t dp_fft2d_execute_cf32 (dp_fft2d_state_t *state, const float _Complex *in,
                             size_t n_in, float _Complex *out,
                             size_t max_out);

  /**
   * @brief Output capacity dp_fft2d_execute_inplace_cf64() needs.
   * @param state  Must be non-NULL.
   * @return ny * nx samples.
   */
  size_t dp_fft2d_execute_inplace_cf64_max_out (dp_fft2d_state_t *state);

  /**
   * @brief Copy @p in into @p out, then transform @p out in-place (CF64 2-D).
   * The ny*nx CF64 samples from @p in are first memcpy'd to @p out; the 2-D
   * DFT is then applied to @p out in-place.  @p in is left unmodified.
   * Useful when the caller owns @p out and wants to preserve @p in.
   *
   * @param state  Allocated FFT2D engine (non-NULL).
   * @param in     Source, ny*nx CF64 flat row-major; not modified.
   * @param n_in   Number of input samples; must equal ny*nx; else REFUSED.
   * @param out    Destination, length >= ny*nx; must not alias in.
   * @param max_out Capacity of @p out in samples.  Normally ny*nx; if it is
   *                smaller the copy-and-transform happens in scratch and
   *                only the first max_out samples reach @p out.
   * @return min(ny*nx, max_out) samples.
   *          If @p n_in is not the required length the call is REFUSED with
   *          nothing read, written or counted: SIZE_MAX in C, ValueError
   *          in Python (#1925).
   * @code
   * >>> from doppler.spectral import FFT2D
   * >>> import numpy as np
   * >>> fft2d = FFT2D(ny=4, nx=4, sign=-1)
   * >>> x = np.zeros(16, dtype=np.complex128); x[0] = 1.0
   * >>> out = fft2d.execute_inplace_cf64(x)
   * >>> bool(np.allclose(out, 1.0))
   * True
   * @endcode
   */
  size_t dp_fft2d_execute_inplace_cf64 (dp_fft2d_state_t *state,
                                     const double _Complex *in, size_t n_in,
                                     double _Complex *out, size_t max_out);

  /**
   * @brief Output capacity dp_fft2d_execute_inplace_cf32() needs.
   * @param state  Must be non-NULL.
   * @return ny * nx samples.
   */
  size_t dp_fft2d_execute_inplace_cf32_max_out (dp_fft2d_state_t *state);

  /**
   * @brief Copy @p in into @p out, then transform @p out in-place (CF32 2-D).
   * Single-precision variant of dp_fft2d_execute_inplace_cf64().  Copies
   * ny*nx CF32 samples then applies the CF32 2-D pocketfft plan to @p out.
   *
   * @param state  Allocated FFT2D engine (non-NULL).
   * @param in     Source, ny*nx CF32 flat row-major; not modified.
   * @param n_in   Number of input samples; must equal ny*nx; else REFUSED.
   * @param out    Destination, length >= ny*nx; must not alias in.
   * @param max_out Capacity of @p out in samples.  Normally ny*nx; if it is
   *                smaller the copy-and-transform happens in scratch and
   *                only the first max_out samples reach @p out.
   * @return min(ny*nx, max_out) samples.
   *          If @p n_in is not the required length the call is REFUSED with
   *          nothing read, written or counted: SIZE_MAX in C, ValueError
   *          in Python (#1925).
   * @code
   * >>> from doppler.spectral import FFT2D
   * >>> import numpy as np
   * >>> fft2d = FFT2D(ny=4, nx=4, sign=-1)
   * >>> x = np.zeros(16, dtype=np.complex64); x[0] = 1.0
   * >>> out = fft2d.execute_inplace_cf32(x)
   * >>> bool(np.allclose(out, 1.0))
   * True
   * @endcode
   */
  size_t dp_fft2d_execute_inplace_cf32 (dp_fft2d_state_t *state,
                                     const float _Complex *in, size_t n_in,
                                     float _Complex *out, size_t max_out);

#ifdef __cplusplus
}
#endif

#endif /* FFT2D_CORE_H */
