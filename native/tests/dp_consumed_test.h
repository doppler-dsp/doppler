/**
 * @file dp_consumed_test.h
 * @brief A converter's `_consumed()` tells a call that lost input from one
 *        that did not.
 *
 * The bindings raise when a call took less than its block, so the count has
 * to be the block's length whenever nothing was lost and less whenever
 * something was. Three calls of one block show both: with all the room it
 * can use, with half of what the block gives, and with every allocation the
 * call makes refused in turn. Then blocks of 0 to 5 samples, each after the
 * long one: a stage may hold all of a short block, which is still taken, and
 * an empty one must not show the count of the call before it.
 *
 * Half, because one place short need not lose anything: an interpolator has
 * the last sample by then, and gives its last output in the next call.
 *
 * DP_CONSUMED_TWIN_TEST() settles every other room, at random rates, lengths
 * and controls: a call has lost something exactly when its stream and that of
 * a twin with room to spare differ, in this block or the next.
 */
#ifndef DP_CONSUMED_TEST_H
#define DP_CONSUMED_TEST_H

#include "doppler/dp_complex.h"
#include "dp_alloc_inject_test.h"
#include "dp_rng_test.h"
#include "dp_test.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Refuse the k-th allocation from here on; none for -1. */
static inline void
dp_consumed_refuse (long k)
{
#ifdef DP_ALLOC_INJECT
  dp_alloc_fail_at = k;
#else
  (void)k;
#endif
}

/* Whether dp_consumed_refuse()'s allocation has been asked for. */
static inline int
dp_consumed_refused (void)
{
#ifdef DP_ALLOC_INJECT
  return dp_alloc_fail_at == -1;
#else
  return 0;
#endif
}

/**
 * Define `static void fn (void)`, over `execute` and `execute_ctrl`.
 *
 * @param fn        The test's name.
 * @param PFX       The object: PFX##_state_t, PFX##_consumed, PFX##_destroy.
 * @param IN_T      Its input sample.
 * @param CREATE    CREATE (rate): a new object.
 * @param EXECUTE   EXECUTE (s, in, n, out, max_out): `execute`.
 * @param CTRL      The same for `execute_ctrl`, every control at 0.
 * @param FORGET    FORGET (s): have the cascade allocate again, as at its
 *                  longest block yet.
 * @param REFUSALS  How many allocations a call then makes, at least.
 * @param ...       The rates.
 */
