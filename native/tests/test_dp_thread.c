/* test_dp_thread.c — dp_thread_test.h's own test: a body with no shared
 * state matches, and a body whose output differs between the serial and
 * the threaded pass is counted, slot by slot (the negative control). Also
 * dp_thread.h's create, join and detach: 0 on success, the argument passed
 * unchanged, what the thread wrote visible once it is joined, and a detached
 * thread running to its end; and dp_cond_wait_for(), which a signal ends
 * early and nothing else ends before its limit. */
#include "doppler/timing/timing_core.h"
#include "dp_test.h"
#include "dp_thread_test.h"
#include <stdatomic.h>
#include <stdint.h>

/* Each slot writes a pure function of its index and the stimulus. */
static void
pure_body (size_t i, void *vctx)
{
  dp_thread_test_ctx_t *ctx  = (dp_thread_test_ctx_t *)vctx;
  uint32_t              seed = *(const uint32_t *)ctx->arg;
  uint32_t             *out  = (uint32_t *)(ctx->out + i * ctx->slot_bytes);
  for (size_t k = 0; k < ctx->slot_bytes / sizeof *out; k++)
    out[k] = seed * 2654435761u + (uint32_t)(i * 31 + k);
}

/* Differs on the threaded pass in every slot: the control the comparison
 * must see, or a matching result would say nothing. */
static void
pass_dependent_body (size_t i, void *vctx)
{
  dp_thread_test_ctx_t *ctx = (dp_thread_test_ctx_t *)vctx;
  memset (ctx->out + i * ctx->slot_bytes, ctx->parallel ? 0xA5 : 0x5A,
          ctx->slot_bytes);
}

/* Doubles the int it is handed. */
DP_THREAD_FN (double_it, arg)
{
  int *v = (int *)arg;
  *v *= 2;
  DP_THREAD_RETURN;
}

/* Says that it ran, for a creator that cannot join it. */
DP_THREAD_FN (raise_flag, arg)
{
  atomic_store ((atomic_int *)arg, 1);
  DP_THREAD_RETURN;
}

struct gate
{
  dp_mutex_t m;
  dp_cond_t  c;
  int        open;
};

/* Opens the gate, some time after the waiter has begun to wait. */
DP_THREAD_FN (open_gate, arg)
{
  struct gate *g = (struct gate *)arg;
  dp_thread_sleep_us (50000);
  dp_mutex_lock (&g->m);
  g->open = 1;
  dp_cond_signal (&g->c);
  dp_mutex_unlock (&g->m);
  DP_THREAD_RETURN;
}

/* Waits as a caller does: one deadline, and what is left of it each time.
   Returns the milliseconds it took. */
static double
wait_at_gate (struct gate *g, unsigned limit_us)
{
  const uint64_t limit = limit_us * 1000ull, t0 = dp_mono_ns ();
  dp_mutex_lock (&g->m);
  for (uint64_t ns = 0; !g->open && ns < limit; ns = dp_mono_ns () - t0)
    (void)dp_cond_wait_for (&g->c, &g->m,
                            (unsigned)((limit - ns + 999) / 1000));
  dp_mutex_unlock (&g->m);
  return (double)(dp_mono_ns () - t0) / 1e6;
}

/* Windows may end a wait up to a clock tick early. */
#ifdef _WIN32
#define EARLY_MS 16.0
#else
#define EARLY_MS 0.0
#endif

static int
test_cond_wait_for (void)
{
  struct gate g = { .open = 0 };
  dp_mutex_init (&g.m);
  dp_cond_init (&g.c);

  /* Nobody signals: the limit, and not before. A spurious wakeup returns 0
     and is waited out, a hundred of them at most: a wait that never says its
     time is up fails here and does not hang. */
  dp_mutex_lock (&g.m);
  uint64_t t0      = dp_mono_ns ();
  int      expired = 0;
  for (int i = 0; i < 100 && !expired; i++)
    {
      t0      = dp_mono_ns ();
      expired = dp_cond_wait_for (&g.c, &g.m, 100000);
    }
  const double alone = (double)(dp_mono_ns () - t0) / 1e6;
  dp_mutex_unlock (&g.m); /* it is held again */
  DP_CHECK_MSG (expired, "a wait nobody signals says its time is up");
  DP_CHECK (alone >= 100.0 - EARLY_MS);
  DP_CHECK (wait_at_gate (&g, 100000) >= 100.0);
  DP_CHECK (!g.open);

  /* Signaled, it returns long before a limit of 30 s. Leave the signal out
     and it returns at the limit, with the gate as open. */
  dp_thread_t t;
  DP_REQUIRE (dp_thread_create (&t, open_gate, &g) == 0);
  const double woken = wait_at_gate (&g, 30000000);
  DP_CHECK (dp_thread_join (t) == 0);
  DP_CHECK (g.open);
  DP_CHECK (woken < 15000.0);

  dp_cond_destroy (&g.c);
  dp_mutex_destroy (&g.m);
  return 0;
}

int
main (void)
{
  dp_thread_t t;
  int         v = 21;
  DP_REQUIRE (dp_thread_create (&t, double_it, &v) == 0);
  DP_CHECK (dp_thread_join (t) == 0);
  DP_CHECK (v == 42);

  /* Detached, it still runs to its end. Static: it may outlive a failure. */
  static atomic_int ran;
  DP_REQUIRE (dp_thread_create (&t, raise_flag, &ran) == 0);
  DP_CHECK (dp_thread_detach (t) == 0);
  for (int i = 0; i < 20000 && !atomic_load (&ran); i++)
    dp_thread_sleep_us (1000);
  DP_CHECK (atomic_load (&ran));

  if (test_cond_wait_for () != 0)
    return 1;

  const uint32_t seed = 12345u;
  DP_CHECK (dp_thread_test_mismatches (8, pure_body, &seed, 256, 4) == 0);
  DP_CHECK (dp_thread_test_mismatches (8, pass_dependent_body, &seed, 64, 4)
            == 8);
  /* One slot, one thread: still compared, still counted. */
  DP_CHECK (dp_thread_test_mismatches (1, pass_dependent_body, &seed, 4, 1)
            == 1);
  DP_TEST_END ("test_dp_thread");
}
