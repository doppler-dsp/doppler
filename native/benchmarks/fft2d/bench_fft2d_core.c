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
#include "doppler/fft/fft_private.h"
#include "doppler/fft2d/fft2d_core.h"
#include "dp_bench.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

/* A map brought up to date by new rows.  Each call brings NEW_ROWS rows of a
   64-row grid; the other rows keep the transform an earlier call made of
   them.  Three rows a grid, all counted in the samples the call brings:
     new_rows       those rows alone, one dp_fft_execute_many_cf32 call;
     new_rows_cols  the same, then every column: the map as it now stands;
     new_rows_grid  the whole grid again by dp_fft2d_execute_cf32, which is
                    what keeping the old rows saves.
   A call is under a microsecond to a few hundred, so a timing is REPS calls,
   each on the next NEW_ROWS rows.  Before timing, the kept map is compared
   with the whole grid's transform: two different answers have no ratio. */
#define NEW_NY 64
#define NEW_ROWS 4
#define NEW_REPS 64
#define NEW_IT 60
static const size_t new_nx[] = { 64, 128 };
#define N_NEW (sizeof new_nx / sizeof *new_nx)
enum
{
  NEW_ROWS_ONLY,
  NEW_ROWS_COLS,
  NEW_ROWS_GRID,
  N_NEW_KIND
};
static const char *const new_name[N_NEW_KIND]
    = { "new_rows", "new_rows_cols", "new_rows_grid" };

static void
bench_new_rows (jm_bench_t *b)
{
  static double t[N_NEW][N_NEW_KIND][NEW_IT];
  static float _Complex x[NEW_NY * 128], kept[N_NEW][NEW_NY * 128],
      map[NEW_NY * 128], ref[NEW_NY * 128];
  dp_fft_state_t *rows[N_NEW], *cols = dp_fft_create (NEW_NY, FFT_FORWARD, 1);
  dp_fft2d_state_t *grid[N_NEW];
  char              name[64];
  for (size_t i = 0; i < NEW_NY * 128; i++)
    x[i] = (float)(cos (0.031 * (double)i) + 0.5 * cos (0.211 * (double)i))
           + (float)sin (0.017 * (double)i) * I;
  for (size_t s = 0; s < N_NEW; s++)
    {
      const size_t    nx = new_nx[s], n = NEW_NY * nx;
      const ptrdiff_t step = (ptrdiff_t)nx;
      rows[s]              = dp_fft_create (nx, FFT_FORWARD, 1);
      grid[s]              = dp_fft2d_create (NEW_NY, nx, FFT_FORWARD, 1);
      if (!rows[s] || !cols || !grid[s])
        exit (1);
      for (size_t at = 0; at < NEW_NY; at += NEW_ROWS)
        dp_fft_execute_many_cf32 (rows[s], x + at * nx, nx, NEW_ROWS, 1, step,
                                  NULL, kept[s] + at * nx, 1, step,
                                  NEW_ROWS * nx);
      dp_fft_execute_many_cf32 (cols, kept[s], NEW_NY, nx, step, 1, NULL, map,
                                step, 1, n);
      dp_fft2d_execute_cf32 (grid[s], x, n, ref, n);
      double err = 0.0, all = 0.0;
      for (size_t i = 0; i < n; i++)
        {
          err += pow (cabs ((double _Complex)map[i] - ref[i]), 2.0);
          all += pow (cabs ((double _Complex)ref[i]), 2.0);
        }
      /* a float transform's own rounding is near 1e-7 of the map's rms */
      if (!(err < 1e-10 * all))
        {
          (void)fprintf (stderr,
                         "new_rows[%dx%zu]: the kept map is not the "
                         "grid's transform\n",
                         NEW_NY, nx);
          exit (1);
        }
    }
  for (int r = 0; r < NEW_IT; r++)
    for (size_t s = 0; s < N_NEW; s++)
      for (int k = 0; k < N_NEW_KIND; k++)
        {
          const size_t    nx = new_nx[s], n = NEW_NY * nx;
          const ptrdiff_t step = (ptrdiff_t)nx;
          const uint64_t  t0   = jm_bench_now_ns ();
          for (size_t q = 0; q < NEW_REPS; q++)
            {
              const size_t at = q * NEW_ROWS % NEW_NY * nx;
              if (k == NEW_ROWS_GRID)
                {
                  dp_fft2d_execute_cf32 (grid[s], x, n, map, n);
                  continue;
                }
              dp_fft_execute_many_cf32 (rows[s], x + at, nx, NEW_ROWS, 1, step,
                                        NULL, kept[s] + at, 1, step,
                                        NEW_ROWS * nx);
              if (k == NEW_ROWS_COLS)
                dp_fft_execute_many_cf32 (cols, kept[s], NEW_NY, nx, step, 1,
                                          NULL, map, step, 1, n);
            }
          t[s][k][r] = jm_bench_elapsed_sec (t0, jm_bench_now_ns ());
        }
  for (size_t s = 0; s < N_NEW; s++)
    for (int k = 0; k < N_NEW_KIND; k++)
      {
        (void)snprintf (name, sizeof name, "%s[%d of %dx%zu]", new_name[k],
                        NEW_ROWS, NEW_NY, new_nx[s]);
        dp_bench_record (b, name, t[s][k], NEW_IT,
                         NEW_REPS * NEW_ROWS * new_nx[s], "sample");
      }
  printf ("\n  %d new rows a call on a %d-row grid, us a call (least of %d "
          "timings):\n",
          NEW_ROWS, NEW_NY, NEW_IT);
  for (size_t s = 0; s < N_NEW; s++)
    {
      printf ("    %d x %-3zu", NEW_NY, new_nx[s]);
      for (int k = 0; k < N_NEW_KIND; k++)
        printf ("  %s %.2f", new_name[k],
                1e6 * dp_bench_min (t[s][k], NEW_IT) / NEW_REPS);
      printf ("\n");
      dp_fft_destroy (rows[s]);
      dp_fft2d_destroy (grid[s]);
    }
  dp_fft_destroy (cols);
}

