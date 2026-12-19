/* test_dp_parallel_faults.c — the claims of dp_parallel.h that an ordinary
 * run cannot show: how many threads are created and joined, what happens
 * when one cannot be, and which thread ran the work.
 *
 * dp_parallel.h is header-only, so the test includes dp_thread.h first and
 * then puts a macro over each call it watches before including
 * dp_parallel.h: this file's copy of the pool calls the counting versions.
 * A parenthesized name, (dp_thread_create), is the real function. */
#include "doppler/clib_common.h"
#include "doppler/dp_thread.h"
#include "dp_alloc_inject_test.h"
#include "dp_test.h"
#include <limits.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

static atomic_int granted;                /* helpers created            */
static atomic_int joined_n;               /* helpers joined             */
static int        create_limit = INT_MAX; /* creates allowed to succeed */

#define dp_thread_create(t, fn, arg)                                          \
  (atomic_load (&granted) >= create_limit                                     \
       ? -1                                                                   \
       : (atomic_fetch_add (&granted, 1), (dp_thread_create)(t, fn, arg)))
#define dp_thread_join(t)                                                     \
  (atomic_fetch_add (&joined_n, 1), (dp_thread_join)(t))

/* The pool signals two condition variables; only `wake` starts a helper, so
   the macros look at which one they were handed. */
static atomic_int wake_signals;    /* helpers signaled to start   */
static atomic_int wake_broadcasts; /* every helper woken at once  */

static atomic_int mute; /* 1: a signal to start is counted, not sent */

