/**
 * @file constellation.h
 * @brief Real orbits over one station: who is up when, with what leftover
 *        Doppler, level and code phase (docs/design/pool-constellation-
 *        scene.md).
 *
 * It reads two small tables that scripts/starlink_orbits.py makes from public
 * element sets: the reduced orbits of one random subset of satellites, and
 * the timing error of a public prediction as signed quantiles at two ages.
 * Everything else is drawn from a seed.
 *
 * A pass is a dp_pass_t. The link is steered with a prediction whose error is
 * one time per satellite and pass, so what is left is f(t) - f(t - dt), and
 * the code moves with it: one timebase drives both (async-dsss-receiver.md
 * section 1.6). Where the code starts is random.
 */
#ifndef DP_VALIDATION_CONSTELLATION_H
#define DP_VALIDATION_CONSTELLATION_H

#include "doppler/ccsds/ccsds_415.h"
#include "doppler/dp_parallel.h"
#include "dp_pass_test.h"
#include "dp_rng_test.h"
#include "dp_s415_test.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define CN_DAY_S 86400.0
/** The clock starts this long before time 0, so that every pass under way
 *  there has its rise. No pass at these altitudes lasts a tenth of it. */
#define CN_LEAD_S 7200.0
/** The prediction ages the timing table has. */
#define CN_AGES 2
/** The share of a half turn that two searches overlap by, each side. */
#define CN_OVER 0.05

/** One satellite: a circular orbit at the table's reference time, over a
 *  station at longitude 0, and how fast its node and its argument move. */
typedef struct
{
  int    id;
  double alt_km, incl_deg, node_deg, arg_deg; /* at time 0 */
  double node_rate, arg_rate;                 /* degrees a day */
} cn_orbit_t;

typedef struct
{
  cn_orbit_t *orbit;
  int         n;
  double      age_d[CN_AGES];
  double     *pct, *err[CN_AGES]; /* the timing error's quantiles, s */
  int         n_err;
} cn_tables_t;

/** One pass. Times are from the reference time, s. */
typedef struct
{
  dp_pass_t p;
  double    t0; /* the time dp_pass_t counts from */
  double    rise, set;
  int       sat;
  double    dt;      /* the prediction's timing error, s */
  double    chip0;   /* its code phase at its rise, against one common clock */
  int       outside; /* its residual leaves DP_CCSDS_415_SPAN_HZ */
} cn_pass_t;

/* The next line that is not a comment, 0 at the end. */
static inline int
cn_line (FILE *f, char *s, size_t n)
{
  while (fgets (s, (int)n, f))
    if (s[0] != '#')
      return 1;
  return 0;
}

/** Read both tables; 0 when either is missing or malformed. */
static inline int
cn_load (cn_tables_t *c, const char *orbits, const char *timing)
{
  char  s[512];
  FILE *f = fopen (orbits, "r");
  memset (c, 0, sizeof *c);
  if (!f)
    return 0;
  int ok = cn_line (f, s, sizeof s); /* the column names */
  while (ok && cn_line (f, s, sizeof s))
    {
      cn_orbit_t o;
      c->orbit = dp_xrealloc (c->orbit, ((size_t)c->n + 1) * sizeof o);
      ok       = sscanf (s, "%d,%lf,%lf,%lf,%lf,%lf,%lf", &o.id, &o.alt_km,
                         &o.incl_deg, &o.node_deg, &o.arg_deg, &o.node_rate,
                         &o.arg_rate)
                 == 7;
      c->orbit[c->n++] = o;
    }
  fclose (f);
  f = fopen (timing, "r");
  if (!f)
    return 0;
  ok = ok && cn_line (f, s, sizeof s)
       && sscanf (s, "percent,at_%lf_d,at_%lf_d", &c->age_d[0], &c->age_d[1])
              == 2;
  while (ok && cn_line (f, s, sizeof s))
    {
      const size_t n = (size_t)c->n_err + 1;
      c->pct         = dp_xrealloc (c->pct, n * sizeof *c->pct);
      for (int a = 0; a < CN_AGES; a++)
        c->err[a] = dp_xrealloc (c->err[a], n * sizeof **c->err);
      ok = sscanf (s, "%lf,%lf,%lf", &c->pct[n - 1], &c->err[0][n - 1],
                   &c->err[1][n - 1])
           == 3;
      c->n_err++;
    }
  fclose (f);
  return ok && c->n > 1 && c->n_err > 1 && c->pct[0] == 0.0
         && c->pct[c->n_err - 1] == 100.0;
}

