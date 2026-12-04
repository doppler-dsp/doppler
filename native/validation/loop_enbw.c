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
#include "doppler/RateConverter/RateConverter_private.h"
#include "doppler/awgn/awgn_core.h"
#include "doppler/doppler_channel/doppler_channel_core.h"
#include "doppler/loop_filter/loop_filter_core.h"
#include "doppler/ratesync/ratesync_core.h"
#include "doppler/ratesync/ratesync_private.h"
#include "dp_rng_test.h"
#include "dp_test.h"
#include "dp_tx_test.h"
#include "ratesync/ratesync_front_test.h"
#include "ratesync/ratesync_score_test.h"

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

/* ---- the pilot (design rev 4.2, stage 2): characterization, no pass/fail */

#define PL_K0 2000u /* outputs discarded after the seed: 10 / bn_nominal */
#define PL_S 40u
#define PL_BASE 8000000000ull

typedef struct
{
  size_t  n;
  double *e;     /* true timing error, symbols, unwrapped        */
  double *ted;   /* the detector output (after ted_scale)        */
  double  dctrl; /* max |ctrl - ctrl_0|, ppm                   */
} slide_t;

static double g_esn0 = 4.0; /* the Es/N0 of a noisy slide_run_g, dB */

/* One open-loop slide: bn 0, seeded true timing and +r, exact-rate stimulus,
   acquisition off; `pad` the stimulus' start position (0-7). */
static int
slide_run_g (int det, int noisy, double r_ppm, size_t pad, size_t front_o,
             size_t fu, size_t fd, uint64_t indep, double bn, size_t nsym_in,
             slide_t *out)
{
  const size_t nsym
      = nsym_in ? nsym_in : (fabs (r_ppm) > 5000.0 ? 3900u : P_NSYM);
  const size_t want = nsym + 20u;
  rs_run_t     q    = { 0 };
  q.pulse           = RATESYNC_PULSE_IANDD;
  q.sps             = P_SPS;
  q.m               = P_M;
  q.bn              = bn;
  q.detector        = det;
  q.seeded          = 1;
  q.seed_rate       = r_ppm * 1e-6;
  q.indep           = indep;
  q.noisy           = noisy;
  q.esn0_db         = g_esn0;
  q.noise_seed      = indep + 1u;
  q.source          = 2;
  q.make            = rs_front_stimulus;
  q.front_u         = fu;
  q.front_d         = fd;
  q.pad             = pad;
  q.front_o         = front_o;
  q.last            = nsym - 1u;
  rs_rec_t o;
  memset (&o, 0, sizeof o);
  o.e            = (double *)calloc (want, sizeof *o.e);
  o.ted          = (double *)calloc (want, sizeof *o.ted);
  o.pos          = (double *)calloc (want, sizeof *o.pos);
  o.sym          = (long *)calloc (want, sizeof *o.sym);
  o.dec          = (signed char *)calloc (want, 1);
  o.truth        = (signed char *)calloc (want, 1);
  o.state        = (unsigned char *)calloc (want, 1);
  o.valid        = (unsigned char *)calloc (want, 1);
  o.ctrl         = (double *)calloc (want, sizeof *o.ctrl);
  o.ctrl_now     = (double *)calloc (want, sizeof *o.ctrl_now);
  o.es           = (double *)calloc (want + 40u, sizeof *o.es);
  o.sent         = (signed char *)calloc (want + 40u, 1);
  const int ran  = rs_run (&q, want, &o);
  double    dmax = 0.0;
  if (ran)
    for (size_t i = PL_K0; i < nsym; i++)
      if (fabs (o.ctrl_now[i] - o.ctrl_now[PL_K0]) > dmax)
        dmax = fabs (o.ctrl_now[i] - o.ctrl_now[PL_K0]);
  out->n     = nsym;
  out->e     = o.e;
  out->ted   = o.ted;
  out->dctrl = dmax;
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
  if (!ran)
    {
      free (o.e);
      free (o.ted);
    }
  return ran;
}

static int
slide_run_cfg (int det, int noisy, double r_ppm, size_t pad, size_t front_o,
               uint64_t indep, double bn, size_t nsym_in, slide_t *out)
{
  return slide_run_g (det, noisy, r_ppm, pad, front_o, P_U, P_D, indep, bn,
                      nsym_in, out);
}

static int
slide_run (int det, int noisy, double r_ppm, size_t pad, uint64_t indep,
           slide_t *out)
{
  return slide_run_cfg (det, noisy, r_ppm, pad, 0, indep, 0.0, 0, out);
}

static double
t95n (size_t dof)
{
  return 1.960 + 2.4 / (double)dof + 2.0 / ((double)dof * (double)dof);
}

/* OLS of ted on the wrapped true error within +-w; the slope K, the zero
   crossing, and the drift of e per output (for the shift in outputs). */
static int
slide_k (const slide_t *s, double w, double *k, double *zero, double *drift)
{
  double sx = 0, sy = 0, sxx = 0, sxy = 0, n = 0;
  double ix = 0, iy = 0, ixx = 0, ixy = 0, in = 0;
  for (size_t i = PL_K0 + 50u; i < s->n; i++)
    {
      const double t = s->e[i] - floor (s->e[i] + 0.5);
      if (fabs (t) <= w)
        {
          sx += t;
          sy += s->ted[i];
          sxx += t * t;
          sxy += t * s->ted[i];
          n += 1.0;
        }
      ix += (double)i;
      iy += s->e[i];
      ixx += (double)i * (double)i;
      ixy += (double)i * s->e[i];
      in += 1.0;
    }
  if (n < 20.0)
    return 0;
  *k     = (n * sxy - sx * sy) / (n * sxx - sx * sx);
  *zero  = -((sy - *k * sx) / n) / *k;
  *drift = (in * ixy - ix * iy) / (in * ixx - ix * ix);
  return 1;
}

/* least squares for a + c1 t + c3 t^3 over the bins; 3x3 normal equations */
static void
cubic_fit (const double *t, const double *y, size_t n, double *a, double *c1,
           double *c3)
{
  double A[3][4] = { { 0 } };
  for (size_t i = 0; i < n; i++)
    {
      const double b[3] = { 1.0, t[i], t[i] * t[i] * t[i] };
      for (int p = 0; p < 3; p++)
        {
          for (int q = 0; q < 3; q++)
            A[p][q] += b[p] * b[q];
          A[p][3] += b[p] * y[i];
        }
    }
  for (int p = 0; p < 3; p++)
    {
      for (int q = p + 1; q < 3; q++)
        {
          const double f = A[q][p] / A[p][p];
          for (int c = p; c < 4; c++)
            A[q][c] -= f * A[p][c];
        }
    }
  double v[3];
  for (int p = 2; p >= 0; p--)
    {
      double r = A[p][3];
      for (int q = p + 1; q < 3; q++)
        r -= A[p][q] * v[q];
      v[p] = r / A[p][p];
    }
  *a  = v[0];
  *c1 = v[1];
  *c3 = v[2];
}

/* The window rule (design rev 4.2, corrected): K(w) = the OLS slope of the RAW
   samples (t = the wrapped true error, y = the detector output) within
   |t - t0| <= w, pooled over the `records` records; the reference is the
   smallest w on {0.02 .. 0.30, step 0.02} holding at least 200 samples a
   record; the window is the largest w with |K(w) / K(ref) - 1| <= 0.005.
   Returns 0 and no window when no w holds 200 samples a record (the first
   pilot run kept a default window when its reference was NaN and so never
   applied the rule: a refusal is loud, never a default). kw gets every K(w)
   (NaN where under 3 samples), *wref the reference. */
static int
window_rule (const double *t, const double *y, size_t n, size_t records,
             double t0, double *w, double *wref, double *kw, size_t *ng)
{
  double kref = NAN;
  *w          = 0.0;
  *wref       = 0.0;
  *ng         = 0;
  for (double cand = 0.02; cand < 0.305; cand += 0.02)
    {
      double sx = 0, sy = 0, sxx = 0, sxy = 0, c = 0;
      for (size_t i = 0; i < n; i++)
        if (fabs (t[i] - t0) <= cand)
          {
            sx += t[i];
            sy += y[i];
            sxx += t[i] * t[i];
            sxy += t[i] * y[i];
            c += 1.0;
          }
      kw[*ng] = c >= 3.0 ? (c * sxy - sx * sy) / (c * sxx - sx * sx) : NAN;
      if (isnan (kref) && c >= 200.0 * (double)records)
        {
          kref  = kw[*ng];
          *wref = cand;
        }
      if (!isnan (kref) && fabs (kw[*ng] / kref - 1.0) <= 0.005)
        *w = cand;
      (*ng)++;
    }
  return !isnan (kref);
}

/* the guard's own test: an exact line takes the window to 0.30 with its
   reference where 200 samples a record first fit; data too sparse for any w
   to hold 200 samples a record is REFUSED, no window kept */
static void
window_rule_selftest (void)
{
  enum
  {
    N = 4000
  };
  static double t[N], y[N];
  double        w, wref, kw[16];
  size_t        ng;
  for (size_t i = 0; i < N; i++)
    {
      t[i] = -0.5 + (double)i / (double)N;
      y[i] = 0.9 * t[i];
    }
  /* 4000 samples over a symbol: 200 inside +-w from w = 0.025 -> 0.04 */
  DP_CHECK (window_rule (t, y, N, 1, 0.0, &w, &wref, kw, &ng) == 1);
  DP_CHECK (fabs (w - 0.30) < 1e-9 && fabs (wref - 0.04) < 1e-9);
  DP_CHECK (fabs (kw[1] - 0.9) < 1e-9);
  DP_CHECK (window_rule (t, y, N, 100, 0.0, &w, &wref, kw, &ng) == 0);
  DP_CHECK (w == 0.0 && wref == 0.0);
  printf ("window rule self-test: a line reaches w = 0.30 with its reference "
          "at 0.04; 100 records of 4,000 samples are refused (no window "
          "kept)\n");
}

