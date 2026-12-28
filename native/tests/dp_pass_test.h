/**
 * @file dp_pass_test.h
 * @brief A satellite pass over a ground station: its Doppler, as the track a
 *        scene of dp_air_test.h takes, and its limits.
 *
 * Nothing here belongs to one waveform. The carrier, altitude, inclination,
 * station latitude, elevation mask and steering are arguments; a use case's
 * numbers are its own fixture's (dp_s415_test.h has CCSDS 415.1-B-1's).
 *
 * Circular orbits over a spherical Earth, in two forms:
 *
 *   - dp_pass_geo_t, a pass by its altitude and maximum elevation, in closed
 *     form: the Earth still, or turning at its worst;
 *   - dp_pass_t, any orbit plane over any station on the turning Earth,
 *     which dp_pass_find() solves and dp_pass_draw() draws.
 *
 * test_dp_pass.c holds each to the other where they meet. Neither has an
 * oscillator error: an offset here is orbital Doppler and rotation only.
 *
 * A link is raw, the pass's own Doppler f(t), or steered, corrected with a
 * prediction tau old: f(t) - f(t - tau).
 */
#ifndef DP_PASS_TEST_H
#define DP_PASS_TEST_H

#include "doppler/clib_common.h"
#include "dp_air_test.h"
#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#define DP_PASS_RE_KM 6371.0
#define DP_PASS_MU 398600.4418
#define DP_PASS_C_KMS 299792.458
#define DP_PASS_OMEGA_E 7.2921e-5
#define DP_PASS_DT 0.02 /* s, a curve's and a track's step */
#define DP_PASS_TRIM 25
#define DP_PASS_BINS 15 /* |offset| bins of span_hz / DP_PASS_BINS Hz */

/** One pass's geometry about its peak: rs the orbit radius, km; w the rate
 *  the Earth-central angle turns at, rad/s; g0 that angle at the peak and gm
 *  at the mask; tmax the time from the peak to the mask, s; v the orbital
 *  speed, km/s. Filled by dp_pass_geometry(), the one place these are
 *  derived. */
typedef struct
{
  double rs, w, g0, gm, tmax, v;
} dp_pass_geo_t;

/** Fill @p g for a pass at altitude @p h_km with maximum elevation @p el_deg
 *  above a mask @p mask_deg. @p omega_e is 0 for a still Earth, or
 *  DP_PASS_OMEGA_E for the Earth turning at its worst: a westward equatorial
 *  orbit over an equatorial station, where the two angular rates add and the
 *  pass is this same curve with w faster (test_dp_pass.c holds it to
 *  dp_pass_find()'s). Returns 0 when the pass never clears the mask; g->v is
 *  set either way. */
static inline int
dp_pass_geometry (double h_km, double el_deg, double mask_deg, double omega_e,
                  dp_pass_geo_t *g)
{
  g->rs = DP_PASS_RE_KM + h_km;
  g->w  = sqrt (DP_PASS_MU / (g->rs * g->rs * g->rs));
  g->v  = g->rs * g->w;
  g->w += omega_e;
  const double e = el_deg * M_PI / 180.0, em = mask_deg * M_PI / 180.0;
  g->g0 = acos (DP_PASS_RE_KM * cos (e) / g->rs) - e;
  g->gm = acos (DP_PASS_RE_KM * cos (em) / g->rs) - em;
  if (g->g0 >= g->gm)
    return 0;
  g->tmax = acos (cos (g->gm) / cos (g->g0)) / g->w;
  return 1;
}

/* The pass's samples on the DP_PASS_DT grid, rise to set above the mask
   (before the derivative trim). */
static inline size_t
dp_pass_samples (const dp_pass_geo_t *g)
{
  return (size_t)(2.0 * g->tmax / DP_PASS_DT);
}

/* The slant range at time t from the peak, km: the law dp_pass_curve
   differentiates, the same expression in the same order. The curve is
   bit-identical to the inline form with gcc. With clang 21 under the
   validator's fast-math flags the contraction differs: 3.4M of 3.7M curve
   values move by at most 1.0e-7 absolute (3.2e-6 relative, worst in f''), and
   R_env is unchanged. That is a ULP-scale tolerance, not a defect. */
