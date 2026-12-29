/*
 * bch_codec_core.c — the BCH codec object: one code, one decoder mode, and
 * the length checks. The arithmetic is bch_core.c's.
 */
#include "doppler/bch_codec/bch_codec_core.h"
#include "doppler/pn/pn_core.h"

#include <stdlib.h>
#include <string.h>

dp_bch_codec_state_t *
dp_bch_codec_create (uint32_t n, uint32_t poly, uint32_t invert,
                     uint32_t filler, bool correct)
{
  dp_bch_codec_state_t *obj = dp_xcalloc (1, sizeof (*obj));
  const dp_bch_code_t   code
      = { .n = n, .poly = poly, .invert = invert, .filler = filler };
  if (!dp_bch_init (&obj->bch, &code))
    {
      free (obj);
      return NULL;
    }
  obj->correct = correct;
  return obj;
}

dp_bch_codec_state_t *
dp_bch_codec_create_hamming (uint32_t parity, uint32_t n, bool correct)
{
  /* The generator's top bit is bit `parity` of a uint32_t. */
  if (parity < DP_BCH_CODEC_HAMMING_PARITY_MIN
      || parity > DP_BCH_CODEC_HAMMING_PARITY_MAX)
    return NULL;
  /* pn's table leaves out the x^0 term, which every generator has. */
  const uint32_t poly = (uint32_t)(dp_pn_mls_poly (parity) << 1 | 1u);
  return dp_bch_codec_create (n ? n : (1u << parity) - 1u, poly, 0u, 0u,
                              correct);
}

void
dp_bch_codec_destroy (dp_bch_codec_state_t *state)
{
  free (state);
}

size_t
dp_bch_codec_encode_max_out (dp_bch_codec_state_t *state, size_t n_in)
{
  (void)n_in;
  return state->bch.len;
}

size_t
dp_bch_codec_encode (dp_bch_codec_state_t *state, const uint8_t *in,
                     size_t n_in, uint8_t *out, size_t max_out)
{
  const dp_bch_t *bch = &state->bch;
  if (n_in != bch->k || max_out < bch->len)
    return 0;
  /* In place is allowed, and memcpy onto itself is undefined. */
  if (out != in)
    memcpy (out, in, bch->k);
  dp_bch_encode (bch, out, out + bch->k);
  return bch->len;
}

int
dp_bch_codec_decode (dp_bch_codec_state_t *state, uint8_t *codeword,
                     size_t codeword_len)
{
  if (codeword_len != state->bch.len)
    return -2;
  return dp_bch_decode (&state->bch, codeword, state->correct);
}

int
dp_bch_codec_syndrome (dp_bch_codec_state_t *state, const uint8_t *codeword,
                       size_t codeword_len)
{
  if (codeword_len != state->bch.len)
    return -2;
  /* At most 31 parity bits, so the value always fits. */
  return (int)dp_bch_syndrome (&state->bch, codeword);
}

size_t
dp_bch_codec_get_n (const dp_bch_codec_state_t *state)
{
  return state->bch.code.n;
}

size_t
dp_bch_codec_get_k (const dp_bch_codec_state_t *state)
{
  return state->bch.k;
}

size_t
dp_bch_codec_get_length (const dp_bch_codec_state_t *state)
{
  return state->bch.len;
}

bool
dp_bch_codec_get_correct (const dp_bch_codec_state_t *state)
{
  return state->correct;
}
