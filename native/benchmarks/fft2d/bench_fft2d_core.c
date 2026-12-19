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

/* FFT2D over the shapes that decided it is the rows then the columns
   (#3746 item 6, docs/design/fft-many-simd.md): square, the refinement's
   Stage-2 grid 128 x 1024 and its unpadded 64 x 800, tall and wide, one
   dimension awkward (90 x 1024) and both (90 x 2046 and 2046 x 90).  An
   awkward length takes the float lanes on its own axis, so these rows
   move with them.  Every shape and variant interleaves round by round, as
   above. */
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
  N_SEP_KIND
};
static const char *sep_name[N_SEP_KIND]
    = { "execute_cf32", "execute_cf32_inverse", "execute_cf64",
        "execute_inplace_cf32" };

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
  double _Complex *x64 = malloc (most * sizeof *x64);
  double _Complex *y64 = malloc (most * sizeof *y64);
  if (!x32 || !y32 || !x64 || !y64)
    exit (1);
  for (size_t i = 0; i < most; i++)
    {
      x64[i] = cos (0.031 * (double)i) + I * sin (0.017 * (double)i);
      x32[i] = (float _Complex)x64[i];
    }
  dp_fft2d_state_t *pf[N_SEP], *pi[N_SEP];
  for (size_t s = 0; s < N_SEP; s++)
    {
      pf[s] = dp_fft2d_create (sep_ny[s], sep_nx[s], FFT_FORWARD, 1);
      pi[s] = dp_fft2d_create (sep_ny[s], sep_nx[s], -FFT_FORWARD, 1);
      if (!pf[s] || !pi[s])
        exit (1);
    }
  for (int r = 0; r < SEP_IT; r++)
    for (size_t s = 0; s < N_SEP; s++)
      for (int k = 0; k < N_SEP_KIND; k++)
        {
          const size_t n  = sep_ny[s] * sep_nx[s];
          uint64_t     t0 = jm_bench_now_ns ();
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
            default:
              dp_fft2d_execute_inplace_cf32 (pf[s], x32, n, y32, n);
              break;
            }
          t[s][k][r] = jm_bench_elapsed_sec (t0, jm_bench_now_ns ());
        }
  for (size_t s = 0; s < N_SEP; s++)
    for (int k = 0; k < N_SEP_KIND; k++)
      {
        (void)snprintf (name, sizeof name, "%s[%zux%zu]", sep_name[k],
                        sep_ny[s], sep_nx[s]);
        dp_bench_record (b, name, t[s][k], SEP_IT, sep_ny[s] * sep_nx[s],
                         "bin");
      }
  for (size_t s = 0; s < N_SEP; s++)
    {
      dp_fft2d_destroy (pf[s]);
      dp_fft2d_destroy (pi[s]);
    }
  free (x32);
  free (y32);
  free (x64);
  free (y64);
}

/* The small shapes, 4 x 4 to 64 x 128, where what a call costs besides its
   bins is a large share of it and the large shapes say nothing (#3768).
   One call is as short as tens of nanoseconds, so each timing repeats the
   call until it has done BINS bins, the work of one timing above; the row
   is still ns a bin.  Shapes, formats and rounds interleave as above. */
static const size_t small_ny[] = { 4, 8, 16, 8, 32, 64, 64 };
static const size_t small_nx[] = { 4, 8, 16, 64, 32, 64, 128 };
#define N_SMALL (sizeof small_ny / sizeof *small_ny)
#define SMALL_IT 60

