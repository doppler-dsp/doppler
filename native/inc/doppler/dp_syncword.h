/**
 * @file dp_syncword.h
 * @brief Finding a known bit pattern in an unpacked bit stream — the sync
 * word search, and the arithmetic for choosing its threshold.
 *
 * A frame synchroniser correlates a marker it knows against the bits it is
 * handed, in both polarities, and reports the first offset close enough to
 * accept. That is one kernel, and every framing that has a sync word wants
 * it: CCSDS calls its 32-bit marker an ASM and `dp_ccsds_tm_asm_find` is this
 * function configured with `0x1ACFFC1D`, exactly as `dp_CCSDS_TM_CONV`
 * configures `dp_conv_code_t`. The standard picks a pattern; the search is not
 * the standard's.
 *
 * Header-only (like `dp_crc16.h`) so no component grows a link-line
 * dependency for a kernel this size — a receiver correlating a marker
 * should not link a Reed-Solomon encoder to do it.
 *
 * Bit convention: **unpacked** bits, one per byte in the LSB, which is what
 * `dp_wfm_frame_assemble`, `dp_crc16_ccitt`, `dp_ccsds_tm_randomise` and the
 * spreader
 * already pass around.
 *
 * ## Choosing @p max_errors — it is not a property of the marker
 *
 * The threshold is the whole of the trade, and the number a caller needs is
 * a function of **how much stream they search**, not of how long the marker
 * is. A 32-bit marker invites "half of 32 is 16, so 8 sounds safe", and 8
 * finds the marker at its true offset only 58 % of the time on a stream with
 * no channel errors at all — because each preceding offset is an independent
 * chance to false-hit first, and the search reports the FIRST acceptable
 * offset rather than the best one.
 *
 * So the arithmetic ships beside the search. Per offset, a random window
 * lands within @p t of an @p n -bit marker in one polarity or the other with
 *
 *   P_fa(n, t) = 2 * sum_{i <= t} C(n, i) / 2^n      (`dp_syncword_search_pfa`)
 *
 * and over @p W offsets tried ahead of the true marker the chance one of
 * them wins the race is `1 - (1 - P_fa)^W`. `dp_syncword_max_errors`
 * inverts that: give it the window and the false-frame rate you will accept
 * and it returns the largest threshold that holds.
 *
 * Measured for the 32-bit CCSDS marker (doppler#897, and
 * `src/doppler/tests/validation/ccsds_tm/results.md` §2.2–2.3): the measured
 * false-alarm rate tracks the closed form above to within 20 % at every
 * threshold where the count supports a rate, `t <= 1` produced zero false
 * markers in 2000000 random bits, and polarity was never once reported
 * wrong in 155901 detections.
 */
#ifndef DP_SYNCWORD_H
#define DP_SYNCWORD_H

#include <math.h>
#include "doppler/clib_common.h"
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Where a marker was found, and in which polarity.
 *
 * @c inverted is not a curiosity. A BPSK carrier recovered by a loop with a
 * 180-degree ambiguity delivers the whole stream complemented, and a marker
 * that no randomiser covers is the only thing in a frame that can say so —
 * it looks the same in every frame and in exactly one polarity.
 */
typedef struct
{
  size_t   offset;   /**< Bit index where the marker starts       */
  int      inverted; /**< The stream is complemented              */
  unsigned errors;   /**< Hamming distance to the marker there    */
} dp_syncword_hit_t;

/**
 * @brief Find the first marker in a run of unpacked bits, either polarity.
 *
 * Correlates @p marker against every bit offset and against its complement,
 * and reports the **first** offset whose Hamming distance is at most
 * @p max_errors.
 *
 * First rather than best, and the difference matters: a best-match search
 * has to see the whole stream before it can answer, which a frame
 * synchroniser reading a live capture cannot do. First-below-threshold is
 * what is implementable in both settings, so it is what this promises — and
 * it is why @p max_errors must be chosen against the search window, as the
 * file comment sets out.
 *
 * @param bits        Unpacked bits, one per byte.
 * @param n_bits      Number of bits.
 * @param marker      The pattern to find, unpacked bits, one per byte.
 * @param n_marker    Length of @p marker in bits.
 * @param max_errors  Largest tolerated Hamming distance, in bits.
 * @param hit         Receives the location; untouched when nothing matched.
 * @return            Non-zero if a marker was found.
 */
