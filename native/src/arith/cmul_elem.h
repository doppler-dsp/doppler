/**
 * @file cmul_elem.h
 * @brief The one complex product whose bits do not depend on where
 * an element sits (arith_core.h, dp_cmul_cf32() and dp_cmul_cf64()).
 *
 * Private: it lives under native/src, which is never installed, and every
 * function is static inline, so it adds no symbol to the library.
 *
 * The product is spelled out on the real and imaginary parts. Every file
 * that includes this header must be compiled the way cmul_cf32.c is,
 * without -ffast-math and with -ffp-contract=off (arith_extra.cmake;
 * fft_wgather.c in native/src/fft/CMakeLists.txt). make warnings-check
 * holds it: it reads each including file's compile command
 * (scripts/check_warnings.py, EXACT_HEADER). Under those flags the
 * compiler may not contract a multiply and an add into one fused operation
 * or reassociate them, so an element is the same four IEEE multiplies and
 * two adds (or, where fused multiply-add is an instruction, the same two
 * products and two fma calls, each rounded once by definition) in every
 * file that inlines it, vectorized or not, at any position. That is why
 * this function may be compiled into several translation units whose
 * outputs a test holds to the same bytes: the lesson of doppler#3782 is
 * that a fast-math body inlined twice may be compiled two ways, and these
 * flags leave the compiler no second way.
 */
#ifndef DP_CMUL_ELEM_H
#define DP_CMUL_ELEM_H

#include <math.h>

/* Where fused multiply-add is an instruction, each part is one product
   plus one fused one: fewer operations, and still the same bits for an
   element wherever it sits, because fma rounds once by definition. Where
   it is a library call (x86 without FMA) the unfused form is faster. */
#if defined(__aarch64__) || defined(__FMA__)
#define DP_CMUL_FUSED 1
#endif

/* o = x * y, for one complex float held as {real, imaginary}. o may be x
   or y: both are read whole before o is written. */
static inline void
dp__cmul_elem_f32 (const float *x, const float *y, float *o)
{
  const float xr = x[0], xi = x[1], yr = y[0], yi = y[1];
#ifdef DP_CMUL_FUSED
  o[0] = fmaf (-xi, yi, xr * yr);
  o[1] = fmaf (xr, yi, xi * yr);
#else
  o[0] = xr * yr - xi * yi;
  o[1] = xr * yi + xi * yr;
#endif
}

/* dp__cmul_elem_f32() for one complex double. */
static inline void
dp__cmul_elem_f64 (const double *x, const double *y, double *o)
{
  const double xr = x[0], xi = x[1], yr = y[0], yi = y[1];
#ifdef DP_CMUL_FUSED
  o[0] = fma (-xi, yi, xr * yr);
  o[1] = fma (xr, yi, xi * yr);
#else
  o[0] = xr * yr - xi * yi;
  o[1] = xr * yi + xi * yr;
#endif
}

#endif /* DP_CMUL_ELEM_H */