static inline void
cn_free (cn_tables_t *c)
{
  free (c->orbit);
  free (c->pct);
  for (int a = 0; a < CN_AGES; a++)
    free (c->err[a]);
}

/** The timing error at quantile @p u, in [0, 1), of the table's age @p a:
 *  how far ahead of the satellite the prediction runs, s. */
static inline double
cn_error (const cn_tables_t *c, int a, double u)
{
  int k = 1;
  while (k < c->n_err - 1 && c->pct[k] <= 100.0 * u)
    k++;
  const double w = (100.0 * u - c->pct[k - 1]) / (c->pct[k] - c->pct[k - 1]);
  return c->err[a][k - 1] + w * (c->err[a][k] - c->err[a][k - 1]);
}

/** Satellite @p o over a station at @p lat_deg, with @p p's time 0 at
 *  @p t0. dp_pass_find() is left to the caller. */
static inline void
cn_place (const cn_orbit_t *o, double lat_deg, double t0, dp_pass_t *p)
{
  const double day = t0 / CN_DAY_S;
  memset (p, 0, sizeof *p);
  p->alt_km   = o->alt_km;
  p->incl_deg = o->incl_deg;
  p->lat_deg  = lat_deg;
  p->raan_deg = fmod (o->node_deg + o->node_rate * day
                          - DP_PASS_OMEGA_E * t0 * 180.0 / M_PI,
                      360.0);
  p->u0_deg   = fmod (o->arg_deg + o->arg_rate * day, 360.0);
  p->mask_deg = DP_S415_PASS_MASK_DEG;
  p->omega_e  = DP_PASS_OMEGA_E;
  p->rs       = DP_PASS_RE_KM + o->alt_km;
  p->w        = sqrt (DP_PASS_MU / (p->rs * p->rs * p->rs));
}

/** Append satellite @p i's passes that rise before @p end to @p e, which has
 *  @p n of @p cap. dp_pass_find() searches a turn about its time 0, so with
 *  that in the middle of every half turn in order it finds each visible peak.
 *  The half turns are the table's and a pass turns at its altitude's own rate,
 *  so a peak near where two meet can look to be in neither or in both: each is
 *  searched CN_OVER past its ends, and a pass found again is dropped. The last
 *  search is past @p end, for a pass that rises before it and peaks after. */
static inline void
cn_passes_of (const cn_tables_t *c, int i, double lat_deg, double end,
              cn_pass_t **e, size_t *n, size_t *cap)
{
  const cn_orbit_t *o    = &c->orbit[i];
  const double      half = 180.0 / o->arg_rate * CN_DAY_S;
  for (double k = floor (-CN_LEAD_S / half); (k - 1.0) * half < end; k++)
    {
      cn_pass_t q = { .t0 = (k + 0.5) * half, .sat = i };
      cn_place (o, lat_deg, q.t0, &q.p);
      if (!dp_pass_find (&q.p) || fabs (q.p.peak_s) > (0.5 + CN_OVER) * half)
        continue;
      q.rise = q.t0 + q.p.rise_s;
      q.set  = q.t0 + q.p.set_s;
      if (q.rise < -CN_LEAD_S || q.rise >= end || q.set <= 0.0)
        continue;
      if (*n && q.rise < (*e)[*n - 1].set)
        continue;
      if (*n == *cap)
        {
          *cap = *cap ? 2 * *cap : 1024;
          *e   = dp_xrealloc (*e, *cap * sizeof q);
        }
      (*e)[(*n)++] = q;
    }
}

typedef struct
{
  const cn_tables_t *c;
  double             lat_deg, end;
  cn_pass_t        **by; /* each satellite's own */
  size_t            *n_by;
} cn_find_t;

static inline void
cn_find_one (size_t i, void *ctx)
{
  cn_find_t *f   = (cn_find_t *)ctx;
  size_t     cap = 0;
  cn_passes_of (f->c, (int)i, f->lat_deg, f->end, &f->by[i], &f->n_by[i],
                &cap);
}

static inline int
cn_by_rise (const void *a, const void *b)
{
  const double x = ((const cn_pass_t *)a)->rise;
  const double y = ((const cn_pass_t *)b)->rise;
  return (x > y) - (x < y);
}

/** Every pass over a station at @p lat_deg that is up after time 0 and rises
 *  before @p end, in order of rise; free() it. A pass's place in the order is
 *  its number for cn_draw(), and a later @p end changes none before it. */