static void
pilot (void)
{
  window_rule_selftest ();
  const double rates[4] = { 400.0, -400.0, 5000.0, -5000.0 };
  uint64_t     row      = 0;
  for (int det = RATESYNC_TED_GARDNER; det <= RATESYNC_TED_DERIVATIVE;
       det += 2)
    {
      const char *name
          = det == RATESYNC_TED_GARDNER ? "Gardner" : "derivative";
      /* (a) the noiseless shape, PER RATE and sign: bin means over the
         records. Model-free window: K(w) = the OLS slope of the bin means
         over |t - t0| <= w about the zero crossing t0; w = the largest on
         the grid with |K(w) / K(0.02) - 1| <= 0.005, the smallest over the
         four shapes. The cubic a + c1 t + c3 t^3 (+ c2 t^2) is a printed
         description only, with its residual over |t| <= 0.3. */
      enum
      {
        NB = 64
      };
      double w = 0.30;
      for (int ri = 0; ri < 4; ri++)
        {
          double  bs[NB] = { 0 }, bn_[NB] = { 0 };
          double *rt = (double *)malloc (PL_S * 4000u * sizeof *rt);
          double *ry = (double *)malloc (PL_S * 4000u * sizeof *ry);
          size_t  nr = 0, nrec = 0;
          for (size_t k = 0; k < PL_S; k++)
            {
              slide_t s;
              if (!slide_run (det, 0, rates[ri], 0,
                              PL_BASE + 3ull * (row * 1000 + k), &s))
                {
                  printf ("%s clean r %+.0f record %zu DID NOT RUN\n", name,
                          rates[ri], k);
                  continue;
                }
              for (size_t i = PL_K0 + 50u; i < s.n; i++)
                {
                  const double t = s.e[i] - floor (s.e[i] + 0.5);
                  int          b = (int)floor ((t + 0.5) * NB);
                  if (b < 0)
                    b = 0;
                  if (b >= NB)
                    b = NB - 1;
                  bs[b] += s.ted[i];
                  bn_[b] += 1.0;
                  rt[nr]   = t;
                  ry[nr++] = s.ted[i];
                }
              nrec++;
              free (s.e);
              free (s.ted);
            }
          row++;
          double tt[NB], yy[NB];
          size_t nn = 0;
          for (int b = 0; b < NB; b++)
            {
              const double t = ((double)b + 0.5) / NB - 0.5;
              if (bn_[b] > 0)
                {
                  tt[nn] = t;
                  yy[nn] = bs[b] / bn_[b];
                  nn++;
                }
            }
          /* zero crossing: the sign change nearest t = 0, interpolated */
          double t0 = 0.0;
          for (size_t i = 0; i + 1 < nn; i++)
            if (fabs (tt[i]) < 0.15 && yy[i] <= 0.0 && yy[i + 1] > 0.0)
              {
                t0 = tt[i] - yy[i] * (tt[i + 1] - tt[i]) / (yy[i + 1] - yy[i]);
                break;
              }
          double kw[16], wr;
          size_t ng;
          double wref;
          DP_CHECK (window_rule (rt, ry, nr, nrec, t0, &wr, &wref, kw, &ng)
                    == 1);
          free (rt);
          free (ry);
          /* the cubic, as a description, with its residual rms */
          double ct[NB], cy[NB];
          size_t cn = 0;
          for (size_t i = 0; i < nn; i++)
            if (fabs (tt[i]) <= 0.3)
              {
                ct[cn]   = tt[i];
                cy[cn++] = yy[i];
              }
          double a, c1, c3;
          cubic_fit (ct, cy, cn, &a, &c1, &c3);
          double rr = 0.0;
          for (size_t i = 0; i < cn; i++)
            {
              const double f = a + c1 * ct[i] + c3 * ct[i] * ct[i] * ct[i];
              rr += (cy[i] - f) * (cy[i] - f);
            }
          printf (
              "== %s noiseless shape r %+.0f: zero crossing t0 %+.5f; K(w) "
              "about t0, w = 0.02 .. 0.30 step 0.02:",
              name, rates[ri], t0);
          for (size_t g = 0; g < ng; g++)
            printf (" %.3f", kw[g]);
          printf ("\n   reference w %.2f; window by the rule w = %.2f; cubic "
                  "(description): a "
                  "%+.4f c1 %.4f c3 %+.4f, residual rms %.4f over |t| <= "
                  "0.3\n",
                  wref, wr, a, c1, c3, sqrt (rr / (double)cn));
          if (wr < w)
            w = wr;
        }
      printf ("  window for %s = %.2f (the smallest over the four shapes)\n",
              name, w);
      /* (b) (c) K per record, each row */
      for (int noisy = 0; noisy <= 1; noisy++)
        for (int ri = 0; ri < 4; ri++)
          {
            double ks[PL_S], zs[PL_S];
            size_t m  = 0;
            double dc = 0.0;
            for (size_t k = 0; k < PL_S; k++)
              {
                slide_t s;
                if (!slide_run (det, noisy, rates[ri], 0,
                                PL_BASE
                                    + 3ull
                                          * ((row + 100u * (uint64_t)noisy
                                              + (uint64_t)ri)
                                                 * 1000
                                             + k),
                                &s))
                  continue;
                double kk, zero, drift;
                if (slide_k (&s, w, &kk, &zero, &drift))
                  {
                    ks[m] = kk;
                    zs[m] = zero / drift; /* outputs */
                    m++;
                  }
                if (s.dctrl > dc)
                  dc = s.dctrl;
                free (s.e);
                free (s.ted);
              }
            double mk = 0, mz = 0;
            for (size_t i = 0; i < m; i++)
              {
                mk += ks[i];
                mz += zs[i];
              }
            mk /= (double)m;
            mz /= (double)m;
            double vk = 0, vz = 0;
            for (size_t i = 0; i < m; i++)
              {
                vk += (ks[i] - mk) * (ks[i] - mk);
                vz += (zs[i] - mz) * (zs[i] - mz);
              }
            const double sk = sqrt (vk / (double)(m - 1));
            const double sz = sqrt (vz / (double)(m - 1));
            const double t  = t95n (m - 1);
            double       S  = 2.0;
            for (int it = 0; it < 20; it++)
              {
                const double tt2 = t95n ((size_t)ceil (S) - 1u);
                S                = ceil (pow (tt2 * sk / (0.015 * mk), 2.0));
                if (S < 3.0)
                  S = 3.0;
              }
            printf ("%s %s r %+6.0f: %zu records, K %.4f +- %.4f (t 95%%), "
                    "sd %.4f; zero shift %+.2f +- %.2f outputs (sd %.2f); "
                    "S for 1.5%% = %.0f; max|ctrl-ctrl0| %.1e ppm\n",
                    name, noisy ? "4 dB " : "clean", rates[ri], m, mk,
                    t * sk / sqrt ((double)m), sk, mz,
                    t * sz / sqrt ((double)m), sz, S, dc);
          }
      row += 8;
    }
  /* (d) the derivative at +5000 clean, per stimulus start position */
  for (size_t pad = 0; pad < 8; pad++)
    {
      double ks[PL_S];
      size_t m = 0;
      for (size_t k = 0; k < PL_S; k++)
        {
          slide_t s;
          if (!slide_run (RATESYNC_TED_DERIVATIVE, 0, 5000.0, pad,
                          PL_BASE + 3ull * ((5000u + pad) * 1000 + k), &s))
            continue;
          double kk, zero, drift;
          if (slide_k (&s, 0.1, &kk, &zero, &drift))
            ks[m++] = kk;
          free (s.e);
          free (s.ted);
        }
      double mk = 0;
      for (size_t i = 0; i < m; i++)
        mk += ks[i];
      mk /= (double)m;
      double vk = 0;
      for (size_t i = 0; i < m; i++)
        vk += (ks[i] - mk) * (ks[i] - mk);
      printf ("derivative clean +5000, start position (pad) %zu: %zu records, "
              "K %.4f +- %.4f (window +-0.1 for the position check)\n",
              pad, m, mk,
              t95n (m - 1) * sqrt (vk / (double)(m - 1) / (double)m));
    }
}

/* ---- step 0: the analytic S-curve against the measured one, per pad ---- */

enum
{
  AN_NB = 76 /* measured bins of 1/128 symbol over +-0.3 (0.6 * 128 = 76.8) */
};

/* OLS slope of y(t) over the points within +-w of 0 (NAN under 3 points) */
static double
curve_k (const double *t, const double *y, size_t n, double w)
{
  double sx = 0, sy = 0, sxx = 0, sxy = 0, c = 0;
  for (size_t i = 0; i < n; i++)
    if (fabs (t[i]) <= w && !isnan (y[i]))
      {
        sx += t[i];
        sy += y[i];
        sxx += t[i] * t[i];
        sxy += t[i] * y[i];
        c += 1.0;
      }
  return c >= 3.0 ? (c * sxy - sx * sy) / (c * sxx - sx * sx) : NAN;
}

/* Gardner's analytic curve from the REAL cascade's isolated-symbol response:
   the symbol is `amp` high for 8 inputs, shifted by q = 0 .. 7 inputs, read at
   the strobes; g sampled at 1/8 symbol, peak at 0. */
static int
gardner_pulse (dp_ratesync_state_t *s, double amp, double *g, int *half)
{
  enum
  {
    NS = 400,
    NI = NS * 8,
    GN = 80
  };
  static float _Complex x[NI];
  static double gx[8 * 40], gy[8 * 40];
  size_t        np   = 0;
  double        best = 0.0, bx = 0.0;
  for (int q = 0; q < 8; q++)
    {
      dp_ratesync_reset (s);
      memset (x, 0, sizeof x);
      for (int j = 0; j < 8; j++)
        x[1600 + q + j] = (float)amp;
      long n = 0;
      for (int i = 0; i < NI; i++)
        {
          float _Complex y;
          if (ratesync_step (s, x[i], &y))
            {
              if (fabs (crealf (y)) > 1e-9 && np < 8 * 40)
                {
                  gx[np] = (double)n - q / 8.0;
                  gy[np] = crealf (y);
                  if (gy[np] > best)
                    {
                      best = gy[np];
                      bx   = gx[np];
                    }
                  np++;
                }
              n++;
            }
        }
    }
  /* bin to 1/8 symbol about the peak */
  for (int i = 0; i < GN; i++)
    g[i] = 0.0;
  for (size_t i = 0; i < np; i++)
    {
      const int b = (int)lround ((gx[i] - bx) * 8.0) + GN / 2;
      if (b >= 0 && b < GN)
        g[b] = gy[i];
    }
  *half = GN / 2;
  return np > 0;
}

static double
g_at (const double *g, int half, double u)
{
  const double v = u * 8.0 + (double)half;
  const int    i = (int)floor (v);
  if (i < 0 || i + 1 >= 2 * half)
    return 0.0;
  const double f = v - (double)i;
  return g[i] * (1.0 - f) + g[i + 1] * f;
}

/* OLS slope of the raw samples within |t| <= w (t the wrapped true error) */
static double
raw_k (const slide_t *s, double w)
{
  double sx = 0, sy = 0, sxx = 0, sxy = 0, c = 0;
  for (size_t i = PL_K0 + 50u; i < s->n; i++)
    {
      const double t = s->e[i] - floor (s->e[i] + 0.5);
      if (fabs (t) <= w)
        {
          sx += t;
          sy += s->ted[i];
          sxx += t * t;
          sxy += t * s->ted[i];
          c += 1.0;
        }
    }
  return c >= 3.0 ? (c * sxy - sx * sy) / (c * sxx - sx * sx) : NAN;
}

/* mean and 95% half-width (t, record as the unit) of v[0 .. n) */
static void
mean_hw (const double *v, size_t n, double *m, double *hw)
{
  double s = 0, q = 0;
  size_t c = 0;
  for (size_t i = 0; i < n; i++)
    if (!isnan (v[i]))
      {
        s += v[i];
        c++;
      }
  *m  = c ? s / (double)c : NAN;
  *hw = NAN;
  if (c > 2)
    {
      for (size_t i = 0; i < n; i++)
        if (!isnan (v[i]))
          q += (v[i] - *m) * (v[i] - *m);
      *hw = t95n (c - 1) * sqrt (q / (double)(c - 1) / (double)c);
    }
}

