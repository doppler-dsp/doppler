/*
 * test_dp_pass.c -- the satellite pass of dp_pass_test.h.
 *
 * Each claim is held to something the header does not compute it from: a
 * pass overhead to its closed form, the turning Earth to positions
 * differenced in an inertial frame, and the two forms of a pass to each
 * other. Beside each is the wrong rule it rejects.
 */
#include "dp_pass_test.h"
#include "dp_test.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define FC 2.8e9
#define MASK 10.0

static double
uni (uint32_t *s)
{
  *s = *s * 1664525u + 1013904223u;
  return (double)(*s >> 4) / 268435456.0;
}

/* 1. Overhead, the Earth still: the largest offset is at the mask, v R_E
   cos(mask) / r of the speed toward the station, and the rate at the peak is
   v^2 R_E / (r h). */
static int
check_closed_form (void)
{
  for (double h = 350.0; h <= 1200.0; h += 425.0)
    {
      dp_pass_geo_t g;
      DP_REQUIRE (dp_pass_geometry (h, 90.0, MASK, 0.0, &g));
      const double r = DP_PASS_RE_KM + h, v = sqrt (DP_PASS_MU / r);
      const double f   = FC / DP_PASS_C_KMS * v * DP_PASS_RE_KM
                         * cos (MASK * M_PI / 180.0) / r;
      const double f1  = FC / DP_PASS_C_KMS * v * v * DP_PASS_RE_KM / (r * h);
      const double got = fabs (dp_pass_f_at (&g, FC, g.tmax));
      const double pk  = dp_pass_peak_rate (&g, FC);
      printf ("  overhead %4.0f km, still: offset %.2f Hz (closed form "
              "%.2f), rate %.3f Hz/s (%.3f)\n",
              h, got, f, pk, f1);
      DP_CHECK (fabs (got / f - 1.0) < 1e-9);
      DP_CHECK (fabs (pk / f1 - 1.0) < 1e-5);
      /* control: the offset as if seen at the horizon */
      DP_CHECK (fabs (got / (f / cos (MASK * M_PI / 180.0)) - 1.0) > 0.01);
    }
  return 0;
}

/* The range from positions, both turned from first principles: the satellite
   by Rodrigues' formula about its orbit's normal, the station about z. */
static double
range_by_positions (const dp_pass_t *p, double t)
{
  const double R = M_PI / 180.0, i = p->incl_deg * R, O = p->raan_deg * R;
  const double n[3] = { sin (O) * sin (i), -cos (O) * sin (i), cos (i) };
  const double a[3] = { cos (O), sin (O), 0.0 };
  const double x[3] = { n[1] * a[2] - n[2] * a[1], n[2] * a[0] - n[0] * a[2],
                        n[0] * a[1] - n[1] * a[0] };
  const double u    = p->u0_deg * R + p->w * t;
  const double la = p->lat_deg * R, th = DP_PASS_OMEGA_E * t;
  const double s[3] = { cos (la) * cos (th), cos (la) * sin (th), sin (la) };
  double       q    = 0.0;
  for (int k = 0; k < 3; k++)
    {
      const double d
          = p->rs * (a[k] * cos (u) + x[k] * sin (u)) - DP_PASS_RE_KM * s[k];
      q += d * d;
    }
  return sqrt (q);
}

/* 2. Any orbit, the Earth turning: the Doppler is the differenced range of
   those positions, and rise and set are where the elevation is the mask.
   Control: the same orbits with the Earth held still. */
static void
check_turning (void)
{
  uint32_t st    = 5u;
  double   worst = 0.0, still = 0.0, edge = 0.0, el_lo = 90.0, el_hi = 0.0;
  size_t   n = 0, retro = 0;
  while (n < 200)
    {
      double u[5];
      for (int k = 0; k < 5; k++)
        u[k] = uni (&st);
      dp_pass_t p;
      if (!dp_pass_draw (&p, 350.0, 1200.0, MASK, u))
        continue;
      n++;
      retro += p.incl_deg > 90.0;
      el_lo       = fmin (el_lo, p.el_deg);
      el_hi       = fmax (el_hi, p.el_deg);
      dp_pass_t q = p;
      q.omega_e   = 0.0;
      for (int j = 0; j <= 20; j++)
        {
          const double t = p.rise_s + (p.set_s - p.rise_s) * j / 20.0;
          const double h = 0.05;
          const double f = -FC / DP_PASS_C_KMS
                           * (range_by_positions (&p, t + h)
                              - range_by_positions (&p, t - h))
                           / (2.0 * h);
          worst          = fmax (worst, fabs (dp_pass_f (&p, FC, t) - f));
          still          = fmax (still, fabs (dp_pass_f (&q, FC, t) - f));
        }
      for (int s = 0; s < 2; s++)
        {
          const double d = range_by_positions (&p, s ? p.set_s : p.rise_s);
          const double se
              = (p.rs * p.rs - DP_PASS_RE_KM * DP_PASS_RE_KM - d * d)
                / (2.0 * DP_PASS_RE_KM * d);
          edge = fmax (edge, fabs (asin (se) * 180.0 / M_PI - MASK));
        }
    }
  printf ("  %zu drawn passes (%zu retrograde, peaks %.1f to %.1f degrees): "
          "within %.1e Hz of differenced positions; a still Earth is up to "
          "%.0f Hz off; rise and set within %.1e degrees of the mask\n",
          n, retro, el_lo, el_hi, worst, still, edge);
  DP_CHECK (worst < 0.05);
  DP_CHECK_MSG (still > 1000.0, "control: a still Earth is not this pass");
  DP_CHECK (edge < 1e-6);
  DP_CHECK (retro > 60 && retro < 140 && el_lo < 20.0 && el_hi > 60.0);
}

