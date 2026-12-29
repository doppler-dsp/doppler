/* bench_ccsds_tc_core.c — the longest coded uplink frame, made and read.
 *
 * 1,022 octets and the CRC are 147 codewords of 64 bits, so the frame lasts
 * 9,408 symbols: 31 ms at 300,000 a second, 3.1 s at 3,000. A receiver reads
 * it in one go when its last symbol is in.
 *
 *   frame_encode      the description's three stages over the frame
 *   frame_check[e=1]  the same undone, with one bit wrong in every codeword at
 *                     the last position the decoder looks at
 */
#include "doppler/ccsds_tc/ccsds_tc.h"
#include "jm_bench.h"

#include <stdio.h>
#include <string.h>

#define OCTETS 1022u
#define BITS (16u + 147u * 64u + 64u)
#define FRAMES 16
#define ITERATIONS 100

int
main (void)
{
  static uint8_t data[OCTETS * 8u], sent[BITS], hit[BITS], work[BITS];
  static double  t[2][ITERATIONS];
  jm_bench_t     _bench = { 0 };
  volatile long  sink   = 0;

  for (unsigned i = 0; i < sizeof data; i++)
    data[i] = (uint8_t)((i * 5u % 7u) & 1u);
  dp_wfm_frame_desc_t d;
  dp_wfm_frame_ops_t  ops;
  dp_wfm_frame_rx_t   rx;
  dp_ccsds_tc_frame_ops (&ops, 1);
  if (dp_ccsds_tc_frame_describe (OCTETS, data, &d) != 0
      || dp_wfm_frame_assemble (&d, &ops, sent, BITS) != BITS)
    return 1;
  memcpy (hit, sent, BITS);
  for (unsigned w = 0; w < 147u; w++)
    hit[16u + w * 64u] ^= 1u;
  /* Hold the row to what it names before timing it. */
  memcpy (work, hit, BITS);
  if (dp_wfm_frame_check (&d, &ops, work, &rx) != 1
      || rx.stage[2].corrected != 147u)
    return 1;

  for (int r = 0; r < ITERATIONS; r++)
    {
      uint64_t t0 = jm_bench_now_ns ();
      for (int i = 0; i < FRAMES; i++)
        sink += (long)dp_wfm_frame_assemble (&d, &ops, work, BITS);
      t[0][r] = jm_bench_elapsed_sec (t0, jm_bench_now_ns ());
      t0      = jm_bench_now_ns ();
      for (int i = 0; i < FRAMES; i++)
        {
          memcpy (work, hit, BITS);
          sink += dp_wfm_frame_check (&d, &ops, work, &rx);
        }
      t[1][r] = jm_bench_elapsed_sec (t0, jm_bench_now_ns ());
    }
  static const char *names[2] = { "frame_encode", "frame_check[e=1]" };
  printf ("=== ccsds_tc benchmark ===\n");
  for (int b = 0; b < 2; b++)
    {
      double best = t[b][0];
      for (int r = 1; r < ITERATIONS; r++)
        best = t[b][r] < best ? t[b][r] : best;
      jm_bench_add_unit (&_bench, names[b], t[b], ITERATIONS, FRAMES, "frame");
      printf ("  %-18s %8.1f us/frame\n", names[b], best / FRAMES * 1e6);
    }
  (void)sink;
  jm_bench_write_json (&_bench, "ccsds_tc");
  return 0;
}