#define DP_CONSUMED_TEST(fn, PFX, IN_T, CREATE, EXECUTE, CTRL, FORGET,        \
                         REFUSALS, ...)                                       \
  static size_t fn##_call (PFX##_state_t *s, int ctrl, const IN_T *in,        \
                           size_t n, float _Complex *y, size_t room)          \
  {                                                                           \
    return ctrl ? CTRL (s, in, n, y, room) : EXECUTE (s, in, n, y, room);     \
  }                                                                           \
  static void fn (void)                                                       \
  {                                                                           \
    enum                                                                      \
    {                                                                         \
      N = 1000                                                                \
    };                                                                        \
    static const double rates[] = { __VA_ARGS__ };                            \
    IN_T               *in      = calloc (N, sizeof *in);                     \
    float _Complex     *y       = calloc (4 * N, sizeof *y);                  \
    DP_CHECK (in && y);                                                       \
    for (size_t k = 0; in && y && k < 2 * sizeof rates / sizeof *rates; k++)  \
      {                                                                       \
        const double   rate = rates[k / 2];                                   \
        const int      ctrl = (int)(k % 2);                                   \
        PFX##_state_t *a = CREATE (rate), *b = CREATE (rate);                 \
        DP_CHECK (a && b);                                                    \
        if (a && b)                                                           \
          {                                                                   \
            const size_t n = fn##_call (a, ctrl, in, N, y, 4 * N);            \
            DP_CHECK (n > 1 && PFX##_consumed (a) == N);                      \
            (void)fn##_call (b, ctrl, in, N, y, n / 2);                       \
            DP_CHECK (PFX##_consumed (b) == 0);                               \
            long refused = 0;                                                 \
            for (;; refused++)                                                \
              {                                                               \
                FORGET (a);                                                   \
                dp_consumed_refuse (refused);                                 \
                (void)fn##_call (a, ctrl, in, N, y, 4 * N);                   \
                const int hit = dp_consumed_refused ();                       \
                dp_consumed_refuse (-1);                                      \
                if (!hit)                                                     \
                  break;                                                      \
                DP_CHECK (PFX##_consumed (a) == 0);                           \
              }                                                               \
            DP_CHECK (PFX##_consumed (a) == N);                               \
            for (size_t m = 0; m <= 5; m++)                                   \
              {                                                               \
                (void)fn##_call (a, ctrl, in, m, y, 4 * N);                   \
                DP_CHECK (PFX##_consumed (a) == m);                           \
                (void)fn##_call (a, ctrl, in, N, y, 4 * N);                   \
                DP_CHECK (PFX##_consumed (a) == N);                           \
              }                                                               \
            DP_CHECK (DP_CONSUMED_INJECTS ? refused >= (REFUSALS)             \
                                          : refused == 0);                    \
          }                                                                   \
        PFX##_destroy (a);                                                    \
        PFX##_destroy (b);                                                    \
      }                                                                       \
    free (in);                                                                \
    free (y);                                                                 \
  }

/**
 * Define `static void fn (void)`: `_consumed()` against a twin.
 *
 * Each trial is a new pair at one rate, for up to four blocks. The twin gets
 * room to spare. The object gets what its size call says, or the outputs the
 * block gives, less 0 to 3. Every second block is lengthened until its last
 * sample gives an output: that is the one whose outputs can be owed.
 *
 * @param fn        The test's name.
 * @param PFX       The object, as in DP_CONSUMED_TEST().
 * @param IN_T      Its input sample.
 * @param CREATE    CREATE (rate, matched): a new object.
 * @param EXECUTE   EXECUTE (s, in, n, out, max_out): `execute`.
 * @param CTRL      CTRL (s, in, n, ctrl, out, max_out): `execute_ctrl`.
 * @param SIZE      SIZE (s, n): the size call of `execute`.
 * @param CTRL_SIZE CTRL_SIZE (s, n, ctrl): that of `execute_ctrl`.
 * @param CIC_LAST  A rate whose cascade ends in a CIC.
 * @param TWO       A rate at which one sample can give two outputs.
 * @param LO        The lowest random rate.
 * @param HI        The highest one.
 */
#define DP_CONSUMED_TWIN_TEST(fn, PFX, IN_T, CREATE, EXECUTE, CTRL, SIZE,     \
                              CTRL_SIZE, CIC_LAST, TWO, LO, HI)               \
  static size_t fn##_call (PFX##_state_t *s, int ctrl, double c,              \
                           const IN_T *in, size_t n, float _Complex *y,       \
                           size_t room)                                       \
  {                                                                           \
    return ctrl ? CTRL (s, in, n, c, y, room) : EXECUTE (s, in, n, y, room);  \
  }                                                                           \
  static void fn (void)                                                       \
  {                                                                           \
    enum                                                                      \
    {                                                                         \
      N    = 2000, /* of one block */                                         \
      ROOM = 8 * N                                                            \
    };                                                                        \
    IN_T           *in = malloc (N * sizeof *in);                             \
    float _Complex *ya = malloc (2 * ROOM * sizeof *ya);                      \
    float _Complex *yb = malloc (2 * ROOM * sizeof *yb);                      \
    DP_REQUIRE_EXIT (in && ya && yb, #fn ": no memory");                      \
    uint32_t st   = 11;                                                       \
    size_t   lost = 0, kept = 0, wrong = 0, refused = 0;                      \
    for (size_t i = 0; i < N; i++)                                            \
      in[i] = (float)(dp_uni (&st) - 0.5);                                    \
    for (int t = 0; t < 400; t++)                                             \
      {                                                                       \
        const double   u    = dp_uni (&st);                                   \
        const double   rate = t % 4 == 0   ? (CIC_LAST)                       \
                              : t % 4 == 1 ? (TWO)                            \
                                           : (LO) * pow ((HI) / (LO), u);     \
        const int      m    = t / 4 % 2;                                      \
        PFX##_state_t *a = CREATE (rate, m), *b = CREATE (rate, m);           \
        DP_REQUIRE_EXIT (a && b, #fn ": rate %g", rate);                      \
        for (int k = 0, good = 1; good && k < 4; k++)                         \
          {                                                                   \
            const int    ctrl = dp_uni (&st) < 0.5;                           \
            const double c    = 0.1 * rate * (dp_uni (&st) - 0.5);            \
            size_t       n    = 1 + (size_t)(dp_uni (&st) * 300);             \
            size_t       full = fn##_call (a, ctrl, c, in, n, ya, ROOM);      \
            for (size_t g = 0; k % 2 && g == 0 && n < N; n++)                 \
              {                                                               \
                g = fn##_call (a, ctrl, c, in + n, 1, ya + full, ROOM);       \
                full += g;                                                    \
              }                                                               \
            const int    less  = (int)(dp_uni (&st) * 5) - 1;                 \
            const size_t sized = ctrl ? CTRL_SIZE (b, n, c) : SIZE (b, n);    \
            const size_t cut   = less > 0 ? (size_t)less : 0;                 \
            const size_t room                                                 \
                = less < 0 ? sized : (full > cut ? full - cut : 0);           \
            size_t na = full, nb = fn##_call (b, ctrl, c, in, n, yb, room);   \
            good = PFX##_consumed (b) == n;                                   \
            refused += less < 0 && !good;                                     \
            na += fn##_call (a, ctrl, c, in, N, ya + na, ROOM);               \
            nb += fn##_call (b, ctrl, c, in, N, yb + nb, ROOM);               \
            const int same                                                    \
                = na == nb && memcmp (ya, yb, na * sizeof *ya) == 0;          \
            wrong += same != good;                                            \
            lost += !same;                                                    \
            kept += same && less >= 0;                                        \
          }                                                                   \
        PFX##_destroy (a);                                                    \
        PFX##_destroy (b);                                                    \
      }                                                                       \
    printf (#fn ": %zu lost, %zu kept with no room to spare, %zu wrong\n",    \
            lost, kept, wrong);                                               \
    DP_CHECK (wrong == 0);                                                    \
    DP_CHECK (refused == 0);            /* with the size call's room */       \
    DP_CHECK (lost > 100 && kept > 30); /* or the draw says nothing */        \
    free (in);                                                                \
    free (ya);                                                                \
    free (yb);                                                                \
  }

#ifdef DP_ALLOC_INJECT
#define DP_CONSUMED_INJECTS 1
#else
#define DP_CONSUMED_INJECTS 0 /* this toolchain cannot refuse one */
#endif

#endif /* DP_CONSUMED_TEST_H */
