/* bench_dft_matrix_core.c -- what the matrix DFT costs per call, for the two
 * things a caller does with it: retune, and execute.
 *
 * Seven rows. The first four are the phasor-generator budget the design
 * page allows:
 *
 *   retune[Ly=64,Lx=800]     one retune on the detector's band geometry
 *   retune[Ly=800,Lx=800]    the same on a square section, the fine-axis case
 *   execute[64x800,R=17,C=17]         a contiguous section, 17 x 17 bins
 *   execute[64x800,R=17,C=17,stride=1024]   the same as a window of a wider
 *                                           array, which the stride buys
 *
 * The other three hold the refinement guidance in docs/guide/matrix-dft.md
 * against regression: one 128 x 256 section at 8, 32 and 64 bins a side,
 * the counts the guide's choice turns on. fft's
 * many_refine_band17[128x256] is the 17-column FFT band at the same shape.
 *
 *   execute[128x256,R=8,C=8]
 *   execute[128x256,R=32,C=32]
 *   execute[128x256,R=64,C=64]
 *
 * Retune is the cost one candidate pays, so it is the row that decides between
 * phasor generators (decision 5c). The generator here is the per-sample
 * sincos path. The NCO candidate is not built yet, and decision 5c stays open
 * until it is.
 *
 * Rounds are the outside loop and configurations the inside loop, so no row
 * owns the clock's ramp. Each timed round makes REPS calls.
 */
#include "doppler/dft_matrix/dft_matrix_core.h"
#include "dp_bench.h"
#include "jm_bench.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define ITERATIONS 200
#define REPS_RETUNE 256
#define REPS_EXEC 64
/* The refinement rows cost up to about 0.2 ms a call, so fewer calls a
 * round keep the bench's wall time near a second. */
#define REPS_REFINE 16

/* The refinement rows' section and bin counts. */
#define REFINE_LY 128
#define REFINE_LX 256
static const size_t REFINE_K[] = { 8, 32, 64 };
#define N_REFINE (sizeof REFINE_K / sizeof REFINE_K[0])

