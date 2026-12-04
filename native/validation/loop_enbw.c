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
 *
 * `--probe` : UNSCORED (design rev 4.2, stage 1). The loop, built with bn 0
 *            (the shipped "does not steer"), is seeded with the true timing
 *            and a rate offset +-r from an EXACT-rate stimulus, acquisition
 *            off, and its timing slides through the eye. Prints: whether bn 0
 *            builds, the loop's kp and ki, ctrl_rate_max against the largest
 *            rate the slide commands, max |ctrl - ctrl_0| (the loop stays
 *            open), the realized slide against r, the passes through the eye,
 *            the detector's zero-crossing shift and slope (a raw OLS in
 *            +-0.1 symbol), and the S2 seed range's maximum beside the
 *            probe base.
 */
#include "doppler/doppler_channel/doppler_channel_core.h"
#include "doppler/ratesync/ratesync_core.h"
#include "dp_rng_test.h"
#include "dp_test.h"
#include "dp_tx_test.h"
#include "ratesync/ratesync_front_test.h"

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

/* the lock-time program's front end (ratesync_locktime.c): sps 8 = 64 / 8 */
#define P_SPS 8.0
#define P_U 64u
#define P_D 8u
#define P_M 8u
#define P_NSYM 6000u
#define P_S2B 7000000000ull
#define P_PER_SET 300000ull
#define P_PROBE0 7006300000ull

static void
probe_one (double r_ppm, int det)
{
  dp_ratesync_state_t *s = dp_ratesync_create (
      P_SPS, RATESYNC_PULSE_IANDD, 0.35, 8, P_M, 1024, 0.0, 0.707, det);
  printf ("probe: r %+.0f ppm: dp_ratesync_create(bn 0) %s\n", r_ppm,
          s ? "built" : "REFUSED");
  if (!s)
    return;
  printf ("  loop filter: kp %.3g ki %.3g bn %.3g; ctrl_rate_max %.6g, "
          "term_rate %.6g\n",
          s->loop.lf.kp, s->loop.lf.ki, s->loop.bn, s->mf->ctrl_rate_max,
          s->loop.term_rate);
  /* a slower clock emits fewer outputs from the same stream (it is
     sized want + 40 symbols): 3,900 at -10,000 ppm, else 6,000 */
  const size_t nsym = fabs (r_ppm) > 5000.0 ? 3900u : P_NSYM;
  const size_t want = nsym + 20u;
  rs_run_t     q    = { 0 };
  q.pulse           = RATESYNC_PULSE_IANDD;
  q.sps             = P_SPS;
  q.m               = P_M;
  q.bn              = 0.0;
  q.detector        = det;
  q.seeded          = 1;
  q.start           = 0.0;
  q.seed_rate       = r_ppm * 1e-6;
  q.reuse           = s;
  q.indep           = P_PROBE0;
  q.source          = 2;
  q.make            = rs_front_stimulus;
  q.front_u         = P_U;
  q.front_d         = P_D;
  q.last            = nsym - 1u;
  rs_rec_t o;
  memset (&o, 0, sizeof o);
  o.e        = (double *)calloc (want, sizeof *o.e);
  o.ted      = (double *)calloc (want, sizeof *o.ted);
  o.pos      = (double *)calloc (want, sizeof *o.pos);
  o.sym      = (long *)calloc (want, sizeof *o.sym);
  o.dec      = (signed char *)calloc (want, 1);
  o.truth    = (signed char *)calloc (want, 1);
  o.state    = (unsigned char *)calloc (want, 1);
  o.valid    = (unsigned char *)calloc (want, 1);
  o.ctrl     = (double *)calloc (want, sizeof *o.ctrl);
  o.ctrl_now = (double *)calloc (want, sizeof *o.ctrl_now);
  o.es       = (double *)calloc (want + 40u, sizeof *o.es);
  o.sent     = (signed char *)calloc (want + 40u, 1);
  DP_CHECK (o.e && o.ted && o.ctrl_now && o.es && o.sent);
  const int ran = rs_run (&q, want, &o);
  printf ("  rs_run: %s\n", ran ? "ran" : "DID NOT RUN");
  if (ran)
    {
      /* the 10 / bn_nominal outputs after the seed are discarded (the
         seed's handoff transient; `valid` needs a lock declaration, which a
         fast slide never makes, so it is not the cut) */
      const size_t k0 = 2000u;
      double       c0 = o.ctrl_now[k0], dmax = 0.0, cmax = 0.0;
      for (size_t i = k0; i < want; i++)
        {
          if (fabs (o.ctrl_now[i] - c0) > dmax)
            dmax = fabs (o.ctrl_now[i] - c0);
          if (fabs (o.ctrl_now[i]) > cmax)
            cmax = fabs (o.ctrl_now[i]);
        }
      const double rate_hi = s->loop.term_rate * (1.0 + cmax * 1e-6);
      printf (
          "  first scored output %zu; ctrl_0 %+.3f ppm; max |ctrl - ctrl_0| "
          "%.3e ppm (open if ~0); largest |ctrl| %.3f ppm; term_rate "
          "x (1 + that) = %.6g = %.3f of ctrl_rate_max\n",
          k0, c0, dmax, cmax, rate_hi, rate_hi / s->mf->ctrl_rate_max);
      /* the slide: e against the output index, from the first valid one */
      const size_t a = k0 + 50u, b = nsym;
      double       sx = 0, sy = 0, sxx = 0, sxy = 0;
      for (size_t i = a; i < b; i++)
        {
          sx += (double)i;
          sy += o.e[i];
          sxx += (double)i * (double)i;
          sxy += (double)i * o.e[i];
        }
      const double n  = (double)(b - a);
      const double sl = (n * sxy - sx * sy) / (n * sxx - sx * sx);
      printf (
          "  slide: e drifts %+.3f ppm of a symbol a symbol (seeded %+.0f); "
          "e %+.4f -> %+.4f: %.2f passes through the eye\n",
          1e6 * sl, r_ppm, o.e[a], o.e[b - 1], fabs (o.e[b - 1] - o.e[a]));
      /* the detector against the true error: raw OLS in +-0.1 symbol of the
         nearest eye, and the zero-crossing as where that line meets 0 */
      double tx = 0, ty = 0, txx = 0, txy = 0, tn = 0;
      for (size_t i = a; i < b; i++)
        {
          const double w = o.e[i] - floor (o.e[i] + 0.5);
          if (fabs (w) <= 0.1)
            {
              tx += w;
              ty += o.ted[i];
              txx += w * w;
              txy += w * o.ted[i];
              tn += 1.0;
            }
        }
      const double ks = (tn * txy - tx * ty) / (tn * txx - tx * tx);
      const double ic = (ty - ks * tx) / tn;
      printf ("  detector in +-0.1 symbol (%0.f outputs): slope K %.4f, "
              "zero crossing at e = %+.5f symbol (shift / drift per output "
              "= %+.2f outputs)\n",
              tn, ks, -ic / ks, (-ic / ks) / sl);
    }
  free (o.e);
  free (o.ted);
  free (o.pos);
  free (o.sym);
  free (o.dec);
  free (o.truth);
  free (o.state);
  free (o.valid);
  free (o.ctrl);
  free (o.ctrl_now);
  free (o.es);
  free (o.sent);
  dp_ratesync_destroy (s);
}

