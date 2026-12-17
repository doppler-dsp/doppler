/* bench_fft2d_core.c -- a 2-D transform is not priced by its bin count.
 *
 * `dp_fft2d_create(ny, nx, ...)` takes two dimensions and the caller usually
 * has some freedom in how to split a given number of bins between them --
 * a range-Doppler map, an ambiguity surface and a spectrogram are all
 * "ny by nx" for a product the application fixes and a shape it does not.
 * Nothing in the signature says the shape matters.
 *
 * It does, because a separable 2-D FFT is a pass of `ny` row transforms
 * followed by a pass of `nx` column transforms, and only one of those
 * passes walks memory contiguously. The column pass strides by `nx`
 * complex samples per element, so a tall, narrow array and a short, wide
 * one of the SAME bin count meet the cache very differently. Four shapes
 * at a constant 65536 bins -- 64x1024, 256x256, 1024x64 and the extreme
 * 16x4096 -- turn that into a number, and the row to compare them against
 * is the square one.
 *
 * The second axis is the same format question `bench_fft_core.c` asks, cut
 * down to the two faces this component offers: cf64 against cf32, and the
 * in-place cf32 that exists to save a buffer rather than time.
 *
 * A caller who reads this and picks the cheap shape has done real work; a
 * caller whose shape is fixed by the physics at least knows what it costs.
 */
#include "doppler/dp_complex.h"
#include "doppler/fft/fft_core.h"
#include "doppler/fft2d/fft2d_core.h"
#include "dp_bench.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define ITERATIONS 60
#define BINS 65536
#define N_SHAPE 4
#define FFT_FORWARD (-1)

/* Constant bin count, four aspect ratios. The square one is the baseline
   the others are read against. */
static const size_t shape_ny[N_SHAPE] = { 16, 64, 256, 1024 };
static const size_t shape_nx[N_SHAPE] = { 4096, 1024, 256, 64 };
#define SQUARE_IDX 2

enum
{
  CFG_CF32,
  CFG_CF64,
  CFG_INPLACE,
  N_KIND
};

static const char *kind_name[N_KIND] = { "cf32", "cf64", "inplace_cf32" };

#define N_CFG (N_SHAPE * N_KIND)

/* Today's 2-D path against the separable one: the rows by one
   dp_fft_execute_many call, then the columns by another, through an
   ny*nx scratch (execute_many's output may not overlap its input).
   That is what an nthreads=1 FFT2D built on execute_many would run, so
   these rows decide whether it may replace today's path (#3746 item 6).
   The shapes: square, the refinement's Stage-2 grid 128 x 1024 and its
   unpadded 64 x 800, tall and wide, one dimension awkward (90 x 1024,
   where today's pffft path needs both), both awkward (90 x 2046 and
   2046 x 90).  Every shape and variant interleaves round by round, as
   above.  An in-place separable call is the same two calls, so the
   in-place rows are today's path only. */
static const size_t sep_ny[]
    = { 512, 1024, 128, 64, 1024, 4096, 128, 90, 90, 2046 };
static const size_t sep_nx[]
    = { 512, 1024, 1024, 800, 128, 128, 4096, 1024, 2046, 90 };
#define N_SEP (sizeof sep_ny / sizeof *sep_ny)
#define SEP_IT 30
enum
{
  SEP_2D_CF32,
  SEP_2D_CF32_INV,
  SEP_2D_CF64,
  SEP_2D_INPLACE,
  SEP_MANY_CF32,
  SEP_MANY_CF32_INV,
  SEP_MANY_CF64,
  N_SEP_KIND
};
static const char *sep_name[N_SEP_KIND]
    = { "execute_cf32",   "execute_cf32_inverse",
        "execute_cf64",   "execute_inplace_cf32",
        "separable_cf32", "separable_cf32_inverse",
        "separable_cf64" };

