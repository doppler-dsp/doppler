/**
 * @file carrier_nda_detectors.c
 * @brief The phase detectors a carrier loop on MPSK could use, side by side.
 *
 * CarrierNda takes the data off by the M-th power. What it feeds its loop is
 * one of several forms, and each has its own slope at low SNR: the loop's
 * gain is the slope, and a third-order loop has a least gain it is stable at
 * (docs/design/loop-filter.md section 12).
 *
 *   limiter   sin (M a) / M, a the arm's angle: CarrierNda's default
 *   unit      M = 2: Im (z^2) / 2 over the averaged power less the noise, the
 *             CarrierNda option (dp_carrier_nda_set_denominator())
 *   angle     arg (z^M) / M
 *   limiter/k, angle/k   the same over their own slope at the measured SNR
 *   dd        decision-directed: sin (a - nearest symbol)
 *   dd_avg    decision-directed, over the averaged amplitude instead of |z|
 *
 * All are in radians and have a slope of 1 on a clean signal. `limiter` and
 * `unit` are CarrierNda's own code; the rest are not in the library.
 *
 *   slope    the slope before and after the averages follow a drop, and the
 *            noise as a loss against the best an estimate can do, 1/(2 snr)
 *   swing    the shipped forms' slope as a fade begins, lasts and ends
 *   clamp    `unit` with its design SNR lowered: what a looser clamp buys
 *   jitter   the loop closed: rms phase error, and slips
 *   pullin   from a frequency off by a multiple of the bandwidth
 *   fade     a drop for a few loop times: how many keep their lock point;
 *            clamp_fade, the same for `unit` with a looser clamp
 *   cost     ns an update, this machine's
 *
 * The SNR is the arm's, signal power over noise power at one update.
 *
 * Usage:
 *   carrier_nda_detectors           every table
 *   carrier_nda_detectors --check   fewer draws, asserted (CI)
 *   ... --emit                      stdout is the tables alone
 */
#include "doppler/carrier_nda/carrier_nda_core.h"
#include "doppler/dp_complex.h"
#include "doppler/state_filter/state_filter_core.h"
#include "dp_rng_test.h"
#include "dp_stats_test.h"
#include "dp_test.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define TWO_PI DP_RNG_TWO_PI
#define PI (0.5 * TWO_PI)
/** The averages' step an update, one for every form that has one. */
#define ALPHA 0.01
/** A slope divided out is never taken under this: the loop's gain is raised
 *  five times at most, whatever the measured SNR says. */
#define K_LEAST 0.2
/** Updates between the middle of the arm's window and its command, beyond the
 *  half its own length gives. An embedder's delay moves with its data; this is
 *  one in the middle. */
#define EXTRA 1

enum
{
  D_LIM,
  D_UNIT,
  D_ANG,
  D_LIM_K,
  D_ANG_K,
  D_DD,
  D_DD_AVG,
  D_N
};
static const char *const D_NAME[D_N]
    = { "limiter", "unit", "angle", "limiter/k", "angle/k", "dd", "dd_avg" };

/* ── The slopes, from the angle's density ──────────────────────────────────
 */

/** The density of the angle of 1 + noise at SNR @p g, at @p a. */
static double
angle_pdf (double g, double a)
{
  const double c = sqrt (g) * cos (a), s = sin (a);
  return (exp (-g) + sqrt (PI) * c * exp (-g * s * s) * (1.0 + erf (c)))
         / TWO_PI;
}

/** @p a less the nearest of @p m symbols. */
static double
fold (double a, int m)
{
  const double w = TWO_PI / m;
  return a - w * rint (a / w);
}

/** The slope at lock of form @p d at SNR @p g: the mean of the derivative,
 *  less the density where the form jumps times the jump. */
static double
slope_of (int d, int m, double g)
{
  enum
  {
    N = 2048
  };
  double k = 0.0;
  for (int i = 0; i < N; i++)
    {
      const double a = TWO_PI * (i + 0.5) / N - PI;
      const double v = d == D_LIM  ? cos (m * a)
                       : d == D_DD ? cos (fold (a, m))
                                   : 1.0;
      k += v * angle_pdf (g, a) * TWO_PI / N;
    }
  if (d == D_LIM)
    return k;
  const double jump = d == D_DD ? 2.0 * sin (PI / m) : TWO_PI / m;
  for (int i = 0; i < m; i++)
    k -= jump * angle_pdf (g, PI * (2 * i + 1) / m);
  return k;
}

