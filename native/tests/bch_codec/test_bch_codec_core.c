/*
 * test_bch_codec_core.c — what the object adds to the kernel: the binding of
 * four numbers to a code, the decoder's mode, and the length checks. The
 * code itself is test_bch_core.c's.
 */
#include "dp_test.h"

#include "doppler/bch_codec/bch_codec_core.h"

#include <string.h>

int
main (void)
{
  dp_bch_codec_state_t *c = dp_bch_codec_create (63u, 0xC5u, 0x7Fu, 1u, true);
  DP_REQUIRE (c != NULL);
  DP_CHECK (dp_bch_codec_get_n (c) == 63u);
  DP_CHECK (dp_bch_codec_get_k (c) == 56u);
  DP_CHECK (dp_bch_codec_get_length (c) == 64u);
  DP_CHECK (dp_bch_codec_get_correct (c));
  DP_CHECK (dp_bch_codec_encode_max_out (c, 0) == 64u
            && dp_bch_codec_encode_max_out (c, 1000u) == 64u);

  /* Encode is the kernel's, after the information, and may be in place. */
  uint8_t info[56], word[64], again[64];
  for (unsigned i = 0; i < 56u; i++)
    info[i] = (uint8_t)((i * 5u % 7u) & 1u);
  DP_CHECK (dp_bch_codec_encode (c, info, 56u, word, 64u) == 64u);
  DP_CHECK (memcmp (word, info, sizeof info) == 0);
  uint8_t check[8];
  dp_bch_encode (&c->bch, info, check);
  DP_CHECK (memcmp (word + 56, check, sizeof check) == 0);
  memcpy (again, info, sizeof info);
  DP_CHECK (dp_bch_codec_encode (c, again, 56u, again, 64u) == 64u);
  DP_CHECK (memcmp (again, word, sizeof word) == 0);

  /* A wrong length is refused, and nothing is written. */
  memset (again, 9, sizeof again);
  DP_CHECK (dp_bch_codec_encode (c, info, 55u, again, 64u) == 0u);
  DP_CHECK (dp_bch_codec_encode (c, info, 56u, again, 63u) == 0u);
  DP_CHECK (again[0] == 9u && again[63] == 9u);
  DP_CHECK (dp_bch_codec_decode (c, word, 63u) == -2);
  DP_CHECK (dp_bch_codec_syndrome (c, word, 63u) == -2);
  DP_CHECK (dp_bch_codec_decode (c, word, 64u) == 0);
  DP_CHECK (dp_bch_codec_syndrome (c, word, 64u) == 0);

  /* The mode reaches the decoder. */
  dp_bch_codec_state_t *d = dp_bch_codec_create (63u, 0xC5u, 0x7Fu, 1u, false);
  DP_REQUIRE (d != NULL);
  DP_CHECK (!dp_bch_codec_get_correct (d));
  memcpy (again, word, sizeof word);
  again[7] ^= 1u;
  DP_CHECK (dp_bch_codec_syndrome (c, again, 64u) > 0);
  DP_CHECK (dp_bch_codec_decode (d, again, 64u) == -1);
  DP_CHECK (again[7] != word[7]);
  DP_CHECK (dp_bch_codec_decode (c, again, 64u) == 1);
  DP_CHECK (memcmp (again, word, sizeof word) == 0);
  dp_bch_codec_destroy (d);

  /* Each number reaches the code, and a refused code makes no object. */
  dp_bch_codec_state_t *h = dp_bch_codec_create (15u, 0x13u, 0u, 0u, true);
  DP_REQUIRE (h != NULL);
  DP_CHECK (dp_bch_codec_get_k (h) == 11u
            && dp_bch_codec_get_length (h) == 15u);
  dp_bch_codec_destroy (h);
  DP_CHECK (dp_bch_codec_create (64u, 0xC5u, 0x7Fu, 1u, true) == NULL);
  DP_CHECK (dp_bch_codec_create (15u, 0x13u, 0x7Fu, 1u, true) == NULL);

  dp_bch_codec_destroy (c);
  dp_bch_codec_destroy (NULL);
  DP_TEST_END ("bch_codec_core");
}
