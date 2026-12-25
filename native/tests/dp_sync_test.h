/**
 * @file dp_sync_test.h
 * @brief How often a sync word search picks a wrong repeat of its marker.
 *
 * dp_syncword_max_errors() prices random bits. It does not price a marker
 * that resembles itself: a frame's opening, shifted by two bits, is nearly
 * the opening again. dp_sync_misplace_pred() prices that, from the marker's
 * own bits and the bit error rate, for dp_syncword_search_span().
 */
#ifndef DP_SYNC_TEST_H
#define DP_SYNC_TEST_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

/** @brief The longest marker dp_sync_misplace_pred() takes, in bits. */
#define DP_SYNC_PRED_MAX 256

/**
 * @brief Upper bound on the chance that a place other than the true one wins.
 *
 * The stream is zeros, the marker, then random bits, with independent bit
 * errors at @p ber. For every shift up to @p span either way, and each
 * polarity asked for, the exact law of (errors there) - (errors at the true
 * place) is built up bit by bit, since the two windows share most of their
 * bits. An earlier place wins a tie and a later one does not, as in the
 * search. The shifts' chances are summed, so the result is at or over the
 * true one, and close to it while it is small.
 *
 * An alternating run shifted by an odd number of bits is its own inverse,
 * so leaving out the inverted polarity misses more than half of the chance.
 *
 * @param marker    the marker, one bit a byte.
 * @param n         its length, at most #DP_SYNC_PRED_MAX.
 * @param ber       bit error rate.
 * @param span      shifts considered either way.
 * @param inverted  non-zero to count the inverted polarity too, as the
 *                  search does; 0 is the wrong answer, for a test to reject.
 * @return the bound, or -1.0 when @p n is out of range.
 */
static inline double
dp_sync_misplace_pred (const uint8_t *marker, size_t n, double ber,
                       size_t span, int inverted)
{
  enum
  {
    MID = DP_SYNC_PRED_MAX + 1,
    W   = 2 * MID + 1
  };
  if (n == 0u || n > DP_SYNC_PRED_MAX)
    return -1.0;
  double total = 0.0;
  for (int inv = 0; inv <= (inverted != 0); inv++)
    for (long s = -(long)span; s <= (long)span; s++)
      {
        if (s == 0 || s <= -(long)n || s >= (long)n)
          continue; /* no bits shared: random, priced elsewhere */
        const long from = s < 0 ? s : 0;
        const long to   = (long)n + (s > 0 ? s : 0);
        double     p[W] = { 0.0 };
        long       r    = 0; /* p is zero beyond MID +- r */
        p[MID]          = 1.0;
        for (long j = from; j < to; j++)
          {
            /* This bit's effect on the difference, -1, 0 or 1. */
            double step[3] = { 0.0, 0.0, 0.0 };
            for (int v = 0; v <= 1; v++)
              {
                /* v is the bit received; its chance given what was sent. */
                double pv = 0.5;
                if (j < (long)n)
                  pv = v == (j < 0 ? 0 : (marker[j] & 1)) ? 1.0 - ber : ber;
                int d = 1;
                if (j >= s && j < s + (long)n)
                  d += (v ^ inv) != (marker[j - s] & 1);
                if (j >= 0 && j < (long)n)
                  d -= v != (marker[j] & 1);
                step[d] += pv;
              }
            double q[W] = { 0.0 };
            for (long i = MID - r; i <= MID + r; i++)
              for (int d = 0; d < 3; d++)
                q[i + d - 1] += p[i] * step[d];
            memcpy (p, q, sizeof p);
            r += r < MID - 1;
          }
        for (long i = 0; i < MID + (s < 0); i++)
          total += p[i];
      }
  return total;
}

#endif /* DP_SYNC_TEST_H */
