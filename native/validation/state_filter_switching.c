/**
 * @file state_filter_switching.c
 * @brief The third-order loop while its gain and its delay change, and
 *        through coasts: what can be proved of it.
 *
 * The gain edges of dp_state_filter_margins() are a loop's whose gain and
 * delay stand still. A detector's gain moves with the signal, a delay with
 * whatever window it picked, and a loop that is stable at each of two
 * settings can still run away switching between them. What rules that out is
 * one quadratic function V = x' P x of the loop's state that falls at every
 * update, whichever setting the update has.
 *
 * The loop's matrix is linear in the gain K, and at a fractional delay it is
 * the interpolation of the two whole ones (dp_state_filter_bandwidth()'s
 * model). So a V that falls at the least and the largest gain, at each whole
 * delay, falls at every gain and delay between, changing at every update in
 * any way. Those corners are all that is checked.
 *
 *   range   the least gain such a V exists for, up to a largest gain, for the
 *           delays 0 to delay_max; beside it the edge of a gain that stands
 *           still
 *   cycle   a coast of a given length, then tracking: how long the tracking
 *           must last for the error left to be no larger than the one the
 *           coast began with, whatever the gain and the delay do meanwhile;
 *           beside it the length from which every longer one makes the cycle
 *           die out while the gain and the delay stand still
 *
 * P is searched for by the ellipsoid method and then verified on its own:
 * P and each corner's P - A' P A are factored by Cholesky, and every pivot
 * has to clear the rounding of the factoring. The search proves nothing and
 * the verification needs nothing from it.
 *
 * It says nothing of a detector past its linear range: a slip, a pull-in, a
 * false lock.
 *
 * Usage:
 *   state_filter_switching                  the tables
 *   state_filter_switching --check          fewer cells, asserted (CI)
 *   state_filter_switching --check --emit   the same, stdout the tables alone
 */
#include "doppler/state_filter/state_filter_core.h"
#include "dp_test.h"
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/** The largest delay, whole updates, and the state: the error now and at each
 *  delay, the frequency, the rate. */
#define D_MAX 3
#define N_MAX (D_MAX + 3)
#define M_MAX (N_MAX * (N_MAX + 1) / 2)
#define V_MAX (2 * (D_MAX + 1))

typedef double mat_t[N_MAX][N_MAX];

/** A loop's corners, in a state scaled so that a loop time is one unit. */
typedef struct
{
  int    n, nv;
  double bnt;
  mat_t  a[V_MAX]; /* tracking, one a corner       */
  mat_t  h[V_MAX]; /* tracking with the rate held  */
  mat_t  open;     /* no detector: a coasted update */
} corners_t;

/** The filter of @p sf closed at gain @p k on the error @p d updates old:
 *  what dp_state_filter_step() does, as a matrix. @p held is step_held(). */
static void
loop_matrix (const dp_state_filter_state_t *sf, double bnt, int dmax, double k,
             int d, int held, mat_t a)
{
  const int n = dmax + 3, f = dmax + 1, r = dmax + 2;
  memset (a, 0, sizeof (mat_t));
  a[0][0] = 1.0;
  for (int i = 1; i <= dmax; i++)
    a[i][i - 1] = 1.0;
  a[r][r] = a[f][f] = a[f][r] = 1.0;
  a[0][f] = a[0][r] = -1.0;
  const double kr   = held ? 0.0 : sf->kr;
  a[r][d] += k * kr;
  a[f][d] += k * (kr + sf->ki);
  a[0][d] -= k * (kr + sf->ki + sf->kp);
  /* frequency in bn, rate in bn^2 */
  const double s[2] = { 1.0 / bnt, 1.0 / (bnt * bnt) };
  for (int i = 0; i < n; i++)
    for (int q = 0; q < 2; q++)
      {
        a[f + q][i] *= s[q];
        a[i][f + q] /= s[q];
      }
}

static void
corners_init (corners_t *c, double bnt, int dmin, int dmax, double klo,
              double khi)
{
  dp_state_filter_state_t sf;
  dp_state_filter_init (&sf, bnt, 1.0);
  memset (c, 0, sizeof *c);
  c->n   = dmax + 3;
  c->bnt = bnt;
  for (int d = dmin; d <= dmax; d++)
    for (int q = 0; q < 2; q++)
      {
        loop_matrix (&sf, bnt, dmax, q ? khi : klo, d, 0, c->a[c->nv]);
        loop_matrix (&sf, bnt, dmax, q ? khi : klo, d, 1, c->h[c->nv]);
        c->nv++;
      }
  loop_matrix (&sf, bnt, dmax, 0.0, 0, 0, c->open);
}

