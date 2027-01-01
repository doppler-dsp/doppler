/**
 * @file hbdecim_core.c
 * @brief Halfband 2:1 decimator — CF32 implementation.
 *
 * Lifted directly from c/src/hbdecim.c (dp_hbdecim_cf32_t); only
 * the CF32 variant is included here.  No logic changes; rename only.
 * See hbdecim_core.h for the algorithm description.
 */
#include "doppler/hbdecim/hbdecim_core.h"

#include "doppler/dp_one_body_private.h"
#include "doppler/hbdecim/hbdecim_private.h"

#include <string.h>

/* ================================================================== */
/* Per-output sample: symmetric FIR + pure-delay branch               */
/* ================================================================== */

/* One output from the newest even sample at e and the newest odd one at o. */
static inline float _Complex output_at (const dp_hbdecim_state_t *r,
                                        const float _Complex     *e,
                                        const float _Complex     *o)
{
  const float *h    = r->h;
  size_t       N    = r->num_taps;
  size_t       half = N / 2;
  float        si = 0.0f, sq = 0.0f;

  if (r->fir_on_even)
    {
      /* N even: FIR on even_dl (symmetric pairs, no centre tap).
       * Delay: 0.5 × odd_dl[centre].  The 0.5 factor is baked into
       * h[] at create time for the FIR branch; the delay tap
       * carries the explicit 0.5 from the polyphase identity.      */
      for (size_t k = 0; k < half; k++)
        {
          float hk = h[k];
          si += hk * (crealf (e[k]) + crealf (e[N - 1 - k]));
          sq += hk * (cimagf (e[k]) + cimagf (e[N - 1 - k]));
        }
      si += 0.5f * crealf (o[r->centre]);
      sq += 0.5f * cimagf (o[r->centre]);
    }
  else
    {
      /* N odd: FIR on odd_dl at offset +1 (polyphase identity:
       * x[2m-2k-1] = odd_dl[k+1] after the push).  Delay from
       * even_dl[centre].  See hbdecim.c for the derivation.       */
      for (size_t k = 0; k < half; k++)
        {
          float hk = h[k];
          si += hk * (crealf (o[k + 1]) + crealf (o[N - 1 - k]));
          sq += hk * (cimagf (o[k + 1]) + cimagf (o[N - 1 - k]));
        }
      si += 0.5f * crealf (e[r->centre]);
      sq += 0.5f * cimagf (e[r->centre]);
    }

  return CMPLXF (si, sq);
}

/* c outputs, the newest samples of output i at e + c - 1 - i and its like in
   o. One compiled body, for long calls and short ones alike, and one that
   calls nothing: inlined beside the copies of hb_run(), gcc 16 keeps
   output_at()'s 0.5 on the stack across them, saves its 8 bytes and reads back
   16. The spare lanes hold whatever was there, and when that is a denormal
   every multiply takes a microcode assist (63 taps, x86-64-v2, Zen 5: 11.5 ns
   an input sample against 3.6; doppler#4298). */
static DP_ONE_BODY void
out_run (const dp_hbdecim_state_t *r, const float _Complex *e,
         const float _Complex *o, size_t c, float _Complex *out)
{
  for (size_t i = 0; i < c; i++)
    out[i] = output_at (r, e + c - 1 - i, o + c - 1 - i);
}

DP_HB_DELAY_LINES (hb, dp_hbdecim_state_t, float _Complex, out_run)

/* ================================================================== */
/* Lifecycle                                                           */
/* ================================================================== */

