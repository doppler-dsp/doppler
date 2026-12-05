#include "doppler/detection/detection_core.h"
#include <math.h>

/* Smallest transition threshold, found by bisection on the public tails.
 *
 * The gap tail f(k) = P(N_c >= k) falls in k, and the data miss
 * g(k) = P(N_c < k) rises, so the feasible set {k : f(k) <= target and
 * g(k) <= target} begins at the first k with f(k) <= target, and is
 * non-empty there exactly when g of that k is within target too. One
 * bisection finds it. The failure miss is min over k of max(f, g), which
 * sits at the crossing of f and g, so a second bisection on f <= g finds
 * the two candidates that can hold it. Each tail call is one exact DP, so
 * the search costs O(B^2 log B) where a scan over every k costs O(B^3). */

static double
gap_tail (size_t B, double pe, size_t k)
{
  return dp_det_transition_tail (B, pe, (uint32_t)k, DP_DET_TRANS_GAP);
}

static double
data_miss (size_t B, double pe, size_t k)
{
  return dp_det_transition_tail (B, pe, (uint32_t)k, DP_DET_TRANS_DATA);
}

int
dp_det_transition_threshold (size_t B, double pe, double target,
                             uint32_t *k_out, double *miss)
{
  if (!(target > 0.0 && target < 1.0) || !k_out)
    return DP_ERR_INVALID;
  /* The tail refuses an invalid block or error rate with a negative value,
   * and a valid one at k = 0 is the whole pmf, which is never negative. */
  if (dp_det_transition_tail (B, pe, 0, DP_DET_TRANS_GAP) < 0.0)
    return DP_ERR_INVALID;

  /* First k in [0, B) with f(k) <= target; B if no k reaches it. */
  size_t lo = 0, hi = B;
  while (lo < hi)
    {
      size_t mid = lo + (hi - lo) / 2;
      if (gap_tail (B, pe, mid) <= target)
        hi = mid;
      else
        lo = mid + 1;
    }
  if (lo < B && data_miss (B, pe, lo) <= target)
    {
      double f = gap_tail (B, pe, lo), g = data_miss (B, pe, lo);
      *k_out = (uint32_t)lo;
      if (miss)
        *miss = f > g ? f : g;
      return DP_OK;
    }

  /* Infeasible: the best achievable max(f, g) is at the crossing. f - g
   * falls in k, so the first k with f <= g starts the region where the
   * maximum is g (which rises), and the k just before it is where the
   * maximum is f (which falls). */
  size_t cross_lo = 0, cross_hi = B;
  while (cross_lo < cross_hi)
    {
      size_t mid = cross_lo + (cross_hi - cross_lo) / 2;
      if (gap_tail (B, pe, mid) <= data_miss (B, pe, mid))
        cross_hi = mid;
      else
        cross_lo = mid + 1;
    }
  double best = INFINITY;
  for (size_t c = cross_lo > 0 ? cross_lo - 1 : 0; c <= cross_lo && c < B; c++)
    {
      double f = gap_tail (B, pe, c), g = data_miss (B, pe, c);
      double worst = f > g ? f : g;
      if (worst < best)
        best = worst;
    }
  if (miss)
    *miss = best;
  return DP_ERR_INVALID;
}
