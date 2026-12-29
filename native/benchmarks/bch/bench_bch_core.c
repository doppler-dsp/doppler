/* bench_bch_core.c — the BCH kernel: encode, syndrome, and one correction.
 *
 *   encode        dp_bch_encode -- 56 information bits to their 8 check bits
 *   syndrome      dp_bch_syndrome -- all a clean codeword costs
 *   decode[e=1]   dp_bch_decode with the first bit wrong, the last position
 *                 it looks at: the syndrome and then the whole search
 *
 * The distance from `syndrome` to `decode[e=1]` is the most a correction
 * costs. The code is that of CCSDS 231.0-B-4. bench_bch_codec_core.c times
 * the same code through the object, with its length checks and a copy.
 *
 * Timing is MIN over rounds, not mean: benchmark noise is one-sided.
 */
#include "doppler/bch/bch_core.h"
#include "jm_bench.h"

#include <stdio.h>
#include <string.h>

#define CODEWORDS 1024
#define ITERATIONS 100
#define ROWS 3

static const dp_bch_code_t CODE
    = { .n = 63u, .poly = 0xC5u, .invert = 0x7Fu, .filler = 1u };

int
main (void)
{
  static double t[ROWS][ITERATIONS];
  const char   *names[ROWS] = { "encode", "syndrome", "decode[e=1]" };
  jm_bench_t    _bench      = { 0 };
  volatile long sink        = 0;

  dp_bch_t b;
  uint8_t  word[64], check[8];
  if (!dp_bch_init (&b, &CODE))
    return 1;
  for (unsigned i = 0; i < b.k; i++)
    word[i] = (uint8_t)((i * 5u % 7u) & 1u);
  dp_bch_encode (&b, word, word + b.k);
  /* Hold the rows to what they name before timing them. */
  word[0] ^= 1u;
  if (dp_bch_decode (&b, word, 1) != 1 || dp_bch_syndrome (&b, word) != 0)
    return 1;

  for (int r = 0; r < ITERATIONS; r++)
    {
      uint64_t t0 = jm_bench_now_ns ();
      for (int i = 0; i < CODEWORDS; i++)
        {
          dp_bch_encode (&b, word, check);
          sink += check[0];
        }
      t[0][r] = jm_bench_elapsed_sec (t0, jm_bench_now_ns ());
      t0      = jm_bench_now_ns ();
      for (int i = 0; i < CODEWORDS; i++)
        sink += (long)dp_bch_syndrome (&b, word);
      t[1][r] = jm_bench_elapsed_sec (t0, jm_bench_now_ns ());
      t0      = jm_bench_now_ns ();
      for (int i = 0; i < CODEWORDS; i++)
        {
          word[0] ^= 1u; /* the decoder puts it back */
          sink += dp_bch_decode (&b, word, 1);
        }
      t[2][r] = jm_bench_elapsed_sec (t0, jm_bench_now_ns ());
    }
  printf ("=== bch benchmark ===\n");
  for (int row = 0; row < ROWS; row++)
    {
      double best = t[row][0];
      for (int r = 1; r < ITERATIONS; r++)
        best = t[row][r] < best ? t[row][r] : best;
      jm_bench_add_unit (&_bench, names[row], t[row], ITERATIONS, CODEWORDS,
                         "codeword");
      printf ("  %-12s %8.1f ns/codeword\n", names[row],
              best / CODEWORDS * 1e9);
    }
  (void)sink;
  jm_bench_write_json (&_bench, "bch");
  return 0;
}
