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
#include <string.h>

struct dp_nms_state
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
dp_nms_update_max_out (const dp_nms_state_t *s, size_t n_in)
{
  /* ceil(n / (W+1)) with no n + W, which could overflow for huge n. */
  const size_t span = s->W + 1;
  return n_in / span + (n_in % span != 0);
}

size_t
dp_nms_flush_max_out (const dp_nms_state_t *s)
{
  return s->W >= 1 ? 1 : 0;
}

dp_nms_state_t *
dp_nms_create (size_t half_width, float floor)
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
  dp_nms_state_t *s = dp_mallocn (1, sizeof *s);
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
  dp_nms_reset (s);
  return s;
}

void
dp_nms_destroy (dp_nms_state_t *s)
{
  if (!s)
    return;
  free (s->idx);
  free (s->val);
  free (s);
}

void
dp_nms_reset (dp_nms_state_t *s)
{
  s->head  = 0;
  s->count = 0;
  s->next  = 0;
  s->start = 0;
  s->seen  = 0;
  /* Zeroed so a blob never carries uninitialised bytes, even with no NaN. */
  s->last_nan = 0;
  s->has_nan  = 0;
}

void
dp_nms_set_floor (dp_nms_state_t *s, float floor)
{
  s->floor = floor;
}

float
dp_nms_get_floor (const dp_nms_state_t *s)
{
  return s->floor;
}

size_t
dp_nms_get_half_width (const dp_nms_state_t *s)
{
  return s->W;
}

/* The blob layout, in order: the header; W (u64); the floor (f32); the
 * entry count (u64); count entries of index (u64) and value (f32), front to
 * back; next, start, seen and last_nan (u64 each); has_nan (u8). The
 * HEAD part ends at the count, so set_state can read the count from a blob
 * before it knows the blob's size. */
#define NMS_STATE_HEAD                                                        \
  (sizeof (dp_state_hdr_t) + sizeof (uint64_t) + sizeof (float)               \
   + sizeof (uint64_t))
#define NMS_STATE_ENTRY (sizeof (uint64_t) + sizeof (float))
#define NMS_STATE_TAIL (4 * sizeof (uint64_t) + sizeof (uint8_t))

/* The blob is fixed-size for a given capacity: all 2W+1 entry slots are
 * always written, unused ones zero. jm's generated set_state compares the
 * blob's length with the receiving object's state_bytes(), so a length that
 * followed the live count would refuse a valid blob from a fuller object. */
static size_t
nms_blob_bytes (size_t cap)
{
  return NMS_STATE_HEAD + cap * NMS_STATE_ENTRY + NMS_STATE_TAIL;
}

size_t
dp_nms_state_bytes (const dp_nms_state_t *s)
{
  return nms_blob_bytes (s->cap);
}

void
dp_nms_get_state (const dp_nms_state_t *s, void *blob)
{
  const size_t bytes = nms_blob_bytes (s->cap);
  dp_writer_t  w     = dp_writer_init (blob, bytes);
  dp_w_hdr (&w, NMS_STATE_MAGIC, NMS_STATE_VERSION, bytes);
  dp_w_u64 (&w, (uint64_t)s->W);
  dp_w_f32 (&w, &s->floor, 1);
  dp_w_u64 (&w, (uint64_t)s->count);
  /* The ring position is not stored: the entries are written front to back
   * by wrapping head + k, which is what slot() computes. */
  for (size_t k = 0; k < s->count; k++)
    {
      size_t p = s->head + k;
      if (p >= s->cap)
        p -= s->cap;
      dp_w_u64 (&w, s->idx[p]);
      dp_w_f32 (&w, &s->val[p], 1);
    }
  const float zero_val = 0.0f;
  for (size_t k = s->count; k < s->cap; k++)
    {
      dp_w_u64 (&w, 0);
      dp_w_f32 (&w, &zero_val, 1);
    }
  dp_w_u64 (&w, s->next);
  dp_w_u64 (&w, s->start);
  dp_w_u64 (&w, (uint64_t)s->seen);
  dp_w_u64 (&w, s->last_nan);
  const uint8_t has_nan = s->has_nan != 0;
  dp_w_bytes (&w, &has_nan, 1);
}

