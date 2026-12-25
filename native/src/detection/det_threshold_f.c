#include "doppler/clib_common.h"
#include "doppler/detection/detection_core.h"

double
dp_det_threshold_f (double pfa, int n)
{
  /* Upper quantile of F(n, n): the exact H0 law of a ratio-of-equal-DOF
   * chi-square statistic whose noise reference is ESTIMATED from the same
   * number of samples as the signal sum — the burst lock test's law.  A
   * chi-square gate (det_threshold_noncoherent) assumes a KNOWN noise
   * power and realizes tens of times the priced pfa here, because the
   * denominator's fluctuation fattens the ratio's tail. */
  return dp_det_threshold_f_dof (pfa, n, n);
}
