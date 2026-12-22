/*
 * fft_wgather.c -- execute_many's weighted gather, one pass (#3806).
 *
 * A weighted batch multiplied its samples as the gather read them until
 * that product, compiled with the rest of fft_core.c under -ffast-math,
 * was found rounding a sequence one way in the vectorized part of the
 * loop and another in the rest (7f25bbdf6): a column's last bits followed
 * its place in the batch on aarch64. The fix gathered first and then ran
 * each sequence through dp_cmul_cf32(), a second pass over every weighted
 * sample, and the delay-Doppler bank's rate rows paid 6 to 9% for it.
 *
 * This file is that one pass again, with the product that cannot move:
 * it is compiled the way cmul_cf32.c is, without -ffast-math and with
 * -ffp-contract=off (native/src/fft/CMakeLists.txt), and it multiplies
 * through cmul_elem.h, the inline both dp_cmul files use. So each sample
 * is the bytes dp_cmul_cf32() would make of it, vectorized or not, at any
 * position, and the output of a weighted batch is the bytes of v0.91.1's.
 */
#include "fft_wgather.h"

#include "../arith/cmul_elem.h"

void
dp__fft_gather_w_cf32 (const float _Complex *in, size_t len, size_t nc,
                       size_t n, ptrdiff_t in_stride, ptrdiff_t in_dist,
                       const float _Complex *w, float _Complex *g)
{
  for (size_t j = 0; j < len; j++)
    {
      const float _Complex *src = in + (ptrdiff_t)j * in_stride;
      const float          *wj  = (const float *)(w + j);
      for (size_t q = 0; q < nc; q++)
        dp__cmul_elem_f32 ((const float *)(src + (ptrdiff_t)q * in_dist), wj,
                           (float *)(g + q * n + j));
    }
}

void
dp__fft_gather_w_cf64 (const double _Complex *in, size_t len, size_t nc,
                       size_t n, ptrdiff_t in_stride, ptrdiff_t in_dist,
                       const double _Complex *w, double _Complex *g)
{
  for (size_t j = 0; j < len; j++)
    {
      const double _Complex *src = in + (ptrdiff_t)j * in_stride;
      const double          *wj  = (const double *)(w + j);
      for (size_t q = 0; q < nc; q++)
        dp__cmul_elem_f64 ((const double *)(src + (ptrdiff_t)q * in_dist), wj,
                           (double *)(g + q * n + j));
    }
}

void
dp__fft_gather_w_pair_cf64 (const double _Complex *in, size_t len, size_t np,
                            size_t n, ptrdiff_t in_stride, ptrdiff_t in_dist,
                            const double _Complex *w, double *l)
{
  for (size_t j = 0; j < len; j++)
    {
      const double _Complex *src = in + (ptrdiff_t)j * in_stride;
      const double          *wj  = (const double *)(w + j);
      for (size_t p = 0; p < np; p++, src += 2 * in_dist)
        {
          double *o = l + 4 * (p * n + j);
          double  a[2], b[2];
          dp__cmul_elem_f64 ((const double *)src, wj, a);
          dp__cmul_elem_f64 ((const double *)(src + in_dist), wj, b);
          o[0] = a[0];
          o[1] = b[0];
          o[2] = a[1];
          o[3] = b[1];
        }
    }
}
