/*
 * test_bch_core.c — the BCH kernel, over every pattern it can meet.
 *
 * The code is small enough that nothing has to be sampled: 63 single errors,
 * 1,953 double and 39,711 triple ones, on a random codeword. The counts are
 * the ones docs/design/bch.md states.
 */
#include "dp_rng_test.h"
#include "dp_test.h"

#include "doppler/bch/bch_core.h"

#include <string.h>

/* g(x) = x^7 + x^6 + x^2 + 1, parity inverted, one filler bit. */
static const dp_bch_code_t CODE63
    = { .n = 63u, .poly = 0xC5u, .invert = 0x7Fu, .filler = 1u };

static void
random_word (const dp_bch_t *b, uint8_t *word, uint32_t *st)
{
  for (unsigned i = 0; i < b->k; i++)
    word[i] = (uint8_t)(dp_xs32 (st) & 1u);
  dp_bch_encode (b, word, word + b->k);
}

/* Refused with the word left as it was. */
static int
refused (const dp_bch_t *b, const uint8_t *word, int correct)
{
  uint8_t w[128];
  memcpy (w, word, b->len);
  return dp_bch_decode (b, w, correct) == -1 && memcmp (w, word, b->len) == 0;
}

static int
test_sizes_and_refusals (void)
{
  dp_bch_t b;
  DP_REQUIRE (dp_bch_init (&b, &CODE63));
  DP_CHECK (b.parity == 7u && b.k == 56u && b.len == 64u);

  /* The order of x is 63, so position 63 has position 0's syndrome. */
  dp_bch_code_t c = CODE63;
  c.n             = 64u;
  DP_CHECK_MSG (!dp_bch_init (&b, &c), "n = 64: two errors, one syndrome");
  c.n = 7u;
  DP_CHECK_MSG (!dp_bch_init (&b, &c), "no information bit");
  c.n = 8u;
  DP_CHECK_MSG (dp_bch_init (&b, &c) && b.k == 1u, "one information bit");

  c      = CODE63;
  c.poly = 0xC4u;
  DP_CHECK_MSG (!dp_bch_init (&b, &c), "no x^0 term");
  c        = CODE63;
  c.invert = 0xFFu;
  DP_CHECK_MSG (!dp_bch_init (&b, &c), "invert is wider than the parity");
  c      = CODE63;
  c.poly = 0u;
  DP_CHECK_MSG (!dp_bch_init (&b, &c), "no polynomial");
  c.poly   = 1u;
  c.invert = 0u;
  DP_CHECK_MSG (!dp_bch_init (&b, &c), "a polynomial of degree zero");
  return 0;
}

/* Figure 3-2 worked by hand for the information 0...01. The single one
   leaves x^7 mod g = x^6 + x^2 + 1, which is 1000101. Inverted, 0111010;
   then the filler. An encoder with another polynomial, or that forgets the
   inversion, gives something else. */
static int
test_a_codeword_worked_by_hand (void)
{
  static const uint8_t want[8] = { 0, 1, 1, 1, 0, 1, 0, 0 };
  dp_bch_t             b;
  DP_REQUIRE (dp_bch_init (&b, &CODE63));
  uint8_t w[64] = { 0 };
  w[55]         = 1u;
  dp_bch_encode (&b, w, w + 56);
  DP_CHECK (memcmp (w + 56, want, sizeof want) == 0);
  DP_CHECK (dp_bch_syndrome (&b, w) == 0);

  /* The failing case: without the inversion the same word is refused. */
  dp_bch_code_t c = CODE63;
  c.invert        = 0u;
  dp_bch_t plain;
  DP_REQUIRE (dp_bch_init (&plain, &c));
  DP_CHECK (dp_bch_syndrome (&plain, w) != 0);
  return 0;
}

