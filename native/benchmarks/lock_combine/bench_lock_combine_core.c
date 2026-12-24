/* bench_lock_combine_core.c -- reading the answer, and sizing the flags.
 *
 * A receiver reads the answer once a symbol or oftener and sizes once, so the
 * two rows are the per-read cost and the one-off cost, both on five flags.
 */
#include "doppler/lock_combine/lock_combine_core.h"
#include "jm_bench.h"
#include <stdio.h>
#include <string.h>

#define ITERATIONS 200
#define FLAGS 5
#define READS 65536
#define SIZINGS 1024

int
main (void)
{
  dp_lockdet_state_t d[FLAGS];
  dp_lock_flag_t     f[FLAGS];
  memset (d, 0, sizeof d);
  for (int i = 0; i < FLAGS; i++)
    {
      dp_lockdet_init (&d[i], 1.0, 1.0, 1, 1);
      if (dp_lockdet_set_rates (&d[i], 4000.0 * (i + 1), 0.01, 1e-3) != DP_OK)
        return 1;
      d[i].locked = 1;
      f[i]        = (dp_lock_flag_t){ &d[i], 1e6 };
    }

  jm_bench_t        bench = { 0 };
  static double     t_read[ITERATIONS];
  static double     t_size[ITERATIONS];
  volatile unsigned sink = 0;

  for (int r = 0; r < ITERATIONS; r++)
    {
      const uint64_t t0 = jm_bench_now_ns ();
      for (int i = 0; i < READS; i++)
        {
          uint64_t down;
          /* One flag moves, so the answer is not a constant. */
          d[i % FLAGS].locked ^= 1;
          sink += (unsigned)dp_lock_combine (f, FLAGS, &down) + (unsigned)down;
        }
      t_read[r] = jm_bench_elapsed_sec (t0, jm_bench_now_ns ());
    }
  jm_bench_add_unit (&bench, "read[flags=5]", t_read, ITERATIONS, READS,
                     JM_BENCH_CALL);

  for (int r = 0; r < ITERATIONS; r++)
    {
      const uint64_t t0 = jm_bench_now_ns ();
      for (int i = 0; i < SIZINGS; i++)
        sink += (unsigned)dp_lock_combine_size (f, FLAGS, NULL).bad;
      t_size[r] = jm_bench_elapsed_sec (t0, jm_bench_now_ns ());
    }
  jm_bench_add_unit (&bench, "size[flags=5]", t_size, ITERATIONS, SIZINGS,
                     JM_BENCH_CALL);

  (void)sink;
  jm_bench_write_json (&bench, "lock_combine");
  return 0;
}