/** s = g P - A' P A. */
static void
fall (const mat_t p, const mat_t a, double g, int n, mat_t s)
{
  mat_t t;
  for (int i = 0; i < n; i++)
    for (int j = 0; j < n; j++)
      {
        t[i][j] = 0.0;
        for (int k = 0; k < n; k++)
          t[i][j] += p[i][k] * a[k][j];
      }
  for (int i = 0; i < n; i++)
    for (int j = i; j < n; j++)
      {
        double x = g * p[i][j];
        for (int k = 0; k < n; k++)
          x -= a[k][i] * t[k][j];
        s[i][j] = s[j][i] = x;
      }
}

/** Whether every pivot of @p s is over @p eps; if one is not, the direction
 *  @p u in which it is not. */
static int
positive (const mat_t s, int n, double eps, double u[N_MAX])
{
  mat_t l = { { 0 } };
  for (int j = 0; j < n; j++)
    {
      double d = s[j][j];
      for (int k = 0; k < j; k++)
        d -= l[j][k] * l[j][k];
      if (!(d > eps))
        {
          if (u)
            { /* L' u = e_j: then u' S u is this pivot */
              memset (u, 0, N_MAX * sizeof *u);
              u[j] = 1.0;
              for (int i = j - 1; i >= 0; i--)
                {
                  double x = -l[j][i];
                  for (int k = i + 1; k < j; k++)
                    x -= l[k][i] * u[k];
                  u[i] = x / l[i][i];
                }
            }
          return 0;
        }
      l[j][j] = sqrt (d);
      for (int i = j + 1; i < n; i++)
        {
          double x = s[i][j];
          for (int k = 0; k < j; k++)
            x -= l[i][k] * l[j][k];
          l[i][j] = x / l[j][j];
        }
    }
  return 1;
}

/** The verification, which needs only P: V falls at every corner to @p g of
 *  itself or less. The pivots clear the rounding of forming and factoring an
 *  n by n matrix of these magnitudes, taken as 64 n^2 times one rounding of
 *  the largest product. */
static int
verified (const corners_t *c, const mat_t p, double g)
{
  double big = 0.0, am = 1.0;
  for (int i = 0; i < c->n; i++)
    for (int j = 0; j < c->n; j++)
      {
        big = fmax (big, fabs (p[i][j]));
        for (int v = 0; v < c->nv; v++)
          am = fmax (am, fabs (c->a[v][i][j]));
      }
  const double eps = 64.0 * c->n * c->n * DBL_EPSILON * big * am * am;
  if (!positive (p, c->n, eps, NULL))
    return 0;
  for (int v = 0; v < c->nv; v++)
    {
      mat_t s;
      fall (p, c->a[v], g, c->n, s);
      if (!positive (s, c->n, eps, NULL))
        return 0;
    }
  return 1;
}

/** A P with V falling to @p g of itself at every corner, by the ellipsoid
 *  method from the unit ball; 0 when none turns up. */
static int
search (const corners_t *c, double g, mat_t p)
{
  enum
  {
    ITER = 60000
  };
  const int     n = c->n, m = n * (n + 1) / 2;
  static double e[M_MAX][M_MAX];
  double        x[M_MAX] = { 0 };
  memset (e, 0, sizeof e);
  for (int i = 0; i < m; i++)
    e[i][i] = 1.0;
  int last = 0; /* the constraint that failed is looked at first */
  for (int it = 0; it < ITER; it++)
    {
      for (int i = 0, q = 0; i < n; i++)
        for (int j = i; j < n; j++, q++)
          p[i][j] = p[j][i] = x[q];
      double u[N_MAX], w[N_MAX] = { 0 };
      int    bad = -1;
      for (int q = 0; q <= c->nv && bad < 0; q++)
        {
          const int v = (last + q) % (c->nv + 1);
          mat_t     s;
          if (v == c->nv)
            memcpy (s, p, sizeof s);
          else
            fall (p, c->a[v], g, n, s);
          if (!positive (s, n, v == c->nv ? 1e-7 : 1e-7 * c->bnt, u))
            bad = v;
        }
      if (bad < 0)
        return verified (c, p, g);
      last = bad;
      /* the constraint's value along u, as a function of x: its gradient */
      double y[M_MAX];
      if (bad < c->nv)
        for (int i = 0; i < n; i++)
          for (int k = 0; k < n; k++)
            w[i] += c->a[bad][i][k] * u[k];
      for (int i = 0, q = 0; i < n; i++)
        for (int j = i; j < n; j++, q++)
          y[q] = (i == j ? 1.0 : 2.0)
                 * (bad < c->nv ? g * u[i] * u[j] - w[i] * w[j] : u[i] * u[j]);
      double b[M_MAX], yy = 0.0;
      for (int i = 0; i < m; i++)
        {
          b[i] = 0.0;
          for (int j = 0; j < m; j++)
            b[i] += e[i][j] * y[j];
        }
      for (int i = 0; i < m; i++)
        yy += y[i] * b[i];
      if (!(yy > 0.0))
        return 0;
      const double nr = 1.0 / sqrt (yy), dm = m;
      for (int i = 0; i < m; i++)
        b[i] *= nr;
      for (int i = 0; i < m; i++)
        x[i] += b[i] / (dm + 1.0);
      const double k1 = dm * dm / (dm * dm - 1.0), k2 = 2.0 / (dm + 1.0);
      for (int i = 0; i < m; i++)
        for (int j = 0; j < m; j++)
          e[i][j] = k1 * (e[i][j] - k2 * b[i] * b[j]);
    }
  return 0;
}

