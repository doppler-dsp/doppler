/* test_ratesync_signal.c -- rs_run()'s averaged rectangle (source 2): its
 * symbols, the energy its noise is set from, and what it refuses.
 *
 *   1. Level: the Es/N0 delivered is the one asked for, to five standard
 *      deviations of the noise power measured over the run's samples
 *      (a power over N complex samples is 1 / sqrt (N) of itself out).
 *      Control: the level set from `sps`, the energy of a rectangle whose
 *      edges are on samples, must miss it.
 *   2. Range: the average is symbols 0 .. `last`'s, and zeros before the
 *      stream don't move it. Control: another `last` does.
 *   3. Symbols: with no noise, every decision after the settling is the
 *      symbol `truth` says it read, at both rates, each clock offset, with
 *      and without zeros. Control: the next symbol's is right half the
 *      time.
 *   4. Refusals: each differs in one field from a run that isn't refused.
 *
 * Where a symbol is, dp_front_center(), is test_dp_front.c's.
 */
#include "dp_test.h"
#include "ratesync/ratesync_front_test.h"

#include <stdio.h>

enum
{
  N    = 8000,
  SKIP = 1500 /* symbols left out of item 3: the loop's settling */
};

static double      e[N], es[N + 40];
static signed char dec[N], tru[N];

static rs_run_t
base (void)
{
  rs_run_t r  = { 0 };
  r.pulse     = RATESYNC_PULSE_IANDD;
  r.sps       = 8.0;
  r.m         = 8;
  r.bn        = 0.005;
  r.detector  = RATESYNC_TED_DERIVATIVE;
  r.indep     = 0x5eed000200000007ull;
  r.seeded    = 1;
  r.source    = 2;
  r.make      = rs_front_stimulus;
  r.front_u   = 64;
  r.front_d   = 8;
  r.clock_ppm = 1.0;
  r.last      = N - 1;
  return r;
}

static void
test_level (void)
{
  const struct
  {
    size_t u, d;
  } rate[] = { { 64, 8 }, { 60, 7 } };
  for (int i = 0; i < 2; i++)
    {
      rs_rec_t o       = { 0 };
      rs_run_t r       = base ();
      o.e              = e;
      r.front_u        = rate[i].u;
      r.front_d        = rate[i].d;
      r.sps            = (double)rate[i].u / (double)rate[i].d;
      r.noisy          = 1;
      r.esn0_db        = 4.0;
      const double tol = 5.0 * 10.0 / log (10.0) / sqrt ((double)N * r.sps);
      DP_CHECK (rs_run (&r, N, &o));
      /* what setting the noise from sps would have delivered */
      const double wrong = o.esn0_db + 10.0 * log10 (o.es_avg / r.sps);
      printf ("  %zu/%zu: energy %.4f (sps %.4f), delivered %.3f dB, from "
              "sps %.3f dB (+-%.3f)\n",
              r.front_u, r.front_d, o.es_avg, r.sps, o.esn0_db, wrong, tol);
      DP_CHECK (fabs (o.esn0_db - 4.0) <= tol);
      DP_CHECK (fabs (wrong - 4.0) > tol);
    }
}

static void
test_range (void)
{
  rs_rec_t o = { 0 };
  rs_run_t r = base ();
  o.e        = e;
  o.es       = es;
  DP_CHECK (rs_run (&r, N, &o));
  const double whole = o.es_avg;
  double       sum   = 0.0;
  for (size_t k = 0; k <= r.last; k++)
    sum += es[k];
  DP_CHECK_NEAR (whole, sum / (double)N, 1e-9);
  r.pad = 5;
  DP_CHECK (rs_run (&r, N, &o));
  DP_CHECK (o.es_avg == whole);
  r.pad  = 0;
  r.last = N / 2;
  DP_CHECK (rs_run (&r, N, &o));
  DP_CHECK (o.es_avg != whole);
}

static void
test_symbols (void)
{
  const struct
  {
    size_t u, d, o, pad;
    double ppm;
    int    ted;
  } c[] = {
    { 64, 8, 0, 0, 0.0, RATESYNC_TED_DERIVATIVE },
    { 64, 8, 3, 5, 1.0, RATESYNC_TED_DERIVATIVE },
    { 64, 8, 0, 7, -1.0, RATESYNC_TED_GARDNER },
    { 60, 7, 0, 0, -1.0, RATESYNC_TED_DERIVATIVE },
    { 60, 7, 5, 3, 1.0, RATESYNC_TED_GARDNER },
  };
  for (size_t i = 0; i < sizeof c / sizeof *c; i++)
    {
      rs_rec_t o  = { 0 };
      rs_run_t r  = base ();
      o.e         = e;
      o.dec       = dec;
      o.truth     = tru;
      r.front_u   = c[i].u;
      r.front_d   = c[i].d;
      r.front_o   = c[i].o;
      r.pad       = c[i].pad;
      r.clock_ppm = c[i].ppm;
      r.detector  = c[i].ted;
      r.sps       = (double)c[i].u / (double)c[i].d;
      DP_CHECK (rs_run (&r, N, &o));
      long right = 0, next = 0;
      for (size_t k = SKIP; k + 1 < N; k++)
        {
          right += dec[k] == tru[k];
          next += dec[k] == tru[k + 1];
        }
      const long n = N - 1 - SKIP;
      DP_CHECK (right == n);
      /* half of them, to five standard deviations */
      DP_CHECK (fabs ((double)next - 0.5 * (double)n)
                < 2.5 * sqrt ((double)n));
    }
}

static int
runs (const rs_run_t *r)
{
  rs_rec_t o = { 0 };
  o.e        = e;
  return rs_run (r, 200, &o);
}

static void
test_refusals (void)
{
  rs_run_t g = base ();
  g.last     = 199;
  DP_CHECK (runs (&g));
  rs_run_t r;
#define REFUSED(field, value)                                                 \
  do                                                                          \
    {                                                                         \
      r       = g;                                                            \
      r.field = (value);                                                      \
      DP_CHECK (!runs (&r));                                                  \
    }                                                                         \
  while (0)
  REFUSED (sps, 8.5);
  REFUSED (front_o, 8);
  REFUSED (pad, 8);
  REFUSED (last, 200);
  REFUSED (indep, 0);
  REFUSED (front_d, 0);
  REFUSED (tau, 0.125);
  REFUSED (pulse, RATESYNC_PULSE_RRC);
  REFUSED (source, 3);
  REFUSED (make, NULL);
#undef REFUSED
  /* each edge's other side */
  r         = g;
  r.front_o = 7;
  r.pad     = 7;
  DP_CHECK (runs (&r));
}

int
main (void)
{
  test_level ();
  test_range ();
  test_symbols ();
  test_refusals ();
  DP_TEST_END ("test_ratesync_signal");
}
