#include "doppler/clib_common.h"
#include "doppler/detection/detection_core.h"

int
dp_det_ratio_lock_len (double gamma, double phase_var, double pfa, double pd,
                       double max_threshold, int max_n)
{
  if (!(max_threshold > 0.0))
    return 0;
  /* 0 here is an argument out of range, or no block that detects. */
  int hi = dp_det_ratio_block_len (gamma, phase_var, pfa, pd, max_n);
  if (hi == 0 || dp_det_ratio_threshold (pfa, hi) <= max_threshold)
    return hi;
  /* The threshold falls as the block grows: double, then bisect. */
  int lo = hi; /* its threshold is too high */
  do
    {
      if (hi >= max_n)
        return 0;
      lo = hi;
      hi = hi > max_n / 2 ? max_n : 2 * hi;
    }
  while (dp_det_ratio_threshold (pfa, hi) > max_threshold);
  while (hi - lo > 1)
    {
      const int mid = lo + (hi - lo) / 2;
      if (dp_det_ratio_threshold (pfa, mid) <= max_threshold)
        hi = mid;
      else
        lo = mid;
    }
  return hi;
}