/* Deterministic input, so every run times the same numbers. */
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
  jm_bench_t _bench = { 0 };
  char       name[96];
  enum
  {
    N_ROWS = 4 + 3
  };
  static double  t[N_ROWS][ITERATIONS];
  volatile float sink = 0.0f;

  /* The two geometries. Centres and spacings are arbitrary but fixed. */
  dp_dft_axis_t          rows = { 0.1, 0.0625, 17 };
  dp_dft_axis_t          cols = { 0.2, 0.125, 17 };
  dp_dft_matrix_state_t *band
      = dp_dft_matrix_create (64, 800, rows, cols, -1, 1);
  dp_dft_matrix_state_t *square
      = dp_dft_matrix_create (800, 800, rows, cols, -1, 1);
  if (!band || !square)
    return 1;

  /* Refinement: a section around a coarse peak, at the guide's counts. The
   * spacing is a quarter of the section's own bin; the time does not
   * depend on it. */
  dp_dft_matrix_state_t *refine[N_REFINE];
  for (size_t k = 0; k < N_REFINE; k++)
    {
      const size_t        K  = REFINE_K[k];
      const dp_dft_axis_t ry = { 0.1, 1.0 / (4.0 * REFINE_LY), K };
      const dp_dft_axis_t rx = { 0.2, 1.0 / (4.0 * REFINE_LX), K };
      refine[k] = dp_dft_matrix_create (REFINE_LY, REFINE_LX, ry, rx, -1, 1);
      if (!refine[k])
        return 1;
    }

  const size_t    wide = 1024;
  float _Complex *in   = malloc (64 * wide * sizeof *in);
  float _Complex *out  = malloc (64 * 64 * sizeof *out);
  if (!in || !out)
    return 1;
  /* Real then imaginary, one draw per statement: as one expression the
     order was the compiler's, so the input differed between compilers
     (#3838, double_draws() in scripts/check_tests_ssot.py). */
  for (size_t i = 0; i < 64 * wide; i++)
    {
      const float re = bench_unit ();
      const float im = bench_unit ();
      in[i]          = re + I * im;
    }

  printf ("=== dft_matrix (retune and execute, per call) ===\n");
  printf ("%d rounds, min over rounds\n\n", ITERATIONS);

  DP_BENCH_SETTLE (dp_dft_matrix_retune (band, 0.11, 0.21));
  DP_BENCH_SETTLE (
      dp_dft_matrix_execute (band, in, 64 * wide, 800, out, 17 * 17));

  /* Rounds outside, rows inside. The row order is fixed. */
  for (int r = 0; r < ITERATIONS; r++)
    {
      uint64_t t0 = jm_bench_now_ns ();
      for (int k = 0; k < REPS_RETUNE; k++)
        dp_dft_matrix_retune (band, 0.1 + 1e-6 * k, 0.2);
      uint64_t t1 = jm_bench_now_ns ();
      t[0][r]     = jm_bench_elapsed_sec (t0, t1);

      t0 = jm_bench_now_ns ();
      for (int k = 0; k < REPS_RETUNE; k++)
        dp_dft_matrix_retune (square, 0.1 + 1e-6 * k, 0.2);
      t1      = jm_bench_now_ns ();
      t[1][r] = jm_bench_elapsed_sec (t0, t1);

      t0 = jm_bench_now_ns ();
      for (int k = 0; k < REPS_EXEC; k++)
        sink += crealf (out[0])
                + (float)dp_dft_matrix_execute (band, in, 64 * 800, 800, out,
                                                17 * 17);
      t1      = jm_bench_now_ns ();
      t[2][r] = jm_bench_elapsed_sec (t0, t1);

      t0 = jm_bench_now_ns ();
      for (int k = 0; k < REPS_EXEC; k++)
        sink += crealf (out[0])
                + (float)dp_dft_matrix_execute (band, in, 64 * wide, wide, out,
                                                17 * 17);
      t1      = jm_bench_now_ns ();
      t[3][r] = jm_bench_elapsed_sec (t0, t1);

      /* The refinement section is the first 128 x 256 of the input. */
      for (size_t k = 0; k < N_REFINE; k++)
        {
          const size_t nout = REFINE_K[k] * REFINE_K[k];
          t0                = jm_bench_now_ns ();
          for (int j = 0; j < REPS_REFINE; j++)
            sink += crealf (out[0])
                    + (float)dp_dft_matrix_execute (refine[k], in,
                                                    REFINE_LY * REFINE_LX,
                                                    REFINE_LX, out, nout);
          t1          = jm_bench_now_ns ();
          t[4 + k][r] = jm_bench_elapsed_sec (t0, t1);
        }
    }

  (void)snprintf (name, sizeof name, "retune[Ly=64,Lx=800]");
  dp_bench_record (&_bench, name, t[0], ITERATIONS, REPS_RETUNE, "call");
  (void)snprintf (name, sizeof name, "retune[Ly=800,Lx=800]");
  dp_bench_record (&_bench, name, t[1], ITERATIONS, REPS_RETUNE, "call");
  (void)snprintf (name, sizeof name, "execute[64x800,R=17,C=17]");
  dp_bench_record (&_bench, name, t[2], ITERATIONS, REPS_EXEC, "call");
  (void)snprintf (name, sizeof name, "execute[64x800,R=17,C=17,stride=1024]");
  dp_bench_record (&_bench, name, t[3], ITERATIONS, REPS_EXEC, "call");
  for (size_t k = 0; k < N_REFINE; k++)
    {
      (void)snprintf (name, sizeof name, "execute[%dx%d,R=%zu,C=%zu]",
                      REFINE_LY, REFINE_LX, REFINE_K[k], REFINE_K[k]);
      dp_bench_record (&_bench, name, t[4 + k], ITERATIONS, REPS_REFINE,
                       "call");
    }

  printf ("\n  sink %g (keeps the calls observable)\n", (double)sink);
  free (in);
  free (out);
  dp_dft_matrix_destroy (band);
  dp_dft_matrix_destroy (square);
  for (size_t k = 0; k < N_REFINE; k++)
    dp_dft_matrix_destroy (refine[k]);
  jm_bench_write_json (&_bench, "dft_matrix");
  return 0;
}
