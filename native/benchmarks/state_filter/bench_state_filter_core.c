#include "doppler/clib_common.h"
#include "doppler/state_filter/state_filter_core.h"
#include "jm_bench.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define BENCH_N 65536
#define ITERATIONS 200

int
main (void)
{
  double *in = malloc (BENCH_N * sizeof (double));
  if (!in)
    {
      fprintf (stderr, "OOM\n");
      return 1;
    }
  double *out = malloc (BENCH_N * sizeof (double));
  if (!out)
    {
      fprintf (stderr, "OOM\n");
      free (in);
      return 1;
    }
  for (int i = 0; i < BENCH_N; i++)
    in[i] = (double)(i);

  dp_state_filter_state_t *obj = dp_state_filter_create (0.01, 1.0);

  /* volatile sink prevents DCE of the step() loop */
  volatile double _sink;

  /* warmup */
  for (int i = 0; i < 16; i++)
    _sink = dp_state_filter_step (obj, in[i]);

  uint64_t   t0, t1;
  jm_bench_t _bench = { 0 };

  printf ("=== state_filter benchmark ===\n");
  printf ("block = %d samples,  %d iterations\n\n", BENCH_N, ITERATIONS);

  double _times_step[ITERATIONS];
  for (int r = 0; r < ITERATIONS; r++)
    {
      t0 = jm_bench_now_ns ();
      for (int i = 0; i < BENCH_N; i++)
        _sink = dp_state_filter_step (obj, in[i]);
      t1             = jm_bench_now_ns ();
      _times_step[r] = jm_bench_elapsed_sec (t0, t1);
    }
  jm_bench_add_unit (&_bench, "step", _times_step, ITERATIONS, BENCH_N,
                     JM_BENCH_SAMPLE);
  {
    double _s = 0.0;
    char   _rate[JM_BENCH_RATE_LEN];
    for (int r = 0; r < ITERATIONS; r++)
      _s += _times_step[r];
    printf ("  step()   %8.1f M%s\n",
            (double)BENCH_N / (_s / ITERATIONS) / 1e6,
            jm_bench_rate_label (JM_BENCH_SAMPLE, _rate, sizeof (_rate)));
  }
  double _times_steps[ITERATIONS];
  for (int r = 0; r < ITERATIONS; r++)
    {
      t0 = jm_bench_now_ns ();
      dp_state_filter_steps (obj, in, out, BENCH_N);
      t1              = jm_bench_now_ns ();
      _times_steps[r] = jm_bench_elapsed_sec (t0, t1);
    }
  jm_bench_add_unit (&_bench, "steps", _times_steps, ITERATIONS, BENCH_N,
                     JM_BENCH_SAMPLE);
  {
    double _s = 0.0;
    char   _rate[JM_BENCH_RATE_LEN];
    for (int r = 0; r < ITERATIONS; r++)
      _s += _times_steps[r];
    printf ("  steps()  %8.1f M%s\n",
            (double)BENCH_N / (_s / ITERATIONS) / 1e6,
            jm_bench_rate_label (JM_BENCH_SAMPLE, _rate, sizeof (_rate)));
  }

  /* The step's three other cases. The row above averages nothing, the default.
   * An average whose time is past the block's end grows at every step; one of
   * 100 samples has settled before the clock starts. step_held is the step a
   * loop pulls in with after a coast. */
  {
    static const char *const name[]
        = { "step_avg_growing", "step_avg_settled", "step_held" };
    static const double t_avg[] = { 100.0 * BENCH_N, 100.0, 0.0 };
    for (int k = 0; k < 3; k++)
      {
        double times[ITERATIONS], sum = 0.0;
        dp_state_filter_set_rate_average (obj, t_avg[k]);
        for (int r = 0; r < ITERATIONS; r++)
          {
            dp_state_filter_seed (obj, 0.0, 0.0);
            for (int i = 0; k == 1 && i < 1000; i++)
              _sink = dp_state_filter_step (obj, in[i]);
            t0 = jm_bench_now_ns ();
            if (k == 2)
              for (int i = 0; i < BENCH_N; i++)
                _sink = dp_state_filter_step_held (obj, in[i]);
            else
              for (int i = 0; i < BENCH_N; i++)
                _sink = dp_state_filter_step (obj, in[i]);
            t1       = jm_bench_now_ns ();
            times[r] = jm_bench_elapsed_sec (t0, t1);
            sum += times[r];
          }
        jm_bench_add_unit (&_bench, name[k], times, ITERATIONS, BENCH_N,
                           JM_BENCH_SAMPLE);
        printf ("  %-16s %8.2f ns/step\n", name[k],
                sum / ITERATIONS / BENCH_N * 1e9);
      }
    dp_state_filter_set_rate_average (obj, 0.0);
  }

  /* create: construction pays the same bisection as configure, plus the
   * allocation and the free; a caller that builds a filter per burst feels
   * it. bn varies per call so the compiler cannot hoist the solve. */
  {
    enum
    {
      CALLS = 500
    };
    double times[ITERATIONS];
    for (int r = 0; r < ITERATIONS; r++)
      {
        t0 = jm_bench_now_ns ();
        for (int i = 0; i < CALLS; i++)
          {
            dp_state_filter_state_t *f = dp_state_filter_create (
                0.005 + 0.0001 * (double)(i & 31), 1.0);
            _sink = f ? f->kp : 0.0;
            dp_state_filter_destroy (f);
          }
        t1       = jm_bench_now_ns ();
        times[r] = jm_bench_elapsed_sec (t0, t1);
      }
    jm_bench_add_unit (&_bench, "create", times, ITERATIONS, CALLS, "call");
    double sum = 0.0;
    for (int r = 0; r < ITERATIONS; r++)
      sum += times[r];
    printf ("  create()    %8.1f ns/call\n", sum / ITERATIONS / CALLS * 1e9);
  }

  /* configure: the exact solve for the gains (a bisection on the closed
   * form of the delay-free loop). Not the hot path, but an embedder that
   * retunes every symbol would feel it, so it is a number. */
  {
    enum
    {
      CALLS = 2000
    };
    double times[ITERATIONS];
    for (int r = 0; r < ITERATIONS; r++)
      {
        t0 = jm_bench_now_ns ();
        for (int i = 0; i < CALLS; i++)
          dp_state_filter_configure (obj, 0.005 + 0.0001 * (double)(i & 31),
                                     1.0);
        t1       = jm_bench_now_ns ();
        times[r] = jm_bench_elapsed_sec (t0, t1);
      }
    jm_bench_add_unit (&_bench, "configure", times, ITERATIONS, CALLS, "call");
    double sum = 0.0;
    for (int r = 0; r < ITERATIONS; r++)
      sum += times[r];
    printf ("  configure() %8.1f ns/call\n", sum / ITERATIONS / CALLS * 1e9);
  }

  /* stable() and bandwidth(): the exact loop test (the doubling sum over the
   * balanced state matrix), at a delay of two updates and a loop gain of 1.000
   * to 1.031 (varied per call so the compiler cannot hoist it).
   * Not the hot path, but the Kalman flavor's start rule calls stable() along
   * a trajectory and its bandwidth bisection calls bandwidth() a hundred
   * times, so they are numbers. */
  {
    enum
    {
      CALLS = 2000
    };
    double          ts[ITERATIONS], tb[ITERATIONS];
    uint64_t        t2, t3;
    volatile int    ok = 0;
    volatile double bw = 0.0;
    for (int r = 0; r < ITERATIONS; r++)
      {
        t0 = jm_bench_now_ns ();
        for (int i = 0; i < CALLS; i++)
          ok += dp_state_filter_stable (obj, 2.0,
                                        1.0 + 0.001 * (double)(i & 31));
        t1    = jm_bench_now_ns ();
        ts[r] = jm_bench_elapsed_sec (t0, t1);
        t2    = jm_bench_now_ns ();
        for (int i = 0; i < CALLS; i++)
          bw += dp_state_filter_bandwidth (obj, 2.0,
                                           1.0 + 0.001 * (double)(i & 31));
        t3    = jm_bench_now_ns ();
        tb[r] = jm_bench_elapsed_sec (t2, t3);
      }
    jm_bench_add_unit (&_bench, "stable", ts, ITERATIONS, CALLS, "call");
    jm_bench_add_unit (&_bench, "bandwidth", tb, ITERATIONS, CALLS, "call");
    double ss = 0.0, sb = 0.0;
    for (int r = 0; r < ITERATIONS; r++)
      {
        ss += ts[r];
        sb += tb[r];
      }
    printf ("  stable() %8.1f ns/call\n", ss / ITERATIONS / CALLS * 1e9);
    printf ("  bandwidth() %8.1f ns/call\n", sb / ITERATIONS / CALLS * 1e9);
    (void)ok;
    (void)bw;
  }

  /* mark + coast: what an update costs its owner on either side of a fade,
   * and coast_noise at 900 updates away and 140 on noise before the mark, a
   * sizing call. */
  {
    enum
    {
      CALLS = 2000
    };
    double tc[ITERATIONS], tn[ITERATIONS], sc = 0.0, sn = 0.0;
    for (int r = 0; r < ITERATIONS; r++)
      {
        dp_state_filter_seed (obj, 0.0, 1e-6);
        t0 = jm_bench_now_ns ();
        for (int i = 0; i < CALLS; i++)
          {
            dp_state_filter_mark (obj);
            _sink = dp_state_filter_coast (obj);
          }
        t1    = jm_bench_now_ns ();
        tc[r] = jm_bench_elapsed_sec (t0, t1);
        sc += tc[r];
        t0 = jm_bench_now_ns ();
        for (int i = 0; i < CALLS; i++)
          _sink = dp_state_filter_coast_noise (
              obj, 0.1 + 0.001 * (double)(i & 31), 900, 0.15, 140);
        t1    = jm_bench_now_ns ();
        tn[r] = jm_bench_elapsed_sec (t0, t1);
        sn += tn[r];
      }
    jm_bench_add_unit (&_bench, "coast", tc, ITERATIONS, CALLS, "call");
    jm_bench_add_unit (&_bench, "coast_noise", tn, ITERATIONS, CALLS, "call");
    printf ("  mark()+coast() %8.1f ns/call\n", sc / ITERATIONS / CALLS * 1e9);
    printf ("  coast_noise()  %8.1f ns/call\n", sn / ITERATIONS / CALLS * 1e9);
  }

  (void)_sink;
  jm_bench_write_json (&_bench, "state_filter");
  dp_state_filter_destroy (obj);
  free (in);
  free (out);
  return 0;
}