#define T_LO -20.0 /* dB */
#define T_STEP 0.5
#define T_N 121
static double k_tab[2][9][T_N]; /* limiter, angle; m */

static void
tables (void)
{
  for (int m = 2; m <= 8; m *= 2)
    for (int i = 0; i < T_N; i++)
      {
        const double g = pow (10.0, (T_LO + T_STEP * i) / 10.0);
        k_tab[0][m][i] = slope_of (D_LIM, m, g);
        k_tab[1][m][i] = slope_of (D_ANG, m, g);
      }
}

static double
known_slope (int ang, int m, double g)
{
  const double x = (10.0 * log10 (g > 0.01 ? g : 0.01) - T_LO) / T_STEP;
  const double c = x < 0.0 ? 0.0 : x > T_N - 1.001 ? T_N - 1.001 : x;
  const int    i = (int)c;
  const double k
      = k_tab[ang][m][i] + (c - i) * (k_tab[ang][m][i + 1] - k_tab[ang][m][i]);
  return k > K_LEAST ? k : K_LEAST;
}

/* ── The detectors ─────────────────────────────────────────────────────────
 */

typedef struct
{
  int                    d, m;
  dp_carrier_nda_state_t nda; /* limiter and unit: the shipped code */
  double                 pow, n;
} det_t;

/** @p g the design SNR, which only `unit` uses. */
static void
det_init (det_t *s, int d, int m, double g)
{
  memset (s, 0, sizeof *s);
  s->d = d;
  s->m = m;
  dp_carrier_nda_init (&s->nda, 0.0, 0.707, 0.0, 8, 1, m);
  if (d == D_UNIT)
    DP_CHECK (dp_carrier_nda_set_denominator (&s->nda, ALPHA, g) == DP_OK);
}

/** The arm's power, averaged as `unit` averages it. */
static void
det_average (det_t *s, double p)
{
  s->n += 1.0;
  s->pow += (1.0 / s->n > ALPHA ? 1.0 / s->n : ALPHA) * (p - s->pow);
}

/** The error of arm sum @p z, radians, its noise power @p nv. */
static double
det_step (det_t *s, double complex z, double nv)
{
  if (s->d == D_LIM || s->d == D_UNIT)
    {
      dp_carrier_nda_update (&s->nda, (float complex)z, nv);
      return dp_carrier_nda_loop_error (
          dp_carrier_nda_get_last_error (&s->nda));
    }
  if (s->d != D_ANG && s->d != D_DD)
    det_average (s, creal (z) * creal (z) + cimag (z) * cimag (z));
  const double a = carg (z), f = fold (a, s->m), g = s->pow / nv - 1.0;
  switch (s->d)
    {
    case D_ANG:
      return f;
    case D_LIM_K:
      return sin (s->m * a) / s->m / known_slope (0, s->m, g);
    case D_ANG_K:
      return f / known_slope (1, s->m, g);
    case D_DD:
      return sin (f);
    default: /* D_DD_AVG: the amplitude's square, never under a tenth of the
                power, so noise alone cannot raise the gain without bound */
      return cabs (z) * sin (f)
             / sqrt (s->pow - nv > 0.1 * s->pow ? s->pow - nv : 0.1 * s->pow);
    }
}

static double complex
noise (uint64_t *rng, double nv)
{
  const double r = dp_gauss64 (rng);
  const double i = dp_gauss64 (rng);
  return sqrt (0.5 * nv) * (r + I * i);
}

static double
symbol (uint64_t *rng, int m)
{
  return TWO_PI * (double)(dp_xs64 (rng) % (uint64_t)m) / m;
}

/* ── slope ─────────────────────────────────────────────────────────────────
 */

/** The slope at amplitude @p a with the averages settled at @p a_avg, the
 *  noise power 1/@p g; the error's rms in @p sd, the slope's own standard
 *  error in @p se. */
