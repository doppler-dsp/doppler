/**
 * @file hbdecim_private.h
 * @brief What the two half-band decimators share, written once.
 *
 * hbdecim_core.c filters complex samples and hbdecim_r2c_core.c real ones.
 * Each keeps its even and its odd input samples in a ring of its own, stored
 * twice so that any window is one piece of memory, newest sample first. What
 * they compute from the two windows differs; how samples get there does not.
 *
 * DP_HB_EXECUTE (pfx, STATE_T, IN_T, OUTPUT_AT, AFTER) defines, for a state
 * with even_buf, odd_buf, even_head, odd_head, even_cap, even_mask, num_taps,
 * has_pending, pending and consumed, the whole of execute():
 *
 *     size_t pfx_execute (r, in, num_in, out, max_out)
 *
 * `OUTPUT_AT (r, e, o, i)` is the caller's filter: output @p i of a run,
 * from the newest even sample at @p e and the newest odd one at @p o. `AFTER
 * (r, n)` follows a run of @p n outputs.
 *
 * The plain way is the rings, a pair at a time: push it, filter it. A vector
 * load then reads back a store narrower than itself, which a processor cannot
 * forward and waits for (doppler#4295). On x86-64, where that wait is long,
 * the windows come from one of three places, by the pairs a call brings:
 *
 * - up to DP_HB_STEP_MAX, the plain way;
 * - then the rings, several pairs pushed and then filtered together. A filter
 *   shorter than its ring leaves room for that: 14 pairs for 19 taps in a ring
 *   of 32;
 * - from DP_HB_RUN_MIN on, a block on the stack, which has no such load.
 *
 * Elsewhere the plain way is the only one. A Snapdragon X2 waits little: a
 * block saved a long call 6 to 17 % with clang, and choosing it cost
 * MpskReceiver, whose real half-band at 4 samples a symbol runs 2 pairs a
 * call, up to 14 %.
 */
#ifndef DP_HBDECIM_PRIVATE_H
#define DP_HBDECIM_PRIVATE_H

#include "doppler/dp_one_body_private.h"
#include "doppler/hbdecim/hbdecim_r2c_core.h"

#include <stddef.h>
#include <string.h>

/**
 * @brief Whether the real-input decimator holds a sample.
 *
 * @param r  Must be non-NULL.
 * @return 1 when an input sample waits for its partner, else 0.
 */
int dp__hbdecim_r2c_holds (const dp_hbdecim_r2c_state_t *r);

#if defined(__x86_64__) || defined(_M_X64)

/** @brief Define pfx_push(), which puts one pair into the rings. */
#define DP_HB_PUSH(pfx, STATE_T, IN_T)                                        \
  static inline void pfx##_push (STATE_T *r, IN_T even, IN_T odd)             \
  {                                                                           \
    const size_t mask = r->even_mask, cap = mask + 1u;                        \
    const size_t eh = (r->even_head - 1u) & mask;                             \
    const size_t oh = (r->odd_head - 1u) & mask;                              \
    r->even_head         = eh;                                                \
    r->odd_head          = oh;                                                \
    r->even_buf[eh]       = even;                                             \
    r->even_buf[eh + cap] = even;                                             \
    r->odd_buf[oh]        = odd;                                              \
    r->odd_buf[oh + cap]  = odd;                                              \
  }

/** @brief Pairs laid out per block. */
#define DP_HB_BLOCK 128u
/** @brief The longest filter that goes by blocks: a block copies as much. */
#define DP_HB_TAPS_MAX 128u
/** @brief The fewest pairs worth a block: where its copies cost less than the
 *  waits they save. validate_resample_call_length on Zen 5: about 8 pairs for
 *  19 taps. Longer filters need more, and lose in between: RESAMPLER.md, "What
 *  got slower". For 63 taps with Clang, complex input, portable build, it is
 *  about 2,000 pairs, or never. */
#define DP_HB_RUN_MIN 16u
/** @brief The most pairs that go through the rings one at a time: pushing
 *  several first pays from 3 pairs on, on the same table. */
#define DP_HB_STEP_MAX 2u

/** @brief Define pfx_pairs(), which filters @p n pairs; of the first, the even
 *         sample may be the one the state holds. OUTPUT_AT is called from one
 *         place: a long call and short ones then agree to the bit. */
