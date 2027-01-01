/**
 * @file hbdecim_private.h
 * @brief The delay lines of the two half-band decimators, written once.
 *
 * hbdecim_core.c filters complex samples and hbdecim_r2c_core.c real ones.
 * Each keeps its even and its odd input samples in a ring of its own, stored
 * twice so that any window is one piece of memory, newest sample first. What
 * they compute from the two windows differs; how samples get there does not.
 *
 * DP_HB_DELAY_LINES (pfx, STATE_T, IN_T, OUT_RUN) defines, for a state with
 * even_buf, odd_buf, even_head, odd_head, even_cap, even_mask and num_taps:
 *
 *     pfx_pairs (r, in, n, out)    n pairs in, n outputs
 *     pfx_pair (r, even, odd, out) one of each
 *
 * `OUT_RUN (r, e, o, c, out)` is the caller's filter: @p c outputs, where
 * output i has its newest samples at `e + c - 1 - i` and `o + c - 1 - i`.
 * Every output goes through that one function, so give it DP_ONE_BODY: a long
 * call and short ones then agree to the bit.
 *
 * The windows come from one of two places:
 *
 * - the rings. A filter shorter than its ring leaves room to push several
 *   pairs and filter them together: 14 for 19 taps in a ring of 32;
 * - a block on the stack, from DP_HB_RUN_MIN pairs up. A push and then a
 *   vector load read back a store narrower than the load, which a processor
 *   cannot forward and waits for (doppler#4295). A block has no such load.
 *
 * Input is read before the outputs it may share memory with are written, so
 * @p out may be @p in.
 */
#ifndef DP_HBDECIM_PRIVATE_H
#define DP_HBDECIM_PRIVATE_H

#include "doppler/hbdecim/hbdecim_r2c_core.h"

#include <stddef.h>
#include <string.h>

/** @brief 1 when the real-input decimator holds an input sample that waits
 *  for its partner, else 0. */
int dp__hbdecim_r2c_holds (const dp_hbdecim_r2c_state_t *r);

/** @brief Pairs laid out per block. */
#define DP_HB_BLOCK 128u
/** @brief The longest filter that goes by blocks: a block copies as much. */
#define DP_HB_TAPS_MAX 128u
/** @brief The fewest pairs worth a block: where its copies cost less than the
 *  waits they save. validate_resample_call_length, 19 to 128 taps, gcc and
 *  clang: about 8 pairs on Zen 5, and 64 to 128 on a Snapdragon X2, which
 *  waits little. */
#if defined(__x86_64__) || defined(_M_X64)
#define DP_HB_RUN_MIN 16u
#else
#define DP_HB_RUN_MIN 128u
#endif

/** @brief See the file's comment. */
#define DP_HB_DELAY_LINES(pfx, STATE_T, IN_T, OUT_RUN)                        \
  static inline void pfx##_push (STATE_T *r, IN_T even, IN_T odd)             \
  {                                                                           \
    r->even_head = (r->even_head - 1) & r->even_mask;                         \
    r->odd_head  = (r->odd_head - 1) & r->even_mask;                          \
    r->even_buf[r->even_head]               = even;                           \
    r->even_buf[r->even_head + r->even_cap] = even;                           \
    r->odd_buf[r->odd_head]                 = odd;                            \
    r->odd_buf[r->odd_head + r->even_cap]   = odd;                            \
  }                                                                           \
                                                                              \
  static inline void pfx##_pair (STATE_T *r, IN_T even, IN_T odd,             \
                                 float _Complex *out)                         \
  {                                                                           \
    pfx##_push (r, even, odd);                                                \
    OUT_RUN (r, &r->even_buf[r->even_head], &r->odd_buf[r->odd_head], 1,      \
             out);                                                            \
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
        OUT_RUN (r, e, o, c, out + m);                                        \
        m += c;                                                               \
      }                                                                       \
  }                                                                           \
                                                                              \
  static inline void pfx##_pairs (STATE_T *r, const IN_T *in, size_t n,       \
                                  float _Complex *out)                        \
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
        OUT_RUN (r, &r->even_buf[r->even_head], &r->odd_buf[r->odd_head], c,  \
                 out + m);                                                    \
        m += c;                                                               \
      }                                                                       \
  }

#endif /* DP_HBDECIM_PRIVATE_H */
