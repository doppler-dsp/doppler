/**
 * @file loop_enbw.c
 * @brief Measuring a timing loop's delivered noise bandwidth (#3525): the
 *        stimulus proofs and the loop rows. DEVELOPMENT/CHARACTERIZATION, no
 *        add_test; the design is docs/design/loop-enbw.md.
 *
 * `--warp` : does dp_doppler_channel_execute_profile() realize a requested
 *            timing modulation x(t) at every tone from 1/L to 1/2 cycle per
 *            symbol? The rule was written before the run (see the design and
 *            the message that fixed it): the profile is the EXACT first
 *            difference, ppm[n] = -1e6 (D(n+1) - D(n)), D(n) = 64 x(n / 64)
 *            the intended delay in input samples; a pure tone goes through the
 *            channel and its unwrapped output phase gives the realized delay
 *            at every output sample, whose period-FFT over the intended
 *            one is the response R_k at tone k. RULE: |R_k| in 1 +- 0.005 at
 *            every k = 1 .. L/2; the phase residual after ONE common time
 *            shift (fitted, printed; expected 0 because the read-back removes
 * the group delay, bound +-1 input sample for the pipeline convention) <=
 * 0.005 rad; Re R_1 > 0.99 (a delayed eye reads positive).
 */
#include "doppler/doppler_channel/doppler_channel_core.h"
#include "doppler/fft/fft_core.h"
#include "doppler/measure/measure_core.h"
#include "dp_test.h"

#include <complex.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum
{
  L = 4096, /* the multisine's period, symbols             */
  U = 64,   /* input samples per symbol (the front's rate) */
  N = L * U /* one period, input samples                   */
};

#define WARP_AMP 1e-3 /* A_0, symbols: the cap at the low tones      */
#define WARP_RATE                                                             \
  1.5e-5 /* r_0: the rate deviation per tone, symbols per symbol */
#define WARP_PEAK_PPM 3000.0 /* the pre-check: stop above this peak rate */
#define WARP_W 0.02          /* the probe tone, cycles per input sample */