static inline int
dp_syncword_search (const uint8_t *bits, size_t n_bits, const uint8_t *marker,
                  size_t n_marker, unsigned max_errors,
                  dp_syncword_hit_t *hit)
{
  if (n_marker == 0u || n_bits < n_marker)
    return 0;

  const size_t last = n_bits - n_marker;
  for (size_t off = 0; off <= last; off++)
    {
      /* Both polarities in one pass: a bit that disagrees with the marker
         agrees with its complement, so the two distances sum to the marker
         length and one comparison yields both. */
      unsigned d = 0;
      for (size_t i = 0; i < n_marker; i++)
        d += (unsigned)((bits[off + i] & 1u) ^ (marker[i] & 1u));

      const unsigned dinv = (unsigned)n_marker - d;
      if (d <= max_errors || dinv <= max_errors)
        {
          const int inv = dinv < d;
          hit->offset   = off;
          hit->inverted = inv;
          hit->errors   = inv ? dinv : d;
          return 1;
        }
    }
  return 0;
}

/**
 * @brief Find a marker that resembles itself a few bits away.
 *
 * A marker that repeats, such as an alternating run ahead of a start word,
 * is within tolerance at offsets before its true one, and
 * `dp_syncword_search` stops at the first of them. This keeps looking for
 * @p span offsets after that first acceptable one and reports the offset
 * with the fewest errors, the earliest on a tie.
 *
 * Whether anything is found does not depend on @p span: it is settled at the
 * first acceptable offset, so `dp_syncword_max_errors` sizes @p max_errors
 * for this search as it does for that one. Only the place, and the polarity
 * with it, can move.
 *
 * Take @p span as the length of the part that repeats. A live reader has to
 * hold `span + n_marker` bits after the first acceptable offset before the
 * answer is final.
 *
 * @param bits        Unpacked bits, one per byte.
 * @param n_bits      Number of bits.
 * @param marker      The pattern to find, unpacked bits, one per byte.
 * @param n_marker    Length of @p marker in bits.
 * @param max_errors  Largest tolerated Hamming distance, in bits.
 * @param span        Offsets compared after the first acceptable one; 0 is
 *                    `dp_syncword_search`.
 * @param hit         Receives the location; untouched when nothing matched.
 * @return            Non-zero if a marker was found.
 */
static inline int
dp_syncword_search_span (const uint8_t *bits, size_t n_bits,
                         const uint8_t *marker, size_t n_marker,
                         unsigned max_errors, size_t span,
                         dp_syncword_hit_t *hit)
{
  if (!dp_syncword_search (bits, n_bits, marker, n_marker, max_errors, hit))
    return 0;

  /* The last offset that competes. Each pass asks the same search for
     strictly fewer errors than the best so far, so it ends at the fewest,
     and an equal one further on never replaces it. */
  const size_t room = n_bits - n_marker - hit->offset;
  const size_t last = hit->offset + (span < room ? span : room);
  while (hit->errors > 0u && hit->offset < last)
    {
      const size_t      from = hit->offset + 1u;
      dp_syncword_hit_t h;
      if (!dp_syncword_search (bits + from, last - from + n_marker, marker,
                               n_marker, hit->errors - 1u, &h))
        break;
      h.offset += from;
      *hit = h;
    }
  return 1;
}

/* Internal: C(k, i) times two powers, all in log space: `lgn1` is
   dp_lgamma (k + 1), `bad` and `good` the logarithms of the two bases. */
static inline double
dp_syncword_term_ (double k, double i, double lgn1, double bad, double good)
{
  return exp (lgn1 - dp_lgamma (i + 1.0) - dp_lgamma (k - i + 1.0) + i * bad
              + (k - i) * good);
}

