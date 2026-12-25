#include "doppler/detection/detection_core.h"
#include <math.h>

/* The Wilson score interval: the rates p at which the normal approximation
   to the count, with p's OWN variance, puts the count at the quantile z. */
dp_det_rate_t
dp_det_rate_interval (double successes, double trials, double conf)
{
  dp_det_rate_t r;
  if (!(conf > 0.0) || !(conf < 1.0))
    conf = 0.95;
  r.p_hat     = NAN;
  r.lo        = 0.0;
  r.hi        = 1.0;
  r.conf      = conf;
  r.successes = successes;
  r.trials    = trials;
  if (!(successes >= 0.0) || !(successes <= trials) || isinf (trials))
    {
      r.lo = r.hi = NAN;
      return r;
    }
  if (trials == 0.0)
    return r;
  const double z   = dp_det_q_inv (0.5 * (1.0 - conf));
  const double z2  = z * z;
  const double p   = successes / trials;
  const double den = 1.0 + z2 / trials;
  const double mid = (p + z2 / (2.0 * trials)) / den;
  const double half
      = z * sqrt (p * (1.0 - p) / trials + z2 / (4.0 * trials * trials)) / den;
  r.p_hat = p;
  /* The ends are exact at none and all; rounding must not move them. */
  r.lo = successes == 0.0 ? 0.0 : fmax (mid - half, 0.0);
  r.hi = successes == trials ? 1.0 : fmin (mid + half, 1.0);
  return r;
}
