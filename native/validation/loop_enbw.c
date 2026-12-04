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

/* One open-loop slide: bn 0, seeded true timing and +r, exact-rate stimulus,
   acquisition off; `pad` the stimulus' start position (0-7). */
static int
slide_run (int det, int noisy, double r_ppm, size_t pad, uint64_t indep,
           slide_t *out)
{
  const size_t nsym = fabs (r_ppm) > 5000.0 ? 3900u : P_NSYM;
  const size_t want = nsym + 20u;
  rs_run_t     q    = { 0 };
  q.pulse           = RATESYNC_PULSE_IANDD;
  q.sps             = P_SPS;
  q.m               = P_M;
  q.bn              = 0.0;
  q.detector        = det;
  q.seeded          = 1;
  q.seed_rate       = r_ppm * 1e-6;
  q.indep           = indep;
  q.noisy           = noisy;
  q.esn0_db         = 4.0;
  q.noise_seed      = indep + 1u;
  q.source          = 2;
  q.make            = rs_front_stimulus;
  q.front_u         = P_U;
  q.front_d         = P_D;
  q.pad             = pad;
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

int
main (int argc, char **argv)
{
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
