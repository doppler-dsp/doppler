/*
 * test_bch_codec_core.c — what the object adds to the kernel: the binding of
 * four numbers to a code, the decoder's mode, and the length checks. The
 * code itself is test_bch_core.c's.
 */
#include "dp_test.h"

#include "doppler/bch_codec/bch_codec_core.h"

#include <string.h>

/* The generators of 3 to 31 parity bits, written out: they decide what is
   sent, so a change of pn's table may not change them unseen. */
static const uint32_t GEN[] = {
  0xBu,       0x13u,       0x25u,       0x43u,       0x83u,       0x11Du,
  0x211u,     0x409u,      0x805u,      0x1053u,     0x201Bu,     0x402Bu,
  0x8003u,    0x1002Du,    0x20009u,    0x40027u,    0x80027u,    0x100009u,
  0x200005u,  0x400003u,   0x800021u,   0x100001Bu,  0x2000009u,  0x4000047u,
  0x8000027u, 0x10000009u, 0x20000005u, 0x40000053u, 0x80000009u,
};

/* a * b modulo g, of degree p: the kernel only ever multiplies by x. */
static uint32_t
mul_mod (uint32_t a, uint32_t b, uint32_t g, unsigned p)
{
  uint64_t x = a, sum = 0;
  for (; b; b >>= 1)
    {
      if (b & 1u)
        sum ^= x;
      x <<= 1;
      if ((x >> p) & 1u)
        x ^= g;
    }
  return (uint32_t)sum;
}

static uint32_t
x_to_the (uint32_t e, uint32_t g, unsigned p)
{
  uint32_t r = 1u, x = 2u;
  for (; e; e >>= 1, x = mul_mod (x, x, g, p))
    if (e & 1u)
      r = mul_mod (r, x, g, p);
  return r;
}

/* Is the order of x modulo g the full 2^p - 1? It is when x to that power is
   1, and x to that power over each of its prime factors is not. */
static int
full_period (uint32_t g, unsigned p)
{
  const uint32_t full = (1u << p) - 1u;
  if (x_to_the (full, g, p) != 1u)
    return 0;
  uint32_t left = full;
  for (uint32_t q = 3u; left > 1u; q += 2u)
    {
      if ((uint64_t)q * q > left)
        q = left; /* what is left is prime */
      if (left % q)
        continue;
      if (x_to_the (full / q, g, p) == 1u)
        return 0;
      while (left % q == 0)
        left /= q;
    }
  return 1;
}

static int
test_hamming (void)
{
  enum
  {
    WHOLE = 11,  /* parity bits whose full code has every error tried */
    LONG  = 2047 /* longer codes: shortened to this */
  };
  static uint8_t word[LONG], same[LONG], got[LONG];
  DP_CHECK_MSG (!full_period (0x1Fu, 4u), "x has order 5 there, not 15");
  for (unsigned p = 3u; p <= 31u; p++)
    {
      const uint32_t g    = GEN[p - 3u];
      const uint32_t full = (1u << p) - 1u;
      const uint32_t n    = p <= WHOLE ? full : LONG;
      DP_CHECK_MSG (full_period (g, p), "every position its own syndrome");

      dp_bch_codec_state_t *h
          = dp_bch_codec_create_hamming (p, p <= WHOLE ? 0u : n, true);
      dp_bch_codec_state_t *b = dp_bch_codec_create (n, g, 0u, 0u, true);
      dp_bch_codec_state_t *d = dp_bch_codec_create_hamming (p, n, false);
      DP_REQUIRE (h != NULL && b != NULL && d != NULL);
      DP_CHECK (dp_bch_codec_get_n (h) == n && dp_bch_codec_get_k (h) == n - p
                && dp_bch_codec_get_length (h) == n);
      DP_CHECK (dp_bch_codec_get_correct (h) && !dp_bch_codec_get_correct (d));

      const size_t k = n - p;
      for (size_t i = 0; i < k; i++)
        word[i] = (uint8_t)((i * i + p) % 7u & 1u);
      memcpy (same, word, k);
      DP_CHECK (dp_bch_codec_encode (h, word, k, word, n) == n
                && dp_bch_codec_encode (b, same, k, same, n) == n
                && memcmp (word, same, n) == 0);

      size_t right = 0, seen = 0;
      memcpy (got, word, n);
      for (uint32_t i = 0; i < n; i++)
        {
          got[i] ^= 1u;
          seen += dp_bch_codec_decode (d, got, n) == -1;
          right += dp_bch_codec_decode (h, got, n) == 1
                   && memcmp (got, word, n) == 0;
          memcpy (got, word, n);
        }
      DP_CHECK (right == n && seen == n);

      /* Two errors: always a wrong codeword at the full length. */
      size_t wrong = 0, pairs = 0;
      seen = 0;
      for (uint32_t i = 0; i < 31u && i < n; i++)
        for (uint32_t j = 0; j < i; j++, pairs++)
          {
            got[i] ^= 1u;
            got[j] ^= 1u;
            seen += dp_bch_codec_decode (d, got, n) == -1;
            wrong += dp_bch_codec_decode (h, got, n) == 1
                     && memcmp (got, word, n) != 0;
            memcpy (got, word, n);
          }
      DP_CHECK (seen == pairs);
      DP_CHECK (p > WHOLE || wrong == pairs);
      dp_bch_codec_destroy (h);
      dp_bch_codec_destroy (b);
      dp_bch_codec_destroy (d);

      /* The lengths at both ends; the longest codes take seconds to walk. */
      h = dp_bch_codec_create_hamming (p, p + 1u, true);
      DP_CHECK (h != NULL && dp_bch_codec_get_k (h) == 1u);
      dp_bch_codec_destroy (h);
      DP_CHECK (dp_bch_codec_create_hamming (p, p, true) == NULL);
      if (p <= 16u)
        DP_CHECK (dp_bch_codec_create_hamming (p, full + 1u, true) == NULL);
    }
  DP_CHECK (dp_bch_codec_create_hamming (2u, 0u, true) == NULL);
  DP_CHECK (dp_bch_codec_create_hamming (32u, 0u, true) == NULL);
  DP_CHECK (dp_bch_codec_create_hamming (0u, 0u, true) == NULL);
  return 0;
}

int
main (void)
{
  if (test_hamming ())
    return 1;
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