dp_hbdecim_state_t *
dp_hbdecim_create (size_t num_taps, const float *h)
{
  if (!num_taps || !h)
    return NULL;

  dp_hbdecim_state_t *r = calloc (1, sizeof (*r));
  if (!r)
    return NULL;

  r->num_taps    = num_taps;
  r->centre      = num_taps / 2;
  r->fir_on_even = !(num_taps & 1); /* even N → FIR on even inputs */

  r->h = dp_mallocn (num_taps, sizeof (float));
  if (!r->h)
    goto fail;

  /* Scale by 0.5 (rate = 0.5) to compensate for the ×phases factor
   * baked in by kaiser_prototype; mirrors dp_hbdecim_cf32_create.  */
  for (size_t k = 0; k < num_taps; k++)
    r->h[k] = h[k] * 0.5f;

  /* Dual-write ring: next power of 2 >= num_taps */
  r->even_cap = 1;
  while (r->even_cap < num_taps)
    r->even_cap <<= 1;
  r->even_mask = r->even_cap - 1;

  /* Two copies of the ring, so any window is contiguous. */
  r->even_buf = dp_callocn (2, r->even_cap, sizeof (float _Complex));
  r->odd_buf  = dp_callocn (2, r->even_cap, sizeof (float _Complex));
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
dp_hbdecim_destroy (dp_hbdecim_state_t *r)
{
  if (!r)
    return;
  free (r->h);
  free (r->even_buf);
  free (r->odd_buf);
  free (r);
}

void
dp_hbdecim_reset (dp_hbdecim_state_t *r)
{
  r->even_head   = 0;
  r->odd_head    = 0;
  r->has_pending = 0;
  r->pending  = 0; /* in the blob: a held sample is state, a stale one not */
  r->consumed = 0;
  memset (r->even_buf, 0, 2 * r->even_cap * sizeof (float _Complex));
  memset (r->odd_buf, 0, 2 * r->even_cap * sizeof (float _Complex));
}

/* ── Serializable state — standard envelope (see dp_state.h) ─────────────────
 * Order: even_head, odd_head, has_pending, pending, then the two dual-write
 * delay rings (2*even_cap cf32 each). */

size_t
dp_hbdecim_state_bytes (const dp_hbdecim_state_t *r)
{
  return sizeof (dp_state_hdr_t) + 2 * sizeof (size_t) + sizeof (int)
         + sizeof (float _Complex)
         + 2 * (2 * r->even_cap * sizeof (float _Complex));
}

void
dp_hbdecim_get_state (const dp_hbdecim_state_t *r, void *blob)
{
  dp_writer_t w = dp_writer_init (blob, dp_hbdecim_state_bytes (r));
  dp_w_hdr (&w, DP_HBDECIM_STATE_MAGIC, DP_HBDECIM_STATE_VERSION,
            dp_hbdecim_state_bytes (r));
  dp_w_bytes (&w, &r->even_head, sizeof (size_t));
  dp_w_bytes (&w, &r->odd_head, sizeof (size_t));
  dp_w_bytes (&w, &r->has_pending, sizeof (int));
  dp_w_cf32 (&w, &r->pending, 1);
  dp_w_cf32 (&w, r->even_buf, 2 * r->even_cap);
  dp_w_cf32 (&w, r->odd_buf, 2 * r->even_cap);
}

int
dp_hbdecim_set_state (dp_hbdecim_state_t *r, const void *blob)
{
  int rc
      = dp_state_validate (blob, dp_hbdecim_state_bytes (r),
                           DP_HBDECIM_STATE_MAGIC, DP_HBDECIM_STATE_VERSION);
  if (rc != DP_OK)
    return rc;
  dp_reader_t rd = dp_reader_init (blob, dp_hbdecim_state_bytes (r));
  rd.off         = sizeof (dp_state_hdr_t);
  /* Decoded and checked before anything is written: the envelope reads no
     payload field, and a head is a ring index (#2142). */
  size_t even_head = 0, odd_head = 0;
  int    has_pending = 0;
  dp_r_bytes (&rd, &even_head, sizeof (size_t));
  dp_r_bytes (&rd, &odd_head, sizeof (size_t));
  dp_r_bytes (&rd, &has_pending, sizeof (int));
  if (!dp_ring_head_ok (even_head, r->even_cap)
      || !dp_ring_head_ok (odd_head, r->even_cap)
      || (has_pending != 0 && has_pending != 1))
    return DP_ERR_INVALID;
  r->even_head   = even_head;
  r->odd_head    = odd_head;
  r->has_pending = has_pending;
  dp_r_cf32 (&rd, &r->pending, 1);
  dp_r_cf32 (&rd, r->even_buf, 2 * r->even_cap);
  dp_r_cf32 (&rd, r->odd_buf, 2 * r->even_cap);
  r->consumed = 0; /* per-call, not state */
  return DP_OK;
}

/* ================================================================== */
/* Properties                                                          */
/* ================================================================== */

double
dp_hbdecim_get_rate (const dp_hbdecim_state_t *r)
{
  (void)r;
  return 0.5;
}

double
dp_hbdecim_dc_gain (const dp_hbdecim_state_t *r)
{
  /* Mirrors output_at() with every input sample equal to 1: each of the
     num_taps/2 stored coefficients is applied to a symmetric PAIR, and the
     delay branch contributes its explicit 0.5. */
  double sum = 0.0;
  for (size_t k = 0; k < r->num_taps / 2; k++)
    sum += 2.0 * (double)r->h[k];
  return sum + 0.5;
}

size_t
dp_hbdecim_get_num_taps (const dp_hbdecim_state_t *r)
{
  return r->num_taps;
}

/* ================================================================== */
/* Execute                                                             */
/* ================================================================== */

size_t
dp_hbdecim_consumed (const dp_hbdecim_state_t *r)
{
  return r->consumed;
}

size_t
dp_hbdecim_execute (dp_hbdecim_state_t *r, const float _Complex *in,
                    size_t num_in, float _Complex *out, size_t max_out)
{
  r->consumed = 0;
  if (!num_in)
    return 0;

  size_t oi = 0;
  size_t xi = 0;

  /* Complete a pending even sample with the first odd sample of
   * this block, then resume normal pair processing.               */
  if (r->has_pending && oi < max_out)
    {
      hb_pair (r, r->pending, in[xi++], &out[oi++]);
      r->has_pending = 0;
      r->pending     = 0; /* consumed: the blob carries no stale sample */
    }

  /* The complete (even, odd) pairs. */
  size_t n = (num_in - xi) / 2;
  n        = n < max_out - oi ? n : max_out - oi;
  hb_pairs (r, in + xi, n, out + oi);
  xi += 2 * n;
  oi += n;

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

double
dp_hbdecim_get_group_delay (const dp_hbdecim_state_t *r)
{
  /* The delay branch is the center tap: odd_dl[N/2] = x[2m + 1 - N] for N
     even, even_dl[N/2] = x[2m - (N - 1)] for N odd. Either way N - 1 inputs
     behind input 2m, which is where output m sits at the input rate. */
  return (double)r->num_taps - 1.0;
}
