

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
dp_dot_rows_f32 (const float *x_re, const float *x_im, const float *rows,
                 size_t nrows, size_t n, float *out_re, float *out_im)
{
  const size_t w  = (size_t)JM_SIMD_WIDTH_F32;
  const size_t nv = n - n % w;
  size_t       r  = 0;

  /* Full groups of four rows. Each vector block is loaded once and reused
     against the group's four kernel blocks. */
  for (; r + 4 <= nrows; r += 4)
    {
      const float *k0 = rows + (r + 0) * n;
      const float *k1 = rows + (r + 1) * n;
      const float *k2 = rows + (r + 2) * n;
      const float *k3 = rows + (r + 3) * n;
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
      out_re[r + 0] = dp_dot_rows_finish_f32 (a0r, x_re, k0, nv, n);
      out_im[r + 0] = dp_dot_rows_finish_f32 (a0i, x_im, k0, nv, n);
      out_re[r + 1] = dp_dot_rows_finish_f32 (a1r, x_re, k1, nv, n);
      out_im[r + 1] = dp_dot_rows_finish_f32 (a1i, x_im, k1, nv, n);
      out_re[r + 2] = dp_dot_rows_finish_f32 (a2r, x_re, k2, nv, n);
      out_im[r + 2] = dp_dot_rows_finish_f32 (a2i, x_im, k2, nv, n);
      out_re[r + 3] = dp_dot_rows_finish_f32 (a3r, x_re, k3, nv, n);
      out_im[r + 3] = dp_dot_rows_finish_f32 (a3i, x_im, k3, nv, n);
    }

  /* The remainder, one to three rows: the same per-row arithmetic, one row at
     a time. Its block loop is identical to a group's, so row independence
     holds here too. */
  for (; r < nrows; r++)
    {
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
    }
}

#endif /* DP_SIMD_H */
```


