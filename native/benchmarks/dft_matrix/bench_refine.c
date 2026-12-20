/*
 * bench_refine -- cost of one refinement per route, for one section shape.
 *
 * Routes, on an Ly x Lx complex float section (row-major):
 *   mdft     dp_dft_matrix_execute: K x K direct DFT of the section, no pad.
 *   full2d   dp_fft2d_execute_cf32 on the zero-padded PY x PX grid
 *            (PY = 2 Ly, PX = 2 Lx): the coarse stage, every bin.
 *   colsub   the row FFTs over the padded grid, then the column transform on
 *            a K-column band only (the 17-column band of #3746 at K = 8).
 *
 * The matrix DFT's time does not depend on its spacing (the phasors are built
 * at create, not per call); the spacing sweep is run anyway so the table shows
 * that, rather than assuming it.
 *
 * Usage: bench_refine <Ly> <Lx> <build-label> [pad]
 * Output: CSV rows on stdout, one per (route, K, spacing).
 *
 * Not built by CMake and not run by CI: it is the source of the timings in
 * docs/guide/matrix-dft.md ("Choosing between the matrix DFT and the
 * FFT"), kept so they can be re-run. Build it against a built tree's libraries
 * by hand.
 */
#include "../jm_bench.h"
#include "doppler/dp_complex.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "doppler/dft_matrix/dft_matrix_core.h"
#include "doppler/fft/fft_core.h"
#include "doppler/fft2d/fft2d_core.h"

/* Monotonic clock in nanoseconds. */
static double
now_ns (void)
{
  return (double)jm_bench_now_ns ();
}

/*
 * Time STMT, leaving the best ns per call in OUT.  The call count doubles
 * until one batch lasts at least 20 ms, then the best of four more batches
 * is kept: the minimum rejects scheduler noise, which only ever adds time.
 */
#define TIME_NS(OUT_NS, STMT)                                                 \
  do                                                                          \
    {                                                                         \
      size_t it_ = 1;                                                         \
      double dt_ = 0.0;                                                       \
      for (;;)                                                                \
        {                                                                     \
          double t0_ = now_ns ();                                             \
          for (size_t i_ = 0; i_ < it_; i_++)                                 \
            {                                                                 \
              STMT;                                                           \
            }                                                                 \
          dt_ = now_ns () - t0_;                                              \
          if (dt_ >= 2e7)                                                     \
            break;                                                            \
          it_ *= 2;                                                           \
        }                                                                     \
      double best_ = dt_ / (double)it_;                                       \
      for (int r_ = 0; r_ < 4; r_++)                                          \
        {                                                                     \
          double t0_ = now_ns ();                                             \
          for (size_t i_ = 0; i_ < it_; i_++)                                 \
            {                                                                 \
              STMT;                                                           \
            }                                                                 \
          double d_ = (now_ns () - t0_) / (double)it_;                        \
          if (d_ < best_)                                                     \
            best_ = d_;                                                       \
        }                                                                     \
      (OUT_NS) = best_;                                                       \
    }                                                                         \
  while (0)

static void
die (const char *what)
{
  fprintf (stderr, "bench_refine: %s returned NULL\n", what);
  exit (2);
}

