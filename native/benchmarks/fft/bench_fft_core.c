/* bench_fft_core.c -- the N log N claim, and what the input format costs.
 *
 * Two questions, and neither is answerable from the signatures.
 *
 * **Does it scale the way the textbook says?** A radix-2 FFT is O(N log N),
 * so the cost per BIN should rise with log2(N) and nothing else -- 1.33x
 * from 4096 to 65536, four more butterfly stages over twelve. Real
 * transforms stop obeying that when the working set leaves cache, and
 * where they stop is a property of the machine that no one can derive
 * from the source. Four sizes spanning 256 to 65536 bins put the knee
 * somewhere readable.
 *
 * **What does the caller's sample format cost?** `fft` takes five: cf64,
 * cf32, in-place cf32, ci16 and ci8. The last two are what a radio
 * actually hands over -- interleaved fixed point straight off an ADC --
 * and they convert on the way in, so the transform they run is the cf32
 * one plus a scale-and-widen pass over N samples. Naively that pass is
 * O(N) against the transform's O(N log N) and should shrink as a share
 * of the total -- but the per-call overhead shrinks with N as well, and
 * faster, so the measured multiple moves the other way. The comparison
 * that means something is the one at the largest N, where the transform
 * is paying for itself; the small-N rows mostly say what a call costs
 * before it does any work.
 *
 * The in-place face is here for the opposite reason: it should cost the
 * same as `cf32` and exists only to save a buffer. A row that says
 * otherwise is a finding about the copy, not about the FFT.
 *
 * **What does batching buy, and what does the gather cost?** The many_* rows
 * time dp_fft_execute_many_cf32 against the loop a caller writes without
 * it: rows (contiguous, already length n), columns (a strided gather each,
 * one column at a time), the coarse-to-fine refinement of #3746 (every row
 * zero-padded, then only a band of 2K+1 columns down slow time, against
 * the full separable 2-D transform of the same padded grid), the weighting
 * pass, and the gather width at five lengths from 256 to 65536, which is
 * the measurement DP_FFT_MANY_GATHER cites.
 */
#include "doppler/dp_complex.h"
#include "doppler/fft/fft_core.h"
#include "doppler/fft/fft_private.h"
#include "dp_bench.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ITERATIONS 60
#define N_SIZE 4
#define FFT_FORWARD (-1)

static const size_t sizes[N_SIZE] = { 256, 4096, 16384, 65536 };

enum
{
  CFG_CF32,
  CFG_CF64,
  CFG_INPLACE,
  CFG_CI16,
  CFG_CI8,
  N_KIND
};

static const char *kind_name[N_KIND]
    = { "cf32", "cf64", "inplace_cf32", "ci16", "ci8" };

#define N_CFG (N_SIZE * N_KIND)

/* ── execute_many ────────────────────────────────────────────────────── */

#define MANY_IT 20

/* min over MANY_IT rounds of BODY, in seconds */
#define MANY_TIME(SECS, BODY)                                                 \
  do                                                                          \
    {                                                                         \
      for (int _r = 0; _r < MANY_IT; _r++)                                    \
        {                                                                     \
          uint64_t _t0 = jm_bench_now_ns ();                                  \
          BODY;                                                               \
          SECS[_r] = jm_bench_elapsed_sec (_t0, jm_bench_now_ns ());          \
        }                                                                     \
    }                                                                         \
  while (0)

/* A window of 64 rows of 128 that slides a row at a time (#3787): a row is
   transformed once, when it arrives, and a step redoes the columns alone.
   So the two passes are separate rows, beside FFT2D's of the same shape in
   bench_fft2d_core.c, and each timing repeats its pass to last long enough
   to read. */
static void
bench_window (jm_bench_t *b)
{
  enum
  {
    NY   = 64,
    NX   = 128,
    REPS = 64
  };
  static double t[2][MANY_IT];
  static float _Complex x[NY * NX], rows[NY * NX], out[NY * NX];
  for (size_t i = 0; i < NY * NX; i++)
    x[i] = (float)(i % 97) - 48.0f + I * (float)(i % 89);
  dp_fft_state_t *fx = dp_fft_create (NX, FFT_FORWARD, 1);
  dp_fft_state_t *fy = dp_fft_create (NY, FFT_FORWARD, 1);
  for (int r = 0; r < MANY_IT; r++)
    {
      uint64_t t0 = jm_bench_now_ns ();
      for (int q = 0; q < REPS; q++)
        dp_fft_execute_many_cf32 (fx, x, NX, NY, 1, NX, NULL, rows, 1, NX,
                                  NY * NX);
      uint64_t t1 = jm_bench_now_ns ();
      for (int q = 0; q < REPS; q++)
        dp_fft_execute_many_cf32 (fy, rows, NY, NX, NX, 1, NULL, out, NX, 1,
                                  NY * NX);
      uint64_t t2 = jm_bench_now_ns ();
      t[0][r]     = jm_bench_elapsed_sec (t0, t1);
      t[1][r]     = jm_bench_elapsed_sec (t1, t2);
    }
  dp_bench_record (b, "many_rows[64x128]", t[0], MANY_IT, NY * NX * REPS,
                   "bin");
  dp_bench_record (b, "many_cols[64x128]", t[1], MANY_IT, NY * NX * REPS,
                   "bin");
  dp_fft_destroy (fx);
  dp_fft_destroy (fy);
}

/* Short packed columns, where the copies in and out of the gather are a
   large share of a column (#3788): the three shapes a plain
   copy-transform-copy loop beat the batch on.  Each timing repeats the
   call to last long enough to read. */
