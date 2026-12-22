/**
 * @file threads_two_pass.c
 * @brief A call of two FFT batches, one worth splitting and one not, timed
 *        with the threads on both, on the first alone and on neither.
 *
 * The worked example of docs/guide/threads.md ("Two passes, one of them too
 * small"), and the bench row many_refine_band17[64x800] taken apart (#3812):
 * 64 rows of 800 samples padded to 1024 bins, then 17 neighboring columns of
 * the result, 64 samples padded to 128 bins. The rows are most of the work.
 * The band is about 2 us, so a split of it can only add the wakes.
 *
 *   call     the whole call, back to back, for each thread count and each
 *            arrangement: least, median and 90th percentile
 *   wake     a quarter of the rows run twice by each thread inside one
 *            dp_pool_run(): what a thread's first run costs over its second
 *   pinned   the same quarter on each processor in turn, warm (Linux): a
 *            processor with slower cores shows here
 *
 * No time is asserted. --check, which CTest runs, holds what the timings
 * stand on: every arrangement gives the bytes of one thread, and each batch
 * ran in the shares its label says.
 *
 * Run with no argument for the timings, --emit for the same as one JSON
 * document on stdout (docs/guide/threads-measurements/record.py keeps it), or
 * --check.
 */
#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE /* sched_setaffinity */
#endif
#include "doppler/dp_complex.h"
#include "doppler/dp_parallel.h"
#include "doppler/fft/fft_core.h"
#include "dp_test.h"
#include "jm_bench.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __linux__
#include <sched.h>
#endif

enum
{
  ROWS    = 64,
  SAMPLES = 800,
  BINS    = 1024,
  PAD     = 128,
  BAND    = 17,
  FIRST   = 400, /* the band's first bin */
  QUARTER = ROWS / 4,
  WARM    = 40,
  CALLS   = 640
};

static int emit; /* the timings as JSON, not as lines */

static float _Complex cap[ROWS * SAMPLES], spec[ROWS * BINS];
static float _Complex band[BAND * PAD];

static void
rows_pass (dp_fft_state_t *f, size_t first, size_t count)
{
  DP_CHECK (dp_fft_execute_many_cf32 (f, cap + first * SAMPLES, SAMPLES, count,
                                      1, SAMPLES, NULL, spec + first * BINS, 1,
                                      BINS, count * BINS)
            == count * BINS);
}

static void
band_pass (dp_fft_state_t *f)
{
  DP_CHECK (dp_fft_execute_many_cf32 (f, spec + FIRST, ROWS, BAND, BINS, 1,
                                      NULL, band, 1, PAD, BAND * PAD)
            == BAND * PAD);
}

static int
by_value (const void *a, const void *b)
{
  const double x = *(const double *)a, y = *(const double *)b;
  return (x > y) - (x < y);
}

/* The p quantile of v, which it sorts. */
static double
quantile (double *v, size_t n, double p)
{
  qsort (v, n, sizeof *v, by_value);
  return v[(size_t)(p * (double)(n - 1))];
}

static double
us_since (uint64_t t0)
{
  return 1e6 * jm_bench_elapsed_sec (t0, jm_bench_now_ns ());
}

/* The call at `threads`, with the band on `band_threads`; prints one row. */
static void
time_call (int threads, int band_threads, int calls)
{
  static double   t[CALLS];
  dp_fft_state_t *fr = dp_fft_create (BINS, -1, threads);
  dp_fft_state_t *fb = dp_fft_create (PAD, -1, band_threads);
  if (!fr || !fb)
    {
      DP_CHECK (fr && fb);
      return;
    }
  for (int c = -WARM; c < calls; c++)
    {
      const uint64_t t0 = jm_bench_now_ns ();
      rows_pass (fr, 0, ROWS);
      band_pass (fb);
      if (c >= 0)
        t[c] = us_since (t0);
    }
  const double least = quantile (t, (size_t)calls, 0.0);
  const double mid   = quantile (t, (size_t)calls, 0.5);
  const double p90   = quantile (t, (size_t)calls, 0.9);
  if (emit)
    printf ("%s{\"threads\": %d, \"band_threads\": %d, \"least_us\": %.1f, "
            "\"median_us\": %.1f, \"p90_us\": %.1f, \"row_shares\": %zu, "
            "\"band_shares\": %zu}",
            threads == 1 ? "" : ", ", threads, band_threads, least, mid, p90,
            fr->last_shares, fb->last_shares);
  else
    printf ("  %2d threads, band on %2d: least %6.1f  median %6.1f  p90 %6.1f "
            "us  (shares %zu + %zu)\n",
            threads, band_threads, least, mid, p90, fr->last_shares,
            fb->last_shares);
  dp_fft_destroy (fr);
  dp_fft_destroy (fb);
}