static double
slope_run (int d, int m, double g, double g_design, double a_avg, double a,
           int n, double *sd, double *se)
{
  const double off = 0.02 * TWO_PI / m, nv = 1.0 / g;
  uint64_t     rng = 0x3123u;
  det_t        s;
  det_init (&s, d, m, g_design);
  double sum = 0.0, sq = 0.0, s1 = 0.0, s2 = 0.0;
  for (int i = -2000; i < n; i++)
    {
      const double         dm = symbol (&rng, m);
      const double complex w  = noise (&rng, nv);
      if (i < 0)
        {
          (void)det_step (&s, a_avg * cexp (I * dm) + w, nv);
          continue;
        }
      double e[3];
      for (int q = -1; q <= 1; q++)
        {
          det_t t  = s; /* one update from the settled one */
          e[q + 1] = det_step (&t, a * cexp (I * (dm + q * off)) + w, nv);
        }
      sum += e[2] - e[0];
      sq += (e[2] - e[0]) * (e[2] - e[0]);
      s1 += e[1];
      s2 += e[1] * e[1];
      /* move on, so the average's own noise is in the mean */
      (void)det_step (&s, a_avg * cexp (I * dm) + w, nv);
    }
  *sd = sqrt (s2 / n - s1 / n * s1 / n);
  *se = sqrt ((sq / n - sum / n * sum / n) / n) / (2.0 * off);
  return sum / n / (2.0 * off);
}

static const double SNR_DB[3][6] = {
  { -6.0, -3.0, 0.0, 3.0, 6.0, 10.0 },
  { 0.0, 3.0, 6.0, 8.0, 10.0, 16.0 },
  { 6.0, 9.0, 12.0, 14.0, 16.0, 20.0 },
};

static int
m_index (int m)
{
  return m == 2 ? 0 : m == 4 ? 1 : 2;
}

static void
sweep_slope (int n)
{
  static const double drop[] = { 0.0, 4.0, 8.0 };
  dp_say ("slope: a form's slope against a clean signal's, at a drop and "
          "after it; loss, its noise over its slope against 1/(2 snr)\n");
  printf ("# slope\nm,form,snr_db,drop_db,at_drop,settled,loss_db\n");
  for (int m = 2; m <= 8; m *= 2)
    for (int d = 0; d < D_N; d++)
      for (int i = 0; i < 6 && (d != D_UNIT || m == 2); i++)
        for (int j = 0; j < 3; j++)
          {
            const double g = pow (10.0, SNR_DB[m_index (m)][i] / 10.0);
            const double a = pow (10.0, -drop[j] / 20.0);
            double       sd, se;
            const double at = slope_run (d, m, g, g, 1.0, a, n, &sd, &se);
            const double st = slope_run (d, m, g, g, a, a, n, &sd, &se);
            printf ("%d,%s,%.0f,%.0f,%.4f,%.4f,%.2f\n", m, D_NAME[d],
                    SNR_DB[m_index (m)][i], drop[j], at, st,
                    10.0 * log10 (sd * sd / (st * st) * 2.0 * g * a * a));
            if (j == 0 && (d == D_LIM || d == D_ANG || d == D_DD))
              DP_CHECK_NEAR (st, slope_of (d, m, g), 5.0 * se + 0.005);
          }
}

/** The least and the most the shipped forms' slope is through a fade that
 *  comes and goes: at the drop, once the average has followed, and as the
 *  signal returns to an average that has not. */
static void
sweep_swing (int n)
{
  static const int    ms[] = { 2, 2, 4, 8 };
  static const int    ds[] = { D_UNIT, D_LIM, D_LIM, D_LIM };
  static const double db[] = { 3.0, 3.0, 10.0, 16.0 };
  dp_say ("swing: the shipped forms' slope as a fade of drop_db begins, "
          "lasts and ends\n");
  printf ("# swing\nm,form,snr_db,drop_db,at_drop,settled,at_return\n");
  for (int i = 0; i < 4; i++)
    for (int j = 0; j <= 8; j++)
      {
        const double g = pow (10.0, db[i] / 10.0);
        const double a = pow (10.0, -j / 20.0);
        double       sd, se;
        const double at = slope_run (ds[i], ms[i], g, g, 1.0, a, n, &sd, &se);
        const double st = slope_run (ds[i], ms[i], g, g, a, a, n, &sd, &se);
        const double up = slope_run (ds[i], ms[i], g, g, a, 1.0, n, &sd, &se);
        printf ("%d,%s,%.0f,%d,%.3f,%.3f,%.3f\n", ms[i], D_NAME[ds[i]], db[i],
                j, at, st, up);
        /* What docs/design/carrier-nda.md says of a 3 dB fade, and a deeper
           one that leaves the range. */
        if (i == 0 && j <= 3)
          DP_CHECK (at > 0.4 && up < 2.0);
        if (i == 0 && j == 6)
          DP_CHECK (at < 0.4);
      }
}

