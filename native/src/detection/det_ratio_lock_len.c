#include "det_ratio_private.h"
#include "doppler/clib_common.h"
#include "doppler/detection/detection_core.h"

int
dp_det_ratio_lock_len (double gamma, double phase_var, double pfa, double pd,
                       double max_threshold, int max_n)
{
  if (!(max_threshold > 0.0))
    return 0;
  /* The least block whose threshold is allowed comes first: the threshold is
     far cheaper than the probability, and rules the shorter blocks out. It
     falls as the block grows: double, then bisect. A NaN, from a pfa out of
     range, is never allowed. */
  int lo = 1, hi = 2;
  while (!(dp_det_ratio_threshold (pfa, hi) <= max_threshold))
    {
      if (hi >= max_n)
        return 0;
      lo = hi;
      hi = hi > max_n / 2 ? max_n : 2 * hi;
    }
  while (hi - lo > 1)
    {
      const int mid = lo + (hi - lo) / 2;
      if (dp_det_ratio_threshold (pfa, mid) <= max_threshold)
        hi = mid;
      else
        lo = mid;
    }
  return dp__det_ratio_len_from (hi, gamma, phase_var, pfa, pd, max_n);
}