static void
warp (void)
{
  const double two_pi = 2.0 * acos (-1.0);
  double      *amp    = (double *)malloc ((L / 2) * sizeof *amp);
  double      *phi    = (double *)malloc ((L / 2 + 1) * sizeof *phi);
  /* RATE-LIMITED (rev 3 of the design): the rate deviation of tone k is
     2 pi f_k A_k, so A_k = min (A_0, r_0 / (2 pi f_k)) */
  double pred2 = 0.0;
  for (int k = 0; k < L / 2; k++)
    {
      const double f   = (double)(k + 1) / L;
      const double lim = WARP_RATE / (two_pi * f);
      amp[k]           = lim < WARP_AMP ? lim : WARP_AMP;
      const double rk  = two_pi * f * amp[k];
      pred2 += 0.5 * rk * rk;
    }
  printf (
      "warp: predicted rate rms %.1f ppm (corner at k %.1f, A at 1/2 cycle "
      "%.2e symbols)\n",
      1e6 * sqrt (pred2), WARP_RATE / (two_pi * WARP_AMP) * L, amp[L / 2 - 1]);
  /* the phases for the RATE's tone powers (the channel is driven by the
     derivative, so its crest is the constraint), not the position's */
  double *rp = (double *)malloc ((L / 2) * sizeof *rp);
  for (int k = 0; k < L / 2; k++)
    {
      const double rk = two_pi * (double)(k + 1) / L * amp[k];
      rp[k]           = rk * rk;
    }
  DP_CHECK (dp_loop_multisine_phases (phi, L, amp, rp) == DP_LOOP_BN_OK);
  free (rp);

  /* the intended delay, input samples, one period D[0 .. N] (D[N] = D[0]) */
  double *D = (double *)malloc ((N + 1) * sizeof *D);
  for (int n = 0; n <= N; n++)
    {
      double v = 0.0;
      for (int k = 1; k <= L / 2; k++)
        v += amp[k - 1]
             * cos (two_pi * (double)(((long)k * n) % (long)N) / (double)N
                    + phi[k]);
      D[n] = (double)U * v;
    }
  const size_t    total = 2u * N;
  double         *ppm   = (double *)malloc (total * sizeof *ppm);
  float _Complex *in    = (float _Complex *)malloc (total * sizeof *in);
  float _Complex *out = (float _Complex *)malloc ((total + 64) * sizeof *out);
  for (size_t n = 0; n < total; n++)
    {
      ppm[n] = -1e6 * (D[(n + 1) % N] - D[n % N]);
      in[n]  = (float)cos (two_pi * WARP_W * (double)n)
               + I * (float)sin (two_pi * WARP_W * (double)(n));
    }
  double pk = 0.0, sq = 0.0;
  for (int n = 0; n < N; n++)
    {
      if (fabs (ppm[n]) > pk)
        pk = fabs (ppm[n]);
      sq += ppm[n] * ppm[n];
    }
  printf ("warp: intended rate: peak %.1f ppm, rms %.1f ppm\n", pk,
          sqrt (sq / N));
  if (pk > WARP_PEAK_PPM)
    {
      printf ("warp: the peak rate passes %.0f ppm: stopped before the "
              "channel\n",
              WARP_PEAK_PPM);
      DP_CHECK (pk <= WARP_PEAK_PPM);
      return;
    }
  dp_doppler_channel_state_t *ch
      = dp_doppler_channel_create (64.0, 0.0, 0.0, 0.0);
  DP_CHECK (ch != NULL);
  const int64_t got = dp_doppler_channel_execute_profile (
      ch, in, total, ppm, total, out, total + 64);
  DP_CHECK (got >= (int64_t)(total - 64));
  const double gd = dp_doppler_channel_get_delay_samples (ch);
  printf ("warp: %lld output samples, group delay %.3f\n", (long long)got, gd);

  /* realized delay r_m = m - tau_m, tau_m = unwrapped phase / w + gd, over
     the SECOND period (m = N .. 2N - 1) */
  double *r  = (double *)malloc (N * sizeof *r);
  double  ph = carg ((double complex)out[0]);
  for (int m = 1; m < 2 * N; m++)
    {
      ph += carg ((double complex)out[m] * conj ((double complex)out[m - 1]));
      if (m >= N)
        r[m - N] = (double)m - (ph / (two_pi * WARP_W) + gd);
    }
  double rsq = 0.0;
  for (int i = 0; i + 1 < N; i++)
    rsq += (r[i + 1] - r[i]) * (r[i + 1] - r[i]);
  printf ("warp: realized rate rms %.1f ppm (predicted %.1f)\n",
          1e6 * sqrt (rsq / (N - 1)), 1e6 * sqrt (pred2));
  double *d2 = (double *)malloc (N * sizeof *d2);
  for (int i = 0; i < N; i++)
    d2[i] = D[i];
  dp_fft_state_t *f = dp_fft_create (N, -1, 1);
  double complex *a = (double complex *)malloc (N * sizeof *a);
  double complex *b = (double complex *)malloc (N * sizeof *b);
  double complex *A = (double complex *)malloc (N * sizeof *A);
  double complex *B = (double complex *)malloc (N * sizeof *B);
  for (int i = 0; i < N; i++)
    {
      a[i] = r[i];
      b[i] = d2[i];
    }
  DP_CHECK (dp_fft_execute_cf64 (f, a, N, A, N) == (size_t)N);
  DP_CHECK (dp_fft_execute_cf64 (f, b, N, B, N) == (size_t)N);

  /* R_k, the magnitude and the phase against the one common shift */
  double sk = 0.0, skk = 0.0;
  for (int k = 1; k <= L / 2; k++)
    {
      const double complex R = A[k] / B[k];
      sk += (double)k * carg (R);
      skk += (double)k * (double)k;
    }
  const double shift = -sk / (two_pi * skk / (double)N); /* input samples */
  double       worst_mag = 0.0, worst_ph = 0.0;
  int          kmag = 0, kph = 0;
  for (int k = 1; k <= L / 2; k++)
    {
      const double complex R  = A[k] / B[k];
      const double         em = fabs (cabs (R) - 1.0);
      const double         ep
          = fabs (carg (R) + two_pi * (double)k * shift / (double)N);
      if (em > worst_mag)
        {
          worst_mag = em;
          kmag      = k;
        }
      if (ep > worst_ph)
        {
          worst_ph = ep;
          kph      = k;
        }
    }
  const double complex R1 = A[1] / B[1];
  printf ("warp: common shift %+.3f input samples; worst |R_k| error %.2e at "
          "k %d; worst phase residual %.2e rad at k %d; Re R_1 %.5f\n",
          shift, worst_mag, kmag, worst_ph, kph, creal (R1));
  for (int k = 1; k <= L / 2;
       k     = (k < 1024 ? 4 * k : (k == 1024 ? 2047 : 2048)))
    {
      const double complex R = A[k] / B[k];
      printf ("  k %4d (f %.4f cyc/sym): |R| %.5f arg %+.5f\n", k,
              (double)k / L, cabs (R), carg (R));
      if (k == 2048)
        break;
    }
  DP_CHECK (worst_mag <= 0.005);
  DP_CHECK (worst_ph <= 0.005);
  DP_CHECK (fabs (shift)
            <= 1.0); /* expected 0: gd is removed in the read-back; +-1 is the
                        pipeline convention */
  DP_CHECK (creal (R1) > 0.99);
  dp_fft_destroy (f);
  dp_doppler_channel_destroy (ch);
  free (amp);
  free (phi);
  free (D);
  free (ppm);
  free (in);
  free (out);
  free (r);
  free (d2);
  free (a);
  free (b);
  free (A);
  free (B);
}

int
main (int argc, char **argv)
{
  if (argc > 1 && !strcmp (argv[1], "--warp"))
    warp ();
  else
    {
      fprintf (stderr, "usage: %s --warp\n", argv[0]);
      return 2;
    }
  DP_TEST_END ("loop_enbw");
}
