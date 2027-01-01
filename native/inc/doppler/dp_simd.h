/**
 * @file dp_simd.h
 * @brief doppler's own composite SIMD reductions, layered over `jm_simd.h`.
 *
 * just-makeit ships the TIER primitives — `JM_VEC_F32`, `JM_LOAD_F32`,
 * `JM_FMA_F32`, `JM_HSUM_F32`, `JM_SIMD_WIDTH_F32` — one set per ISA
 * (AVX-512 / AVX2 / NEON / scalar). Anything doppler builds ON those belongs
 * here, in a header doppler owns.
 *
 * That distinction is the whole reason this file exists. `DP_SUMSQ_F32` lived
 * in `native/inc/doppler/jm_simd.h` from `bda43475` (the log-domain AGC) until it was
 * lost, and the way it was lost is worth recording: jm's headers are
 * **create-only**, so `jm apply` never rewrites them — which is exactly what
 * let a local addition survive there for months, and exactly why nothing
 * warned when the create-only migration (delete, re-apply, pick up the newer
 * upstream file) discarded it. A local extension inside a vendored file is
 * protected by nothing but the tool's reluctance to touch it.
 *
 * It also carried the wrong namespace. `JM_` belongs to just-makeit, and a
 * future release is free to define `JM_SUMSQ_F32` itself with different
 * semantics or arity; this is doppler's primitive, so it is `DP_`.
 */
#ifndef DP_SIMD_H
#define DP_SIMD_H

#include <stddef.h>

#include "doppler/jm_simd.h"

/**
 * @brief Sum of squares: dst = Σ ptr&#91;i&#93;² for i in &#91;0, n).
 *
 * The bulk runs JM_SIMD_WIDTH_F32-wide via FMA accumulation; the trailing
 * @c n % JM_SIMD_WIDTH_F32 elements are summed scalar. When @p n is a
 * multiple of the SIMD width the remainder loop has zero trips and folds
 * away, leaving a pure vector reduction.
 *
 * A macro rather than a function, and single-pointer rather than a dot
 * product against itself: `jm_dot_f32(a, a, n)` would be undefined behaviour,
 * because both of its parameters are `JM_RESTRICT` and passing one pointer to
 * two restrict-qualified parameters tells the compiler the buffers do not
 * overlap when they are the same buffer.
 *
 * @param dst  lvalue of type float — receives the sum.
 * @param ptr  const float * — base of the contiguous input.
 * @param n    element count (size_t-convertible).
 *
 * @code
 *   float e;
 *   DP_SUMSQ_F32 (e, buf, 256);   // e = energy of buf[0..255]
 * @endcode
 */
#define DP_SUMSQ_F32(dst, ptr, n)                                             \
  do                                                                          \
    {                                                                         \
      const float *dp_p_ = (ptr);                                             \
      size_t dp_n_ = (size_t)(n);                                             \
      size_t dp_nv_ = dp_n_ - dp_n_ % (size_t)JM_SIMD_WIDTH_F32;              \
      JM_VEC_F32 dp_acc_ = JM_ZERO_F32 ();                                    \
      for (size_t dp_i_ = 0; dp_i_ < dp_nv_;                                  \
           dp_i_ += (size_t)JM_SIMD_WIDTH_F32)                                \
        {                                                                     \
          JM_VEC_F32 dp_v_ = JM_LOAD_F32 (dp_p_ + dp_i_);                     \
          JM_FMA_F32 (dp_acc_, dp_v_, dp_v_);                                 \
        }                                                                     \
      float dp_s_ = JM_HSUM_F32 (dp_acc_);                                    \
      for (size_t dp_i_ = dp_nv_; dp_i_ < dp_n_; dp_i_++)                     \
        dp_s_ += dp_p_[dp_i_] * dp_p_[dp_i_];                                 \
      (dst) = dp_s_;                                                          \
    }                                                                         \
  while (0)

/**
 * @brief Finish one row's dot product: horizontal sum, then scalar tail.
 *
 * Both paths of dp_dot_rows_f32 end every row here, so the per-row operations
 * are one piece of source. How the compiler orders the sum is its own choice
 * in each place this is inlined, so two places agree within rounding.
 *
 * @param acc   the row's accumulator after the block loop.
 * @param x     the vector part this row multiplies (real or imaginary).
 * @param k     the row's kernel, n elements.
 * @param from  first element not covered by the blocks (n minus n % width).
 * @param n     elements per row.
 * @return      Σ over the blocks (horizontal) plus the scalar tail.
 */
static inline float
dp_dot_rows_finish_f32 (JM_VEC_F32 acc, const float *x, const float *k,
                        size_t from, size_t n)
{
  float s = JM_HSUM_F32 (acc);
  for (size_t i = from; i < n; i++)
    s += x[i] * k[i];
  return s;
}

