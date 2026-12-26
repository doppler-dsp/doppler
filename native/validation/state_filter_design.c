/**
 * @file state_filter_design.c
 * @brief What a third-order loop's gains can buy, and what they cannot.
 *
 * docs/design/loop-filter.md section 12 asks whether another way of choosing
 * the gains would guarantee more stability than the filter's own. This
 * harness prints the comparison, and what the margins are margins of:
 *
 *   1. The delay of a detector that averages over an update, with a control
 *      spread over the next one. The real filter is run in that loop, and its
 *      bandwidth is dp_state_filter_bandwidth() at a delay of 0.5.
 *   2. A moving average of m updates against the delay (m-1)/2 the margin
 *      function would be asked for: how far off each gain edge reads.
 *   3. The gain edges, bandwidth and steady error of three ways to place the
 *      poles of a loop of one bandwidth: the filter's, the same shape placed
 *      in z, and one that knows its own delay.
 *   4. The frontier: the least steady error a third-order loop of one
 *      bandwidth can have, against its lower gain edge, over every shape.
 *   5. A leak on the rate: how fast it must be before the lower edge goes,
 *      and the error on a ramp it then leaves.
 *
 * Steady error is given as the acceleration gain `kr / (bn*t)^3`: the phase
 * error under a frequency acceleration is its inverse, so larger is better.
 *
 * Loops that are not the filter's (2, 3 and 5) are run as matrices: the
 * oscillator, the design's own states and the delay line, `x+ = A x + b e`
 * with `e = K (w - c x)`. They are designs under comparison, so they are here
 * and not in the library.
 *
 * Usage:
 *   state_filter_design                  the tables
 *   state_filter_design --check          assert what the pages claim
 *   state_filter_design --check --emit   the same, as CSV for the report
 */
#include "doppler/loop_filter/loop_filter_core.h"
#include "doppler/state_filter/state_filter_core.h"
#include "dp_test.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NMAX 16

static int g_emit, g_check;

static void
block (const char *title, const char *name, const char *header)
{
  if (g_emit)
    printf ("# %s\n%s\n", name, header);
  else
    printf ("\n%s\n%s\n", title, header);
}

/* DP_REQUIRE returns from main(); a helper stops the run. */
static void
must (int ok, const char *what)
{
  if (!ok)
    {
      DP_TEST_ERR ("state_filter_design: %s\n", what);
      exit (1);
    }
}

/* ── A loop as a matrix ─────────────────────────────────────────────────── */

typedef struct
{
  int    n;
  double A[NMAX][NMAX]; /* with the detector's error taken as 0 */
  double b[NMAX];       /* the error's way in                   */
  double c[NMAX];       /* the phase the detector reads         */
} lin_t;

/* Stable at a loop gain of K, and the noise bandwidth of the phase the
 * detector reads: P = sum A^k b b^T A^kT by doubling. */
static int
lin_run (const lin_t *l, double K, double *bn)
{
  const int n = l->n;
  double    A[NMAX][NMAX], P[NMAX][NMAX], T[NMAX][NMAX], S[NMAX][NMAX];
  for (int i = 0; i < n; i++)
    for (int j = 0; j < n; j++)
      {
        A[i][j] = l->A[i][j] - K * l->b[i] * l->c[j];
        P[i][j] = K * K * l->b[i] * l->b[j];
      }
  for (int pass = 0; pass < 40; pass++)
    {
      double big = 0.0;
      for (int i = 0; i < n; i++)
        for (int j = 0; j < n; j++)
          {
            double t = 0.0, a = 0.0;
            for (int k = 0; k < n; k++)
              {
                t += A[i][k] * P[k][j];
                a += A[i][k] * A[k][j];
              }
            T[i][j] = t;
            S[i][j] = a;
          }
      for (int i = 0; i < n; i++)
        for (int j = 0; j < n; j++)
          {
            double t = 0.0;
            for (int k = 0; k < n; k++)
              t += T[i][k] * A[j][k];
            P[i][j] += t;
          }
      for (int i = 0; i < n; i++)
        for (int j = 0; j < n; j++)
          {
            A[i][j] = S[i][j];
            big     = fmax (big, fabs (S[i][j]));
          }
      if (!(big < 1e60))
        return 0;
      if (big < 1e-13)
        {
          double v = 0.0;
          for (int i = 0; i < n; i++)
            for (int j = 0; j < n; j++)
              v += l->c[i] * P[i][j] * l->c[j];
          *bn = 0.5 * v;
          return 1;
        }
    }
  return 0;
}

