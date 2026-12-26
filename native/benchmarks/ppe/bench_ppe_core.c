/* bench_ppe_core.c — time the polynomial-phase estimate in both regimes:
 *   "doppler" — max_rate = 0, a single FFT (near-static Doppler);
 *   "chirp"   — max_rate > 0, the coherent (rate x freq) dechirp-bank surface.
 *   "rates_729", "rates_1085" — the search a CCSDS 415.1 receiver makes at a
 *               hand-over on a link without pre-compensation, at 2.2 and
 *               2.8 GHz: the lengths and rate counts its own design picks
 *               (dp_async_dsss_receiver_fine_design(), doppler#4148). The
 *               signal is there 0.26 and 0.28 s, which an estimate has to
 *               beat for a receiver to keep up.
 *   "[threads=2]", "[threads=4]" — the same on more than one thread.
 * Reports samples/s (ops = N / mean-per-estimate). */
#include "doppler/dp_complex.h"
#include "doppler/ppe/ppe_core.h"
#include "jm_bench.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#define ITERATIONS 200
#define FEW 20 /* of the long searches */

static void
synth (float _Complex *y, size_t L, double f, double r)
{
  for (size_t m = 0; m < L; m++)
    {
      double ph
          = 2.0 * M_PI * (f * (double)m + 0.5 * r * (double)m * (double)m);
      y[m] = (float)cos (ph) + (float)sin (ph) * I;
    }
}

/* The half-span dp_ppe_grid() answers with n_rate hypotheses, an odd count:
   its step is 1 / (2 L^2). The middle of the spans that do. */
static double
half_span (size_t L, size_t n_rate)
{
  return ((double)n_rate - 0.5) / (4.0 * (double)L * (double)L);
}

static void
bench_one (jm_bench_t *b, const char *name, size_t L, double max_rate,
           int iterations, int threads)
{
  dp_ppe_state_t *p = dp_ppe_create (L, max_rate);
  float _Complex *y = malloc (L * sizeof *y);
  if (!p || !y)
    return;
  (void)dp_ppe_set_threads (p, threads);
  synth (y, L, 0.05, fmin (1e-5, 0.5 * max_rate)); /* inside the search */
  dp_ppe_result_t e = dp_ppe_estimate (p, y, L);   /* warm */

  uint64_t t0, t1;
  double   times[ITERATIONS];
  for (int i = 0; i < iterations; i++)
    {
      t0       = jm_bench_now_ns ();
      e        = dp_ppe_estimate (p, y, L);
      t1       = jm_bench_now_ns ();
      times[i] = jm_bench_elapsed_sec (t0, t1);
    }
  printf ("  %-8s L=%5zu n_rate=%5zu  f=%.4f r=%.2e snr=%.0f\n", name, L,
          p->n_rate, e.freq_norm, e.rate_norm, e.snr_db);
  jm_bench_add_unit (b, name, times, iterations, (int)L, JM_BENCH_SAMPLE);
  free (y);
  dp_ppe_destroy (p);
}

int
main (void)
{
  jm_bench_t _bench = { 0 };
  printf ("=== ppe benchmark ===\n");
  bench_one (&_bench, "doppler", 4096, 0.0, ITERATIONS, 1); /* single FFT */
  bench_one (&_bench, "chirp", 512, 5e-5, ITERATIONS, 1);   /* dechirp bank */
  const double r1 = half_span (4106, 729), r2 = half_span (5652, 1085);
  bench_one (&_bench, "rates_729", 4106, r1, FEW, 1);
  bench_one (&_bench, "rates_1085", 5652, r2, FEW, 1);
  bench_one (&_bench, "rates_729[threads=2]", 4106, r1, FEW, 2);
  bench_one (&_bench, "rates_1085[threads=2]", 5652, r2, FEW, 2);
  bench_one (&_bench, "rates_729[threads=4]", 4106, r1, FEW, 4);
  bench_one (&_bench, "rates_1085[threads=4]", 5652, r2, FEW, 4);
  jm_bench_write_json (&_bench, "ppe");
  return 0;
}
