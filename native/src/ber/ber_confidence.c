/*
 * ber_confidence.c — ber module-level function: the interval for a run that
 * stopped on an error count. The law and its quantiles are on the declaration
 * in ber/ber_core.h.
 */
#include "doppler/ber/ber_core.h"
#include "doppler/detection/detection_core.h"
#include <limits.h>
#include <math.h>

dp_rate_interval_t
dp_ber_confidence (size_t errors, size_t symbols, double conf)
{
  dp_rate_interval_t c;
  double             alpha, eta;
  int                r;

  if (!(conf > 0.0) || !(conf < 1.0))
    conf = DP_BER_CONF;
  alpha     = 1.0 - conf;
  c.p_hat   = NAN;
  c.lo      = 0.0;
  c.hi      = 1.0;
  c.rel     = INFINITY;
  c.conf    = conf;
  c.errors  = errors;
  c.symbols = symbols;
  if (symbols == 0)
    return c;
  if (errors == 0)
    {
      /* Exact one-sided: P(0 errors) = (1-p)^N <= alpha <=> p <= -ln(a)/N,
         which is det_threshold(alpha)^2 / 2 over N. */
      eta     = dp_det_threshold (alpha);
      c.p_hat = 0.0;
      c.hi    = fmin (0.5 * eta * eta / (double)symbols, 1.0);
      return c;
    }
  r    = (errors > (size_t)INT_MAX) ? INT_MAX : (int)errors;
  eta  = dp_det_threshold_noncoherent (1.0 - 0.5 * alpha, r);
  c.lo = 0.5 * eta * eta / (double)symbols;
  eta  = dp_det_threshold_noncoherent (0.5 * alpha, r);
  /* The Gamma law does not know a rate stops at 1; no true rate is lost by
     stopping there (doppler#4120). */
  c.hi  = fmin (0.5 * eta * eta / (double)symbols, 1.0);
  c.rel = 1.0 / sqrt ((double)errors);
  /* The unbiased estimator degenerates to exactly 0 at r = 1, which would be
     actively misleading beside a non-zero interval; fall back to the naive
     rate there and let rel = 1.0 say how little it is worth. */
  c.p_hat = (errors >= 2 && symbols >= 2)
                ? (double)(errors - 1) / (double)(symbols - 1)
                : (double)errors / (double)symbols;
  return c;
}