static void
bench_separable (jm_bench_t *b)
{
  static double t[N_SEP][N_SEP_KIND][SEP_IT];
  char          name[96];
  size_t        most = 0;
  for (size_t s = 0; s < N_SEP; s++)
    if (sep_ny[s] * sep_nx[s] > most)
      most = sep_ny[s] * sep_nx[s];
  float _Complex  *x32 = malloc (most * sizeof *x32);
  float _Complex  *y32 = malloc (most * sizeof *y32);
  float _Complex  *w32 = malloc (most * sizeof *w32);
  double _Complex *x64 = malloc (most * sizeof *x64);
  double _Complex *y64 = malloc (most * sizeof *y64);
  double _Complex *w64 = malloc (most * sizeof *w64);
  if (!x32 || !y32 || !w32 || !x64 || !y64 || !w64)
    exit (1);
  for (size_t i = 0; i < most; i++)
    {
      x64[i] = cos (0.031 * (double)i) + I * sin (0.017 * (double)i);
      x32[i] = (float _Complex)x64[i];
    }
  dp_fft2d_state_t *pf[N_SEP], *pi[N_SEP];
  dp_fft_state_t   *rf[N_SEP], *cf[N_SEP], *ri[N_SEP], *ci[N_SEP];
  for (size_t s = 0; s < N_SEP; s++)
    {
      pf[s] = dp_fft2d_create (sep_ny[s], sep_nx[s], FFT_FORWARD, 1);
      pi[s] = dp_fft2d_create (sep_ny[s], sep_nx[s], -FFT_FORWARD, 1);
      rf[s] = dp_fft_create (sep_nx[s], FFT_FORWARD, 1);
      cf[s] = dp_fft_create (sep_ny[s], FFT_FORWARD, 1);
      ri[s] = dp_fft_create (sep_nx[s], -FFT_FORWARD, 1);
      ci[s] = dp_fft_create (sep_ny[s], -FFT_FORWARD, 1);
      if (!pf[s] || !pi[s] || !rf[s] || !cf[s] || !ri[s] || !ci[s])
        exit (1);
    }
  for (int r = 0; r < SEP_IT; r++)
    for (size_t s = 0; s < N_SEP; s++)
      for (int k = 0; k < N_SEP_KIND; k++)
        {
          const size_t    ny = sep_ny[s], nx = sep_nx[s], n = ny * nx;
          const ptrdiff_t X  = (ptrdiff_t)nx;
          uint64_t        t0 = jm_bench_now_ns ();
          switch (k)
            {
            case SEP_2D_CF32:
              dp_fft2d_execute_cf32 (pf[s], x32, n, y32, n);
              break;
            case SEP_2D_CF32_INV:
              dp_fft2d_execute_cf32 (pi[s], x32, n, y32, n);
              break;
            case SEP_2D_CF64:
              dp_fft2d_execute_cf64 (pf[s], x64, n, y64, n);
              break;
            case SEP_2D_INPLACE:
              dp_fft2d_execute_inplace_cf32 (pf[s], x32, n, y32, n);
              break;
            case SEP_MANY_CF32:
            case SEP_MANY_CF32_INV:
              {
                dp_fft_state_t *fr = k == SEP_MANY_CF32 ? rf[s] : ri[s];
                dp_fft_state_t *fc = k == SEP_MANY_CF32 ? cf[s] : ci[s];
                dp_fft_execute_many_cf32 (fr, x32, nx, ny, 1, X, NULL, w32, 1,
                                          X, n);
                dp_fft_execute_many_cf32 (fc, w32, ny, nx, X, 1, NULL, y32, X,
                                          1, n);
              }
              break;
            case SEP_MANY_CF64:
              dp_fft_execute_many_cf64 (rf[s], x64, nx, ny, 1, X, NULL, w64, 1,
                                        X, n);
              dp_fft_execute_many_cf64 (cf[s], w64, ny, nx, X, 1, NULL, y64, X,
                                        1, n);
              break;
            default:
              break;
            }
          t[s][k][r] = jm_bench_elapsed_sec (t0, jm_bench_now_ns ());
        }
  printf ("\n  today's fft2d against the separable path (ns/bin; ratio > 1"
          " means separable is faster):\n"
          "    %-10s %8s %8s %6s %8s %8s %6s %8s %8s %6s %8s\n",
          "ny x nx", "cf32", "sep", "x", "inv", "sep", "x", "cf64", "sep", "x",
          "inplace");
  for (size_t s = 0; s < N_SEP; s++)
    {
      const size_t n = sep_ny[s] * sep_nx[s];
      double       ns[N_SEP_KIND];
      for (int k = 0; k < N_SEP_KIND; k++)
        {
          (void)snprintf (name, sizeof name, "%s[%zux%zu]", sep_name[k],
                          sep_ny[s], sep_nx[s]);
          dp_bench_record (b, name, t[s][k], SEP_IT, n, "bin");
          ns[k] = dp_bench_min (t[s][k], SEP_IT) / (double)n * 1e9;
        }
      (void)snprintf (name, sizeof name, "%zux%zu", sep_ny[s], sep_nx[s]);
      printf ("    %-10s %8.3f %8.3f %6.3f %8.3f %8.3f %6.3f %8.3f %8.3f "
              "%6.3f %8.3f\n",
              name, ns[SEP_2D_CF32], ns[SEP_MANY_CF32],
              ns[SEP_2D_CF32] / ns[SEP_MANY_CF32], ns[SEP_2D_CF32_INV],
              ns[SEP_MANY_CF32_INV],
              ns[SEP_2D_CF32_INV] / ns[SEP_MANY_CF32_INV], ns[SEP_2D_CF64],
              ns[SEP_MANY_CF64], ns[SEP_2D_CF64] / ns[SEP_MANY_CF64],
              ns[SEP_2D_INPLACE]);
    }
  for (size_t s = 0; s < N_SEP; s++)
    {
      dp_fft2d_destroy (pf[s]);
      dp_fft2d_destroy (pi[s]);
      dp_fft_destroy (rf[s]);
      dp_fft_destroy (cf[s]);
      dp_fft_destroy (ri[s]);
      dp_fft_destroy (ci[s]);
    }
  free (x32);
  free (y32);
  free (w32);
  free (x64);
  free (y64);
  free (w64);
}