static void
sweep_clamp (int n)
{
  static const double drop[] = { 0.0, 4.0, 8.0, 12.0 };
  dp_say ("clamp: `unit` at a design SNR under the signal's: its slope once "
          "settled, and its loss\n");
  printf ("# clamp\nsnr_db,design_db,drop_db,settled,formula,loss_db\n");
  for (int i = 0; i < 2; i++)
    for (int l = 0; l < 4; l++)
      for (int j = 0; j < 4; j++)
        {
          const double db = i ? 6.0 : 3.0, ds = db - 4.0 * l;
          const double g = pow (10.0, db / 10.0), gd = pow (10.0, ds / 10.0);
          const double a = pow (10.0, -drop[j] / 20.0), ga = g * a * a;
          double       sd, se;
          const double st = slope_run (D_UNIT, 2, g, gd, a, a, n, &sd, &se);
          /* the average is the signal and the noise; the clamp keeps the
             share gd / (gd + 1) of it */
          const double f = ga >= gd ? 1.0 : ga / (ga + 1.0) * (gd + 1.0) / gd;
          printf ("%.0f,%.0f,%.0f,%.4f,%.4f,%.2f\n", db, ds, drop[j], st, f,
                  10.0 * log10 (sd * sd / (st * st) * 2.0 * ga));
          /* Where the signal is over half the noise. Under that its share of
             the average is lost in the average's own noise. The average also
             moves with the sample it divides, by ALPHA of it. */
          if (ga > 0.5)
            DP_CHECK_NEAR (st, f, 5.0 * se + 6.0 * ALPHA);
        }
}

/* ── the closed loop ───────────────────────────────────────────────────────
 */

typedef struct
{
  det_t                   det;
  dp_state_filter_state_t sf;
  double                  e, f, cmd; /* phase, cycles; cycles an update */
  double                  z_e[EXTRA + 1], z_h[EXTRA + 1];
  double                  nv;
  uint64_t                rng;
} loop_t;

static void
loop_init (loop_t *l, int d, int m, double g, double bn, uint64_t seed)
{
  memset (l, 0, sizeof *l);
  det_init (&l->det, d, m, g);
  dp_state_filter_init (&l->sf, bn, 1.0);
  l->nv  = 1.0 / g;
  l->rng = seed;
}

static void
loop_step (loop_t *l, double a)
{
  const double h = l->f - l->cmd;
  memmove (l->z_e, l->z_e + 1, EXTRA * sizeof l->z_e[0]);
  memmove (l->z_h, l->z_h + 1, EXTRA * sizeof l->z_h[0]);
  l->z_e[EXTRA] = l->e + 0.5 * h;
  l->z_h[EXTRA] = h;
  l->e += h;
  const double         x    = PI * l->z_h[0];
  const double         sinc = fabs (x) > 1e-9 ? sin (x) / x : 1.0;
  const double         dm   = symbol (&l->rng, l->det.m);
  const double complex w    = noise (&l->rng, l->nv);
  const double complex z = a * sinc * cexp (I * (TWO_PI * l->z_e[0] + dm)) + w;
  l->cmd
      = dp_state_filter_step (&l->sf, det_step (&l->det, z, l->nv) / TWO_PI);
}

/** The lock point @p l is on: a whole number of symbols' spacings. */
static double
point_of (const loop_t *l)
{
  return rint (l->e * l->det.m);
}

