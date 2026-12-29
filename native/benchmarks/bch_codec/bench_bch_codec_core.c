/* bench_bch_codec_core.c — one 231.0-B-4 codeword through the BCH codec.
 *
 *   encode        56 information bits into 64
 *   decode[e=0]   a clean codeword: the syndrome alone
 *   decode[e=1]   one error, at the first bit, which is the last position the
 *                 decoder looks at
 *
 * A codeword is 64 symbols: 213 us at 300,000 symbols a second, and 21 ms at
 * 3,000. Each decode starts from a copy, because it corrects in place.
 */
#include "doppler/bch_codec/bch_codec_core.h"
#include "jm_bench.h"

#include <stdio.h>
#include <string.h>

#define CODEWORDS 1024
#define ITERATIONS 100

static double
min_sec (const double *t)
{
  double m = t[0];
  for (int r = 1; r < ITERATIONS; r++)
    if (t[r] < m)
      m = t[r];
  return m;
}

int
main (void)
{
  static double t[3][ITERATIONS];
  const char   *names[3] = { "encode", "decode[e=0]", "decode[e=1]" };
  jm_bench_t    _bench   = { 0 };
  volatile long sink     = 0;

  dp_bch_codec_state_t *c = dp_bch_codec_create (63u, 0xC5u, 0x7Fu, 1u, true);
  if (!c)
    return 1;
  uint8_t info[56], word[2][64], work[64];
  for (unsigned i = 0; i < 56u; i++)
    info[i] = (uint8_t)((i * 5u % 7u) & 1u);
  if (dp_bch_codec_encode (c, info, 56u, word[0], 64u) != 64u)
    return 1;
  memcpy (word[1], word[0], 64u);
  word[1][0] ^= 1u;
  /* Hold each case to its result before timing it: a refusal is not the
     path these rows name. */
  for (int e = 0; e < 2; e++)
    {
      memcpy (work, word[e], 64u);
      if (dp_bch_codec_decode (c, work, 64u) != e)
        return 1;
    }

  for (int r = 0; r < ITERATIONS; r++)
    {
      uint64_t t0 = jm_bench_now_ns ();
      for (int i = 0; i < CODEWORDS; i++)
        sink += (long)dp_bch_codec_encode (c, info, 56u, work, 64u);
      t[0][r] = jm_bench_elapsed_sec (t0, jm_bench_now_ns ());
      for (int e = 0; e < 2; e++)
        {
          t0 = jm_bench_now_ns ();
          for (int i = 0; i < CODEWORDS; i++)
            {
              memcpy (work, word[e], 64u);
              sink += dp_bch_codec_decode (c, work, 64u);
            }
          t[1 + e][r] = jm_bench_elapsed_sec (t0, jm_bench_now_ns ());
        }
    }
  printf ("=== bch_codec benchmark ===\n");
  for (int b = 0; b < 3; b++)
    {
      jm_bench_add_unit (&_bench, names[b], t[b], ITERATIONS, CODEWORDS,
                         "codeword");
      printf ("  %-12s %8.1f ns/codeword\n", names[b],
              min_sec (t[b]) / CODEWORDS * 1e9);
    }
  (void)sink;
  dp_bch_codec_destroy (c);
  jm_bench_write_json (&_bench, "bch_codec");
  return 0;
}
