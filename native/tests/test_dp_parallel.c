/* test_dp_parallel.c — the parallel-for and the persistent pool keep one
 * contract: every index to exactly one worker, the result bit-identical to
 * the serial loop, the range always completed, the caller draining
 * alongside. The pool adds: helpers created once and reused across runs,
 * a pool of one (and a NULL pool) running everything on the caller, and a
 * clean stop. Runs under TSan in the C suite (make test-tsan). */
#include "doppler/dp_parallel.h"
#include "dp_rng_test.h"
#include "dp_test.h"
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef struct
{
  uint64_t   *out;   /* per-index output: a distinct slot per i         */
  atomic_int *calls; /* per-index call count: must end at exactly one   */
  atomic_int  live;  /* bodies running right now, for the peak below    */
  atomic_int  peak;
  size_t      n;
} work_t;

static uint64_t
f (size_t i)
{
  /* deliberately cheap per item; the slow tail is where the time goes */
  uint64_t x = (uint64_t)i * 2654435761u + 12345u; /* nonzero seed */
  for (int k = 0; k < 200; k++) /* enough work to make the fan real */
    (void)dp_xs64 (&x);
  return x;
}

static void
body (size_t i, void *ctx)
{
  work_t *w = (work_t *)ctx;
  int     l = atomic_fetch_add (&w->live, 1) + 1;
  int     p = atomic_load (&w->peak);
  while (l > p && !atomic_compare_exchange_weak (&w->peak, &p, l))
    ;
  uint64_t v = f (i);
  /* The tail of the range is slow, so a helper is still inside its last
     item when a caller that did not wait for the helpers returns -- the
     missing join shows as an unwritten slot, not as luck. */
  if (i + 8 >= w->n)
    for (int k = 0; k < 400; k++)
      v ^= f (i + (size_t)k);
  w->out[i] = v;
  atomic_fetch_add (&w->calls[i], 1);
  atomic_fetch_sub (&w->live, 1);
}

static uint64_t
expect (size_t i, size_t n)
{
  uint64_t v = f (i);
  if (i + 8 >= n)
    for (int k = 0; k < 400; k++)
      v ^= f (i + (size_t)k);
  return v;
}

static int
run_and_check (const char *what, dp_pool_t *pool, int use_pool,
               int max_threads, size_t n, const uint64_t *ref)
{
  (void)ref; /* the expectation depends on n: computed per call below */
  uint64_t   *out   = (uint64_t *)calloc (n ? n : 1, sizeof *out);
  atomic_int *calls = (atomic_int *)calloc (n ? n : 1, sizeof *calls);
  work_t      w     = { out, calls, 0, 0, n };
  if (use_pool)
    dp_pool_run (pool, n, body, &w);
  else
    dp_parallel_for (n, body, &w, max_threads);
  /* The contract's first clause: return only once all n have completed --
     so nothing is still inside body() when the call comes back. */
  DP_CHECK_MSG (atomic_load (&w.live) == 0,
                "no body is still running when the fan returns");
  int once = 1, same = 1;
  for (size_t i = 0; i < n; i++)
    {
      if (atomic_load (&calls[i]) != 1)
        once = 0;
      if (out[i] != expect (i, n))
        same = 0;
    }
  DP_CHECK_MSG (once, what);
  DP_CHECK_MSG (same, what);
  int peak = atomic_load (&w.peak);
  free (out);
  free (calls);
  return peak;
}

/* ── a run wakes only the helpers it can use ──────────────────────────────
 * On a pool of 8 (7 helpers), whatever the runner's core count: a run of n
 * items uses at most min(n - 1, 7) helpers, counted by the pool itself
 * (joined) and by the distinct threads that ran a body; every index is
 * called once; and no body is still running, or starts, once the run has
 * returned (the sentinel), across runs alternating small and large n. */
static _Thread_local char tl_tag; /* its address names the thread */

typedef struct
{
  atomic_int  calls[64];
  const void *who[64];
  atomic_int  nwho;
  atomic_int  open; /* 1 while dp_pool_run() has not returned */
  atomic_int  late; /* bodies that ran with open == 0          */
} wake_t;

static dp_mutex_t who_mu; /* guards a run's who[] and nwho */

static void
wake_body (size_t i, void *ctx)
{
  wake_t *w = (wake_t *)ctx;
  if (!atomic_load (&w->open))
    atomic_fetch_add (&w->late, 1);
  uint64_t x = (uint64_t)i + 1u;
  for (int k = 0; k < 2000; k++) /* long enough for helpers to take items */
    (void)dp_xs64 (&x);
  const void *me = &tl_tag;
  dp_mutex_lock (&who_mu);
  int seen = 0;
  for (int k = 0; k < atomic_load (&w->nwho); k++)
    if (w->who[k] == me)
      seen = 1;
  if (!seen)
    w->who[atomic_fetch_add (&w->nwho, 1)] = me;
  dp_mutex_unlock (&who_mu);
  atomic_fetch_add (&w->calls[i], 1);
  if (!atomic_load (&w->open))
    atomic_fetch_add (&w->late, 1);
}

/* Runs that returned with a slot released: its signalled helper wakes
   after the return, during whatever run comes next. */
static int released;

/* One run of n on p, checked; returns 0 when every check held.  A helper
   woken late for a slot the previous run released must not join that run
   after it returned: if it did, its body would land in THIS run's counts
   (calls[i] != 1, more slots or threads than this n allows, or a body
   seen after return), so the checks below catch it on the next run. */
