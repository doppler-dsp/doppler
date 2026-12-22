/**
 * @file dp_round_test.h
 * @brief How far two readings of one polyphase arm differ, against a T-tap
 *        dot product's rounding.
 *
 * Two outputs of one body that reach the dot product through separately
 * inlined copies (a block form and its paired form, a tap call and a pair
 * call) are equal to that dot product's rounding, not to the byte: under
 * -O3 with fast math the compiler reassociates each copy's reduction in its
 * own order (doppler#3462's flag bisection: 175 of 439 outputs differ with
 * -ffast-math, 0 with -fno-associative-math). A byte pin across two such
 * copies holds only by a toolchain's luck. Where the byte equality IS
 * structural, the same function on the same inputs, a test keeps the byte
 * pin and says so.
 *
 * The bound, per output j read at arm a: T * FLT_EPSILON * sum_t |h[a][t]|
 * * max|x|, with T the taps an arm, h the bank and max|x| the largest
 * input the dot product saw.
 */
#ifndef DP_ROUND_TEST_H
#define DP_ROUND_TEST_H

#include "doppler/dp_complex.h"
#include <float.h>
#include <math.h>
#include <stddef.h>
#include <stdint.h>

/**
 * The worst |a[j] - b[j]| over the bound for arm[j], across @p n outputs.
 *
 * At most 1 holds the two readings to the rounding. An arm outside the
 * bank returns INFINITY, so a wrong arm cannot pass as a small difference.
 *
 * @param a, b   The two readings, @p n each.
 * @param arm    The arm each output was read at, @p n.
 * @param n      Outputs.
 * @param bank   Row-major @p P x @p T taps.
 * @param P      Arms in the bank.
 * @param T      Taps an arm.
 * @param xmax   The largest |input| the dot products saw, > 0.
 * @return The worst ratio, 0 for identical readings.
 */
static inline double
dp_round_worst_ratio (const float _Complex *a, const float _Complex *b,
                      const uint32_t *arm, size_t n, const float *bank,
                      size_t P, size_t T, double xmax)
{
  double worst = 0.0;
  for (size_t j = 0; j < n; j++)
    {
      if (arm[j] >= P)
        return INFINITY;
      double hsum = 0.0;
      for (size_t t = 0; t < T; t++)
        hsum += fabs ((double)bank[arm[j] * T + t]);
      const double tol = (double)T * FLT_EPSILON * hsum * xmax;
      const double r   = cabs ((double _Complex)a[j] - (double _Complex)b[j])
                         / (tol > 0.0 ? tol : DBL_MIN);
      if (r > worst)
        worst = r;
    }
  return worst;
}

#endif /* DP_ROUND_TEST_H */
