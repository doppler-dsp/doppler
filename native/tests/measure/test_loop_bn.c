/*
 * test_loop_bn.c — the known-answer test of dp_loop_bn(), BEFORE any real
 * loop (docs/design/loop-enbw.md, section 5).
 *
 * The loop is the canonical one loop_filter_noise_bw.c uses: a unit
 * detector, dp_loop_filter, and an oscillator that integrates the control,
 *
 *     e[n] = x[n] - phi[n];  c[n] = dp_loop_filter_step (e[n]);
 *     phi[n+1] = phi[n] + c[n];   y[n] = phi[n] + noise.
 *
 * Its exact one-sided Bn T is the trapezoid on its ANALYTIC closed-loop H
 * sampled on the same bins as the measurement (the trapezoid's own error on
 * that H is below 1e-5 at this L, printed). The rules, fixed before the
 * run:
 *
 *   nominal   bn 0.005, zeta 0.707: the estimate within 3% of the exact
 *             value AND the exact value inside the 95% interval;
 *   wider     the same loop built 10% wider (bn 0.0055) must be REJECTED
 *             at the SAME records and segments: the two intervals do not
 *             overlap;
 *   half-width  of each interval <= 3% of the estimate (the S x M size).
 *
 * The additive noise on y is white and synthetic here (the real rows size
 * theirs from the loop's own undriven spectrum). Linearity is by
 * construction in this test, so it is NOT evidence for a real row.
 */
#include "doppler/loop_filter/loop_filter_core.h"
#include "doppler/measure/measure_core.h"
#include "dp_rng_test.h"
#include "dp_test.h"
#include <complex.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

enum
{
  L         = 4096,
  TRANSIENT = 2048, /* 10 / bn at bn 0.005 is 2000 */
  RECORDS   = 10,
  SEGMENTS  = 12
};

/* The closed-loop |H|^2 of the canonical loop at frequency f (cycles per
   sample), from the filter's own gains (loop_filter_noise_bw.c's H(u)). */
static double
h2 (double kp, double ki, double f)
{
  const double complex u = cexp (-2.0 * acos (-1.0) * I * f);
  const double complex g = kp * (1.0 - u) + ki;
  const double complex h = u * g / ((1.0 - u) * (1.0 - u) + u * g);
  return creal (h) * creal (h) + cimag (h) * cimag (h);
}

/* The exact Bn T: the trapezoid at the measurement's bins on the analytic H,
   and (separately) a fine integral, to print the quadrature budget. */
static double
exact (double kp, double ki, double *budget)
{
  double sum = 0.5;
  for (int k = 1; k <= L / 2; k++)
    sum += ((k == L / 2) ? 0.5 : 1.0) * h2 (kp, ki, (double)k / L);
  const double trap = sum / L;
  const int    N    = 2000000;
  double       fine = 0.5 * (h2 (kp, ki, 0.0) + h2 (kp, ki, 0.5));
  for (int i = 1; i < N; i++)
    fine += h2 (kp, ki, 0.5 * (double)i / N);
  fine *= 0.5 / N;
  *budget = fabs (trap / fine - 1.0);
  return trap;
}

static dp_loop_bn_t
measure (double bn, double amp, double sigma, uint64_t seed, double *kp_out,
         double *ki_out)
{
  const size_t n = TRANSIENT + (size_t)SEGMENTS * L;
  double      *x = (double *)malloc (n * sizeof *x);
  double      *y = (double *)malloc ((size_t)RECORDS * n * sizeof *y);
  double       a[L / 2];
  for (int k = 0; k < L / 2; k++)
    a[k] = amp;
  dp_loop_multisine (x, n, L, a);
  dp_loop_filter_state_t lf = { 0 }; /* init leaves integ alone */
  dp_loop_filter_init (&lf, bn, 0.707, 1.0);
  *kp_out = lf.kp;
  *ki_out = lf.ki;
  for (int s = 0; s < RECORDS; s++)
    {
      uint64_t st = seed + 977u * (uint64_t)s;
      dp_loop_filter_init (&lf, bn, 0.707, 1.0);
      lf.integ   = 0.0; /* every record starts from rest */
      double phi = 0.0;
      for (size_t i = 0; i < n; i++)
        {
          y[(size_t)s * n + i] = phi + sigma * dp_gauss64 (&st);
          const double e       = x[i] - phi;
          phi += dp_loop_filter_step (&lf, e);
        }
    }
  const dp_loop_bn_t r = dp_loop_bn (x, y, RECORDS, n, L, TRANSIENT);
  free (x);
  free (y);
  return r;
}

