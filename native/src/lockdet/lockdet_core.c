#include "doppler/lockdet/lockdet_core.h"
#include <stdlib.h>
#include <string.h>

void
dp_lockdet_init (dp_lockdet_state_t *state, double up_thresh,
                 double down_thresh, uint32_t n_up, uint32_t n_down)
{
  /* Clamp the verify counts: 0 would make the >= comparison in
   * dp_lockdet_step unreachable-by-increment on the first look and is never a
   * meaningful config; 1 means "no time hysteresis on that side". cnt and
   * locked are left untouched so init doubles as a reconfigure. */
  state->up_thresh   = up_thresh;
  state->down_thresh = down_thresh;
  state->n_up        = n_up ? n_up : 1;
  state->n_down      = n_down ? n_down : 1;
  /* The hold is part of the rule, and an init that names no hold leaves it
   * off: a state a caller never configured cannot carry one by accident. */
  state->hold_n     = 0;
  state->hold_k     = 0;
  state->hold_i     = 0;
  state->hold_flips = 0;
}

dp_lockdet_state_t *
dp_lockdet_create (double up_thresh, double down_thresh, uint32_t n_up,
                   uint32_t n_down)
{
  dp_lockdet_state_t *obj = calloc (1, sizeof (*obj));
  if (!obj)
    return NULL;
  /* cnt/locked already zeroed by calloc */
  dp_lockdet_init (obj, up_thresh, down_thresh, n_up, n_down);
  return obj;
}

void
dp_lockdet_destroy (dp_lockdet_state_t *state)
{
  free (state);
}

void
dp_lockdet_configure (dp_lockdet_state_t *state, double up_thresh,
                      double down_thresh, uint32_t n_up, uint32_t n_down)
{
  /* A re-tune of the thresholds must not switch the hold off, so its
   * configuration is carried across the init that resets it. */
  uint32_t hold_n = state->hold_n;
  uint32_t hold_k = state->hold_k;
  dp_lockdet_init (state, up_thresh, down_thresh, n_up, n_down);
  state->hold_n = hold_n;
  state->hold_k = hold_k;
  /* A live lock survives a re-tune, but the in-flight verify run was
   * counted against the old thresholds — restart it under the new ones. */
  state->cnt        = 0;
  state->hold_i     = 0;
  state->hold_flips = 0;
}

void
dp_lockdet_configure_hold (dp_lockdet_state_t *state, uint32_t hold_n,
                           uint32_t hold_k)
{
  state->hold_n     = hold_n;
  state->hold_k     = hold_n ? (hold_k ? hold_k : 1) : 0;
  state->hold_i     = 0;
  state->hold_flips = 0;
}

void
dp_lockdet_reset (dp_lockdet_state_t *state)
{
  state->cnt        = 0;
  state->locked     = 0;
  state->hold_i     = 0;
  state->hold_flips = 0;
}

/* Serializable state, packed field by field. The struct is not snapshotted
 * whole: a whole-struct copy would carry any padding the compiler left
 * between fields, which nothing writes, so two equal detectors could give
 * different blobs. Every field is written with its own cursor call instead,
 * in declaration order, and set_state decodes into a temporary, checks it
 * (dp_lockdet_state_ok) and commits only then. */

/* The payload: two doubles, then eight 32-bit fields (signed fields travel
 * as their 32-bit image). */
#define LOCKDET_PAYLOAD_BYTES (2 * sizeof (double) + 8 * sizeof (uint32_t))

size_t
dp_lockdet_state_bytes (const dp_lockdet_state_t *s)
{
  (void)s;
  return sizeof (dp_state_hdr_t) + LOCKDET_PAYLOAD_BYTES;
}

void
dp_lockdet_get_state (const dp_lockdet_state_t *s, void *blob)
{
  dp_writer_t w = dp_writer_init (blob, dp_lockdet_state_bytes (s));
  dp_w_hdr (&w, LOCKDET_STATE_MAGIC, LOCKDET_STATE_VERSION,
            dp_lockdet_state_bytes (s));
  dp_w_f64 (&w, s->up_thresh);
  dp_w_f64 (&w, s->down_thresh);
  dp_w_u32 (&w, s->n_up);
  dp_w_u32 (&w, s->n_down);
  dp_w_u32 (&w, s->cnt);
  dp_w_u32 (&w, (uint32_t)s->locked);
  dp_w_u32 (&w, s->hold_n);
  dp_w_u32 (&w, s->hold_k);
  dp_w_u32 (&w, s->hold_i);
  dp_w_u32 (&w, s->hold_flips);
}

int
dp_lockdet_set_state (dp_lockdet_state_t *s, const void *blob)
{
  int rc = dp_state_validate (blob, dp_lockdet_state_bytes (s),
                              LOCKDET_STATE_MAGIC, LOCKDET_STATE_VERSION);
  if (rc != DP_OK)
    return rc;
  dp_reader_t r = dp_reader_init (blob, dp_lockdet_state_bytes (s));
  r.off         = sizeof (dp_state_hdr_t);
  /* Decoded into a temporary: the object changes only once it is checked. */
  dp_lockdet_state_t c;
  memset (&c, 0, sizeof c);
  c.up_thresh   = dp_r_f64 (&r);
  c.down_thresh = dp_r_f64 (&r);
  c.n_up        = dp_r_u32 (&r);
  c.n_down      = dp_r_u32 (&r);
  c.cnt         = dp_r_u32 (&r);
  c.locked      = (int)dp_r_u32 (&r);
  c.hold_n      = dp_r_u32 (&r);
  c.hold_k      = dp_r_u32 (&r);
  c.hold_i      = dp_r_u32 (&r);
  c.hold_flips  = dp_r_u32 (&r);
  if (!dp_lockdet_state_ok (&c))
    return DP_ERR_INVALID;
  *s = c;
  return DP_OK;
}

void
dp_lockdet_steps (dp_lockdet_state_t *state, const double *x, int *out,
                  size_t n)
{
  for (size_t i = 0; i < n; i++)
    out[i] = dp_lockdet_step (state, x[i]);
}
