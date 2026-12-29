/**
 * @file bch_codec_codeword_rate.c
 * @brief How often a BCH codeword of CCSDS 231.0-B-4 gets through noise.
 *
 * BPSK, one symbol a bit, noise from `awgn`, hard decisions. With `p` the bit
 * error rate, a codeword comes back right with
 *
 *     (1-p)^63 + 63 p (1-p)^62     correcting one error
 *     (1-p)^63                     detecting only
 *
 * and this holds the measured rates to those.
 *
 * The failing case is in the check: at the levels where the two rates differ,
 * the detecting-only one has to be outside the correcting decoder's interval.
 *
 *   bch_codec_codeword_rate            1,000,000 codewords a level, 4 to 8 dB
 *   bch_codec_codeword_rate --check    20,000 codewords at 4 and 6 dB
 */
#include "doppler/awgn/awgn_core.h"
#include "doppler/bch/bch_core.h"
#include "doppler/dp_complex.h"
#include "dp_rng_test.h"
#include "dp_stats_test.h"
#include "dp_test.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define LEN 64u

static const dp_bch_code_t CODE
    = { .n = 63u, .poly = 0xC5u, .invert = 0x7Fu, .filler = 1u };

/* A normal quantile for 1 false alarm in 1,000 on one comparison. */
#define Z_1_IN_1000 3.29

typedef struct
{
  double right, wrong, refused; /* correcting            */
  double clean;                 /* detecting only: taken */
} counts_t;

/* `word` as hard decisions after noise. */
static void
through_noise (dp_awgn_state_t *g, const uint8_t *word, uint8_t *got)
{
  float complex n[LEN];
  dp_awgn_generate (g, LEN, n, LEN);
  for (unsigned i = 0; i < LEN; i++)
    got[i] = (word[i] ? -1.0f : 1.0f) + crealf (n[i]) < 0.0f;
}

static int
measure (double esn0_db, long words, counts_t *c)
{
  dp_bch_t b;
  DP_REQUIRE (dp_bch_init (&b, &CODE) && b.len == LEN);
  dp_awgn_state_t *g = dp_awgn_create (
      4218u, dp_awgn_amplitude_for_snr ((float)esn0_db, 1.0f));
  DP_REQUIRE (g != NULL);

  memset (c, 0, sizeof *c);
  uint32_t st = 1u;
  for (long w = 0; w < words; w++)
    {
      uint8_t sent[LEN], got[LEN];
      for (unsigned i = 0; i < b.k; i++)
        sent[i] = (uint8_t)(dp_xs32 (&st) & 1u);
      dp_bch_encode (&b, sent, sent + b.k);
      through_noise (g, sent, got);
      c->clean
          += dp_bch_decode (&b, got, 0) == 0 && memcmp (got, sent, b.k) == 0;
      if (dp_bch_decode (&b, got, 1) < 0)
        c->refused++;
      else if (memcmp (got, sent, b.k) == 0)
        c->right++;
      else
        c->wrong++;
    }
  dp_awgn_destroy (g);
  return 0;
}

int
main (int argc, char **argv)
{
  const int    check = argc > 1 && strcmp (argv[1], "--check") == 0;
  const long   words = check ? 20000 : 1000000;
  const double step  = check ? 2.0 : 1.0;
  const double last  = check ? 6.0 : 8.0;

  printf ("%ld codewords a level, of 100: right / worked out, wrong, "
          "refused; detecting only / worked out\n",
          words);
  for (double db = 4.0; db <= last; db += step)
    {
      counts_t c;
      if (measure (db, words, &c))
        return 1;
      const double p     = 0.5 * erfc (sqrt (pow (10.0, db / 10.0)));
      const double clean = pow (1.0 - p, 63.0);
      const double right = clean + 63.0 * p * pow (1.0 - p, 62.0);
      const double n     = (double)words;
      printf ("%4.1f dB  %8.4f / %8.4f  %7.4f  %7.4f   %8.4f / %8.4f\n", db,
              100.0 * c.right / n, 100.0 * right, 100.0 * c.wrong / n,
              100.0 * c.refused / n, 100.0 * c.clean / n, 100.0 * clean);

      double lo, hi;
      dp_wilson_z (c.right, n, Z_1_IN_1000, &lo, &hi);
      DP_CHECK_MSG (lo <= right && right <= hi,
                    "codewords right as worked out, correcting");
      DP_CHECK_MSG (!(lo <= clean && clean <= hi),
                    "the failing case: not the rate without correction");
      dp_wilson_z (c.clean, n, Z_1_IN_1000, &lo, &hi);
      DP_CHECK_MSG (lo <= clean && clean <= hi,
                    "codewords right as worked out, detecting only");
    }
  DP_TEST_END ("bch_codec_codeword_rate");
}
