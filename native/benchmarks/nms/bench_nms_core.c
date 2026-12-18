/* bench_nms_core.c — no step() to benchmark */
#include "doppler/nms/nms_core.h"
#include "jm_bench.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#define BENCH_N 65536
#define ITERATIONS 200

int
main (void)
{
  dp_nms_state_t *obj    = dp_nms_create (0, -INFINITY);
  jm_bench_t      _bench = { 0 };

  printf ("=== nms benchmark ===\n");
  /* gh-806: "methods below" was a promise, not a fact -- a component whose
   * methods are all variable_output / out_type / varargs / codec has no
   * benchable shape among them, and this line read as though it did.  What
   * actually got measured is reported by jm_bench_write_json(). */
  printf ("  (no step())\n");
  printf ("block = %d samples,  %d iterations\n\n", BENCH_N, ITERATIONS);

  /* TODO: benchmark this component.
   * jm did not generate a timing loop: this component has no
   * step() and no methods, so there is nothing it could time for
   * you.
   *
   * The pattern — uncomment and adapt. `jm_bench_add` is what puts a
   * measurement into the JSON; without one this target writes an empty
   * "benchmarks": [] array.
   *
   * The clock and the elapsed helper come from `jm_bench.h`, which this
   * file already includes — do not redefine them (gh-1341).
   *
   *   uint64_t t0, t1;
   *   double times[ITERATIONS];
   *   for (int r = 0; r < ITERATIONS; r++) {
   *       t0 = jm_bench_now_ns();
   *       ... call the method BENCH_N times ...
   *       t1 = jm_bench_now_ns();
   *       times[r] = jm_bench_elapsed_sec(t0, t1);
   *   }
   *   jm_bench_add_unit(&_bench, "<name>", times, ITERATIONS, BENCH_N,
   *                     JM_BENCH_CALL);
   *
   * The last argument says what one of BENCH_N is: JM_BENCH_CALL for
   * BENCH_N calls, JM_BENCH_SAMPLE for a call over BENCH_N samples,
   * JM_BENCH_FRAME, or a word of your own such as "bin" (gh-2282).
   */

  jm_bench_write_json (&_bench, "nms");
  dp_nms_destroy (obj);
  return 0;
}