static void
sweep_jitter (long n, int quick)
{
  static const double bns[] = { 0.01, 0.003, 0.03 };
  dp_say ("jitter: third order, a delay of %.1f: rms phase error, degrees, "
          "and slips\n",
          EXTRA + 0.5);
  printf ("# jitter\nm,form,snr_db,bn_t,rms_deg,updates,slips\n");
  for (int m = 2; m <= 8; m *= 2)
    for (int i = 0; i < 6; i++)
      for (int b = 0; b < (quick ? 1 : 3); b++)
        for (int d = 0; d < D_N; d++)
          {
            if (d == D_UNIT && m != 2)
              continue;
            loop_t l;
            loop_init (&l, d, m, pow (10.0, SNR_DB[m_index (m)][i] / 10.0),
                       bns[b], 0x982u);
            const long n0 = (long)(20.0 / bns[b]);
            double     at = 0.0, s2 = 0.0;
            long       slips = 0;
            for (long k = -n0; k < n; k++)
              {
                loop_step (&l, 1.0);
                if (k < 0)
                  {
                    at = point_of (&l);
                    continue;
                  }
                if (fabs (l.e * m - at) > 1.0)
                  {
                    at = point_of (&l);
                    slips++;
                  }
                const double x = l.e - at / m;
                s2 += x * x;
              }
            printf ("%d,%s,%.0f,%.3f,%.2f,%ld,%ld\n", m, D_NAME[d],
                    SNR_DB[m_index (m)][i], bns[b],
                    360.0 * sqrt (s2 / (double)n), n, slips);
          }
}

/** Runs from @p k bandwidths off; the share within a fifth of a bandwidth
 *  for the last half of @p loops loop times. */
static void
sweep_pullin (int trials)
{
  static const double off[] = { 0.5, 1.0, 2.0, 4.0 };
  const double        bn    = 0.01;
  dp_say ("pullin: the share on the carrier 25 to 50 loop times after a start "
          "off by a multiple of bn\n");
  printf ("# pullin\nm,form,snr_db,off_bn,trials,on,lo_pct,hi_pct\n");
  for (int m = 2; m <= 8; m *= 2)
    for (int i = 2; i < 6; i += 2)
      for (int o = 0; o < 4; o++)
        for (int d = 0; d < D_N; d++)
          {
            if (d == D_UNIT && m != 2)
              continue;
            int on = 0;
            for (int t = 0; t < trials; t++)
              {
                loop_t l;
                loop_init (&l, d, m, pow (10.0, SNR_DB[m_index (m)][i] / 10.0),
                           bn, 0x415u + 7919u * (uint64_t)t);
                l.e       = dp_uni64 (&l.rng) - 0.5;
                l.f       = off[o] * bn;
                double e0 = 0.0;
                for (long k = 0; k < 5000; k++)
                  {
                    loop_step (&l, 1.0);
                    if (k == 2499)
                      e0 = l.e;
                  }
                /* the mean frequency error over the last half */
                on += fabs (l.e - e0) / 2500.0 < 0.2 * bn;
              }
            double lo, hi;
            dp_wilson (on, trials, &lo, &hi);
            printf ("%d,%s,%.0f,%.1f,%d,%d,%.0f,%.0f\n", m, D_NAME[d],
                    SNR_DB[m_index (m)][i], off[o], trials, on, 100.0 * lo,
                    100.0 * hi);
          }
}

/** How many of @p trials runs are on the lock point they had, ten loop times
 *  after a drop of @p db that lasted @p loops. */
static int
fade_kept (int d, int m, double g, double g_design, double db, double loops,
           int trials)
{
  const double bn = 0.01, a = pow (10.0, -db / 20.0);
  const long   n0 = 2000, n1 = (long)(loops / bn);
  int          kept = 0;
  for (int t = 0; t < trials; t++)
    {
      loop_t l;
      loop_init (&l, d, m, g, bn, 0x271u + 7919u * (uint64_t)t);
      det_init (&l.det, d, m, g_design);
      double at = 0.0;
      for (long k = 0; k < n0 + n1 + 1000; k++)
        {
          loop_step (&l, k >= n0 && k < n0 + n1 ? a : 1.0);
          if (k == n0 - 1)
            at = point_of (&l);
        }
      kept += fabs (l.e * m - at) < 0.5;
    }
  return kept;
}

