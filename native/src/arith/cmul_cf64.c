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

#include "cmul_elem.h"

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
      dp__cmul_elem_f64 (x + i, y + i, o + i);
    }
}