/* The stable gains round 1, by steps of 2 % and then bisection. */
static int
lin_edges (const lin_t *l, double *lo, double *hi)
{
  double bn;
  if (!lin_run (l, 1.0, &bn))
    return 0;
  for (int up = 0; up < 2; up++)
    {
      double in = 1.0, out = 1.0;
      while (lin_run (l, out, &bn) && out > 1e-3 && out < 1e4)
        {
          in = out;
          out *= up ? 1.02 : 1.0 / 1.02;
        }
      for (int i = 0; i < 40; i++)
        {
          const double m = sqrt (in * out);
          if (lin_run (l, m, &bn))
            in = m;
          else
            out = m;
        }
      *(up ? hi : lo) = in;
    }
  return 1;
}

/* The filter's recurrence with a leak on the rate (0 for none), the detector
 * reading the mean of `m` phases, the newest of them `d` updates old. Two of
 * them are a delay of d + 1/2. */
static void
lin_filter (lin_t *l, double kp, double ki, double kr, double leak, int d,
            int m)
{
  memset (l, 0, sizeof *l);
  const int past = d + m - 1;
  l->n           = 3 + past;
  must (l->n <= NMAX, "more states than NMAX");
  l->A[0][0] = l->A[0][1] = l->A[1][1] = 1.0;
  l->A[0][2] = l->A[1][2] = l->A[2][2] = 1.0 - leak;
  l->b[0]                              = kp + ki + kr;
  l->b[1]                              = ki + kr;
  l->b[2]                              = kr;
  for (int j = 0; j < past; j++)
    l->A[3 + j][j ? 2 + j : 0] = 1.0;
  for (int j = d; j < d + m; j++)
    l->c[j ? 2 + j : 0] += 1.0 / m;
}

/* A loop that knows its delay of `d` updates. It estimates the phase,
 * frequency and rate the detector was reading `d` updates ago, corrects them
 * by the error against its own record of the oscillator, and steers the
 * oscillator to the estimate run `d` updates on. Its three poles are the
 * roots of w^3 + c1 w^2 + c2 w + c3 in w = z - 1 whatever the delay is; the
 * others are at 0. */
static void
lin_knows (lin_t *l, const double *cf, int d)
{
  memset (l, 0, sizeof *l);
  l->n = 4 + d;
  must (l->n <= NMAX, "more states than NMAX");
  const double g[3]    = { cf[0], cf[1] - cf[2], cf[2] };
  const double F[3][3] = { { 1, 1, 1 }, { 0, 1, 1 }, { 0, 0, 1 } };
  const double ex[3]   = { 1.0, d, 0.5 * d * (d + 1.0) };
  for (int i = 0; i < 3; i++)
    {
      for (int j = 0; j < 3; j++)
        l->A[1 + i][1 + j] = F[i][j];
      l->A[1 + i][1] -= g[i];
      l->A[1 + i][d ? 3 + d : 0] += g[i];
      l->b[1 + i] = g[i];
    }
  for (int i = 0; i < 3; i++)
    {
      for (int j = 0; j < l->n; j++)
        l->A[0][j] += ex[i] * l->A[1 + i][j];
      l->b[0] += ex[i] * l->b[1 + i];
    }
  for (int j = 0; j < d; j++)
    l->A[4 + j][j ? 3 + j : 0] = 1.0;
  l->c[d ? 3 + d : 0] = 1.0;
}

/* kr as the loop has it: the open loop goes as kr / (z - 1)^3 near z = 1.
 * The steady error of a unit frequency acceleration is 1 / kr. */
