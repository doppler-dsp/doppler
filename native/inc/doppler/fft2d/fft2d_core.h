/**
 * @file fft2d_core.h
 * @brief Per-instance 2-D FFT: the rows, then the columns.
 *
 * A 2-D DFT is separable, so it is computed as two passes of 1-D
 * transforms through dp_fft_execute_many_cf32() / _cf64(): the ny rows of
 * length nx into a grid-sized work buffer, then the nx columns of length
 * ny from there into the caller's output.  Each pass is the 1-D engine's
 * own batched path (pffft, SIMD lanes, or pocketfft one at a time),
 * so the 2-D transform is held to the 1-D error bound, twice.  Input and
 * output arrays are flat row-major buffers of length ny*nx; the Python
 * wrapper class reshapes them.  nthreads workers split each pass by
 * rows, then by columns (dp_fft2d_create()).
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
#include "doppler/fft/fft_core.h"

#ifdef __cplusplus
extern "C"
{
#endif

  /**
   * @brief 2-D FFT engine state: a row and a column 1-D engine plus scratch.
   *
   * Every field is set by dp_fft2d_create() and immutable afterward,
   * except the lazily allocated @c work and @c work_trunc.  Allocate with
   * dp_fft2d_create(); free with dp_fft2d_destroy().
   */
  typedef struct
  {
    dp_fft_state_t *row; /**< Length-nx engine for the row pass.    */
    dp_fft_state_t *col; /**< Length-ny engine for the column pass. */
    size_t ny;           /**< Row count.     */
    size_t nx;           /**< Column count.  */
    int sign;            /**< -1 forward, +1 inverse. */
    /** The grid between the two passes: the row pass writes it and the
     *  column pass reads it, because dp_fft_execute_many_*() never writes
     *  over its own input.  Sized for the widest element (CF64) so one
     *  buffer serves both types, and allocated by the first execute. */
    double _Complex *work;
    /** Scratch for a short `out`: a truncating call runs the column pass
     *  into it and copies the prefix.  Allocated lazily -- max_out is
     *  ny*nx on every sized call, which is everything the Python binding
     *  does. */
    double _Complex *work_trunc;
    /** Workers each pass can split across, the calling thread included:
     *  @p nthreads as granted to the smaller of the two 1-D engines.
     *  Fewer than asked only when a worker's plans could not be built. */
    int threads;
  } dp_fft2d_state_t;

  /**
   * @brief Allocate a reusable 2-D FFT engine for a fixed ny×nx grid.
   * A length-nx and a length-ny 1-D engine (dp_fft_create()) are built at
   * construction time; the grid between their passes is allocated by the
   * first execute.  All execute calls accept and return flat row-major arrays of
   * length ny*nx; the Python layer may reshape them with .reshape(ny, nx).
   *
   * @p nthreads workers split each pass: the ny rows, then the nx
   * columns, whole rows or columns each, so the output is byte-identical
   * for every nthreads (dp_fft_create() states the rule).  A pass of 8 or
   * more rows (or columns) is split whatever its size, and one of fewer
   * runs on the caller, so a small grid can be slower with workers than
   * with one; docs/guide/threads.md has the measured sizes.
   *
   * Threads: the execute calls release the Python GIL, so independent
   * instances run in parallel from Python threads. Each instance brings
   * its own @p nthreads workers per pass, so N instances called at once
   * run up to N * nthreads threads. One instance is NOT safe to share
   * between threads: two concurrent calls on it race on its plans,
   * scratch and workers. Use one instance per thread (just-makeit#3073
   * tracks refusing a concurrent call instead).
   *
   * @param ny        Number of rows (outer dimension).
   * @param nx        Number of columns (inner dimension).
   * @param sign      -1 for the forward DFT, +1 for the inverse DFT.
   * @param nthreads  Workers per pass, the caller included: 1 (the
   *                  default) is serial, <= 0 every usable processor.  A
   *                  worker whose plans cannot be built is dropped, never
   *                  a failed create; @c threads says how many there are.
   * @return Heap-allocated state, or NULL if allocation or either plan
   *         build fails.  Free with dp_fft2d_destroy().
   * @code
   * >>> from doppler.spectral import FFT2D
   * >>> import numpy as np
   * >>> fft2d = FFT2D(ny=4, nx=4, sign=-1, nthreads=1)
   * >>> fft2d.ny, fft2d.nx, fft2d.sign, fft2d.threads
   * (4, 4, -1, 1)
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
   * Accuracy, not bits: each bin is within (B(nx) + B(ny)) u sum |x| of the
   * exact 2-D DFT, the sum over the whole grid, u the unit roundoff (2^-24
   * for CF32, 2^-53 for CF64) and B the 1-D bound dp_fft_execute_many_cf32()
   * states.  The rows leave each bin within B(nx) u of its row's sum; the
   * columns add B(ny) u of their input's sum and carry the row errors
   * through a DFT, whose output is at most the sum of its input
   * (docs/design/fft-many-simd.md, first order like B).  Underflow adds
   * at most (B(nx) + B(ny)) 2 nx ny m, m the smallest normal number, as
   * it does there.  B(1024) +
   * B(1024) = 112; 90 x 2046 gives 98 + 64 = 162.  The last bits differ
   * from releases before the separable form, and between platforms.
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
   * @brief 2-D DFT of @p in into @p out (CF64).
   * @p out receives the 2-D DFT of the ny*nx CF64 samples of @p in, which
   * is left unmodified: the same result as dp_fft2d_execute_cf64(), kept
   * for callers written against the copy-then-transform form.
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
   * @brief 2-D DFT of @p in into @p out (CF32).
   * Single-precision variant of dp_fft2d_execute_inplace_cf64(): @p out
   * receives the same result as dp_fft2d_execute_cf32().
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
