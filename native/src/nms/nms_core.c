/**
 * @file nms_core.c
 * @brief Streaming non-maximum suppression: the definition in nms_core.h,
 *        implemented with a monotonic deque.
 *
 * The rule is docs/design/detection-nms.md section 4. Restated here only
 * where the code relies on it:
 *
 *  - A sample enters the deque only if it is above the floor and not NaN.
 *    Its entry is popped from the back by any later, strictly larger sample,
 *    so the deque's values are non-increasing front to back. Equal values
 *    stay, which makes the first of a plateau the survivor (the tie rule).
 *  - Deciding centre c = t - W, the front is c exactly when c is above the
 *    floor, no later sample within W exceeded it, and no earlier in-window
 *    sample at least as large is still present. Every other case leaves an
 *    entry ahead of c at the front, or c absent.
 *  - Every index comparison is an unsigned difference, so the arithmetic is
 *    correct modulo 2^64. The index never needs to be rebased.
 */
#include "doppler/nms/nms_core.h"

#include "doppler/clib_common.h"

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

struct dp_det_nms_state
{
  size_t    W; /* half-width: a centre's decision sees W samples each way */
  float     floor; /* samples at or below this are never peaks               */
  size_t    cap;   /* ring capacity, 2W+1: the deque never holds more        */
  uint64_t *idx;   /* ring of absolute indices, front at head                */
  float    *val;   /* ring of values, parallel to idx                        */
  size_t    head;  /* ring slot of the front entry                           */
  size_t    count; /* entries in the deque                                   */
  uint64_t  next;  /* absolute index of the next sample to arrive            */
  uint64_t  start; /* index where the current window began (0, or the       */
                   /* index after the last flush)                            */
  size_t   seen;   /* samples in the current window, saturating at W+1       */
  uint64_t last_nan; /* index of the most recent NaN, valid when has_nan     */
  int      has_nan;
};

size_t
dp_det_nms_update_bound (size_t n, size_t half_width)
{
  /* ceil(n / (W+1)) with no n + W, which could overflow for huge n. */
  const size_t span = half_width + 1;
  return n / span + (n % span != 0);
}

size_t
dp_det_nms_flush_bound (size_t half_width)
{
  return half_width >= 1 ? 1 : 0;
}

dp_det_nms_state_t *
dp_det_nms_create (size_t half_width, float floor)
{
  /* 2W+1 must not overflow size_t; refuse rather than allocate a wrapped
   * capacity. */
  /* No allocation can exceed PTRDIFF_MAX bytes, so a window whose deque
   * would not fit is refused here, not at malloc. This also keeps 2W+1
   * far from size_t overflow. */
  if (half_width
      > (PTRDIFF_MAX / (sizeof (uint64_t) + sizeof (float)) - 1) / 2)
    return NULL;
  /* dp_mallocn takes the count as an argument and checks the product, and
   * it returns NULL on overflow or OOM, which create promises. */
  dp_det_nms_state_t *s = dp_mallocn (1, sizeof *s);
  if (!s)
    return NULL;
  s->W     = half_width;
  s->floor = floor;
  s->cap   = 2 * half_width + 1;
  s->idx   = dp_mallocn (s->cap, sizeof *s->idx);
  s->val   = dp_mallocn (s->cap, sizeof *s->val);
  if (!s->idx || !s->val)
    {
      free (s->idx);
      free (s->val);
      free (s);
      return NULL;
    }
  dp_det_nms_reset (s);
  return s;
}

void
dp_det_nms_destroy (dp_det_nms_state_t *s)
{
  if (!s)
    return;
  free (s->idx);
  free (s->val);
  free (s);
}

void
dp_det_nms_reset (dp_det_nms_state_t *s)
{
  s->head    = 0;
  s->count   = 0;
  s->next    = 0;
  s->start   = 0;
  s->seen    = 0;
  s->has_nan = 0;
}

void
dp_det_nms_set_floor (dp_det_nms_state_t *s, float floor)
{
  s->floor = floor;
}

float
dp_det_nms_floor (const dp_det_nms_state_t *s)
{
  return s->floor;
}