static double
lin_kr (const lin_t *l, int n)
{
  double x[NMAX] = { 0 }, w = 0.0, f = 0.0, r = 0.0, e = 0.0;
  /* until the error stands still: 40 of the loop's own times */
  for (int i = 0; i < n; i++)
    {
      double y[NMAX], p = 0.0;
      for (int j = 0; j < l->n; j++)
        p += l->c[j] * x[j];
      /* the detector reads w as late as it reads the oscillator, which for a
         steady error is the same as not late */
      e = w - p;
      for (int j = 0; j < l->n; j++)
        {
          y[j] = l->b[j] * e;
          for (int k = 0; k < l->n; k++)
            y[j] += l->A[j][k] * x[k];
        }
      memcpy (x, y, sizeof x);
      r += 1e-9;
      f += r;
      w += f;
    }
  return 1e-9 / e;
}

/* ── The designs ────────────────────────────────────────────────────────── */

/* The Butterworth shape's poles placed in z at a scale of th: the
 * coefficients of the polynomial in z - 1. */
static void
matched (double th, double *cf)
{
  const double r  = 1.0 - exp (-th);
  const double re = exp (-0.5 * th) * cos (0.5 * sqrt (3.0) * th) - 1.0;
  const double im = exp (-0.5 * th) * sin (0.5 * sqrt (3.0) * th);
  const double p = -2.0 * re, q = re * re + im * im;
  cf[0] = p + r;
  cf[1] = q + p * r;
  cf[2] = q * r;
}

enum
{
  TODAY,
  MATCHED,
  KNOWS
};

static void
design (lin_t *l, int kind, double th, int built, double run)
{
  const int d = (int)run, m = run > d ? 2 : 1;
  double    cf[3];
  matched (th, cf);
  if (kind == KNOWS)
    {
      must (built == run, "a known delay is the delay it is run at");
      lin_knows (l, cf, built);
    }
  else if (kind == MATCHED)
    lin_filter (l, cf[0] - cf[1] + cf[2], cf[1] - 2.0 * cf[2], cf[2], 0.0, d,
                m);
  else
    lin_filter (l, 2.0 * th, 2.0 * th * th, th * th * th, 0.0, d, m);
}

/* The scale at which a design has the noise bandwidth asked for, at the
 * delay it is built for. */
static double
solve (int kind, int built, double bnt)
{
  lin_t  l;
  double lo = 0.0, hi = 0.2 * bnt, bn = 0.0;
  for (;;)
    {
      design (&l, kind, hi, built, built);
      if (!lin_run (&l, 1.0, &bn))
        return NAN;
      if (bn >= bnt)
        break;
      lo = hi;
      hi *= 1.05;
    }
  for (int i = 0; i < 50; i++)
    {
      const double m = 0.5 * (lo + hi);
      design (&l, kind, m, built, built);
      if (lin_run (&l, 1.0, &bn) && bn < bnt)
        lo = m;
      else
        hi = m;
    }
  return hi;
}

/* The noise bandwidth with no delay, in closed form (section 11.1 of the
 * page), for the frontier's many solves; NAN if not stable. main() holds it
 * to the library's. */
static double
bn3 (double kp, double ki, double kr)
{
  const double p = 8.0 - 2.0 * ki - 4.0 * kp - kr, q = ki * kp + kp * kr - kr;
  if (!(kr > 0.0 && p > 0.0 && q > 0.0))
    return NAN;
  return (2 * ki * ki * kp + 4 * ki * ki + 4 * ki * kp * kp + 3 * ki * kp * kr
          + 4 * ki * kr + 4 * kp * kp * kr + kp * kr * kr - 4 * kp * kr
          + kr * kr)
         / (2.0 * q * p);
}

/* The gains of the shape (a, b) with the bandwidth asked for: 0 if none. */
static int
shape (double a, double b, double bnt, double *g)
{
  double lo = 0.0, hi = 0.0;
  for (double th = 0.05 * bnt; th < 8.0 * bnt + 2.0; th *= 1.05)
    {
      const double bn = bn3 (b * th, a * th * th, th * th * th);
      if (isnan (bn))
        return 0;
      if (bn >= bnt)
        {
          hi = th;
          break;
        }
      lo = th;
    }
  if (hi == 0.0 || lo == 0.0)
    return 0;
  for (int i = 0; i < 40; i++)
    {
      const double th = 0.5 * (lo + hi);
      if (bn3 (b * th, a * th * th, th * th * th) < bnt)
        lo = th;
      else
        hi = th;
    }
  g[0] = b * hi;
  g[1] = a * hi * hi;
  g[2] = hi * hi * hi;
  return 1;
}