/* ── an instance's workers ─────────────────────────────────────────────
 * FFT2D's passes split across nthreads (dp_fft2d_create()): the full grids
 * (512 x 512, 1024 x 1024, the refinement's 128 x 1024) at 2, 4 and every
 * core, cf32 and cf64, and the small grids 8 x 8 and 16 x 16, which show
 * what asking for threads costs on a grid this small.  One worker is
 * bench_separable's rows (and, for the small grids, recorded here); it is
 * timed again here, interleaved round by round with the others, so the printed
 * speedups compare like with like. "all" is the box's usable processors. */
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
               the cost of threads where they do not pay.  The rest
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

/* ── how many CF64 columns to gather side by side (DP_FFT_GATHER64_SWEEP=1)
 * Printed only, never recorded: `make bench-fft-gather64-sweep`, the
 * instrument behind DP_FFT_MANY_GATHER64_BYTES (fft_private.h).  Each
 * shape is timed with its columns gathered 2, 4 and 8 at a time, as shipped
 * and, as the baseline, with the CF64 lanes dropped, which is one sequence at
 * a time.  All five run in turn within a round on the same arrays, so they
 * share whatever the arrays' addresses cost.  That cost moves a large
 * grid's time by more than the widths differ, so each shape is repeated on
 * fresh allocations, the earlier ones held so that the addresses do change,
 * and the median ratio is printed with the smallest and the largest. */
static int
cmp_double (const void *a, const void *b)
{
  const double x = *(const double *)a, y = *(const double *)b;
  return (x > y) - (x < y);
}

/* What the first CF64 batch on a plan costs beside the ones after it: it
 * makes the lanes' scratch and the gather, and the kernel hands over their
 * pages as they are touched.  Rows of a new plan each time, the earlier
 * plans kept so that none reuses their pages; median of 9. */
static void
bench_first_cf64_batch (void)
{
  enum
  {
    PLANS = 9
  };
  static const size_t sh[][2] = { { 64, 1024 }, { 8, 65536 } };
  printf ("\n  rows, one thread: the first CF64 batch on a plan, and the "
          "fastest of the next 20\n");
  for (size_t i = 0; i < sizeof sh / sizeof *sh; i++)
    {
      const size_t     c = sh[i][0], n = sh[i][1];
      double _Complex *x = calloc (c * n, sizeof *x);
      double _Complex *y = calloc (c * n, sizeof *y);
      double           first[PLANS], next[PLANS];
      dp_fft_state_t  *f[PLANS];
      if (!x || !y)
        exit (1);
      for (size_t k = 0; k < c * n; k++)
        x[k] = y[k] = (double)(k % 97) - 48.0;
      for (int a = 0; a < PLANS; a++)
        {
          f[a] = dp_fft_create (n, FFT_FORWARD, 1);
          if (!f[a])
            exit (1);
          next[a] = INFINITY;
          for (int q = 0; q <= 20; q++)
            {
              const uint64_t t0 = jm_bench_now_ns ();
              dp_fft_execute_many_cf64 (f[a], x, n, c, 1, (ptrdiff_t)n, NULL,
                                        y, 1, (ptrdiff_t)n, c * n);
              const double s = jm_bench_elapsed_sec (t0, jm_bench_now_ns ());
              if (q == 0)
                first[a] = s;
              else if (s < next[a])
                next[a] = s;
            }
        }
      for (int a = 0; a < PLANS; a++)
        dp_fft_destroy (f[a]);
      qsort (first, PLANS, sizeof *first, cmp_double);
      qsort (next, PLANS, sizeof *next, cmp_double);
      printf ("    %4zu x %-6zu first %8.1f us, then %8.1f us\n", c, n,
              1e6 * first[PLANS / 2], 1e6 * next[PLANS / 2]);
      free (x);
      free (y);
    }
}