static void
bench_small (jm_bench_t *b)
{
  static double            t[N_SMALL][2][SMALL_IT];
  static const char *const kind[2] = { "execute_cf32", "execute_cf64" };
  static float _Complex x32[64 * 128], y32[64 * 128];
  static double _Complex x64[64 * 128], y64[64 * 128];
  dp_fft2d_state_t *p[N_SMALL];
  char              name[64];
  for (size_t i = 0; i < 64 * 128; i++)
    {
      x64[i] = cos (0.031 * (double)i) + I * sin (0.017 * (double)i);
      x32[i] = (float _Complex)x64[i];
    }
  for (size_t s = 0; s < N_SMALL; s++)
    {
      p[s] = dp_fft2d_create (small_ny[s], small_nx[s], FFT_FORWARD, 1);
      if (!p[s])
        exit (1);
      /* The first call of each format allocates its scratch. */
      const size_t n = small_ny[s] * small_nx[s];
      dp_fft2d_execute_cf32 (p[s], x32, n, y32, n);
      dp_fft2d_execute_cf64 (p[s], x64, n, y64, n);
    }
  for (int r = 0; r < SMALL_IT; r++)
    for (size_t s = 0; s < N_SMALL; s++)
      {
        const size_t n = small_ny[s] * small_nx[s], reps = BINS / n;
        uint64_t     t0 = jm_bench_now_ns ();
        for (size_t q = 0; q < reps; q++)
          dp_fft2d_execute_cf32 (p[s], x32, n, y32, n);
        uint64_t t1 = jm_bench_now_ns ();
        for (size_t q = 0; q < reps; q++)
          dp_fft2d_execute_cf64 (p[s], x64, n, y64, n);
        uint64_t t2 = jm_bench_now_ns ();
        t[s][0][r]  = jm_bench_elapsed_sec (t0, t1);
        t[s][1][r]  = jm_bench_elapsed_sec (t1, t2);
      }
  for (size_t s = 0; s < N_SMALL; s++)
    for (int k = 0; k < 2; k++)
      {
        (void)snprintf (name, sizeof name, "%s[%zux%zu]", kind[k], small_ny[s],
                        small_nx[s]);
        dp_bench_record (b, name, t[s][k], SMALL_IT, BINS, "bin");
      }
  printf ("\n  small shapes, ns a call (least of %d timings):\n", SMALL_IT);
  for (size_t s = 0; s < N_SMALL; s++)
    {
      const double per = 1e9 * (double)(small_ny[s] * small_nx[s]) / BINS;
      printf ("    %2zu x %-3zu  cf32 %8.0f   cf64 %8.0f\n", small_ny[s],
              small_nx[s], dp_bench_min (t[s][0], SMALL_IT) * per,
              dp_bench_min (t[s][1], SMALL_IT) * per);
    }
  for (size_t s = 0; s < N_SMALL; s++)
    dp_fft2d_destroy (p[s]);
}

/* ── an instance's workers ─────────────────────────────────────────────
 * FFT2D's passes split across nthreads (dp_fft2d_create()): the full grids
 * (512 x 512, 1024 x 1024, the refinement's 128 x 1024) at 2, 4 and every
 * core, cf32 and cf64, and the small grids 8 x 8 and 16 x 16, which the
 * split must leave on the caller by default and so must cost what one
 * worker costs.  One worker is bench_separable's rows (and, for the small
 * grids, recorded here); it is timed again here, interleaved round by
 * round with the others, so the printed speedups compare like with like.
 * "all" is the box's usable processors. */
static const size_t thr_ny[] = { 512, 1024, 128, 8, 16 };
static const size_t thr_nx[] = { 512, 1024, 1024, 8, 16 };
#define N_THR_SHAPE (sizeof thr_ny / sizeof *thr_ny)
#define N_THR_BIG 3
static const int   thr_n[]    = { 1, 2, 4, 0 };
static const char *thr_name[] = { "1", "2", "4", "all" };
#define N_THR (sizeof thr_n / sizeof *thr_n)
#define THR_IT 30

