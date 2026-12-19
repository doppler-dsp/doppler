/* test_dp_thread.c — dp_thread_test.h's own test: a body with no shared
 * state matches, and a body whose output differs between the serial and
 * the threaded pass is counted, slot by slot (the negative control). Also
 * dp_thread.h's create and join: 0 on success, the argument passed
 * unchanged, and what the thread wrote visible once it is joined. */
#include "dp_test.h"
#include "dp_thread_test.h"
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

int
main (void)
{
  dp_thread_t t;
  int         v = 21;
  DP_REQUIRE (dp_thread_create (&t, double_it, &v) == 0);
  DP_CHECK (dp_thread_join (t) == 0);
  DP_CHECK (v == 42);

  const uint32_t seed = 12345u;
  DP_CHECK (dp_thread_test_mismatches (8, pure_body, &seed, 256, 4) == 0);
  DP_CHECK (dp_thread_test_mismatches (8, pass_dependent_body, &seed, 64, 4)
            == 8);
  /* One slot, one thread: still compared, still counted. */
  DP_CHECK (dp_thread_test_mismatches (1, pass_dependent_body, &seed, 4, 1)
            == 1);
  DP_TEST_END ("test_dp_thread");
}