static int
bench_gather64_sweep (void)
{
  const char *on = getenv ("DP_FFT_GATHER64_SWEEP");
  if (!on || strcmp (on, "1") != 0)
    return 0;
  enum
  {
    WIDTHS = 4,
    ALLOCS = 9
  };
  bench_first_cf64_batch ();
  static const size_t sh[][2]
      = { { 4, 4 },       { 8, 8 },      { 8, 64 },      { 16, 16 },
          { 32, 32 },     { 64, 64 },    { 64, 128 },    { 64, 800 },
          { 64, 1024 },   { 90, 1024 },  { 90, 2046 },   { 128, 1024 },
          { 256, 256 },   { 512, 512 },  { 1024, 64 },   { 1024, 128 },
          { 2046, 90 },   { 16, 4096 },  { 128, 4096 },  { 4096, 128 },
          { 512, 1024 },  { 800, 1024 }, { 1024, 1024 }, { 2048, 1024 },
          { 4096, 1024 }, { 16384, 512 } };
  printf ("\n  CF64 columns gathered w at a time over one at a time "
          "(> 1: slower), median [min max] of %d allocations:\n"
          "    %4s x %-4s %10s  %-22s %-22s %-22s %-22s\n",
          ALLOCS, "ny", "nx", "one, us", "w = 2", "w = 4", "w = 8",
          "as shipped");
  /* many_gather, in CF32 elements, so CF64 takes half.  The kernel stops at
     8, and 32 is not the shipped value, so it is 8 at every length. */
  static const size_t gather[WIDTHS] = { 4, 8, 32, DP_FFT_MANY_GATHER };
  for (size_t i = 0; i < sizeof sh / sizeof *sh; i++)
    {
      const size_t ny = sh[i][0], nx = sh[i][1], n = ny * nx;
      const size_t reps   = 1 + 200000 / n;
      const int    rounds = n > 200000 ? 9 : 25;
      double       r[WIDTHS][ALLOCS], one[ALLOCS];
      void        *held[ALLOCS];
      for (int a = 0; a < ALLOCS; a++)
        {
          held[a]              = malloc (4096 + (size_t)a * (13 * 4096 + 64));
          double _Complex  *x  = malloc (n * sizeof *x);
          double _Complex  *y  = calloc (n, sizeof *y);
          dp_fft2d_state_t *f  = dp_fft2d_create (ny, nx, FFT_FORWARD, 1);
          dp_fft2d_state_t *f1 = dp_fft2d_create (ny, nx, FFT_FORWARD, 1);
          if (!x || !y || !f || !f1)
            exit (1);
          dp_pocketfft_drop_lanes_cf64 (f1->row->plan_f64);
          dp_pocketfft_drop_lanes_cf64 (f1->col->plan_f64);
          for (size_t k = 0; k < n; k++)
            x[k] = (double)(k % 97) - 48.0 + I * (double)(k % 89);
          double best[WIDTHS + 1];
          for (int w = 0; w <= WIDTHS; w++)
            best[w] = INFINITY;
          for (int q = -2; q < rounds; q++) /* two rounds to settle */
            for (int v = 0; v <= WIDTHS; v++)
              {
                const int         w = (v + q + 2) % (WIDTHS + 1);
                dp_fft2d_state_t *e = w == WIDTHS ? f1 : f;
                if (w < WIDTHS)
                  f->col->many_gather = gather[w];
                const uint64_t t0 = jm_bench_now_ns ();
                for (size_t k = 0; k < reps; k++)
                  dp_fft2d_execute_cf64 (e, x, n, y, n);
                const double s = jm_bench_elapsed_sec (t0, jm_bench_now_ns ());
                if (q >= 0 && s < best[w])
                  best[w] = s;
              }
          one[a] = best[WIDTHS] / (double)reps;
          for (int w = 0; w < WIDTHS; w++)
            r[w][a] = best[w] / best[WIDTHS];
          dp_fft2d_destroy (f);
          dp_fft2d_destroy (f1);
          free (x);
          free (y);
        }
      for (int a = 0; a < ALLOCS; a++)
        free (held[a]);
      qsort (one, ALLOCS, sizeof *one, cmp_double);
      printf ("    %4zu x %-4zu %10.2f ", ny, nx, 1e6 * one[ALLOCS / 2]);
      for (int w = 0; w < WIDTHS; w++)
        {
          qsort (r[w], ALLOCS, sizeof *r[w], cmp_double);
          printf (" %.2f [%.2f %.2f]      ", r[w][ALLOCS / 2], r[w][0],
                  r[w][ALLOCS - 1]);
        }
      printf ("\n");
      fflush (stdout);
    }
  return 1;
}

int
main (void)
{
  if (bench_gather64_sweep ())
    return 0;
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
  bench_new_rows (&_bench);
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