/** `unit` with its design SNR under the signal's, through a drop. */
static void
sweep_clamp_fade (int trials)
{
  dp_say ("clamp_fade: `unit` at a design SNR under the signal's: the share "
          "that keeps its lock point through a drop of ten loop times\n");
  printf ("# clamp_fade\nsnr_db,design_db,drop_db,trials,kept\n");
  for (int i = 0; i < 2; i++)
    for (int l = 0; l < 4; l++)
      for (int j = 2; j < 4; j++)
        {
          const double db = i ? 6.0 : 3.0, ds = db - 4.0 * l;
          printf ("%.0f,%.0f,%.0f,%d,%d\n", db, ds, 4.0 * j, trials,
                  fade_kept (D_UNIT, 2, pow (10.0, db / 10.0),
                             pow (10.0, ds / 10.0), 4.0 * j, 10.0, trials));
        }
}

static void
sweep_fade (int trials)
{
  static const double drop[] = { 4.0, 8.0, 12.0 };
  static const double secs[] = { 3.0, 10.0 };
  dp_say ("fade: the share still on the lock point they had, ten loop times "
          "after a drop that lasted loop_times\n");
  printf ("# fade\nm,form,snr_db,drop_db,loop_times,trials,kept,lo_pct,"
          "hi_pct\n");
  for (int m = 2; m <= 8; m *= 2)
    for (int i = 3; i < 6; i++)
      for (int j = 0; j < 3; j++)
        for (int u = 0; u < 2; u++)
          for (int d = 0; d < D_N; d++)
            {
              if (d == D_UNIT && m != 2)
                continue;
              const double g = pow (10.0, SNR_DB[m_index (m)][i] / 10.0);
              const int    kept
                  = fade_kept (d, m, g, g, drop[j], secs[u], trials);
              double lo, hi;
              dp_wilson (kept, trials, &lo, &hi);
              printf ("%d,%s,%.0f,%.0f,%.0f,%d,%d,%.0f,%.0f\n", m, D_NAME[d],
                      SNR_DB[m_index (m)][i], drop[j], secs[u], trials, kept,
                      100.0 * lo, 100.0 * hi);
            }
}

static void
sweep_cost (void)
{
  enum
  {
    N = 4096,
    R = 200
  };
  double complex *z   = dp_xmalloc (N * sizeof *z);
  uint64_t        rng = 0x77u;
  for (int i = 0; i < N; i++)
    {
      const double dm = symbol (&rng, 2);
      z[i]            = cexp (I * dm) + noise (&rng, 0.5);
    }
  dp_say ("cost: ns an update of the form and the filter, this machine's\n");
  printf ("# cost\nform,ns\n");
  for (int d = 0; d < D_N; d++)
    {
      loop_t l;
      loop_init (&l, d, 2, 2.0, 0.01, 1u);
      double best = 1e9;
      for (int r = 0; r < R; r++)
        {
          const clock_t c = clock ();
          for (int i = 0; i < N; i++)
            l.cmd += dp_state_filter_step (
                &l.sf, 1e-3 * det_step (&l.det, z[i], 0.5));
          best = fmin (best, (double)(clock () - c) / CLOCKS_PER_SEC / N);
        }
      printf ("%s,%.1f\n", D_NAME[d], 1e9 * best);
      DP_CHECK (isfinite (l.cmd));
    }
  free (z);
}

int
main (int argc, char **argv)
{
  int check = 0;
  for (int i = 1; i < argc; i++)
    {
      check |= strcmp (argv[i], "--check") == 0;
      if (strcmp (argv[i], "--emit") == 0)
        DP_SAY_TO (stderr);
    }
  tables ();
  sweep_slope (check ? 20000 : 100000);
  sweep_swing (check ? 20000 : 100000);
  sweep_clamp (check ? 20000 : 100000);
  sweep_jitter (check ? 20000 : 1000000, check);
  if (!check)
    {
      sweep_pullin (200);
      sweep_fade (200);
      sweep_clamp_fade (200);
      sweep_cost ();
    }
  DP_TEST_EMIT_END ("carrier_nda_detectors");
}