static void
bench_short_cols (jm_bench_t *b)
{
  static const size_t shape[][2] = { { 16, 16 }, { 32, 32 }, { 64, 32 } };
  enum
  {
    N_SHAPE = 3,
    MAX     = 64 * 32,
    BINS    = 64 * MAX
  };
  static double t[N_SHAPE][2][MANY_IT];
  static float _Complex x32[MAX], o32[MAX];
  static double _Complex x64[MAX], o64[MAX];
  dp_fft_state_t *f[N_SHAPE];
  for (size_t i = 0; i < MAX; i++)
    {
      x32[i] = (float)(i % 97) - 48.0f + I * (float)(i % 89);
      x64[i] = x32[i];
    }
  for (int s = 0; s < N_SHAPE; s++)
    f[s] = dp_fft_create (shape[s][0], FFT_FORWARD, 1);
  for (int r = 0; r < MANY_IT; r++)
    for (int s = 0; s < N_SHAPE; s++)
      {
        const size_t    n = shape[s][0], c = shape[s][1], cells = n * c;
        const ptrdiff_t row = (ptrdiff_t)c;
        const uint64_t  t0  = jm_bench_now_ns ();
        for (size_t q = 0; q < BINS / cells; q++)
          dp_fft_execute_many_cf32 (f[s], x32, n, c, row, 1, NULL, o32, row, 1,
                                    cells);
        const uint64_t t1 = jm_bench_now_ns ();
        for (size_t q = 0; q < BINS / cells; q++)
          dp_fft_execute_many_cf64 (f[s], x64, n, c, row, 1, NULL, o64, row, 1,
                                    cells);
        t[s][0][r] = jm_bench_elapsed_sec (t0, t1);
        t[s][1][r] = jm_bench_elapsed_sec (t1, jm_bench_now_ns ());
      }
  for (int s = 0; s < N_SHAPE; s++)
    {
      char name[48];
      (void)snprintf (name, sizeof name, "many_cols[%zux%zu]", shape[s][0],
                      shape[s][1]);
      dp_bench_record (b, name, t[s][0], MANY_IT, BINS, "bin");
      (void)snprintf (name, sizeof name, "many_cols64[%zux%zu]", shape[s][0],
                      shape[s][1]);
      dp_bench_record (b, name, t[s][1], MANY_IT, BINS, "bin");
      dp_fft_destroy (f[s]);
    }
}

/* ── one instance's workers ────────────────────────────────────────────
 * The batch split (dp_fft_create()): the same calls as bench_many's rows,
 * columns and refinement, on instances of 2, 4 and every core.  One
 * worker is bench_many's own rows; it is timed again here, unrecorded, so
 * the printed speedups compare runs of one process.  "all" is the box's
 * usable processors, so its rows are a property of the machine. */
static const int   thr_n[]    = { 1, 2, 4, 0 };
static const char *thr_name[] = { "1", "2", "4", "all" };
#define THR_K (sizeof thr_n / sizeof *thr_n)

static void
bench_threads (jm_bench_t *b)
{
  static double   t[MANY_IT];
  double          best[4][THR_K];
  char            name[128];
  const size_t    R = 256, W = 4096;
  const size_t    NS = 64, NF = 800, PF = 1024, PS = 128, BAND = 17;
  float _Complex *g    = malloc (R * W * sizeof *g);
  float _Complex *o    = malloc (R * W * sizeof *o);
  float _Complex *cap  = malloc (NS * NF * sizeof *cap);
  float _Complex *spec = malloc (NS * PF * sizeof *spec);
  float _Complex *surf = malloc (PF * PS * sizeof *surf);
  for (size_t i = 0; i < R * W; i++)
    g[i] = (float)(i % 97) - 48.0f + I * (float)(i % 89);
  for (size_t i = 0; i < NS * NF; i++)
    cap[i] = (float)(i % 61) - 30.0f + I * (float)(i % 53);

  for (size_t k = 0; k < THR_K; k++)
    {
      dp_fft_state_t *fw  = dp_fft_create (W, FFT_FORWARD, thr_n[k]);
      dp_fft_state_t *fr  = dp_fft_create (R, FFT_FORWARD, thr_n[k]);
      dp_fft_state_t *ff  = dp_fft_create (PF, FFT_FORWARD, thr_n[k]);
      dp_fft_state_t *fs  = dp_fft_create (PS, FFT_FORWARD, thr_n[k]);
      const int       rec = thr_n[k] != 1;

      MANY_TIME (t,
                 dp_fft_execute_many_cf32 (fw, g, W, R, 1, (ptrdiff_t)W, NULL,
                                           o, 1, (ptrdiff_t)W, R * W));
      best[0][k] = dp_bench_min (t, MANY_IT);
      (void)snprintf (name, sizeof name, "many_rows[256x4096,threads=%s]",
                      thr_name[k]);
      if (rec)
        dp_bench_record (b, name, t, MANY_IT, R * W, "bin");

      MANY_TIME (t,
                 dp_fft_execute_many_cf32 (fr, g, R, W, (ptrdiff_t)W, 1, NULL,
                                           o, 1, (ptrdiff_t)R, R * W));
      best[1][k] = dp_bench_min (t, MANY_IT);
      (void)snprintf (name, sizeof name, "many_cols[256x4096,threads=%s]",
                      thr_name[k]);
      if (rec)
        dp_bench_record (b, name, t, MANY_IT, R * W, "bin");

      MANY_TIME (t, {
        dp_fft_execute_many_cf32 (ff, cap, NF, NS, 1, (ptrdiff_t)NF, NULL,
                                  spec, 1, (ptrdiff_t)PF, NS * PF);
        dp_fft_execute_many_cf32 (fs, spec, NS, PF, (ptrdiff_t)PF, 1, NULL,
                                  surf, 1, (ptrdiff_t)PS, PF * PS);
      });
      best[2][k] = dp_bench_min (t, MANY_IT);
      (void)snprintf (name, sizeof name, "many_refine_full[64x800,threads=%s]",
                      thr_name[k]);
      if (rec)
        dp_bench_record (b, name, t, MANY_IT, PF * PS, "bin");

      MANY_TIME (t, {
        dp_fft_execute_many_cf32 (ff, cap, NF, NS, 1, (ptrdiff_t)NF, NULL,
                                  spec, 1, (ptrdiff_t)PF, NS * PF);
        dp_fft_execute_many_cf32 (fs, spec + 400, NS, BAND, (ptrdiff_t)PF, 1,
                                  NULL, surf, 1, (ptrdiff_t)PS, BAND * PS);
      });
      best[3][k] = dp_bench_min (t, MANY_IT);
      (void)snprintf (name, sizeof name,
                      "many_refine_band17[64x800,threads=%s]", thr_name[k]);
      if (rec)
        dp_bench_record (b, name, t, MANY_IT, BAND * PS, "bin");

      dp_fft_destroy (fw);
      dp_fft_destroy (fr);
      dp_fft_destroy (ff);
      dp_fft_destroy (fs);
    }
  static const char *what[4] = { "rows 256 x 4096", "cols 4096 x 256",
                                 "refine full", "refine band 17" };
  printf ("\n  execute_many split across an instance's workers, ms "
          "(speedup over 1; all = %d cores):\n",
          dp_cpu_count ());
  for (int r = 0; r < 4; r++)
    {
      printf ("    %-16s", what[r]);
      for (size_t k = 0; k < THR_K; k++)
        printf ("  %s %7.3f (%.2fx)", thr_name[k], best[r][k] * 1e3,
                best[r][0] / best[r][k]);
      printf ("\n");
    }

  free (g);
  free (o);
  free (cap);
  free (spec);
  free (surf);
}

