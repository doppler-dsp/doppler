/* bench_lo_core.c — the integer-NCO carrier oscillator.
 *
 * Benchmarks the three ways to generate a phasor stream, and one to use it:
 *   step   — inline single-sample dp_lo_step()      (tracking-loop hot path)
 *   steps  — block dp_lo_steps()                     (bulk synthesis, SIMD)
 *   mix_down — a block times the conjugate LO    (a DSSS code period)
 *   cexpf  — double-phase accumulator + cexpf()   (the baseline lo replaces)
 *
 * The point of the integer NCO is that step is at least as fast as the
 * cexpf baseline (usually much faster — a LUT load vs a transcendental)
 * AND has bounded, predictable phase; this bench captures the throughput.
 */
#include "doppler/dp_complex.h"
#include "doppler/lo/lo_core.h"
#include "jm_bench.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#define BENCH_N 65536
#define ITERATIONS 200

static void
report (const char *name, const double *times)
{
  double s = 0.0;
  for (int r = 0; r < ITERATIONS; r++)
    s += times[r];
  printf ("  %-8s %8.1f MSa/s\n", name,
          (double)BENCH_N / (s / ITERATIONS) / 1e6);
}

int
main (void)
{
  float _Complex *out = malloc (BENCH_N * sizeof (*out));
  if (!out)
    {
      fprintf (stderr, "OOM\n");
      return 1;
    }

  uint64_t   t0, t1;
  jm_bench_t _bench = { 0 };

  printf ("=== lo benchmark ===\n");
  printf ("block = %d samples,  %d iterations\n\n", BENCH_N, ITERATIONS);

  /* --- step: inline single-sample dp_lo_step() (the loop hot path) --- */
  {
    dp_lo_state_t  s;
    volatile float sink = 0.0f;
    dp_lo_init (&s, 0.123);
    for (int i = 0; i < 16; i++)
      sink += crealf (dp_lo_step (&s)); /* warmup */

    double times[ITERATIONS];
    for (int r = 0; r < ITERATIONS; r++)
      {
        t0 = jm_bench_now_ns ();
        for (int i = 0; i < BENCH_N; i++)
          out[i] = dp_lo_step (&s);
        t1 = jm_bench_now_ns ();
        sink += crealf (out[BENCH_N - 1]);
        times[r] = jm_bench_elapsed_sec (t0, t1);
      }
    jm_bench_add_unit (&_bench, "step", times, ITERATIONS, BENCH_N,
                       JM_BENCH_SAMPLE);
    report ("step", times);
    (void)sink;
  }

  /* --- steps: block generator (SIMD bulk path) --- */
  {
    dp_lo_state_t *lo = dp_lo_create (0.123);
    dp_lo_steps (lo, 16, out, 16); /* warmup */

    double times[ITERATIONS];
    for (int r = 0; r < ITERATIONS; r++)
      {
        t0 = jm_bench_now_ns ();
        dp_lo_steps (lo, BENCH_N, out, BENCH_N);
        t1       = jm_bench_now_ns ();
        times[r] = jm_bench_elapsed_sec (t0, t1);
      }
    jm_bench_add_unit (&_bench, "steps", times, ITERATIONS, BENCH_N,
                       JM_BENCH_SAMPLE);
    report ("steps", times);
    dp_lo_destroy (lo);
  }

  /* --- mix_down: one code period of the CCSDS 415.1 forward link at 11 MSa/s
     and 2.2 GHz, the async receiver's wipe-off --- */
  {
    enum
    {
      PERIOD = 3500,
      CALLS  = 16
    };
    float _Complex *in = malloc (PERIOD * sizeof (*in));
    if (!in)
      {
        fprintf (stderr, "OOM\n");
        return 1;
      }
    for (int i = 0; i < PERIOD; i++)
      in[i] = CMPLXF (1.0f, 0.5f);
    dp_lo_state_t s;
    dp_lo_init (&s, 1.0e-4);
    dp_lo_mix_down (&s, in, PERIOD, 0.0, out, PERIOD); /* warmup */

    double times[ITERATIONS];
    for (int r = 0; r < ITERATIONS; r++)
      {
        t0 = jm_bench_now_ns ();
        for (int c = 0; c < CALLS; c++)
          dp_lo_mix_down (&s, in, PERIOD, 1.0e-7, out, PERIOD);
        t1       = jm_bench_now_ns ();
        times[r] = jm_bench_elapsed_sec (t0, t1);
      }
    jm_bench_add_unit (&_bench, "mix_down[n=3500]", times, ITERATIONS,
                       PERIOD * CALLS, JM_BENCH_SAMPLE);
    double sum = 0.0;
    for (int r = 0; r < ITERATIONS; r++)
      sum += times[r];
    printf ("  %-8s %8.1f MSa/s\n", "mix_down",
            (double)(PERIOD * CALLS) / (sum / ITERATIONS) / 1e6);
    free (in);
  }

  /* --- cexpf baseline: double-phase accumulator + cexpf() --- */
  {
    volatile float sink  = 0.0f;
    double         phase = 0.0, w = 0.123 * 2.0 * M_PI;
    for (int i = 0; i < 16; i++)
      {
        sink += crealf (cexpf ((float)phase * I));
        phase += w;
      }
    double times[ITERATIONS];
    for (int r = 0; r < ITERATIONS; r++)
      {
        t0 = jm_bench_now_ns ();
        for (int i = 0; i < BENCH_N; i++)
          {
            out[i] = cexpf ((float)phase * I);
            phase += w;
          }
        t1 = jm_bench_now_ns ();
        sink += crealf (out[BENCH_N - 1]);
        times[r] = jm_bench_elapsed_sec (t0, t1);
      }
    jm_bench_add_unit (&_bench, "cexpf_baseline", times, ITERATIONS, BENCH_N,
                       JM_BENCH_SAMPLE);
    report ("cexpf", times);
    (void)sink;
  }

  jm_bench_write_json (&_bench, "lo");
  free (out);
  return 0;
}