/**
 * @brief One group of four rows: the body every group runs, full or padded.
 *
 * Each SIMD block of the vector is loaded once and FMA'd against the four
 * kernel blocks, with eight accumulators (real and imaginary per row), then
 * each row is finished by dp_dot_rows_finish_f32. A full group of four real
 * rows and a padded group (remainder two or three, the spare slots repeating
 * the last real row) both call this body, so the per-row operations are one
 * piece of source.
 *
 * @param x_re  the vector's real parts, n elements.
 * @param x_im  the vector's imaginary parts, n elements.
 * @param k0    the first kernel row, n elements.
 * @param k1    the second kernel row, n elements.
 * @param k2    the third kernel row, n elements.
 * @param k3    the fourth kernel row, n elements.
 * @param nv    n minus n % width, where the blocks end.
 * @param n     elements per row.
 * @param o0r   real dot product of row 0 (a padded slot passes a dump here).
 * @param o0i   imaginary dot product of row 0.
 * @param o1r   real dot product of row 1.
 * @param o1i   imaginary dot product of row 1.
 * @param o2r   real dot product of row 2.
 * @param o2i   imaginary dot product of row 2.
 * @param o3r   real dot product of row 3.
 * @param o3i   imaginary dot product of row 3.
 */
static inline void
dp_dot_rows_group4_f32 (const float *x_re, const float *x_im, const float *k0,
                        const float *k1, const float *k2, const float *k3,
                        size_t nv, size_t n, float *o0r, float *o0i,
                        float *o1r, float *o1i, float *o2r, float *o2i,
                        float *o3r, float *o3i)
{
  const size_t w   = (size_t)JM_SIMD_WIDTH_F32;
  JM_VEC_F32   a0r = JM_ZERO_F32 (), a0i = JM_ZERO_F32 ();
  JM_VEC_F32   a1r = JM_ZERO_F32 (), a1i = JM_ZERO_F32 ();
  JM_VEC_F32   a2r = JM_ZERO_F32 (), a2i = JM_ZERO_F32 ();
  JM_VEC_F32   a3r = JM_ZERO_F32 (), a3i = JM_ZERO_F32 ();
  for (size_t i = 0; i < nv; i += w)
    {
      const JM_VEC_F32 xr = JM_LOAD_F32 (x_re + i);
      const JM_VEC_F32 xi = JM_LOAD_F32 (x_im + i);
      const JM_VEC_F32 v0 = JM_LOAD_F32 (k0 + i);
      const JM_VEC_F32 v1 = JM_LOAD_F32 (k1 + i);
      const JM_VEC_F32 v2 = JM_LOAD_F32 (k2 + i);
      const JM_VEC_F32 v3 = JM_LOAD_F32 (k3 + i);
      JM_FMA_F32 (a0r, xr, v0);
      JM_FMA_F32 (a0i, xi, v0);
      JM_FMA_F32 (a1r, xr, v1);
      JM_FMA_F32 (a1i, xi, v1);
      JM_FMA_F32 (a2r, xr, v2);
      JM_FMA_F32 (a2i, xi, v2);
      JM_FMA_F32 (a3r, xr, v3);
      JM_FMA_F32 (a3i, xi, v3);
    }
  *o0r = dp_dot_rows_finish_f32 (a0r, x_re, k0, nv, n);
  *o0i = dp_dot_rows_finish_f32 (a0i, x_im, k0, nv, n);
  *o1r = dp_dot_rows_finish_f32 (a1r, x_re, k1, nv, n);
  *o1i = dp_dot_rows_finish_f32 (a1i, x_im, k1, nv, n);
  *o2r = dp_dot_rows_finish_f32 (a2r, x_re, k2, nv, n);
  *o2i = dp_dot_rows_finish_f32 (a2i, x_im, k2, nv, n);
  *o3r = dp_dot_rows_finish_f32 (a3r, x_re, k3, nv, n);
  *o3i = dp_dot_rows_finish_f32 (a3i, x_im, k3, nv, n);
}