static inline double
dp_pass_range_at (const dp_pass_geo_t *g, double t)
{
  const double cg = cos (g->g0) * cos (g->w * t);
  return sqrt (DP_PASS_RE_KM * DP_PASS_RE_KM + g->rs * g->rs
               - 2.0 * DP_PASS_RE_KM * g->rs * cg);
}

/* The pass's Doppler at time t from the peak, Hz, at carrier fc: the range
   rate in closed form, the law dp_pass_curve() samples, the same
   expression in the same order so the curve is this, byte for byte
   (test_dp_s415_draw.c holds it). Defined at every t, above the mask or
   not, so a prediction t - tau before the rise needs no sampled curve. */
static inline double
dp_pass_f_at (const dp_pass_geo_t *g, double fc, double t)
{
  const double d = dp_pass_range_at (g, t);
  return -fc / DP_PASS_C_KMS * DP_PASS_RE_KM * g->rs * cos (g->g0) * g->w
         * sin (g->w * t) / d;
}

/* One pass's residual-free curve: f, f' and f'' (Hz, Hz/s, Hz/s^2) on a
   DP_PASS_DT grid above the mask, the range rate in closed form and every
   end point a numerical derivative touches trimmed. Returns the point
   count, 0 when the pass is too short to differentiate. */
static inline size_t
dp_pass_curve (const dp_pass_geo_t *g, double fc, double **f, double **f1,
               double **f2)
{
  const size_t n = dp_pass_samples (g);
  if (n < 4 * DP_PASS_TRIM)
    return 0;
  const double tmax = g->tmax;
  double      *a = dp_xmallocn (n, sizeof *a), *b = dp_xmallocn (n, sizeof *b),
         *c = dp_xmallocn (n, sizeof *c);
  for (size_t i = 0; i < n; i++)
    a[i] = dp_pass_f_at (g, fc, -tmax + (double)i * DP_PASS_DT);
  for (size_t i = 1; i + 1 < n; i++)
    b[i] = (a[i + 1] - a[i - 1]) / (2.0 * DP_PASS_DT);
  for (size_t i = 2; i + 2 < n; i++)
    c[i] = (b[i + 1] - b[i - 1]) / (2.0 * DP_PASS_DT);
  const size_t m = n - 2 * DP_PASS_TRIM;
  memmove (a, a + DP_PASS_TRIM, m * sizeof *a);
  memmove (b, b + DP_PASS_TRIM, m * sizeof *b);
  memmove (c, c + DP_PASS_TRIM, m * sizeof *c);
  *f = a, *f1 = b, *f2 = c;
  return m;
}

/** The pass's peak Doppler rate, Hz/s, off its sampled curve. */
static inline double
dp_pass_peak_rate (const dp_pass_geo_t *g, double fc)
{
  double      *f, *f1, *f2, pk = 0.0;
  const size_t n = dp_pass_curve (g, fc, &f, &f1, &f2);
  for (size_t i = 0; i < n; i++)
    pk = fmax (pk, fabs (f1[i]));
  if (n)
    free (f), free (f1), free (f2);
  return pk;
}

/** The Earth's rotation as a factor on a pass's angular rate at its worst,
 *  @p w the orbit's: (w + w_E) / w. The range depends on the Earth-central
 *  angle alone, so the offset scales with it and the rate with its square. It
 *  is not the surface's speed over the satellite's, which leaves out the
 *  altitude and is 6 % short of the excess at 350 km. */
static inline double
dp_pass_rotation (double w)
{
  return 1.0 + DP_PASS_OMEGA_E / w;
}

/* ── A scope: which passes a use case has ──────────────────────────────────
 */

/** A use case's passes: altitudes on a grid, a mask, and one of two rules
 *  for the maximum elevations at each. */
typedef struct
{
  double alt_lo, alt_hi, alt_step; /* km */
  double mask_deg;
  /* Above 0: at each altitude the one pass whose peak rate is exactly this,
     Hz/s, where there is one. 0: every pass, on an el_step grid from the
     mask to overhead. */
  double peak_rate_hz_s, el_step;
  double omega_e; /* dp_pass_geometry()'s */
  double span_hz; /* the residual's bound when steered, one side */
  double fc[2];   /* Hz */
} dp_pass_scope_t;

