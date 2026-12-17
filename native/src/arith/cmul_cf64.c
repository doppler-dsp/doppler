/*
 * cmul_cf64.c — arith module-level function: the complex multiply
 * (arith_core.h, dp_cmul_cf64()).
 *
 * The product is spelled out on the real and imaginary parts, and this
 * file is compiled without -ffast-math and with -ffp-contract=off
 * (arith_extra.cmake). So every output element is the same four IEEE
 * multiplies and two adds, whatever its position, the call's length or
 * whether the compiler vectorized the loop: no fused multiply-add, no
 * reassociation, and no __muldc3 (a C99 complex product without
 * -ffast-math calls the library for its NaN/infinity recovery, which is
 * the slow part this avoids).
 */
#include "doppler/arith/arith_core.h"

#include <math.h>

/* Where fused multiply-add is an instruction, each part is one product
   plus one fused one: fewer operations, and still the same bits for an
   element wherever it sits, because fma rounds once by definition. Where
   it is a library call (x86 without FMA) the unfused form is faster. */
#if defined(__aarch64__) || defined(__FMA__)
#define CMUL_FUSED 1
#endif

void
dp_cmul_cf64 (const double _Complex *a, size_t a_len, const double _Complex *b,
              size_t b_len, double _Complex *out)
{
  const size_t  n = a_len < b_len ? a_len : b_len;
  const double *x = (const double *)a, *y = (const double *)b;
  double       *o = (double *)out;
  /* Each element is read whole before it is written, so out may be a or
     b exactly. */
  for (size_t i = 0; i < 2 * n; i += 2)
    {
      const double xr = x[i], xi = x[i + 1], yr = y[i], yi = y[i + 1];
#ifdef CMUL_FUSED
      o[i]     = fma (-xi, yi, xr * yr);
      o[i + 1] = fma (xr, yi, xi * yr);
#else
      o[i]     = xr * yr - xi * yi;
      o[i + 1] = xr * yi + xi * yr;
#endif
    }
}