/* ── when a split pays (DP_FFT_SPLIT_SWEEP=1) ─────────────────────────
 * Printed only, never recorded: `make bench-fft-split-sweep`.  It decides
 * nothing in the library, which splits whenever the caller asks for
 * workers (dp_fft_create()); it is how a caller finds out whether to ask.
 * Every batch runs on instances of 2, 4 and every core, timed against one
 * worker, at n = 16 to 4096 and 8 to 1024 sequences (at most 2^20 points),
 * CF32 and CF64.  A point's work is its smallest share's, in
 * n * ceil(log2 n) units.  The summary, per type: the least work at and
 * above which every point on 2 workers is at least 1.2x one worker and
 * every point on 4 at least 1.0x; points on every core below 1.0x above
 * it are listed, not counted (a hybrid core's share is a worker-count
 * question, not a split one). */
#define SWEEP_MAX ((size_t)1 << 20)
typedef struct
{
  size_t work;
  int    k; /* 0: 2 workers, 1: 4, 2: every core */
  double x; /* speedup over one worker */
} sweep_pt_t;

static int
bench_split_sweep (void)
{
  const char *on = getenv ("DP_FFT_SPLIT_SWEEP");
  if (!on || strcmp (on, "1") != 0)
    return 0;
  static const size_t sn[]  = { 16, 64, 256, 1024, 4096 };
  static const int    st[]  = { 2, 4, 0 };
  static const char  *stn[] = { "2", "4", "all" };
  static double       t[MANY_IT];
  static sweep_pt_t   pts[2][5 * 8 * 3];
  size_t              npt[2] = { 0, 0 };
  float _Complex     *g32    = calloc (SWEEP_MAX, sizeof *g32);
  float _Complex     *o32    = calloc (SWEEP_MAX, sizeof *o32);
  double _Complex    *g64    = calloc (SWEEP_MAX, sizeof *g64);
  double _Complex    *o64    = calloc (SWEEP_MAX, sizeof *o64);
  for (size_t i = 0; i < SWEEP_MAX; i++)
    {
      g32[i] = (float)(i % 97) - 48.0f + I * (float)(i % 89);
      g64[i] = (double)g32[i];
    }
  printf ("\n  split sweep (split vs one worker; all = %d "
          "cores; work = smallest share, n*ceil(log2 n) units):\n",
          dp_cpu_count ());
  printf ("    %-4s %5s %5s %9s", "type", "n", "count", "1 (us)");
  for (int k = 0; k < 3; k++)
    printf ("  | %3s: %2s %8s %6s", stn[k], "sh", "work", "x");
  printf ("\n");
  for (int ty = 0; ty < 2; ty++)
    for (size_t i = 0; i < sizeof sn / sizeof *sn; i++)
      {
        const size_t n  = sn[i];
        size_t       lg = 1;
        while (((size_t)1 << lg) < n)
          lg++;
        dp_fft_state_t *one = dp_fft_create (n, FFT_FORWARD, 1);
        dp_fft_state_t *f[3];
        for (int k = 0; k < 3; k++)
          f[k] = dp_fft_create (n, FFT_FORWARD, st[k]);
        for (size_t c = 8; c <= 1024 && c * n <= SWEEP_MAX; c *= 2)
          {
#define SWEEP_RUN(F)                                                          \
  MANY_TIME (t, ty ? (void)dp_fft_execute_many_cf64 (F, g64, n, c, 1,         \
                                                     (ptrdiff_t)n, NULL, o64, \
                                                     1, (ptrdiff_t)n, c *n)   \
                   : (void)dp_fft_execute_many_cf32 (F, g32, n, c, 1,         \
                                                     (ptrdiff_t)n, NULL, o32, \
                                                     1, (ptrdiff_t)n, c *n))
            SWEEP_RUN (one);
            const double t1 = dp_bench_min (t, MANY_IT);
            printf ("    %-4s %5zu %5zu %9.2f", ty ? "cf64" : "cf32", n, c,
                    t1 * 1e6);
            for (int k = 0; k < 3; k++)
              {
                SWEEP_RUN (f[k]);
                const double tk = dp_bench_min (t, MANY_IT);
                const size_t sh = f[k]->last_shares;
                /* shares split the groups of four evenly, the tail to
                   the last: the smallest holds the floor */
                const size_t work = (c / 4 / sh) * 4 * n * lg;
                printf ("  | %3s: %2zu %8zu %6.2f", stn[k], sh, work, t1 / tk);
                if (sh > 1)
                  pts[ty][npt[ty]++] = (sweep_pt_t){ work, k, t1 / tk };
              }
#undef SWEEP_RUN
            printf ("\n");
          }
        dp_fft_destroy (one);
        for (int k = 0; k < 3; k++)
          dp_fft_destroy (f[k]);
      }
  for (int ty = 0; ty < 2; ty++)
    {
      /* the least work above every failing point on 2 or 4 workers */
      size_t bad = 0;
      for (size_t j = 0; j < npt[ty]; j++)
        {
          const sweep_pt_t *q = &pts[ty][j];
          if (((q->k == 0 && q->x < 1.2) || (q->k == 1 && q->x < 1.0))
              && q->work >= bad)
            bad = q->work + 1;
        }
      size_t thr = SIZE_MAX;
      for (size_t j = 0; j < npt[ty]; j++)
        if (pts[ty][j].work >= bad && pts[ty][j].work < thr)
          thr = pts[ty][j].work;
      double m2 = INFINITY, m4 = INFINITY;
      for (size_t j = 0; j < npt[ty]; j++)
        if (pts[ty][j].work >= thr)
          {
            if (pts[ty][j].k == 0 && pts[ty][j].x < m2)
              m2 = pts[ty][j].x;
            if (pts[ty][j].k == 1 && pts[ty][j].x < m4)
              m4 = pts[ty][j].x;
          }
      if (thr == SIZE_MAX)
        printf ("  %s: no work in the grid meets the rule\n",
                ty ? "cf64" : "cf32");
      else
        printf ("  %s: pays from %zu units (2^%.2f); at and above it the "
                "least speedup is %.2fx on 2 workers, %.2fx on 4\n",
                ty ? "cf64" : "cf32", thr, log2 ((double)thr), m2, m4);
      for (size_t j = 0; j < npt[ty]; j++)
        if (pts[ty][j].k == 2 && pts[ty][j].work >= thr && pts[ty][j].x < 1.0)
          printf ("    every core below 1.0x at work %zu: %.2fx\n",
                  pts[ty][j].work, pts[ty][j].x);
    }
  free (g32);
  free (o32);
  free (g64);
  free (o64);
  return 1;
}