#define DP_HB_PAIRS(pfx, STATE_T, IN_T, OUTPUT_AT, AFTER)                     \
  /* n outputs. With e and o from there: output i has its newest samples at   \
     e + n - 1 - i and its like in o. With e NULL from the rings, each after  \
     its pair is pushed: (*first, in[0]), (in[1], in[2]), ... By address:     \
     gcc hands a complex value over through the stack, written in halves and  \
     read whole, the very wait this file is about. `laid` is                  \
     volatile so that the loop is compiled once, not once for each way. */    \
  static DP_ONE_BODY void pfx##_run (STATE_T *r, const IN_T *e,               \
                                     const IN_T *o, const IN_T *first,        \
                                     const IN_T *in, size_t n,                \
                                     float _Complex *out)                     \
  {                                                                           \
    const volatile int laid = e != NULL;                                      \
    for (size_t i = 0; i < n; i++)                                            \
      {                                                                       \
        const IN_T *ep, *op;                                                  \
        if (laid)                                                             \
          {                                                                   \
            ep = e + n - 1u - i;                                              \
            op = o + n - 1u - i;                                              \
          }                                                                   \
        else                                                                  \
          {                                                                   \
            pfx##_push (r, i ? in[2u * i - 1u] : *first, in[2u * i]);         \
            ep = &r->even_buf[r->even_head];                                  \
            op = &r->odd_buf[r->odd_head];                                    \
          }                                                                   \
        out[i] = OUTPUT_AT (r, ep, op, i);                                    \
      }                                                                       \
    AFTER (r, n);                                                             \
  }                                                                           \
                                                                              \
  static void pfx##_blocks (STATE_T *r, const IN_T *in, size_t n,             \
                            float _Complex *out)                              \
  {                                                                           \
    const size_t N = r->num_taps;                                             \
    IN_T         e[DP_HB_BLOCK + DP_HB_TAPS_MAX];                             \
    IN_T         o[DP_HB_BLOCK + DP_HB_TAPS_MAX];                             \
                                                                              \
    memcpy (e, &r->even_buf[r->even_head], N * sizeof *e);                    \
    memcpy (o, &r->odd_buf[r->odd_head], N * sizeof *o);                      \
    /* Only the last even_cap pairs stay in the rings. */                     \
    const size_t keep = n < r->even_cap ? n : r->even_cap;                    \
    r->even_head      = (r->even_head - (n - keep)) & r->even_mask;           \
    r->odd_head       = (r->odd_head - (n - keep)) & r->even_mask;            \
    for (size_t m = n - keep; m < n; m++)                                     \
      pfx##_push (r, in[2 * m], in[2 * m + 1]);                               \
    for (size_t m = 0; m < n;)                                                \
      {                                                                       \
        const size_t c = n - m < DP_HB_BLOCK ? n - m : DP_HB_BLOCK;           \
        memmove (e + c, e, N * sizeof *e);                                    \
        memmove (o + c, o, N * sizeof *o);                                    \
        for (size_t i = 0; i < c; i++)                                        \
          {                                                                   \
            e[c - 1 - i] = in[2 * (m + i)];                                   \
            o[c - 1 - i] = in[2 * (m + i) + 1];                               \
          }                                                                   \
        pfx##_run (r, e, o, NULL, NULL, c, out + m);                          \
        m += c;                                                               \
      }                                                                       \
  }                                                                           \
                                                                              \
  /* More than DP_HB_STEP_MAX pairs. Not inlined: a short call would set up   \
     and check the blocks' frame. */                                          \
  static DP_ONE_BODY void pfx##_many (STATE_T *r, const IN_T *in, size_t n,   \
                          float _Complex *out)                                \
  {                                                                           \
    if (n >= DP_HB_RUN_MIN && r->num_taps <= DP_HB_TAPS_MAX)                  \
      {                                                                       \
        pfx##_blocks (r, in, n, out);                                         \
        return;                                                               \
      }                                                                       \
    /* Pairs that fit the rings beside the window of the first of them. */    \
    const size_t fit = r->even_cap - r->num_taps + 1;                         \
    for (size_t m = 0; m < n;)                                                \
      {                                                                       \
        const size_t c = n - m < fit ? n - m : fit;                           \
        for (size_t i = m; i < m + c; i++)                                    \
          pfx##_push (r, in[2 * i], in[2 * i + 1]);                           \
        pfx##_run (r, &r->even_buf[r->even_head], &r->odd_buf[r->odd_head],   \
                   NULL, NULL, c, out + m);                                   \
        m += c;                                                               \
      }                                                                       \
  }                                                                           \
                                                                              \
  static inline void pfx##_pairs (STATE_T *r, const IN_T *in, size_t held,    \
                                  size_t n, float _Complex *out)              \
  {                                                                           \
    if (n <= DP_HB_STEP_MAX)                                                  \
      {                                                                       \
        pfx##_run (r, NULL, NULL, held ? &r->pending : in, in + 1u - held, n, \
                   out);                                                      \
        return;                                                               \
      }                                                                       \
    if (held)                                                                 \
      pfx##_run (r, NULL, NULL, &r->pending, in, 1u, out);                    \
    pfx##_many (r, in + held, n - held, out + held);                          \
  }