/** The scope's @p i-th maximum elevation at altitude @p h_km, degrees; NAN
 *  past the last. */
static inline double
dp_pass_scope_el (const dp_pass_scope_t *sc, double h_km, double fc, size_t i)
{
  double        lo = sc->mask_deg + 0.5, hi = 89.9;
  dp_pass_geo_t g;
  if (!(sc->peak_rate_hz_s > 0.0))
    {
      const double e = lo + (double)i * sc->el_step;
      return e < hi ? e : e - sc->el_step < hi ? hi : NAN;
    }
  if (i)
    return NAN;
  /* In scope only where some pass at h has exactly that peak: not when even
     overhead stays under it, nor when even the lowest pass above the mask
     already exceeds it. */
#define DP_PASS_PK(e)                                                         \
  (dp_pass_geometry (h_km, (e), sc->mask_deg, sc->omega_e, &g)                \
       ? dp_pass_peak_rate (&g, fc)                                           \
       : 0.0)
  if (DP_PASS_PK (hi) < sc->peak_rate_hz_s
      || DP_PASS_PK (lo) > sc->peak_rate_hz_s)
    return NAN;
  for (int k = 0; k < 30; k++)
    {
      const double m = 0.5 * (lo + hi);
      if (DP_PASS_PK (m) > sc->peak_rate_hz_s)
        hi = m;
      else
        lo = m;
    }
#undef DP_PASS_PK
  return lo;
}

typedef struct
{
  double step_km;
  int    n_pass;
  double env[DP_PASS_BINS]; /* timing: largest |rate| by |offset| bin */
  double timing_max, prop_max, f2_max;
  double w_min;          /* the slowest orbit in it, rad/s */
  double res_f2_max;     /* timing: the largest |residual rate'|, Hz/s^2 */
  double raw_ppm_max[2]; /* the raw |offset| / carrier, ppm, per carrier */
  double prop_h_km, prop_el_deg, prop_fc, prop_eps; /* its driving pass */
} dp_pass_env_t;

/** The envelope over every pass of @p sc at both its carriers, on altitudes
 *  @p step_km apart. Timing is the ephemeris error model: the residual
 *  f(t) - f(t - dt) for every dt up to the one whose residual reaches
 *  span_hz. Proportional is its cross-check: a residual eps f(t). */
static inline void
dp_pass_envelope (const dp_pass_scope_t *sc, double step_km, dp_pass_env_t *pe)
{
  memset (pe, 0, sizeof *pe);
  pe->step_km       = step_km;
  pe->w_min         = INFINITY;
  const double *fcs = sc->fc;
  for (int k = 0; k < 2; k++)
    for (double h = sc->alt_lo; h <= sc->alt_hi + 1e-9; h += step_km)
      for (size_t ei = 0;; ei++)
        {
          const double el = dp_pass_scope_el (sc, h, fcs[k], ei);
          if (isnan (el))
            break;
          dp_pass_geo_t g;
          if (!dp_pass_geometry (h, el, sc->mask_deg, sc->omega_e, &g))
            continue;
          double      *f, *f1, *f2;
          const size_t n = dp_pass_curve (&g, fcs[k], &f, &f1, &f2);
          if (!n)
            continue;
          pe->n_pass++;
          pe->w_min  = fmin (pe->w_min, g.w);
          double fpk = 0.0, f1pk = 0.0;
          for (size_t i = 0; i < n; i++)
            {
              fpk        = fmax (fpk, fabs (f[i]));
              f1pk       = fmax (f1pk, fabs (f1[i]));
              pe->f2_max = fmax (pe->f2_max, fabs (f2[i]));
            }
          /* timing: lag j samples, j stepping 0.05 s, until the residual
             first passes the bound */
          for (size_t j = 1; j < n; j += (size_t)(0.05 / DP_PASS_DT))
            {
              double rmax = 0.0;
              for (size_t i = j; i < n; i++)
                rmax = fmax (rmax, fabs (f[i] - f[i - j]));
              if (rmax > sc->span_hz)
                break;
              for (size_t i = j; i < n; i++)
                {
                  const double o  = fabs (f[i] - f[i - j]);
                  int          bi = (int)(o / (sc->span_hz / DP_PASS_BINS));
                  if (bi >= DP_PASS_BINS)
                    bi = DP_PASS_BINS - 1;
                  pe->env[bi] = fmax (pe->env[bi], fabs (f1[i] - f1[i - j]));
                  pe->res_f2_max
                      = fmax (pe->res_f2_max, fabs (f2[i] - f2[i - j]));
                }
            }
          pe->raw_ppm_max[k] = fmax (pe->raw_ppm_max[k], fpk / fcs[k] * 1e6);
          /* proportional: the largest residual rate is eps_max f'_max */
          if (sc->span_hz / fpk * f1pk > pe->prop_max)
            {
              pe->prop_max    = sc->span_hz / fpk * f1pk;
              pe->prop_h_km   = h;
              pe->prop_el_deg = el;
              pe->prop_fc     = fcs[k];
              pe->prop_eps    = sc->span_hz / fpk;
            }
          free (f), free (f1), free (f2);
        }
  for (int i = 0; i < DP_PASS_BINS; i++)
    pe->timing_max = fmax (pe->timing_max, pe->env[i]);
}

