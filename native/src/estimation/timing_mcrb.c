/*
 * timing_mcrb.c — the modified Cramér-Rao bound on symbol timing
 * (docs/design/timing-estimator.md, 4.5).
 */
#include "doppler/RateConverter/RateConverter_core.h"
#include "doppler/estimation/estimation_core.h"

#include <math.h>

double
dp_timing_mcrb (int pulse, double beta, double sps, double esn0_db,
                double symbols)
{
  /* Written as !(x > y) so a NaN argument is refused, not accepted. */
  if (!(symbols > 0.0) || !isfinite (symbols) || !isfinite (esn0_db))
    return NAN;
  const double pi = 3.14159265358979323846;
  double       xi = 0.0;
  if (pulse == RC_PULSE_RRC)
    {
      if (!(beta >= 0.0 && beta <= 1.0))
        return NAN;
      /* |G|^2 is a raised cosine: its second moment over its area */
      xi = 1.0 / 12.0 + beta * beta * (0.25 - 2.0 / (pi * pi));
    }
  else if (pulse == RC_PULSE_IANDD)
    {
      if (!(sps > 0.0) || !isfinite (sps))
        return NAN;
      /* a rectangle averaged over sample intervals 1/sps wide is a
         trapezoid: two ramps of slope sps and width 1/sps give
         integral |g'|^2 = 2 sps, and integral |g|^2 = 1 - 1/(3 sps) */
      xi = 2.0 * sps / (4.0 * pi * pi * (1.0 - 1.0 / (3.0 * sps)));
    }
  else
    return NAN;
  const double gamma = pow (10.0, esn0_db / 10.0);
  return 1.0 / (8.0 * pi * pi * xi * symbols * gamma);
}