/* Per length, ns per bin: one cf32 transform (pffft at a 16-multiple
   5-smooth length, else promoted to double), one cf64 transform (the
   double pocketfft alone), and execute_many over 64 rows and 64 columns.
   The lengths are the paths' cases: 90 and 2046 = 2*3*11*31 (#3047)
   promote; 128, 800, 1024 and 4096 take pffft; the prime 1021 is a
   Bluestein length, with no lane plan.  These rows are what
   docs/design/fft-many-simd.md quotes. */
static void
bench_lengths (jm_bench_t *b)
{
  static double t[4][MANY_IT];
  char          name[96];
  const size_t  ns[] = { 90, 128, 800, 1021, 1024, 2046, 4096 };
  const size_t  C    = 64;
  for (size_t li = 0; li < sizeof ns / sizeof *ns; li++)
    {
      const size_t     n   = ns[li];
      const size_t     rep = 65536 / n + 1; /* ~64 K bins a round */
      float _Complex  *xf  = malloc (n * C * sizeof *xf);
      float _Complex  *yf  = malloc (n * C * sizeof *yf);
      double _Complex *xd  = malloc (n * sizeof *xd);
      double _Complex *yd  = malloc (n * sizeof *yd);
      for (size_t i = 0; i < n * C; i++)
        xf[i] = (float)(i % 97) - 48.0f + I * (float)(i % 89);
      for (size_t i = 0; i < n; i++)
        xd[i] = xf[i];
      dp_fft_state_t *f = dp_fft_create (n, FFT_FORWARD, 1);
      MANY_TIME (t[0], for (size_t r = 0; r < rep; r++)
                           dp_fft_execute_cf32 (f, xf, n, yf, n));
      MANY_TIME (t[1], for (size_t r = 0; r < rep; r++)
                           dp_fft_execute_cf64 (f, xd, n, yd, n));
      MANY_TIME (t[2],
                 dp_fft_execute_many_cf32 (f, xf, n, C, 1, (ptrdiff_t)n, NULL,
                                           yf, 1, (ptrdiff_t)n, n * C));
      MANY_TIME (t[3],
                 dp_fft_execute_many_cf32 (f, xf, n, C, (ptrdiff_t)C, 1, NULL,
                                           yf, (ptrdiff_t)C, 1, n * C));
      (void)snprintf (name, sizeof name, "len_cf32[n=%zu]", n);
      dp_bench_record (b, name, t[0], MANY_IT, rep * n, "bin");
      (void)snprintf (name, sizeof name, "len_cf64[n=%zu]", n);
      dp_bench_record (b, name, t[1], MANY_IT, rep * n, "bin");
      (void)snprintf (name, sizeof name, "many_rows64[n=%zu]", n);
      dp_bench_record (b, name, t[2], MANY_IT, C * n, "bin");
      (void)snprintf (name, sizeof name, "many_cols64[n=%zu]", n);
      dp_bench_record (b, name, t[3], MANY_IT, C * n, "bin");
      dp_fft_destroy (f);
      free (xf);
      free (yf);
      free (xd);
      free (yd);
    }
}

/* The loop a caller writes for a few columns of a packed grid: copy one
   column in, transform it, copy its bins back down the column. */
#define FEW_LOOP_DEFINE(SUF, T)                                               \
  static void few_loop_##SUF (dp_fft_state_t *f, const T *g, size_t c,        \
                              T *seq, T *bins, T *out)                        \
  {                                                                           \
    const size_t n = f->n;                                                    \
    for (size_t k = 0; k < c; k++)                                            \
      {                                                                       \
        for (size_t j = 0; j < n; j++)                                        \
          seq[j] = g[j * c + k];                                              \
        dp_fft_execute_##SUF (f, seq, n, bins, n);                            \
        for (size_t b = 0; b < n; b++)                                        \
          out[b * c + k] = bins[b];                                           \
      }                                                                       \
  }
FEW_LOOP_DEFINE (cf32, float _Complex)
FEW_LOOP_DEFINE (cf64, double _Complex)

/* A few packed columns (#3788): 2 to 4, where a caller's loop beat the
   batch on x86-64, and 5 and 8 past them, at 16 to 4096 points.  Each
   shape is timed as one batched call and as few_loop_*(), in turn within
   a round, and each timing repeats its call to cover FEW_BINS bins. */
static void
bench_few_cols (jm_bench_t *b)
{
  static const size_t ns[] = { 16, 64, 128, 256, 1024, 4096 },
                      cs[] = { 2, 3, 4, 5, 8 };
  enum
  {
    N_N      = 6,
    N_C      = 5,
    FEW_MAX  = 4096 * 8,
    FEW_BINS = 64 * 1024
  };
  static double t[N_N][N_C][4][MANY_IT];
  static float _Complex x32[FEW_MAX], o32[FEW_MAX], s32[4096], b32[4096];
  static double _Complex x64[FEW_MAX], o64[FEW_MAX], s64[4096], b64[4096];
  dp_fft_state_t *f[N_N];
  for (size_t i = 0; i < FEW_MAX; i++)
    {
      x32[i] = (float)(i % 97) - 48.0f + I * (float)(i % 89);
      x64[i] = x32[i];
    }
  for (int i = 0; i < N_N; i++)
    f[i] = dp_fft_create (ns[i], FFT_FORWARD, 1);
  for (int r = 0; r < MANY_IT; r++)
    for (int i = 0; i < N_N; i++)
      for (int k = 0; k < N_C; k++)
        {
          const size_t    n = ns[i], c = cs[k], reps = FEW_BINS / (n * c);
          const ptrdiff_t row = (ptrdiff_t)c;
          uint64_t        t0  = jm_bench_now_ns (), t1;
          for (size_t q = 0; q < reps; q++)
            dp_fft_execute_many_cf32 (f[i], x32, n, c, row, 1, NULL, o32, row,
                                      1, n * c);
          t1            = jm_bench_now_ns ();
          t[i][k][0][r] = jm_bench_elapsed_sec (t0, t1);
          for (size_t q = 0; q < reps; q++)
            few_loop_cf32 (f[i], x32, c, s32, b32, o32);
          t0            = jm_bench_now_ns ();
          t[i][k][1][r] = jm_bench_elapsed_sec (t1, t0);
          for (size_t q = 0; q < reps; q++)
            dp_fft_execute_many_cf64 (f[i], x64, n, c, row, 1, NULL, o64, row,
                                      1, n * c);
          t1            = jm_bench_now_ns ();
          t[i][k][2][r] = jm_bench_elapsed_sec (t0, t1);
          for (size_t q = 0; q < reps; q++)
            few_loop_cf64 (f[i], x64, c, s64, b64, o64);
          t[i][k][3][r] = jm_bench_elapsed_sec (t1, jm_bench_now_ns ());
        }
  static const char *fam[4]
      = { "many_cols", "many_cols_loop", "many_cols64", "many_cols64_loop" };
  printf ("\n  a few packed columns, batch time over the loop's:\n"
          "    %5s %5s %8s %8s\n",
          "n", "cols", "cf32", "cf64");
  for (int i = 0; i < N_N; i++)
    {
      for (int k = 0; k < N_C; k++)
        {
          const size_t n = ns[i], c = cs[k];
          for (int v = 0; v < 4; v++)
            {
              char name[48];
              (void)snprintf (name, sizeof name, "%s[%zux%zu]", fam[v], n, c);
              dp_bench_record (b, name, t[i][k][v], MANY_IT,
                               FEW_BINS / (n * c) * n * c, "bin");
            }
          printf ("    %5zu %5zu %8.2f %8.2f\n", n, c,
                  dp_bench_min (t[i][k][0], MANY_IT)
                      / dp_bench_min (t[i][k][1], MANY_IT),
                  dp_bench_min (t[i][k][2], MANY_IT)
                      / dp_bench_min (t[i][k][3], MANY_IT));
        }
      dp_fft_destroy (f[i]);
    }
}