/* ── Any orbit over any station, the Earth turning ─────────────────────────
 */

/** A pass: the orbit and station (the first group, set by the caller) and
 *  what dp_pass_find() solves. At time 0 the station is at longitude 0 of an
 *  inertial frame and the satellite at argument u0 from its ascending node,
 *  itself at right ascension raan. */
typedef struct
{
  double alt_km, incl_deg, lat_deg, raan_deg, u0_deg, mask_deg, omega_e;
  double rs, w;
  double peak_s, rise_s, set_s; /* the closest approach, and the mask's */
  double el_deg;                /* the maximum elevation                */
} dp_pass_t;

/* The cosine of the Earth-central angle at t, and its derivative. */
static inline double
dp_pass_cos_g (const dp_pass_t *p, double t, double *dcos)
{
  const double R = M_PI / 180.0;
  const double u = p->u0_deg * R + p->w * t, i = p->incl_deg * R,
               O = p->raan_deg * R, la = p->lat_deg * R, th = p->omega_e * t;
  const double P[3]  = { cos (O), sin (O), 0.0 };
  const double Q[3]  = { -sin (O) * cos (i), cos (O) * cos (i), sin (i) };
  const double s[3]  = { cos (la) * cos (th), cos (la) * sin (th), sin (la) };
  const double ds[3] = { -p->omega_e * s[1], p->omega_e * s[0], 0.0 };
  double       c = 0.0, d = 0.0;
  for (int k = 0; k < 3; k++)
    {
      const double r = P[k] * cos (u) + Q[k] * sin (u);
      c += r * s[k];
      d += p->w * (Q[k] * cos (u) - P[k] * sin (u)) * s[k] + r * ds[k];
    }
  if (dcos)
    *dcos = d;
  return c;
}

/** The slant range at @p t, km, above the mask or not. */
static inline double
dp_pass_range (const dp_pass_t *p, double t)
{
  return sqrt (DP_PASS_RE_KM * DP_PASS_RE_KM + p->rs * p->rs
               - 2.0 * DP_PASS_RE_KM * p->rs * dp_pass_cos_g (p, t, NULL));
}

/** The pass's Doppler at @p t, Hz, at carrier @p fc: the range rate, in closed
 *  form, above the mask or not. */
static inline double
dp_pass_f (const dp_pass_t *p, double fc, double t)
{
  double       d;
  const double c = dp_pass_cos_g (p, t, &d);
  const double r = sqrt (DP_PASS_RE_KM * DP_PASS_RE_KM + p->rs * p->rs
                         - 2.0 * DP_PASS_RE_KM * p->rs * c);
  return fc / DP_PASS_C_KMS * DP_PASS_RE_KM * p->rs * d / r;
}