static void
analytic (void)
{
  enum
  {
    NA = 154,
    NR = 40
  };
  /* the seeds 8000800000 + 3 ((pad + 8 (det / 2)) * 1000 + k) are all
     distinct only for det in {0, 2}, pad < 8, k < NR < 1000 */
  DP_CHECK (NR < 1000);
  {
    uint64_t last = 0;
    for (int d2 = 0; d2 <= 2; d2 += 2)
      for (int pd = 0; pd < 8; pd++)
        for (uint64_t k = 0; k < NR; k++)
          {
            const uint64_t sd2
                = 3ull * ((uint64_t)(pd + 8 * (d2 / 2)) * 1000 + k);
            DP_CHECK (sd2 >= last);
            last = sd2 + 1;
          }
  }
  /* amplitude at RateSync's input: the front stimulus with every symbol +1 */
  rs_run_t q = { 0 };
  q.front_u  = P_U;
  q.front_d  = P_D;
  int8_t ones[200];
  memset (ones, 1, sizeof ones);
  size_t          n = 0;
  double          eye, per;
  float _Complex *x = rs_front_stimulus (&q, 200, ones, &n, &eye, &per);
  DP_CHECK (x != NULL);
  double a1 = 0, a2 = 0;
  size_t c = 0;
  for (size_t i = n / 4; i < 3 * n / 4; i++)
    {
      const double m = cabsf (x[i]);
      a1 += m;
      a2 += m * m;
      c++;
    }
  free (x);
  const double A = a1 / (double)c;
  printf ("amplitude at RateSync's input (all +1 symbols): mean |x| %.5f, "
          "mean |x|^2 %.5f (A^2 = %.5f)\n",
          A, a2 / (double)c, A * A);
  dp_ratesync_state_t *sd
      = dp_ratesync_create (P_SPS, RATESYNC_PULSE_IANDD, 0.35, 8, P_M, 1024,
                            0.0, 0.707, RATESYNC_TED_DERIVATIVE);
  dp_ratesync_state_t *sg
      = dp_ratesync_create (P_SPS, RATESYNC_PULSE_IANDD, 0.35, 8, P_M, 1024,
                            0.0, 0.707, RATESYNC_TED_GARDNER);
  DP_CHECK (sd && sg);
  double tz, ts;
  DP_CHECK (dp_RateConverter_derivative_ted (sd->mf, &tz, &ts) == DP_OK);
  printf ("tables: derivative zero %+.5f symbol, slope %.5g; ted_scale "
          "derivative %.6g Gardner %.6g\n",
          tz, ts, sd->loop.ted_scale, sg->loop.ted_scale);
  /* analytic derivative at 1/256 over +-0.3 */
  double at[NA], ed[NA], eg[NA], gp[80];
  int    half;
  for (int i = 0; i < NA; i++)
    at[i] = -0.3 + 0.6 * (double)i / (NA - 1);
  DP_CHECK (dp_RateConverter_derivative_error (sd->mf, NA, at, ed) == DP_OK);
  for (int i = 0; i < NA; i++)
    ed[i] *= sd->loop.ted_scale;
  /* Gardner: unit amplitude (the pulse response at amp 1) */
  DP_CHECK (gardner_pulse (sg, 1.0, gp, &half));
  for (int i = 0; i < NA; i++)
    {
      double e = 0.0;
      for (int k = -4; k <= 4; k++)
        e += g_at (gp, half, at[i] - 0.5 - k)
             * (g_at (gp, half, at[i] - k) - g_at (gp, half, at[i] - 1.0 - k));
      eg[i] = e * sg->loop.ted_scale;
    }
  printf ("Gardner pulse response g at 1/8 symbol about its peak:");
  for (int i = -12; i <= 12; i++)
    printf (" %.4f", gp[half + i]);
  printf ("\n");
  /* measured, per pad and pooled */
  double mb[8][AN_NB], mn[8][AN_NB], gb[AN_NB], gn[AN_NB], gmb[8][AN_NB],
      gmn[8][AN_NB];
  memset (mb, 0, sizeof mb);
  memset (mn, 0, sizeof mn);
  memset (gmb, 0, sizeof gmb);
  memset (gmn, 0, sizeof gmn);
  static double       kr[2][8][NR][6];
  static const double wk[6] = { 0.02, 0.04, 0.06, 0.10, 0.12, 0.14 };
  (void)gb;
  (void)gn;
  for (int det = 0; det <= 2; det += 2)
    for (int pad = 0; pad < 8; pad++)
      for (size_t k = 0; k < NR; k++)
        {
          slide_t sl;
          if (!slide_run (
                  det, 0, 5000.0, (size_t)pad,
                  8000800000ull
                      + 3ull * ((uint64_t)(pad + 8 * (det / 2)) * 1000 + k),
                  &sl))
            continue;
          for (size_t i = PL_K0 + 50u; i < sl.n; i++)
            {
              const double t = sl.e[i] - floor (sl.e[i] + 0.5);
              const int    b = (int)floor ((t + 0.3) * 128.0);
              if (b >= 0 && b < AN_NB)
                {
                  if (det)
                    {
                      mb[pad][b] += sl.ted[i];
                      mn[pad][b] += 1.0;
                    }
                  else
                    {
                      gmb[pad][b] += sl.ted[i];
                      gmn[pad][b] += 1.0;
                    }
                }
            }
          for (int g = 0; g < 6; g++)
            kr[det / 2][pad][k][g] = raw_k (&sl, wk[g]);
          free (sl.e);
          free (sl.ted);
        }
  const double w[6] = { 0.02, 0.04, 0.06, 0.10, 0.12, 0.14 };
  for (int det = 0; det <= 2; det += 2)
    {
      const char   *name    = det ? "derivative" : "Gardner";
      const double *an      = det ? ed : eg;
      double (*bsum)[AN_NB] = det ? mb : gmb;
      double (*bcnt)[AN_NB] = det ? mn : gmn;
      printf ("== %s: K(w) over |t| <= w for w = 0.02 0.04 0.06 0.10 0.12 "
              "0.14\n",
              name);
      printf ("  analytic, unit amplitude:");
      for (int i = 0; i < 6; i++)
        printf (" %.3f", curve_k (at, an, NA, w[i]));
      printf ("\n  analytic x A^2          :");
      for (int i = 0; i < 6; i++)
        printf (" %.3f", A * A * curve_k (at, an, NA, w[i]));
      printf ("\n");
      for (int pad = -1; pad < 8; pad++)
        {
          double t[AN_NB], y[AN_NB];
          for (int b = 0; b < AN_NB; b++)
            {
              double sm = 0, cn = 0;
              for (int p2 = 0; p2 < 8; p2++)
                if (pad < 0 || p2 == pad)
                  {
                    sm += bsum[p2][b];
                    cn += bcnt[p2][b];
                  }
              t[b] = ((double)b + 0.5) / 128.0 - 0.3;
              y[b] = cn > 0 ? sm / cn : NAN;
            }
          if (pad < 0)
            printf ("  measured pad-pooled     :");
          else
            printf ("  measured pad %d          :", pad);
          for (int i = 0; i < 6; i++)
            printf (" %.3f", curve_k (t, y, AN_NB, w[i]));
          /* the spike: the point-to-point slope near 0 */
          printf ("   | y at t = -0.03 .. +0.03 step 1/128:");
          for (int b = AN_NB / 2 - 4; b <= AN_NB / 2 + 4; b++)
            printf (" %+.3f", y[b]);
          printf ("\n");
        }
      {
        printf ("  record-unit K(w) +- 95%% half-width, and D = K(0.02) - "
                "K(0.04), pad-pooled then per pad (analytic x A^2 beside):\n");
        const double ka[6] = { A * A * curve_k (at, an, NA, w[0]),
                               A * A * curve_k (at, an, NA, w[1]),
                               A * A * curve_k (at, an, NA, w[2]),
                               A * A * curve_k (at, an, NA, w[3]),
                               A * A * curve_k (at, an, NA, w[4]),
                               A * A * curve_k (at, an, NA, w[5]) };
        for (int pad = -1; pad < 8; pad++)
          {
            double v[6][8 * NR], d[8 * NR];
            size_t n_ = 0;
            for (int p2 = 0; p2 < 8; p2++)
              if (pad < 0 || p2 == pad)
                for (size_t k = 0; k < NR; k++)
                  {
                    for (int g = 0; g < 6; g++)
                      v[g][n_] = kr[det / 2][p2][k][g];
                    d[n_] = v[0][n_] - v[1][n_];
                    n_++;
                  }
            if (pad < 0)
              printf ("   pooled :");
            else
              printf ("   pad %d  :", pad);
            for (int g = 0; g < 6; g++)
              {
                double m, hw;
                mean_hw (v[g], n_, &m, &hw);
                printf (" %.3f+-%.3f", m, hw);
              }
            double m, hw;
            mean_hw (d, n_, &m, &hw);
            printf ("   D %+.3f+-%.3f  spike %s\n", m, hw,
                    (m - hw > 0.0 && m >= 0.10) ? "PRESENT" : "absent");
          }
        printf ("   analytic x A^2:");
        for (int g = 0; g < 6; g++)
          printf (" %.3f      ", ka[g]);
        printf ("   D %+.3f  spike %s\n", ka[0] - ka[1],
                (ka[0] - ka[1] >= 0.10) ? "PRESENT" : "absent");
      }
      printf ("  analytic y at t = -0.03 .. +0.03 (1/256 grid, every 2nd):");
      for (int i = NA / 2 - 8; i <= NA / 2 + 8; i += 2)
        printf (" %+.3f", an[i]);
      printf ("\n");
    }
  dp_ratesync_destroy (sd);
  dp_ratesync_destroy (sg);
}

/* ---- rule (1): the closed-loop timing jitter per row -------------------- */

static void
jitter_report (const char *label, const double *h, double tot, int nbh)
{
  /* from a histogram of j over [-0.5, 0.5) in nbh bins */
  double m = 0, v = 0, k4 = 0, acc = 0, q1 = NAN, q999 = NAN;
  for (int b = 0; b < nbh; b++)
    m += h[b] * (((double)b + 0.5) / nbh - 0.5);
  m /= tot;
  for (int b = 0; b < nbh; b++)
    {
      const double j = ((double)b + 0.5) / nbh - 0.5 - m;
      v += h[b] * j * j;
      k4 += h[b] * j * j * j * j;
      acc += h[b] / tot;
      if (isnan (q1) && acc >= 0.01)
        q1 = ((double)b + 0.5) / nbh - 0.5;
      if (isnan (q999) && acc >= 0.999)
        q999 = ((double)b + 0.5) / nbh - 0.5;
    }
  v /= tot;
  k4 /= tot;
  printf ("  %s: %.0f outputs; mean j %+.5f (about the eye), rms about the "
          "mean %.5f, excess kurtosis %.2f, 1%% / 99.9%% quantiles %+.4f / "
          "%+.4f\n",
          label, tot, m, sqrt (v), k4 / (v * v) - 3.0, q1, q999);
}

static void
jitter (void)
{
  /* the density is kept at 1/4096 symbol (the K_eff smoothing later reads
     it, or the same seeds re-run, sample-wise); 1/256 is display only */
  enum
  {
    NREC = 128,
    NOUT = 12000,
    NBH  = 4096
  };
  static double       rms_rec[NREC];
  static double       h_all[NBH], h_ok[NBH];
  static const double ref[4]
      = { 0.00014, 0.0042, 0.0417, 0.01616 }; /* G clean, D clean, G 4 dB,
                                                 D 4 dB: the counted sweeps */
  for (int row = 0; row < 4; row++)
    {
      const int det
          = (row & 1) ? RATESYNC_TED_DERIVATIVE : RATESYNC_TED_GARDNER;
      const int noisy = row >> 1;
      memset (h_all, 0, sizeof h_all);
      memset (h_ok, 0, sizeof h_ok);
      double l1n = 0, l1d = 0, tot_all = 0, tot_ok = 0;
      size_t nr = 0, nslip_rec = 0, jumps_all = 0;
      char   which[256] = "";
      double pss[8][8] = { { 0 } }, pnn[8][8] = { { 0 } };
      for (int k = 0; k < NREC; k++)
        {
          slide_t s;
          if (!slide_run_cfg (
                  det, noisy, 0.0, (size_t)(k % 8), (size_t)((k / 8) % 8),
                  8000900000ull
                      + 3ull * ((uint64_t)(4 + row) * 1000 + (uint64_t)k),
                  0.005, NOUT, &s))
            {
              printf ("row %d record %d DID NOT RUN\n", row, k);
              continue;
            }
          /* whole-symbol jumps of the unwrapped error after the discard */
          size_t jumps = 0;
          for (size_t i = PL_K0 + 1u; i < s.n; i++)
            jumps += floor (s.e[i] + 0.5) != floor (s.e[i - 1u] + 0.5);
          double m = 0, c = 0;
          for (size_t i = PL_K0; i < s.n; i++)
            {
              m += s.e[i] - floor (s.e[i] + 0.5);
              c += 1.0;
            }
          m /= c;
          double v = 0, prev = 0;
          for (size_t i = PL_K0; i < s.n; i++)
            {
              const double j0 = s.e[i] - floor (s.e[i] + 0.5);
              const double j  = j0 - m;
              v += j * j;
              if (i > PL_K0)
                l1n += j * prev;
              l1d += j * j;
              prev  = j;
              int b = (int)floor ((j0 + 0.5) * NBH);
              b     = b < 0 ? 0 : (b >= NBH ? NBH - 1 : b);
              h_all[b] += 1.0;
              tot_all += 1.0;
              pss[k % 8][(k / 8) % 8] += j0 * j0;
              pnn[k % 8][(k / 8) % 8] += 1.0;
              if (!jumps)
                {
                  h_ok[b] += 1.0;
                  tot_ok += 1.0;
                }
            }
          rms_rec[nr++] = sqrt (v / c);
          if (jumps)
            {
              nslip_rec++;
              jumps_all += jumps;
              if (strlen (which) < 200)
                snprintf (which + strlen (which), 40, " %d(%zu)", k, jumps);
            }
          free (s.e);
          free (s.ted);
        }
      double mr, hw;
      mean_hw (rms_rec, nr, &mr, &hw);
      printf ("%s %s: %zu records x %d outputs; per-record rms %.5f +- %.5f "
              "(95%% t), lag-1 %.3f; reference (counted sweeps) rms %.5f%s\n",
              det == RATESYNC_TED_GARDNER ? "Gardner   " : "derivative",
              noisy ? "4 dB " : "clean", nr, NOUT - (int)PL_K0, mr, hw,
              l1n / l1d, ref[row],
              row == 1 ? " (+ a 0.0018 mean offset)" : "");
      printf ("  whole-symbol jumps after the discard: %zu in %zu records "
              "(records with any:%s)\n",
              jumps_all, nslip_rec, nslip_rec ? which : " none");
      jitter_report ("density, all records", h_all, tot_all, NBH);
      if (nslip_rec)
        jitter_report ("density, slip-free records", h_ok, tot_ok, NBH);
      printf ("  display (1/256 bins, share), j = -0.04 .. +0.04 every 4th "
              "bin:");
      for (int b = 128 - 10; b <= 128 + 10; b += 4)
        {
          double sm = 0;
          for (int q = 0; q < 16; q++)
            sm += h_all[b * 16 + q];
          printf (" %.4f", sm / tot_all);
        }
      printf ("\n");
      printf ("  rms about the eye by pad (rows) and front_o (columns), 2 "
              "records a cell:\n");
      for (int pd = 0; pd < 8; pd++)
        {
          double a = 0, n = 0;
          printf ("   pad %d:", pd);
          for (int fo = 0; fo < 8; fo++)
            {
              printf (" %.5f", sqrt (pss[pd][fo] / pnn[pd][fo]));
              a += pss[pd][fo];
              n += pnn[pd][fo];
            }
          printf ("   | pad pooled %.5f\n", sqrt (a / n));
        }
      printf ("   front_o pooled:");
      for (int fo = 0; fo < 8; fo++)
        {
          double a = 0, n = 0;
          for (int pd = 0; pd < 8; pd++)
            {
              a += pss[pd][fo];
              n += pnn[pd][fo];
            }
          printf (" %.5f", sqrt (a / n));
        }
      printf ("\n");
    }
}

/* ---- rule (1) v3 and check (2): per-phase jitter, the effect as a number,
   the worst-phase verdict (design file: VERDICT RULE and its Bonferroni
   amendment) ------------------------------------------------------------ */

#define PH_LIMIT 0.0159
#define PH_B 3.18e-4
/* Student t quantiles at 15 dof (16 records a phase): unadjusted two-sided
   95%; Bonferroni 1 - 0.05/P per phase for P = 8 and 16. Computed by
   integrating the t density (not tabulated). */
#define T15_1 2.131450
#define T15_8 3.177104
#define T15_16 3.515129

/* regularized incomplete beta (continued fraction, Lentz) */
static double
betacf (double a, double b, double x)
{
  const double tiny = 1e-300;
  double       qab = a + b, qap = a + 1.0, qam = a - 1.0, c = 1.0;
  double       d = 1.0 - qab * x / qap;
  if (fabs (d) < tiny)
    d = tiny;
  d        = 1.0 / d;
  double h = d;
  for (int m = 1; m <= 300; m++)
    {
      const int m2 = 2 * m;
      double    aa = m * (b - m) * x / ((qam + m2) * (a + m2));
      d            = 1.0 + aa * d;
      if (fabs (d) < tiny)
        d = tiny;
      c = 1.0 + aa / c;
      if (fabs (c) < tiny)
        c = tiny;
      d = 1.0 / d;
      h *= d * c;
      aa = -(a + m) * (qab + m) * x / ((a + m2) * (qap + m2));
      d  = 1.0 + aa * d;
      if (fabs (d) < tiny)
        d = tiny;
      c = 1.0 + aa / c;
      if (fabs (c) < tiny)
        c = tiny;
      d                = 1.0 / d;
      const double del = d * c;
      h *= del;
      if (fabs (del - 1.0) < 1e-14)
        break;
    }
  return h;
}