/* One column of a row-major grid, longer than bench_few_cols() goes for
   one (#3951): a count of 1, rows `row` elements apart, its bins written
   back down the column.  CF32 and CF64, in turn within a round. */
static void
bench_one_col (jm_bench_t *b)
{
  static const size_t ns[] = { 1024 }, rows[] = { 2 };
  enum
  {
    N_N      = sizeof ns / sizeof *ns,
    N_W      = sizeof rows / sizeof *rows,
    ONE_BINS = 64 * 1024
  };
  static double t[2][MANY_IT];
  for (int i = 0; i < N_N; i++)
    for (int k = 0; k < N_W; k++)
      {
        const size_t     n = ns[i], w = rows[k], reps = ONE_BINS / n;
        const ptrdiff_t  row = (ptrdiff_t)w;
        float _Complex  *x32 = malloc (n * w * sizeof *x32);
        float _Complex  *o32 = calloc (n * w, sizeof *o32);
        double _Complex *x64 = malloc (n * w * sizeof *x64);
        double _Complex *o64 = calloc (n * w, sizeof *o64);
        dp_fft_state_t  *f   = dp_fft_create (n, FFT_FORWARD, 1);
        for (size_t j = 0; j < n * w; j++)
          {
            x32[j] = (float)(j % 97) - 48.0f + I * (float)(j % 89);
            x64[j] = x32[j];
          }
        for (int r = 0; r < MANY_IT; r++)
          {
            uint64_t t0 = jm_bench_now_ns (), t1;
            for (size_t q = 0; q < reps; q++)
              dp_fft_execute_many_cf32 (f, x32, n, 1, row, 1, NULL, o32, row,
                                        1, n);
            t1      = jm_bench_now_ns ();
            t[0][r] = jm_bench_elapsed_sec (t0, t1);
            for (size_t q = 0; q < reps; q++)
              dp_fft_execute_many_cf64 (f, x64, n, 1, row, 1, NULL, o64, row,
                                        1, n);
            t[1][r] = jm_bench_elapsed_sec (t1, jm_bench_now_ns ());
          }
        for (int v = 0; v < 2; v++)
          {
            char name[48];
            (void)snprintf (name, sizeof name, "%s[%zux1,stride=%zu]",
                            v ? "many_cols64" : "many_cols", n, w);
            dp_bench_record (b, name, t[v], MANY_IT, reps * n, "bin");
          }
        dp_fft_destroy (f);
        free (x32);
        free (o32);
        free (x64);
        free (o64);
      }
}

/* ── where a few columns run faster one at a time (DP_FFT_ALONE_SWEEP=1)
 * Printed only, never recorded: `make bench-fft-alone-sweep`, the
 * instrument behind DP_FFT_MANY_ALONE and its packed bound
 * (fft_private.h).  A batch of c adjacent columns is timed one at a time
 * and batched (many_alone 0), the two in turn within a round, at n = 16
 * to 4096 and rows a stride apart: packed (the stride is c) and 8 to 512
 * elements.  One at a time is the path that ships: packed, it is the same
 * execute_many call with many_alone raised past c, so the call takes the
 * alone branch and its per-column batches of one; a stride wider than c
 * has no alone branch, so it is c calls of one column each, the batch of
 * one that branch makes per column.  Below 1, one at a time is faster.  A
 * count wider than the stride would overlap its columns and is left
 * out. */
static int
bench_alone_sweep (void)
{
  const char *on = getenv ("DP_FFT_ALONE_SWEEP");
  if (!on || strcmp (on, "1") != 0)
    return 0;
  static const size_t ns[] = { 16, 64, 128, 256, 1024, 4096 };
  static const size_t cs[] = { 1, 2, 3, 4, 5, 6, 8, 12, 16 };
  static const size_t ss[] = { 0, 8, 16, 32, 64, 512 };
  enum
  {
    N_N        = 6,
    N_C        = 9,
    N_S        = 6,
    ALONE_BINS = 64 * 1024,
    ALONE_MAX  = 4096 * 512
  };
  float _Complex  *x32 = calloc (ALONE_MAX, sizeof *x32);
  float _Complex  *o32 = calloc (ALONE_MAX, sizeof *o32);
  double _Complex *x64 = calloc (ALONE_MAX, sizeof *x64);
  double _Complex *o64 = calloc (ALONE_MAX, sizeof *o64);
  if (!x32 || !o32 || !x64 || !o64)
    goto done;
  for (size_t i = 0; i < ALONE_MAX; i++)
    {
      x32[i] = (float)(i % 97) - 48.0f + I * (float)(i % 89);
      x64[i] = x32[i];
    }
  printf ("\n  adjacent columns one at a time over batched "
          "(< 1: one at a time is faster):\n    %-4s %5s %6s",
          "type", "n", "stride");
  for (int k = 0; k < N_C; k++)
    printf (" %5zu", cs[k]);
  printf ("\n");
  for (int ty = 0; ty < 2; ty++)
    for (int si = 0; si < N_S; si++)
      for (int i = 0; i < N_N; i++)
        {
          const size_t    n = ns[i];
          dp_fft_state_t *f = dp_fft_create (n, FFT_FORWARD, 1);
          if (!f)
            goto done;
          if (ss[si])
            printf ("    %-4s %5zu %6zu", ty ? "cf64" : "cf32", n, ss[si]);
          else
            printf ("    %-4s %5zu %6s", ty ? "cf64" : "cf32", n, "packed");
          for (int k = 0; k < N_C; k++)
            {
              const size_t c = cs[k];
              if (ss[si] && c > ss[si])
                {
                  printf (" %5s", "-");
                  continue;
                }
              const size_t reps
                  = ALONE_BINS / (n * c) ? ALONE_BINS / (n * c) : 1;
              const ptrdiff_t row  = ss[si] ? (ptrdiff_t)ss[si] : (ptrdiff_t)c;
              const size_t    need = (n - 1) * (size_t)row + c;
              double          t[2][MANY_IT];
              for (int r = 0; r < MANY_IT; r++)
                for (int v = 0; v < 2; v++)
                  {
                    /* Packed, one at a time is the alone branch itself;
                       CF64 never takes it, so it is the caller's loop. */
                    const int loop    = v && (ss[si] || ty);
                    f->many_alone     = v && !loop ? c : 0;
                    const uint64_t t0 = jm_bench_now_ns ();
                    for (size_t q = 0; q < reps; q++)
                      for (size_t k = 0; k < (loop ? c : 1); k++)
                        {
                          const size_t m = loop ? 1 : c;
                          if (ty)
                            dp_fft_execute_many_cf64 (f, x64 + k, n, m, row, 1,
                                                      NULL, o64 + k, row, 1,
                                                      need);
                          else
                            dp_fft_execute_many_cf32 (f, x32 + k, n, m, row, 1,
                                                      NULL, o32 + k, row, 1,
                                                      need);
                        }
                    t[v][r] = jm_bench_elapsed_sec (t0, jm_bench_now_ns ());
                  }
              printf (" %5.2f", dp_bench_min (t[1], MANY_IT)
                                    / dp_bench_min (t[0], MANY_IT));
            }
          printf ("\n");
          dp_fft_destroy (f);
        }
done:
  free (x32);
  free (o32);
  free (x64);
  free (o64);
  return 1;
}