/**
 * @brief Probability that @p k bits hold at most @p t errors, each wrong with
 *        probability @p ber.
 *
 * `sum_{i <= t} C(k, i) ber^i (1 - ber)^(k - i)`, summed in log space rather
 * than as binomial coefficients, so a long marker (`C(1030, 515)` overflows a
 * double) is no different from a short one.
 *
 * One less this is how often a marker of @p k bits is missed at a tolerance
 * of @p t.
 *
 * @param k    Number of bits; with 0 there is nothing to get wrong.
 * @param t    Most errors allowed; below 0 nothing is.
 * @param ber  How often a bit is wrong, 0 to 1; 0.5 for random bits.
 * @return     Probability in &#91;0, 1&#93;.
 */
static inline double
dp_syncword_tail_at (size_t k, long t, double ber)
{
  if (t < 0)
    return 0.0;
  if ((size_t)t >= k || !(ber > 0.0))
    return 1.0;
  if (ber >= 1.0)
    return 0.0;
  const double n    = (double)k;
  const double lgn1 = dp_lgamma (n + 1.0);
  const double bad  = log (ber);
  const double good = log1p (-ber);
  double       s    = 0.0;
  for (long i = 0; i <= t; i++)
    s += dp_syncword_term_ (n, (double)i, lgn1, bad, good);
  return s;
}

/**
 * @brief Probability that @p k random bits hold at most @p t errors:
 *        dp_syncword_tail_at() with every bit as likely wrong as right.
 *
 * @param k  Number of random bits; with 0 there is nothing to get wrong.
 * @param t  Most errors allowed; below 0 nothing is.
 * @return   Probability in &#91;0, 1&#93;.
 */
static inline double
dp_syncword_tail (size_t k, long t)
{
  return dp_syncword_tail_at (k, t, 0.5);
}

/**
 * @brief Probability that ONE random offset false-hits an @p n_marker -bit
 * marker at a tolerance of @p max_errors.
 *
 * `P_fa = 2 * sum_{i <= max_errors} C(n, i) / 2^n` — the factor of two
 * because `dp_syncword_search` searches the complement too, and a random
 * window is as likely to land near one polarity as the other. The two
 * events are disjoint while `2 * max_errors < n_marker`; at and above that
 * every window matches in one polarity or the other, and the result is 1.
 *
 * This is the per-offset number. What a synchroniser actually cares about
 * is the whole window it searches — see `dp_syncword_max_errors`, which
 * is this function inverted through `1 - (1 - P_fa)^W`.
 *
 * @param n_marker    Marker length in bits; 0 gives 0.
 * @param max_errors  Tolerance in bits.
 * @return            Probability in &#91;0, 1&#93;.
 */
static inline double
dp_syncword_search_pfa (size_t n_marker, unsigned max_errors)
{
  if (n_marker == 0u)
    return 0.0;

  const size_t t_max = (size_t)max_errors < n_marker ? (size_t)max_errors
                                                     : n_marker;
  const double p     = 2.0 * dp_syncword_tail (n_marker, (long)t_max);
  return p > 1.0 ? 1.0 : p;
}

/**
 * @brief How far a rate may lie over its limit and still meet it, as a share
 *        of the limit: the room two computations of one number need.
 *
 * A limit is often the rate of another marker, so a rate can be the limit
 * itself, and then the last digit would decide, which depends on the way the
 * number was worked out and on the platform's logarithm.
 *
 * - The sums above are good to about `4 n ln (n)` steps of a double for a
 *   marker of n bits: 1 in 1e11 at 1,024 bits, still under this at 100,000.
 * - One more error allowed raises the rate by a share of at least `2 / n`
 *   while it is a rate and not yet 1, since the new term is no smaller than
 *   any before it: 1 in 512 at 1,024 bits. So no other tolerance slips
 *   under a limit.
 */
#define DP_SYNCWORD_TIE 1e-9

/**
 * @brief Is a false-start rate over its limit, a tie apart
 *        (@ref DP_SYNCWORD_TIE)?
 *
 * The room is a share of `limit (1 - limit)` and not of the limit, so that a
 * limit next to 1 keeps its meaning too.
 *
 * @param rate   A probability.
 * @param limit  The largest one allowed.
 * @return       Non-zero when @p rate does not meet @p limit.
 */
static inline int
dp_syncword_over (double rate, double limit)
{
  return rate > limit + DP_SYNCWORD_TIE * limit * (1.0 - limit);
}

