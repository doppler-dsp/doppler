/* bench_estimation_core.c — the estimation module's one free function
 * (gh-1034), as a C caller pays for it.
 *
 * dp_timing_mcrb() is a closed form: its callers (the estimator's
 * validator, the gallery's curves, a receiver sizing a block) make one
 * call a design point. It lives in its own translation unit so the
 * Python face calls the same code, so a C caller cannot inline it, and
 * this row is the price of one call, pow() included.
 */
#include "doppler/RateConverter/RateConverter_core.h"
#include "doppler/estimation/estimation_core.h"
#include "jm_bench.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#define BENCH_N 65536
#define ITERATIONS 200

int
main (void)
{
  jm_bench_t _bench = { 0 };

  printf ("=== estimation benchmark ===\n");
  printf ("block = %d calls,  %d iterations\n\n", BENCH_N, ITERATIONS);

  uint64_t t0, t1;
  double   times[ITERATIONS];
  /* The Es/N0 walks, so pow() is not folded; both pulses are taken. The
   * accumulator is volatile so the loop's result is kept. */
  volatile double sink = 0.0;

  for (int r = 0; r < ITERATIONS; r++)
    {
      t0         = jm_bench_now_ns ();
      double acc = 0.0;
      for (int i = 0; i < BENCH_N; i++)
        acc += dp_timing_mcrb ((i & 1) ? DP_RC_PULSE_RRC : DP_RC_PULSE_IANDD, 0.35,
                               4.3, 0.001 * (double)(i % 4096), 128.0);
      sink     = acc;
      t1       = jm_bench_now_ns ();
      times[r] = jm_bench_elapsed_sec (t0, t1);
    }
  jm_bench_add_unit (&_bench, "timing_mcrb (one call, not inlinable)", times,
                     ITERATIONS, BENCH_N, JM_BENCH_CALL);

  (void)sink;
  jm_bench_write_json (&_bench, "estimation");
  return 0;
}