static double
ibeta (double a, double b, double x)
{
  if (x <= 0.0)
    return 0.0;
  if (x >= 1.0)
    return 1.0;
  const double bt = exp (lgamma (a + b) - lgamma (a) - lgamma (b) + a * log (x)
                         + b * log (1.0 - x));
  if (x < (a + 1.0) / (a + b + 2.0))
    return bt * betacf (a, b, x) / a;
  return 1.0 - bt * betacf (b, a, 1.0 - x) / b;
}

/* one-way ANOVA over groups g (0 .. G-1) of v: F and its p-value */
static void
anova (const double *v, const int *g, int n, int G, double *F, double *p)
{
  double gm[64] = { 0 }, gn[64] = { 0 }, tot = 0;
  for (int i = 0; i < n; i++)
    {
      gm[g[i]] += v[i];
      gn[g[i]] += 1.0;
      tot += v[i];
    }
  tot /= n;
  double ssb = 0, ssw = 0;
  for (int k = 0; k < G; k++)
    {
      gm[k] /= gn[k];
      ssb += gn[k] * (gm[k] - tot) * (gm[k] - tot);
    }
  for (int i = 0; i < n; i++)
    ssw += (v[i] - gm[g[i]]) * (v[i] - gm[g[i]]);
  const double d1 = G - 1, d2 = n - G;
  *F = (ssb / d1) / (ssw / d2);
  *p = ibeta (d2 / 2.0, d1 / 2.0, d2 / (d2 + d1 * *F));
}

static uint64_t ph_rng = 0x9E3779B97F4A7C15ull;
static uint64_t
ph_next (void)
{
  return dp_xs64 (&ph_rng); /* the same (13, 7, 17) step as before */
}

/* the per-phase mean of v with its unadjusted and Bonferroni half-widths */
static void
ph_group (const double *v, const int *g, int n, int G, double tb, double *m,
          double *sd, double *cnt)
{
  for (int k = 0; k < G; k++)
    m[k] = sd[k] = cnt[k] = 0;
  for (int i = 0; i < n; i++)
    {
      m[g[i]] += v[i];
      cnt[g[i]] += 1;
    }
  for (int k = 0; k < G; k++)
    m[k] /= cnt[k];
  for (int i = 0; i < n; i++)
    sd[g[i]] += (v[i] - m[g[i]]) * (v[i] - m[g[i]]);
  for (int k = 0; k < G; k++)
    sd[k] = sqrt (sd[k] / (cnt[k] - 1.0));
  (void)tb;
}

/* mode 0: the v2 jitter rows' draw (64-position grid, 128 records, front 64/8,
   phase = (k / 8) % 8, pad = k % 8, seeds 8.0009e9 + 3 ((4 + row) 1000 + k));
   mode 1: the finer grid (front 128/16, 16 phases x 16 records, phase = k /
   16, pad = k % 8, seeds 8.0009e9 + 3 ((8 + row) 1000 + k)). */
static int
ph_run (int det, int noisy, int row, int mode, int nrec, double *rms_eye,
        int *phase, int *pad_of)
{
  int bad = 0;
  for (int k = 0; k < nrec; k++)
    {
      const int ph = mode ? k / 16 : (k / 8) % 8;
      const int pd = k % 8;
      phase[k]     = ph;
      pad_of[k]    = pd;
      const uint64_t sd
          = 8000900000ull
            + 3ull * ((uint64_t)((mode ? 8 : 4) + row) * 1000 + (uint64_t)k);
      slide_t s;
      if (!slide_run_g (det, noisy, 0.0, (size_t)pd, (size_t)ph,
                        mode ? 128u : P_U, mode ? 16u : P_D, sd, 0.005, 12000,
                        &s))
        {
          rms_eye[k] = NAN;
          bad++;
          continue;
        }
      double v = 0, c = 0;
      for (size_t i = PL_K0; i < s.n; i++)
        {
          const double j0 = s.e[i] - floor (s.e[i] + 0.5);
          v += j0 * j0;
          c += 1;
        }
      rms_eye[k] = sqrt (v / c);
      free (s.e);
      free (s.ted);
    }
  return bad;
}

static void
ph_report (const char *label, const double *r, const int *ph, const int *pd,
           int n, int P, int mode, int verdict)
{
  double m[16], sd[16], cn[16];
  ph_group (r, ph, n, P, 0, m, sd, cn);
  const double tb = (P == 8) ? T15_8 : T15_16;
  printf ("%s: %d records, %d phases x %d\n", label, n, P, n / P);
  printf ("  deciding statistic (V3): the MVP's pooled rms = sqrt(mean of "
          "per-record mean-squares about the eye), family-wise interval on "
          "the mean-square then square-rooted; limit %.4f, B %.2e.\n"
          "  phase  pooled rms [family-wise lo, hi]   mean of per-record "
          "rms +-95%% (unadj, NOT deciding)   verdict\n",
          PH_LIMIT, PH_B);
  int    anyfail = 0, allpass = 1, worst = 0;
  double wr = -1;
  for (int k = 0; k < P; k++)
    {
      double ms[64];
      int    c = 0;
      for (int i = 0; i < n; i++)
        if (ph[i] == k)
          ms[c++] = r[i] * r[i];
      double             rm, lo, hi;
      const rs_verdict_t v
          = rs_verdict (ms, (size_t)c, 0, tb, PH_B, PH_LIMIT, &rm, &lo, &hi);
      const char *vd
          = v == RS_PASS ? "PASS" : (v == RS_FAIL ? "FAIL" : "UNDECIDED");
      if (v == RS_FAIL)
        anyfail = 1;
      if (v != RS_PASS)
        allpass = 0;
      if (rm > wr)
        {
          wr    = rm;
          worst = k;
        }
      printf ("  %2d     %.5f [%.5f, %.5f]            %.5f +- %.5f"
              "                          %s\n",
              k, rm, lo, hi, m[k], T15_1 * sd[k] / sqrt (cn[k]),
              verdict ? vd : "(not judged)");
    }
  if (verdict)
    printf ("  WORST PHASE %d (pooled rms %.5f); family verdict over the "
            "grid points only (V5): %s\n",
            worst, wr, anyfail ? "FAIL" : (allpass ? "PASS" : "UNDECIDED"));
  double F, p;
  anova (r, ph, n, P, &F, &p);
  printf ("  front_o effect: one-way ANOVA F(%d,%d) = %.3f, p = %.3g\n", P - 1,
          n - P, F, p);
  /* bootstrap max - min of the phase means, 2000 resamples inside each phase,
     fixed seed */
  ph_rng = 0x9E3779B97F4A7C15ull;
  static double bs[2000];
  for (int b = 0; b < 2000; b++)
    {
      double mx = -1e9, mn = 1e9;
      for (int k = 0; k < P; k++)
        {
          double s = 0;
          int    c = 0;
          int    idx[64], ni = 0;
          for (int i = 0; i < n; i++)
            if (ph[i] == k)
              idx[ni++] = i;
          for (c = 0; c < ni; c++)
            s += r[idx[ph_next () % (uint64_t)ni]];
          s /= ni;
          if (s > mx)
            mx = s;
          if (s < mn)
            mn = s;
        }
      bs[b] = mx - mn;
    }
  for (int a = 1; a < 2000; a++)
    for (int b = a; b > 0 && bs[b] < bs[b - 1]; b--)
      {
        const double t = bs[b];
        bs[b]          = bs[b - 1];
        bs[b - 1]      = t;
      }
  double mxm = -1e9, mnm = 1e9;
  for (int k = 0; k < P; k++)
    {
      if (m[k] > mxm)
        mxm = m[k];
      if (m[k] < mnm)
        mnm = m[k];
    }
  printf ("  max - min of the phase means %.5f, bootstrap 95%% [%.5f, %.5f] "
          "(2000 resamples; the max-min of noisy means is biased up)\n",
          mxm - mnm, bs[50], bs[1949]);
  if (mode == 0)
    {
      /* pad as the control, and the across-pad correlation of the 8 front_o
         cell means (2 records a cell) */
      anova (r, pd, n, 8, &F, &p);
      printf ("  pad (control): one-way ANOVA F(7,%d) = %.3f, p = %.3g\n",
              n - 8, F, p);
      double cell[8][8], cc[8][8] = { { 0 } };
      memset (cell, 0, sizeof cell);
      for (int i = 0; i < n; i++)
        {
          cell[pd[i]][ph[i]] += r[i];
          cc[pd[i]][ph[i]] += 1;
        }
      for (int a = 0; a < 8; a++)
        for (int b = 0; b < 8; b++)
          cell[a][b] /= cc[a][b];
      double lo = 9, hi = -9, sum = 0;
      int    np = 0;
      for (int a = 0; a < 8; a++)
        for (int b = a + 1; b < 8; b++)
          {
            double ma = 0, mb = 0, sa = 0, sb = 0, sab = 0;
            for (int k = 0; k < 8; k++)
              {
                ma += cell[a][k] / 8;
                mb += cell[b][k] / 8;
              }
            for (int k = 0; k < 8; k++)
              {
                sa += (cell[a][k] - ma) * (cell[a][k] - ma);
                sb += (cell[b][k] - mb) * (cell[b][k] - mb);
                sab += (cell[a][k] - ma) * (cell[b][k] - mb);
              }
            const double c = sab / sqrt (sa * sb);
            if (c < lo)
              lo = c;
            if (c > hi)
              hi = c;
            sum += c;
            np++;
          }
      printf ("  across-pad correlation of the 8 front_o cell means (28 pad "
              "pairs): mean %.3f, range [%.3f, %.3f]\n",
              sum / np, lo, hi);
    }
}

/* the finer-phase check: odd points against the linear (circular) mean of the
   even neighbours, in units of the combined 95% interval (t 2.131 at 15 dof
   for each, a stated simplification) */
/* the pooled rms per phase and its standard error (delta method) */
static void
ph_col (const double *r, const int *ph, int n, int P, double *rm, double *se)
{
  for (int k = 0; k < P; k++)
    {
      double s = 0, q = 0, c = 0;
      for (int i = 0; i < n; i++)
        if (ph[i] == k)
          {
            s += r[i] * r[i];
            c += 1;
          }
      s /= c;
      for (int i = 0; i < n; i++)
        if (ph[i] == k)
          q += (r[i] * r[i] - s) * (r[i] * r[i] - s);
      rm[k] = sqrt (s);
      se[k] = sqrt (q / (c - 1.0) / c) / (2.0 * rm[k]);
    }
}

/* V4: the 16-grid's even phases against the same row's 8-grid columns */
static int
ph_v4 (const char *label, const double *rm8, const double *se8,
       const double *rm16, const double *se16)
{
  int bad = 0;
  printf ("%s: V4, even phases of the 16-grid against the 8-grid columns "
          "(pooled rms, combined 95%%, t 2.131 each):\n",
          label);
  for (int j = 0; j < 8; j++)
    {
      const double hw
          = T15_1 * sqrt (se8[j] * se8[j] + se16[2 * j] * se16[2 * j]);
      const int o = fabs (rm16[2 * j] - rm8[j]) > hw;
      bad += o;
      printf ("  8-grid %d vs 16-grid %2d: %.5f vs %.5f  diff %+.5f +-%.5f "
              "%s\n",
              j, 2 * j, rm8[j], rm16[2 * j], rm16[2 * j] - rm8[j], hw,
              o ? "DIFFERENT" : "within");
    }
  printf ("  V4: %s\n", bad ? "FAILS: a different front end; the 16-grid is "
                              "reported, not merged into the verdict"
                            : "holds");
  return bad;
}

static void
ph_interp (const char *label, const double *r, const int *ph, int n)
{
  double m[16], sd[16], cn[16];
  ph_group (r, ph, n, 16, 0, m, sd, cn);
  int off = 0;
  printf ("%s: odd phases against the mean of their even neighbours:\n",
          label);
  for (int k = 1; k < 16; k += 2)
    {
      const int    a = k - 1, b = (k + 1) % 16;
      const double pred = 0.5 * (m[a] + m[b]);
      const double se2
          = sd[k] * sd[k] / cn[k]
            + 0.25 * (sd[a] * sd[a] / cn[a] + sd[b] * sd[b] / cn[b]);
      const double hw = T15_1 * sqrt (se2);
      const int    o  = fabs (m[k] - pred) > hw;
      off += o;
      printf ("  phase %2d: %.5f vs interpolated %.5f  diff %+.5f  +-%.5f  "
              "%s\n",
              k, m[k], pred, m[k] - pred, hw, o ? "OFF" : "within");
    }
  printf ("  %d of 8 odd phases off the interpolation: 8 phases %s\n", off,
          off ? "NOT enough for this row (finer grid)"
              : "enough for this row");
}

