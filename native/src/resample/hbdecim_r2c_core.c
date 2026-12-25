/**
 * @file hbdecim_r2c_core.c
 * @brief Real-to-complex halfband 2:1 decimator (Architecture D2).
 *
 * Lifted from c/src/hbdecim.c (dp_hbdecim_r2cf32_t section).
 *
 * Algorithm:
 *   Input is split into even (x[2m]) and odd (x[2m+1]) streams, each
 *   stored in its own dual-write circular delay line.  One output per
 *   pair:
 *
 *     N even (fir_on_even=1):
 *       I = antisymmetric FIR on even stream
 *       Q = delay_sign × 0.5 × odd[centre]
 *
 *     N odd (fir_on_even=0):
 *       Q = antisymmetric FIR on odd stream (at offset +1)
 *       I = delay_sign × 0.5 × even[centre]
 *
 *   Output: y[m] = (I + jQ) × (-1)^m  (parity flip provides fs/4 shift)
 *
 * Coefficients are baked as h_mod[k] = h_fir[k] × (-1)^k × 0.5.
 */

#include "doppler/hbdecim/hbdecim_r2c_core.h"

#include <stdlib.h>
#include <string.h>

struct dp_hbdecim_r2c_state
{
  size_t num_taps;
  size_t centre;
  int    fir_on_even;
  float  delay_sign;
  float *h;

  float *even_buf;
  size_t even_cap;
  size_t even_mask;
  size_t even_head;

  float *odd_buf;
  size_t odd_head;

  int    has_pending;
  float  pending;
  int    parity;
  size_t consumed; /* input the last execute took; per-call, not state */
};

static inline void
r2_push_even (struct dp_hbdecim_r2c_state *r, float x)
{
  r->even_head                            = (r->even_head - 1) & r->even_mask;
  r->even_buf[r->even_head]               = x;
  r->even_buf[r->even_head + r->even_cap] = x;
}

static inline void
r2_push_odd (struct dp_hbdecim_r2c_state *r, float x)
{
  r->odd_head                           = (r->odd_head - 1) & r->even_mask;
  r->odd_buf[r->odd_head]               = x;
  r->odd_buf[r->odd_head + r->even_cap] = x;
}

static inline float _Complex r2_compute_output (
    const struct dp_hbdecim_r2c_state *r)
{
  const float *h    = r->h;
  size_t       N    = r->num_taps;
  size_t       half = N / 2;
  float        ri = 0.0f, rq = 0.0f;

  if (r->fir_on_even)
    {
      const float *e = &r->even_buf[r->even_head];
      for (size_t k = 0; k < half; k++)
        ri += h[k] * (e[k] - e[N - 1 - k]);
      const float *o = &r->odd_buf[r->odd_head];
      rq             = r->delay_sign * 0.5f * o[r->centre];
    }
  else
    {
      const float *o = &r->odd_buf[r->odd_head];
      for (size_t k = 0; k < half; k++)
        rq += h[k] * (o[k + 1] - o[N - 1 - k]);
      const float *e = &r->even_buf[r->even_head];
      ri             = r->delay_sign * 0.5f * e[r->centre];
    }

  if (r->parity)
    {
      ri = -ri;
      rq = -rq;
    }
  /* x2 for the ANALYTIC-SIGNAL convention: the analytic signal of
     A*cos(w n) is A*e^{jwn}, amplitude A. Splitting the halfband's two
     branches across I and Q puts half the amplitude on each rail, so the
     complex magnitude comes out at A/2 without this -- 6 dB the real path
     loses and nothing downstream restores, which a timing detector's A^2
     slope then turns into a 4x under-driven loop. The complex sibling
     (dp_hbdecim_dc_gain(): 2*sum(h) + 0.5) is unity; this now matches it. */
  return CMPLXF (2.0f * ri, 2.0f * rq);
}