/* ── the first run after a wake ────────────────────────────────────────── */

static _Thread_local int is_caller;

typedef struct
{
  dp_fft_state_t *engine[4];
  double          us[4][2];
  int             caller[4];
} twice_t;

static void
twice_body (size_t i, void *ctx)
{
  twice_t *w   = (twice_t *)ctx;
  w->caller[i] = is_caller;
  for (int k = 0; k < 2; k++)
    {
      const uint64_t t0 = jm_bench_now_ns ();
      (void)dp_fft_execute_many_cf32 (
          w->engine[i], cap + i * QUARTER * SAMPLES, SAMPLES, QUARTER, 1,
          SAMPLES, NULL, spec + i * QUARTER * BINS, 1, BINS, QUARTER * BINS);
      w->us[i][k] = us_since (t0);
    }
}

static void
time_wake (void)
{
  static double t[2][2][4 * CALLS]; /* helper or caller, first or second */
  size_t        n[2] = { 0, 0 };
  twice_t       w;
  dp_pool_t    *pool = dp_pool_create (4);
  is_caller          = 1;
  for (int i = 0; i < 4; i++)
    w.engine[i] = dp_fft_create (BINS, -1, 1);
  if (!pool || !w.engine[0] || !w.engine[1] || !w.engine[2] || !w.engine[3])
    {
      DP_CHECK_MSG (0, "a pool and four engines");
      return;
    }
  for (int c = -WARM; c < CALLS; c++)
    {
      dp_pool_run (pool, 4, twice_body, &w);
      for (int i = 0; c >= 0 && i < 4; i++)
        {
          const int who     = w.caller[i];
          t[who][0][n[who]] = w.us[i][0];
          t[who][1][n[who]] = w.us[i][1];
          n[who]++;
        }
    }
  for (int who = 1; who >= 0; who--)
    {
      /* A thread that never took an item has no time to state. */
      const double first  = n[who] ? quantile (t[who][0], n[who], 0.5) : 0.0;
      const double second = n[who] ? quantile (t[who][1], n[who], 0.5) : 0.0;
      if (emit)
        printf ("%s\"%s\": {\"first_us\": %.1f, \"second_us\": %.1f, "
                "\"items\": %zu}",
                who ? "" : ", ", who ? "caller" : "helper", first, second,
                n[who]);
      else
        printf ("  %s: first run %.1f, second %.1f us (median of %zu)\n",
                who ? "the caller" : "a helper  ", first, second, n[who]);
    }
  for (int i = 0; i < 4; i++)
    dp_fft_destroy (w.engine[i]);
  dp_pool_destroy (pool);
}

/* ── one processor at a time ───────────────────────────────────────────── */

static void
time_pinned (void)
{
#ifdef __linux__
  static double   t[CALLS];
  cpu_set_t       all, one;
  dp_fft_state_t *f = dp_fft_create (BINS, -1, 1);
  if (!f || sched_getaffinity (0, sizeof all, &all) != 0)
    {
      DP_CHECK_MSG (0, "an engine and this thread's processors");
      dp_fft_destroy (f);
      return;
    }
  int shown = 0;
  if (!emit)
    printf ("  by processor, us:");
  for (int c = 0; c < CPU_SETSIZE; c++)
    {
      if (!CPU_ISSET (c, &all))
        continue;
      CPU_ZERO (&one);
      CPU_SET (c, &one);
      if (sched_setaffinity (0, sizeof one, &one) != 0)
        continue;
      for (int r = -CALLS; r < CALLS; r++)
        {
          const uint64_t t0 = jm_bench_now_ns ();
          rows_pass (f, 0, QUARTER);
          if (r >= 0)
            t[r] = us_since (t0);
        }
      printf (emit ? "%s%.1f" : "%s %.1f", emit && shown++ ? ", " : "",
              quantile (t, CALLS, 0.5));
    }
  if (!emit)
    printf ("\n");
  (void)sched_setaffinity (0, sizeof all, &all);
  dp_fft_destroy (f);
#else
  if (!emit)
    printf ("  by processor: Linux only\n");
#endif
}