static void
phases (void)
{
  /* seed ranges: mode 0 rows 4..7, mode 1 rows 8, 9 (k < 256 < 1000):
     distinct from each other and from v1's rows 0..3 */
  /* self-test of the p-value: I_0.4(2, 3) = 0.5248 and I_0.5(0.5, 0.5) =
     0.5 (closed forms) */
  DP_CHECK (fabs (ibeta (2.0, 3.0, 0.4) - 0.5248) < 1e-9);
  DP_CHECK (fabs (ibeta (0.5, 0.5, 0.5) - 0.5) < 1e-9);
  static double      r[256];
  static int         ph[256], pd[256];
  static const char *nm[4] = { "Gardner clean", "derivative clean",
                               "Gardner 4 dB", "derivative 4 dB" };
  static double      rm8[4][8], se8[4][8];
  printf ("=== (1) rule (1) v3: per-column statistics on the v2 rows "
          "(deterministic re-run, same seeds) ===\n");
  for (int row = 0; row < 4; row++)
    {
      const int det
          = (row & 1) ? RATESYNC_TED_DERIVATIVE : RATESYNC_TED_GARDNER;
      const int bad = ph_run (det, row >> 1, row, 0, 128, r, ph, pd);
      printf ("%s did-not-run %d\n", nm[row], bad);
      ph_report (nm[row], r, ph, pd, 128, 8, 0, row == 3);
      ph_col (r, ph, 128, 8, rm8[row], se8[row]);
    }
  printf ("=== (2) finer phase: front 128/16, front_o 0..15, 16 records a "
          "phase ===\n");
  for (int row = 0; row < 2; row++)
    {
      const int bad
          = ph_run (RATESYNC_TED_DERIVATIVE, row, row, 1, 256, r, ph, pd);
      printf ("%s did-not-run %d\n", nm[1 + 2 * row], bad);
      ph_report (nm[1 + 2 * row], r, ph, pd, 256, 16, 1, row == 1);
      ph_interp (nm[1 + 2 * row], r, ph, 256);
      double rm16[16], se16[16];
      ph_col (r, ph, 256, 16, rm16, se16);
      ph_v4 (nm[1 + 2 * row], rm8[1 + 2 * row], se8[1 + 2 * row], rm16, se16);
    }
}

/* ---- the twin-loop estimator chain's known-answer test (design file:
   TWIN-LOOP DESIGN v2, point 4; ml-reviewer M2, M3, M4) ------------------ */

/* Student t (two-sided 95%) for large dof, as dp_loop_bn's */
static double
kt95 (double dof)
{
  return 1.960 + 2.4 / dof;
}

/* batch-means estimate of the long-run variance (the two-sided density at f
   = 0, per symbol) of x[0 .. n), batch length b: b x the sample variance of
   the batch means */
static double
kat_bm (const double *x, size_t n, size_t b)
{
  const size_t  nb = n / b;
  double        m = 0, q = 0, mean_all = 0;
  static double bm[100000];
  for (size_t k = 0; k < nb; k++)
    {
      double s = 0;
      for (size_t i = 0; i < b; i++)
        s += x[k * b + i];
      bm[k] = s / (double)b;
      mean_all += bm[k] / (double)nb;
    }
  (void)m;
  for (size_t k = 0; k < nb; k++)
    q += (bm[k] - mean_all) * (bm[k] - mean_all);
  return (double)b * q / (double)(nb - 1u);
}

/* mean and 95% half-width of v[0 .. R) (records the unit) */
static void
kat_mh (const double *v, int R, double *m, double *hw)
{
  double s = 0, q = 0;
  for (int i = 0; i < R; i++)
    s += v[i];
  *m = s / R;
  for (int i = 0; i < R; i++)
    q += (v[i] - *m) * (v[i] - *m);
  *hw = kt95 (R - 1) * sqrt (q / (R - 1.0) / R);
}

/* jackknife 95% half-width of f = c * mean(a) / mean(b) over records */
static double
kat_jk (const double *a, const double *b, int R, double c, double *est)
{
  double sa = 0, sb = 0;
  for (int i = 0; i < R; i++)
    {
      sa += a[i];
      sb += b[i];
    }
  *est      = c * sa / sb;
  double jm = 0, jv[2048];
  for (int i = 0; i < R; i++)
    {
      jv[i] = c * (sa - a[i]) / (sb - b[i]);
      jm += jv[i] / R;
    }
  double ss = 0;
  for (int i = 0; i < R; i++)
    ss += (jv[i] - jm) * (jv[i] - jm);
  return kt95 (R - 1.0) * sqrt ((R - 1.0) / R * ss);
}

/* One case: the real loop filter with NO detector, e[n] = w[n] - K phi[n-d],
   w white (ma = 0) or MA(1) with theta 0.5, S_w(0) known; return 1 when every
   check holds. `sab` 0: none; 1: Bn without the 1/2 (factor 2 sabotage);
   2: K_pair from var(w) instead of S_w(0). */
static int
kat_case (int ma, int dly, int sab, int quiet)
{
  enum
  {
    R    = 200,
    N    = 3200000,
    DISC = 2000
  };
  static const size_t    bl[4] = { 2000, 4000, 8000, 16000 }; /* 10..80 / bn */
  static const size_t    sl[4] = { 64, 128, 256, 512 };
  const double           K = 0.8, theta = 0.5, bn = 0.005, zeta = 0.707;
  dp_loop_filter_state_t lf;
  memset (&lf, 0, sizeof lf);
  dp_loop_filter_init (&lf, bn, zeta, 1.0);
  const double bn_ex
      = dp_loop_filter_delivered_bandwidth (0.005, 0.707, K, (double)dly);
  const double  sw_true = ma ? (1 + theta) * (1 + theta) : 1.0;
  static double d[N], w[N];
  static double vd[R], Sd[4][R], Sw[4][R], vw[R];
  static double kpr[R];
  for (int r = 0; r < R; r++)
    {
      /* the library's own noise generator (dp_awgn: xoshiro256++, SplitMix64-
         seeded, period 2^256), one stream per (case, record): the real part
         of each sample is N(0, 1). Seeds differ by construction. */
      dp_awgn_state_t *ag = dp_awgn_create (
          8003000000ull
              + 3ull * ((uint64_t)(ma * 2 + dly) * 1000u + (uint64_t)r),
          1.0f);
      DP_CHECK (ag != NULL);
      memset (&lf, 0, sizeof lf);
      dp_loop_filter_init (&lf, bn, zeta, 1.0);
      double phi = 0, phi1 = 0, gprev = 0;
      float _Complex gv[4096];
      size_t gi = 4096;
      for (int n = -DISC; n < N; n++)
        {
          if (gi == 4096)
            {
              DP_CHECK (dp_awgn_generate (ag, 4096, gv, 4096) == 4096);
              gi = 0;
            }
          const double g  = (double)crealf (gv[gi++]);
          const double wn = ma ? g + theta * gprev : g;
          gprev           = g;
          const double e  = wn - K * (dly ? phi1 : phi);
          phi1            = phi;
          phi += dp_loop_filter_step (&lf, e);
          if (n >= 0)
            {
              d[n] = phi;
              w[n] = wn;
            }
        }
      dp_awgn_destroy (ag);
      double m = 0, v = 0, mw = 0, vv = 0;
      for (int n = 0; n < N; n++)
        {
          m += d[n] / N;
          mw += w[n] / N;
        }
      for (int n = 0; n < N; n++)
        {
          v += (d[n] - m) * (d[n] - m);
          vv += (w[n] - mw) * (w[n] - mw);
        }
      vd[r] = v / (N - 1.0);
      vw[r] = vv / (N - 1.0);
      for (int j = 0; j < 4; j++)
        {
          Sd[j][r] = kat_bm (d, N, bl[j]);
          Sw[j][r] = kat_bm (w, N, sl[j]);
        }
    }
  /* the EXACT expected batch-means value E[S_b] = sum_{|k| < b} (1 - |k| / b)
     gamma_d (k), gamma_d from the exact loop's impulse response (the loop
     filter itself, w = a unit impulse), for the white or MA(1) input */
  static double ES[4];
  {
    enum
    {
      LH = 40000,
      KM = 16000
    };
    static double h[LH], h2[LH], gam[KM];
    memset (&lf, 0, sizeof lf);
    dp_loop_filter_init (&lf, bn, zeta, 1.0);
    double phi = 0, phi1 = 0;
    for (int n = 0; n < LH; n++)
      {
        const double e = (n == 0 ? 1.0 : 0.0) - K * (dly ? phi1 : phi);
        phi1           = phi;
        phi += dp_loop_filter_step (&lf, e);
        h[n] = phi;
      }
    for (int n = 0; n < LH; n++)
      h2[n] = ma ? h[n] + theta * (n ? h[n - 1] : 0.0) : h[n];
    for (int k = 0; k < KM; k++)
      {
        double g = 0;
        for (int n = 0; n + k < LH; n++)
          g += h2[n] * h2[n + k];
        gam[k] = g;
      }
    for (int j = 0; j < 4; j++)
      {
        double e = gam[0];
        for (size_t k = 1; k < bl[j]; k++)
          e += 2.0 * (1.0 - (double)k / (double)bl[j]) * gam[k];
        ES[j] = e;
      }
  }
  int ok = 1;
  if (!quiet)
    printf ("KAT %s, delay %d, K %.2f, bn %.4f: exact Bn T %.6f (bn x %.5f); "
            "S_w(0) true %.4f\n",
            ma ? "MA(1) theta 0.5" : "white", dly, K, bn, bn_ex, bn_ex / bn,
            sw_true);
  if (!quiet)
    printf ("  estimator: batch means of each record, the mean of the batch "
            "means removed per record, divisor nb - 1; var(d), var(w) about "
            "the record mean, divisor N - 1; noise: dp_awgn, one stream per "
            "record\n");
  /* plateau (design point 2 and M1): the long batches for d, the short ones
     for w; adjacent estimates and |S(longest) - S(next)| <= 2% of S */
  int plateau = 1;
  for (int j = 0; j < 4; j++)
    {
      double m, h;
      kat_mh (Sd[j], R, &m, &h);
      double m2, h2;
      kat_mh (Sw[j], R, &m2, &h2);
      if (!quiet)
        printf ("  batch %5zu (%3.0f/bn): S_d(0) %.5g +- %.2g, exact E[S_b] "
                "%.5g (diff %+.2f%%) | batch %3zu: S_w(0) %.5f +- %.2g, exact "
                "E[S_b] %.5f\n",
                bl[j], bl[j] * bn, m, h, ES[j], 100.0 * (m / ES[j] - 1.0),
                sl[j], m2, h2,
                ma ? (1 + theta * theta)
                         + 2.0 * theta * (1.0 - 1.0 / (double)sl[j])
                   : 1.0);
    }
  {
    double a, b, c, e;
    kat_mh (Sd[3], R, &a, &b);
    kat_mh (Sd[2], R, &c, &e);
    const int pd = fabs (a - c) <= 0.02 * a;
    kat_mh (Sw[3], R, &a, &b);
    kat_mh (Sw[2], R, &c, &e);
    const int pw = fabs (a - c) <= 0.02 * a;
    plateau      = pd && pw;
    if (!quiet)
      printf ("  plateau (|S(longest) - S(next)| <= 2%%): S_d %s, S_w %s\n",
              pd ? "yes" : "NO", pw ? "yes" : "NO");
  }
  /* Bn = var(d) / (2 S_d(0)) (M4: no K in it) */
  double       est;
  const double hw  = kat_jk (vd, Sd[3], R, sab == 1 ? 1.0 : 0.5, &est);
  const int    in  = bn_ex >= est - hw && bn_ex <= est + hw;
  const int    nar = hw <= 0.02 * est;
  if (!quiet)
    printf ("  Bn T = var(d) / (2 S_d(0)) = %.6f +- %.6f (%.2f%%): exact %s "
            "the interval, half-width %s 2%%\n",
            est, hw, 100 * hw / est, in ? "inside" : "OUTSIDE",
            nar ? "<=" : ">");
  /* K_pair = sqrt (S_w(0) / S_d(0)): from S_w(0) (batch means), or the
     sabotage's var(w) */
  for (int r = 0; r < R; r++)
    kpr[r] = (sab == 2) ? vw[r] : Sw[3][r];
  double k2, hk;
  hk                  = kat_jk (kpr, Sd[3], R, 1.0, &k2);
  const double kp_est = sqrt (k2), kp_hw = 0.5 * hk / sqrt (k2);
  const int    kin  = K >= kp_est - kp_hw && K <= kp_est + kp_hw;
  const int    knar = kp_hw <= 0.02 * kp_est;
  if (!quiet)
    printf ("  K_pair = sqrt (%s / S_d(0)) = %.5f +- %.5f (%.2f%%): known K "
            "%.2f %s the interval, half-width %s 2%%\n",
            sab == 2 ? "var(w)" : "S_w(0)", kp_est, kp_hw,
            100 * kp_hw / kp_est, K, kin ? "inside" : "OUTSIDE",
            knar ? "<=" : ">");
  ok = in && nar && kin && knar && plateau;
  if (!quiet)
    printf ("  %s\n", ok ? "PASS" : "FAIL");
  return ok;
}

