/**
 * @file dp_edge_test.h
 * @brief The symbol clock's edges worked out in integers: the independent
 *        side of a test of dp_wfm_dsss_cont_edge() or of what uses it.
 *
 * The clock's rule (wfm_dsp.h) is the smallest chip `n` whose IEEE quotient
 * `n / cps` reaches `k`, with `cps` the stored double. This computes the same
 * chip with no floating-point division, so no compiler flag reaches it.
 */
#ifndef DP_EDGE_TEST_H
#define DP_EDGE_TEST_H

#include <math.h>
#include <stdint.h>

/**
 * Symbol `k`'s first chip under the STORED `cps` (finite, >= 1; `k` and the
 * chip under 2^50).
 *
 * `n / cps`, rounded to nearest, reaches `k` exactly when the true quotient is
 * at or above `k` less half the spacing of doubles just below `k`. A halfway
 * case goes to the even significand, which is `k`'s. With L = floor(log2 k)
 * the spacing is 2^(L - 52), or 2^(L - 53) when k is a power of two, so half
 * of it is 2^-q with q = 53 - L, or 54 - L. Write cps = M / 2^s with M a
 * 53-bit integer. Then
 *
 *     n >= M (k 2^q - 1) / 2^(q + s)
 *
 * and the edge is the right side rounded up. `M (k 2^q - 1)` is under 2^107,
 * so it is formed in two 64-bit words. Every case is covered by the one rule:
 * ties, near-ties and powers of two. At a power of two the narrower spacing
 * never decides an edge: `k cps` is a whole number of steps of 2^(L - s), and
 * cps 2^(L - 53), the wider half-spacing in chips, is under one such step.
 */
static inline uint64_t
dp_edge_stored (uint64_t k, double cps)
{
  if (k == 0)
    return 0;
  int            e;
  const double   f = frexp (cps, &e); /* cps = f 2^e, f in [0.5, 1) */
  const uint64_t m = (uint64_t)ldexp (f, 53);
  const int      s = 53 - e;
  int            l = 0;
  while (k >> (l + 1))
    l++;
  const int      q = (k & (k - 1)) ? 53 - l : 54 - l;
  const uint64_t t = (k << q) - 1u; /* under 2^54 */

  /* hi:lo = m t, by halves of 32 bits */
  const uint64_t m0 = m & 0xFFFFFFFFu, m1 = m >> 32;
  const uint64_t t0 = t & 0xFFFFFFFFu, t1 = t >> 32;
  const uint64_t p00 = m0 * t0, p01 = m0 * t1, p10 = m1 * t0;
  const uint64_t mid = (p00 >> 32) + (p01 & 0xFFFFFFFFu) + (p10 & 0xFFFFFFFFu);
  const uint64_t lo  = (p00 & 0xFFFFFFFFu) | (mid << 32);
  const uint64_t hi  = m1 * t1 + (p01 >> 32) + (p10 >> 32) + (mid >> 32);

  /* up to the next chip, a shift of q + s bits (1 to 106) */
  const int      sh = q + s;
  const uint64_t n  = sh >= 64 ? (sh == 64 ? hi : hi >> (sh - 64))
                               : (hi << (64 - sh)) | (lo >> sh);
  const uint64_t left
      = sh >= 64 ? lo | (sh == 64 ? 0 : hi & ((UINT64_C (1) << (sh - 64)) - 1))
                 : lo & ((UINT64_C (1) << sh) - 1);
  return n + (left != 0);
}

#endif /* DP_EDGE_TEST_H */