/**
 * @brief The largest tolerance whose false-frame rate over a search window
 * still meets @p pfa.
 *
 * The counterpart of `det_threshold` for this detector, and the answer to
 * the question the signature of `dp_syncword_search` cannot ask: a caller
 * knows how much stream their synchroniser reads before the marker arrives,
 * and that — not the marker length — is what sets the threshold.
 *
 * Every offset ahead of the true marker is an independent chance to win the
 * race, so `P = 1 - (1 - P_fa(n, t))^W`. `P` rises with `t`, so the largest
 * `t` that holds is the most tolerant threshold that keeps the false-frame
 * rate at or under @p pfa. A rate that is @p pfa itself meets it, whichever
 * way @p pfa was worked out (@ref DP_SYNCWORD_TIE).
 *
 * @param n_marker     Marker length in bits.
 * @param window_bits  Offsets tried AHEAD of the marker — the length of
 *                     stream searched, not the length of the frame.
 * @param pfa          Tolerated probability that the window produces a
 *                     false frame.
 * @return             Tolerance in bits, or -1 when even an exact match
 *                     (`t = 0`) exceeds @p pfa over that window.
 */
static inline int
dp_syncword_max_errors (size_t n_marker, size_t window_bits, double pfa)
{
  /* dp_syncword_search_pfa() of each t in turn, its sum kept from one to the
     next: a frame of thousands of bits is asked for as well as a marker. */
  const double n = (double)n_marker, half = log (0.5);
  const double lgn1 = dp_lgamma (n + 1.0);
  double       sum  = 0.0;
  int          best = -1;
  for (size_t t = 0; t <= n_marker; t++)
    {
      double p = 1.0;
      if (t < n_marker)
        {
          sum += dp_syncword_term_ (n, (double)t, lgn1, half, half);
          p = 2.0 * sum > 1.0 ? 1.0 : 2.0 * sum;
        }
      else if (n_marker == 0u)
        p = 0.0;
      /* -expm1(W log1p(-p)) is 1 - (1-p)^W without cancelling to zero at
         the small p that a usable threshold actually produces. */
      const double win = -expm1 ((double)window_bits * log1p (-p));
      if (dp_syncword_over (win, pfa))
        break;
      best = (int)t;
    }
  return best;
}

/**
 * @brief The largest tolerance for a marker that is looked for at EVERY
 * offset of a stream, given what the marker's own bits allow.
 *
 * dp_syncword_max_errors() knows a marker's length and nothing else, so it
 * allows a run of alternating bits as many errors as any other 32 bits,
 * although that marker is found again two bits later. This one reads the
 * marker. It returns the largest tolerance at which both of these start a
 * false frame at most once in `1 / pfa` offsets:
 *
 * - random data, by dp_syncword_search_pfa();
 * - the marker itself, sent once and looked for at each of the offsets that
 *   overlap it, early and late, with random bits around it: the mean over
 *   those offsets, either polarity.
 *
 * With @p pfa taken from a marker whose tolerance is given, another marker
 * gets the tolerance that is as safe. CCSDS 231.0-B-4 allows one error in the
 * 16 bits of `0xEB90`; held to that, `0xFAF320` may have 3, `0x1ACFFC1D` may
 * have 5, and an alternating run none at all.
 *
 * It is the most a marker may have, not the best: a long one is found as
 * surely with far fewer, and starts far less often in noise
 * (dp_syncword_marker_errors()).
 *
 * @param marker    The pattern, unpacked bits, one per byte.
 * @param n_marker  Its length in bits.
 * @param pfa       Tolerated false starts per offset.
 * @return          Tolerance in bits, or -1 when even an exact match exceeds
 *                  @p pfa: the marker is too short, or repeats itself.
 *
 * @code
 * static const uint8_t eb90[16]
 *     = { 1, 1, 1, 0, 1, 0, 1, 1, 1, 0, 0, 1, 0, 0, 0, 0 };
 * static const uint8_t run[16]
 *     = { 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0 };
 * const double pfa = dp_syncword_search_pfa (16, 1); // one in 1,928
 * if (dp_syncword_stream_errors (eb90, 16, pfa) != 1
 *     || dp_syncword_stream_errors (run, 16, pfa) != -1)
 *   return 1;
 * @endcode
 */
