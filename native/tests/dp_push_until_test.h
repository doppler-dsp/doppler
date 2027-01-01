/**
 * @file dp_push_until_test.h
 * @brief A front end's pushes up to an output give what single pushes give:
 *        the outputs, the inputs taken, what consumed() says and the saved
 *        state, to the bit.
 *
 * For dp__ddc_push_until() and dp__ddcr_push_until(), whose owner steers both
 * controls and may move them after an output and at no other time.
 *
 * DP_PUSH_UNTIL_TEST (pfx, IN_T) defines
 *
 *     static int pfx##_push_until_test (a, b, in, n, seed)
 *
 * Two fresh objects of one configuration, both destroyed. @p a takes the
 * input by dp__##pfx##_push_until(), with the samples on offer, the output to
 * stop at and both controls drawn anew for each call; @p b takes the samples
 * @p a took, one at a time at the same controls. Returns 1 when both agree
 * and no call went past the input its last output came on.
 */
#ifndef DP_PUSH_UNTIL_TEST_H
#define DP_PUSH_UNTIL_TEST_H

#include "dp_long_call_test.h"
#include "dp_rng_test.h"

#define DP_PUSH_UNTIL_TEST(pfx, IN_T)                                         \
  static int pfx##_push_until_test (dp_##pfx##_state_t *a,                    \
                                    dp_##pfx##_state_t *b, const IN_T *in,    \
                                    size_t n, uint32_t seed)                  \
  {                                                                           \
    enum                                                                      \
    {                                                                         \
      OFFER = 600, /* past the longest wait of the plans it is given */       \
      ROOM  = 8 * OFFER                                                       \
    };                                                                        \
    static float _Complex mix[OFFER + 1], ya[ROOM], yb[ROOM];                 \
    const size_t   sz = dp_##pfx##_state_bytes (a);                           \
    unsigned char *sa = calloc (1, sz), *sb = calloc (1, sz);                 \
    size_t         whole = 0, cut = 0;                                        \
    int            ok = sa && sb;                                             \
    for (size_t at = 0; ok && at < n;)                                        \
      {                                                                       \
        size_t       most = 1 + (size_t)(dp_uni (&seed) * OFFER);             \
        const size_t k    = 1 + (size_t)(dp_uni (&seed) * 5);                 \
        const double rc   = 0.02 * (dp_uni (&seed) - 0.5);                    \
        const double fc   = 0.1 * (dp_uni (&seed) - 0.5);                     \
        most              = most < n - at ? most : n - at;                    \
        size_t       m = most, gb = 0, before = 0;                            \
        const size_t ga = dp__##pfx##_push_until (a, in + at, &m, k, rc, fc,  \
                                                  mix, ya, ROOM);             \
        ok              = m >= 1 && m <= most;                                \
        for (size_t i = 0; ok && i < m; i++)                                  \
          {                                                                   \
            before = gb;                                                      \
            gb += dp_##pfx##_execute_ctrl_push (b, in[at + i], rc, fc,        \
                                                yb + gb, ROOM - gb);          \
          }                                                                   \
        *(gb >= k ? &whole : &cut) += 1;                                      \
        dp_##pfx##_get_state (a, sa);                                         \
        dp_##pfx##_get_state (b, sb);                                         \
        ok = ok && ga == gb && before < k && (gb >= k || m == most)           \
             && memcmp (ya, yb, ga * sizeof *ya) == 0                         \
             && memcmp (sa, sb, sz) == 0                                      \
             && dp_##pfx##_consumed (a) == dp_##pfx##_consumed (b);           \
        if (!ok)                                                              \
          printf ("  at %zu: %zu of %zu taken, %zu outputs for %zu, asked "   \
                  "for %zu\n",                                                \
                  at, m, most, ga, gb, k);                                    \
        at += m;                                                              \
      }                                                                       \
    free (sa);                                                                \
    free (sb);                                                                \
    dp_##pfx##_destroy (a);                                                   \
    dp_##pfx##_destroy (b);                                                   \
    return ok && whole > 0 && cut > 0; /* both ends of a call were seen */    \
  }

#endif /* DP_PUSH_UNTIL_TEST_H */
