/**
 * @file fft_core.h
 * @brief Per-instance 1-D FFT using pocketfft directly.
 *
 * Holds two pocketfft plans — one for CF64, one for CF32 — allocated at
 * create time for the requested transform length and sign.  One transform
 * runs on one thread; dp_fft_execute_many_cf32() / _cf64() split a batch of
 * sequences across up to nthreads workers (see dp_fft_create()).
 *
 * Lifecycle:
 * @code
 * #include "doppler/fft/fft_core.h"
 * static double _Complex in[1024] = { 1 }, out[1024];
 * dp_fft_state_t *fft = dp_fft_create(1024, -1, 1);
 * dp_fft_execute_cf64(fft, in, 1024, out, 1024);
 * dp_fft_destroy(fft);
 * @endcode
 */
#ifndef DP_FFT_CORE_H
#define DP_FFT_CORE_H

#include "doppler/clib_common.h"
#include "doppler/dp_parallel.h"
#include "doppler/pocketfft/pocketfft.h"

#ifdef __cplusplus
extern "C"
{
#endif

  /**
   * @brief FFT engine state: two fixed-length pocketfft plans (CF64, CF32)
   *        plus a lazily allocated truncation scratch.
   *
   * Every field but @c work_trunc and the @c many_ scratch is config set
   * at dp_fft_create(); the scratch is allocated by the first call that
   * needs it and holds nothing between calls.  Allocate with
   * dp_fft_create().
   */
  typedef struct dp_fft_state
  {
    dp_pocketfft_plan *plan_f64; /**< CF64 1-D plan. */
    dp_pocketfft_plan *plan_f32; /**< CF32 1-D plan. */
    size_t n;                 /**< Transform length (samples). */
    int sign;                 /**< -1 forward, +1 inverse.    */
    /** Internal, not part of the API: a CF32 batch of at most this many
     *  packed adjacent sequences runs one sequence at a time
     *  (fft_private.h, DP_FFT_MANY_ALONE).  Set from there by
     *  dp_fft_create(); the error bound holds at any value, so a test or
     *  a bench may overwrite it.  A column count below
     *  DP_FFT_MANY_LANES (a static assert holds the constant there), so
     *  an unsigned int is wide enough, and it fills the padding after
     *  @c sign, so the struct keeps its size.  Grown by a size_t at the
     *  end, it cost CF64 column batches 1 to 2.5% on x86-64 (#3788). */
    unsigned many_alone;
    /** Scratch for a short `out`.  A pocketfft plan is fixed at n and
     *  writes all n bins, so it cannot be pointed at a smaller buffer;
     *  a truncating call transforms here and copies the prefix.  Sized
     *  for the widest element (CF64) so one buffer serves both plans.
     *  Allocated lazily -- max_out is n on every sized call, which is
     *  everything the Python binding and every in-tree caller does. */
    double _Complex *work_trunc;
    /** Internal: dp_fft_execute_many_cf32()/_cf64() scratch, the gather
     *  buffer (sequences zero-padded to n, side by side) and, for a strided
     *  @p out, the transformed buffer scattered from (not for CF64 lanes,
     *  which scatter from the gather itself).  Both are allocated by
     *  the first call that needs them and hold nothing between calls but
     *  zeros past many_hi. */
    void  *many_in;       /**< gather buffer, many_bytes long        */
    void  *many_out;      /**< scatter buffer, many_bytes long       */
    size_t many_bytes;    /**< bytes in each buffer                  */
    size_t many_hi;       /**< elements per column possibly non-zero */
    size_t many_es;       /**< element size many_hi counts in        */
    /** Internal, not part of the API: sequences gathered side by side,
     *  for a CF32 (8 B) element (a CF64 call uses half).  Set from
     *  fft_private.h by dp_fft_create(); the error bound holds at any
     *  value, so a test or a bench may overwrite it. */
    size_t many_gather;
    /** Workers dp_fft_execute_many_cf32() / _cf64() can split a batch
     *  across, the calling thread included: @p nthreads as granted at
     *  create.  Fewer than asked only when a worker's plans could not be
     *  built; 1 means every call runs on the caller. */
    int threads;
    /** Internal, not part of the API: 1 when the last accepted
     *  dp_fft_execute_many_cf32() / _cf64() call decided to run its
     *  sequences one at a time (many_alone), else 0, an empty batch
     *  included.  It records the decision, not how the call then ran;
     *  that one at a time is a batch of one per column is held by the
     *  bytes and the bench rows.  Like @c last_shares, it exists for the
     *  test that pins the decision and for diagnosis.  It fills the
     *  padding after @c threads, so no field moves (#3788). */
    int last_alone;
    /** Internal: the persistent helpers (dp_parallel.h); NULL when
     *  @c threads is 1. */
    dp_pool_t *pool;
    /** Internal: one engine per helper, @c threads - 1 of them, each with
     *  its own plans and gather scratch (a plan writes per-call buffers,
     *  so two threads can never share one).  Worker 0 is this state. */
    struct dp_fft_state **sub;
    /** Internal, not part of the API: the shares the last accepted
     *  dp_fft_execute_many_cf32() / _cf64() call ran in, 1 when it ran
     *  on the caller alone (an empty batch included), 0 before any.  It
     *  exists for the test that pins the split decision and for
     *  diagnosis; @c threads is what was granted, this is what a call
     *  used, never more than @c threads. */
    size_t last_shares;
  } dp_fft_state_t;

  /**
   * @brief Allocate a reusable 1-D FFT engine for a fixed length and sign.
   * Two pocketfft plans are created at construction time — one for CF64 and
   * one for CF32 — so execute calls carry no plan-setup overhead.  The same
   * instance may be called repeatedly for independent input vectors of the
   * same length.
   *
   * @p nthreads workers split dp_fft_execute_many_cf32() / _cf64()'s
   * batch between them, whole sequences each; one transform always runs
   * on one thread, so nthreads changes nothing for a single execute.  The
   * split is by sequence and every sequence takes the path (SIMD lanes
   * or one at a time) it takes with one worker, so the output is
   * byte-identical for every nthreads.  The helpers are created here,
   * once, and park between calls.
   *
   * @p nthreads is a switch, not a hint: above 1, every batch of 8
   * sequences or more is split, up to one worker per 4 sequences,
   * whatever its size.  Fewer than 8 run on the caller.  Waking a worker
   * costs the same for little work as for much, so a small batch can be
   * slower split; docs/guide/threads.md has the measured sizes.
   *
   * Threads: the execute calls release the Python GIL, so independent
   * instances run in parallel from Python threads. Each instance brings
   * its own @p nthreads workers, so N instances called at once run up to
   * N * nthreads threads. One instance is NOT safe to share between
   * threads: two concurrent calls on it race on its plans, scratch and
   * workers. Use one instance per thread (just-makeit#3073 tracks
   * refusing a concurrent call instead).
   *
   * @param n         Transform length in samples (power of two recommended).
   * @param sign      -1 for the forward DFT, +1 for the inverse DFT.
   * @param nthreads  Workers for a batched call, the caller included: 1
   *                  (the default) is serial, <= 0 every usable processor.  A
   *                  worker whose plans cannot be built is dropped, never
   *                  a failed create; @c threads says how many there are.
   * @return Heap-allocated state, or NULL when @p n is 0 or an allocation
   *         fails.  @p sign is not validated.
   * @code
   * >>> from doppler.spectral import FFT
   * >>> import numpy as np
   * >>> fft = FFT(n=4, sign=-1, nthreads=1)
   * >>> fft.n, fft.sign, fft.threads
   * (4, -1, 1)
   * >>> x = np.array([1, 0, 0, 0], dtype=np.complex64)
   * >>> fft.execute_cf32(x).tolist()
   * [(1+0j), (1+0j), (1+0j), (1+0j)]
   * @endcode
   */
  dp_fft_state_t *dp_fft_create (size_t n, int sign, int nthreads);

  /**
   * @brief The largest 7-smooth length at most @p n: the longest transform
   *        no longer than @p n whose only prime factors are 2, 3, 5 and 7.
   *
   * pocketfft's cost tracks the factorization of the length, not its size.
   * It has its own passes for 2, 3, 4, 5, 7 and 11; a prime factor of 13 or
   * more goes the generic way. Measured at the async-DSSS design point (a
   * slow-time axis of 2D points, one thread, doppler#2457): D = 13 cost
   * 1.22x D = 12, D = 23 1.35x D = 21, and D = 94 (2 x 47) 1.46x D = 90,
   * while a factor of 7 cost 3-5% over its 5-smooth neighbours. A caller
   * free to choose a length at or below a bound -- a coherent depth, a block
   * size -- rounds the bound down with this. The round-down gives up at most
   * about 9% of the length (11 -> 10) and less as @p n grows. A caller whose
   * length is fixed by the signal (a code period) cannot use it.
   *
   * @param n  Upper bound on the length.
   * @return The largest m <= @p n with m = 2^a 3^b 5^c 7^d; 0 when @p n
   *         is 0.
   * @code
   * #include <assert.h>
   * #include "doppler/fft/fft_core.h"
   * int main (void)
   * {
   *   assert (dp_fft_smooth_floor (94) == 90);   // 2 x 47 -> 2 x 3^2 x 5
   *   assert (dp_fft_smooth_floor (96) == 96);   // already smooth
   *   assert (dp_fft_smooth_floor (14) == 14);   // 2 x 7 is kept
   *   assert (dp_fft_smooth_floor (13) == 12);   // a prime of 13 is not
   *   assert (dp_fft_smooth_floor (407) == 405); // 11 x 37 -> 3^4 x 5
   *   assert (dp_fft_smooth_floor (1) == 1);
   *   return 0;
   * }
   * @endcode
   */
  size_t dp_fft_smooth_floor (size_t n);

  /**
   * @brief Zero-pad a spectrum from @p n bins to @p m >= @p n, so that its
   *        inverse transform interpolates the length-@p n sequence.
   *
   * The low half of @p p (bins 0 … n/2) goes to the start of @p q, the high
   * (negative-frequency) half to its end, and the bins between are zero.
   * For an even @p n the Nyquist bin belongs to both halves, so it is split
   * in two: half at +n/2, half at m - n/2. Output k of the length-@p m
   * inverse of @p q is then the band-limited interpolation of the
   * length-@p n inverse of @p p at k * n / m of its samples --
   * unnormalised inverse transforms, as dp_fft gives -- so when @p n
   * divides @p m every m/n-th output is exactly a sample of it (it matches
   * scipy.signal.resample to machine precision). A circular correlation
   * stays circular: this is how a code-period correlation is read on a
   * finer, or a faster, lag grid without changing what it computes.
   * @p m == @p n is a copy.
   *
   * @param p  Input spectrum, @p n bins in FFT order.
   * @param n  Bins in @p p, at least 1.
   * @param q  Output, @p m bins; must not overlap @p p.
   * @param m  Bins in @p q, at least @p n. Outside that domain (n == 0, or
   *           m < n) nothing is written.
   * @code
   * #include <assert.h>
   * #include <complex.h>
   * #include <math.h>
   * #include "doppler/fft/fft_core.h"
   * int main (void)
   * {
   *   // a 6-sample sequence read on an 8-point grid
   *   float _Complex x[6] = { 1, 2, 3, 2, 1, 0 }, X[6], Q[8], y[8];
   *   dp_fft_state_t *f = dp_fft_create (6, -1, 1);
   *   dp_fft_state_t *g = dp_fft_create (8, +1, 1);
   *   dp_fft_execute_cf32 (f, x, 6, X, 6);
   *   dp_fft_pad_spectrum (X, 6, Q, 8);
   *   dp_fft_execute_cf32 (g, Q, 8, y, 8);
   *   assert (fabsf (crealf (y[0]) / 6 - 1.0f) < 1e-5f); // lag 0 kept
   *   dp_fft_destroy (f);
   *   dp_fft_destroy (g);
   *   return 0;
   * }
   * @endcode
   */
  void dp_fft_pad_spectrum (const float _Complex *p, size_t n,
                            float _Complex *q, size_t m);

  /** @brief Destroy and free an fft instance. @param state May be NULL. */
  void dp_fft_destroy (dp_fft_state_t *state);

  /**
   * @brief No-op reset: an FFT keeps no running state between calls.
   * @param state  FFT engine (unused).
   */
  void dp_fft_reset (dp_fft_state_t *state);

  /**
   * @brief Output capacity for dp_fft_execute_cf64().
   * @param state  Allocated FFT engine (non-NULL).
   * @return state->n, the number of bins one call writes.
   */
  size_t dp_fft_execute_cf64_max_out (dp_fft_state_t *state);

  /**
   * @brief Compute an out-of-place 1-D DFT on a double-precision complex input.
   * The output is written to a fresh caller-supplied buffer; @p in and @p out
   * must not alias.  The transform is unnormalised: the inverse DFT (sign=+1)
   * does NOT divide by n.  Both buffers must be exactly state->n elements long.
   *
   * @param state  Allocated FFT engine (non-NULL).
   * @param in     Input buffer of length state->n (CF64, row-major).
   * @param n_in   Number of input samples; must equal state->n; else REFUSED.
   * @param out    Output buffer of length >= state->n (CF64, caller-allocated).
   * @param max_out Capacity of @p out in samples.  Normally state->n; if it
   *                is smaller the first max_out bins are written and the
   *                rest of the transform is discarded.
   * @return min(state->n, max_out) bins.
   *          If @p n_in is not the required length the call is REFUSED with
   *          nothing read, written or counted: SIZE_MAX in C, ValueError
   *          in Python (#1925).
   * @code
   * >>> from doppler.spectral import FFT
   * >>> import numpy as np
   * >>> fft = FFT(n=4, sign=-1)
   * >>> x = np.array([1, 0, 0, 0], dtype=np.complex128)
   * >>> fft.execute_cf64(x).tolist()
   * [(1+0j), (1+0j), (1+0j), (1+0j)]
   * @endcode
   */
  size_t dp_fft_execute_cf64 (dp_fft_state_t *state, const double _Complex *in,
                           size_t n_in, double _Complex *out, size_t max_out);

  /**
   * @brief Output capacity for dp_fft_execute_cf32().
   * @param state  Allocated FFT engine (non-NULL).
   * @return state->n, the number of bins one call writes.
   */
  size_t dp_fft_execute_cf32_max_out (dp_fft_state_t *state);

  /**
   * @brief Compute an out-of-place 1-D DFT on a single-precision complex input.
   * Identical to dp_fft_execute_cf64() but operates on float _Complex (CF32)
   * buffers, halving memory bandwidth relative to the double-precision variant.
   * Output is unnormalised; @p in and @p out must not alias.
   *
   * It runs natively in single precision (PFFFT) when state->n is a
   * multiple of 16 with no prime factor above 5; any other length is
   * promoted to double, transformed by pocketfft and narrowed back. The
   * path is chosen by the method, not the input's dtype: in Python
   * `execute_cf32` refuses a complex128 array with TypeError rather than
   * narrowing it, while `execute_cf64` accepts complex64 and widens it.
   *
   * @param state  Allocated FFT engine (non-NULL).
   * @param in     Input buffer of length state->n (CF32, row-major).
   * @param n_in   Number of input samples; must equal state->n; else REFUSED.
   * @param out    Output buffer of length >= state->n (CF32, caller-allocated).
   * @param max_out Capacity of @p out in samples.  Normally state->n; if it
   *                is smaller the first max_out bins are written and the
   *                rest of the transform is discarded.
   * @return min(state->n, max_out) bins.
   *          If @p n_in is not the required length the call is REFUSED with
   *          nothing read, written or counted: SIZE_MAX in C, ValueError
   *          in Python (#1925).
   * @code
   * >>> from doppler.spectral import FFT
   * >>> import numpy as np
   * >>> fft = FFT(n=4, sign=-1)
   * >>> x = np.ones(4, dtype=np.complex64)
   * >>> fft.execute_cf32(x).tolist()
   * [(4+0j), 0j, 0j, 0j]
   * @endcode
   */
  size_t dp_fft_execute_cf32 (dp_fft_state_t *state, const float _Complex *in,
                           size_t n_in, float _Complex *out, size_t max_out);

  /**
   * @brief Output capacity for dp_fft_execute_inplace_cf64().
   * @param state  Allocated FFT engine (non-NULL).
   * @return state->n, the number of bins one call writes.
   */
  size_t dp_fft_execute_inplace_cf64_max_out (dp_fft_state_t *state);

  /**
   * @brief Copy @p in into @p out, then transform @p out in-place (CF64).
   * The copy step lets callers preserve their input while keeping the output
   * buffer hot in cache.  Semantically identical to dp_fft_execute_cf64() for
   * separate @p in / @p out pointers; use this variant when the caller already
   * owns @p out and wants the result there without a second allocation.
   *
   * @param state  Allocated FFT engine (non-NULL).
   * @param in     Source buffer, state->n CF64 samples; not modified.
   * @param n_in   Number of input samples; must equal state->n; else REFUSED.
   * @param out    Destination buffer, length >= state->n; must not alias in.
   * @param max_out Capacity of @p out in samples.  Normally state->n; if it
   *                is smaller the copy-and-transform happens in scratch and
   *                only the first max_out bins reach @p out.
   * @return min(state->n, max_out) bins.
   *          If @p n_in is not the required length the call is REFUSED with
   *          nothing read, written or counted: SIZE_MAX in C, ValueError
   *          in Python (#1925).
   * @code
   * >>> from doppler.spectral import FFT
   * >>> import numpy as np
   * >>> fft = FFT(n=4, sign=-1)
   * >>> x = np.array([1, 0, 0, 0], dtype=np.complex128)
   * >>> fft.execute_inplace_cf64(x).tolist()
   * [(1+0j), (1+0j), (1+0j), (1+0j)]
   * @endcode
   */
  size_t dp_fft_execute_inplace_cf64 (dp_fft_state_t *state,
                                   const double _Complex *in, size_t n_in,
                                   double _Complex *out, size_t max_out);

  /**
   * @brief Output capacity for dp_fft_execute_inplace_cf32().
   * @param state  Allocated FFT engine (non-NULL).
   * @return state->n, the number of bins one call writes.
   */
  size_t dp_fft_execute_inplace_cf32_max_out (dp_fft_state_t *state);

  /**
   * @brief Copy @p in into @p out, then transform @p out in-place (CF32).
   * Single-precision variant of dp_fft_execute_inplace_cf64().  Copies
   * state->n CF32 samples from @p in to @p out, then transforms @p out
   * with the CF32 pocketfft plan.  @p in is left unmodified.
   *
   * @param state  Allocated FFT engine (non-NULL).
   * @param in     Source buffer, state->n CF32 samples; not modified.
   * @param n_in   Number of input samples; must equal state->n; else REFUSED.
   * @param out    Destination buffer, length >= state->n; must not alias in.
   * @param max_out Capacity of @p out in samples.  Normally state->n; if it
   *                is smaller the copy-and-transform happens in scratch and
   *                only the first max_out bins reach @p out.
   * @return min(state->n, max_out) bins.
   *          If @p n_in is not the required length the call is REFUSED with
   *          nothing read, written or counted: SIZE_MAX in C, ValueError
   *          in Python (#1925).
   * @code
   * >>> from doppler.spectral import FFT
   * >>> import numpy as np
   * >>> fft = FFT(n=4, sign=-1)
   * >>> x = np.array([1, 0, 0, 0], dtype=np.complex64)
   * >>> fft.execute_inplace_cf32(x).tolist()
   * [(1+0j), (1+0j), (1+0j), (1+0j)]
   * @endcode
   */
  size_t dp_fft_execute_inplace_cf32 (dp_fft_state_t *state, const float _Complex *in,
                                   size_t n_in, float _Complex *out,
                                   size_t max_out);

  /**
   * @brief Output capacity for dp_fft_execute_ci16().
   * @param state  Allocated FFT engine (non-NULL).
   * @return state->n, the number of bins one call writes.
   */
  size_t dp_fft_execute_ci16_max_out (dp_fft_state_t *state);

  /**
   * @brief Compute an out-of-place 1-D DFT directly on integer IQ (ci16).
   * @p in is interleaved int16 I/Q (2 ints per complex sample, length 2*n);
   * the result is float _Complex (CF32).  The int->float scale (v/32768,
   * full-scale ±1.0, matching the cvt module) is folded into the transform's
   * input read, so this is a single fused pass — faster than a separate
   * i16_to_f32 conversion followed by dp_fft_execute_cf32().  Output is
   * unnormalised.
   *
   * @param state  Allocated FFT engine (non-NULL).
   * @param in     Interleaved int16 I/Q, 2*state->n samples.
   * @param n_in   Number of complex samples; must equal state->n; else REFUSED.
   * @param out    Output buffer of length >= state->n (CF32, caller-allocated).
   * @return n (number of complex samples written).
   *          If @p n_in is not the required length the call is REFUSED with
   *          nothing read, written or counted: SIZE_MAX in C, ValueError
   *          in Python (#1925).
   * @code
   * >>> import numpy as np
   * >>> from doppler.spectral import FFT
   * >>> fft = FFT(n=4, sign=-1)
   * >>> iq = np.full(8, 32768 // 4, dtype=np.int16)   # ~0.25 + 0.25j
   * >>> np.round(fft.execute_ci16(iq).real, 3).tolist()
   * [1.0, 0.0, 0.0, 0.0]
   * @endcode
   */
  size_t dp_fft_execute_ci16 (dp_fft_state_t *state, const int16_t *in, size_t n_in,
                           float _Complex *out);

  /**
   * @brief Output capacity for dp_fft_execute_ci8().
   * @param state  Allocated FFT engine (non-NULL).
   * @return state->n, the number of bins one call writes.
   */
  size_t dp_fft_execute_ci8_max_out (dp_fft_state_t *state);

  /**
   * @brief Compute an out-of-place 1-D DFT directly on integer IQ (ci8).
   * As dp_fft_execute_ci16() but @p in is interleaved int8 I/Q (scale v/128).
   *
   * @param state  Allocated FFT engine (non-NULL).
   * @param in     Interleaved int8 I/Q, 2*state->n samples.
   * @param n_in   Number of complex samples; must equal state->n; else REFUSED.
   * @param out    Output buffer of length >= state->n (CF32, caller-allocated).
   * @return n (number of complex samples written).
   *          If @p n_in is not the required length the call is REFUSED with
   *          nothing read, written or counted: SIZE_MAX in C, ValueError
   *          in Python (#1925).
   * @code
   * >>> import numpy as np
   * >>> from doppler.spectral import FFT
   * >>> fft = FFT(n=4, sign=-1)
   * >>> iq = np.full(8, 32, dtype=np.int8)            # 0.25 + 0.25j
   * >>> np.round(fft.execute_ci8(iq).real, 3).tolist()
   * [1.0, 0.0, 0.0, 0.0]
   * @endcode
   */
  size_t dp_fft_execute_ci8 (dp_fft_state_t *state, const int8_t *in, size_t n_in,
                          float _Complex *out);

  /**
   * @brief Transform many sequences, each zero-padded to n, at any strides.
   *
   * Runs @p count 1-D transforms of length state->n in one call.  Sequence
   * k (k < count) is the @p len samples at `in[k * in_dist + j * in_stride]`
   * (j < len), each multiplied by `w[j]` when @p w is non-NULL, followed by
   * n - len zeros.  Its n bins are written to
   * `out[k * out_dist + b * out_stride]` (b < n).  Strides and distances
   * are in ELEMENTS and may be negative, so rows (`in_stride` 1,
   * `in_dist` row length), columns (`in_stride` row length, `in_dist` 1),
   * a slice of either, and a reversed view are all one call with no copy.
   *
   * Accuracy, not bits: each bin is within
   * B(n) (u sum_j |x_j w_j| + 2 n m) of the exact DFT of the sequence
   * weighted exactly and padded, as long as nothing overflows and, when
   * @p w is given, no sample or weight is itself subnormal.  u is the
   * unit roundoff (2^-24 for CF32, 2^-53 for CF64) and m the smallest
   * normal number (2^-126, 2^-1022).  The 2 n m is what underflow can
   * cost, whether it is gradual or flushed to zero; it is the smaller term
   * once sum_j |x_j w_j| is above n 2^-101 (CF32) or n 2^-968 (CF64), and
   * is left out of what follows.  Factor n as pocketfft
   * does -- fours first, then at most one two, then odd primes -- and
   * B(n) = 6 + sum over the factors p of b(p), with b(4) = 10, b(2) = 8
   * and b(p) = p + 13 for an odd p: B(1024) = 56, B(2046) = 98,
   * B(800) = 70.  For an n whose prime factors are all at most 47,
   * B(n) <= 11 log2(n) + 6.  B is a guarantee, not an estimate: it is
   * derived for the worst input (docs/design/fft-many-simd.md), and what
   * is typically measured is 1 to 4 u sum_j |x_j w_j| at every length
   * test_fft_core.c sweeps, 14 to 1400 times less (it prints each length's
   * worst beside its B).  To choose between CF32 and CF64, compare those
   * typical figures in each type's u.  The same bound holds for
   * dp_fft_execute_cf32() and _cf64() on the one sequence, on every path a
   * length takes.  The last bits of a bin differ between platforms and
   * releases.  In one build they depend on the sequence and @p w alone,
   * not on the batch size or the sequence's place in it, with one
   * exception: at a length pffft does not take (2046, 90; not a multiple
   * of 16 with no prime factor above 5), a CF32 call runs groups of four
   * sequences in float lanes, about twice as fast, where the compiler has
   * the GCC/Clang vector extension, and the rest one at a time, and the
   * two may round differently.  A CF64 call needs no exception: at each
   * length it runs every sequence the same way.
   *
   * @p w (length @p len) is the place to fuse a per-sample factor that
   * depends only on the position along the transform -- a window, or the
   * quadratic phase exp(-j pi r t_j^2) that de-chirps a Doppler rate
   * (#3746); with NULL a sequence that is contiguous and already n long
   * is transformed where it lies.
   *
   * The geometry is checked before anything is read or written.  @p out
   * must not overlap @p in or @p w, and distinct (k, b) must address
   * distinct elements of @p out; neither is checked.  The plan keeps
   * scratch that grows with n, allocated by the first call that needs it.
   * For CF64 that is 64 bytes a point per thread for contiguous sequences
   * and 96 or 160 for strided ones, and the first batch pays for the new
   * pages: 8 rows of 65536 points took 2.9 to 3.1 ms and then 1.5 on one
   * aarch64 machine (`make bench-fft-gather64-sweep` prints it).
   * When the allocator refuses it the call runs with less, down to O(n):
   * a refusal costs speed and nothing else, and only that O(n) floor,
   * like any grow-on-demand buffer here, aborts on exhaustion; none of it
   * is ever a refusal of the call.  A CF64 batch of whole contiguous
   * sequences without weights has no such floor: refused its scratch, it
   * runs one sequence at a time where they lie.  Not safe to call on one state from
   * two threads.
   *
   * @param state      Allocated FFT engine (non-NULL).
   * @param in         First sample of sequence 0.
   * @param len        Samples per sequence, 1 <= len <= state->n.
   * @param count      Number of sequences; 0 does nothing and returns 0.
   * @param in_stride  Elements between consecutive samples of a sequence.
   * @param in_dist    Elements between the first samples of consecutive
   *                   sequences.
   * @param w          @p len weights, or NULL for none.
   * @param out        Bin 0 of sequence 0.
   * @param out_stride Elements between consecutive bins; non-zero.
   * @param out_dist   Elements between bin 0 of consecutive sequences.
   * @param max_out    Output elements the caller has room for; must be at
   *                   least count * state->n.
   * @return count * state->n.  If @p len is 0 or above state->n,
   *         @p out_stride is 0, count * n overflows, or @p max_out is short,
   *         the call is REFUSED with nothing read, written or counted:
   *         SIZE_MAX in C, ValueError in Python.
   * @code
   * #include <complex.h>
   * #include "doppler/fft/fft_core.h"
   * int main(void) {
   *   // three rows of a 3 x 2 matrix, each zero-padded to 4 points
   *   float _Complex x[6] = { 1, 1, 2, 0, 0, 1 }, y[12];
   *   dp_fft_state_t *f = dp_fft_create(4, -1, 1);
   *   size_t got = dp_fft_execute_many_cf32(f, x, 2, 3, 1, 2, NULL,
   *                                         y, 1, 4, 12);
   *   dp_fft_destroy(f);
   *   // row 0 is {1, 1, 0, 0}: its DC bin is 2
   *   return !(got == 12 && crealf(y[0]) == 2.0f);
   * }
   * @endcode
   */
  size_t dp_fft_execute_many_cf32 (dp_fft_state_t *state,
                                   const float _Complex *in, size_t len,
                                   size_t count, ptrdiff_t in_stride,
                                   ptrdiff_t in_dist, const float _Complex *w,
                                   float _Complex *out, ptrdiff_t out_stride,
                                   ptrdiff_t out_dist, size_t max_out);

  /**
   * @brief Double-precision dp_fft_execute_many_cf32(): many sequences,
   *        zero-padded to n, at any strides, with the CF64 plan.
   *
   * Every rule of dp_fft_execute_many_cf32() holds, with CF64 samples,
   * weights and bins, u = 2^-53.
   *
   * The last bits of a bin may differ from dp_fft_execute_cf64()'s on the
   * same sequence, weighted: where the compiler has the GCC/Clang vector
   * extension this call runs two sequences at a time (#3768), at every
   * length but one pocketfft runs by Bluestein.  Each result is within
   * B(n) u sum_j |x_j w_j| of the exact DFT, so the two are within
   * 2 B(n) u sum_j |x_j w_j| of each other.  What is typically measured
   * is 1 to 2 u sum_j |x_j w_j|; test_fft_core.c prints the difference at
   * each length it runs.
   *
   * @param state      Allocated FFT engine (non-NULL).
   * @param in         First sample of sequence 0.
   * @param len        Samples per sequence, 1 <= len <= state->n.
   * @param count      Number of sequences; 0 does nothing and returns 0.
   * @param in_stride  Elements between consecutive samples of a sequence.
   * @param in_dist    Elements between the first samples of consecutive
   *                   sequences.
   * @param w          @p len weights, or NULL for none.
   * @param out        Bin 0 of sequence 0.
   * @param out_stride Elements between consecutive bins; non-zero.
   * @param out_dist   Elements between bin 0 of consecutive sequences.
   * @param max_out    Output elements the caller has room for; must be at
   *                   least count * state->n.
   * @return count * state->n, or SIZE_MAX (REFUSED, nothing touched) on
   *         the geometry dp_fft_execute_many_cf32() refuses.
   */
  size_t dp_fft_execute_many_cf64 (dp_fft_state_t *state,
                                   const double _Complex *in, size_t len,
                                   size_t count, ptrdiff_t in_stride,
                                   ptrdiff_t in_dist, const double _Complex *w,
                                   double _Complex *out, ptrdiff_t out_stride,
                                   ptrdiff_t out_dist, size_t max_out);

#ifdef __cplusplus
}
#endif

#endif /* FFT_CORE_H */
