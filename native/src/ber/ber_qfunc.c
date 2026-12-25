/*
 * ber_qfunc.c — ber module-level function: the Gaussian tail the theory
 * curves share.
 */
#include "doppler/ber/ber_core.h"
#include <math.h>

double
dp_ber_qfunc (double x)
{
  return 0.5 * erfc (x / sqrt (2.0));
}