static void
kat (void)
{
  {
    dp_loop_filter_state_t lf;
    memset (&lf, 0, sizeof lf);
    dp_loop_filter_init (&lf, 0.005, 0.707, 1.0);
    printf ("exact Bn T (K 0.8) at d = 0, 0.5, 1: %.6f %.6f %.6f (d = 0.5 is "
            "a phase factor, not simulated)\n",
            dp_loop_filter_delivered_bandwidth (0.005, 0.707, 0.8, 0.0),
            dp_loop_filter_delivered_bandwidth (0.005, 0.707, 0.8, 0.5),
            dp_loop_filter_delivered_bandwidth (0.005, 0.707, 0.8, 1.0));
  }
  int res[4];
  int c = 0;
  for (int ma = 0; ma < 2; ma++)
    for (int dly = 0; dly < 2; dly++)
      res[c++] = kat_case (ma, dly, 0, 0);
  printf ("KAT (white/MA(1) x d 0/1): %s\n",
          (res[0] && res[1] && res[2] && res[3]) ? "ALL PASS"
                                                 : "NOT ALL "
                                                   "PASS");
  printf ("sabotage 1 (Bn without the 1/2): must be RED\n");
  const int s1 = kat_case (0, 0, 1, 0);
  printf ("sabotage 2 (S_w from var(w), MA(1)): must be RED\n");
  const int s2 = kat_case (1, 0, 2, 0);
  printf ("sabotages red: %s, %s\n", s1 ? "NO (1 stayed green)" : "yes",
          s2 ? "NO (2 stayed green)" : "yes");
  DP_CHECK (!s1 && !s2);
}

/* ---- the twin-loop run (design file: TWIN-LOOP DESIGN v2 and the declared
   parameters of the detector run, as amended) --------------------------- */

#define TW_NCLOSED 890
#define TW_NOPEN 80
#define TW_SYST 0.016 /* the KAT's worst |S_d - truth| / truth at 80/bn */

static void
tw_free (slide_t *s)
{
  free (s->e);
  free (s->ted);
}

static void
twin_job (int det, double esn0, int phase)
{
  g_esn0                    = esn0;
  static const size_t bl[4] = { 2000, 4000, 8000, 16000 };
  static const size_t sl[4] = { 64, 128, 256, 512 };
  enum
  {
    NSC = 160000, /* scored closed outputs: 10 batches of 80/bn */
    NSO = 99840   /* scored open outputs: 195 batches of 512     */
  };
  const int              ei = esn0 > 5.0;
  const double           bn = 0.005;
  dp_loop_filter_state_t lf;
  memset (&lf, 0, sizeof lf);
  dp_loop_filter_init (&lf, bn, 0.707, 1.0);
  static double vd[1024], Sd[4][1024], Sw[4][1024], rho[9][1024];
  int           nc = 0, no = 0, excl = 0;
  double        n02 = 0, n05 = 0, ntot = 0, dmax = 0;
  const int     jb = (det == RATESYNC_TED_GARDNER ? 1 : 0);
  /* seeds: 8.002e9 + 3 (((jb * 2 + ei) * 8 + phase) * 100000 + rec), open
     records at rec + 50000; every one a distinct word by construction
     (rec < 50000) */
  const int ph0 = phase < 0 ? 0 : phase;
  for (int k = 0; k < TW_NCLOSED; k++)
    {
      const int      fo = phase < 0 ? k % 8 : phase;
      const int      pd = phase < 0 ? (k / 8) % 8 : k % 8;
      const uint64_t sd
          = 8002000000ull
            + 3ull
                  * ((uint64_t)(((jb * 2 + ei) * 8 + ph0)) * 100000u
                     + (uint64_t)k);
      slide_t a, c;
      if (!slide_run_cfg (det, 1, 0.0, (size_t)pd, (size_t)fo, sd, bn,
                          NSC + PL_K0, &a))
        {
          excl++;
          continue;
        }
      if (!slide_run_cfg (det, 0, 0.0, (size_t)pd, (size_t)fo, sd, bn,
                          NSC + PL_K0, &c))
        {
          tw_free (&a);
          excl++;
          continue;
        }
      int slip = 0;
      for (size_t i = PL_K0 + 1u; i < a.n; i++)
        if (floor (a.e[i] + 0.5) != floor (a.e[i - 1u] + 0.5)
            || floor (c.e[i] + 0.5) != floor (c.e[i - 1u] + 0.5))
          slip = 1;
      if (slip)
        {
          excl++;
          tw_free (&a);
          tw_free (&c);
          continue;
        }
      static double d[NSC];
      double        m = 0;
      for (int i = 0; i < NSC; i++)
        {
          d[i] = a.e[PL_K0 + i] - c.e[PL_K0 + i];
          m += d[i] / NSC;
          if (fabs (d[i]) > dmax)
            dmax = fabs (d[i]);
          n02 += fabs (d[i]) > 0.02;
          n05 += fabs (d[i]) > 0.05;
          ntot += 1;
        }
      double v = 0;
      for (int i = 0; i < NSC; i++)
        v += (d[i] - m) * (d[i] - m);
      vd[nc] = v / (NSC - 1.0);
      for (int j = 0; j < 4; j++)
        Sd[j][nc] = kat_bm (d, NSC, bl[j]);
      nc++;
      tw_free (&a);
      tw_free (&c);
    }
  /* the open pair: w = ted_noisy - ted_clean at the eye */
  for (int k = 0; k < TW_NOPEN; k++)
    {
      const int      fo = phase < 0 ? k % 8 : phase;
      const int      pd = phase < 0 ? (k / 8) % 8 : k % 8;
      const uint64_t sd
          = 8002000000ull
            + 3ull
                  * ((uint64_t)(((jb * 2 + ei) * 8 + ph0)) * 100000u + 50000u
                     + (uint64_t)k);
      slide_t a, c;
      if (!slide_run_cfg (det, 1, 0.0, (size_t)pd, (size_t)fo, sd, 0.0,
                          NSO + PL_K0, &a))
        continue;
      if (!slide_run_cfg (det, 0, 0.0, (size_t)pd, (size_t)fo, sd, 0.0,
                          NSO + PL_K0, &c))
        {
          tw_free (&a);
          continue;
        }
      static double w[NSO];
      double        m = 0;
      for (int i = 0; i < NSO; i++)
        {
          w[i] = a.ted[PL_K0 + i] - c.ted[PL_K0 + i];
          m += w[i] / NSO;
        }
      double g0 = 0;
      for (int i = 0; i < NSO; i++)
        {
          w[i] -= m;
          g0 += w[i] * w[i];
        }
      for (int l = 0; l <= 8; l++)
        {
          double g = 0;
          for (int i = 0; i + l < NSO; i++)
            g += w[i] * w[i + l];
          rho[l][no] = g / g0;
        }
      for (int j = 0; j < 4; j++)
        Sw[j][no] = kat_bm (w, NSO, sl[j]);
      no++;
      tw_free (&a);
      tw_free (&c);
    }
  printf ("TWIN %s %.0f dB front_o %s: closed pairs %d run, %d excluded "
          "(%.2f%%: whole-symbol jump or did not run); open pairs %d\n",
          det == RATESYNC_TED_GARDNER ? "Gardner" : "derivative", esn0,
          phase < 0 ? "pooled (record mod 8)" : "fixed", nc, excl,
          100.0 * excl / TW_NCLOSED, no);
  if (nc < 30 || no < 10)
    {
      printf ("  NOT RESOLVED: too few pairs\n");
      return;
    }
  if (phase >= 0)
    printf ("  front_o %d\n", phase);
  double sdm[4], sdh[4], swm[4], swh[4];
  for (int j = 0; j < 4; j++)
    {
      kat_mh (Sd[j], nc, &sdm[j], &sdh[j]);
      kat_mh (Sw[j], no, &swm[j], &swh[j]);
      printf ("  batch %5zu (%3.0f/bn): S_d(0) %.6g +- %.2g | batch %3zu: "
              "S_w(0) %.6g +- %.2g\n",
              bl[j], bl[j] * bn, sdm[j], sdh[j], sl[j], swm[j], swh[j]);
    }
  const int pld = fabs (sdm[3] - sdm[2]) <= 0.02 * sdm[2];
  const int plw = fabs (swm[3] - swm[2]) <= 0.02 * swm[2];
  printf ("  plateau (|S(longest) - S(next)| <= 2%%): S_d %s, S_w %s\n",
          pld ? "yes" : "NO (S_d NOT RESOLVED)",
          plw ? "yes" : "NO (S_w NOT RESOLVED)");
  double       est;
  const double hw   = kat_jk (vd, Sd[3], nc, 0.5, &est);
  const double sys  = TW_SYST * est;
  const double comb = sqrt (hw * hw + sys * sys);
  printf ("  Bn T = var(d) / (2 S_d(0)) = %.6f (bn x %.4f): statistical +- "
          "%.6f (%.2f%%), systematic +- %.6f (1.6%%, the KAT), combined +- "
          "%.6f (%.2f%%); the estimator's own bias at 80/bn is +0.6%% on S_d "
          "(Bn low by that), not corrected\n",
          est, est / bn, hw, 100 * hw / est, sys, comb, 100 * comb / est);
  const double kp  = sqrt (swm[3] / sdm[3]);
  const double rel = sqrt ((swh[3] / swm[3]) * (swh[3] / swm[3])
                           + (sdh[3] / sdm[3]) * (sdh[3] / sdm[3]));
  const double khw = 0.5 * kp * rel;
  printf ("  K_pair = sqrt (S_w(0) / S_d(0)) = %.5f: statistical +- %.5f, "
          "systematic +- %.5f, combined +- %.5f\n",
          kp, khw, TW_SYST * kp,
          sqrt (khw * khw + TW_SYST * TW_SYST * kp * kp));
  printf ("  exact Bn T(K_pair, d) at d = 0, 0.5, 1: %.6f %.6f %.6f (bn x "
          "%.4f %.4f %.4f)\n",
          dp_loop_filter_delivered_bandwidth (0.005, 0.707, kp, 0.0),
          dp_loop_filter_delivered_bandwidth (0.005, 0.707, kp, 0.5),
          dp_loop_filter_delivered_bandwidth (0.005, 0.707, kp, 1.0),
          dp_loop_filter_delivered_bandwidth (0.005, 0.707, kp, 0.0) / bn,
          dp_loop_filter_delivered_bandwidth (0.005, 0.707, kp, 0.5) / bn,
          dp_loop_filter_delivered_bandwidth (0.005, 0.707, kp, 1.0) / bn);
  /* whiteness: lags and S_w(f) / S_w(0) from lags <= 8 */
  double rm[9], rh[9];
  for (int l = 0; l <= 8; l++)
    kat_mh (rho[l], no, &rm[l], &rh[l]);
  printf ("  w autocorrelation lag 0..8 (mean +- 95%%):");
  for (int l = 0; l <= 8; l++)
    printf (" %.4f+-%.4f", rm[l], rh[l]);
  printf ("\n");
  double s0 = 1;
  for (int l = 1; l <= 8; l++)
    s0 += 2.0 * rm[l];
  printf ("  S_w(f) / S_w(0) from lags <= 8 at f = 0, bn, 2bn, 5bn:");
  int flat = 1;
  for (int q = 0; q < 4; q++)
    {
      static const double mult[4] = { 0, 1, 2, 5 };
      const double        f       = mult[q] * bn;
      double              s       = 1;
      for (int l = 1; l <= 8; l++)
        s += 2.0 * rm[l] * cos (2.0 * 3.14159265358979323846 * f * l);
      printf (" %.4f", s / s0);
      if (fabs (s / s0 - 1.0) > 0.01)
        flat = 0;
    }
  printf ("   (S_w(0) from lags %.4f of var(w); flat within 1%%: %s)\n", s0,
          flat ? "yes" : "NO");
  printf (
      "  fraction of outputs |d| > 0.02: %.4f, > 0.05: %.5f; max |d| %.4f\n",
      n02 / ntot, n05 / ntot, dmax);
  printf ("TWINLINE,%s,%.0f,%d,%d,%d,%.7f,%.7f,%.5f,%.5f,%d,%d,%.4f,%.5f\n",
          det == RATESYNC_TED_GARDNER ? "G" : "D", esn0, phase, nc, excl, est,
          hw, kp, khw, pld, plw, n02 / ntot, dmax);
}

/* ---- the K_eff stage (design file: K_eff RULE and RULE v2, amended) ------
 */

#define KE_NB 8192 /* grid bins over the symbol (-0.5, 0.5] */
#define KE_NJR 64  /* density records */
#define KE_NJO 12000
#define KE_SCORED 5000 /* scored outputs per slide record: 2 whole passes */
#define KE_BN 0.005
#define KE_ZETA 0.707

/* the Gaussian-kernel density p and its derivative dp on the KE_NB grid from
   per-record histograms `cnt` (KE_NJR x KE_NB) of the records in `pick`
   (indices, n of them), bandwidth h (symbols) */
static void
ke_density (const int *cnt, const int *pick, int n, double h, double *p,
            double *dp)
{
  static double c[KE_NB];
  const double  dx  = 1.0 / KE_NB;
  double        tot = 0;
  for (int b = 0; b < KE_NB; b++)
    c[b] = 0;
  for (int i = 0; i < n; i++)
    for (int b = 0; b < KE_NB; b++)
      c[b] += cnt[pick[i] * KE_NB + b];
  for (int b = 0; b < KE_NB; b++)
    tot += c[b];
  const int    taps = (int)ceil (6.0 * h / dx);
  const double g0   = 1.0 / (h * sqrt (2.0 * 3.14159265358979323846));
  for (int b = 0; b < KE_NB; b++)
    {
      p[b]  = 0;
      dp[b] = 0;
    }
  for (int k = 0; k < KE_NB; k++)
    if (c[k] > 0)
      for (int t = -taps; t <= taps; t++)
        {
          const int b = k + t;
          if (b < 0 || b >= KE_NB)
            continue;
          const double x = t * dx;
          const double g = g0 * exp (-0.5 * x * x / (h * h));
          p[b] += c[k] * g;
          dp[b] += c[k] * (-x / (h * h)) * g;
        }
  for (int b = 0; b < KE_NB; b++)
    {
      p[b] /= tot;
      dp[b] /= tot;
    }
}