static inline cn_pass_t *
cn_passes (const cn_tables_t *c, double lat_deg, double end, size_t *n,
           int threads)
{
  cn_find_t f = { .c = c, .lat_deg = lat_deg, .end = end };
  f.by        = dp_xcalloc ((size_t)c->n, sizeof *f.by);
  f.n_by      = dp_xcalloc ((size_t)c->n, sizeof *f.n_by);
  dp_parallel_for ((size_t)c->n, cn_find_one, &f, threads);
  *n = 0;
  for (int i = 0; i < c->n; i++)
    *n += f.n_by[i];
  cn_pass_t *e  = dp_xmallocn (*n + 1, sizeof *e);
  size_t     at = 0;
  for (int i = 0; i < c->n; i++)
    {
      if (f.n_by[i])
        memcpy (e + at, f.by[i], f.n_by[i] * sizeof *e);
      at += f.n_by[i];
      free (f.by[i]);
    }
  free (f.by);
  free (f.n_by);
  qsort (e, *n, sizeof *e, cn_by_rise);
  return e;
}

/** The slant range of a pass at time @p t, km. */
static inline double
cn_range (const cn_pass_t *e, double t)
{
  return dp_pass_range (&e->p, t - e->t0);
}

/** The leftover Doppler at @p t, Hz. */
static inline double
cn_f (const cn_pass_t *e, double fc, double t)
{
  return dp_pass_f (&e->p, fc, t - e->t0)
         - dp_pass_f (&e->p, fc, t - e->t0 - e->dt);
}

/** Its code phase at @p t against the common clock, chips: where it started,
 *  and the leftover Doppler's integral, which is the range the steering left
 *  out. */
static inline double
cn_chips (const cn_pass_t *e, double fc, double t)
{
  const double km = (cn_range (e, t) - cn_range (e, t - e->dt))
                    - (cn_range (e, e->rise) - cn_range (e, e->rise - e->dt));
  return e->chip0 - km / DP_PASS_C_KMS * dp_ccsds_415_chip_rate (fc);
}

/** Its level against one transmitter power for all, dB, 0 at @p ref_km. */
static inline double
cn_level (const cn_pass_t *e, double ref_km, double t)
{
  return 20.0 * log10 (ref_km / cn_range (e, t));
}

/** What cn_level()'s 0 dB is: the range at the mask from the table's highest
 *  orbit, km, so no satellite is ever under it and a lower one starts a
 *  little over. */
static inline double
cn_ref_km (const cn_tables_t *c)
{
  const double e = DP_S415_PASS_MASK_DEG * M_PI / 180.0;
  double       h = 0.0;
  for (int i = 0; i < c->n; i++)
    h = fmax (h, c->orbit[i].alt_km);
  const double rs = DP_PASS_RE_KM + h, s = DP_PASS_RE_KM * sin (e);
  return sqrt (s * s + rs * rs - DP_PASS_RE_KM * DP_PASS_RE_KM) - s;
}

/** Where a pass is in the station's sky at @p t: azimuth from north through
 *  east, 0 to 360, and elevation, degrees. */
static inline void
cn_look (const cn_pass_t *e, double t, double *az_deg, double *el_deg)
{
  const double     R = M_PI / 180.0, x = t - e->t0;
  const dp_pass_t *p = &e->p;
  const double     u = p->u0_deg * R + p->w * x, i = p->incl_deg * R;
  /* the node's longitude from the station, which turns with the Earth */
  const double n = p->raan_deg * R - p->omega_e * x, la = p->lat_deg * R;
  const double q[3]
      = { cos (n) * cos (u) - sin (n) * sin (u) * cos (i),
          sin (n) * cos (u) + cos (n) * sin (u) * cos (i), sin (u) * sin (i) };
  const double up    = p->rs * (q[0] * cos (la) + q[2] * sin (la));
  const double north = p->rs * (q[2] * cos (la) - q[0] * sin (la));
  const double east  = p->rs * q[1];
  *az_deg            = fmod (atan2 (east, north) / R + 360.0, 360.0);
  *el_deg            = atan2 (up - DP_PASS_RE_KM, hypot (north, east)) / R;
}

/** Give pass @p e the timing error @p dt and mark whether that takes its
 *  leftover Doppler outside the specification. */