int
main (void)
{
  const double       amp = 1e-3, sigma = 0.01;
  double             kp, ki, budget;
  const dp_loop_bn_t nom     = measure (0.005, amp, sigma, 12345u, &kp, &ki);
  const double       ref_nom = exact (kp, ki, &budget);
  printf ("quadrature budget (trapezoid vs a fine integral, analytic H): "
          "%.2e\n",
          budget);
  printf ("nominal: Bn T %.6f [%.6f, %.6f] (exact %.6f, ratio to bn %.4f), "
          "half-width %.2f%%, neg bins %zu, r1 %.3f, status %d\n",
          nom.bn, nom.lo, nom.hi, ref_nom, nom.bn / 0.005,
          50.0 * (nom.hi - nom.lo) / nom.bn, nom.neg_bins, nom.r1, nom.status);
  DP_CHECK (nom.status == DP_LOOP_BN_OK);
  DP_CHECK (budget < 1e-5);
  DP_CHECK (fabs (nom.bn / ref_nom - 1.0) <= 0.03);
  DP_CHECK (ref_nom >= nom.lo && ref_nom <= nom.hi);
  DP_CHECK (0.5 * (nom.hi - nom.lo) <= 0.03 * nom.bn);

  const dp_loop_bn_t wide     = measure (0.0055, amp, sigma, 777u, &kp, &ki);
  const double       ref_wide = exact (kp, ki, &budget);
  printf ("wider: Bn T %.6f [%.6f, %.6f] (exact %.6f), half-width %.2f%%\n",
          wide.bn, wide.lo, wide.hi, ref_wide,
          50.0 * (wide.hi - wide.lo) / wide.bn);
  DP_CHECK (wide.status == DP_LOOP_BN_OK);
  DP_CHECK (fabs (wide.bn / ref_wide - 1.0) <= 0.03);
  DP_CHECK (0.5 * (wide.hi - wide.lo) <= 0.03 * wide.bn);
  /* the 10% wider loop is REJECTED: the two intervals do not overlap */
  DP_CHECK (nom.hi < wide.lo);
  printf ("rejection: nominal upper %.6f < wider lower %.6f: %s\n", nom.hi,
          wide.lo, nom.hi < wide.lo ? "rejected" : "NOT rejected");

  /* noiseless: the loop's own periodic steady state IS H x, so the estimate
     must equal the exact trapezoid to 1e-4. This is what the 3% KAT cannot
     see: a rectangle rule is off by 2.4% at this L, a factor 2 by 100%. */
  {
    const size_t n = 2u * L + (size_t)2 * L; /* transient 2 L, two segments */
    double      *x = (double *)malloc (n * sizeof *x);
    double      *y = (double *)malloc (3u * n * sizeof *y);
    double       a[L / 2];
    for (int k = 0; k < L / 2; k++)
      a[k] = amp;
    dp_loop_multisine (x, n, L, a);
    dp_loop_filter_state_t lf = { 0 };
    for (int s = 0; s < 3; s++)
      {
        dp_loop_filter_init (&lf, 0.005, 0.707, 1.0);
        lf.integ   = 0.0;
        double phi = 0.0;
        for (size_t i = 0; i < n; i++)
          {
            y[(size_t)s * n + i] = phi;
            phi += dp_loop_filter_step (&lf, x[i] - phi);
          }
      }
    const dp_loop_bn_t q = dp_loop_bn (x, y, 3, n, L, 2u * L);
    printf ("noiseless: Bn T %.8f (exact %.8f), relative error %.2e\n", q.bn,
            ref_nom, q.bn / ref_nom - 1.0);
    DP_CHECK (q.status == DP_LOOP_BN_OK);
    DP_CHECK (fabs (q.bn / ref_nom - 1.0) <= 1e-4);
    free (x);
    free (y);
  }

  /* the null: y is noise only (H = 0 at every bin), so the UNBIASED estimate
     is the known bin-0 term 0.5 / L plus noise of mean zero, and about half
     the bins come out negative. A clipped (never-negative) sum is biased up
     and is caught here, where the 3% KAT cannot see it. */
  {
    const size_t n = TRANSIENT + (size_t)SEGMENTS * L;
    double      *x = (double *)malloc (n * sizeof *x);
    double      *y = (double *)malloc ((size_t)RECORDS * n * sizeof *y);
    double       a[L / 2];
    for (int k = 0; k < L / 2; k++)
      a[k] = amp;
    dp_loop_multisine (x, n, L, a);
    uint64_t st = 4242u;
    for (size_t i = 0; i < (size_t)RECORDS * n; i++)
      y[i] = sigma * dp_gauss64 (&st);
    const dp_loop_bn_t z = dp_loop_bn (x, y, RECORDS, n, L, TRANSIENT);
    printf ("null (noise only): Bn T %.3e, expected 0.5/L = %.3e, se %.2e, "
            "negative bins %zu of %d\n",
            z.bn, 0.5 / L, z.se, z.neg_bins, L / 2);
    DP_CHECK (z.status == DP_LOOP_BN_OK);
    DP_CHECK (fabs (z.bn - 0.5 / L) <= 3.0 * z.se);
    DP_CHECK (z.neg_bins > (size_t)(0.3 * (L / 2)));
    free (x);
    free (y);
  }

  /* refusals */
  double x1[16] = { 0 }, y1[16] = { 0 };
  DP_CHECK (dp_loop_bn (x1, y1, 2, 16, 8, 0).status == DP_LOOP_BN_FEW);
  DP_CHECK (dp_loop_bn (x1, y1, 3, 4, 8, 0).status == DP_LOOP_BN_SHORT);
  DP_CHECK (dp_loop_bn (NULL, y1, 3, 16, 8, 0).status == DP_LOOP_BN_ARGS);
  DP_CHECK (dp_loop_bn (x1, y1, 3, 16, 7, 0).status == DP_LOOP_BN_ARGS);
  /* a drive that excites no bin is refused, not divided by */
  DP_CHECK (dp_loop_bn (x1, y1, 3, 16, 8, 0).status == DP_LOOP_BN_ARGS);
  DP_TEST_END ("test_loop_bn");
}
