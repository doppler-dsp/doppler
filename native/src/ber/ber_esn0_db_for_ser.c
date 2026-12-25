/*
 * ber_esn0_db_for_ser.c — ber module-level function. Implementation notes and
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
dp_ber_esn0_db_for_ser (int m, double ser)
{
  double lo = -10.0, hi = 40.0;
  /* Checked here, not left to dp_ber_theory_ser's NaN: every comparison with
     a NaN bound is false, so the range test below would pass it and the
     bisection would walk down to -10 dB -- a fabricated answer (#1913). */
  if (dp_mpsk_bps (m) == 0)
    return NAN;
  /* Outside the bracket there is no Es/N0 in [-10, 40] dB that produces the
     rate, so there is no answer to clamp to: NaN, never a bracket end. The
     endpoints themselves are in-bracket and go through the bisection. */
  if (!(ser > 0.0) || ser > dp_ber_theory_ser (m, pow (10.0, lo / 10.0))
      || ser < dp_ber_theory_ser (m, pow (10.0, hi / 10.0)))
    return NAN;
  for (int i = 0; i < 200; i++)
    {
      double mid = 0.5 * (lo + hi);
      if (dp_ber_theory_ser (m, pow (10.0, mid / 10.0)) > ser)
        lo = mid;
      else
        hi = mid;
    }
  return 0.5 * (lo + hi);
}