static int
test_every_pattern_of_one_two_and_three (void)
{
  dp_bch_t b;
  DP_REQUIRE (dp_bch_init (&b, &CODE63));
  uint32_t st = 4218u;
  uint8_t  sent[64], w[64];
  random_word (&b, sent, &st);

  uint8_t  seen[128] = { 0 };
  unsigned fixed = 0, distinct = 0, detected = 0;
  for (unsigned i = 0; i < 63u; i++)
    {
      memcpy (w, sent, sizeof w);
      w[i] ^= 1u;
      const uint32_t s = dp_bch_syndrome (&b, w);
      DP_REQUIRE (s < 128u);
      distinct += s != 0 && !seen[s];
      seen[s] = 1u;
      detected += (unsigned)refused (&b, w, 0);
      fixed
          += dp_bch_decode (&b, w, 1) == 1 && memcmp (w, sent, sizeof w) == 0;
    }
  DP_CHECK_MSG (distinct == 63u, "each single error has its own syndrome");
  DP_CHECK_MSG (fixed == 63u, "each single error is corrected");
  DP_CHECK_MSG (detected == 63u, "and refused when only detecting");

  unsigned pairs = 0, ref_c = 0, ref_d = 0;
  unsigned triples = 0, wrong = 0, ref3_c = 0, ref3_d = 0;
  for (unsigned i = 0; i < 63u; i++)
    for (unsigned j = i + 1u; j < 63u; j++)
      {
        memcpy (w, sent, sizeof w);
        w[i] ^= 1u;
        w[j] ^= 1u;
        pairs++;
        ref_c += (unsigned)refused (&b, w, 1);
        ref_d += (unsigned)refused (&b, w, 0);
        for (unsigned l = j + 1u; l < 63u; l++)
          {
            uint8_t v[64];
            memcpy (v, w, sizeof v);
            v[l] ^= 1u;
            triples++;
            ref3_c += (unsigned)refused (&b, v, 1);
            ref3_d += (unsigned)refused (&b, v, 0);
            wrong += dp_bch_decode (&b, v, 1) == 1
                     && dp_bch_syndrome (&b, v) == 0
                     && memcmp (v, sent, sizeof v) != 0;
          }
      }
  DP_CHECK (pairs == 1953u);
  DP_CHECK_MSG (ref_c == pairs, "no double error looks like a single one");
  DP_CHECK (ref_d == pairs);
  DP_CHECK (triples == 39711u);
  DP_CHECK_MSG (ref3_d == triples, "detecting only refuses every triple");
  DP_CHECK_MSG (ref3_c == 651u && wrong == 39060u,
                "correcting makes a wrong codeword of most triples");
  return 0;
}

/* The filler is not part of the code: whatever arrives there is neither
   read nor changed. */
static int
test_the_filler_is_ignored (void)
{
  dp_bch_t b;
  DP_REQUIRE (dp_bch_init (&b, &CODE63));
  uint32_t st = 7u;
  uint8_t  w[64];
  random_word (&b, w, &st);
  DP_CHECK (w[63] == 0u);
  w[63] = 1u;
  DP_CHECK (dp_bch_decode (&b, w, 0) == 0 && w[63] == 1u);
  w[3] ^= 1u;
  DP_CHECK (dp_bch_decode (&b, w, 1) == 1 && w[63] == 1u);
  return 0;
}

/* The other bits of a byte are ignored when read. */
static int
test_only_the_low_bit_counts (void)
{
  dp_bch_t b;
  DP_REQUIRE (dp_bch_init (&b, &CODE63));
  uint32_t st = 11u;
  uint8_t  w[64], high[64], check[8];
  random_word (&b, w, &st);
  for (unsigned i = 0; i < 64u; i++)
    high[i] = (uint8_t)(w[i] | 0xF0u);
  dp_bch_encode (&b, high, check);
  DP_CHECK (memcmp (check, w + 56, sizeof check) == 0);
  DP_CHECK (dp_bch_syndrome (&b, high) == 0);
  return 0;
}

/* A Hamming code, a shortened one, and the widest polynomial the type
   holds: nothing in the kernel knows the number 63. */
static int
test_other_codes (void)
{
  static const dp_bch_code_t codes[] = {
    { .n = 15u, .poly = 0x13u },
    { .n = 40u, .poly = 0xC5u, .invert = 0x15u, .filler = 3u },
    { .n = 100u, .poly = 0x80000009u },
  };
  uint32_t st = 99u;
  for (size_t c = 0; c < sizeof codes / sizeof codes[0]; c++)
    {
      dp_bch_t b;
      DP_REQUIRE (dp_bch_init (&b, &codes[c]));
      uint8_t sent[128], w[128];
      DP_REQUIRE (b.len <= sizeof sent);
      random_word (&b, sent, &st);
      DP_CHECK (dp_bch_syndrome (&b, sent) == 0);
      unsigned fixed = 0;
      for (unsigned i = 0; i < b.code.n; i++)
        {
          memcpy (w, sent, sizeof w);
          w[i] ^= 1u;
          fixed
              += dp_bch_decode (&b, w, 1) == 1 && memcmp (w, sent, b.len) == 0;
        }
      DP_CHECK_MSG (fixed == b.code.n, "each single error is corrected");
    }

  /* Without a factor x + 1, two errors do look like one. */
  dp_bch_t b;
  DP_REQUIRE (dp_bch_init (&b, &codes[0]));
  uint8_t w[15] = { 0 };
  w[0] = w[1] = 1u;
  DP_CHECK (dp_bch_decode (&b, w, 1) == 1);
  return 0;
}

int
main (void)
{
  if (test_sizes_and_refusals () || test_a_codeword_worked_by_hand ()
      || test_every_pattern_of_one_two_and_three ()
      || test_the_filler_is_ignored () || test_only_the_low_bit_counts ()
      || test_other_codes ())
    return 1;
  DP_TEST_END ("bch_core");
}