static inline int
dp_syncword_stream_errors (const uint8_t *marker, size_t n_marker, double pfa)
{
  int best = -1;
  for (size_t t = 0; n_marker && t <= n_marker; t++)
    {
      if (dp_syncword_over (dp_syncword_search_pfa (n_marker, (unsigned)t),
                            pfa))
        break;
      /* k bits early and k bits late overlap the same bits against each
         other, so one of the two stands for both. */
      double own = 0.0;
      for (size_t k = 1; k < n_marker; k++)
        {
          long d = 0;
          for (size_t i = k; i < n_marker; i++)
            d += (long)((marker[i] ^ marker[i - k]) & 1u);
          const double p
              = dp_syncword_tail (k, (long)t - d)
                + dp_syncword_tail (k, (long)t - ((long)(n_marker - k) - d));
          own += p < 1.0 ? p : 1.0;
        }
      if (n_marker > 1u
          && dp_syncword_over (own / (double)(n_marker - 1u), pfa))
        break;
      best = (int)t;
    }
  return best;
}

/** Bits of the marker others are measured against: CCSDS 231.0-B-4's
 *  `0xEB90`. */
#define DP_SYNCWORD_REF_BITS 16u
/** Errors that standard allows in it. */
#define DP_SYNCWORD_REF_ERRORS 1u
/** The bit error rate two markers are compared at when no better one is
 *  known. 1 in 10 is BPSK at an Es/N0 of -0.9 dB, worse than any uncoded link
 *  a marker is looked for on (1 in 80 at 4 dB). A worse channel only ever asks
 *  for more errors, so a number on the high side errs towards finding the
 *  marker. */
#define DP_SYNCWORD_REF_BER 0.1

/**
 * @brief The tolerance to use for a marker when nobody has chosen one: found
 *        as surely as CCSDS 231.0-B-4's, and no less safe than it.
 *
 * That standard allows one error in the 16 bits of `0xEB90`. This returns the
 * fewest errors at which @p marker is missed no more often than that one is,
 * with @p ber of the bits wrong. A longer marker spends the rest of its length
 * on not starting in noise.
 *
 * It is never more than dp_syncword_stream_errors() allows at the false-start
 * rate of `0xEB90`, one in 1,928 random bits. Where that is the smaller number
 * the marker is missed more often.
 *
 * At DP_SYNCWORD_REF_BER: 1 for `0xEB90`, 2 for `0xFAF320`, 3 for
 * `0x1ACFFC1D`, 6 for a marker of 64 bits.
 *
 * @param marker    The pattern, unpacked bits, one per byte.
 * @param n_marker  Its length in bits.
 * @param ber       The bit error rate to compare at, 0 to 0.5;
 *                  #DP_SYNCWORD_REF_BER unless you know yours. More asks for
 *                  the same tolerance or a larger one.
 * @return          Tolerance in bits, or -1 for a marker that
 *                  dp_syncword_stream_errors() refuses: too short, or one that
 *                  repeats itself.
 *
 * @code
 * static const uint8_t eb90[16]
 *     = { 1, 1, 1, 0, 1, 0, 1, 1, 1, 0, 0, 1, 0, 0, 0, 0 };
 * if (dp_syncword_marker_errors (eb90, 16, DP_SYNCWORD_REF_BER) != 1)
 *   return 1;
 * @endcode
 */
static inline int
dp_syncword_marker_errors (const uint8_t *marker, size_t n_marker, double ber)
{
  const int most = dp_syncword_stream_errors (
      marker, n_marker,
      dp_syncword_search_pfa (DP_SYNCWORD_REF_BITS, DP_SYNCWORD_REF_ERRORS));
  const double missed
      = 1.0
        - dp_syncword_tail_at (DP_SYNCWORD_REF_BITS,
                               (long)DP_SYNCWORD_REF_ERRORS, ber);
  int t = 0;
  while (t < most
         && dp_syncword_over (
             1.0 - dp_syncword_tail_at (n_marker, (long)t, ber), missed))
    t++;
  return most < 0 ? -1 : t;
}

#ifdef __cplusplus
}
#endif

#endif /* DP_SYNCWORD_H */