size_t
dp_det_nms_half_width (const dp_det_nms_state_t *s)
{
  return s->W;
}

/* The ring slot of the k-th entry from the front. */
static size_t
slot (const dp_det_nms_state_t *s, size_t k)
{
  size_t pos = s->head + k;
  return pos >= s->cap ? pos - s->cap : pos;
}

static void
push_back (dp_det_nms_state_t *s, uint64_t i, float v)
{
  const size_t p = slot (s, s->count);
  s->idx[p]      = i;
  s->val[p]      = v;
  s->count++;
}

static void
pop_front (dp_det_nms_state_t *s)
{
  s->head = slot (s, 1);
  s->count--;
}

static void
pop_back (dp_det_nms_state_t *s)
{
  s->count--;
}

/* Is centre c blocked by a NaN in [c-W, c+W]? Every NaN seen so far is at
 * most c+W, so the test is only whether the last one reaches back to c-W.
 * Written as a difference so it stays correct across the index wrap. */
static int
nan_blocks (const dp_det_nms_state_t *s, uint64_t c)
{
  if (!s->has_nan)
    return 0;
  return s->last_nan >= c || c - s->last_nan <= s->W;
}

size_t
dp_det_nms_update (dp_det_nms_state_t *s, const float *x, size_t n,
                   uint64_t *out_idx, float *out_val, size_t max_out)
{
  if (max_out < dp_det_nms_update_bound (n, s->W))
    return SIZE_MAX;

  size_t m = 0;
  for (size_t i = 0; i < n; i++)
    {
      const uint64_t t = s->next;
      const float    v = x[i];

      /* Expire before the push, so the deque holds at most 2W+1 entries:
       * the window of centre t-W is t-2W .. t. Expiring after the push
       * would briefly need 2W+2 slots. */
      while (s->count && t - s->idx[s->head] > 2 * s->W)
        pop_front (s);

      if (isnan (v))
        {
          s->has_nan  = 1;
          s->last_nan = t;
        }
      else if (v > s->floor)
        {
          /* Strictly smaller values leave; equal ones stay, so the first
           * of a plateau survives. */
          while (s->count && s->val[slot (s, s->count - 1)] < v)
            pop_back (s);
          push_back (s, t, v);
        }

      s->next = t + 1;
      if (s->seen < s->W + 1)
        s->seen++;

      /* Decide centre c = t - W once W+1 samples of this window exist.
       * t >= start + W there, so c >= start and the subtraction cannot
       * wrap. */
      if (s->seen == s->W + 1)
        {
          const uint64_t c = t - s->W;
          if (s->count && s->idx[s->head] == c && !nan_blocks (s, c))
            {
              out_idx[m] = c;
              out_val[m] = s->val[s->head];
              m++;
            }
        }
    }
  return m;
}

size_t
dp_det_nms_flush (dp_det_nms_state_t *s, uint64_t *out_idx, float *out_val,
                  size_t max_out)
{
  if (max_out < dp_det_nms_flush_bound (s->W))
    return SIZE_MAX;

  /* The undecided centres are the last min(seen, W) samples: those with a
   * full window ahead of them were decided during update. */
  const size_t   undecided = s->seen > s->W ? s->W : s->seen;
  const uint64_t first     = s->next - undecided;

  size_t m = 0;
  for (uint64_t c = first; c < s->next; c++)
    {
      /* Right-hand samples past the end do not exist, so only the left
       * side can be out of window. front.idx < c guards the wrap: entries
       * later than c must stay. */
      while (s->count && s->idx[s->head] < c && c - s->idx[s->head] > s->W)
        pop_front (s);
      if (s->count && s->idx[s->head] == c && !nan_blocks (s, c))
        {
          out_idx[m] = c;
          out_val[m] = s->val[s->head];
          m++;
        }
    }

  /* Leave the object open: a new window begins at the current index, with
   * no left neighbours and no NaN carried across the flush. */
  s->head    = 0;
  s->count   = 0;
  s->has_nan = 0;
  s->seen    = 0;
  s->start   = s->next;
  return m;
}