/* The loop execute_many replaces: gather one column, transform it. */
static void
columns_by_hand (dp_fft_state_t *f, const float _Complex *g, size_t len,
                 size_t cols, size_t width, float _Complex *seq,
                 float _Complex *out)
{
  const size_t n = f->n;
  for (size_t c = 0; c < cols; c++)
    {
      for (size_t j = 0; j < len; j++)
        seq[j] = g[j * width + c];
      memset (seq + len, 0, (n - len) * sizeof *seq);
      dp_fft_execute_cf32 (f, seq, n, out + c * n, n);
    }
}

static void
bench_many (jm_bench_t *b)
{
  static double t[8][MANY_IT];
  char          name[96];

  /* rows and columns of a 256 x 4096 grid */
  const size_t    R = 256, W = 4096;
  float _Complex *g   = malloc (R * W * sizeof *g);
  float _Complex *o   = malloc (R * W * sizeof *o);
  float _Complex *seq = malloc (W * sizeof *seq);
  for (size_t i = 0; i < R * W; i++)
    g[i] = (float)(i % 97) - 48.0f + I * (float)(i % 89);
  dp_fft_state_t *fw = dp_fft_create (W, FFT_FORWARD, 1);
  dp_fft_state_t *fr = dp_fft_create (R, FFT_FORWARD, 1);

  MANY_TIME (t[0], for (size_t k = 0; k < R; k++)
                       dp_fft_execute_cf32 (fw, g + k * W, W, o + k * W, W));
  MANY_TIME (t[1], dp_fft_execute_many_cf32 (fw, g, W, R, 1, (ptrdiff_t)W,
                                             NULL, o, 1, (ptrdiff_t)W, R * W));
  MANY_TIME (t[2], columns_by_hand (fr, g, R, W, W, seq, o));
  MANY_TIME (t[3], dp_fft_execute_many_cf32 (fr, g, R, W, (ptrdiff_t)W, 1,
                                             NULL, o, 1, (ptrdiff_t)R, R * W));
  dp_bench_record (b, "many_rows_loop[256x4096]", t[0], MANY_IT, R * W, "bin");
  dp_bench_record (b, "many_rows[256x4096]", t[1], MANY_IT, R * W, "bin");
  dp_bench_record (b, "many_cols_loop[256x4096]", t[2], MANY_IT, R * W, "bin");
  dp_bench_record (b, "many_cols[256x4096]", t[3], MANY_IT, R * W, "bin");

  /* weights on the columns: what applying them during the gather adds */
  float _Complex *w = malloc (R * sizeof *w);
  for (size_t j = 0; j < R; j++)
    w[j] = cexpf (-I * 0.001f * (float)(j * j));
  MANY_TIME (t[4], dp_fft_execute_many_cf32 (fr, g, R, W, (ptrdiff_t)W, 1, w,
                                             o, 1, (ptrdiff_t)R, R * W));
  dp_bench_record (b, "many_cols_weighted[256x4096]", t[4], MANY_IT, R * W,
                   "bin");
  printf ("\n  execute_many over the loop it replaces (256 x 4096):\n"
          "    rows %.2fx   columns %.2fx   weighting the columns adds "
          "%.0f%%\n",
          dp_bench_min (t[0], MANY_IT) / dp_bench_min (t[1], MANY_IT),
          dp_bench_min (t[2], MANY_IT) / dp_bench_min (t[3], MANY_IT),
          100.0
              * (dp_bench_min (t[4], MANY_IT) / dp_bench_min (t[3], MANY_IT)
                 - 1.0));
  dp_fft_destroy (fw);
  dp_fft_destroy (fr);

  /* #3746's refinement: N_s = 64 chirps of 800 samples, fast time padded
     to 1024, slow time to 128; a band of 2K + 1 = 17 columns against all
     1024. */
  {
    const size_t    NS = 64, NF = 800, PF = 1024, PS = 128, BAND = 17;
    float _Complex *cap  = malloc (NS * NF * sizeof *cap);
    float _Complex *spec = malloc (NS * PF * sizeof *spec);
    float _Complex *surf = malloc (PF * PS * sizeof *surf);
    for (size_t i = 0; i < NS * NF; i++)
      cap[i] = (float)(i % 61) - 30.0f + I * (float)(i % 53);
    dp_fft_state_t *ff = dp_fft_create (PF, FFT_FORWARD, 1);
    dp_fft_state_t *fs = dp_fft_create (PS, FFT_FORWARD, 1);
    MANY_TIME (t[5], {
      dp_fft_execute_many_cf32 (ff, cap, NF, NS, 1, (ptrdiff_t)NF, NULL, spec,
                                1, (ptrdiff_t)PF, NS * PF);
      dp_fft_execute_many_cf32 (fs, spec, NS, PF, (ptrdiff_t)PF, 1, NULL, surf,
                                1, (ptrdiff_t)PS, PF * PS);
    });
    MANY_TIME (t[6], {
      dp_fft_execute_many_cf32 (ff, cap, NF, NS, 1, (ptrdiff_t)NF, NULL, spec,
                                1, (ptrdiff_t)PF, NS * PF);
      dp_fft_execute_many_cf32 (fs, spec + 400, NS, BAND, (ptrdiff_t)PF, 1,
                                NULL, surf, 1, (ptrdiff_t)PS, BAND * PS);
    });
    MANY_TIME (t[7], dp_fft_execute_many_cf32 (fs, spec + 400, NS, BAND,
                                               (ptrdiff_t)PF, 1, NULL, surf, 1,
                                               (ptrdiff_t)PS, BAND * PS));
    dp_bench_record (b, "many_refine_full[64x800]", t[5], MANY_IT, PF * PS,
                     "bin");
    dp_bench_record (b, "many_refine_band17[64x800]", t[6], MANY_IT, BAND * PS,
                     "bin");
    printf ("  refinement, 64 x 800 padded to 128 x 1024: all columns over "
            "a 17-column band\n    %.2fx with the row stage in both, "
            "%.1fx on the slow-time stage alone\n",
            dp_bench_min (t[5], MANY_IT) / dp_bench_min (t[6], MANY_IT),
            (dp_bench_min (t[5], MANY_IT) - dp_bench_min (t[6], MANY_IT)
             + dp_bench_min (t[7], MANY_IT))
                / dp_bench_min (t[7], MANY_IT));
    dp_fft_destroy (ff);
    dp_fft_destroy (fs);
    free (cap);
    free (spec);
    free (surf);
  }

  /* The same band at the matrix DFT's refinement shape: a 128 x 256
     section padded to 256 x 512, row FFTs then 17 columns. It sits beside
     dft_matrix's execute[128x256,...] rows, the comparison the matrix DFT
     guide's choice is drawn from. */
  {
    const size_t    NS = 128, NF = 256, PF = 512, PS = 256, BAND = 17;
    float _Complex *cap  = malloc (NS * NF * sizeof *cap);
    float _Complex *spec = malloc (NS * PF * sizeof *spec);
    float _Complex *surf = malloc (BAND * PS * sizeof *surf);
    for (size_t i = 0; i < NS * NF; i++)
      cap[i] = (float)(i % 61) - 30.0f + I * (float)(i % 53);
    dp_fft_state_t *ff = dp_fft_create (PF, FFT_FORWARD, 1);
    dp_fft_state_t *fs = dp_fft_create (PS, FFT_FORWARD, 1);
    MANY_TIME (t[6], {
      dp_fft_execute_many_cf32 (ff, cap, NF, NS, 1, (ptrdiff_t)NF, NULL, spec,
                                1, (ptrdiff_t)PF, NS * PF);
      dp_fft_execute_many_cf32 (fs, spec + PF / 2 - BAND / 2, NS, BAND,
                                (ptrdiff_t)PF, 1, NULL, surf, 1, (ptrdiff_t)PS,
                                BAND * PS);
    });
    dp_bench_record (b, "many_refine_band17[128x256]", t[6], MANY_IT,
                     BAND * PS, "bin");
    dp_fft_destroy (ff);
    dp_fft_destroy (fs);
    free (cap);
    free (spec);
    free (surf);
  }

  /* the gather width, at lengths either side of the cache boundary: 512
     columns of a len-n grid, every width from 1 to 64; the table prints
     after the rows, so the rows' own lines do not interleave with it */
  static const size_t widths[] = { 1, 2, 4, 8, 16, 32, 64 };
  static const size_t lens[]   = { 256, 1024, 4096, 16384, 65536 };
  enum
  {
    NT = sizeof widths / sizeof *widths,
    NL = sizeof lens / sizeof *lens
  };
  static double ns[NL][NT];
  size_t        pick[NL];
  const size_t  C = 512;
  for (size_t li = 0; li < NL; li++)
    {
      const size_t    n  = lens[li];
      float _Complex *gg = malloc (n * C * sizeof *gg);
      float _Complex *oo = malloc (n * C * sizeof *oo);
      for (size_t i = 0; i < n * C; i++)
        gg[i] = (float)(i % 31) + I * (float)(i % 29);
      dp_fft_state_t *f = dp_fft_create (n, FFT_FORWARD, 1);
      pick[li]          = f->many_gather;
      for (size_t k = 0; k < NT; k++)
        {
          double tt[MANY_IT];
          f->many_gather = widths[k]; /* the tests' override, field-level */
          MANY_TIME (tt, dp_fft_execute_many_cf32 (f, gg, n, C, (ptrdiff_t)C,
                                                   1, NULL, oo, 1,
                                                   (ptrdiff_t)n, n * C));
          (void)snprintf (name, sizeof name, "many_cols_gather%zu[n=%zu]",
                          widths[k], n);
          dp_bench_record (b, name, tt, MANY_IT, n * C, "bin");
          ns[li][k] = dp_bench_min (tt, MANY_IT) / (double)(n * C) * 1e9;
        }
      dp_fft_destroy (f);
      free (gg);
      free (oo);
    }
  printf ("\n  columns by gather width (ns/bin), 512 columns; * is the width "
          "dp_fft_create picks:\n    %-7s",
          "n");
  for (size_t k = 0; k < NT; k++)
    printf ("  %6zu ", widths[k]);
  printf ("\n");
  for (size_t li = 0; li < NL; li++)
    {
      printf ("    %-7zu", lens[li]);
      for (size_t k = 0; k < NT; k++)
        printf ("  %6.3f%s", ns[li][k], widths[k] == pick[li] ? "*" : " ");
      printf ("\n");
    }

  free (g);
  free (o);
  free (seq);
  free (w);
}