/* 3. Rotation at its worst: the closed form with w_E added is the solved
   westward equatorial pass overhead; its offset is dp_pass_rotation() times
   the still one, its rate the square. Control: the surface's speed over the
   satellite's, the factor in use before, misses both. */
static int
check_rotation (void)
{
  for (double h = 350.0; h <= 1200.0; h += 425.0)
    {
      dp_pass_geo_t g, z;
      dp_pass_t     p;
      DP_REQUIRE (dp_pass_geometry (h, 90.0, MASK, DP_PASS_OMEGA_E, &g));
      DP_REQUIRE (dp_pass_geometry (h, 90.0, MASK, 0.0, &z));
      DP_REQUIRE (dp_pass_worst (&p, h, MASK));
      double d = 0.0;
      for (double t = -g.tmax; t <= g.tmax; t += 1.0)
        d = fmax (d, fabs (dp_pass_f (&p, FC, p.peak_s + t)
                           - dp_pass_f_at (&g, FC, t)));
      const double rot = dp_pass_rotation (z.w);
      const double old = 1.0 + DP_PASS_OMEGA_E * DP_PASS_RE_KM / z.v;
      const double fo  = fabs (dp_pass_f (&p, FC, p.set_s))
                         / fabs (dp_pass_f_at (&z, FC, z.tmax));
      const double fr
          = dp_pass_peak_rate (&g, FC) / dp_pass_peak_rate (&z, FC);
      printf ("  rotation at %4.0f km: factor %.4f, offset %.4f, rate %.4f "
              "(its square %.4f); surface speed's %.4f; the two forms %.1e "
              "Hz apart\n",
              h, rot, fo, fr, rot * rot, old, d);
      DP_CHECK (d < 1e-3 && fabs (g.tmax - p.set_s + p.peak_s) < 1e-3);
      DP_CHECK (fabs (fo - rot) < 1e-6 && fabs (fr - rot * rot) < 1e-5);
      DP_CHECK_MSG (fabs (fo - old) > 3e-3, "control: the old factor");
    }
  return 0;
}

/* 4. The limits bound every drawn pass, raw and steered, and the worst pass
   reaches them. Control: limits taken at 1,200 km do not bound them. */
static int
check_limits (void)
{
  dp_pass_scope_t  sc = { .alt_lo   = 350.0,
                          .alt_hi   = 1200.0,
                          .alt_step = 50.0,
                          .mask_deg = MASK,
                          .el_step  = 1.0,
                          .omega_e  = DP_PASS_OMEGA_E,
                          .span_hz  = 1500.0,
                          .fc       = { FC, FC } };
  dp_pass_limits_t l, hi;
  dp_pass_limits (&sc, FC, &l);
  sc.alt_lo = 1200.0;
  dp_pass_limits (&sc, FC, &hi);
  uint32_t st = 11u;
  double   fm = 0.0, rm = 0.0, sm = 0.0;
  for (size_t n = 0; n < 200;)
    {
      double u[5];
      for (int k = 0; k < 5; k++)
        u[k] = uni (&st);
      dp_pass_t p;
      if (!dp_pass_draw (&p, 350.0, 1200.0, MASK, u)
          || p.set_s - p.rise_s < 60.0)
        continue;
      n++;
      const double   t0  = p.rise_s + (p.set_s - p.rise_s - 20.0) * uni (&st);
      const double   tau = dp_pass_steer_tau (&p, FC, 1500.0);
      dp_air_track_t raw, res;
      dp_pass_track (&p, FC, t0, 20.0, NAN, &raw);
      dp_pass_track (&p, FC, t0, 20.0, tau, &res);
      for (size_t i = 1; i < raw.n; i++)
        {
          fm = fmax (fm, fabs (raw.f_hz[i]));
          rm = fmax (rm, fabs (raw.f_hz[i] - raw.f_hz[i - 1]) / DP_PASS_DT);
          sm = fmax (sm, fabs (res.f_hz[i] - res.f_hz[i - 1]) / DP_PASS_DT);
          DP_CHECK (fabs (res.f_hz[i]) < 1500.0 + 1.0);
        }
      dp_pass_track_free (&raw);
      dp_pass_track_free (&res);
    }
  dp_pass_t w;
  DP_REQUIRE (dp_pass_worst (&w, 350.0, MASK));
  printf ("  limits from 350 km at 2.8 GHz: %.0f Hz, %.1f Hz/s, steered %.2f "
          "Hz/s; 200 draws reach %.0f, %.1f, %.2f; from 1,200 km %.0f, "
          "%.1f, %.2f\n",
          l.offset_hz, l.rate_hz_s, l.residual_hz_s, fm, rm, sm, hi.offset_hz,
          hi.rate_hz_s, hi.residual_hz_s);
  DP_CHECK (fm <= l.offset_hz && rm <= l.rate_hz_s && sm <= l.residual_hz_s);
  DP_CHECK (fabs (dp_pass_f (&w, FC, w.rise_s) / l.offset_hz - 1.0) < 1e-3);
  DP_CHECK_MSG (fm > hi.offset_hz && rm > hi.rate_hz_s
                    && sm > hi.residual_hz_s,
                "control: the highest orbit's limits are passed");
  return 0;
}

int
main (void)
{
  DP_REQUIRE (check_closed_form () == 0);
  check_turning ();
  DP_REQUIRE (check_rotation () == 0);
  DP_REQUIRE (check_limits () == 0);
  DP_TEST_END ("test_dp_pass");
}