static void
bench_threads (jm_bench_t *b)
{
  static double     t[N_THR_SHAPE][2][N_THR][THR_IT];
  char              name[96];
  const size_t      most = 1024 * 1024;
  float _Complex   *x32  = malloc (most * sizeof *x32);
  float _Complex   *y32  = malloc (most * sizeof *y32);
  double _Complex  *x64  = malloc (most * sizeof *x64);
  double _Complex  *y64  = malloc (most * sizeof *y64);
  dp_fft2d_state_t *p[N_THR_SHAPE][N_THR];
  if (!x32 || !y32 || !x64 || !y64)
    exit (1);
  for (size_t i = 0; i < most; i++)
    {
      x64[i] = cos (0.031 * (double)i) + I * sin (0.017 * (double)i);
      x32[i] = (float _Complex)x64[i];
    }
  for (size_t s = 0; s < N_THR_SHAPE; s++)
    for (size_t k = 0; k < N_THR; k++)
      if (!(p[s][k]
            = dp_fft2d_create (thr_ny[s], thr_nx[s], FFT_FORWARD, thr_n[k])))
        exit (1);
  /* The small grids run many transforms a round, so the round is long
     enough to time; the unit stays one bin of one transform. */
  for (int r = 0; r < THR_IT; r++)
    for (size_t s = 0; s < N_THR_SHAPE; s++)
      for (size_t k = 0; k < N_THR; k++)
        for (int e = 0; e < 2; e++)
          {
            const size_t n    = thr_ny[s] * thr_nx[s];
            const int    reps = s < N_THR_BIG ? 1 : 1000;
            uint64_t     t0   = jm_bench_now_ns ();
            for (int q = 0; q < reps; q++)
              if (e == 0)
                dp_fft2d_execute_cf32 (p[s][k], x32, n, y32, n);
              else
                dp_fft2d_execute_cf64 (p[s][k], x64, n, y64, n);
            t[s][e][k][r]
                = jm_bench_elapsed_sec (t0, jm_bench_now_ns ()) / (double)reps;
          }
  printf ("\n  FFT2D split across an instance's workers, ms (speedup over "
          "1; all = %d cores):\n",
          dp_cpu_count ());
  for (size_t s = 0; s < N_THR_SHAPE; s++)
    for (int e = 0; e < 2; e++)
      {
        const double one = dp_bench_min (t[s][e][0], THR_IT);
        printf ("    %4zu x %-4zu %s", thr_ny[s], thr_nx[s],
                e ? "cf64" : "cf32");
        for (size_t k = 0; k < N_THR; k++)
          {
            const double v = dp_bench_min (t[s][e][k], THR_IT);
            printf ("  %s %8.4f (%.2fx)", thr_name[k], v * 1e3, one / v);
            /* Recorded: the large grids' curve at 2, 4 and every core
               in cf32, and at 4 and every core in cf64, which only has
               to show it follows; the small grids at 1 and every core,
               which shows the split leaves them on the caller.  The rest
               is printed for the scaling report, not kept. */
            if (k == 0 && s < N_THR_BIG)
              continue; /* bench_separable records one worker */
            if (s >= N_THR_BIG && (thr_n[k] == 2 || thr_n[k] == 4))
              continue;
            if (s < N_THR_BIG && e == 1 && thr_n[k] == 2)
              continue;
            (void)snprintf (name, sizeof name, "%s[%zux%zu,threads=%s]",
                            e ? "execute_cf64" : "execute_cf32", thr_ny[s],
                            thr_nx[s], thr_name[k]);
            dp_bench_record (b, name, t[s][e][k], THR_IT,
                             thr_ny[s] * thr_nx[s], "bin");
          }
        printf ("\n");
      }
  for (size_t s = 0; s < N_THR_SHAPE; s++)
    for (size_t k = 0; k < N_THR; k++)
      dp_fft2d_destroy (p[s][k]);
  free (x32);
  free (y32);
  free (x64);
  free (y64);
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
  bench_small (&_bench);
  bench_threads (&_bench);

  for (int s = 0; s < N_SHAPE; s++)
    dp_fft2d_destroy (plan[s]);
  free (in32);
  free (out32);
  free (in64);
  free (out64);
  jm_bench_write_json (&_bench, "fft2d");
  return 0;
}