int
main (void)
{
  jm_bench_t      _bench = { 0 };
  uint64_t        t0, t1;
  static double   t[N_CFG][ITERATIONS];
  dp_fft_state_t *plan[N_SIZE] = { 0 };
  const size_t    n_max        = sizes[N_SIZE - 1];
  /* DP_FFT_SPLIT_SWEEP=1: the split sweep alone, nothing recorded */
  if (bench_split_sweep ())
    return 0;
  /* DP_FFT_ALONE_SWEEP=1: DP_FFT_MANY_ALONE's sweep alone */
  if (bench_alone_sweep ())
    return 0;
  float _Complex  *in32 = NULL, *out32 = NULL;
  double _Complex *in64 = NULL, *out64 = NULL;
  int16_t         *in16 = NULL;
  int8_t          *in8  = NULL;
  char             name[64];

  in32  = malloc (n_max * sizeof *in32);
  out32 = malloc (n_max * sizeof *out32);
  in64  = malloc (n_max * sizeof *in64);
  out64 = malloc (n_max * sizeof *out64);
  in16  = malloc (2 * n_max * sizeof *in16);
  in8   = malloc (2 * n_max * sizeof *in8);
  if (!in32 || !out32 || !in64 || !out64 || !in16 || !in8)
    return 1;

  /* A two-tone input rather than a constant: the transform's cost does not
     depend on the data, but a denormal-producing input would, and zeros
     invite one. */
  for (size_t i = 0; i < n_max; i++)
    {
      const double re
          = cos (0.031 * (double)i) + 0.5 * cos (0.211 * (double)i);
      const double im
          = sin (0.031 * (double)i) + 0.5 * sin (0.211 * (double)i);
      in32[i]         = (float _Complex) (re + im * I);
      in64[i]         = re + im * I;
      in16[2 * i]     = (int16_t)(re * 8000.0);
      in16[2 * i + 1] = (int16_t)(im * 8000.0);
      in8[2 * i]      = (int8_t)(re * 40.0);
      in8[2 * i + 1]  = (int8_t)(im * 40.0);
    }

  for (int s = 0; s < N_SIZE; s++)
    {
      plan[s] = dp_fft_create (sizes[s], FFT_FORWARD, 1);
      if (!plan[s])
        return 1;
    }

  printf ("=== fft (forward, single-threaded) ===\n");
  printf ("%d rounds, min over rounds\n\n", ITERATIONS);

  DP_BENCH_SETTLE (
      dp_fft_execute_cf32 (plan[0], in32, sizes[0], out32, sizes[0]));

  /* Rounds outside, (size, format) inside: every number here is read
     against another one -- format against format at one size, size
     against size at one format -- so no configuration may own the ramp. */
  for (int r = 0; r < ITERATIONS; r++)
    for (int s = 0; s < N_SIZE; s++)
      for (int k = 0; k < N_KIND; k++)
        {
          const size_t n = sizes[s];
          t0             = jm_bench_now_ns ();
          switch (k)
            {
            case CFG_CF32:
              dp_fft_execute_cf32 (plan[s], in32, n, out32, n);
              break;
            case CFG_CF64:
              dp_fft_execute_cf64 (plan[s], in64, n, out64, n);
              break;
            case CFG_INPLACE:
              dp_fft_execute_inplace_cf32 (plan[s], in32, n, out32, n);
              break;
            case CFG_CI16:
              dp_fft_execute_ci16 (plan[s], in16, n, out32);
              break;
            case CFG_CI8:
              dp_fft_execute_ci8 (plan[s], in8, n, out32);
              break;
            default:
              break;
            }
          t1                   = jm_bench_now_ns ();
          t[s * N_KIND + k][r] = jm_bench_elapsed_sec (t0, t1);
        }

  for (int s = 0; s < N_SIZE; s++)
    for (int k = 0; k < N_KIND; k++)
      {
        (void)snprintf (name, sizeof name, "execute_%s[n=%zu]", kind_name[k],
                        sizes[s]);
        dp_bench_record (&_bench, name, t[s * N_KIND + k], ITERATIONS,
                         sizes[s], "bin");
      }

  printf ("\n  per-bin cost against log2(N) -- flat means N log N holds:\n");
  for (int s = 0; s < N_SIZE; s++)
    {
      const double sec = dp_bench_min (t[s * N_KIND + CFG_CF32], ITERATIONS);
      printf ("    n=%-6zu  %6.3f ns/bin   %6.4f ns/bin/stage\n", sizes[s],
              sec / (double)sizes[s] * 1e9,
              sec / (double)sizes[s] / log2 ((double)sizes[s]) * 1e9);
    }

  printf ("\n  input format over cf32, at each size:\n");
  printf ("    %-8s", "n");
  for (int k = 1; k < N_KIND; k++)
    printf ("  %14s", kind_name[k]);
  printf ("\n");
  for (int s = 0; s < N_SIZE; s++)
    {
      printf ("    %-8zu", sizes[s]);
      for (int k = 1; k < N_KIND; k++)
        printf ("  %13.2fx",
                dp_bench_min (t[s * N_KIND + k], ITERATIONS)
                    / dp_bench_min (t[s * N_KIND + CFG_CF32], ITERATIONS));
      printf ("\n");
    }
  printf ("  Read these DOWN the column, not across one row. At small N\n"
          "  the per-call overhead is a large share of every face, which\n"
          "  compresses each multiple toward 1.00x and hides the format's\n"
          "  own cost; the bottom row is the one where the transform is\n"
          "  paying for itself and the difference is the format.\n");

  /* One 1,024-point cf32 transform, out of place: the comparison row for the
     matrix DFT's dot-row kernel. The L = 800 dot rows are compared against
     this one by zero-padding 800 to 1,024. No size in the sweep above is
     1,024, so this is the only row that times a single transform at that
     length. Timed before the buffers below are freed: it reads in32. */
  {
    const size_t    n1 = 1024;
    dp_fft_state_t *p1 = dp_fft_create (n1, FFT_FORWARD, 1);
    float _Complex *xi = malloc (n1 * sizeof *xi);
    float _Complex *yo = malloc (n1 * sizeof *yo);
    static double   t1024[ITERATIONS];
    if (!p1 || !xi || !yo)
      return 1;
    for (size_t i = 0; i < n1; i++)
      xi[i] = in32[i];
    DP_BENCH_SETTLE (dp_fft_execute_cf32 (p1, xi, n1, yo, n1));
    for (int r = 0; r < ITERATIONS; r++)
      {
        const uint64_t a = jm_bench_now_ns ();
        dp_fft_execute_cf32 (p1, xi, n1, yo, n1);
        const uint64_t b = jm_bench_now_ns ();
        t1024[r]         = jm_bench_elapsed_sec (a, b);
      }
    dp_bench_record (&_bench, "execute_cf32[n=1024]", t1024, ITERATIONS, n1,
                     "bin");
    dp_fft_destroy (p1);
    free (xi);
    free (yo);
  }
  for (int s = 0; s < N_SIZE; s++)
    dp_fft_destroy (plan[s]);
  free (in32);
  free (out32);
  free (in64);
  free (out64);
  free (in16);
  free (in8);
  bench_many (&_bench);
  bench_lengths (&_bench);
  bench_window (&_bench);
  bench_short_cols (&_bench);
  bench_few_cols (&_bench);
  bench_one_col (&_bench);
  bench_threads (&_bench);
  jm_bench_write_json (&_bench, "fft");
  return 0;
}