dp_hbdecim_r2c_state_t *
dp_hbdecim_r2c_create (size_t num_taps, const float *h)
{
  if (!num_taps || !h)
    return NULL;

  dp_hbdecim_r2c_state_t *r = calloc (1, sizeof *r);
  if (!r)
    return NULL;

  r->num_taps    = num_taps;
  r->centre      = num_taps / 2;
  r->fir_on_even = !(num_taps & 1);

  if (r->fir_on_even)
    r->delay_sign = ((num_taps & 3) == 2) ? 1.0f : -1.0f;
  else
    r->delay_sign = (((num_taps - 1) / 2) & 1) ? -1.0f : 1.0f;

  r->h = dp_mallocn (num_taps, sizeof (float));
  if (!r->h)
    goto fail;

  for (size_t k = 0; k < num_taps; k++)
    r->h[k] = h[k] * ((k & 1) ? -0.5f : 0.5f);

  r->even_cap = 1;
  while (r->even_cap < num_taps)
    r->even_cap <<= 1;
  r->even_mask = r->even_cap - 1;

  /* Two copies of the ring, so any window is contiguous. */
  r->even_buf = dp_callocn (2, r->even_cap, sizeof (float));
  r->odd_buf  = dp_callocn (2, r->even_cap, sizeof (float));
  if (!r->even_buf || !r->odd_buf)
    goto fail;

  return r;

fail:
  free (r->h);
  free (r->even_buf);
  free (r->odd_buf);
  free (r);
  return NULL;
}

void
dp_hbdecim_r2c_destroy (dp_hbdecim_r2c_state_t *r)
{
  if (!r)
    return;
  free (r->h);
  free (r->even_buf);
  free (r->odd_buf);
  free (r);
}

void
dp_hbdecim_r2c_reset (dp_hbdecim_r2c_state_t *r)
{
  r->even_head   = 0;
  r->odd_head    = 0;
  r->has_pending = 0;
  r->pending     = 0; /* in the blob: a held sample is state, a stale one
                         not (doppler#2642, as hbdecim does) */
  r->parity   = 0;
  r->consumed = 0;
  memset (r->even_buf, 0, 2 * r->even_cap * sizeof (float));
  memset (r->odd_buf, 0, 2 * r->even_cap * sizeof (float));
}

/* ── Serializable state — standard envelope (see dp_state.h) ─────────────────
 * Order: even_head, odd_head, has_pending, pending, parity, then the two
 * dual-write delay rings (2*even_cap floats each). */

size_t
dp_hbdecim_r2c_state_bytes (const dp_hbdecim_r2c_state_t *r)
{
  return sizeof (dp_state_hdr_t) + 2 * sizeof (size_t) + 2 * sizeof (int)
         + sizeof (float) + 2 * (2 * r->even_cap * sizeof (float));
}

void
dp_hbdecim_r2c_get_state (const dp_hbdecim_r2c_state_t *r, void *blob)
{
  dp_writer_t w = dp_writer_init (blob, dp_hbdecim_r2c_state_bytes (r));
  dp_w_hdr (&w, DP_HBDECIM_R2C_STATE_MAGIC, DP_HBDECIM_R2C_STATE_VERSION,
            dp_hbdecim_r2c_state_bytes (r));
  dp_w_bytes (&w, &r->even_head, sizeof (size_t));
  dp_w_bytes (&w, &r->odd_head, sizeof (size_t));
  dp_w_bytes (&w, &r->has_pending, sizeof (int));
  dp_w_f32 (&w, &r->pending, 1);
  dp_w_bytes (&w, &r->parity, sizeof (int));
  dp_w_f32 (&w, r->even_buf, 2 * r->even_cap);
  dp_w_f32 (&w, r->odd_buf, 2 * r->even_cap);
}

