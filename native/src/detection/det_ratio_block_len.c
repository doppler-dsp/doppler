#include "det_ratio_private.h"
#include "doppler/clib_common.h"
#include "doppler/detection/detection_core.h"
#include <math.h>

int
dp__det_ratio_len_from (int n0, double gamma, double phase_var, double pfa,
                        double pd, int max_n)
{
  if (!(isfinite (gamma) && gamma > 0.0)
      || !(isfinite (phase_var) && phase_var >= 0.0)
      || !(pfa > 0.0 && pfa < 1.0) || !(pd > 0.0 && pd < 1.0) || n0 < 1
      || max_n < n0)
    return 0;
  /* The probability rises with n (the threshold falls toward 0 and the
     block's spread with it): go up in steps that double to a length that
     reaches pd, then bisect for the least. n0 is often the answer or near
     it, and each probability is a quadrature. */
  /* A NaN (outside dp_det_ratio_pd()'s domain) reaches nothing: written
     as !(>=) so it never reads as reached. */
  int lo = n0 - 1, hi = n0;
  for (int step = 1; !(dp_det_ratio_pd (hi, pfa, gamma, phase_var) >= pd);)
    {
      if (hi >= max_n)
        return 0;
      lo = hi;
      hi = step > max_n - hi ? max_n : hi + step;
      step *= step > max_n / 2 ? 1 : 2;
    }
  while (hi - lo > 1)
    {
      const int mid = lo + (hi - lo) / 2;
      if (dp_det_ratio_pd (mid, pfa, gamma, phase_var) >= pd)
        hi = mid;
      else
        lo = mid;
    }
  return hi;
}

int
dp_det_ratio_block_len (double gamma, double phase_var, double pfa, double pd,
                        int max_n)
{
  return dp__det_ratio_len_from (2, gamma, phase_var, pfa, pd, max_n);
}
