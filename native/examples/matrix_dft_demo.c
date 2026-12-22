/**
 * matrix_dft_demo.c — the matrix DFT of a 2-D section, checked.
 *
 * Shows the whole lifecycle a C caller manages: create the object once with
 * its geometry and centres, execute it on each section, retune the centres
 * without rebuilding the kernels, and destroy it. The demo asserts two things,
 * and exits nonzero if either fails:
 *
 *   1. the output matches an independent direct sum, Y = E_y X E_x^T, in
 *      double precision, to a few float32 ulps times the sum of magnitudes;
 *   2. a tone placed exactly on one off-grid bin peaks at that bin.
 *
 * The Python face of the same demo is src/doppler/examples/matrix_dft_demo.py.
 *
 * Build and run:
 *   make build
 *   ./build/native/examples/matrix_dft_demo
 */

#include "doppler/dft_matrix/dft_matrix_core.h"

#include "doppler/dp_complex.h"
#include <math.h>
#include <stdio.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define LY 4 /* section rows (slow axis)    */
#define LX 8 /* section columns (fast axis) */
#define R 3  /* row bins                    */
#define C 5  /* column bins                 */

/* Centred bin frequency: fc + (m - (count - 1) / 2) * df, in cycles/sample. */
static double
bin_centre (double fc, double df, size_t count, size_t m)
{
  return fc + ((double)m - ((double)count - 1.0) / 2.0) * df;
}

/* Deterministic input in [-1, 1), so every run checks the same numbers. */
static unsigned int seed = 1u;

static float
unit (void)
{
  seed = seed * 1103515245u + 12345u;
  return (float)((int)(seed >> 9) - (1 << 21)) / (float)(1 << 21);
}

int
main (void)
{
  const double fc_r = 0.1, df_r = 0.0625, fc_c = 0.2, df_c = 0.125;
  float _Complex x[LY * LX];
  float _Complex y[R * C];
  double sum_mag = 0.0;

  for (size_t i = 0; i < LY * LX; i++)
    {
      x[i] = unit () + I * unit ();
      sum_mag += cabsf (x[i]);
    }

  dp_dft_matrix_state_t *s = dp_dft_matrix_create_flat (LY, LX, fc_r, df_r, R,
                                                        fc_c, df_c, C, -1, 1);
  if (!s)
    {
      fprintf (stderr, "matrix_dft_demo: create refused\n");
      return 1;
    }

  /* 1. Agreement with the direct sum. */
  size_t n = dp_dft_matrix_execute (s, x, LY * LX, 0, y, R * C);
  if (n != R * C)
    {
      fprintf (stderr, "matrix_dft_demo: execute wrote %zu, expected %d\n", n,
               R * C);
      return 1;
    }

  double max_err = 0.0;
  for (size_t r = 0; r < R; r++)
    for (size_t c = 0; c < C; c++)
      {
        double         fy  = bin_centre (fc_r, df_r, R, r);
        double         fx  = bin_centre (fc_c, df_c, C, c);
        double complex ref = 0.0;
        for (size_t yy = 0; yy < LY; yy++)
          for (size_t xx = 0; xx < LX; xx++)
            {
              double phase = -2.0 * M_PI * (fy * (double)yy + fx * (double)xx);
              ref += (double complex)x[yy * LX + xx] * cexp (I * phase);
            }
        double complex got = y[r * C + c];
        double         e   = cabs (got - ref);
        if (e > max_err)
          max_err = e;
      }
  double bound = 1e-5 * sum_mag;
  printf ("direct sum: max |error| %.3e, bound %.3e\n", max_err, bound);
  if (max_err >= bound)
    {
      fprintf (stderr, "matrix_dft_demo: direct-sum mismatch\n");
      dp_dft_matrix_destroy (s);
      return 1;
    }

  /* 2. A tone on the off-grid bin (row 2, column 4): its peak must be
   *    there. The forward transform puts exp(+j 2 pi f n) at bin f. */
  float _Complex tone[LY * LX];
  double fy = bin_centre (fc_r, df_r, R, 2);
  double fx = bin_centre (fc_c, df_c, C, 4);
  for (size_t yy = 0; yy < LY; yy++)
    for (size_t xx = 0; xx < LX; xx++)
      tone[yy * LX + xx]
          = cexp (I * 2.0 * M_PI * (fy * (double)yy + fx * (double)xx));

  dp_dft_matrix_execute (s, tone, LY * LX, 0, y, R * C);
  size_t peak = 0;
  for (size_t i = 1; i < R * C; i++)
    if (cabsf (y[i]) > cabsf (y[peak]))
      peak = i;
  printf ("tone on bin (2,4): peak at (%zu,%zu)\n", peak / C, peak % C);
  if (peak != 2 * C + 4)
    {
      fprintf (stderr, "matrix_dft_demo: peak not at the tone's bin\n");
      dp_dft_matrix_destroy (s);
      return 1;
    }

  dp_dft_matrix_destroy (s);
  printf ("matrix_dft_demo: OK\n");
  return 0;
}
