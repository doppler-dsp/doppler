/**
 * fft_many_demo.c -- many 1-D FFTs along one axis of a 2-D array.
 *
 * A capture framed as ROWS chirps of SAMPLES each (row-major) is
 * transformed down a narrow band of its columns, each column zero-padded
 * to N and weighted by a Doppler-rate de-rotation, in one call:
 *
 *   dp_fft_execute_many_cf32 (plan, in, len, count,
 *                             in_stride, in_dist,   // walk a column
 *                             w, out,
 *                             out_stride, out_dist, // where bins go
 *                             max_out);
 *
 * Strides are in elements. A column of a row-major grid has in_stride =
 * SAMPLES (the next sample in time is one row down) and in_dist = 1 (the
 * next column is one element over). The demo then checks the contract the
 * header states: each column's bins are within 4 u sum|x w| of
 * dp_fft_execute_cf32 on that column, weighted and zero-padded to N
 * (u = 2^-24, the unit roundoff of a float).
 *
 * Build:
 *   make build
 *   ./build/native/examples/fft_many_demo
 */

#include <doppler/fft/fft_core.h>

#include <complex.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>

#define ROWS 24    /* slow time: one row per chirp */
#define SAMPLES 64 /* fast time */
#define N 32       /* the slow-time FFT, zero-padded past ROWS */
#define PEAK 20    /* the coarse peak's column */
#define K 3        /* refine PEAK +- K */
#define COLS (2 * K + 1)

int
main (void)
{
  static float _Complex grid[ROWS][SAMPLES];
  static float _Complex surface[COLS][N]; /* one row of bins a column */
  float _Complex derot[ROWS];
  uint32_t st = 1u;

  for (int r = 0; r < ROWS; r++)
    for (int s = 0; s < SAMPLES; s++)
      {
        st         = st * 1664525u + 1013904223u; /* any stimulus will do */
        grid[r][s] = (float)(st >> 8 & 0xff) / 128.0f - 1.0f
                     + I * ((float)(st >> 16 & 0xff) / 128.0f - 1.0f);
      }
  const float rate = 0.002f;
  for (int r = 0; r < ROWS; r++)
    derot[r] = cexpf (-I * (float)M_PI * rate * (float)(r * r));

  /* -- the one call: COLS columns, each ROWS long, padded to N -- */
  dp_fft_state_t *plan = dp_fft_create (N, -1, 1);
  if (!plan)
    return 1;
  size_t got = dp_fft_execute_many_cf32 (
      plan, &grid[0][PEAK - K], ROWS, COLS, /* in, len, count */
      SAMPLES, 1,                           /* in_stride, in_dist */
      derot, &surface[0][0], 1, N,          /* w, out, strides */
      (size_t)COLS * N);
  if (got != (size_t)COLS * N)
    {
      fprintf (stderr, "execute_many refused: %zu\n", got);
      return 1;
    }

  /* -- the contract: within 4 u sum|x w| of one transform a column -- */
  double worst = 0;
  for (int c = 0; c < COLS; c++)
    {
      float _Complex seq[N] = { 0 }, bins[N];
      double l1             = 0;
      for (int r = 0; r < ROWS; r++)
        {
          seq[r] = grid[r][PEAK - K + c] * derot[r];
          l1 += cabs ((double _Complex)grid[r][PEAK - K + c]
                      * (double _Complex)derot[r]);
        }
      dp_fft_execute_cf32 (plan, seq, N, bins, N);
      for (int b = 0; b < N; b++)
        {
          double e = cabs ((double _Complex)bins[b]
                           - (double _Complex)surface[c][b])
                     / (0x1p-24 * l1);
          worst    = e > worst ? e : worst;
        }
    }
  dp_fft_destroy (plan);

  printf ("fft_many_demo: %d columns x %d bins, peak |X| = %.3f\n", COLS, N,
          (double)cabsf (surface[K][0]));
  printf ("  worst bin against one transform a column: %.2f u sum|x w| "
          "(bound 4)\n",
          worst);
  return worst > 4.0;
}
