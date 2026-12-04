/* lbn_exact_test.h -- the exact noise bandwidth of the discrete second-order
 * loop with an open-loop gain K and a delay of d symbols (d may be fractional:
 * the delay enters as the phase factor u^d, magnitude 1).
 *
 *     L(u) = K u^(1 + d) [kp (1 - u) + ki] / (1 - u)^2,   H = L / (1 + L),
 *     u = exp (-j 2 pi f),   Bn T = integral of |H|^2 over f in [0, 1/2]
 *
 * (the loop-filter route of loop_filter_noise_bw.c, which this is the one
 * home of: K = 1, d = 0 there). kp, ki are dp_loop_filter_init()'s.
 */
#ifndef LBN_EXACT_TEST_H
#define LBN_EXACT_TEST_H

#include <complex.h>
#include <math.h>
#include <stddef.h>

static inline double
lbn_exact (double kp, double ki, double K, double d)
{
  const size_t M   = 1u << 20;
  const double df  = 0.5 / (double)M;
  const double w2  = 2.0 * 3.14159265358979323846;
  double       acc = 0.0;
  for (size_t i = 0; i <= M; i++)
    {
      const double         f = 0.5 * (double)i / (double)M;
      const double complex u = cexp (-I * w2 * f);
      const double complex N
          = K * cexp (-I * w2 * f * d) * u * (kp * (1.0 - u) + ki);
      const double complex H = N / ((1.0 - u) * (1.0 - u) + N);
      acc += ((i == 0 || i == M) ? 0.5 : 1.0)
             * (creal (H) * creal (H) + cimag (H) * cimag (H));
    }
  return acc * df;
}

#endif /* LBN_EXACT_TEST_H */
