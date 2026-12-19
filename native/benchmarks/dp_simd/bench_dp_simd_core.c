/* bench_dp_simd_core.c -- what one call of dp_dot_rows_f32 costs, per call,
 * for the bin counts a matrix DFT would use.
 *
 * One call takes a split-complex vector of length L and C real kernel rows,
 * and returns 2C real dot products: each row against the real part and the
 * imaginary part. The matrix DFT spends its time in exactly this call, once
 * per block of bins, so the row that matters is cost per call as C grows.
 *
 * The nine configurations are the approved sweep:
 *
 *   L = 800, C in {1, 2, 4, 8, 17, 32, 64}   -- the 1-D fine axis at L = 800
 *   L = 64,  C in {4, 17}                    -- the short axis of the 2-D
 *                                               object, where the group of
 *                                               four and the remainder path
 *                                               both carry the cost
 *
 * Every row is read as time per call, with C recorded as the count. The
 * comparison to a row FFT lives in the FFT bench,
 * `c:fft::execute_cf32[n=1024]`, which times one 1,024-point transform; the L
 * = 800 rows are compared against it by zero-padding 800 to 1,024.
 *
 * Rounds are the outside loop and configurations the inside loop, so no
 * configuration owns the clock's ramp. Each timed round makes REPS calls, so
 * a round is long enough for the clock to resolve a single call of a few
 * microseconds.
 */
#include "doppler/dp_simd.h"
#include "dp_bench.h"
#include <stdio.h>
#include <stdlib.h>

#define ITERATIONS 200
#define REPS 256

struct cfg
{
  size_t L;
  size_t C;
};

static const struct cfg cfgs[] = {
  { 800, 1 },  { 800, 2 },  { 800, 4 }, { 800, 8 }, { 800, 17 },
  { 800, 32 }, { 800, 64 }, { 64, 4 },  { 64, 17 },
};
#define N_CFG ((int)(sizeof cfgs / sizeof cfgs[0]))

/* Deterministic fill, so every run times the same numbers and a slow row
   cannot be a lucky input. */
static uint32_t bench_state = 2026u;

static float
bench_unit (void)
{
  bench_state = bench_state * 1664525u + 1013904223u;
  return (float)((int32_t)bench_state >> 8) / (float)(1 << 23);
}

int
main (void)
{
  jm_bench_t     _bench = { 0 };
  static double  t[N_CFG][ITERATIONS];
  char           name[64];
  float         *x_re[N_CFG], *x_im[N_CFG], *rows[N_CFG];
  float         *o_re[N_CFG], *o_im[N_CFG];
  volatile float sink = 0.0f;

  for (int c = 0; c < N_CFG; c++)
    {
      const size_t L = cfgs[c].L, C = cfgs[c].C;
      x_re[c] = malloc (L * sizeof **x_re + 1);
      x_im[c] = malloc (L * sizeof **x_im + 1);
      rows[c] = malloc (C * L * sizeof **rows + 1);
      o_re[c] = malloc (C * sizeof **o_re + 1);
      o_im[c] = malloc (C * sizeof **o_im + 1);
      if (!x_re[c] || !x_im[c] || !rows[c] || !o_re[c] || !o_im[c])
        return 1;
      for (size_t i = 0; i < L; i++)
        {
          x_re[c][i] = bench_unit ();
          x_im[c][i] = bench_unit ();
        }
      for (size_t i = 0; i < C * L; i++)
        rows[c][i] = bench_unit ();
    }

  printf ("=== dp_simd (dp_dot_rows_f32, %d calls per round) ===\n", REPS);
  printf ("%d rounds, min over rounds, per call\n\n", ITERATIONS);

  DP_BENCH_SETTLE (dp_dot_rows_f32 (x_re[0], x_im[0], rows[0], cfgs[0].C,
                                    cfgs[0].L, o_re[0], o_im[0]));

  /* Rounds outside, configurations inside. */
  for (int r = 0; r < ITERATIONS; r++)
    for (int c = 0; c < N_CFG; c++)
      {
        const size_t   L = cfgs[c].L, C = cfgs[c].C;
        const uint64_t t0 = jm_bench_now_ns ();
        for (int k = 0; k < REPS; k++)
          dp_dot_rows_f32 (x_re[c], x_im[c], rows[c], C, L, o_re[c], o_im[c]);
        const uint64_t t1 = jm_bench_now_ns ();
        t[c][r]           = jm_bench_elapsed_sec (t0, t1);
        sink += o_re[c][0] + o_im[c][C - 1];
      }

  for (int c = 0; c < N_CFG; c++)
    {
      (void)snprintf (name, sizeof name, "dot_rows[L=%zu,C=%zu]", cfgs[c].L,
                      cfgs[c].C);
      dp_bench_record (&_bench, name, t[c], ITERATIONS, REPS, "call");
    }

  printf ("\n  sink %g (keeps the calls observable)\n", (double)sink);

  for (int c = 0; c < N_CFG; c++)
    {
      free (x_re[c]);
      free (x_im[c]);
      free (rows[c]);
      free (o_re[c]);
      free (o_im[c]);
    }
  jm_bench_write_json (&_bench, "dp_simd");
  return 0;
}
