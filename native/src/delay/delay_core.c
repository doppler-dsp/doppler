#include "doppler/delay/delay_core.h"
#include "doppler/util/util_core.h"
#include <string.h>

/* Round n up to the next power of two (returns 1 for n==0). */

dp_delay_state_t *
dp_delay_create (size_t num_taps)
{
  dp_delay_state_t *state = calloc (1, sizeof (*state));
  if (!state)
    return NULL;

  state->num_taps = num_taps;
  state->capacity = dp_next_pow_two (num_taps > 0 ? num_taps : 1);
  state->mask     = state->capacity - 1;
  state->head     = 0;

  /* Two copies so any num_taps-length window is always contiguous. A
     num_taps above 2^(w-1) has no power of two to round to (capacity 0),
     and one above 2^(w-2) rounds to a ring whose two copies wrap the
     count: both are refused like the allocation failure they would be. */
  state->buf = state->capacity
                   ? dp_callocn (2, state->capacity, sizeof (double _Complex))
                   : NULL;
  if (!state->buf)
    {
      free (state);
      return NULL;
    }
  return state;
}

void
dp_delay_destroy (dp_delay_state_t *state)
{
  if (!state)
    return;
  free (state->buf);
  free (state);
}

void
dp_delay_reset (dp_delay_state_t *state)
{
  memset (state->buf, 0, 2 * state->capacity * sizeof (double _Complex));
  state->head = 0;
}

/* Serializable state — running ring + head; config restored by create(). */
size_t
dp_delay_state_bytes (const dp_delay_state_t *s)
{
  return sizeof (dp_state_hdr_t) + sizeof (uint64_t)
         + 2 * s->capacity * sizeof (double _Complex);
}

void
dp_delay_get_state (const dp_delay_state_t *s, void *blob)
{
  DP_GET_OPEN (DP_DELAY_STATE_MAGIC, DP_DELAY_STATE_VERSION,
               dp_delay_state_bytes (s));
  dp_w_u64 (&_w, s->head);
  dp_w_bytes (&_w, s->buf, 2 * s->capacity * sizeof (double _Complex));
}

int
dp_delay_set_state (dp_delay_state_t *s, const void *blob)
{
  DP_SET_OPEN (DP_DELAY_STATE_MAGIC, DP_DELAY_STATE_VERSION,
               dp_delay_state_bytes (s));
  /* The head indexes the ring (dp_delay_ptr reads the window at
     &buf[head] with no push first), and the envelope never reads it: a
     forged one is refused before anything is written (#2142). */
  size_t head = (size_t)dp_r_u64 (&_r);
  if (!dp_ring_head_ok (head, s->capacity))
    return DP_ERR_INVALID;
  s->head = head;
  dp_r_bytes (&_r, s->buf, 2 * s->capacity * sizeof (double _Complex));
  return DP_OK;
}

void
dp_delay_push (dp_delay_state_t *state, double _Complex x)
{
  /* Decrement head (wrapping), then write to both halves so the
   * window starting at head is always a contiguous run. */
  state->head                               = (state->head - 1) & state->mask;
  state->buf[state->head]                   = x;
  state->buf[state->head + state->capacity] = x;
}

size_t
dp_delay_ptr_max_out (dp_delay_state_t *state, size_t n)
{
  /* gh-607: dp_delay_ptr() returns min(n, num_taps) samples, so report that
     tight per-call bound.  The generated binding sizes its output array and
     checks an out= buffer against exactly this, so ptr(count=k, out=...)
     needs only k elements, not num_taps. */
  return n < state->num_taps ? n : state->num_taps;
}

size_t
dp_delay_ptr (dp_delay_state_t *state, size_t n, double _Complex *out,
              size_t max_out)
{
  size_t actual = n < state->num_taps ? n : state->num_taps;
  if (actual > max_out)
    actual = max_out;
  memcpy (out, &state->buf[state->head], actual * sizeof (double _Complex));
  return actual;
}

size_t
dp_delay_push_ptr_max_out (dp_delay_state_t *state)
{
  return state->num_taps;
}

size_t
dp_delay_push_ptr (dp_delay_state_t *state, double _Complex x,
                   double _Complex *out, size_t max_out)
{
  /* The push lands unconditionally: the ring is a running window, and
     skipping the insert to fit a short buffer would desynchronise it from
     the sample stream.  Only the snapshot handed back is truncated. */
  dp_delay_push (state, x);
  size_t actual = state->num_taps < max_out ? state->num_taps : max_out;
  memcpy (out, &state->buf[state->head], actual * sizeof (double _Complex));
  return actual;
}

void
dp_delay_write (dp_delay_state_t *state, double _Complex x)
{
  dp_delay_push (state, x);
}
