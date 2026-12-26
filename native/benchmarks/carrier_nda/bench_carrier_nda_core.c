/* bench_carrier_nda_core.c — the NDA M-th-power carrier loop.
 *
 * Benchmarks the two ways to run the loop over a sample block:
 *   step   — the inline composition hot path a receiver inlines per sample
 *            (dp_carrier_nda_wipeoff -> _arm_step -> _steer)
 *   steps  — the block dp_carrier_nda_steps() (the Python face)
 *   steps[order=3] — the same with the third-order filter
 *
 * Both do identical per-sample work (steps() is the same three inline calls in
 * a loop); the pair captures any block-call overhead vs the inlined path.
 */
#include "doppler/carrier_nda/carrier_nda_core.h"
#include "doppler/dp_complex.h"
#include "jm_bench.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#define BENCH_N 65536
#define ITERATIONS 200
#define TWOPI 6.283185307179586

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
  float _Complex *in  = malloc (BENCH_N * sizeof (*in));
  float _Complex *out = malloc (BENCH_N * sizeof (*out));
  if (!in || !out)
    {
      fprintf (stderr, "OOM\n");
      return 1;
    }
  /* A rotating carrier — the per-sample loop work is data-independent. */
  for (int i = 0; i < BENCH_N; i++)
    in[i] = (float _Complex)cexp (I * TWOPI * 0.002 * (double)i);

  uint64_t   t0, t1;
  jm_bench_t _bench = { 0 };

  printf ("=== carrier_nda benchmark ===\n");
  printf ("block = %d samples,  %d iterations\n\n", BENCH_N, ITERATIONS);

  /* --- step: the inline composition hot path (receiver per-sample loop). ---
   */
  {
    dp_carrier_nda_state_t *c
        = dp_carrier_nda_create (0.01, 0.707, 0.0, 8, 4, 4);
    volatile float sink = 0.0f;
    for (int i = 0; i < 16; i++) /* warmup */
      {
        float _Complex d = dp_carrier_nda_wipeoff (c, in[i]);
        double pe, lk;
        if (dp_carrier_nda_arm_step (c, d, &pe, &lk))
          dp_carrier_nda_steer (c, pe);
        sink += crealf (d);
      }
    double times[ITERATIONS];
    for (int r = 0; r < ITERATIONS; r++)
      {
        t0 = jm_bench_now_ns ();
        for (int i = 0; i < BENCH_N; i++)
          {
            float _Complex d = dp_carrier_nda_wipeoff (c, in[i]);
            double pe, lk;
            if (dp_carrier_nda_arm_step (c, d, &pe, &lk))
              dp_carrier_nda_steer (c, pe);
            out[i] = d;
          }
        t1 = jm_bench_now_ns ();
        sink += crealf (out[BENCH_N - 1]);
        times[r] = jm_bench_elapsed_sec (t0, t1);
      }
    jm_bench_add_unit (&_bench, "step", times, ITERATIONS, BENCH_N,
                       JM_BENCH_SAMPLE);
    report ("step", times);
    (void)sink;
    dp_carrier_nda_destroy (c);
  }

  /* --- steps: the block API (Python face), at each order. --- */
  for (int order = 2; order <= 3; order++)
    {
      const char             *name = order == 3 ? "steps[order=3]" : "steps";
      dp_carrier_nda_state_t *c
          = dp_carrier_nda_create (0.01, 0.707, 0.0, 8, 4, 4);
      if (dp_carrier_nda_set_order (c, order, 0.01) != 0)
        return 1;
      dp_carrier_nda_steps (c, in, 16, out, 16); /* warmup */
      double times[ITERATIONS];
      for (int r = 0; r < ITERATIONS; r++)
        {
          t0 = jm_bench_now_ns ();
          dp_carrier_nda_steps (c, in, BENCH_N, out, BENCH_N);
          t1       = jm_bench_now_ns ();
          times[r] = jm_bench_elapsed_sec (t0, t1);
        }
      jm_bench_add_unit (&_bench, name, times, ITERATIONS, BENCH_N,
                         JM_BENCH_SAMPLE);
      report (name, times);
      dp_carrier_nda_destroy (c);
    }

  jm_bench_write_json (&_bench, "carrier_nda");
  free (in);
  free (out);
  return 0;
}