int
main (void)
{
  jm_bench_t        _bench = { 0 };
  uint64_t          t0, t1;
  static double     t[N_CFG][ITERATIONS];
  dp_fft2d_state_t *plan[N_SHAPE] = { 0 };
  float _Complex   *in32 = NULL, *out32 = NULL;
  double _Complex  *in64 = NULL, *out64 = NULL;
  char              name[64];

  in32  = malloc (BINS * sizeof *in32);
  out32 = malloc (BINS * sizeof *out32);
  in64  = malloc (BINS * sizeof *in64);
  out64 = malloc (BINS * sizeof *out64);
  if (!in32 || !out32 || !in64 || !out64)
    return 1;

  for (size_t i = 0; i < BINS; i++)
    {
      const double re = cos (0.031 * (double)i);
      const double im = sin (0.017 * (double)i);
      in32[i]         = (float _Complex) (re + im * I);
      in64[i]         = re + im * I;
    }

  for (int s = 0; s < N_SHAPE; s++)
    {
      plan[s] = dp_fft2d_create (shape_ny[s], shape_nx[s], FFT_FORWARD, 1);
      if (!plan[s])
        return 1;
    }

  printf ("=== fft2d (forward, single-threaded, %d bins throughout) ===\n",
          BINS);
  printf ("%d rounds, min over rounds\n\n", ITERATIONS);

  DP_BENCH_SETTLE (
      dp_fft2d_execute_cf32 (plan[SQUARE_IDX], in32, BINS, out32, BINS));

  /* Rounds outside, (shape, format) inside. The whole point of the file is
     that four shapes of one bin count differ, so the four must be measured
     against each other rather than one after the other. */
  for (int r = 0; r < ITERATIONS; r++)
    for (int s = 0; s < N_SHAPE; s++)
      for (int k = 0; k < N_KIND; k++)
        {
          t0 = jm_bench_now_ns ();
          switch (k)
            {
            case CFG_CF32:
              dp_fft2d_execute_cf32 (plan[s], in32, BINS, out32, BINS);
              break;
            case CFG_CF64:
              dp_fft2d_execute_cf64 (plan[s], in64, BINS, out64, BINS);
              break;
            case CFG_INPLACE:
              dp_fft2d_execute_inplace_cf32 (plan[s], in32, BINS, out32, BINS);
              break;
            default:
              break;
            }
          t1                   = jm_bench_now_ns ();
          t[s * N_KIND + k][r] = jm_bench_elapsed_sec (t0, t1);
        }

  for (int s = 0; s < N_SHAPE; s++)
    for (int k = 0; k < N_KIND; k++)
      {
        (void)snprintf (name, sizeof name, "execute_%s[%zux%zu]", kind_name[k],
                        shape_ny[s], shape_nx[s]);
        dp_bench_record (&_bench, name, t[s * N_KIND + k], ITERATIONS, BINS,
                         "bin");
      }

  printf ("\n  shape cost at a constant %d bins (%zux%zu = 1.00x):\n", BINS,
          shape_ny[SQUARE_IDX], shape_nx[SQUARE_IDX]);
  for (int s = 0; s < N_SHAPE; s++)
    printf ("    %4zu x %-5zu  %.2fx   %6.3f ns/bin\n", shape_ny[s],
            shape_nx[s],
            dp_bench_min (t[s * N_KIND + CFG_CF32], ITERATIONS)
                / dp_bench_min (t[SQUARE_IDX * N_KIND + CFG_CF32], ITERATIONS),
            dp_bench_min (t[s * N_KIND + CFG_CF32], ITERATIONS) / (double)BINS
                * 1e9);
  printf ("  Same bin count, same arithmetic, one strided pass. Whatever\n"
          "  spread is here is the memory system answering, which is why\n"
          "  a caller free to choose the split should choose it here and\n"
          "  not from the bin count. Check whether the spread is SYMMETRIC\n"
          "  in the two elongations: if tall and wide cost the same, the\n"
          "  penalty is not the column stride on its own -- it is how well\n"
          "  either pass blocks when the other dimension is small.\n");

  bench_separable (&_bench);

  for (int s = 0; s < N_SHAPE; s++)
    dp_fft2d_destroy (plan[s]);
  free (in32);
  free (out32);
  free (in64);
  free (out64);
  jm_bench_write_json (&_bench, "fft2d");
  return 0;
}