/**
 * @brief One split-complex vector against @p nrows real rows.
 *
 * For each row r, computes the real dot product of that row with the real
 * and the imaginary part of the vector: `out_re[r]` = Σ `x_re[i]` times
 * `rows[r*n+i]`, and `out_im[r]` = Σ `x_im[i]` times `rows[r*n+i]`, for
 * i in [0, n).
 *
 * The loop is register-blocked. Rows are taken in groups of four, and every
 * group is one call of dp_dot_rows_group4_f32: inside a group each SIMD block
 * of the vector is loaded once and FMA'd against the four rows' kernel blocks,
 * so eight accumulators (real and imaginary for each row) are live at once.
 * A remainder of two or three rows is padded into one more group: its spare
 * slots repeat the last real row and their outputs go to a local dump, so the
 * padded group runs the same body as a full one. A remainder of one row takes
 * the single-row loop, the one case where padding costs more (measured). The
 * grouping changes which rows share a loop over blocks, not which products a
 * row sums. Four is the measured choice: four measured against eight on
 * aarch64 and AVX2, see the bench commit.
 *
 * **Row independence.** No row reads another, so row r of a call and row r
 * computed alone with `nrows = 1` are the same dot product and agree within
 * rounding. Each is within the bound below of the exact sum, so the two are
 * within twice that bound of each other. Equal bits are not promised: this is
 * compiled by the caller's compiler with the caller's options, and under
 * `-ffast-math` one may order a row's sum differently in a group and alone.
 *
 * This is the division from `jm_dot_f32`: a one-vector dot against one
 * vector is `jm_dot_f32`, one vector against many real rows is this. Neither
 * grows into the other's case, and there is no `nrows = 1` fast path that
 * duplicates `jm_dot_f32`. The bulk runs JM_SIMD_WIDTH_F32-wide with FMA; the
 * trailing `n % JM_SIMD_WIDTH_F32` elements of each row are summed scalar.
 *
 * **Rounding.** The lanes sum in a different order from a left-to-right
 * scalar loop, so the result differs from it by rounding. That difference is
 * bounded by n * eps * Σ|x·k| for each output, where eps is the float
 * machine epsilon and the sum is over the products' magnitudes. The test
 * `test_dp_simd` uses that bound.
 *
 * @param x_re   const float * — real parts of the vector, n elements.
 * @param x_im   const float * — imaginary parts of the vector, n elements.
 * @param rows   const float * — nrows rows of n reals, row-major.
 * @param nrows  row count; zero writes nothing.
 * @param n      elements per row and per vector part; zero gives zeros.
 * @param out_re float * — nrows real dot products, one per row.
 * @param out_im float * — nrows imaginary dot products, one per row.
 *
 * @code
 *   float x_re[2] = { 1.0f, 2.0f };
 *   float x_im[2] = { 3.0f, 4.0f };
 *   float rows[4] = { 1.0f, 1.0f,    // row 0
 *                     0.0f, 2.0f };  // row 1
 *   float o_re[2], o_im[2];
 *   dp_dot_rows_f32 (x_re, x_im, rows, 2, 2, o_re, o_im);
 *   // o_re = { 3.0, 4.0 }, o_im = { 7.0, 8.0 }
 * @endcode
 */
static inline void
dp_dot_rows_f32 (const float *x_re, const float *x_im, const float *rows,
                 size_t nrows, size_t n, float *out_re, float *out_im)
{
  const size_t w  = (size_t)JM_SIMD_WIDTH_F32;
  const size_t nv = n - n % w;
  size_t       r  = 0;

  for (; r + 4 <= nrows; r += 4)
    dp_dot_rows_group4_f32 (
        x_re, x_im, rows + (r + 0) * n, rows + (r + 1) * n,
        rows + (r + 2) * n, rows + (r + 3) * n, nv, n, out_re + r + 0,
        out_im + r + 0, out_re + r + 1, out_im + r + 1, out_re + r + 2,
        out_im + r + 2, out_re + r + 3, out_im + r + 3);

  const size_t rem = nrows - r;
  if (rem == 0)
    return;

  if (rem == 1)
    {
      /* The single-row remainder: the one case where padding costs more. */
      const float *k  = rows + r * n;
      JM_VEC_F32   ar = JM_ZERO_F32 ();
      JM_VEC_F32   ai = JM_ZERO_F32 ();
      for (size_t i = 0; i < nv; i += w)
        {
          const JM_VEC_F32 kv = JM_LOAD_F32 (k + i);
          JM_FMA_F32 (ar, JM_LOAD_F32 (x_re + i), kv);
          JM_FMA_F32 (ai, JM_LOAD_F32 (x_im + i), kv);
        }
      out_re[r] = dp_dot_rows_finish_f32 (ar, x_re, k, nv, n);
      out_im[r] = dp_dot_rows_finish_f32 (ai, x_im, k, nv, n);
      return;
    }

  /* A remainder of two or three: one padded group. The spare slots repeat the
     last real row, so their dot products are finite and cheap to compute, and
     their outputs go to a local dump that is never read. */
  const float *last = rows + (nrows - 1) * n;
  float        dump[4];
  dp_dot_rows_group4_f32 (
      x_re, x_im, rows + (r + 0) * n, rows + (r + 1) * n,
      rem > 2 ? rows + (r + 2) * n : last, last, nv, n, out_re + r + 0,
      out_im + r + 0, out_re + r + 1, out_im + r + 1,
      rem > 2 ? out_re + r + 2 : &dump[0],
      rem > 2 ? out_im + r + 2 : &dump[1], &dump[2], &dump[3]);
}

#endif /* DP_SIMD_H */
