/**
 * bch_demo.c -- a message in BCH codewords, damaged and read back.
 *
 * Shows:
 *   1. A code from its four numbers, here the one of CCSDS 231.0-B-4
 *   2. Encoding, one codeword a call
 *   3. One bit wrong in each codeword: corrected in place
 *   4. Two wrong in one codeword: refused, and its bits left as they are
 *
 * Build and run:
 *   make build
 *   ./build/native/examples/bch_demo
 */
#include "doppler/bch_codec/bch_codec_core.h"
#include "dp_test.h"

#include <stdio.h>
#include <string.h>

#define WORDS 2u
#define OCTETS 7u /* 56 bits to a codeword */

int
main (void)
{
  static const char message[WORDS * OCTETS + 1u] = "ONE BIT WRONG.";

  /* 1. n, g(x) = x^7 + x^6 + x^2 + 1, the parity bits sent inverted, one
     zero after them; and correct, not only detect. */
  dp_bch_codec_state_t *code
      = dp_bch_codec_create (63u, 0xC5u, 0x7Fu, 1u, true);
  DP_REQUIRE (code != NULL);
  const size_t k   = dp_bch_codec_get_k (code);
  const size_t len = dp_bch_codec_get_length (code);
  DP_REQUIRE (k == OCTETS * 8u && len == 64u);

  /* 2. The information, then the parity and the zero, into `rx`. */
  uint8_t info[OCTETS * 8u], rx[WORDS][64];
  for (unsigned w = 0; w < WORDS; w++)
    {
      for (unsigned i = 0; i < k; i++)
        info[i]
            = (uint8_t)((message[w * OCTETS + i / 8u] >> (7u - i % 8u)) & 1);
      DP_CHECK (dp_bch_codec_encode (code, info, k, rx[w], len) == len);
    }
  printf ("%u octets in %u codewords of %zu bits\n", WORDS * OCTETS, WORDS,
          len);

  /* 3. An information bit of the first, a parity bit of the second. */
  rx[0][5] ^= 1u;
  rx[1][60] ^= 1u;
  char text[sizeof message] = { 0 };
  for (unsigned w = 0; w < WORDS; w++)
    {
      DP_CHECK (dp_bch_codec_decode (code, rx[w], len) == 1);
      for (unsigned i = 0; i < k; i++)
        text[w * OCTETS + i / 8u] |= (char)(rx[w][i] << (7u - i % 8u));
    }
  DP_CHECK (strcmp (text, message) == 0);
  printf ("one bit wrong in each:  \"%s\"\n", text);

  /* 4. A second error in one codeword. */
  uint8_t before[64];
  rx[0][5] ^= 1u;
  rx[0][40] ^= 1u;
  memcpy (before, rx[0], len);
  DP_CHECK (dp_bch_codec_decode (code, rx[0], len) == -1);
  DP_CHECK (memcmp (before, rx[0], len) == 0);
  printf ("two wrong in the first: refused\n");

  dp_bch_codec_destroy (code);
  DP_TEST_END ("bch_demo");
}