/* ── what the timings stand on ─────────────────────────────────────────── */

static int
check (void)
{
  static float _Complex want[BAND * PAD];
  dp_fft_state_t *fr = dp_fft_create (BINS, -1, 1);
  dp_fft_state_t *fb = dp_fft_create (PAD, -1, 1);
  DP_REQUIRE (fr && fb);
  rows_pass (fr, 0, ROWS);
  band_pass (fb);
  memcpy (want, band, sizeof want);
  dp_fft_destroy (fr);
  for (int t = 2; t <= 8; t *= 2)
    {
      fr                      = dp_fft_create (BINS, -1, t);
      dp_fft_state_t *fb_many = dp_fft_create (PAD, -1, t);
      DP_REQUIRE (fr && fb_many);
      for (int split = 0; split < 2; split++)
        {
          dp_fft_state_t *f = split ? fb_many : fb;
          memset (spec, 0, sizeof spec);
          memset (band, 0, sizeof band);
          rows_pass (fr, 0, ROWS);
          band_pass (f);
          DP_CHECK_MSG (memcmp (band, want, sizeof want) == 0,
                        "every arrangement gives the bytes of one thread");
          DP_CHECK_MSG (fr->last_shares == (size_t)t, "the rows are split");
          /* 17 columns are four groups of four, so four shares at most */
          DP_CHECK_MSG (f->last_shares == (split ? (t < 4 ? 2u : 4u) : 1u),
                        "the band is split only when its object is");
        }
      dp_fft_destroy (fr);
      dp_fft_destroy (fb_many);
    }
  dp_fft_destroy (fb);
  return 0;
}

/* Every arrangement, one thread first. */
static void
time_calls (void)
{
  const int all = dp_cpu_count ();
  time_call (1, 1, CALLS);
  for (int t = 2; t <= all; t = t < 8 && 2 * t <= all ? 2 * t
                                : t < all             ? all
                                                      : all + 1)
    {
      time_call (t, t, CALLS);
      time_call (t, 1, CALLS);
    }
}

int
main (int argc, char **argv)
{
  const char *mode = argc > 1 ? argv[1] : "";
  emit             = strcmp (mode, "--emit") == 0;
  for (size_t i = 0; i < ROWS * SAMPLES; i++)
    cap[i] = (float)(i % 61) - 30.0f + I * (float)(i % 53);
  DP_CHECK (check () == 0);
  if (emit)
    {
      printf ("{\"schema\": 1, \"rows\": %d, \"bins\": %d, \"band\": %d, "
              "\"pad\": %d, \"calls\": %d, \"call\": [",
              ROWS, BINS, BAND, PAD, CALLS);
      time_calls ();
      printf ("], \"wake\": {");
      time_wake ();
      printf ("}, \"pinned_us\": [");
      time_pinned ();
      printf ("]}\n");
      DP_TEST_EMIT_END ("threads_two_pass");
    }
  if (strcmp (mode, "--check") != 0)
    {
      printf ("%d rows of %d in %d bins, then %d columns in %d bins; %d "
              "calls back to back\n",
              ROWS, SAMPLES, BINS, BAND, PAD, CALLS);
      time_calls ();
      printf ("a quarter of the rows, twice inside one dp_pool_run()\n");
      time_wake ();
      printf ("a quarter of the rows, warm, pinned\n");
      time_pinned ();
    }
  DP_TEST_END ("threads_two_pass");
}
