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
  if (pulse == DP_RC_PULSE_RRC)
    {
      if (!(beta >= 0.0 && beta <= 1.0))
        return NAN;
      /* |G|^2 is a raised cosine: its second moment over its area */
      xi = 1.0 / 12.0 + beta * beta * (0.25 - 2.0 / (pi * pi));
    }
  else if (pulse == DP_RC_PULSE_IANDD)
    {
      if (!(sps > 0.0) || !isfinite (sps))
        return NAN;
      /* a rectangle averaged over sample intervals 1/sps wide: only the
         two samples a symbol edge falls in carry slope, sps each per
         symbol of shift, so integral |g'|^2 = 2 sps against the
         TRANSMITTED symbol's unit energy, which Es/N0 is referenced to.
         The averaging keeps 1 - 1/(3 sps) of that energy on average,
         but the noise is not scaled to it, so it does not enter. */
      xi = 2.0 * sps / (4.0 * pi * pi);
    }
  else
    return NAN;
  const double gamma = pow (10.0, esn0_db / 10.0);
  return 1.0 / (8.0 * pi * pi * xi * symbols * gamma);
}
