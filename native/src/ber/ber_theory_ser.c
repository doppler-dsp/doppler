/*
 * ber_theory_ser.c — ber module-level function. Implementation notes and
 * the measured consequences of getting each one wrong live on the
 * declaration in ber/ber_core.h.
 */
#include "doppler/ber/ber_core.h"
#include "doppler/mpsk/mpsk_core.h"
#include <math.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

double
dp_ber_theory_ser (int m, double esn0)
{
  /* An M without a closed form here has no answer, so NaN: falling through
     to another M's formula would fabricate one (#1913). dp_mpsk_bps() is the
     one list of supported M. */
  if (dp_mpsk_bps (m) == 0)
    return NAN;
  if (esn0 <= 0.0)
    return (m <= 2) ? 0.5 : 1.0 - 1.0 / (double)m;
  if (m <= 2)
    return dp_ber_qfunc (sqrt (2.0 * esn0));
  if (m == 4)
    return 2.0 * dp_ber_qfunc (sqrt (esn0));
  return 2.0 * dp_ber_qfunc (sqrt (2.0 * esn0) * sin (M_PI / 8.0));
}