/** Whether V falls between the corners too: at gains inside the range and at
 *  whole and half delays, each loop's matrix built here and not taken from
 *  the corners, so that a corner left out shows. */
static int
inside (double bnt, int dmin, int dmax, double klo, double khi, const mat_t p)
{
  dp_state_filter_state_t sf;
  const int               n = dmax + 3;
  dp_state_filter_init (&sf, bnt, 1.0);
  for (int q = 0; q <= 4; q++)
    for (int h = 2 * dmin; h <= 2 * dmax; h++)
      {
        const double k = klo + (khi - klo) * 0.25 * q;
        mat_t        a, b, s;
        loop_matrix (&sf, bnt, dmax, k, h / 2, 0, a);
        loop_matrix (&sf, bnt, dmax, k, (h + 1) / 2, 0, b);
        for (int i = 0; i < n; i++)
          for (int j = 0; j < n; j++)
            a[i][j] = 0.5 * (a[i][j] + b[i][j]);
        fall (p, a, 1.0, n, s);
        if (!positive (s, n, 0.0, NULL))
          return 0;
      }
  return 1;
}

/** The least gain a V exists for with the gain up to @p khi and every delay
 *  from @p dmin to @p dmax, to 0.005; NAN if there is none at @p khi. */
static double
least_gain (double bnt, int dmin, int dmax, double khi)
{
  mat_t     ok;
  corners_t c;
  mat_t     p;
  double    lo = 0.2, hi = khi;
  corners_init (&c, bnt, dmin, dmax, khi, khi);
  if (!search (&c, 1.0, p))
    return NAN;
  memcpy (ok, p, sizeof ok);
  while (hi - lo > 0.005)
    {
      const double k = 0.5 * (lo + hi);
      corners_init (&c, bnt, dmin, dmax, k, khi);
      if (search (&c, 1.0, p))
        {
          hi = k;
          memcpy (ok, p, sizeof ok);
        }
      else
        lo = k;
    }
  DP_CHECK_MSG (inside (bnt, dmin, dmax, hi, khi, ok),
                "V falls between the corners as at them");
  return hi;
}

/* ── coast cycles ──────────────────────────────────────────────────────────
 */

/** The most V can grow by under @p a: the least g with g P - A' P A
 *  positive, to a part in a million. */
static double
growth (const mat_t p, const mat_t a, int n)
{
  double lo = 0.0, hi = 1.0;
  mat_t  s;
  for (;; hi *= 4.0)
    {
      fall (p, a, hi, n, s);
      if (positive (s, n, 0.0, NULL))
        break;
      lo = hi;
    }
  while (hi - lo > 1e-6 * hi)
    {
      const double g = 0.5 * (lo + hi);
      fall (p, a, g, n, s);
      if (positive (s, n, 0.0, NULL))
        hi = g;
      else
        lo = g;
    }
  return hi;
}

static void
mul (const mat_t a, const mat_t b, int n, mat_t o)
{
  mat_t t = { { 0 } };
  for (int i = 0; i < n; i++)
    for (int j = 0; j < n; j++)
      for (int k = 0; k < n; k++)
        t[i][j] += a[i][k] * b[k][j];
  memcpy (o, t, sizeof t);
}

