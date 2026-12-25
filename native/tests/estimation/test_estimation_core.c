/* test_estimation_core.c — the estimation module's free functions.
 *
 * dp_timing_mcrb(): each pulse's closed form for xi, the normalized
 * mean-square bandwidth, against a number computed here from the pulse's
 * definition and not from the closed form: for the rectangle, the Fisher
 * information its interval-averaged samples carry under the validator's
 * noise convention; for the root-raised cosine, its spectrum's second
 * moment. The bound then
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

/* The rectangle as the receiver samples it, from the samples and not
   from any closed form: a unit symbol over [t0, t0 + 1) (in symbols), each
   sample its average over [i / sps, (i + 1) / sps). Shifting the symbol by
   +-h moves each sample by ds_i, and the Fisher information one symbol
   carries is (2 / sigma^2) sum_i (ds_i / dt)^2, with sigma^2 = sps / gamma
   the complex noise a sample when Es/N0 is referenced to the transmitted
   symbol's unit energy: the convention timing_est_noise's generator uses
   (dp_wfm_synth_snr_over_fs). Averaged over where the symbol falls on the
   sample grid, and returned as the xi with MCRB = 1 / (8 pi^2 xi L gamma),
   that is xi = sum / (4 pi^2 sps). */
static double
rect_sample (double sps, double i, double t0)
{
  const double lo = fmax (i / sps, t0), hi = fmin ((i + 1.0) / sps, t0 + 1.0);
  return hi > lo ? (hi - lo) * sps : 0.0;
}

static double
rect_xi_numeric (double sps)
{
  const double h      = 1e-7;
  const int    phases = 997;
  double       sum    = 0.0;
  for (int k = 0; k < phases; k++)
    {
      const double t0 = 2.0 + (k + 0.5) / (phases * sps);
      double       s  = 0.0;
      for (double i = 0.0; i < 6.0 * sps; i += 1.0)
        {
          const double d
              = (rect_sample (sps, i, t0 + h) - rect_sample (sps, i, t0 - h))
                / (2.0 * h);
          s += d * d;
        }
      sum += s;
    }
  return sum / phases / (4.0 * PI * PI * sps);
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
      const double c = xi_of (DP_RC_PULSE_IANDD, 0.0, sps[i]);
      const double n = rect_xi_numeric (sps[i]);
      printf ("  rectangle, sps %4.1f: xi %.5f, numeric %.5f\n", sps[i], c, n);
      DP_CHECK (fabs (c - n) / n < 1e-4);
    }
  static const double beta[] = { 0.2, 0.35, 0.5, 1.0 };
  for (size_t i = 0; i < sizeof beta / sizeof *beta; i++)
    {
      const double c = xi_of (DP_RC_PULSE_RRC, beta[i], 0.0);
      const double n = rrc_xi_numeric (beta[i]);
      printf ("  root-raised cosine, beta %.2f: xi %.5f, numeric %.5f\n",
              beta[i], c, n);
      DP_CHECK (fabs (c - n) / n < 1e-4);
    }
  /* the bound scales as 1 / (L gamma): 128 symbols at 4 dB, the
     estimator's design point (timing-estimator.md 4.1) */
  const double b = dp_timing_mcrb (DP_RC_PULSE_IANDD, 0.0, 4.0, 4.0, 128.0);
  printf ("  rectangle, sps 4, 128 symbols, 4 dB: %.4f symbols rms\n",
          sqrt (b));
  DP_CHECK (fabs (b * 128.0 * pow (10.0, 0.4)
                  - 1.0 / (8.0 * PI * PI * xi_of (DP_RC_PULSE_IANDD, 0.0, 4.0)))
            < 1e-12);
  /* every bad argument is refused */
  DP_CHECK (isnan (dp_timing_mcrb (DP_RC_PULSE_NONE, 0.35, 4.0, 4.0, 128.0)));
  DP_CHECK (isnan (dp_timing_mcrb (DP_RC_PULSE_RRC, 1.5, 4.0, 4.0, 128.0)));
  DP_CHECK (isnan (dp_timing_mcrb (DP_RC_PULSE_IANDD, 0.0, 0.0, 4.0, 128.0)));
  DP_CHECK (isnan (dp_timing_mcrb (DP_RC_PULSE_IANDD, 0.0, 4.0, NAN, 128.0)));
  DP_CHECK (isnan (dp_timing_mcrb (DP_RC_PULSE_IANDD, 0.0, 4.0, 4.0, 0.0)));
  DP_TEST_END ("test_estimation_core");
}