/** Solve @p p's orbit for its closest approach within half a turn of time 0,
 *  and the rise and set about it. 0 when that one stays under the mask. */
static inline int
dp_pass_find (dp_pass_t *p)
{
  p->rs            = DP_PASS_RE_KM + p->alt_km;
  p->w             = sqrt (DP_PASS_MU / (p->rs * p->rs * p->rs));
  const double em  = p->mask_deg * M_PI / 180.0;
  const double cgm = cos (acos (DP_PASS_RE_KM * cos (em) / p->rs) - em);
  const double T = 2.0 * M_PI / p->w, h = 5.0;
  double       best = -2.0;
  for (double t = -0.5 * T; t <= 0.5 * T; t += h)
    {
      const double c = dp_pass_cos_g (p, t, NULL);
      if (c > best)
        best = c, p->peak_s = t;
    }
  double a = p->peak_s - h, b = p->peak_s + h;
  for (int k = 0; k < 60; k++)
    {
      double d;
      p->peak_s = 0.5 * (a + b);
      (void)dp_pass_cos_g (p, p->peak_s, &d);
      if (d > 0.0)
        a = p->peak_s;
      else
        b = p->peak_s;
    }
  best      = dp_pass_cos_g (p, p->peak_s, NULL);
  best      = best < 1.0 ? best : 1.0;
  p->el_deg = atan2 (best - DP_PASS_RE_KM / p->rs, sqrt (1.0 - best * best))
              * 180.0 / M_PI;
  if (best <= cgm)
    return 0;
  for (int side = -1; side <= 1; side += 2)
    {
      double in = p->peak_s, out = p->peak_s;
      while (dp_pass_cos_g (p, out, NULL) > cgm)
        in = out, out += side * h;
      for (int k = 0; k < 60; k++)
        {
          const double m = 0.5 * (in + out);
          if (dp_pass_cos_g (p, m, NULL) > cgm)
            in = m;
          else
            out = m;
        }
      *(side < 0 ? &p->rise_s : &p->set_s) = in;
    }
  return 1;
}

/** Set @p p from five uniforms on [0, 1): the altitude on [lo, hi], the orbit
 *  plane's normal and the station uniform on the sphere (so every
 *  inclination, and most stations at low latitude), and the satellite's
 *  place. Returns dp_pass_find()'s, so a caller draws until it is 1. */
static inline int
dp_pass_draw (dp_pass_t *p, double alt_lo, double alt_hi, double mask_deg,
              const double u[5])
{
  memset (p, 0, sizeof *p);
  p->alt_km   = alt_lo + (alt_hi - alt_lo) * u[0];
  p->incl_deg = acos (1.0 - 2.0 * u[1]) * 180.0 / M_PI;
  p->raan_deg = 360.0 * u[2];
  p->lat_deg  = asin (2.0 * u[3] - 1.0) * 180.0 / M_PI;
  p->u0_deg   = 360.0 * u[4];
  p->mask_deg = mask_deg;
  p->omega_e  = DP_PASS_OMEGA_E;
  return dp_pass_find (p);
}

/** The worst pass at @p alt_km: overhead, westward along the equator, its
 *  peak at time 0. */
static inline int
dp_pass_worst (dp_pass_t *p, double alt_km, double mask_deg)
{
  memset (p, 0, sizeof *p);
  p->alt_km   = alt_km;
  p->incl_deg = 180.0;
  p->mask_deg = mask_deg;
  p->omega_e  = DP_PASS_OMEGA_E;
  return dp_pass_find (p);
}

/* ── Steering, and the track a scene takes ─────────────────────────────────
 */

/** A pass's Doppler law, Hz at carrier fc and time t: dp_pass_f_at() on a
 *  dp_pass_geo_t, or dp_pass_f() on a dp_pass_t, through the two below. */
typedef double (*dp_pass_law_t) (const void *pass, double fc, double t);

static inline double
dp_pass_law_geo (const void *g, double fc, double t)
{
  return dp_pass_f_at ((const dp_pass_geo_t *)g, fc, t);
}