static inline void
cn_steer (cn_pass_t *e, double fc, double dt)
{
  double most = 0.0;
  e->dt       = dt;
  for (double t = e->rise; t <= e->set; t += 2.0)
    most = fmax (most, fabs (cn_f (e, fc, t)));
  e->outside = most > DP_CCSDS_415_SPAN_HZ;
}

/** The fields cn_draw() takes from a pass's stream. */
enum
{
  CN_DRAW_CODE,
  CN_DRAW_ERROR,
  CN_DRAW_START /* a run's, not a pass's */
};

/** Draw @p e's code phase, and its error at age @p a, or +-@p fixed_s where
 *  that is above 0. @p i is the pass's number and @p draw the repeat. */
static inline void
cn_draw (cn_pass_t *e, const cn_tables_t *c, double fc, int a, double fixed_s,
         uint32_t seed, uint32_t draw, size_t i)
{
  const double u
      = dp_wfm_draw_range (seed, draw, 0, 0, i, CN_DRAW_ERROR, 0.0, 1.0);
  e->chip0 = dp_wfm_draw_range (seed, draw, 0, 0, i, CN_DRAW_CODE, 0.0,
                                (double)DP_CCSDS_415_SF);
  /* a prediction that runs ahead gives the Doppler of a later time */
  cn_steer (e, fc,
            fixed_s > 0.0 ? (u < 0.5 ? -fixed_s : fixed_s)
                          : -cn_error (c, a, u));
}

/** A start drawn evenly over @p days, on a whole second: the first draw of
 *  @p seed, whatever is up then. */
static inline double
cn_start (uint32_t seed, double days)
{
  return floor (dp_wfm_draw_range (seed, 0u, 0, 0, 0, CN_DRAW_START, 0.0,
                                   days * CN_DAY_S));
}

/** The mean number up without finding a pass: a satellite's argument and its
   node's longitude from the station are both uniform over a long time, so it
   is the longitude the visible cap spans at each latitude, averaged over the
   orbit. */
static inline double
cn_mean_up (const cn_tables_t *c, double lat_deg)
{
  const double R = M_PI / 180.0, em = DP_S415_PASS_MASK_DEG * R;
  const int    n   = 2000;
  double       sum = 0.0;
  for (int i = 0; i < c->n; i++)
    {
      const cn_orbit_t *o  = &c->orbit[i];
      const double      rs = DP_PASS_RE_KM + o->alt_km;
      const double      g  = acos (DP_PASS_RE_KM * cos (em) / rs) - em;
      for (int j = 0; j < n; j++)
        {
          const double s
              = sin (o->incl_deg * R) * sin (2.0 * M_PI * (j + 0.5) / n);
          const double x = (cos (g) - s * sin (lat_deg * R))
                           / (sqrt (1.0 - s * s) * cos (lat_deg * R));
          sum += x >= 1.0 ? 0.0 : x <= -1.0 ? 1.0 : acos (x) / M_PI;
        }
    }
  return sum / n;
}

/** A whole second of @p days with exactly @p want satellites up: the first
 *  draw of @p seed, each such second as likely and nothing else about them
 *  asked. @p share is the part of all seconds they are; NAN when there is
 *  none. */
static inline double
cn_start_up (const cn_tables_t *c, double lat_deg, uint32_t seed, double days,
             int want, int threads, double *share)
{
  const size_t n = (size_t)(days * CN_DAY_S);
  size_t       m;
  cn_pass_t   *e  = cn_passes (c, lat_deg, (double)n, &m, threads);
  int         *up = dp_xcalloc (n + 1, sizeof *up); /* the steps, then sums */
  size_t       k = 0, at = 0;
  for (size_t i = 0; i < m; i++)
    {
      const double a = fmax (0.0, ceil (e[i].rise));
      const double b = floor (e[i].set) + 1.0;
      if (a < (double)n)
        up[(size_t)a]++;
      if (a < (double)n && b < (double)n)
        up[(size_t)b]--;
    }
  for (size_t j = 1; j < n; j++)
    up[j] += up[j - 1];
  for (size_t j = 0; j < n; j++)
    k += up[j] == want;
  /* cn_start()'s draw, over those seconds alone */
  size_t left = (size_t)cn_start (seed, (double)k / CN_DAY_S);
  while (k && (up[at] != want || left--))
    at++;
  *share = (double)k / (double)n;
  free (up);
  free (e);
  return k ? (double)at : NAN;
}

#endif /* DP_VALIDATION_CONSTELLATION_H */