int
dp_hbdecim_r2c_set_state (dp_hbdecim_r2c_state_t *r, const void *blob)
{
  int rc = dp_state_validate (blob, dp_hbdecim_r2c_state_bytes (r),
                              DP_HBDECIM_R2C_STATE_MAGIC,
                              DP_HBDECIM_R2C_STATE_VERSION);
  if (rc != DP_OK)
    return rc;
  dp_reader_t rd = dp_reader_init (blob, dp_hbdecim_r2c_state_bytes (r));
  rd.off         = sizeof (dp_state_hdr_t);
  /* Decoded and checked before anything is written: the envelope reads no
     payload field. A head is a ring index; `parity` is toggled with ^= 1,
     so a 2 would never alternate and the fs/4 flip would stop (#2142). */
  size_t even_head = 0, odd_head = 0;
  int    has_pending = 0, parity = 0;
  float  pending = 0.0f;
  dp_r_bytes (&rd, &even_head, sizeof (size_t));
  dp_r_bytes (&rd, &odd_head, sizeof (size_t));
  dp_r_bytes (&rd, &has_pending, sizeof (int));
  dp_r_f32 (&rd, &pending, 1);
  dp_r_bytes (&rd, &parity, sizeof (int));
  if (!dp_ring_head_ok (even_head, r->even_cap)
      || !dp_ring_head_ok (odd_head, r->even_cap)
      || (has_pending != 0 && has_pending != 1)
      || (parity != 0 && parity != 1))
    return DP_ERR_INVALID;
  r->even_head   = even_head;
  r->odd_head    = odd_head;
  r->has_pending = has_pending;
  r->pending     = pending;
  r->parity      = parity;
  dp_r_f32 (&rd, r->even_buf, 2 * r->even_cap);
  dp_r_f32 (&rd, r->odd_buf, 2 * r->even_cap);
  r->consumed = 0; /* per-call, not state */
  return DP_OK;
}

double
dp_hbdecim_r2c_get_rate (const dp_hbdecim_r2c_state_t *r)
{
  (void)r;
  return 0.5;
}

size_t
dp_hbdecim_r2c_get_num_taps (const dp_hbdecim_r2c_state_t *r)
{
  return r->num_taps;
}

double
dp_hbdecim_r2c_get_group_delay (const dp_hbdecim_r2c_state_t *r)
{
  /* The delay branch is the centre tap, num_taps - 1 inputs behind input
     2m, where output m sits at the input rate (hbdecim_core.c's
     derivation; the branches here are the same, one per rail). */
  return (double)r->num_taps - 1.0;
}

size_t
dp_hbdecim_r2c_consumed (const dp_hbdecim_r2c_state_t *r)
{
  return r->consumed;
}

size_t
dp_hbdecim_r2c_execute (dp_hbdecim_r2c_state_t *r, const float *in,
                        size_t num_in, float _Complex *out, size_t max_out)
{
  r->consumed = 0;
  if (!num_in)
    return 0;

  size_t oi = 0, xi = 0;

  if (r->has_pending && oi < max_out)
    {
      r2_push_even (r, r->pending);
      r2_push_odd (r, in[xi++]);
      out[oi++] = r2_compute_output (r);
      r->parity ^= 1;
      r->has_pending = 0;
      r->pending     = 0; /* consumed: the blob carries no stale sample */
    }

  while (xi + 1 < num_in && oi < max_out)
    {
      r2_push_even (r, in[xi]);
      r2_push_odd (r, in[xi + 1]);
      xi += 2;
      out[oi++] = r2_compute_output (r);
      r->parity ^= 1;
    }

  /* Hold a trailing even sample only when it is the LAST input: with the
     output full and pairs still waiting, stop at the pair boundary instead,
     so nothing is dropped and the caller resumes at in + consumed
     (doppler#2643). A later pair would otherwise be skipped, and the held
     sample paired with unrelated input. */
  if (xi + 1 == num_in && !r->has_pending)
    {
      r->pending     = in[xi];
      r->has_pending = 1;
      xi++;
    }

  r->consumed = xi;
  return oi;
}
