#include "doppler/detection/detection_core.h"
#include <math.h>
#include <stdlib.h>

/* Two-state dynamic programme over the error state of the decisions. For a
 * constant truth, a decision error e_k is iid Bernoulli(pe), and the
 * transition count N_c = #{k : e_k != e_{k-1}} over the B-1 adjacent pairs.
 * The flips come in pairs, so N_c is not Binomial; the DP is exact. */

#define DET_TRANS_BMAX 4096

/* pmf[j] = P(N_c = j) for j = 0..B-1 (the B-1 pairs). */
static int
gap_pmf (size_t B, double pe, double *pmf)
{
  /* p[s][c]: probability that the last error state is s with c flips so
   * far. Two rolling rows over the count, so memory is O(B). */
  double *cur0 = dp_xcalloc (B, sizeof *cur0),
         *cur1 = dp_xcalloc (B, sizeof *cur1);
  double *nxt0 = dp_xcalloc (B, sizeof *nxt0),
         *nxt1 = dp_xcalloc (B, sizeof *nxt1);
  cur0[0]      = 1.0 - pe; /* first decision correct */
  cur1[0]      = pe;       /* first decision in error */
  for (size_t step = 0; step < B - 1; step++)
    {
      for (size_t c = 0; c < B; c++)
        nxt0[c] = nxt1[c] = 0.0;
      for (size_t c = 0; c < B; c++)
        {
          /* stay: no flip */
          nxt0[c] += cur0[c] * (1.0 - pe);
          nxt1[c] += cur1[c] * pe;
          /* switch: one flip, so the count moves up by one */
          if (c + 1 < B)
            {
              nxt1[c + 1] += cur0[c] * pe;
              nxt0[c + 1] += cur1[c] * (1.0 - pe);
            }
        }
      double *t;
      t    = cur0;
      cur0 = nxt0;
      nxt0 = t;
      t    = cur1;
      cur1 = nxt1;
      nxt1 = t;
    }
  for (size_t c = 0; c < B; c++)
    pmf[c] = cur0[c] + cur1[c];
  free (cur0);
  free (cur1);
  free (nxt0);
  free (nxt1);
  return DP_OK;
}

/* P(Binomial(n, 1/2) = j) in log space, so B in the hundreds does not
 * underflow. */
static double
binom_half_pmf (size_t n, size_t j)
{
  double lg = dp_lgamma ((double)n + 1.0) - dp_lgamma ((double)j + 1.0)
              - dp_lgamma ((double)(n - j) + 1.0) - (double)n * log (2.0);
  return exp (lg);
}

static int
valid_block (size_t B, double pe)
{
  return B >= 2 && B <= DET_TRANS_BMAX && pe >= 0.0 && pe <= 1.0;
}

double
dp_det_transition_tail (size_t B, double pe, uint32_t k, int model)
{
  if (!valid_block (B, pe) || k > B - 1)
    return -1.0;
  size_t n = B - 1; /* adjacent pairs */
  if (model == DP_DET_TRANS_GAP)
    {
      double *pmf = dp_xcalloc (B, sizeof *pmf);
      gap_pmf (B, pe, pmf);
      double tail = 0.0;
      for (size_t c = k; c < B; c++)
        tail += pmf[c];
      free (pmf);
      return tail;
    }
  if (model == DP_DET_TRANS_DATA)
    {
      double miss = 0.0;
      for (size_t j = 0; j < k; j++)
        miss += binom_half_pmf (n, j);
      return miss;
    }
  return -1.0;
}

int
dp_det_transition_threshold (size_t B, double pe, double target,
                             uint32_t *k_out, double *miss)
{
  if (!valid_block (B, pe) || !(target > 0.0 && target < 1.0) || !k_out)
    return DP_ERR_INVALID;
  double *pmf = dp_xcalloc (B, sizeof *pmf);
  gap_pmf (B, pe, pmf);
  /* gap tail at k is sum_{c>=k} pmf[c]; data miss at k is sum_{j<k}
   * Binomial(B-1, 1/2). Scan k upward: the gap tail falls and the data miss
   * rises, so the first k meeting both is the threshold. */
  double tail_ge = 0.0;
  for (size_t c = 0; c < B; c++)
    tail_ge += pmf[c];
  double best      = 2.0;
  double data_miss = 0.0;
  for (size_t k = 0; k < B; k++)
    {
      if (k > 0)
        {
          tail_ge -= pmf[k - 1];
          data_miss += binom_half_pmf (B - 1, k - 1);
        }
      double worst = tail_ge > data_miss ? tail_ge : data_miss;
      if (worst < best)
        best = worst;
      if (tail_ge <= target && data_miss <= target)
        {
          *k_out = (uint32_t)k;
          free (pmf);
          if (miss)
            *miss = worst;
          return DP_OK;
        }
    }
  free (pmf);
  if (miss)
    *miss = best;
  return DP_ERR_INVALID;
}
