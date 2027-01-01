/* bench_dp_live_core.c — what publishing costs, for the values of ten
 * receivers with 256 octets in their last frame.
 *
 *   set[k=10]   every value set, and dp_live_send() when it is not time: what
 *               each push pays
 *   send[k=10]  the message made and put in the file: five times a second
 *   read[k=10]  a viewer's copy of it
 */
#include "doppler/dp_live/dp_live_core.h"
#include "jm_bench.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The file's own functions: dp_live_send() makes a message only when it is
   time to, and a benchmark doesn't wait. */
#include "../src/dp_live/dp_live_private.h"

#define ITEMS 10u
#define CALLS 100
#define ITERATIONS 100

static char text[DP_LIVE_MAX_BYTES];

static void
set_all (dp_live_t *live, double v)
{
  static const char *const NAME[]
      = { "since", "doppler", "code_phase", "passed", "failed" };
  for (size_t i = 0; i < ITEMS; i++)
    {
      dp_live_t *at = dp_live_item (live, "rx", i);
      dp_live_set_text (at, "lock", "yes");
      dp__live_set_mean (at, "cn0", 44.0 + v);
      dp__live_set_mean (at, "esn0", 9.0 + v);
      for (size_t k = 0; k < sizeof NAME / sizeof *NAME; k++)
        dp_live_set (at, NAME[k], v + (double)k);
    }
  dp_live_set (live, "carrier", 2.2);
}

int
main (void)
{
  static double t[3][ITERATIONS];
  static char   data[513];
  jm_bench_t    _bench = { 0 };
  volatile long sink   = 0;
  const char   *why    = NULL;
  dp_live_t    *live   = dp__live_create_why ("bench", &why);
  if (!live)
    return 1;
  memset (data, 'a', sizeof data - 1);
  set_all (live, 0.0);
  for (size_t i = 0; i < ITEMS; i++)
    dp_live_set_text (dp_live_item (live, "rx", i), "frame.data", data);

  for (int r = 0; r < ITERATIONS; r++)
    {
      dp__live_send_now (live);
      uint64_t t0 = jm_bench_now_ns ();
      for (int i = 0; i < CALLS; i++)
        {
          set_all (live, (double)i);
          sink += dp_live_send (live);
        }
      t[0][r] = jm_bench_elapsed_sec (t0, jm_bench_now_ns ());
      t0      = jm_bench_now_ns ();
      for (int i = 0; i < CALLS; i++)
        sink += dp__live_send_now (live);
      t[1][r] = jm_bench_elapsed_sec (t0, jm_bench_now_ns ());
      t0      = jm_bench_now_ns ();
      for (int i = 0; i < CALLS; i++)
        sink += (long)dp_live_read (live, text, sizeof text);
      t[2][r] = jm_bench_elapsed_sec (t0, jm_bench_now_ns ());
    }
  if (dp_live_read (live, text, sizeof text) < ITEMS * sizeof data)
    return 1;

  static const char *names[3] = { "set[k=10]", "send[k=10]", "read[k=10]" };
  printf ("=== dp_live benchmark ===\n");
  for (int b = 0; b < 3; b++)
    {
      double best = t[b][0];
      for (int r = 1; r < ITERATIONS; r++)
        best = t[b][r] < best ? t[b][r] : best;
      jm_bench_add_unit (&_bench, names[b], t[b], ITERATIONS, CALLS, "call");
      printf ("  %-12s %8.2f us/call\n", names[b], best / CALLS * 1e6);
    }
  (void)sink;
  dp_live_destroy (live);
  jm_bench_write_json (&_bench, "dp_live");
  return 0;
}
