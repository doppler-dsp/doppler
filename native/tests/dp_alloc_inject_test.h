/*
 * dp_alloc_inject_test.h -- make the allocator refuse, on purpose.
 *
 * A path that runs only when malloc returns NULL is a path the suite never
 * reaches by asking nicely. glibc exports its allocator as __libc_malloc and
 * friends, so a test binary can define malloc / calloc / realloc over them
 * and refuse exactly the calls it means to:
 *
 *   dp_alloc_fail_at   the Nth call from now (0 = the next one) fails once,
 *                      then the knob reads -1 again; -1 is off. A rollback
 *                      that must survive any one refusal loops N upward
 *                      until the knob is still armed after the call.
 *   dp_alloc_fail_over every request of MORE than this many bytes fails,
 *                      for as long as it is set; 0 is off. A fallback that
 *                      asks for less on refusal is driven this way.
 *   dp_alloc_live      blocks handed out and not yet freed, to compare across
 *                      a refused call: one that leaks nothing leaves it where
 *                      it was. posix_memalign's blocks are not counted in,
 *                      but free() counts them out, so one freed inside the
 *                      call can hide a leak: not for code that uses it.
 *
 * A sanitizer brings its own allocator, and another libc has no such
 * export, so DP_ALLOC_INJECT is defined only where the overrides are real;
 * a test that needs them reports itself skipped elsewhere.
 *
 * The overrides are definitions, not declarations: include this header in
 * ONE translation unit of a test binary, as every test here is one file.
 * Hoisted from test_RateConverter_core.c when test_fft_core.c became its
 * second user.
 */
#ifndef DP_ALLOC_INJECT_TEST_H
#define DP_ALLOC_INJECT_TEST_H

/* Before the test below, not for size_t alone: glibc's headers define
   __GLIBC__ and <stddef.h> is the compiler's, so a file that included this
   header first had no injection and was told nothing. */
#include <stdlib.h>

#if defined(__GLIBC__) && !defined(__SANITIZE_ADDRESS__)                      \
    && !defined(__SANITIZE_THREAD__)
#if defined(__has_feature)
#if __has_feature(address_sanitizer) || __has_feature(thread_sanitizer)       \
    || __has_feature(memory_sanitizer)
#define DP_ALLOC_NO_INJECT 1
#endif
#endif
#ifndef DP_ALLOC_NO_INJECT
#define DP_ALLOC_INJECT 1
extern void *__libc_malloc (size_t);
extern void *__libc_calloc (size_t, size_t);
extern void *__libc_realloc (void *, size_t);
extern void  __libc_free (void *);

static long   dp_alloc_fail_at   = -1;
static size_t dp_alloc_fail_over = 0;
/* atomic: a worker thread allocates and frees too */
static long dp_alloc_live = 0;

static int
dp_alloc_fail_now (size_t bytes)
{
  if (dp_alloc_fail_over && bytes > dp_alloc_fail_over)
    return 1;
  if (dp_alloc_fail_at < 0)
    return 0;
  return dp_alloc_fail_at-- == 0;
}
static void *
dp_alloc_count (void *p)
{
  if (p)
    (void)__atomic_add_fetch (&dp_alloc_live, 1, __ATOMIC_RELAXED);
  return p;
}
void *
malloc (size_t n)
{
  return dp_alloc_fail_now (n) ? NULL : dp_alloc_count (__libc_malloc (n));
}
void *
calloc (size_t m, size_t n)
{
  /* an overflowing product is calloc's own refusal; let libc make it */
  size_t bytes = (n && m > (size_t)-1 / n) ? (size_t)-1 : m * n;
  return dp_alloc_fail_now (bytes) ? NULL
                                   : dp_alloc_count (__libc_calloc (m, n));
}
void *
realloc (void *p, size_t n)
{
  if (dp_alloc_fail_now (n))
    return NULL;
  return p ? __libc_realloc (p, n) : dp_alloc_count (__libc_realloc (p, n));
}
void
free (void *p)
{
  if (p)
    (void)__atomic_sub_fetch (&dp_alloc_live, 1, __ATOMIC_RELAXED);
  __libc_free (p);
}
#endif
#endif

#endif /* DP_ALLOC_INJECT_TEST_H */