static void
power (const mat_t a, long e, int n, mat_t o)
{
  mat_t s, r = { { 0 } };
  memcpy (s, a, sizeof s);
  for (int i = 0; i < n; i++)
    r[i][i] = 1.0;
  for (; e; e >>= 1)
    {
      if (e & 1)
        mul (s, r, n, r);
      mul (s, s, n, s);
    }
  memcpy (o, r, sizeof r);
}

/** Whether repeating @p a dies out. */
static int
dies (const mat_t a, int n)
{
  mat_t s;
  memcpy (s, a, sizeof s);
  for (int i = 0; i < 40; i++)
    {
      double big = 0.0;
      mul (s, s, n, s);
      for (int q = 0; q < n; q++)
        for (int j = 0; j < n; j++)
          big = fmax (big, fabs (s[q][j]));
      if (big < 1e-9)
        return 1;
      if (!(big < 1e40))
        return 0;
    }
  return 0;
}

/** The fastest fall every corner allows: the least @p g a P is found for. */
static double
best_fall (const corners_t *c, mat_t p)
{
  double lo = 1.0 - 8.0 * c->bnt, hi = 1.0;
  mat_t  q;
  if (!search (c, 1.0, p))
    return NAN;
  for (int i = 0; i < 9; i++)
    {
      const double g = 0.5 * (lo + hi);
      if (search (c, g, q))
        {
          hi = g;
          memcpy (p, q, sizeof q);
        }
      else
        lo = g;
    }
  return hi;
}

/** The tracking, in updates, from which every longer one makes a cycle with
 *  the coast @p o die out, at each of five fixed gains from @p klo to @p khi
 *  and each whole delay. Not one threshold: a cycle may die out, grow at
 *  some longer tracking and die out again, so this comes down from @p top,
 *  past which every length is proved to, to the longest that grows. */
static long
always_dies (double bnt, double klo, double khi, const mat_t o, long top)
{
  dp_state_filter_state_t sf;
  const int               n    = D_MAX + 3;
  long                    most = 0;
  dp_state_filter_init (&sf, bnt, 1.0);
  for (int d = 0; d <= D_MAX; d++)
    for (int q = 0; q <= 4; q++)
      {
        mat_t a, t;
        loop_matrix (&sf, bnt, D_MAX, klo + (khi - klo) * 0.25 * q, d, 0, a);
        for (long k = top; k > most; k--)
          {
            power (a, k, n, t);
            mul (t, o, n, t);
            if (!dies (t, n))
              most = k;
          }
      }
  return most + 1;
}

