/*
 * conv_enc_core.c — the convolutional encoder as an object over `conv`.
 *
 * Every line here is lifecycle and bookkeeping. The encoding itself is
 * `dp_conv_encode`'s, one call in `dp_conv_enc_encode`, because a second
 * implementation of a code family is how an inversion or an output order
 * comes to differ between the two and interoperate with neither.
 */
#include "doppler/conv_enc/conv_enc_core.h"

#include <stdlib.h>
#include <string.h>

dp_conv_enc_state_t *
dp_conv_enc_create_code (const dp_conv_code_t *c)
{
  if (!dp_conv_code_valid (c))
    return NULL;

  dp_conv_enc_state_t *s = calloc (1, sizeof *s);
  if (!s)
    return NULL;
  s->code = *c;
  dp_conv_enc_init (&s->enc);
  return s;
}

dp_conv_enc_state_t *
dp_conv_enc_create (const uint32_t *poly, size_t poly_len, uint32_t k,
                    uint32_t invert, uint32_t punct_period,
                    uint32_t punct_mask)
{
  /* Assembled here rather than by the caller: the manifest cannot express a
     dp_conv_code_t, so the declared constructor takes the polynomials and the
     array's length IS n. dp_conv_code_valid then refuses anything unusable,
     which is what turns a bad argument into a NULL rather than a decoder
     that encodes to nothing. */
  dp_conv_code_t c = { 0 };
  if (poly == NULL || poly_len == 0u || poly_len > DP_CONV_N_MAX)
    return NULL;
  c.k            = k;
  c.n            = (unsigned)poly_len;
  c.invert       = invert;
  c.punct_period = punct_period;
  c.punct_mask   = punct_mask;
  for (size_t i = 0; i < poly_len; i++)
    c.poly[i] = poly[i];
  return dp_conv_enc_create_code (&c);
}

void
dp_conv_enc_destroy (dp_conv_enc_state_t *state)
{
  free (state);
}

void
dp_conv_enc_reset (dp_conv_enc_state_t *state)
{
  dp_conv_enc_init (&state->enc);
}

const dp_conv_code_t *
dp_conv_enc_code (const dp_conv_enc_state_t *s)
{
  return &s->code;
}

size_t
dp_conv_enc_encode_max_out (const dp_conv_enc_state_t *state, size_t n_in)
{
  return dp_conv_coded_len (&state->code, state->enc.phase, n_in);
}

size_t
dp_conv_enc_encode (dp_conv_enc_state_t *state, const uint8_t *in, size_t n_in,
                    uint8_t *out, size_t max_out)
{
  return dp_conv_encode (&state->enc, &state->code, in, n_in, out, max_out);
}

/* ── the state bytes interface ───────────────────────────────────────────
 *
 * Running state is the register and nothing else. The code is CONFIG —
 * create() fixed it — so it travels in the blob to be checked rather than
 * restored: a blob from a different code describes a register that means
 * something else, and a register restored under the wrong code produces a
 * stream no decoder matches while every size check passes.
 */
typedef struct
{
  uint32_t reg;
  uint32_t phase;
  uint32_t punct_period;
  uint32_t punct_mask;
  uint32_t k;
  uint32_t n;
  uint32_t invert;
  uint32_t poly[DP_CONV_N_MAX];
} conv_enc_extra_t;

size_t
dp_conv_enc_state_bytes (const dp_conv_enc_state_t *s)
{
  (void)s;
  return sizeof (dp_state_hdr_t) + sizeof (conv_enc_extra_t);
}

void
dp_conv_enc_get_state (const dp_conv_enc_state_t *s, void *blob)
{
  DP_GET_OPEN (DP_CONV_ENC_STATE_MAGIC, DP_CONV_ENC_STATE_VERSION,
               dp_conv_enc_state_bytes (s));

  /* memset rather than a designated initializer: the padding one leaves
     unspecified (C11 6.7.9p10) would be written to the blob whole, which
     reads green on one compiler and red on another. It also zeroes
     poly[n..DP_CONV_N_MAX-1], which dp_conv_code_t does not require a caller to
     fill — serializing those would make the blob depend on the caller's
     stack. */
  conv_enc_extra_t extra;
  memset (&extra, 0, sizeof extra);
  extra.reg          = s->enc.reg;
  extra.phase        = s->enc.phase;
  extra.punct_period = s->code.punct_period;
  extra.punct_mask   = s->code.punct_mask;
  extra.k            = s->code.k;
  extra.n            = s->code.n;
  extra.invert       = s->code.invert & ((1u << s->code.n) - 1u);
  for (unsigned j = 0; j < s->code.n; j++)
    extra.poly[j] = s->code.poly[j];

  dp_w_bytes (&_w, &extra, sizeof extra);
}

int
dp_conv_enc_set_state (dp_conv_enc_state_t *s, const void *blob)
{
  DP_SET_OPEN (DP_CONV_ENC_STATE_MAGIC, DP_CONV_ENC_STATE_VERSION,
               dp_conv_enc_state_bytes (s));

  conv_enc_extra_t extra;
  dp_r_bytes (&_r, &extra, sizeof extra);

  /* The envelope's size check cannot see a configuration difference — every
     code of this family serializes to the same length — so the code is
     compared field by field. */
  if (extra.k != s->code.k || extra.n != s->code.n
      || extra.punct_period != s->code.punct_period
      || extra.punct_mask != s->code.punct_mask
      || extra.invert != (s->code.invert & ((1u << s->code.n) - 1u)))
    return DP_ERR_INVALID;
  for (unsigned j = 0; j < s->code.n; j++)
    if (extra.poly[j] != s->code.poly[j])
      return DP_ERR_INVALID;

  /* The register holds k-1 bits; anything above that is a blob describing a
     wider encoder than this one, which would shift bits in that the trellis
     never sees. */
  if (extra.reg >> (s->code.k - 1u))
    return DP_ERR_INVALID;

  /* The pattern position indexes the mask; one past the period would shift
     the encoder onto bits of the mask that are not its own. */
  if (s->code.punct_period ? extra.phase >= s->code.punct_period
                           : extra.phase != 0u)
    return DP_ERR_INVALID;

  s->enc.reg   = extra.reg;
  s->enc.phase = extra.phase;
  return DP_OK;
}
