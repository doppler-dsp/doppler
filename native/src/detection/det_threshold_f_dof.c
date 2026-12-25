#include "doppler/clib_common.h"
#include "doppler/detection/detection_core.h"
#include <math.h>

/* Regularized incomplete beta I_x(a,b) via the standard continued
 * fraction (modified Lentz), the same numeric-kernel class as marcum_q.
 * Setup-path accuracy target ~1e-12; the CF converges in tens of terms
 * for the (a, b, x) ranges a quantile solve visits, and in O(sqrt(a + b))
 * at worst, which the bound on the terms allows for at any int DOF. */
static double
betacf (double a, double b, double x)
{
  const double eps = 1e-15, fpmin = 1e-300;
  double       qab = a + b, qap = a + 1.0, qam = a - 1.0;
  double       c = 1.0, d = 1.0 - qab * x / qap;
  if (fabs (d) < fpmin)
    d = fpmin;
  d        = 1.0 / d;
  double h = d;
  for (int m = 1; m <= 200000; m++)
    {
      int    m2 = 2 * m;
      double aa = (double)m * (b - (double)m) * x
                  / ((qam + (double)m2) * (a + (double)m2));
      d         = 1.0 + aa * d;
      if (fabs (d) < fpmin)
        d = fpmin;
      c = 1.0 + aa / c;
      if (fabs (c) < fpmin)
        c = fpmin;
      d = 1.0 / d;
      h *= d * c;
      aa = -(a + (double)m) * (qab + (double)m) * x
           / ((a + (double)m2) * (qap + (double)m2));
      d  = 1.0 + aa * d;
      if (fabs (d) < fpmin)
        d = fpmin;
      c = 1.0 + aa / c;
      if (fabs (c) < fpmin)
        c = fpmin;
      d            = 1.0 / d;
      double delta = d * c;
      h *= delta;
      if (fabs (delta - 1.0) < eps)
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
  double lfront = dp_lgamma (a + b) - dp_lgamma (a) - dp_lgamma (b)
                  + a * log (x) + b * log (1.0 - x);
  if (x < (a + 1.0) / (a + b + 2.0))
    return exp (lfront) * betacf (a, b, x) / a;
  return 1.0 - exp (lfront) * betacf (b, a, 1.0 - x) / b;
}

double
dp_det_threshold_f_dof (double pfa, int d1, int d2)
{
  /* With X ~ chi2(d1) and Y ~ chi2(d2) independent, F = (X/d1)/(Y/d2) and
   * P(F > f) = P(Y/(X+Y) < x) = I_x(d2/2, d1/2) at x = d2/(d2 + d1 f), so
   * the quantile is a bisection on the regularized incomplete beta --
   * half-integer orders included, no even-DOF restriction. */
  if (!(pfa > 0.0 && pfa < 1.0) || d1 < 1 || d2 < 1)
    return NAN;
  const double a = 0.5 * (double)d2, b = 0.5 * (double)d1;
  /* I_x(a, b) is strictly increasing in x, so plain bisection is
   * unconditionally robust; 200 halvings reach ~1e-60 in x, far past double
   * precision. */
  double lo = 0.0, hi = 1.0;
  for (int i = 0; i < 200; i++)
    {
      double mid = 0.5 * (lo + hi);
      if (ibeta (a, b, mid) < pfa)
        lo = mid;
      else
        hi = mid;
    }
  double x = 0.5 * (lo + hi);
  return (double)d2 / (double)d1 * ((1.0 - x) / x);
}
