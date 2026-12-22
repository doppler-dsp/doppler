/**
 * matrix_dft_refine_demo.c -- coarse detection by FFT, then refinement by the
 * matrix DFT, checked.
 *
 * The C twin of src/doppler/examples/matrix_dft_refine_demo.py. A tone sits at
 * an off-grid frequency on a 64 x 64 section. The coarse stage is a
 * zero-padded 2-D FFT, which finds the peak bin to within one of its own bins.
 * The refine stage is a 9 x 9 matrix DFT centred on that bin, at a spacing
 * eight times finer than the section's grid. The demo exits nonzero if the
 * refined peak is further than half a refine bin from the true frequency.
 *
 * Build and run:
 *   make build
 *   ./build/native/examples/matrix_dft_refine_demo
 */

#include "doppler/dft_matrix/dft_matrix_core.h"
#include "doppler/fft2d/fft2d_core.h"

#include "doppler/dp_complex.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define LY 64
#define LX 64
#define PAD 2
#define F_R 0.1234
#define F_C (-0.2371)
#define REFINE_COUNT 9
#define REFINE_DF (1.0 / (8.0 * LY))

/* Section exp(2 pi i (F_R r + F_C c)), row-major. */
static void
tone (float _Complex *out)
{
  for (size_t r = 0; r < LY; r++)
    for (size_t c = 0; c < LX; c++)
      {
        const double ph = 2.0 * 3.14159265358979323846
                          * (F_R * (double)r + F_C * (double)c);
        out[r * LX + c] = (float)cos (ph) + I * (float)sin (ph);
      }
}

/* FFT bin k of an n-point grid, as cycles per sample in (-0.5, 0.5]. */
static double
wrapped (size_t k, size_t n)
{
  const long kk = k <= n / 2 ? (long)k : (long)k - (long)n;
  return (double)kk / (double)n;
}

int
main (void)
{
  const size_t    ny = PAD * LY, nx = PAD * LX;
  float _Complex *in   = malloc (LY * LX * sizeof *in);
  float _Complex *grid = calloc (ny * nx, sizeof *grid);
  float _Complex *spec = malloc (ny * nx * sizeof *spec);
  float _Complex *bins = malloc (REFINE_COUNT * REFINE_COUNT * sizeof *bins);
  if (!in || !grid || !spec || !bins)
    return 2;

  tone (in);
  for (size_t r = 0; r < LY; r++)
    for (size_t c = 0; c < LX; c++)
      grid[r * nx + c] = in[r * LX + c];

  /* Coarse: transform the padded grid and take the peak bin. */
  dp_fft2d_state_t *f = dp_fft2d_create (ny, nx, -1, 1);
  if (!f || dp_fft2d_execute_cf32 (f, grid, ny * nx, spec, ny * nx) != ny * nx)
    return 2;
  size_t peak = 0;
  for (size_t i = 1; i < ny * nx; i++)
    if (cabsf (spec[i]) > cabsf (spec[peak]))
      peak = i;
  const double coarse_r = wrapped (peak / nx, ny);
  const double coarse_c = wrapped (peak % nx, nx);
  dp_fft2d_destroy (f);

  /* Refine: REFINE_COUNT bins per axis around the coarse peak. */
  const dp_dft_axis_t    ar = { coarse_r, REFINE_DF, REFINE_COUNT };
  const dp_dft_axis_t    ac = { coarse_c, REFINE_DF, REFINE_COUNT };
  dp_dft_matrix_state_t *m  = dp_dft_matrix_create (LY, LX, ar, ac, -1, 1);
  if (!m)
    return 2;
  if (dp_dft_matrix_execute (m, in, LY * LX, LX, bins,
                             REFINE_COUNT * REFINE_COUNT)
      != REFINE_COUNT * REFINE_COUNT)
    return 2;
  size_t best = 0;
  for (size_t i = 1; i < REFINE_COUNT * REFINE_COUNT; i++)
    if (cabsf (bins[i]) > cabsf (bins[best]))
      best = i;
  const double pr        = (double)(best / REFINE_COUNT);
  const double pc        = (double)(best % REFINE_COUNT);
  const double half      = (REFINE_COUNT - 1) / 2.0;
  const double refined_r = coarse_r + (pr - half) * REFINE_DF;
  const double refined_c = coarse_c + (pc - half) * REFINE_DF;
  dp_dft_matrix_destroy (m);

  const double err_r = fabs (refined_r - F_R);
  const double err_c = fabs (refined_c - F_C);
  printf ("coarse peak   (%+.5f, %+.5f)  true (%+.5f, %+.5f)\n", coarse_r,
          coarse_c, F_R, F_C);
  printf ("refined peak  (%+.5f, %+.5f)  error (%.2e, %.2e) <= %.2e\n",
          refined_r, refined_c, err_r, err_c, REFINE_DF / 2);

  free (in);
  free (grid);
  free (spec);
  free (bins);
  if (err_r > REFINE_DF / 2 + 1e-9 || err_c > REFINE_DF / 2 + 1e-9)
    {
      fprintf (stderr, "matrix_dft_refine_demo: refined peak outside a bin\n");
      return 1;
    }
  printf ("matrix_dft_refine_demo: OK\n");
  return 0;
}