static int
wake_run (dp_pool_t *p, size_t n)
{
  static wake_t w;
  memset (&w, 0, sizeof w);
  atomic_store (&w.open, 1);
  dp_pool_run (p, n, wake_body, &w);
  atomic_store (&w.open, 0);
  const int use = (size_t)p->helpers < n - 1 ? p->helpers : (int)(n - 1);
  int       bad = 0;
  for (size_t i = 0; i < n; i++)
    bad += atomic_load (&w.calls[i]) != 1;
  dp_mutex_lock (&p->mu);
  const int joined = p->joined, want = p->want;
  dp_mutex_unlock (&p->mu);
  bad += joined > use;
  released += want < use;
  bad += atomic_load (&w.nwho) > use + 1;
  bad += atomic_load (&w.late) != 0;
  return bad;
}

static int
test_wake_needed (void)
{
  dp_mutex_init (&who_mu);
  dp_pool_t *p = dp_pool_create (8);
  DP_REQUIRE (p != NULL);
  if (dp_pool_threads (p) != 8)
    {
      printf ("  SKIP wake tests: the box granted %d of 8 pool threads\n",
              dp_pool_threads (p));
      dp_pool_destroy (p);
      return 0;
    }
  static const size_t ns[] = { 2, 3, 5, 7, 8, 12, 40 };
  int                 bad  = 0;
  for (size_t k = 0; k < sizeof ns / sizeof *ns; k++)
    bad += wake_run (p, ns[k]);
  DP_CHECK_MSG (bad == 0, "a run of n uses at most min(n - 1, helpers) "
                          "helpers, each index once");
  /* runs back to back, small and large: the slot count alone separates
     them (no generation counter).  A helper may take two slots of one run,
     so the checks are on slots (joined) and distinct threads, never on
     each helper joining once. */
  int alt  = 0;
  released = 0;
  for (int r = 0; r < 1000; r++)
    alt += wake_run (p, (r & 1) ? 12 : 2);
  DP_CHECK_MSG (alt == 0, "1000 runs alternating n = 2 and n = 12: each "
                          "index once, no helper over the count, no body "
                          "after the run returned");
  printf ("  late wakers: %d of 1000 runs returned with a slot released, "
          "its helper waking during the next run of the other n\n",
          released);
  (void)wake_run (p, 2);
  dp_pool_destroy (p); /* parked helpers never woken still exit, or hang */
  dp_mutex_destroy (&who_mu);
  return 0;
}

int
main (void)
{
  const size_t n   = 4096;
  uint64_t    *ref = (uint64_t *)malloc (n * sizeof *ref);
  for (size_t i = 0; i < n; i++)
    {
      uint64_t v = f (i);
      if (i + 8 >= n)
        for (int k = 0; k < 400; k++)
          v ^= f (i + (size_t)k);
      ref[i] = v;
    }

  /* ── the per-call fan, as it was ──────────────────────────────────── */
  (void)run_and_check ("parallel_for serial: once each, bit-identical", NULL,
                       0, 1, n, ref);
  int pk = run_and_check ("parallel_for x4: once each, bit-identical", NULL, 0,
                          4, n, ref);
  DP_CHECK (pk >= 1 && pk <= 4);
  (void)run_and_check ("parallel_for n < threads", NULL, 0, 8, 3, ref);
  (void)run_and_check ("parallel_for n == 0", NULL, 0, 4, 0, ref);

  /* ── the pool: created once, reused ───────────────────────────────── */
  dp_pool_t *p4 = dp_pool_create (4);
  DP_REQUIRE (p4 != NULL);
  DP_CHECK (dp_pool_threads (p4) >= 1 && dp_pool_threads (p4) <= 4);
  for (int r = 0; r < 5; r++) /* five runs on the same helpers */
    {
      int peak = run_and_check ("pool x4: once each, bit-identical", p4, 1, 0,
                                n, ref);
      DP_CHECK (peak >= 1 && peak <= dp_pool_threads (p4));
    }
  (void)run_and_check ("pool: n < threads", p4, 1, 0, 2, ref);
  (void)run_and_check ("pool: n == 1", p4, 1, 0, 1, ref);
  (void)run_and_check ("pool: n == 0", p4, 1, 0, 0, ref);
  /* Runs of different lengths back to back: the cursor is re-armed. */
  (void)run_and_check ("pool: 1000 after 4096", p4, 1, 0, 1000, ref);
  (void)run_and_check ("pool: 4096 after 1000", p4, 1, 0, n, ref);
  dp_pool_destroy (p4);

  /* A pool of one has no helpers: everything on the caller, in order. */
  dp_pool_t *p1 = dp_pool_create (1);
  DP_REQUIRE (p1 != NULL);
  DP_CHECK (dp_pool_threads (p1) == 1);
  int pk1 = run_and_check ("pool of one: serial", p1, 1, 0, n, ref);
  DP_CHECK (pk1 == 1);
  dp_pool_destroy (p1);
  /* NULL is the same pool of one, so an optional pool needs no branch. */
  int pk0 = run_and_check ("NULL pool: serial", NULL, 1, 0, n, ref);
  DP_CHECK (pk0 == 1);
  dp_pool_destroy (NULL); /* must not crash */

  /* Auto-sizing picks at least one worker. */
  dp_pool_t *pa = dp_pool_create (0);
  DP_REQUIRE (pa != NULL);
  DP_CHECK (dp_pool_threads (pa) >= 1);
  (void)run_and_check ("pool auto: once each, bit-identical", pa, 1, 0, n,
                       ref);
  dp_pool_destroy (pa);

  DP_CHECK (test_wake_needed () == 0);

  free (ref);
  DP_TEST_END ("test_dp_parallel");
}
