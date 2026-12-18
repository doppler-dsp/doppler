/*
 * dp_fft_bound_test.h -- the FFT error bound's B(n), for the tests that
 * hold a transform to it.
 *
 * B(n) = 6 + the sum over pocketfft's radices of n (fours first, then at
 * most one two, then the odd primes) of 2 D(p), D(2) = 4, D(4) = 5 and
 * D(p) = (p + 13) / 2 for an odd p: each bin of a length-n transform is
 * within B(n) u sum_j |x_j w_j| of the exact DFT (fft_core.h states it,
 * docs/design/fft-many-simd.md derives it).  Written from the header's
 * statement, not from the library, so the two are checked against each
 * other.  A 2-D transform's bound is B(nx) + B(ny) (fft2d_core.h).
 * Hoisted from test_fft_core.c when test_fft2d_core.c became its second
 * user.
 */
#ifndef DP_FFT_BOUND_TEST_H
#define DP_FFT_BOUND_TEST_H

#include <stddef.h>

static double
dp_fft_bound (size_t n)
{
  double b = 6;
  while (n % 4 == 0)
    b += 10, n /= 4;
  if (n % 2 == 0)
    b += 8, n /= 2;
  for (size_t p = 3; n > 1; p += 2)
    while (n % p == 0)
      b += (double)p + 13, n /= p;
  return b;
}

#endif /* DP_FFT_BOUND_TEST_H */
