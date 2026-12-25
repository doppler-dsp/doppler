/**
 * @file bench_resamp_core.c
 * @brief Throughput benchmark for the polyphase resampler.
 *
 * Sweeps four block sizes at four rates, and one block size at the two rates
 * the CCSDS 415.1-B-1 search runs at; each configuration runs ITERATIONS
 * independent timed rounds so jm_bench can report full statistics.
 * ops = input samples run / mean = input samples per second. A round is the
 * whole blocks that fit in TOTAL_PER_ROUND, and it is those that are counted.
 */

#include "doppler/resamp/resamp_core.h"
#include "jm_bench.h"

#include "doppler/dp_complex.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#define TOTAL_PER_ROUND 2048000
#define ITERATIONS 20

static const size_t BLOCKS[] = { 1024, 20480, 409600, 819200 };
static const size_t N_BLOCKS = sizeof BLOCKS / sizeof BLOCKS[0];

/* The last two are the search's, at 2.2 and 2.8 GHz: block SEARCH_BLOCK. */
static const double RATES[] = { 1.0001, 0.9999, 0.5, 2.0, 0.58504, 0.74459 };
#define N_SWEPT 4
#define SEARCH_BLOCK 20480
static const size_t N_RATES = sizeof RATES / sizeof RATES[0];

int
main (void)
{
  size_t          maxblock = BLOCKS[N_BLOCKS - 1];
  float _Complex *in       = calloc (maxblock, sizeof (float _Complex));
  float _Complex *out = calloc (maxblock * 2 + 16, sizeof (float _Complex));
  if (!in || !out)
    {
      fprintf (stderr, "OOM\n");
      return 1;
    }

  for (size_t i = 0; i < maxblock; i++)
    in[i] = CMPLXF (1.0f, 0.0f);

  dp_resamp_state_t *probe   = dp_resamp_create (1.0001);
  size_t             nphases = dp_resamp_get_num_phases (probe);
  size_t             ntaps   = dp_resamp_get_num_taps (probe);
  dp_resamp_destroy (probe);

  jm_bench_t bench = { 0 };

  printf ("=== resamp_core benchmark ===\n");
  printf ("filter = %zu-phase × %zu-tap Kaiser (60 dB, 0.4/0.6)\n", nphases,
          ntaps);
  printf ("TOTAL_PER_ROUND = %d samples at most,  %d iterations\n\n",
          TOTAL_PER_ROUND, ITERATIONS);

  for (size_t ri = 0; ri < N_RATES; ri++)
    {
      double rate = RATES[ri];
      printf ("rate = %.4f\n", rate);

      for (size_t bi = 0; bi < N_BLOCKS; bi++)
        {
          size_t block = BLOCKS[bi];
          if (ri >= N_SWEPT && block != SEARCH_BLOCK)
            continue;
          int iters = TOTAL_PER_ROUND / (int)block;
          if (iters < 1)
            iters = 1;
          const size_t fed = (size_t)iters * block;
          size_t       max_out
              = (rate >= 1.0) ? (size_t)(block * rate + 16) : block + 16;

          dp_resamp_state_t *obj = dp_resamp_create (rate);
          if (!obj)
            continue;

          double   times[ITERATIONS];
          uint64_t t0, t1;

          /* warmup */
          for (int i = 0; i < 4; i++)
            dp_resamp_execute (obj, in, block, out, max_out);

          for (int rep = 0; rep < ITERATIONS; rep++)
            {
              t0 = jm_bench_now_ns ();
              for (int i = 0; i < iters; i++)
                dp_resamp_execute (obj, in, block, out, max_out);
              t1         = jm_bench_now_ns ();
              times[rep] = jm_bench_elapsed_sec (t0, t1);
            }

          char name[64];
          snprintf (name, sizeof (name), "execute[rate=%.*f,block=%zu]",
                    ri < N_SWEPT ? 4 : 5, rate, block);
          jm_bench_add_unit (&bench, name, times, ITERATIONS, fed,
                             JM_BENCH_SAMPLE);

          double mean = 0.0;
          for (int i = 0; i < ITERATIONS; i++)
            mean += times[i];
          mean /= ITERATIONS;
          printf ("  block=%-8zu  %8.1f MSa/s\n", block,
                  (double)fed / mean / 1e6);

          dp_resamp_destroy (obj);
        }
      printf ("\n");
    }

  /* A default create after the first: the built-in bank is computed once,
     so this is the state and its delay line alone. */
  {
    enum
    {
      CREATES = 64
    };
    dp_resamp_state_t *objs[CREATES];
    double             times[ITERATIONS];
    for (int rep = 0; rep < ITERATIONS; rep++)
      {
        const uint64_t t0 = jm_bench_now_ns ();
        for (int i = 0; i < CREATES; i++)
          objs[i] = dp_resamp_create (1.0001);
        const uint64_t t1 = jm_bench_now_ns ();
        times[rep]        = jm_bench_elapsed_sec (t0, t1);
        for (int i = 0; i < CREATES; i++)
          dp_resamp_destroy (objs[i]);
      }
    jm_bench_add_unit (&bench, "create[default]", times, ITERATIONS, CREATES,
                       JM_BENCH_CALL);
    double mean = 0.0;
    for (int i = 0; i < ITERATIONS; i++)
      mean += times[i];
    printf ("create, after the first: %.2f us\n",
            mean / ITERATIONS / CREATES * 1e6);
  }

  jm_bench_write_json (&bench, "resamp");
  free (in);
  free (out);
  return 0;
}