int
main (int argc, char **argv)
{
  if (argc != 4 && argc != 5)
    {
      fprintf (stderr, "usage: bench_refine <Ly> <Lx> <build-label> [pad]\n");
      return 2;
    }
  const size_t ly    = (size_t)strtoul (argv[1], NULL, 10);
  const size_t lx    = (size_t)strtoul (argv[2], NULL, 10);
  const char  *label = argv[3];
  /* pad: grid factor per axis. 2 is the coarse stage; 4 and 16 are the grids
   * whose bins sit at 1/4 and 1/16 of a coarse bin, i.e. the same fine bins
   * as the matrix DFT. */
  const size_t pad = argc == 5 ? (size_t)strtoul (argv[4], NULL, 10) : 2;
  const size_t py = pad * ly, px = pad * lx;
  /* 96 to 256: past the crossover, for the largest-block question. Accuracy
   * is not certified at these counts; these rows are timings only. */
  const size_t Ks[]
      = { 1,  2,  3,  4,   8,   9,   10,  12,  16,  24,  32,  48,  64,
          72, 80, 96, 112, 128, 144, 160, 176, 192, 208, 224, 240, 256 };
  const int    spacings[] = { 4, 16 }; /* fine spacing = 1/s of a coarse bin */
  const size_t nk         = sizeof Ks / sizeof Ks[0];

  /* Deterministic section: the values do not change the time, only the
     accuracy, which is certified separately. */
  float _Complex *in   = malloc (ly * lx * sizeof *in);
  float _Complex *grid = calloc (py * px, sizeof *grid);
  float _Complex *spec = malloc (py * px * sizeof *spec);
  float _Complex *out  = malloc (py * px * sizeof *out);
  if (!in || !grid || !spec || !out)
    return 2;
  for (size_t i = 0; i < ly * lx; i++)
    in[i] = (float)((i * 37) % 101) - 50.0f
            + I * ((float)((i * 53) % 97) - 48.0f);
  for (size_t r = 0; r < ly; r++)
    memcpy (grid + r * px, in + r * lx, lx * sizeof *in);

  printf ("build,Ly,Lx,route,K,spacing_div,ns_per_call,ns_per_refine_frac\n");

  /* Coarse stage: the whole padded grid, every bin. */
  dp_fft2d_state_t *f2 = dp_fft2d_create (py, px, -1, 1);
  if (!f2)
    die ("dp_fft2d_create");
  double t_full = 0.0;
  TIME_NS (t_full, dp_fft2d_execute_cf32 (f2, grid, py * px, out, py * px));
  dp_fft2d_destroy (f2);
  printf ("%s,%zu,%zu,full2d,0,%zu,%.1f,1.000000\n", label, ly, lx, pad,
          t_full);

  /* Row pass of the column-subset route: every padded row, once. */
  dp_fft_state_t *fr = dp_fft_create (px, -1, 1);
  dp_fft_state_t *fc = dp_fft_create (py, -1, 1);
  if (!fr || !fc)
    die ("dp_fft_create");
  double t_rows = 0.0;
  TIME_NS (t_rows,
           dp_fft_execute_many_cf32 (fr, grid, px, py, 1, (ptrdiff_t)px, NULL,
                                     spec, 1, (ptrdiff_t)px, py * px));

  for (size_t k = 0; k < nk; k++)
    {
      const size_t K = Ks[k];
      /* Band of K columns centred on the padded grid. */
      const size_t c0     = px / 2 - K / 2;
      double       t_cols = 0.0;
      TIME_NS (t_cols, dp_fft_execute_many_cf32 (fc, spec + c0, py, K,
                                                 (ptrdiff_t)px, 1, NULL, out,
                                                 1, (ptrdiff_t)py, K * py));
      double t_colsub = t_rows + t_cols;
      printf ("%s,%zu,%zu,colsub,%zu,%zu,%.1f,%.6f\n", label, ly, lx, K, pad,
              t_colsub, t_colsub / t_full);

      for (size_t s = 0; s < sizeof spacings / sizeof spacings[0]; s++)
        {
          const double           div  = (double)spacings[s];
          const double           df_r = 1.0 / (div * (double)ly);
          const double           df_c = 1.0 / (div * (double)lx);
          dp_dft_matrix_state_t *m    = dp_dft_matrix_create_flat (
              ly, lx, 0.0, df_r, K, 0.0, df_c, K, -1, 1);
          if (!m)
            die ("dp_dft_matrix_create_flat");
          double t_m = 0.0;
          TIME_NS (t_m,
                   dp_dft_matrix_execute (m, in, ly * lx, lx, out, K * K));
          dp_dft_matrix_destroy (m);
          printf ("%s,%zu,%zu,mdft,%zu,%d,%.1f,%.6f\n", label, ly, lx, K,
                  spacings[s], t_m, t_m / t_full);
        }
    }

  /* The 17-column band of #3746 (2K + 1 with K = 8), against which the
     matrix DFT's crossover is argued, timed as its own row. */
  {
    const size_t B      = 17;
    const size_t c0     = px / 2 - B / 2;
    double       t_cols = 0.0;
    TIME_NS (t_cols,
             dp_fft_execute_many_cf32 (fc, spec + c0, py, B, (ptrdiff_t)px, 1,
                                       NULL, out, 1, (ptrdiff_t)py, B * py));
    double t_colsub = t_rows + t_cols;
    printf ("%s,%zu,%zu,colsub17,%zu,%zu,%.1f,%.6f\n", label, ly, lx, B, pad,
            t_colsub, t_colsub / t_full);
  }

  dp_fft_destroy (fr);
  dp_fft_destroy (fc);
  free (in);
  free (grid);
  free (spec);
  free (out);
  return 0;
}
