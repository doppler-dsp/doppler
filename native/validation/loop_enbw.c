/**
 * @file loop_enbw.c
 * @brief Measuring a timing loop's delivered noise bandwidth (#3525): the
 *        stimulus proof and the loop rows. DEVELOPMENT/CHARACTERIZATION, no
 *        add_test.
 *
 * `--rates` : does dp_doppler_channel_execute_profile() realize a CONSTANT
 *            symbol-rate offset, at every rate from 0 to +-10,000 ppm?
 * (Raising the symbol rate against a fixed sample rate is what the channel
 *            does; the channel applies the profile one sample at a time, so
 *            exact constant rates across the range mean any profile inside it
 *            is realized up to the resampler's interpolation, which the same
 *            run bounds by the residual from the line.)
 *
 *            A pure tone (0.02 cycles per input sample, 2,000,000 samples)
 *            goes through with ppm[n] = p. The realized delay at each output
 *            sample m is m - tau_m, tau_m = unwrapped phase / (2 pi w) + the
 *            group delay; the profile convention is ppm = -1e6 d(delay)/dn,
 *            so the REQUESTED delay slope is -p * 1e-6 per sample.
 *
 *            RULE, fixed before the run: for p in 0, +-1, +-100, +-500,
 * +-1250,
 *            +-2500, +-10000 ppm, over m >= 10,000 (the filter's start):
 *              (1) realized slope (least squares) against requested:
 *                  |realized / requested - 1| <= 1e-3 for p != 0, which also
 *                  fixes the sign; for p = 0 the realized rate <= 1e-3 ppm;
 *              (2) the residual from the line: rms <= 0.01 input sample at
 *                  every point (the interpolation bound), printed with its
 *                  maximum and the quadratic term's delay over the record.
 *            A failed point is reported; no rerun with other numbers.
 */
#include "doppler/doppler_channel/doppler_channel_core.h"
#include "dp_test.h"

#include <complex.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum
{
  NSAMP = 2000000, /* input samples a point                   */
  SKIP  = 10000    /* output samples dropped: the filter's start */
};

#define W_TONE 0.02 /* the probe tone, cycles per input sample */
#define SLOPE_TOL 1e-3
#define ZERO_PPM 1e-3
#define RESID_RMS 0.01

static const double RATES[] = { 0,    1,     -1,   100,   -100,  500,   -500,
                                1250, -1250, 2500, -2500, 10000, -10000 };

static int
one_rate (double p, const float _Complex *in, double *ppm, float _Complex *out,
          size_t cap)
{
  const double two_pi = 2.0 * acos (-1.0);
  for (size_t n = 0; n < NSAMP; n++)
    ppm[n] = p;
  dp_doppler_channel_state_t *ch
      = dp_doppler_channel_create (64.0, 0.0, 0.0, 0.0);
  DP_CHECK (ch != NULL);
  const int64_t got = dp_doppler_channel_execute_profile (ch, in, NSAMP, ppm,
                                                          NSAMP, out, cap);
  const double  gd  = dp_doppler_channel_get_delay_samples (ch);
  DP_CHECK (got > SKIP + 1000);
  dp_doppler_channel_destroy (ch);

  /* realized delay r_m, input samples, per output sample */
  const size_t M  = (size_t)got;
  double      *r  = (double *)malloc (M * sizeof *r);
  double       ph = carg ((double complex)out[0]);
  r[0]            = 0.0 - (ph / (two_pi * W_TONE) + gd);
  for (size_t m = 1; m < M; m++)
    {
      ph += carg ((double complex)out[m] * conj ((double complex)out[m - 1]));
      r[m] = (double)m - (ph / (two_pi * W_TONE) + gd);
    }
  /* least-squares line and quadratic over m >= SKIP (centered) */
  const size_t n  = M - SKIP;
  const double c  = 0.5 * (double)(n - 1);
  double       sy = 0, sx2 = 0, sxy = 0, sx4 = 0, sx2y = 0;
  for (size_t i = 0; i < n; i++)
    {
      const double x = (double)i - c, y = r[SKIP + i];
      sy += y;
      sx2 += x * x;
      sxy += x * y;
      sx4 += x * x * x * x;
      sx2y += x * x * y;
    }
  const double mean  = sy / (double)n;
  const double slope = sxy / sx2;
  /* quadratic coefficient (the x^2 term with the mean removed) */
  const double c2 = (sx2y - sx2 * mean) / (sx4 - sx2 * sx2 / (double)n);
  double       sq = 0, mx = 0;
  for (size_t i = 0; i < n; i++)
    {
      const double x = (double)i - c;
      const double e = r[SKIP + i] - (mean + slope * x);
      sq += e * e;
      if (fabs (e) > mx)
        mx = fabs (e);
    }
  free (r);
  const double rms      = sqrt (sq / (double)n);
  const double want     = -p * 1e-6;
  const double real_ppm = -slope * 1e6;
  const double curv     = c2 * c * c; /* delay the x^2 term adds at the ends */
  int          ok;
  if (p == 0.0)
    ok = fabs (real_ppm) <= ZERO_PPM;
  else
    ok = fabs (slope / want - 1.0) <= SLOPE_TOL;
  if (rms > RESID_RMS)
    ok = 0;
  printf ("rate %+8.0f ppm: realized %+14.6f ppm (ratio %.6f), residual rms "
          "%.2e max %.2e sample, quadratic term %.2e sample at the ends  %s\n",
          p, real_ppm, p != 0.0 ? real_ppm / p : 0.0, rms, mx, curv,
          ok ? "ok" : "FAIL");
  return ok;
}

int
main (int argc, char **argv)
{
  if (argc < 2 || strcmp (argv[1], "--rates"))
    {
      fprintf (stderr, "usage: %s --rates\n", argv[0]);
      return 2;
    }
  const double    two_pi = 2.0 * acos (-1.0);
  const size_t    cap    = NSAMP + NSAMP / 40 + 64;
  float _Complex *in     = (float _Complex *)malloc (NSAMP * sizeof *in);
  float _Complex *out    = (float _Complex *)malloc (cap * sizeof *out);
  double         *ppm    = (double *)malloc (NSAMP * sizeof *ppm);
  for (size_t n = 0; n < NSAMP; n++)
    in[n] = (float)cos (two_pi * W_TONE * (double)n)
            + I * (float)sin (two_pi * W_TONE * (double)n);
  int bad = 0;
  for (size_t k = 0; k < sizeof RATES / sizeof *RATES; k++)
    bad += !one_rate (RATES[k], in, ppm, out, cap);
  printf ("rates: %d of %zu points failed\n", bad,
          sizeof RATES / sizeof *RATES);
  DP_CHECK (bad == 0);
  free (in);
  free (out);
  free (ppm);
  DP_TEST_END ("loop_enbw");
}
