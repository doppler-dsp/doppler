

# File dp\_simd.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**dp\_simd.h**](dp__simd_8h.md)

[Go to the documentation of this file](dp__simd_8h.md)


```C++

#ifndef DP_SIMD_H
#define DP_SIMD_H

#include <stddef.h>

#include "doppler/jm_simd.h"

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

static inline float
dp_dot_rows_finish_f32 (JM_VEC_F32 acc, const float *x, const float *k,
                        size_t from, size_t n)
{
  float s = JM_HSUM_F32 (acc);
  for (size_t i = from; i < n; i++)
    s += x[i] * k[i];
  return s;
}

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
```


