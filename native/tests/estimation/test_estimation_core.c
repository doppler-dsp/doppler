/* test_estimation_core.c — the estimation module's free functions.
 *
 * dp_timing_mcrb(): each pulse's closed form for xi, the normalized
 * mean-square bandwidth, against a numeric integral of the pulse itself,
 * T^2 integral |g'|^2 / (4 pi^2 integral |g|^2), taken here from the
 * pulse's definition and not from the closed form. The bound then
 * follows as 1 / (8 pi^2 xi L gamma), checked at one point, and every bad
 * argument is refused with NaN.
 */
#include "doppler/RateConverter/RateConverter_core.h"
#include "doppler/estimation/estimation_core.h"
#include "dp_test.h"

#include <math.h>
#include <stdio.h>

#define PI 3.14159265358979323846

/* xi recovered from the bound: MCRB = 1 / (8 pi^2 xi L gamma) at L = 1,
   0 dB. */
static double
xi_of (int pulse, double beta, double sps)
{
  return 1.0 / (8.0 * PI * PI * dp_timing_mcrb (pulse, beta, sps, 0.0, 1.0));
}

/* The rectangle averaged over sample intervals 1/sps wide, as the
   receiver sees it: g(t) is the share of [t - 1/(2 sps), t + 1/(2 sps))
   inside [-1/2, 1/2), on a grid of step h. */
static double
rect_xi_numeric (double sps)
{
  const double h = 1e-5, w = 1.0 / sps;
  double       e = 0.0, d = 0.0, prev = 0.0;
  for (double t = -1.5; t <= 1.5; t += h)
    {
      const double lo = fmax (t - 0.5 * w, -0.5), hi = fmin (t + 0.5 * w, 0.5);
      const double g = hi > lo ? (hi - lo) / w : 0.0;
      e += g * g * h;
      d += (g - prev) * (g - prev) / h;
      prev = g;
    }
  return d / (4.0 * PI * PI * e);
}

/* The root-raised cosine: |G(f)|^2 is the raised-cosine spectrum, and
   xi is its second moment over its area (Parseval). */
static double
rrc_xi_numeric (double beta)
{
  const double h = 1e-6;
  double       e = 0.0, m = 0.0;
  for (double f = 0.0; f <= 1.0; f += h)
    {
      double p = 0.0;
      if (f <= 0.5 * (1.0 - beta))
        p = 1.0;
      else if (f <= 0.5 * (1.0 + beta))
        p = 0.5 * (1.0 + cos (PI / beta * (f - 0.5 * (1.0 - beta))));
      e += p * h;
      m += f * f * p * h;
    }
  return m / e;
}

int
main (void)
{
  static const double sps[] = { 2.0, 3.7, 4.0, 8.0, 16.0 };
  for (size_t i = 0; i < sizeof sps / sizeof *sps; i++)
    {
      const double c = xi_of (RC_PULSE_IANDD, 0.0, sps[i]);
      const double n = rect_xi_numeric (sps[i]);
      printf ("  rectangle, sps %4.1f: xi %.5f, numeric %.5f\n", sps[i], c, n);
      DP_CHECK (fabs (c - n) / n < 1e-4);
    }
  static const double beta[] = { 0.2, 0.35, 0.5, 1.0 };
  for (size_t i = 0; i < sizeof beta / sizeof *beta; i++)
    {
      const double c = xi_of (RC_PULSE_RRC, beta[i], 0.0);
      const double n = rrc_xi_numeric (beta[i]);
      printf ("  root-raised cosine, beta %.2f: xi %.5f, numeric %.5f\n",
              beta[i], c, n);
      DP_CHECK (fabs (c - n) / n < 1e-4);
    }
  /* the bound scales as 1 / (L gamma): 128 symbols at 4 dB, the
     estimator's design point (timing-estimator.md 4.1) */
  const double b = dp_timing_mcrb (RC_PULSE_IANDD, 0.0, 4.0, 4.0, 128.0);
  printf ("  rectangle, sps 4, 128 symbols, 4 dB: %.4f symbols rms\n",
          sqrt (b));
  DP_CHECK (fabs (b * 128.0 * pow (10.0, 0.4)
                  - 1.0 / (8.0 * PI * PI * xi_of (RC_PULSE_IANDD, 0.0, 4.0)))
            < 1e-12);
  /* every bad argument is refused */
  DP_CHECK (isnan (dp_timing_mcrb (RC_PULSE_NONE, 0.35, 4.0, 4.0, 128.0)));
  DP_CHECK (isnan (dp_timing_mcrb (RC_PULSE_RRC, 1.5, 4.0, 4.0, 128.0)));
  DP_CHECK (isnan (dp_timing_mcrb (RC_PULSE_IANDD, 0.0, 0.0, 4.0, 128.0)));
  DP_CHECK (isnan (dp_timing_mcrb (RC_PULSE_IANDD, 0.0, 4.0, NAN, 128.0)));
  DP_CHECK (isnan (dp_timing_mcrb (RC_PULSE_IANDD, 0.0, 4.0, 4.0, 0.0)));
  DP_TEST_END ("test_estimation_core");
}
