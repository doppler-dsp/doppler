#include "doppler/detection/detection_core.h"

/* Block lock sizing for a two-sample (on-time and mid) statistic. The
 * Gaussian sizing is the shared library's; this file only assembles the
 * three numbers the lock needs, so a loop does not carry its own copy. */

int
dp_det_size_onmid (double mean, double var, double pfa, double pd,
                   double budget, dp_det_onmid_t *out)
{
  if (out == NULL)
    return DP_ERR_INVALID;
  if (!(mean > 0.0) || !(var > 0.0))
    return DP_ERR_INVALID;
  if (!(pfa > 0.0 && pfa < 1.0) || !(pd > pfa && pd < 1.0))
    return DP_ERR_INVALID;
  if (!(budget > 0.0 && budget < 1.0))
    return DP_ERR_INVALID;

  int avgs = dp_det_dwell_gauss (mean, var, pd, pfa);
  if (avgs < 1)
    return DP_ERR_INVALID;

  out->avgs      = (size_t)avgs;
  out->threshold = dp_det_threshold_gauss (mean, pd, pfa);
  out->n_up      = (uint32_t)dp_det_verify_count (pfa, budget);
  out->n_down    = (uint32_t)dp_det_verify_count (1.0 - pd, budget);
  return DP_OK;
}