/* ── Main ───────────────────────────────────────────────────────────────── */

int
main (int argc, char **argv)
{
  for (int i = 1; i < argc; i++)
    {
      g_check |= strcmp (argv[i], "--check") == 0;
      g_emit |= strcmp (argv[i], "--emit") == 0;
    }
  const double bnts[] = { 0.001, 0.003, 0.01, 0.03, 0.06, 0.12, 0.2, 0.3 };
  const size_t nb     = sizeof bnts / sizeof *bnts;

  /* 1 ── A detector that averages over the update ───────────────────────── */
  block ("1. The filter in a loop that averages the phase over an update and "
         "spreads its\n   control over the next: noise bandwidth, against the "
         "delay it is said to have.",
         "half", "bnt,run,delay_half,delay_none");
  for (size_t i = 0; i < nb && bnts[i] <= DP_STATE_FILTER_BNT_MAX; i++)
    {
      dp_state_filter_state_t sf;
      dp_state_filter_init (&sf, bnts[i], 1.0);
      /* The oscillator starts the update at phase p and runs at c, so its
         mean over the update is p + c / 2; the error's answer is the next
         update's control. */
      double       p = 0.0, c = 0.0, sum = 0.0;
      const size_t n = (size_t)(400.0 / bnts[i]);
      for (size_t k = 0; k < n; k++)
        {
          const double mean = p + 0.5 * c;
          sum += mean * mean;
          p += c;
          c = dp_state_filter_step (&sf, (k == 0 ? 1.0 : 0.0) - mean);
        }
      dp_state_filter_reset (&sf);
      const double half = dp_state_filter_bandwidth (&sf, 0.5, 1.0);
      const double none = dp_state_filter_bandwidth (&sf, 0.0, 1.0);
      printf ("%.4g,%.9g,%.9g,%.9g\n", bnts[i], 0.5 * sum, half, none);
      DP_CHECK_NEAR (0.5 * sum / half, 1.0, 1e-9);
      /* Control: it is not the loop with no delay. */
      DP_CHECK (fabs (0.5 * sum / none - 1.0) > 5e-4);
    }

  /* 2 ── A moving average of m updates ──────────────────────────────────── */
  block ("2. A detector that is a moving average of m updates, against the "
         "margins at a\n   delay of (m-1)/2: how far each edge reads from the "
         "true one, percent.",
         "window",
         "bnt,m,true_low,true_high,read_low,read_high,low_pct,high_pct");
  const double wb[]    = { 0.001, 0.01, 0.04 };
  double       low_off = 0.0, hi_min = 0.0, hi_max = -100.0;
  for (size_t i = 0; i < sizeof wb / sizeof *wb; i++)
    for (int m = 2; m <= 9; m++)
      {
        dp_state_filter_state_t sf;
        dp_state_filter_init (&sf, wb[i], 1.0);
        lin_t l;
        lin_filter (&l, sf.kp, sf.ki, sf.kr, 0.0, 0, m);
        double lo = 0.0, hi = 0.0;
        DP_REQUIRE (lin_edges (&l, &lo, &hi));
        const dp_state_filter_margins_t g
            = dp_state_filter_margins (&sf, 0.5 * (m - 1));
        const double dl = 100.0 * (g.gain_low / lo - 1.0);
        const double dh = 100.0 * (g.gain_high / hi - 1.0);
        printf ("%.4g,%d,%.4f,%.2f,%.4f,%.2f,%.2f,%.1f\n", wb[i], m, lo, hi,
                g.gain_low, g.gain_high, dl, dh);
        if (m == 2)
          { /* exactly a delay of a half */
            DP_CHECK_NEAR (dl, 0.0, 1e-3);
            DP_CHECK_NEAR (dh, 0.0, 1e-3);
            continue;
          }
        low_off = fmax (low_off, fabs (dl));
        hi_min  = fmin (hi_min, dh);
        hi_max  = fmax (hi_max, dh);
      }
  /* What the header says of m from 3 to 9. */
  DP_CHECK (low_off < 0.5);
  DP_CHECK (hi_min > -36.0 && hi_max < -27.0);

  /* 3 ── Where the poles are placed ─────────────────────────────────────── */
  block ("3. Three ways to place the poles, each with the bandwidth asked for "
         "at the delay it\n   is built for: 0 for the first two. bn is the "
         "bandwidth delivered over the one asked\n   for; a loop that is not "
         "stable is nan.",
         "designs", "design,bnt,delay,k_low,k_high,bn,accel_gain");
  static const char *names[] = { "today", "matched", "knows its delay" };
  double             acc[3] = { 0 }, high[3] = { 0 }, low[3] = { 0 };
  for (size_t i = 0; i < nb; i++)
    for (int kind = TODAY; kind <= KNOWS; kind++)
      for (int h = 0; h <= 4; h++)
        {
          const double d = 0.5 * h;
          if (kind == KNOWS && h % 2)
            continue; /* it is built for a whole number of updates */
          const int    built = kind == KNOWS ? (int)d : 0;
          const double th    = solve (kind, built, bnts[i]);
          DP_REQUIRE (isfinite (th));
          lin_t l;
          design (&l, kind, th, built, d);
          double       lo = NAN, hi = NAN, bn = NAN, kr = NAN;
          const double b3 = bnts[i] * bnts[i] * bnts[i];
          if (lin_edges (&l, &lo, &hi))
            {
              DP_REQUIRE (lin_run (&l, 1.0, &bn));
              kr = lin_kr (&l, (int)(40.0 / bnts[i]) + 200);
            }
          printf ("%s,%.4g,%.1f,%.3f,%.2f,%.3f,%.3f\n", names[kind], bnts[i],
                  d, lo, hi, bn / bnts[i], kr / b3);
          if (h == 4 && bnts[i] == DP_STATE_FILTER_BNT_MAX)
            {
              acc[kind]  = kr / b3;
              high[kind] = hi;
              low[kind]  = lo;
            }
          if (kind == TODAY && bnts[i] <= DP_STATE_FILTER_BNT_MAX)
            { /* the matrix is the filter's own loop */
              dp_state_filter_state_t sf;
              dp_state_filter_init (&sf, bnts[i], 1.0);
              const dp_state_filter_margins_t m
                  = dp_state_filter_margins (&sf, d);
              DP_CHECK_NEAR (lo / m.gain_low, 1.0, 1e-3);
              DP_CHECK_NEAR (hi / m.gain_high, 1.0, 1e-3);
              DP_CHECK_NEAR (bn / dp_state_filter_bandwidth (&sf, d, 1.0), 1.0,
                             1e-6);
              DP_CHECK_NEAR (kr / sf.kr, 1.0, 1e-2);
            }
          if (kind == KNOWS) /* the bandwidth it asked for, at any delay */
            DP_CHECK_NEAR (bn / bnts[i], 1.0, 1e-6);
          else if (bnts[i] == 0.3 && h == 4)
            DP_CHECK (isnan (lo));
        }
  /* At the bound and two updates of delay: knowing the delay buys gain above
     and pays for it in steady error; nothing buys gain below. */
  DP_CHECK (high[KNOWS] > 1.5 * high[TODAY]);
  DP_CHECK (acc[KNOWS] < acc[TODAY] / 2.5);
  DP_CHECK (low[KNOWS] > low[TODAY] && low[MATCHED] > low[TODAY]);

  /* 4 ── The frontier ───────────────────────────────────────────────────── */
  block ("4. Over every shape (a, b) at one bandwidth: the largest "
         "acceleration gain whose\n   lower edge is at or under k_low, with "
         "the upper one at 2 or more, at every delay\n   from 0 to delay_max "
         "in halves.",
         "frontier", "bnt,delay_max,k_low,accel_gain,a,b");
  static const double kl[]
      = { 0.5, 0.4, 0.35, 0.3, 0.25, 0.2, 0.15, 0.1, 0.05 };
  static const int hs[] = { 0, 1, 2, 4 }; /* delay_max, half updates */
  enum
  {
    NK = sizeof kl / sizeof *kl,
    NH = sizeof hs / sizeof *hs
  };
  static double own[8][NH], own_low[8][NH], rival[8][NH], best[8][NH][NK];
  const int     wide = g_check ? 24 : 46, fine = g_check ? 21 : 41;
  for (size_t i = 0; i < nb; i++)
    {
      const double b3         = bnts[i] * bnts[i] * bnts[i];
      double       ba[NH][NK] = { { 0 } }, bb[NH][NK] = { { 0 } };
      /* today's shape first, then the wide grid, then a fine one round it */
      for (int s = -1; s < wide * wide + fine * fine; s++)
        {
          double a = 2.0, b = 2.0, g[3];
          if (s >= wide * wide)
            {
              const int k = s - wide * wide;
              a = 2.0 * pow (1.25, 2.0 * (k / fine) / (fine - 1) - 1.0);
              b = 2.0 * pow (1.25, 2.0 * (k % fine) / (fine - 1) - 1.0);
            }
          else if (s >= 0)
            {
              a = 0.9 * pow (12.0 / 0.9, (double)(s / wide) / (wide - 1));
              b = 0.7 * pow (12.0 / 0.7, (double)(s % wide) / (wide - 1));
            }
          if (a * b <= 1.02 || !shape (a, b, bnts[i], g))
            continue;
          const double k  = g[2] / b3;
          double       lo = 0.0, hi = INFINITY;
          for (int h = 0, q = 0; h <= 4; h++)
            {
              const dp_state_filter_margins_t m
                  = dp_state_filter_loop_margins (3, g[0], g[1], g[2],
                                                  0.5 * h);
              if (isnan (m.gain_low) || m.gain_high < 2.0)
                break;
              lo = fmax (lo, m.gain_low);
              hi = fmin (hi, m.gain_high);
              if (h != hs[q])
                continue;
              if (s < 0)
                {
                  own[i][q]     = k;
                  own_low[i][q] = lo;
                }
              else
                {
                  if (lo <= own_low[i][q])
                    rival[i][q] = fmax (rival[i][q], k);
                  for (int j = 0; j < NK; j++)
                    if (lo <= kl[j] && k > best[i][q][j])
                      {
                        best[i][q][j] = k;
                        ba[q][j]      = a;
                        bb[q][j]      = b;
                      }
                }
              q++;
            }
        }
      for (int q = 0; q < NH; q++)
        for (int j = 0; j < NK; j++)
          if (best[i][q][j] > 0.0)
            printf ("%.4g,%.1f,%.3f,%.3f,%.2f,%.2f\n", bnts[i], 0.5 * hs[q],
                    kl[j], best[i][q][j], ba[q][j], bb[q][j]);
    }
  block ("4b. The filter's own shape against that: its lower edge, its "
         "acceleration gain, and\n   the largest any shape has with as low an "
         "edge. nan: its upper edge is under 2.",
         "own", "bnt,delay_max,k_low,accel_gain,rival,rival_pct");
  double worst = -100.0;
  int    held  = 0;
  for (size_t i = 0; i < nb; i++)
    for (int q = 0; q < NH; q++)
      {
        const int    in  = own[i][q] > 0.0;
        const double pct = 100.0 * (rival[i][q] / own[i][q] - 1.0);
        printf ("%.4g,%.1f,%.3f,%.3f,%.3f,%.2f\n", bnts[i], 0.5 * hs[q],
                in ? own_low[i][q] : NAN, in ? own[i][q] : NAN,
                in ? rival[i][q] : NAN, in ? pct : NAN);
        if (in)
          {
            worst = fmax (worst, pct);
            held++;
            /* Control: a frontier that costs nothing would show nothing. */
            DP_CHECK (best[i][q][0] > 1.1 * best[i][q][5]);
          }
      }
  /* no shape with as low an edge is 5 % better in steady error */
  DP_CHECK (held >= 24 && worst < 5.0);
  /* the closed form the solves use is the library's bandwidth */
  DP_CHECK_NEAR (
      bn3 (0.2, 0.02, 0.001)
          / dp_state_filter_loop_bandwidth (3, 0.2, 0.02, 0.001, 0.0, 1.0),
      1.0, 1e-12);

  /* 5 ── A leak on the rate ─────────────────────────────────────────────── */
  block ("5. The filter with a leak on its rate, at bn*t 0.01 and a delay of "
         "1. The leak is\n   in units of the loop's own w0*t; ramp is the "
         "steady error on a frequency ramp,\n   over the second-order loop's "
         "at the same bandwidth.",
         "leak", "leak,k_low,bn,ramp");
  {
    dp_state_filter_state_t sf;
    dp_state_filter_init (&sf, 0.01, 1.0);
    const double th      = cbrt (sf.kr);
    const double lk[]    = { 0.0, 0.1, 0.25, 0.5, 0.65, 0.8, 1.0 };
    double       edge[8] = { 0 };
    for (size_t i = 0; i < sizeof lk / sizeof *lk; i++)
      {
        lin_t  l;
        double lo = 0.0, hi = 0.0, bn = 0.0;
        lin_filter (&l, sf.kp, sf.ki, sf.kr, lk[i] * th, 1, 1);
        DP_REQUIRE (lin_edges (&l, &lo, &hi));
        DP_REQUIRE (lin_run (&l, 1.0, &bn));
        edge[i] = lo;
        dp_loop_filter_state_t lf;
        memset (&lf, 0, sizeof lf);
        dp_loop_filter_init (&lf, bn, 0.707, 1.0);
        /* type 2 with a slow pole: the ramp's error is one over the gain of
           the double integral, ki + kr / leak */
        const double e
            = lk[i] > 0.0 ? 1.0 / (sf.ki + sf.kr / (lk[i] * th)) : 0.0;
        printf ("%.2f,%.3f,%.3f,%.3f\n", lk[i], lo, bn / 0.01, e * lf.ki);
      }
    /* The continuous loop loses its lower edge at a leak of 1/sqrt(2). */
    DP_CHECK (edge[0] > 0.25 && edge[4] > 0.01 && edge[5] < 0.0011);
  }

  /* 6 ── Both orders over the domain ────────────────────────────────────── */
  block ("6. The margins of the second-order loop (damping 0.707) and of the "
         "third, and the\n   bandwidth each delivers over the one asked for.",
         "margins", "order,bnt,delay,k_low,k_high,phase_deg,delay_margin,bn");
  for (int ord = 2; ord <= 3; ord++)
    for (size_t i = 0; i < nb && bnts[i] <= DP_STATE_FILTER_BNT_MAX; i++)
      for (int h = 0; h <= 4; h++)
        {
          dp_state_filter_state_t sf;
          dp_loop_filter_state_t  lf;
          memset (&lf, 0, sizeof lf);
          dp_loop_filter_init (&lf, bnts[i], 0.707, 1.0);
          dp_state_filter_init (&sf, bnts[i], 1.0);
          const double                    kp = ord == 2 ? lf.kp : sf.kp;
          const double                    ki = ord == 2 ? lf.ki : sf.ki;
          const double                    kr = ord == 2 ? 0.0 : sf.kr;
          const dp_state_filter_margins_t m
              = dp_state_filter_loop_margins (ord, kp, ki, kr, 0.5 * h);
          printf (
              "%d,%.4g,%.1f,%.4f,%.2f,%.1f,%.2f,%.3f\n", ord, bnts[i], 0.5 * h,
              m.gain_low, m.gain_high, m.phase_deg, m.delay,
              dp_state_filter_loop_bandwidth (ord, kp, ki, kr, 0.5 * h, 1.0)
                  / bnts[i]);
          DP_CHECK (ord == 2 ? m.gain_low == 0.0 : m.gain_low > 0.23);
        }

  DP_TEST_EMIT_END ("state_filter_design");
  return 0;
}
