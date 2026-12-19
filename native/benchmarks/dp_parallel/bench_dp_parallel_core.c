/* bench_dp_parallel_core.c -- what one dp_pool_run() costs.
 *
 * The pool is a header primitive (doppler/dp_parallel.h), not a jm
 * component, so jm generates no benchmark for it; this one is registered
 * by hand in CMakeLists.txt beside bench_buffer_core.
 *
 * The question is the overhead of a run, not the throughput of a body:
 * each item does 32 dependent multiply-adds, far less than a wake, so a
 * row's time per call is what the pool adds to hand n items out, wake the
 * helpers that take them, and wait for them to finish.
 *
 *   pool_run[n=2,threads=all]  2 items on a pool of every logical core:
 *                              one helper is enough, and the row says
 *                              what the helpers that are not needed cost
 *   pool_run[n=2,threads=2]    2 items on a pool of 2: the floor the row
 *                              above should approach
 *   pool_run[n=8,threads=8]    8 items on a pool of 8, each helper
 *                              offered one: the control, which waking
 *                              fewer helpers must not slow
 *
 * With items this small the caller can drain a whole run before a helper
 * it woke is running, and a pool that does not wait for such a helper then
 * times the caller winning that race, not a hand-off.
 *
 * Read with `make bench-ab`; the threads=all row is not comparable across
 * machines, since "all" is that machine's core count. A pool that the box
 * refuses some threads still runs (the caller counts as one), and the
 * granted count is printed beside each row.
 */
#include "doppler/dp_parallel.h"
#include "dp_bench.h"
#include <stdint.h>
#include <stdio.h>

#define ROUNDS 100
#define CALLS 1000 /* runs per timed round */

static uint64_t slot[64];

/* Every round's results go here: an item whose result nothing read was
   compiled to a bare `ret`, and the rows timed an empty body. */
static volatile uint64_t sink;

static void
body (size_t i, void *ctx)
{
  (void)ctx;
  uint64_t x = (uint64_t)i + 1u;
  for (int k = 0; k < 32; k++) /* a dependent chain the compiler keeps */
    x = x * 6364136223846793005u + 1442695040888963407u;
  slot[i * 8] = x; /* a cache line per item: no false sharing */
}

static void
row (jm_bench_t *b, const char *name, int threads, size_t n)
{
  static double t[ROUNDS];
  dp_pool_t    *p = dp_pool_create (threads);
  if (!p)
    {
      fprintf (stderr, "%s: dp_pool_create failed\n", name);
      return;
    }
  for (int c = 0; c < CALLS; c++) /* warm: helpers created and parked */
    dp_pool_run (p, n, body, NULL);
  for (int r = 0; r < ROUNDS; r++)
    {
      uint64_t t0 = jm_bench_now_ns ();
      for (int c = 0; c < CALLS; c++)
        dp_pool_run (p, n, body, NULL);
      t[r] = jm_bench_elapsed_sec (t0, jm_bench_now_ns ());
      for (size_t i = 0; i < n; i++)
        sink += slot[i * 8];
    }
  printf ("  (pool granted %d thread(s))\n", dp_pool_threads (p));
  dp_bench_record (b, name, t, ROUNDS, CALLS, "call");
  dp_pool_destroy (p);
}

int
main (void)
{
  jm_bench_t bench = { 0 };
  printf ("=== dp_parallel (pool run overhead) benchmark ===\n");
  printf ("%d calls per round, minimum over %d rounds\n\n", CALLS, ROUNDS);
  row (&bench, "pool_run[n=2,threads=all]", 0, 2);
  row (&bench, "pool_run[n=2,threads=2]", 2, 2);
  row (&bench, "pool_run[n=8,threads=8]", 8, 8);
  jm_bench_write_json (&bench, "dp_parallel");
  return 0;
}