/** @brief See the file's comment. */
#define DP_HB_EXECUTE(pfx, STATE_T, IN_T, OUTPUT_AT, AFTER)                   \
  DP_HB_PUSH (pfx, STATE_T, IN_T)                                             \
  DP_HB_PAIRS (pfx, STATE_T, IN_T, OUTPUT_AT, AFTER)                          \
  static inline size_t pfx##_execute (STATE_T *r, const IN_T *in,             \
                                      size_t num_in, float _Complex *out,     \
                                      size_t max_out)                         \
  {                                                                           \
    /* A held sample is the first pair's even one. */                         \
    const size_t held = r->has_pending != 0;                                  \
    size_t       n = (num_in + held) / 2u, xi = 0;                            \
    n = n < max_out ? n : max_out;                                            \
    if (n)                                                                    \
      {                                                                       \
        pfx##_pairs (r, in, held, n, out);                                    \
        xi = 2u * n - held;                                                   \
        if (held)                                                             \
          r->pending = 0; /* consumed: the blob carries no stale sample */    \
        r->has_pending = 0;                                                   \
      }                                                                       \
    /* Hold a trailing even sample only when it is the LAST input: with the   \
       output full and pairs still waiting, stop at the pair boundary         \
       instead, so nothing is dropped and the caller resumes at               \
       in + consumed (doppler#2643). A later pair would otherwise be          \
       skipped, and the held sample paired with unrelated input. */           \
    if (xi + 1u == num_in && !r->has_pending)                                 \
      {                                                                       \
        r->pending     = in[xi];                                              \
        r->has_pending = 1;                                                   \
        xi++;                                                                 \
      }                                                                       \
    r->consumed = xi;                                                         \
    return n;                                                                 \
  }

#else /* not x86-64 */

/** @brief See the file's comment. */
#define DP_HB_EXECUTE(pfx, STATE_T, IN_T, OUTPUT_AT, AFTER)                   \
  static inline void pfx##_push_even (STATE_T *r, IN_T x)                     \
  {                                                                           \
    r->even_head = (r->even_head - 1u) & r->even_mask;                        \
    r->even_buf[r->even_head]               = x;                              \
    r->even_buf[r->even_head + r->even_cap] = x;                              \
  }                                                                           \
                                                                              \
  static inline void pfx##_push_odd (STATE_T *r, IN_T x)                      \
  {                                                                           \
    r->odd_head = (r->odd_head - 1u) & r->even_mask;                          \
    r->odd_buf[r->odd_head]               = x;                                \
    r->odd_buf[r->odd_head + r->even_cap] = x;                                \
  }                                                                           \
                                                                              \
  static inline float _Complex pfx##_output (STATE_T *r)                      \
  {                                                                           \
    const float _Complex y = OUTPUT_AT (r, &r->even_buf[r->even_head],        \
                                        &r->odd_buf[r->odd_head], 0u);        \
    AFTER (r, 1u);                                                            \
    return y;                                                                 \
  }                                                                           \
                                                                              \
  static inline size_t pfx##_execute (STATE_T *r, const IN_T *in,             \
                                      size_t num_in, float _Complex *out,     \
                                      size_t max_out)                         \
  {                                                                           \
    r->consumed = 0;                                                          \
    if (!num_in)                                                              \
      return 0;                                                               \
    size_t oi = 0, xi = 0;                                                    \
    /* A held sample is the first pair's even one. */                         \
    if (r->has_pending && oi < max_out)                                       \
      {                                                                       \
        pfx##_push_even (r, r->pending);                                      \
        pfx##_push_odd (r, in[xi++]);                                         \
        out[oi++]      = pfx##_output (r);                                    \
        r->has_pending = 0;                                                   \
        r->pending     = 0; /* consumed: the blob carries no stale sample */  \
      }                                                                       \
    while (xi + 1 < num_in && oi < max_out)                                   \
      {                                                                       \
        pfx##_push_even (r, in[xi]);                                          \
        pfx##_push_odd (r, in[xi + 1]);                                       \
        xi += 2;                                                              \
        out[oi++] = pfx##_output (r);                                         \
      }                                                                       \
    /* Held only when it is the LAST input, as above. */                      \
    if (xi + 1 == num_in && !r->has_pending)                                  \
      {                                                                       \
        r->pending     = in[xi];                                              \
        r->has_pending = 1;                                                   \
        xi++;                                                                 \
      }                                                                       \
    r->consumed = xi;                                                         \
    return oi;                                                                \
  }

#endif

#endif /* DP_HBDECIM_PRIVATE_H */