static inline double
dp_pass_law_orbit (const void *p, double fc, double t)
{
  return dp_pass_f ((const dp_pass_t *)p, fc, t);
}

/* The largest residual over the run's knots for a prediction tau old. */
static inline double
dp_pass_res_max (dp_pass_law_t law, const void *g, double fc, double t0,
                 const double *kt, size_t n, double tau)
{
  double m = 0.0;
  for (size_t i = 0; i < n; i++)
    m = fmax (m,
              fabs (law (g, fc, t0 + kt[i]) - law (g, fc, t0 + kt[i] - tau)));
  return m;
}

/* tau_max: the largest age whose residual stays within the span at every
   knot of the run, as the span's first crossing. Not by bisection on a
   premise of monotonicity: near a pass's rise t - tau falls below the
   horizon, where f passes its extremum and turns back, so the largest
   residual rises, falls and rises again with tau, and a doubling bracket
   steps over the first crossing (doppler-reviewer on #3420).

   By steps no crossing can hide in: the largest residual R(tau) moves at
   most L |dtau| (L, the largest |f'| over the arguments t - tau the run
   reaches), so from a tau where R is under the span, every age up to
   tau + (SPAN - R) / L is under it too. Stepping so, tau converges on the
   first crossing from below and every age it passes is verified; it stops
   when a step falls under DP_PASS_TAU_EPS_S, or at the cap 2 tmax (an
   age longer than the pass), which is then verified as well. */
#define DP_PASS_TAU_EPS_S 1e-6

/* L for a start t0 and a run of run_s: the largest |f'| over the arguments
   t0 + kt - tau, tau in [0, cap], on the DP_PASS_DT grid, plus
   DP_PASS_DT times the largest |f''| there, which bounds what f'
   reaches between grid points. Both by central differences of f_at. */
static inline double
dp_pass_lipschitz (dp_pass_law_t law, const void *g, double fc, double t0,
                   double run_s, double cap)
{
  const double dt = DP_PASS_DT;
  const size_t n  = (size_t)ceil ((cap + run_s) / dt) + 3;
  double       f1 = 0.0, f2 = 0.0;
  for (size_t i = 0; i < n; i++)
    {
      const double t = t0 - cap - dt + (double)i * dt;
      const double a = law (g, fc, t - dt), b = law (g, fc, t),
                   c = law (g, fc, t + dt);
      f1             = fmax (f1, fabs (c - a) / (2.0 * dt));
      f2             = fmax (f2, fabs (c - 2.0 * b + a) / (dt * dt));
    }
  return f1 + dt * f2;
}

static inline double
dp_pass_tau_max (dp_pass_law_t law, const void *g, double fc, double t0,
                 const double *kt, size_t n, double span_hz, double cap)
{
  const double L   = dp_pass_lipschitz (law, g, fc, t0, kt[n - 1], cap);
  double       tau = 0.0;
  for (;;)
    {
      const double r = dp_pass_res_max (law, g, fc, t0, kt, n, tau);
      const double h = (span_hz - r) / L;
      if (h < DP_PASS_TAU_EPS_S)
        return tau;
      if (tau + h >= cap)
        return cap;
      tau += h;
    }
}

/** The oldest prediction, s, that keeps the residual of a pass starting at
 *  @p rise and @p len seconds long within @p span_hz to its end. */
static inline double
dp_pass_whole_tau (dp_pass_law_t law, const void *g, double fc, double rise,
                   double len, double span_hz)
{
  const size_t n  = (size_t)ceil (len / 0.5) + 1;
  double      *kt = dp_xmallocn (n, sizeof *kt);
  for (size_t i = 0; i < n; i++)
    kt[i] = len * (double)i / (double)(n - 1);
  const double tau = dp_pass_tau_max (law, g, fc, rise, kt, n, span_hz, len);
  free (kt);
  return tau;
}

/** dp_pass_whole_tau() on a found pass. A steered draw's age is at most this:
 *  a prediction's age is the pass's, not a run's, and dp_pass_limits() bounds
 *  the residual's rate on the same rule. An age bounded over a short run alone
 *  can be longer, and its rate past that limit. */
