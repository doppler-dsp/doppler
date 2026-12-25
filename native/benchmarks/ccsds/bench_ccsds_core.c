/* bench_ccsds_core.c — the standard's literals, on the Python-facing side.
 *
 * `asm_bits` is 32 shifts, so the question is not "how fast is it" — it is
 * whether the ALIAS costs anything over the expansion it delegates to. This
 * face exists so `doppler.ccsds.asm_bits()` reaches `dp_ccsds_tm_asm_bits`
 * without Python transcribing 0x1ACFFC1D a third time (doppler#900,
 * doppler#1220), and an alias that showed up in a profile would be an
 * argument for a constant instead.
 *
 * So both rows are measured against each other:
 *
 *   asm_bits            the module face, one call deep
 *   dp_ccsds_tm_asm_bits   the expansion itself
 *
 * A `volatile` sink prevents the loops being optimised away.
 */
#include "doppler/ccsds/ccsds_core.h"
#include "doppler/ccsds_tm/ccsds_tm.h"
#include "jm_bench.h"
#include <stdio.h>
#include <time.h>

/* The marker is 32 bits and that is not a tunable, so the block is a call
 * count rather than a sample count: one "sample" is one full expansion. */
#define BENCH_N 65536
#define ITERATIONS 200

static volatile uint32_t sink;

int
main (void)
{
  jm_bench_t    _bench = { 0 };
  uint64_t      t0, t1;
  static double t_face[ITERATIONS], t_raw[ITERATIONS];
  uint8_t       bits[DP_CCSDS_TM_ASM_BITS];

  printf ("=== ccsds benchmark ===\n");
  printf ("block = %d expansions,  %d iterations\n\n", BENCH_N, ITERATIONS);

  for (int r = 0; r < ITERATIONS; r++)
    {
      t0 = jm_bench_now_ns ();
      for (int i = 0; i < BENCH_N; i++)
        {
          dp_asm_bits (bits);
          sink += bits[i & 31];
        }
      t1        = jm_bench_now_ns ();
      t_face[r] = jm_bench_elapsed_sec (t0, t1);

      t0 = jm_bench_now_ns ();
      for (int i = 0; i < BENCH_N; i++)
        {
          dp_ccsds_tm_asm_bits (bits);
          sink += bits[i & 31];
        }
      t1       = jm_bench_now_ns ();
      t_raw[r] = jm_bench_elapsed_sec (t0, t1);
    }

  jm_bench_add_unit (&_bench, "asm_bits", t_face, ITERATIONS, BENCH_N,
                     JM_BENCH_CALL);
  jm_bench_add_unit (&_bench, "dp_ccsds_tm_asm_bits", t_raw, ITERATIONS,
                     BENCH_N, JM_BENCH_CALL);

  jm_bench_write_json (&_bench, "ccsds");
  return 0;
}