static inline int
ke_bin (double e)
{
  int b = (int)floor ((e + 0.5) * KE_NB);
  return b < 0 ? 0 : (b >= KE_NB ? KE_NB - 1 : b);
}

static void
keff_cell (int det, double esn0, int fo, double sw0, double sigma)
{
  g_esn0           = esn0;
  const int    ei  = esn0 > 5.0;
  const int    jb  = (det == RATESYNC_TED_GARDNER) ? 1 : 0;
  const double se  = 0.03 / 1.96;
  const double rec = 2.0 * sw0
                     / (4.0 * sqrt (3.14159265358979323846) * sigma * sigma
                        * sigma * se * se)
                     / (double)KE_SCORED;
  int          nrs = (int)ceil (rec);
  if (nrs < 16)
    nrs = 16;
  if (nrs % 2)
    nrs++;
  DP_CHECK (nrs < 100000);
  const double pred_hw
      = 1.96
        * sqrt (2.0 * sw0
                / (4.0 * sqrt (3.14159265358979323846) * sigma * sigma * sigma
                   * ((double)nrs * KE_SCORED)));
  printf (
      "KEFF %s %.0f dB front_o %s: S-curve records %d x %d outputs (sized: "
      "S_w(0) %.5f, sigma %.5f -> predicted K_eff half-width %.4f), "
      "density records %d x %d\n",
      jb ? "Gardner" : "derivative", esn0, fo < 0 ? "pooled" : "fixed", nrs,
      KE_SCORED, sw0, sigma, pred_hw, KE_NJR, KE_NJO - (int)PL_K0);
  if (fo >= 0)
    printf ("  front_o %d\n", fo);
  /* seeds: 8.004e9 + 3 (((ei * 8 + fo') * 2 + kind) * 100,000 + rec), fo' =
     the front_o (0 for pooled), kind 0 the S-curve, 1 the density */
  const int fo0 = fo < 0 ? 0 : fo;
  /* the density: closed noisy loops */
  static int    cnt[KE_NJR * KE_NB];
  static double jbuf[KE_NJR][KE_NJO];
  int           jn = 0;
  double        jm = 0, jv = 0, jk4 = 0;
  memset (cnt, 0, sizeof cnt);
  for (int k = 0; k < KE_NJR; k++)
    {
      const int      f  = fo < 0 ? k % 8 : fo;
      const int      pd = fo < 0 ? (k / 8) % 8 : k % 8;
      const uint64_t sd
          = 8004000000ull
            + 3ull
                  * ((uint64_t)(((ei * 8 + fo0) * 2 + 1)) * 100000u
                     + (uint64_t)k);
      slide_t s;
      DP_CHECK (slide_run_cfg (det, 1, 0.0, (size_t)pd, (size_t)f, sd, KE_BN,
                               KE_NJO, &s));
      for (size_t i = PL_K0; i < s.n; i++)
        {
          const double j     = s.e[i] - floor (s.e[i] + 0.5);
          jbuf[k][i - PL_K0] = j;
          cnt[k * KE_NB + ke_bin (j)]++;
          jm += j;
          jn++;
        }
      tw_free (&s);
    }
  const int nj = KE_NJO - (int)PL_K0;
  jm /= jn;
  for (int k = 0; k < KE_NJR; k++)
    for (int i = 0; i < nj; i++)
      {
        const double d = jbuf[k][i] - jm;
        jv += d * d;
        jk4 += d * d * d * d;
      }
  jv /= jn;
  jk4 /= jn;
  const double sdj = sqrt (jv);
  printf ("  closed noisy loop: mean j %+.5f, sd %.5f (sized sigma %.5f), "
          "excess kurtosis %.2f\n",
          jm, sdj, sigma, jk4 / (jv * jv) - 3.0);
  static double p[KE_NB], dp[KE_NB], ph[KE_NB], dph[KE_NB];
  int           all[KE_NJR];
  for (int k = 0; k < KE_NJR; k++)
    all[k] = k;
  const double h = fmax (0.25 * sdj, 0.0005);
  ke_density (cnt, all, KE_NJR, h, p, dp);
  ke_density (cnt, all, KE_NJR, 0.5 * h, ph, dph);
  double pmax = 0, pend = 0;
  for (int b = 0; b < KE_NB; b++)
    {
      if (p[b] > pmax)
        pmax = p[b];
      const double t = ((double)b + 0.5) / KE_NB - 0.5;
      if (fabs (t) >= 0.49 && p[b] > pend)
        pend = p[b];
    }
  printf ("  kernel h %.5f; boundary: max p at |tau| >= 0.49 is %.2e of the "
          "peak%s\n",
          h, pend / pmax, pend / pmax > 1e-3 ? "  FLAG (boundary term)" : "");
  /* the S-curve slide records, +- 400 ppm alternating */
  static double *ted_[4000], *e_[4000];
  int            sign_[4000];
  DP_CHECK (nrs <= 4000);
  for (int k = 0; k < nrs; k++)
    {
      const int    f  = fo < 0 ? k % 8 : fo;
      const int    pd = fo < 0 ? (k / 8) % 8 : k % 8;
      const double r  = (k % 2) ? -400.0 : 400.0;
      sign_[k]        = (k % 2) ? -1 : 1;
      const uint64_t sd
          = 8004000000ull
            + 3ull
                  * ((uint64_t)(((ei * 8 + fo0) * 2 + 0)) * 100000u
                     + (uint64_t)k);
      slide_t s;
      DP_CHECK (slide_run_g (det, 1, r, (size_t)pd, (size_t)f, P_U, P_D, sd,
                             0.0, PL_K0 + KE_SCORED, &s));
      ted_[k] = (double *)malloc (KE_SCORED * sizeof (double));
      e_[k]   = (double *)malloc (KE_SCORED * sizeof (double));
      DP_CHECK (ted_[k] && e_[k]);
      for (int i = 0; i < KE_SCORED; i++)
        {
          ted_[k][i] = s.ted[PL_K0 + (size_t)i];
          e_[k][i]
              = s.e[PL_K0 + (size_t)i] - floor (s.e[PL_K0 + (size_t)i] + 0.5);
        }
      /* whole passes: the unwrapped drift over the scored outputs */
      const double drift = fabs (s.e[PL_K0 + KE_SCORED - 1u] - s.e[PL_K0]);
      DP_CHECK (fabs (drift * (KE_SCORED / (KE_SCORED - 1.0)) - 2.0) < 0.01);
      tw_free (&s);
    }
  /* K_eff = - mean (s_i p'(e_i)) per sign, averaged */
  double ksum[2] = { 0, 0 }, kn[2] = { 0, 0 };
  for (int k = 0; k < nrs; k++)
    {
      const int q = sign_[k] > 0 ? 0 : 1;
      for (int i = 0; i < KE_SCORED; i++)
        ksum[q] += ted_[k][i] * dp[ke_bin (e_[k][i])];
      kn[q] += KE_SCORED;
    }
  const double kp_ = -ksum[0] / kn[0], km_ = -ksum[1] / kn[1];
  const double keff = 0.5 * (kp_ + km_);
  double       kh = 0, khn = 0;
  for (int k = 0; k < nrs; k++)
    for (int i = 0; i < KE_SCORED; i++)
      kh += ted_[k][i] * dph[ke_bin (e_[k][i])];
  khn                  = (double)nrs * KE_SCORED;
  const double keff_h2 = -kh / khn;
  /* the MMSE gain E_p[j S] / E_p[j^2], sample-wise: mean (s (e - m) p (e)) /
   * var */
  double mm = 0, mn = 0;
  for (int k = 0; k < nrs; k++)
    for (int i = 0; i < KE_SCORED; i++)
      {
        mm += ted_[k][i] * (e_[k][i] - jm) * p[ke_bin (e_[k][i])];
        mn += 1.0;
      }
  const double kmmse = (mm / mn) / jv;
  /* the bootstrap: S-curve records (within each sign) and density records
     resampled independently */
  enum
  {
    BS = 400
  };
  static double kb[BS], dpb[KE_NB], pb[KE_NB];
  static int    pick[KE_NJR];
  uint64_t      rs = 0x9E3779B97F4A7C15ull;
  static double rec_sum[4000];
  for (int b = 0; b < BS; b++)
    {
      for (int i = 0; i < KE_NJR; i++)
        pick[i] = (int)(dp_xs64 (&rs) % KE_NJR);
      ke_density (cnt, pick, KE_NJR, h, pb, dpb);
      for (int k = 0; k < nrs; k++)
        {
          double a = 0;
          for (int i = 0; i < KE_SCORED; i++)
            a += ted_[k][i] * dpb[ke_bin (e_[k][i])];
          rec_sum[k] = a;
        }
      double kq[2];
      for (int q = 0; q < 2; q++)
        {
          int    idx[4000], m = 0;
          double a = 0;
          for (int k = 0; k < nrs; k++)
            if ((sign_[k] > 0) == (q == 0))
              idx[m++] = k;
          for (int i = 0; i < m; i++)
            a += rec_sum[idx[dp_xs64 (&rs) % (uint64_t)m]];
          kq[q] = -a / ((double)m * KE_SCORED);
        }
      kb[b] = 0.5 * (kq[0] + kq[1]);
    }
  for (int a = 1; a < BS; a++)
    for (int b = a; b > 0 && kb[b] < kb[b - 1]; b--)
      {
        const double t = kb[b];
        kb[b]          = kb[b - 1];
        kb[b - 1]      = t;
      }
  const double klo = kb[(int)(0.025 * BS)], khi = kb[(int)(0.975 * BS) - 1];
  printf ("  K_eff = %.4f [%.4f, %.4f] (bootstrap 95%%, half-width %.4f, "
          "predicted %.4f; target 0.03: %s); per sign: +400 ppm %.4f, -400 "
          "ppm %.4f\n",
          keff, klo, khi, 0.5 * (khi - klo), pred_hw,
          0.5 * (khi - klo) <= 0.03 ? "reached" : "NOT RESOLVED", kp_, km_);
  printf ("  MMSE gain E[jS]/E[j^2] %.4f (K_eff - MMSE %+.4f%s); K_eff at h/2 "
          "%.4f (change %+.4f%s)\n",
          kmmse, keff - kmmse,
          fabs (keff - kmmse) > 0.5 * (khi - klo) ? ", NOT DECISIVE" : "",
          keff_h2, keff_h2 - keff,
          fabs (keff_h2 - keff) > 0.25 * (khi - klo)
              ? ", the kernel shapes the answer"
              : "");
  /* display: the 1/128-bin S-curve (both signs pooled), its zero crossings,
     and var (u) / var (K j) */
  enum
  {
    DB = 128
  };
  double sb[DB] = { 0 }, nb[DB] = { 0 };
  double sbs[2][DB] = { { 0 } }, nbs[2][DB] = { { 0 } };
  for (int k = 0; k < nrs; k++)
    for (int i = 0; i < KE_SCORED; i++)
      {
        int b = (int)floor ((e_[k][i] + 0.5) * DB);
        b     = b < 0 ? 0 : (b >= DB ? DB - 1 : b);
        sb[b] += ted_[k][i];
        nb[b] += 1;
        sbs[sign_[k] > 0 ? 0 : 1][b] += ted_[k][i];
        nbs[sign_[k] > 0 ? 0 : 1][b] += 1;
      }
  double z[3];
  for (int q = 0; q < 3; q++)
    {
      z[q] = NAN;
      for (int b = DB / 2 - 4; b < DB / 2 + 3; b++)
        {
          const double a = q < 2 ? sbs[q][b] / nbs[q][b] : sb[b] / nb[b];
          const double c2
              = q < 2 ? sbs[q][b + 1] / nbs[q][b + 1] : sb[b + 1] / nb[b + 1];
          if (a <= 0.0 && c2 > 0.0 && isnan (z[q]))
            z[q] = ((b + 0.5) / DB - 0.5) + (-a / (c2 - a)) / DB;
        }
    }
  printf (
      "  zero crossings (the S-curve against the true error): +400 ppm "
      "%+.4f, -400 ppm %+.4f (half their difference, the lag shift, %+.4f), "
      "averaged %+.4f; closed-loop mean %+.4f; z0 - m %+.4f%s\n",
      z[0], z[1], 0.5 * (z[0] - z[1]), z[2], jm, z[2] - jm,
      fabs (z[2] - jm) > 0.002 ? "  NOT ALIGNED (flag)" : "");
  double mu = 0, vu = 0, wsum = 0;
  for (int b = 0; b < DB; b++)
    {
      const double t = ((double)b + 0.5) / DB - 0.5;
      const double w = p[ke_bin (t)];
      const double u = sb[b] / nb[b] - keff * (t - jm);
      mu += w * u;
      wsum += w;
    }
  mu /= wsum;
  for (int b = 0; b < DB; b++)
    {
      const double t = ((double)b + 0.5) / DB - 0.5;
      const double w = p[ke_bin (t)];
      const double u = sb[b] / nb[b] - keff * (t - jm);
      vu += w * (u - mu) * (u - mu);
    }
  vu /= wsum;
  printf ("  residual u = S(j) - K_eff j: var(u) / var(K_eff j) = %.3f (from "
          "the same S-curve and density, a description)\n",
          vu / (keff * keff * jv));
  printf ("  S-curve display (1/128 bins, tau = -0.06 .. +0.06 every 2nd):");
  for (int b = DB / 2 - 8; b <= DB / 2 + 7; b += 2)
    printf (" %+.3f", sb[b] / nb[b]);
  printf ("\n");
  /* the comparison inputs: Bn(K_eff, d) of the library's own function */
  printf ("  Bn(K_eff, d)/bn at d = 0, 0.5, 1 (K_eff, then its interval ends "
          "%.4f, %.4f):",
          klo, khi);
  for (int q = 0; q < 3; q++)
    {
      const double d = 0.5 * q;
      printf (
          " d %.1f: %.4f [%.4f, %.4f]", d,
          dp_loop_filter_delivered_bandwidth (KE_BN, KE_ZETA, keff, d) / KE_BN,
          dp_loop_filter_delivered_bandwidth (KE_BN, KE_ZETA,
                                              klo > 0 ? klo : 1e-3, d)
              / KE_BN,
          dp_loop_filter_delivered_bandwidth (KE_BN, KE_ZETA, khi, d) / KE_BN);
    }
  printf ("\n");
  printf ("KEFFLINE,%s,%.0f,%d,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f\n",
          jb ? "G" : "D", esn0, fo, keff, klo, khi, kmmse, keff_h2, z[2], jm);
  /* noiseless K(w) beside, a description: 16 records each sign */
  {
    double       kw[3] = { 0, 0, 0 }, kc = 0;
    const double ws[3] = { 0.02, 0.04, 0.10 };
    for (int k = 0; k < 16; k++)
      {
        const int      f  = fo < 0 ? k % 8 : fo;
        const int      pd = fo < 0 ? (k / 8) % 8 : k % 8;
        const uint64_t sd
            = 8004000000ull
              + 3ull
                    * ((uint64_t)(((ei * 8 + fo0) * 2 + 0)) * 100000u + 99000u
                       + (uint64_t)k);
        slide_t s;
        DP_CHECK (slide_run_g (det, 0, (k % 2) ? -400.0 : 400.0, (size_t)pd,
                               (size_t)f, P_U, P_D, sd, 0.0, PL_K0 + KE_SCORED,
                               &s));
        for (int g = 0; g < 3; g++)
          kw[g] += raw_k (&s, ws[g]);
        kc += 1;
        tw_free (&s);
      }
    printf ("  noiseless detector K(w) at w = 0.02, 0.04, 0.10 (16 records): "
            "%.3f %.3f %.3f\n",
            kw[0] / kc, kw[1] / kc, kw[2] / kc);
  }
  for (int k = 0; k < nrs; k++)
    {
      free (ted_[k]);
      free (e_[k]);
    }
}

