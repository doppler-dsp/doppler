/**
 * @file dp_long_call_test.h
 * @brief One long call gives what the same input gives in short calls:
 *        every output, every count and the saved state, to the bit.
 *
 * A filter that takes long calls a block at a time has two ways through its
 * delay line, and this holds them to each other. dp_chunk_inv.h compares the
 * outputs of one fixed object; this adds the state left behind, an output
 * that is too short, and a list of filters and lengths.
 *
 * DP_LONG_CALL_TEST (pfx, IN_T) defines
 *
 *     static int pfx##_long_call (a, b, in, n, held, room)
 *
 * for an object with pfx##_execute, _consumed, _state_bytes and _get_state.
 * @p a and @p b are two fresh objects of one configuration; both are
 * destroyed. Each first takes @p held samples in a call of their own. Then
 * @p a takes the other samples in one call with room for @p room outputs, and
 * what that left over in a second. @p b takes them LONG_CALL_PIECE at a time,
 * which is shorter than any block. Returns 1 when both agree.
 */
#ifndef DP_LONG_CALL_TEST_H
#define DP_LONG_CALL_TEST_H

#include "doppler/dp_complex.h"
#include "dp_rng_test.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/** Samples a short call: too few for a block, and odd, so that calls end on a
 *  held sample too. */
#define LONG_CALL_PIECE 5u

/** @brief n values, uniform in (-0.5, 0.5]: random input, not noise. A
 *  complex array is twice as many. */
static inline void
long_call_fill (float *x, size_t n, uint32_t *rng)
{
  for (size_t i = 0; i < n; i++)
    x[i] = (float)(dp_uni (rng) - 0.5);
}

#define DP_LONG_CALL_TEST(pfx, IN_T)                                          \
  static int pfx##_long_call (pfx##_state_t *a, pfx##_state_t *b,             \
                              const IN_T *in, size_t n, size_t held,          \
                              size_t room)                                    \
  {                                                                           \
    const size_t    cap = 8u * n + 64u, sz = pfx##_state_bytes (a);           \
    float _Complex *ya = calloc (cap, sizeof *ya);                            \
    float _Complex *yb = calloc (cap, sizeof *yb);                            \
    unsigned char  *sa = calloc (1, sz), *sb = calloc (1, sz);                \
    size_t          ga = 0, gb = 0, off = held, calls = 0;                    \
    int             ok = ya && yb && sa && sb;                                \
    if (ok && held)                                                           \
      {                                                                       \
        ga = pfx##_execute (a, in, held, ya, cap);                            \
        gb = pfx##_execute (b, in, held, yb, cap);                            \
      }                                                                       \
    for (; ok && off < n && calls < 2; calls++)                               \
      {                                                                       \
        const size_t r = calls == 0 && room ? room : cap - ga;                \
        const size_t g = pfx##_execute (a, in + off, n - off, ya + ga, r);    \
        ok             = g <= r;                                              \
        ga += g;                                                              \
        off += pfx##_consumed (a);                                            \
      }                                                                       \
    ok = ok && off == n;                                                      \
    for (size_t at = held; ok && at < n; at += LONG_CALL_PIECE)               \
      {                                                                       \
        const size_t m = n - at < LONG_CALL_PIECE ? n - at : LONG_CALL_PIECE; \
        gb += pfx##_execute (b, in + at, m, yb + gb, cap - gb);               \
      }                                                                       \
    if (ok)                                                                   \
      {                                                                       \
        pfx##_get_state (a, sa);                                              \
        pfx##_get_state (b, sb);                                              \
        ok = ga == gb && memcmp (ya, yb, ga * sizeof *ya) == 0                \
             && memcmp (sa, sb, sz) == 0;                                     \
      }                                                                       \
    free (ya);                                                                \
    free (yb);                                                                \
    free (sa);                                                                \
    free (sb);                                                                \
    pfx##_destroy (a);                                                        \
    pfx##_destroy (b);                                                        \
    return ok;                                                                \
  }

/** Filter lengths: even and odd, and about the longest that goes in blocks. */
static const size_t LONG_CALL_TAPS[] = { 1, 2, 18, 19, 64, 128, 129 };
/** Call lengths about the shortest that goes in blocks, about one block, about
 *  two, and many. */
static const size_t LONG_CALL_N[]
    = { 7, 8, 9, 31, 32, 33, 34, 255, 256, 257, 258, 511, 512, 513, 2000 };
/** Room for the first call: all it needs, or an end inside a block. */
static const size_t LONG_CALL_ROOM[]
    = { 0, 1, 15, 16, 17, 127, 128, 129, 200 };

#define LONG_CALL_COUNT(a) (sizeof (a) / sizeof *(a))

/** The case a failure is about, for DP_CHECK_MSG. */
static inline const char *
long_call_name (size_t taps, double rate, size_t n, size_t held, size_t room)
{
  static char s[128];
  snprintf (s, sizeof s, "%zu taps, rate %g, %zu samples, %zu held, room %zu",
            taps, rate, n, held, room);
  return s;
}

#endif /* DP_LONG_CALL_TEST_H */
