/* bench_dp_parallel_core.c -- what one fan-out costs, and whether it pays.
 *
 * The pool is a header primitive (doppler/dp_parallel.h), not a jm
 * component, so jm generates no benchmark for it; this one is registered
 * by hand in CMakeLists.txt beside bench_buffer_core.
 *
 * The first question is the overhead of a run, not the throughput of a body:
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
 *   pool_run[n=all,threads=all]     every helper offered one: the cost of
 *                                   waking them all
 *   pool_run[n=2,threads=all,parked]
 *                                   the first row after 1 ms idle, slept
 *                                   outside the timed region, so the helper
 *                                   it wakes is parked as between frames.
 *                                   More items have no such row: waking
 *                                   seven parked helpers moved by up to 5
 *                                   times between runs of one build, and
 *                                   the rod reports those as ranges
 *   parallel_for[n=T,threads=T]     dp_parallel_for() creates and joins its
 *                                   T - 1 helpers inside the call
 *   pool_create_destroy[threads=T]  the same threads, once in a pool's life
 *
 * The second is whether a fan-out pays. Four items of W dependent steps
 * each, on the caller alone (serial_for), on a pool of 4, and by
 * dp_parallel_for(): W = 1,000 is about a microsecond an item and W =
 * 100,000 about a hundred, one on each side of the break-even. Finding the
 * break-even is the rod's job (native/validation/dp_parallel_rod.c).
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

#define SLOTS 256 /* items a row may have: a cache line each */

static uint64_t slot[8 * SLOTS];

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

/* W dependent steps an item. The empty asm makes the compiler finish each
   step: unrolled, several of them fold into one multiply. */
static void
work (size_t i, void *ctx)
{
  const size_t steps = *(const size_t *)ctx;
  uint64_t     x     = (uint64_t)i + 1u;
  for (size_t k = 0; k < steps; k++)
    {
      x = x * 6364136223846793005u + 1442695040888963407u;
#if defined(__GNUC__) || defined(__clang__)
      __asm__ volatile ("" : "+r"(x));
#endif
    }
  slot[i * 8] = x;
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

#define PARKED_CALLS 5 /* runs per timed round, 1 ms idle before each */

static void
row_parked (jm_bench_t *b, const char *name, int threads, size_t n)
{
  static double t[ROUNDS];
  dp_pool_t    *p = dp_pool_create (threads);
  if (!p)
    {
      fprintf (stderr, "%s: dp_pool_create failed\n", name);
      return;
    }
  for (int r = 0; r < ROUNDS; r++)
    {
      t[r] = 0.0;
      for (int c = 0; c < PARKED_CALLS; c++)
        {
          dp_thread_sleep_us (1000);
          uint64_t t0 = jm_bench_now_ns ();
          dp_pool_run (p, n, body, NULL);
          t[r] += jm_bench_elapsed_sec (t0, jm_bench_now_ns ());
        }
      for (size_t i = 0; i < n; i++)
        sink += slot[i * 8];
    }
  dp_bench_record (b, name, t, ROUNDS, PARKED_CALLS, "call");
  dp_pool_destroy (p);
}

#define FOR_CALLS 10 /* each creates and joins its helpers */

static void
row_parallel_for (jm_bench_t *b, const char *name, int threads)
{
  static double t[ROUNDS];
  for (int r = 0; r < ROUNDS; r++)
    {
      uint64_t t0 = jm_bench_now_ns ();
      for (int c = 0; c < FOR_CALLS; c++)
        dp_parallel_for ((size_t)threads, body, NULL, threads);
      t[r] = jm_bench_elapsed_sec (t0, jm_bench_now_ns ());
      for (int i = 0; i < threads; i++)
        sink += slot[i * 8];
    }
  dp_bench_record (b, name, t, ROUNDS, FOR_CALLS, "call");
}

static void
row_lifecycle (jm_bench_t *b, const char *name, int threads)
{
  static double t[ROUNDS];
  for (int r = 0; r < ROUNDS; r++)
    {
      uint64_t t0 = jm_bench_now_ns ();
      dp_pool_destroy (dp_pool_create (threads));
      t[r] = jm_bench_elapsed_sec (t0, jm_bench_now_ns ());
    }
  dp_bench_record (b, name, t, ROUNDS, 1, "call");
}

#define ITEMS 4 /* of the work rows, and their threads */

/* The same work three ways, alternating inside a round so that a change of
   clock lands on all of them. */
static void
rows_work (jm_bench_t *b, size_t steps, int calls)
{
  static double t[3][ROUNDS];
  char          name[64];
  dp_pool_t    *p = dp_pool_create (ITEMS);
  if (!p)
    {
      fprintf (stderr, "work rows: dp_pool_create failed\n");
      return;
    }
  for (int r = 0; r < ROUNDS; r++)
    for (int how = 0; how < 3; how++)
      {
        uint64_t t0 = jm_bench_now_ns ();
        for (int c = 0; c < calls; c++)
          if (how == 2)
            dp_parallel_for (ITEMS, work, &steps, ITEMS);
          else /* a NULL pool is the serial loop */
            dp_pool_run (how ? p : NULL, ITEMS, work, &steps);
        t[how][r] = jm_bench_elapsed_sec (t0, jm_bench_now_ns ());
        for (size_t i = 0; i < ITEMS; i++)
          sink += slot[i * 8];
      }
  (void)snprintf (name, sizeof name, "serial_for[n=4,steps=%zu]", steps);
  dp_bench_record (b, name, t[0], ROUNDS, (size_t)calls, "call");
  (void)snprintf (name, sizeof name, "pool_run[n=4,threads=4,steps=%zu]",
                  steps);
  dp_bench_record (b, name, t[1], ROUNDS, (size_t)calls, "call");
  (void)snprintf (name, sizeof name, "parallel_for[n=4,threads=4,steps=%zu]",
                  steps);
  dp_bench_record (b, name, t[2], ROUNDS, (size_t)calls, "call");
  dp_pool_destroy (p);
}

int
main (void)
{
  jm_bench_t bench = { 0 };
  const int  cores = dp_cpu_count ();
  const int  all   = cores < SLOTS ? cores : SLOTS;
  printf ("=== dp_parallel (fan-out cost) benchmark ===\n");
  printf ("%d calls per round, minimum over %d rounds\n\n", CALLS, ROUNDS);
  row (&bench, "pool_run[n=2,threads=all]", 0, 2);
  row (&bench, "pool_run[n=2,threads=2]", 2, 2);
  row (&bench, "pool_run[n=8,threads=8]", 8, 8);
  row (&bench, "pool_run[n=all,threads=all]", all, (size_t)all);
  row_parked (&bench, "pool_run[n=2,threads=all,parked]", all, 2);
  row_parallel_for (&bench, "parallel_for[n=2,threads=2]", 2);
  row_parallel_for (&bench, "parallel_for[n=8,threads=8]", 8);
  row_parallel_for (&bench, "parallel_for[n=all,threads=all]", all);
  rows_work (&bench, 1000, 100);
  rows_work (&bench, 100000, 5);
  row_lifecycle (&bench, "pool_create_destroy[threads=2]", 2);
  row_lifecycle (&bench, "pool_create_destroy[threads=8]", 8);
  row_lifecycle (&bench, "pool_create_destroy[threads=all]", all);
  jm_bench_write_json (&bench, "dp_parallel");
  return 0;
}