#define dp_cond_signal(c)                                                     \
  (atomic_fetch_add (&wake_signals, strstr (#c, "wake") != NULL),             \
   atomic_load (&mute) && strstr (#c, "wake") ? (void)0                       \
                                              : (dp_cond_signal)(c))
#define dp_cond_broadcast(c)                                                  \
  (atomic_fetch_add (&wake_broadcasts, strstr (#c, "wake") != NULL),          \
   (dp_cond_broadcast)(c))

#include "doppler/dp_parallel.h"

static void
counters_reset (void)
{
  atomic_store (&wake_signals, 0);
  atomic_store (&wake_broadcasts, 0);
  atomic_store (&granted, 0);
  atomic_store (&joined_n, 0);
  create_limit = INT_MAX;
}

static _Thread_local char tl_tag; /* its address names the thread */

#define NMAX 64
typedef struct
{
  atomic_int  calls[NMAX]; /* per index                         */
  atomic_int  k;           /* body calls so far                 */
  size_t      order[NMAX]; /* the k-th call's index             */
  const void *who[NMAX];   /* the k-th call's thread            */
} rec_t;

static void
rec_body (size_t i, void *ctx)
{
  rec_t    *r = (rec_t *)ctx;
  const int k = atomic_fetch_add (&r->k, 1);
  if (k < NMAX)
    {
      r->order[k] = i;
      r->who[k]   = &tl_tag;
    }
  atomic_fetch_add (&r->calls[i], 1);
}

/* 1 when [0, n) ran once each and nothing else ran. */
static int
once_each (const rec_t *r, size_t n)
{
  int ok = atomic_load (&r->k) == (int)n;
  for (size_t i = 0; i < NMAX; i++)
    ok &= atomic_load (&r->calls[i]) == (i < n);
  return ok;
}

/* 1 when the calling thread ran all of [0, n), in index order. */
static int
on_caller (const rec_t *r, size_t n)
{
  int ok = once_each (r, n);
  for (size_t k = 0; k < n; k++)
    ok &= r->who[k] == (const void *)&tl_tag && r->order[k] == k;
  return ok;
}

/* Bodies that return only once `want` of them are inside together: the run
   completes only if that many threads are working at the same time. */
typedef struct
{
  dp_mutex_t  mu;
  dp_cond_t   all;
  int         in, want;
  const void *who[NMAX];
} meet_t;

static void
meet_body (size_t i, void *ctx)
{
  meet_t *m = (meet_t *)ctx;
  (void)i;
  dp_mutex_lock (&m->mu);
  m->who[m->in++] = &tl_tag;
  if (m->in == m->want)
    (dp_cond_broadcast) (&m->all);
  while (m->in < m->want)
    dp_cond_wait (&m->all, &m->mu);
  dp_mutex_unlock (&m->mu);
}

static int
caller_met (const meet_t *m)
{
  int c = 0;
  for (int k = 0; k < m->in; k++)
    c += m->who[k] == (const void *)&tl_tag;
  return c;
}

static void
count_body (size_t i, void *ctx)
{
  (void)i;
  atomic_fetch_add ((atomic_int *)ctx, 1);
}

static void
test_parallel_for (void)
{
  rec_t r;

  /* helpers created and joined within the call: min(T, n) - 1 of them */
  static const struct
  {
    size_t n;
    int    threads, helpers;
  } c[] = { { 8, 4, 3 }, { 3, 8, 2 }, { 2, 2, 1 }, { 1, 8, 0 }, { 8, 1, 0 } };
  for (size_t k = 0; k < sizeof c / sizeof *c; k++)
    {
      memset (&r, 0, sizeof r);
      counters_reset ();
      dp_parallel_for (c[k].n, rec_body, &r, c[k].threads);
      DP_CHECK_MSG (once_each (&r, c[k].n), "parallel_for: each index once");
      DP_CHECK_MSG (atomic_load (&granted) == c[k].helpers,
                    "parallel_for creates min(threads, n) - 1 helpers");
      DP_CHECK_MSG (atomic_load (&joined_n) == c[k].helpers,
                    "parallel_for joins every helper it created");
      if (c[k].helpers == 0)
        DP_CHECK_MSG (on_caller (&r, c[k].n),
                      "one worker: the caller ran it all, in order");
    }

  /* 0 and negative: one worker per usable processor */
  const int cores = dp_cpu_count ();
  for (int t = 0; t >= -1; t--)
    {
      atomic_int hits = 0;
      counters_reset ();
      dp_parallel_for ((size_t)cores + 3, count_body, &hits, t);
      DP_CHECK (atomic_load (&hits) == cores + 3);
      DP_CHECK_MSG (atomic_load (&granted) == cores - 1,
                    "parallel_for(<= 0) uses every usable processor");
    }

  memset (&r, 0, sizeof r);
  dp_parallel_for (0, rec_body, &r, 4);
  DP_CHECK_MSG (atomic_load (&r.k) == 0, "parallel_for: n == 0 runs nothing");

  /* the create after the k-th is refused: the range still completes */
  for (int k = 0; k < 3; k++)
    {
      memset (&r, 0, sizeof r);
      counters_reset ();
      create_limit = k;
      dp_parallel_for (40, rec_body, &r, 4);
      DP_CHECK_MSG (once_each (&r, 40),
                    "parallel_for: a refused thread loses no index");
      DP_CHECK (atomic_load (&granted) == k && atomic_load (&joined_n) == k);
      if (k == 0)
        DP_CHECK_MSG (on_caller (&r, 40), "no helper: the caller ran it all");
    }
#ifdef DP_ALLOC_INJECT
  memset (&r, 0, sizeof r);
  counters_reset ();
  dp_alloc_fail_at = 0;
  dp_parallel_for (40, rec_body, &r, 4);
  const int fired  = dp_alloc_fail_at == -1;
  dp_alloc_fail_at = -1;
  DP_CHECK_MSG (fired, "the malloc was refused");
  DP_CHECK_MSG (on_caller (&r, 40) && atomic_load (&granted) == 0,
                "parallel_for: a refused malloc runs it all on the caller");
#else
  printf ("  SKIP the refused malloc: no injection under this allocator\n");
#endif
  counters_reset ();
}

static void
test_pool (void)
{
  rec_t r;

  /* created once, reused, joined at destroy */
  counters_reset ();
  dp_pool_t *p       = dp_pool_create (4);
  const int  helpers = atomic_load (&granted);
  DP_CHECK (dp_pool_threads (p) == helpers + 1);
  int bad = 0;
  for (int k = 0; k < 50; k++)
    {
      memset (&r, 0, sizeof r);
      dp_pool_run (p, 12, rec_body, &r);
      bad += !once_each (&r, 12);
    }
  DP_CHECK_MSG (bad == 0, "pool: each index once, 50 runs");
  DP_CHECK_MSG (atomic_load (&granted) == helpers,
                "50 runs create no thread: the helpers are reused");
  memset (&r, 0, sizeof r);
  dp_pool_run (p, 1, rec_body, &r);
  DP_CHECK_MSG (on_caller (&r, 1), "pool: one item runs on the caller");
  memset (&r, 0, sizeof r);
  dp_pool_run (p, 0, rec_body, &r);
  DP_CHECK_MSG (atomic_load (&r.k) == 0, "pool: n == 0 runs nothing");
  DP_CHECK (atomic_load (&joined_n) == 0);
  dp_pool_destroy (p);
  DP_CHECK_MSG (atomic_load (&joined_n) == helpers,
                "destroy joins every helper");

  /* a pool of one, and no pool: the caller, in order */
  counters_reset ();
  dp_pool_t *p1 = dp_pool_create (1);
  DP_CHECK (atomic_load (&granted) == 0 && dp_pool_threads (p1) == 1);
  memset (&r, 0, sizeof r);
  dp_pool_run (p1, 40, rec_body, &r);
  DP_CHECK_MSG (on_caller (&r, 40), "a pool of one runs on the caller");
  dp_pool_destroy (p1);
  memset (&r, 0, sizeof r);
  dp_pool_run (NULL, 40, rec_body, &r);
  DP_CHECK_MSG (on_caller (&r, 40), "a NULL pool runs on the caller");
  DP_CHECK (dp_pool_threads (NULL) == 1);

  /* 0 and negative: one worker per usable processor */
  for (int t = 0; t >= -1; t--)
    {
      dp_pool_t *pa = dp_pool_create (t);
      DP_CHECK_MSG (dp_pool_threads (pa) == dp_cpu_count (),
                    "pool(<= 0) has a worker per usable processor");
      dp_pool_destroy (pa);
    }

  /* a refused helper: a smaller pool that says so and still works */
  for (int k = 0; k < 3; k++)
    {
      counters_reset ();
      create_limit  = k;
      dp_pool_t *ps = dp_pool_create (4);
      DP_CHECK_MSG (dp_pool_threads (ps) == k + 1,
                    "a refused helper leaves a pool that says its size");
      memset (&r, 0, sizeof r);
      dp_pool_run (ps, 40, rec_body, &r);
      DP_CHECK_MSG (once_each (&r, 40),
                    "a smaller pool still runs every index");
      dp_pool_destroy (ps);
      DP_CHECK (atomic_load (&joined_n) == k);
    }
  counters_reset ();
}

/* A run signals min(n - 1, helpers) helpers and never all of them. Counted
   at the call: a broadcast would leave every result right, because a helper
   with no slot parks again, and only the cost would show it. */
static void
test_wakes_only_what_it_can_use (void)
{
  static const size_t ns[] = { 1, 2, 3, 5, 8, 12, 40 };
  dp_pool_t          *p    = dp_pool_create (8);
  const int           h    = dp_pool_threads (p) - 1;
  for (size_t k = 0; k < sizeof ns / sizeof *ns; k++)
    {
      rec_t r;
      memset (&r, 0, sizeof r);
      counters_reset ();
      dp_pool_run (p, ns[k], rec_body, &r);
      const int use = (size_t)h < ns[k] - 1 ? h : (int)(ns[k] - 1);
      DP_CHECK (once_each (&r, ns[k]));
      DP_CHECK_MSG (atomic_load (&wake_signals) == use,
                    "a run signals min(n - 1, helpers) helpers");
      DP_CHECK_MSG (atomic_load (&wake_broadcasts) == 0,
                    "a run never wakes every helper");
    }
  dp_pool_destroy (p);
}

/* With the starting signals muted, a parked helper never starts. A run must
   still return, every index done by the caller: it waits for helpers that
   took a slot, never for one that did not. One that waits hangs here, and
   the ctest timeout is the failure. The first runs may still find a helper
   not yet parked, which takes a slot without a signal; later ones cannot. */
static void
test_never_waits_for_a_helper_that_did_not_start (void)
{
  dp_pool_t *p      = dp_pool_create (8);
  int        bad    = 0;
  int        caller = 0;
  counters_reset ();
  atomic_store (&mute, 1);
  for (int k = 0; k < 200; k++)
    {
      rec_t r;
      memset (&r, 0, sizeof r);
      dp_pool_run (p, 12, rec_body, &r);
      bad += !once_each (&r, 12);
      caller += on_caller (&r, 12);
    }
  atomic_store (&mute, 0);
  DP_CHECK_MSG (bad == 0, "no helper started: every index still ran once");
  DP_CHECK_MSG (caller > 0, "the mute kept helpers parked");
  rec_t r; /* and the pool still works once signals are sent again */
  memset (&r, 0, sizeof r);
  dp_pool_run (p, 12, rec_body, &r);
  DP_CHECK (once_each (&r, 12));
  dp_pool_destroy (p);
}

/* Four bodies that wait for each other finish only with four threads inside
   at once, and one of the four is the caller. */
static void
test_caller_is_a_worker (void)
{
  dp_pool_t *p = dp_pool_create (4);
  if (dp_pool_threads (p) != 4)
    {
      printf ("  SKIP four at once: the box granted %d threads\n",
              dp_pool_threads (p));
      dp_pool_destroy (p);
      return;
    }
  for (int use_pool = 0; use_pool < 2; use_pool++)
    {
      meet_t m;
      memset (&m, 0, sizeof m);
      m.want = 4;
      dp_mutex_init (&m.mu);
      dp_cond_init (&m.all);
      if (use_pool)
        dp_pool_run (p, 4, meet_body, &m);
      else
        dp_parallel_for (4, meet_body, &m, 4);
      DP_CHECK_MSG (m.in == 4 && caller_met (&m) == 1,
                    "four workers at once, the caller one of them");
      dp_cond_destroy (&m.all);
      dp_mutex_destroy (&m.mu);
    }
  dp_pool_destroy (p);
}

/* The one rule, at its edges: a cap of 0 and of 1, a request over and under
   the cap, and "every processor" spelled 0 and negative. */
static void
test_resolve (void)
{
  const int cores = dp_cpu_count ();
  DP_CHECK (dp_threads_resolve (1, SIZE_MAX) == 1);
  DP_CHECK (dp_threads_resolve (5, SIZE_MAX) == 5);
  DP_CHECK (dp_threads_resolve (8, 3) == 3);
  DP_CHECK (dp_threads_resolve (2, 3) == 2);
  DP_CHECK (dp_threads_resolve (4, 0) == 1);
  DP_CHECK (dp_threads_resolve (0, 0) == 1);
  DP_CHECK (dp_threads_resolve (0, SIZE_MAX) == cores);
  DP_CHECK (dp_threads_resolve (-7, SIZE_MAX) == cores);
  DP_CHECK (dp_threads_resolve (-7, 1) == 1);
}

int
main (void)
{
  test_resolve ();
  test_parallel_for ();
  test_pool ();
  test_wakes_only_what_it_can_use ();
  test_never_waits_for_a_helper_that_did_not_start ();
  test_caller_is_a_worker ();
  DP_TEST_END ("test_dp_parallel_faults");
}