int
main (int argc, char **argv)
{
  int check = 0, emit = 0;
  for (int i = 1; i < argc; i++)
    {
      check |= strcmp (argv[i], "--check") == 0;
      emit |= strcmp (argv[i], "--emit") == 0;
    }
  if (emit)
    DP_SAY_TO (stderr);

  /* The matrix is the filter: the same errors in, the same phases out. */
  for (int held = 0; held < 2; held++)
    {
      dp_state_filter_state_t sf;
      memset (&sf, 0, sizeof sf);
      dp_state_filter_init (&sf, 0.03, 1.0);
      double worst = 0.0;
      mat_t  a;
      loop_matrix (&sf, 0.03, 2, 0.7, 2, held, a);
      double x[N_MAX] = { 0.1, 0.1, 0.1 }, e[3] = { 0.1, 0.1, 0.1 };
      for (int k = 0; k < 200; k++)
        {
          const double u = 0.7 * e[2];
          const double y = held ? dp_state_filter_step_held (&sf, u)
                                : dp_state_filter_step (&sf, u);
          e[2]           = e[1];
          e[1]           = e[0];
          e[0] -= y;
          double o[N_MAX] = { 0 };
          for (int i = 0; i < 5; i++)
            for (int j = 0; j < 5; j++)
              o[i] += a[i][j] * x[j];
          memcpy (x, o, sizeof x);
          worst = fmax (worst, fabs (x[0] - e[0]));
        }
      DP_CHECK (worst < 1e-12);
    }

  static const double bnts[] = { 0.01, 0.12, 0.001, 0.003, 0.03, 0.06 };
  static const double khis[] = { 1.2, 2.0 };
  dp_say ("range: the least gain at which the loop is proved stable, the gain "
          "changing at will up to k_high and the delay from 0 to delay_max; "
          "still is the edge of a gain and delay that do not move\n");
  printf ("# range\nbnt,delay_max,k_high,k_low,still\n");
  for (int i = 0; i < (check ? 2 : 6); i++)
    for (int d = 0; d <= D_MAX; d += check ? 2 : 1)
      for (int q = 0; q < 2; q++)
        {
          dp_state_filter_state_t sf;
          dp_state_filter_init (&sf, bnts[i], 1.0);
          double still = 0.0;
          for (int h = 0; h <= 2 * d; h++)
            still = fmax (still,
                          dp_state_filter_margins (&sf, 0.5 * h).gain_low);
          const double k = least_gain (bnts[i], 0, d, khis[q]);
          printf ("%.4g,%d,%.1f,%.3f,%.3f\n", bnts[i], d, khis[q], k, still);
          DP_CHECK (isnan (k) || k > still);
          if (bnts[i] <= 0.01)
            DP_CHECK (k < 0.41);
        }

  dp_say ("cycle: a coast of `coast` loop times, then tracking at any gain "
          "from k_low to 1.2 and any delay to 3 updates: the tracking after "
          "which the error is no larger than before the coast, in loop times; "
          "fixed is the tracking from which every longer one makes the cycle "
          "die out at a gain and delay that stand still; held adds the "
          "return's five loop times with the rate held\n");
  printf ("# cycle\nbnt,k_low,coast,track,held,fixed\n");
  static const double coast[] = { 1.0, 3.0, 10.0, 30.0 };
  static const double klow[]  = { 0.5, 0.8 };
  for (int i = 0; i < (check ? 1 : 3); i++)
    for (int q = 0; q < 2; q++)
      {
        static const double bc[] = { 0.01, 0.003, 0.03 };
        const double        b    = bc[i];
        corners_t           c;
        mat_t               p;
        corners_init (&c, b, 0, D_MAX, klow[q], 1.2);
        const double g = best_fall (&c, p);
        DP_REQUIRE (isfinite (g) && g < 1.0);
        double gh = 0.0;
        for (int v = 0; v < c.nv; v++)
          gh = fmax (gh, growth (p, c.h[v], c.n));
        for (int j = 0; j < 4; j++)
          {
            mat_t      o;
            const long nc = lround (coast[j] / b), nh = lround (5.0 / b);
            power (c.open, nc, c.n, o);
            const double lg    = log (growth (p, o, c.n));
            const double track = lg / -log (g) * b;
            const double held
                = (lg + (double)nh * log (fmax (gh, 1.0))) / -log (g) * b;
            const double fixed
                = b
                  * (double)always_dies (b, klow[q], 1.2, o,
                                         lround (track / b) + 1);
            printf ("%.4g,%.1f,%.0f,%.2f,%.2f,%.2f\n", b, klow[q], coast[j],
                    track, held, fixed);
            DP_CHECK (fixed < track);
            /* the documented cells, to one update */
            static const double cell[2][4] = { { 2.71, 8.34, 17.19, 28.39 },
                                               { 0.47, 4.75, 7.78, 13.21 } };
            if (i == 0)
              DP_CHECK_NEAR (fixed, cell[q][j], 0.011);
            /* the failing case: with no tracking the coasts add up */
            DP_CHECK (!dies (o, c.n));
          }
      }

  /* Why the tracking is looked for from the long end: after a coast of 3 loop
     times, at a gain of 0.8 and no delay, a cycle with 2.23 loop times of
     tracking dies out, one with 4 grows, and one with 4.8 dies out. */
  {
    static const long       len[3] = { 223, 400, 480 };
    dp_state_filter_state_t sf;
    mat_t                   a, o, t;
    dp_state_filter_init (&sf, 0.01, 1.0);
    loop_matrix (&sf, 0.01, D_MAX, 0.0, 0, 0, a);
    power (a, 300, D_MAX + 3, o);
    loop_matrix (&sf, 0.01, D_MAX, 0.8, 0, 0, a);
    for (int i = 0; i < 3; i++)
      {
        power (a, len[i], D_MAX + 3, t);
        mul (t, o, D_MAX + 3, t);
        DP_CHECK (dies (t, D_MAX + 3) == (i != 1));
      }
  }

  /* The failing case of the proof: past the still loop's edge there is none,
     and a P that is right for one loop is refused for another. */
  {
    corners_t c;
    mat_t     p;
    corners_init (&c, 0.01, 0, 2, 0.24, 1.2);
    DP_CHECK (!search (&c, 1.0, p));
    corners_init (&c, 0.01, 0, 2, 0.5, 1.2);
    DP_CHECK (search (&c, 1.0, p));
    corners_init (&c, 0.01, 0, 2, 0.24, 1.2);
    DP_CHECK (!verified (&c, p, 1.0));
  }
  DP_TEST_EMIT_END ("state_filter_switching");
}
