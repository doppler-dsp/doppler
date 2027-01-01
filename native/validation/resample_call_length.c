/**
 * @file resample_call_length.c
 * @brief What an input sample costs by the length of the call that brings it.
 *
 * The half-band decimators, and on x86-64 the interpolator, read a long call
 * in blocks and a short one from their ring (hbdecim_private.h). The table
 * shows where the one begins and what it is worth, for an odd and an even
 * filter length and the half-bands' usual 19 taps. The lengths take turns,
 * pass by pass, and a figure is the fastest pass.
 *
 * It uses no call that a release before the blocks lacks, so the same file
 * built against an older tree gives the figures to compare with. To find where
 * blocks begin to pay on a processor, build it with DP_HB_RUN_MIN and
 * INTERP_RUN_MIN at 1 and compare that table with the tree's.
 *
 *   validate_resample_call_length            the table
 *   validate_resample_call_length --check    one short pass, and that a length
 *                                            changes no output
 */
#include "doppler/hbdecim/hbdecim_core.h"
#include "doppler/hbdecim/hbdecim_r2c_core.h"
#include "doppler/resamp/resamp_core.h"
#include "dp_long_call_test.h"
#include "dp_test.h"
#include "jm_bench.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define N 4096u
#define ARMS 16u

static const size_t TAPS[]   = { 19, 63, 64 };
static const size_t LENGTH[] = { 1, 2, 8, 16, 32, 64, 128, 256, 512, N };
#define COUNT(a) (sizeof (a) / sizeof *(a))

static float _Complex x[N], out[2 * N + 8], ref[2 * N + 8];
static float xr[N], h[ARMS * 64];

static size_t
on_hb (void *o, size_t at, size_t n, float _Complex *y)
{
  return dp_hbdecim_execute (o, x + at, n, y, 2 * n + 1);
}

static size_t
on_r2 (void *o, size_t at, size_t n, float _Complex *y)
{
  return dp_hbdecim_r2c_execute (o, xr + at, n, y, 2 * n + 1);
}

static size_t
on_up (void *o, size_t at, size_t n, float _Complex *y)
{
  return dp_resamp_execute (o, x + at, n, y, 2 * n + 1);
}

/* N samples in calls of @p n, @p reps times; the outputs of the first. */
static int
table (const char *name, size_t taps, void *o,
       size_t (*run) (void *, size_t, size_t, float _Complex *),
       void (*reset) (void *), int passes, int reps)
{
  double best[COUNT (LENGTH)];
  size_t nref = 0;
  DP_REQUIRE (o != NULL);
  for (int p = 0; p < passes; p++)
    for (size_t k = 0; k < COUNT (LENGTH); k++)
      {
        size_t got = 0;
        reset (o);
        const uint64_t t0 = jm_bench_now_ns ();
        for (int r = 0; r < reps; r++)
          {
            got = 0;
            for (size_t at = 0; at < N; at += LENGTH[k])
              got += run (o, at, LENGTH[k], out + got);
          }
        const double ns = 1e9 * jm_bench_elapsed_sec (t0, jm_bench_now_ns ())
                          / (N * (double)reps);
        best[k]         = p == 0 || ns < best[k] ? ns : best[k];
        /* A length changes no bit of the output. */
        if (p == 0 && k == 0)
          {
            nref = got;
            memcpy (ref, out, sizeof ref);
          }
        DP_CHECK (got > 0 && got == nref
                  && memcmp (out, ref, got * sizeof *out) == 0);
      }
  printf ("| %-22s | %4zu |", name, taps);
  for (size_t k = 0; k < COUNT (LENGTH); k++)
    printf (" %5.2f |", best[k]);
  puts ("");
  return 0;
}

static void
hb_reset (void *o)
{
  dp_hbdecim_reset (o);
}
static void
r2_reset (void *o)
{
  dp_hbdecim_r2c_reset (o);
}
static void
up_reset (void *o)
{
  dp_resamp_reset (o);
}

int
main (int argc, char **argv)
{
  const int check  = argc > 1 && strcmp (argv[1], "--check") == 0;
  const int passes = check ? 1 : 60, reps = check ? 1 : 10;
  uint32_t  rng = 4295u;
  long_call_fill ((float *)x, 2u * N, &rng);
  long_call_fill (xr, N, &rng);
  long_call_fill (h, COUNT (h), &rng);
  printf ("ns an input sample, by the samples a call\n\n"
          "| %-22s | taps |",
          "object");
  for (size_t k = 0; k < COUNT (LENGTH); k++)
    printf (" %5zu |", LENGTH[k]);
  puts ("");
  for (size_t t = 0; t < COUNT (TAPS); t++)
    {
      dp_hbdecim_state_t     *hb = dp_hbdecim_create (TAPS[t], h);
      dp_hbdecim_r2c_state_t *r2 = dp_hbdecim_r2c_create (TAPS[t], h);
      dp_resamp_state_t *up = dp_resamp_create_custom (ARMS, TAPS[t], h, 2.0);
      DP_REQUIRE (
          !table ("half-band", TAPS[t], hb, on_hb, hb_reset, passes, reps));
      DP_REQUIRE (!table ("half-band, real input", TAPS[t], r2, on_r2,
                          r2_reset, passes, reps));
      DP_REQUIRE (!table ("interpolator, rate 2", TAPS[t], up, on_up, up_reset,
                          passes, reps));
      dp_hbdecim_destroy (hb);
      dp_hbdecim_r2c_destroy (r2);
      dp_resamp_destroy (up);
    }
  DP_TEST_END ("validate_resample_call_length");
}