/* ---- the derivative 4 dB reconciliation (ml-architect): which difference
   between the loop-jitter run and the counted 4 dB sweep moves the rms ---- */

typedef struct
{
  uint64_t data, noise;
  double   ppm;
  size_t   pad, o, nsym, settle;
  int      seeded; /* 1: true timing at the start, acquisition off */
} dg_cfg_t;

/* The counted sweep's run (timing_loop_noise.c, p4_run) as `c` states it,
   scored by rs_score() as it scores: the rms about the eye, offset included.
 */
static int
dg_run (const dg_cfg_t *c, double *rms, double *mean)
{
  const size_t want = c->nsym + 20u;
  rs_run_t     q    = { 0 };
  q.pulse           = RATESYNC_PULSE_IANDD;
  q.sps             = P_SPS;
  q.m               = P_M;
  q.bn              = 0.005;
  q.detector        = RATESYNC_TED_DERIVATIVE;
  q.noisy           = 1;
  q.esn0_db         = 4.0;
  q.indep           = c->data;
  q.noise_seed      = c->noise;
  q.seeded          = c->seeded;
  q.acq_symbols     = c->seeded ? 0u : 128u;
  q.acq_quality     = c->seeded ? 0.0 : 0.100306;
  q.source          = 2;
  q.make            = rs_front_stimulus;
  q.front_u         = P_U;
  q.front_d         = P_D;
  q.front_o         = c->o;
  q.pad             = c->pad;
  q.clock_ppm       = c->ppm;
  q.last            = c->nsym - 1u;
  rs_rec_t r;
  memset (&r, 0, sizeof r);
  r.e           = (double *)malloc (want * sizeof *r.e);
  r.pos         = (double *)malloc (want * sizeof *r.pos);
  r.sym         = (long *)malloc (want * sizeof *r.sym);
  r.dec         = (signed char *)malloc (want);
  r.truth       = (signed char *)malloc (want);
  r.state       = (unsigned char *)malloc (want);
  r.valid       = (unsigned char *)malloc (want);
  r.ctrl        = (double *)malloc (want * sizeof *r.ctrl);
  r.es          = (double *)malloc ((want + 40u) * sizeof *r.es);
  r.sent        = (signed char *)malloc (want + 40u);
  const int ran = rs_run (&q, want, &r);
  size_t    n   = ran ? want : 0;
  while (n && r.sym[n - 1] > (long)q.last)
    n--;
  rs_score_t sc;
  int        ok = ran && rs_score (&r, n, c->settle, (long)q.last, 0.1, &sc);
  *rms          = ok ? sc.rms : NAN;
  *mean         = ok ? sc.mean : NAN;
  free (r.e);
  free (r.pos);
  free (r.sym);
  free (r.dec);
  free (r.truth);
  free (r.state);
  free (r.valid);
  free (r.ctrl);
  free (r.es);
  free (r.sent);
  return ok;
}

static char *
dg_field (char *line, int idx)
{
  /* the idx-th comma-separated field of `line`, in a static buffer */
  static char buf[256];
  int         f = 0;
  const char *p = line;
  while (f < idx && *p)
    f += *p++ == ',';
  size_t n = 0;
  while (*p && *p != ',' && *p != '\n' && n < 255)
    buf[n++] = *p++;
  buf[n] = 0;
  return buf;
}

static void
diag (const char *runs, const char *sweep)
{
  enum
  {
    ND = 12,
    NV = 6
  };
  static const char *vname[NV]
      = { "V0 as counted",         "V1 clock ppm -> 0",
          "V2 seeded true timing", "V3 12,000 symbols, settle 2000",
          "V4 pad k%8, front_o 0", "V5 all four" };
  FILE *f = fopen (runs, "r");
  FILE *g = fopen (sweep, "r");
  DP_CHECK (f && g);
  char line[1024], hdr[1024];
  DP_CHECK (fgets (hdr, sizeof hdr, g));
  int irms = -1;
  for (int i = 0; i < 60; i++)
    {
      char *fl = dg_field (hdr, i);
      if (!*fl)
        break;
      if (!strcmp (fl, "rms"))
        irms = i;
    }
  DP_CHECK (irms > 0);
  DP_CHECK (fgets (line, sizeof line, f)); /* header */
  double   mine[NV][ND], mean_[NV][ND], saved[ND];
  dg_cfg_t base[ND];
  int      nd = 0;
  while (nd < ND && fgets (line, sizeof line, f))
    {
      if (strcmp (dg_field (line, 1), "derivative"))
        continue;
      char id[256];
      snprintf (id, sizeof id, "%s", dg_field (line, 0));
      base[nd].data   = strtoull (dg_field (line, 2), NULL, 10);
      base[nd].noise  = strtoull (dg_field (line, 3), NULL, 10);
      base[nd].ppm    = atof (dg_field (line, 4));
      base[nd].pad    = (size_t)atoi (dg_field (line, 5));
      base[nd].o      = (size_t)atoi (dg_field (line, 6));
      base[nd].nsym   = (size_t)atoi (dg_field (line, 7));
      base[nd].settle = 519u;
      base[nd].seeded = 0;
      saved[nd]       = NAN;
      rewind (g);
      DP_CHECK (fgets (hdr, sizeof hdr, g));
      while (fgets (hdr, sizeof hdr, g))
        if (!strncmp (hdr, id, strlen (id)) && hdr[strlen (id)] == ',')
          saved[nd] = atof (dg_field (hdr, irms));
      nd++;
    }
  fclose (f);
  fclose (g);
  for (int d = 0; d < nd; d++)
    for (int v = 0; v < NV; v++)
      {
        dg_cfg_t c = base[d];
        if (v == 1 || v == 5)
          c.ppm = 0.0;
        if (v == 2 || v == 5)
          c.seeded = 1;
        if (v == 3 || v == 5)
          {
            c.nsym   = 12000u;
            c.settle = 2000u;
          }
        if (v == 4 || v == 5)
          {
            c.pad = (size_t)(d % 8);
            c.o   = 0;
          }
        if (!dg_run (&c, &mine[v][d], &mean_[v][d]))
          mine[v][d] = mean_[v][d] = NAN;
      }
  printf ("draw  saved rms (counted sweep)");
  for (int v = 0; v < NV; v++)
    printf ("  %s", vname[v]);
  printf ("\n");
  for (int d = 0; d < nd; d++)
    {
      printf ("%4d  %.9f", d, saved[d]);
      for (int v = 0; v < NV; v++)
        printf ("  %.6f(%+.4f)", mine[v][d], mean_[v][d]);
      printf ("\n");
    }
  /* the pooled rms (root of the mean square) and the paired difference of
     each variant from V0, with its 95% t half-width over the draws */
  printf ("pooled rms (root of mean square over %d draws), and paired "
          "difference from V0 +- 95%% t half-width:\n",
          nd);
  for (int v = 0; v < NV; v++)
    {
      double ms = 0, dv[ND] = { 0 };
      for (int d = 0; d < nd; d++)
        {
          ms += mine[v][d] * mine[v][d];
          dv[d] = mine[v][d] - mine[0][d];
        }
      double m, hw;
      mean_hw (dv, (size_t)nd, &m, &hw);
      printf ("  %-32s %.6f   diff %+.6f +- %.6f%s\n", vname[v],
              sqrt (ms / nd), m, hw,
              v == 0 ? "" : (fabs (m) > hw ? "   (resolved)" : ""));
    }
  double ss = 0, worst = 0;
  for (int d = 0; d < nd; d++)
    {
      ss += saved[d] * saved[d];
      worst = fmax (worst, fabs (mine[0][d] - saved[d]));
    }
  printf ("  counted sweep, same %d draws: %.6f; V0 against it, worst "
          "|difference| %.2e\n",
          nd, sqrt (ss / nd), worst);
  /* (a) the jitter row's per-pad rms (derivative 4 dB, the jitter run's
     seeds): are some start positions larger? */
  printf ("jitter run, derivative 4 dB, rms about the eye by pad "
          "(100 records, k %% 8):\n ");
  double pr[8] = { 0 }, pn[8] = { 0 };
  for (int k = 0; k < 100; k++)
    {
      slide_t s;
      if (!slide_run_cfg (RATESYNC_TED_DERIVATIVE, 1, 0.0, (size_t)(k % 8), 0,
                          8000900000ull + 3ull * (3000ull + (uint64_t)k),
                          0.005, 12000, &s))
        continue;
      for (size_t i = PL_K0; i < s.n; i++)
        {
          const double j = s.e[i] - floor (s.e[i] + 0.5);
          pr[k % 8] += j * j;
          pn[k % 8] += 1.0;
        }
      free (s.e);
      free (s.ted);
    }
  for (int p = 0; p < 8; p++)
    printf (" pad %d %.5f", p, sqrt (pr[p] / pn[p]));
  printf ("\n");
}

int
main (int argc, char **argv)
{
  if (argc >= 4 && !strcmp (argv[1], "--diag"))
    {
      diag (argv[2], argv[3]);
      DP_TEST_END ("loop_enbw");
    }
  if (argc >= 7 && !strcmp (argv[1], "--keff"))
    {
      keff_cell (
          atoi (argv[2]) ? RATESYNC_TED_GARDNER : RATESYNC_TED_DERIVATIVE,
          atof (argv[3]), atoi (argv[4]), atof (argv[5]), atof (argv[6]));
      DP_TEST_END ("loop_enbw");
    }
  if (argc >= 5 && !strcmp (argv[1], "--twin"))
    {
      twin_job (atoi (argv[2]) ? RATESYNC_TED_GARDNER
                               : RATESYNC_TED_DERIVATIVE,
                atof (argv[3]), atoi (argv[4]));
      DP_TEST_END ("loop_enbw");
    }
  if (argc >= 2 && !strcmp (argv[1], "--kat"))
    {
      kat ();
      DP_TEST_END ("loop_enbw");
    }
  if (argc >= 2 && !strcmp (argv[1], "--phases"))
    {
      phases ();
      DP_TEST_END ("loop_enbw");
    }
  if (argc >= 2 && !strcmp (argv[1], "--jitter"))
    {
      jitter ();
      DP_TEST_END ("loop_enbw");
    }
  if (argc >= 2 && !strcmp (argv[1], "--analytic"))
    {
      analytic ();
      DP_TEST_END ("loop_enbw");
    }
  if (argc >= 2 && !strcmp (argv[1], "--pilot"))
    {
      pilot ();
      DP_TEST_END ("loop_enbw");
    }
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
