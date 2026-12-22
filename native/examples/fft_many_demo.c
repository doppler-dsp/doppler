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
 * header states: each column's bins are within B(N) u sum|x w| of the exact
 * DFT of that column, weighted and zero-padded to N (u = 2^-24, the unit
 * roundoff of a float). N = 32 factors as 4 4 2, so B = 6 + 10 + 10 + 8
 * = 34. The exact DFT is taken in double, whose own error is 2^-29 of u.
 *
 * Build:
 *   make build
 *   ./build/native/examples/fft_many_demo
 */

#include <doppler/fft/fft_core.h>

#include "doppler/dp_complex.h"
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

  /* -- the contract: within B(N) u sum|x w| of the exact DFT -- */
  const double B     = 34; /* 6 + b(4) + b(4) + b(2), fft_core.h */
  double       worst = 0;
  for (int c = 0; c < COLS; c++)
    {
      double _Complex seq[ROWS];
      double l1 = 0;
      for (int r = 0; r < ROWS; r++)
        {
          seq[r] = (double _Complex)grid[r][PEAK - K + c]
                   * (double _Complex)derot[r];
          l1 += cabs (seq[r]);
        }
      for (int b = 0; b < N; b++)
        {
          double _Complex exact = 0;
          for (int r = 0; r < ROWS; r++)
            exact += seq[r] * cexp (-2.0 * M_PI * I * (double)(b * r % N) / N);
          double e
              = cabs ((double _Complex)surface[c][b] - exact) / (0x1p-24 * l1);
          worst = e > worst ? e : worst;
        }
    }
  dp_fft_destroy (plan);

  printf ("fft_many_demo: %d columns x %d bins, peak |X| = %.3f\n", COLS, N,
          (double)cabsf (surface[K][0]));
  printf ("  worst bin against the exact DFT: %.2f u sum|x w| (bound %.0f)\n",
          worst, B);
  return worst > B;
}