static void
probe (void)
{
  /* the S2 range's actual maximum seed: base + 3 (set * per_set + k), 6
     sets, k up to 50,000 draws, +2 for the noise and start seeds */
  const uint64_t s2max = P_S2B + 3ull * (5ull * P_PER_SET + 50000ull) + 2ull;
  printf ("probe seeds: S2B's largest seed %llu; the probe base %llu; gap "
          "%llu; the S-curve base 8,000,000,000\n",
          (unsigned long long)s2max, (unsigned long long)P_PROBE0,
          (unsigned long long)(P_PROBE0 - s2max));
  for (int det = RATESYNC_TED_GARDNER; det <= RATESYNC_TED_DERIVATIVE;
       det += 2)
    {
      printf ("== detector %s\n",
              det == RATESYNC_TED_GARDNER ? "Gardner" : "derivative");
      probe_one (400.0, det);
      probe_one (-400.0, det);
      probe_one (5000.0, det);
      probe_one (-5000.0, det);
      probe_one (10000.0, det);
      probe_one (-10000.0, det);
    }
}

int
main (int argc, char **argv)
{
  if (argc >= 2 && !strcmp (argv[1], "--probe"))
    {
      probe ();
      DP_TEST_END ("loop_enbw");
    }
  if (argc < 2 || strcmp (argv[1], "--rates"))
    {
      fprintf (stderr, "usage: %s --rates | --probe\n", argv[0]);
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
