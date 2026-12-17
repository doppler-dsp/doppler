/* dp_thread_test.h — "independent instances on several threads give the
 * serial answer", once, for every object whose binding releases the GIL.
 *
 * A Python binding that drops the GIL around a kernel (jm's `nogil = true`)
 * promises that separate instances on separate threads do not interfere.
 * That holds only if the kernel keeps no shared mutable state: no static
 * scratch, no lazily built table, no plan cache. This header checks the
 * promise the one way a C test can: run the same per-slot work serially,
 * then on dp_parallel_for(), and require every slot's bytes to match.
 * Under `make test-tsan` the same run is also a data-race check.
 *
 * The body owns ONE instance per slot (it creates, drives and destroys it
 * inside the call), so nothing is shared but what the kernel itself
 * shares. It writes `slot_bytes` bytes to `ctx->out + i * slot_bytes` and
 * reads its stimulus through `ctx->arg`.
 *
 * On one online core dp_parallel_for() runs the range on the calling
 * thread, so the comparison still runs but cannot see a race; the
 * function reports how many threads it asked for, so a test can say so.
 */
#ifndef DP_THREAD_TEST_H
#define DP_THREAD_TEST_H

#include "doppler/dp_parallel.h"
#include <stdlib.h>
#include <string.h>

typedef struct
{
  unsigned char *out;        /**< slot i is out + i * slot_bytes          */
  size_t         slot_bytes; /**< bytes the body writes per slot          */
  const void    *arg;        /**< the test's read-only stimulus           */
  int            parallel;   /**< 1 on the threaded pass; a body never
                                  needs it, the self-test's control does  */
} dp_thread_test_ctx_t;

/**
 * Run body(i, ctx) for i in [0, n) serially, then with up to @p threads
 * workers, and count the slots whose bytes differ between the two runs.
 * Returns that count (0 is the pass), or -1 when a buffer could not be
 * allocated. @p threads is passed to dp_parallel_for() as is.
 */
static inline long
dp_thread_test_mismatches (size_t      n, void (*body) (size_t, void *),
                           const void *arg, size_t slot_bytes, int threads)
{
  unsigned char *a = (unsigned char *)calloc (n, slot_bytes);
  unsigned char *b = (unsigned char *)calloc (n, slot_bytes);
  if (!a || !b)
    {
      free (a);
      free (b);
      return -1;
    }
  dp_thread_test_ctx_t ser = { a, slot_bytes, arg, 0 };
  for (size_t i = 0; i < n; i++)
    body (i, &ser);
  dp_thread_test_ctx_t par = { b, slot_bytes, arg, 1 };
  dp_parallel_for (n, body, &par, threads);
  long bad = 0;
  for (size_t i = 0; i < n; i++)
    bad += memcmp (a + i * slot_bytes, b + i * slot_bytes, slot_bytes) != 0;
  free (a);
  free (b);
  return bad;
}

#endif /* DP_THREAD_TEST_H */