int
dp_nms_set_state (dp_nms_state_t *s, const void *blob)
{
  const dp_state_hdr_t *h = (const dp_state_hdr_t *)blob;
  if (h->bytes < NMS_STATE_HEAD + NMS_STATE_TAIL)
    return DP_ERR_INVALID;

  /* The count sits inside the HEAD part, which the header already claims.
   * Read it, check it against the capacity, and only then check the whole
   * header against the size that count implies. */
  uint64_t count64;
  memcpy (&count64,
          (const uint8_t *)blob + sizeof (dp_state_hdr_t) + sizeof (uint64_t)
              + sizeof (float),
          sizeof count64);
  if (count64 > s->cap)
    return DP_ERR_INVALID;
  const size_t count = (size_t)count64;
  if (dp_state_validate (blob, nms_blob_bytes (s->cap), NMS_STATE_MAGIC,
                         NMS_STATE_VERSION)
      != DP_OK)
    return DP_ERR_INVALID;

  dp_reader_t r        = dp_reader_init (blob, nms_blob_bytes (s->cap));
  r.off                = sizeof (dp_state_hdr_t);
  const uint64_t W     = dp_r_u64 (&r);
  float          floor = 0.0f;
  dp_r_f32 (&r, &floor, 1);
  (void)dp_r_u64 (&r); /* the count, already read */
  const size_t entries_at = r.off;

  /* The window counters follow the entries; read them first, so the
   * entries can be checked against next and start. */
  r.off                   = entries_at + s->cap * NMS_STATE_ENTRY;
  const uint64_t next     = dp_r_u64 (&r);
  const uint64_t start    = dp_r_u64 (&r);
  const uint64_t seen     = dp_r_u64 (&r);
  const uint64_t last_nan = dp_r_u64 (&r);
  uint8_t        has_nan  = 0;
  dp_r_bytes (&r, &has_nan, 1);

  /* Every index test is a difference modulo 2^64, so the checks hold across
   * the wrap: next - start is the number of samples since the window began,
   * exactly, and a window that has seen fewer than W+1 samples says so in
   * seen. */
  const uint64_t d    = next - start;
  const uint64_t full = (uint64_t)s->W + 1;
  if (W != (uint64_t)s->W || seen != (d < full ? d : full) || has_nan > 1
      || (has_nan && last_nan - start >= d))
    return DP_ERR_INVALID;

  /* Every entry: above the NaN test, in index order, values non-increasing
   * (the deque's invariant), inside the window [start, next) and no older
   * than the window's 2W reach from the last index decided. A value may sit
   * at or below the floor: set_floor() acts on arrivals only, so an entry
   * pushed under an older floor is legitimate. */
  r.off           = entries_at;
  uint64_t prev_i = 0;
  float    prev_v = 0.0f;
  for (size_t k = 0; k < count; k++)
    {
      uint64_t i = dp_r_u64 (&r);
      float    v = 0.0f;
      dp_r_f32 (&r, &v, 1);
      /* i in [start, next): i - start < d. i in [next-1-2W, next-1]. */
      if (i - start >= d || next - 1 - i > 2 * (uint64_t)s->W)
        return DP_ERR_INVALID;
      /* Strictly after the previous entry, by at most 2W: the deque holds
       * only centres within 2W of the last index. */
      if (k > 0 && (i - prev_i - 1 >= 2 * (uint64_t)s->W || v > prev_v))
        return DP_ERR_INVALID;
      prev_i = i;
      prev_v = v;
    }

  /* Every check has passed; only now is the object written. */
  s->floor    = floor;
  s->head     = 0;
  s->count    = count;
  s->next     = next;
  s->start    = start;
  s->seen     = (size_t)seen;
  s->last_nan = last_nan;
  s->has_nan  = has_nan;
  r.off       = entries_at;
  for (size_t k = 0; k < count; k++)
    {
      s->idx[k] = dp_r_u64 (&r);
      dp_r_f32 (&r, &s->val[k], 1);
    }
  return DP_OK;
}

/* The ring slot of the k-th entry from the front. */
static size_t
slot (const dp_nms_state_t *s, size_t k)
{
  size_t pos = s->head + k;
  return pos >= s->cap ? pos - s->cap : pos;
}

static void
push_back (dp_nms_state_t *s, uint64_t i, float v)
{
  const size_t p = slot (s, s->count);
  s->idx[p]      = i;
  s->val[p]      = v;
  s->count++;
}

static void
pop_front (dp_nms_state_t *s)
{
  s->head = slot (s, 1);
  s->count--;
}

static void
pop_back (dp_nms_state_t *s)
{
  s->count--;
}

/* Is centre c blocked by a NaN in [c-W, c+W]? Every NaN seen so far is at
 * most c+W, so the test is only whether the last one reaches back to c-W.
 * Written as a difference so it stays correct across the index wrap. */
static int
nan_blocks (const dp_nms_state_t *s, uint64_t c)
{
  if (!s->has_nan)
    return 0;
  return s->last_nan >= c || c - s->last_nan <= s->W;
}

size_t
dp_nms_update (dp_nms_state_t *s, const float *x, size_t n, uint64_t *out_idx,
               float *out_val, size_t max_out)
{
  if (max_out < dp_nms_update_max_out (s, n))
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
dp_nms_flush (dp_nms_state_t *s, uint64_t *out_idx, float *out_val,
              size_t max_out)
{
  if (max_out < dp_nms_flush_max_out (s))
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
