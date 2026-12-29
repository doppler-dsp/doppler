

# File dp\_syncword.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**dp\_syncword.h**](dp__syncword_8h.md)

[Go to the documentation of this file](dp__syncword_8h.md)


```C++

#ifndef DP_SYNCWORD_H
#define DP_SYNCWORD_H

#include <math.h>
#include "doppler/clib_common.h"
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct
{
  size_t   offset;   
  int      inverted; 
  unsigned errors;   
} dp_syncword_hit_t;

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

static inline double
dp_syncword_tail (size_t k, long t)
{
  return dp_syncword_tail_at (k, t, 0.5);
}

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

#define DP_SYNCWORD_TIE 1e-9

static inline int
dp_syncword_over (double rate, double limit)
{
  return rate > limit + DP_SYNCWORD_TIE * limit * (1.0 - limit);
}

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

#define DP_SYNCWORD_REF_BITS 16u
#define DP_SYNCWORD_REF_ERRORS 1u
#define DP_SYNCWORD_REF_BER 0.1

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
```


