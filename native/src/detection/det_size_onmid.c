#include "doppler/detection/detection_core.h"

/* Block lock sizing for a two-sample (on-time and mid) statistic. The
 * Gaussian sizing is the shared library's; this file only assembles the
 * three numbers the lock needs, so a loop does not carry its own copy. */

dp_det_onmid_t
dp_det_size_onmid (double mean, double var, double pfa, double pd,
                   double budget)
{
  dp_det_onmid_t z = { 0, 0.0, 0, 0 };
  if (!(mean > 0.0) || !(var > 0.0))
    return z;
  if (!(pfa > 0.0 && pfa < 1.0) || !(pd > pfa && pd < 1.0))
    return z;
  if (!(budget > 0.0 && budget < 1.0))
    return z;

  int avgs = dp_det_dwell_gauss (mean, var, pd, pfa);
  if (avgs < 1)
    return z;

  z.avgs      = (size_t)avgs;
  z.threshold = dp_det_threshold_gauss (mean, pd, pfa);
  z.n_up      = (uint32_t)dp_det_verify_count (pfa, budget);
  z.n_down    = (uint32_t)dp_det_verify_count (1.0 - pd, budget);
  return z;
}