static inline double
dp_pass_steer_tau (const dp_pass_t *p, double fc, double span_hz)
{
  return dp_pass_whole_tau (dp_pass_law_orbit, p, fc, p->rise_s,
                            p->set_s - p->rise_s, span_hz);
}

/** A scope's limits at one carrier, over the passes at its lowest altitude,
 *  where each is largest (test_dp_pass.c checks the higher ones). */
typedef struct
{
  double offset_hz;     /* raw: the largest |f|, at the mask             */
  double rate_hz_s;     /* raw: the largest |f'|, at an overhead peak    */
  double residual_hz_s; /* steered: the largest |rate| at the oldest
                           age that stays in the span, pass by pass  */
} dp_pass_limits_t;

/** Fill @p l for carrier @p fc: from the geometry, and nothing else. The
 *  steered rate is each pass's own at its dp_pass_whole_tau(), from rise to
 *  set. dp_pass_envelope() steps the age by 0.04 s, a few percent of the whole
 *  at 350 km, and so stops short of it. */
static inline void
dp_pass_limits (const dp_pass_scope_t *sc, double fc, dp_pass_limits_t *l)
{
  memset (l, 0, sizeof *l);
  dp_pass_scope_t low = *sc;
  low.alt_hi          = sc->alt_lo;
  low.fc[0] = low.fc[1] = fc;
  for (size_t i = 0;; i++)
    {
      const double  el = dp_pass_scope_el (&low, low.alt_lo, fc, i);
      dp_pass_geo_t g;
      if (isnan (el))
        break;
      if (!dp_pass_geometry (low.alt_lo, el, low.mask_deg, low.omega_e, &g))
        continue;
      l->offset_hz = fmax (l->offset_hz, fabs (dp_pass_f_at (&g, fc, g.tmax)));
      /* f' at the peak, in closed form: f is odd there */
      l->rate_hz_s = fmax (l->rate_hz_s, fc / DP_PASS_C_KMS * DP_PASS_RE_KM
                                             * g.rs * cos (g.g0) * g.w * g.w
                                             / dp_pass_range_at (&g, 0.0));
      const double tau = dp_pass_whole_tau (dp_pass_law_geo, &g, fc, -g.tmax,
                                            2.0 * g.tmax, sc->span_hz);
      const double h   = 0.5 * DP_PASS_DT;
      for (double t = -g.tmax; t <= g.tmax; t += DP_PASS_DT)
        l->residual_hz_s = fmax (l->residual_hz_s,
                                 fabs (dp_pass_f_at (&g, fc, t + h)
                                       - dp_pass_f_at (&g, fc, t - h)
                                       - dp_pass_f_at (&g, fc, t + h - tau)
                                       + dp_pass_f_at (&g, fc, t - h - tau))
                                     / DP_PASS_DT);
    }
}

/** Fill @p tr with @p dur_s of the link from pass time @p t0: raw when @p tau
 *  is NAN, else steered with a prediction @p tau old. Flat in level, knots
 *  DP_PASS_DT apart. Free with dp_pass_track_free(). */
static inline void
dp_pass_track (const dp_pass_t *p, double fc, double t0, double dur_s,
               double tau, dp_air_track_t *tr)
{
  const size_t n  = (size_t)ceil (dur_s / DP_PASS_DT) + 1;
  double      *kt = dp_xmallocn (n, sizeof *kt);
  double      *kf = dp_xmallocn (n, sizeof *kf);
  double      *kl = dp_xcalloc (n, sizeof *kl);
  for (size_t i = 0; i < n; i++)
    {
      kt[i] = (double)i * DP_PASS_DT;
      kf[i] = dp_pass_f (p, fc, t0 + kt[i])
              - (isnan (tau) ? 0.0 : dp_pass_f (p, fc, t0 + kt[i] - tau));
    }
  *tr = (dp_air_track_t){ kt, kf, kl, n };
}

static inline void
dp_pass_track_free (dp_air_track_t *tr)
{
  free ((void *)tr->t);
  free ((void *)tr->f_hz);
  free ((void *)tr->lvl_db);
  memset (tr, 0, sizeof *tr);
}

#endif /* DP_PASS_TEST_H */
