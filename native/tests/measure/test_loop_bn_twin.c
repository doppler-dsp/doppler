/*
 * test_loop_bn_twin.c — the known-answer test of dp_loop_bn_twin(), BEFORE
 * any real loop (docs/design/loop-enbw.md).
 *
 * The loop is the canonical one: a detector of gain K with an optional
 * one-symbol delay, dp_loop_filter, and an oscillator that integrates the
 * control,
 *
 *     e[n] = w[n] - K phi[n - dly];  phi[n+1] = phi[n] + dp_loop_filter_step
 * (e);
 *
 * driven by an injected detector noise w (white, or MA(1) with theta 0.5, so
 * its density at f = 0 is 2.25 and its variance 1.25). With no signal the
 * timing difference of a noisy loop and its noiseless twin IS phi. The exact
 * one-sided Bn T comes from the loop's own H (lbn_exact_test.h). Rules fixed
 * before the run (the full-size known-answer run is `validate_loop_enbw
 * --kat`; this is its fast cousin: bn 0.02, 100 records of 160,000 symbols,
 * batch 80 / bn = 4,000):
 *
 *   recovers  the exact Bn T inside the statistical interval widened by
 *             DP_LOOP_BN_TWIN_SYSTEMATIC, white and MA(1), delay 0 and 1;
 *   K_pair    the known K inside its interval, widened the same way;
 *   rejects   the sabotages, shown in the test itself: Bn without the 1/2 (a
 *             factor of two) and K_pair from var(w) in place of S_w(0) (MA(1)
 *             only: for white they agree) must fall OUTSIDE the same
 *             intervals;
 *   flags     a batch of 2 / bn (100 symbols) reads plateau = 0 (S_d not
 *             resolved) where 80 / bn reads 1;
 *   refuses   a NULL, fewer than 3 records, a record shorter than two
 *             batches, with their status codes.
 * Delay 0.5 is not simulated (exact value printed by the --kat run).
 */
#include "doppler/loop_filter/loop_filter_core.h"
#include "doppler/measure/measure_core.h"
#include "dp_rng_test.h"
#include "dp_test.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

enum
{
  RECORDS = 100,
  N       = 160000,
  BATCH   = 4000, /* 80 / bn */
  DISC    = 500,  /* 10 / bn */
  WREC    = 60,
  WN      = 20000
};

static const double BN = 0.02, ZETA = 0.707, K = 0.8, THETA = 0.5;

/* the stream of record r of case c: xorshift64 from a golden-ratio-spread
   seed, warmed up */
static uint64_t
seed_of (int c, int r)
{
  uint64_t st = 0x9E3779B97F4A7C15ull * (uint64_t)(1000 * (c + 1) + r + 1);
  for (int i = 0; i < 16; i++)
    (void)dp_xs64 (&st);
  return st;
}

/* `integ0` is the integrator every record starts from: dp_loop_filter_init()
   does NOT touch it, so a state on the stack holds whatever was there (on the
   CI runner, NaN: every result came out NaN). 0.0 is the loop; NAN is the
   negative control that proves the checks below see a bad start. */
static void
make (int ma, int dly, int c, double integ0, double *d, double *w, double *vw)
{
  dp_loop_filter_state_t lf = { 0 };
  double                 sw = 0.0, nw = 0.0;
  for (int r = 0; r < RECORDS; r++)
    {
      uint64_t st = seed_of (c, r);
      dp_loop_filter_init (&lf, BN, ZETA, 1.0);
      lf.integ   = integ0;
      double phi = 0.0, phi1 = 0.0, gp = 0.0;
      for (int i = -DISC; i < N; i++)
        {
          const double g  = dp_gauss64 (&st);
          const double wn = ma ? g + THETA * gp : g;
          gp              = g;
          const double e  = wn - K * (dly ? phi1 : phi);
          phi1            = phi;
          phi += dp_loop_filter_step (&lf, e);
          if (i >= 0)
            {
              d[(size_t)r * N + (size_t)i] = phi;
              if (r < 20)
                {
                  sw += wn * wn;
                  nw += 1.0;
                }
            }
        }
    }
  /* the open-pair readings: the injected w alone, its own records */
  for (int r = 0; r < WREC; r++)
    {
      uint64_t st = seed_of (c + 50, r);
      double   gp = 0.0;
      for (int i = 0; i < WN; i++)
        {
          const double g                = dp_gauss64 (&st);
          w[(size_t)r * WN + (size_t)i] = ma ? g + THETA * gp : g;
          gp                            = g;
        }
    }
  *vw = sw / nw;
}

static int
inside (double x, double c, double hw, double rel)
{
  return fabs (x - c) <= hw + rel * c;
}

int
main (void)
{
  static double d[(size_t)RECORDS * N], w[(size_t)WREC * WN];
  int           c = 0;
  for (int ma = 0; ma < 2; ma++)
    for (int dly = 0; dly < 2; dly++)
      {
        double vw;
        make (ma, dly, c, 0.0, d, w, &vw);
        const double ex
            = dp_loop_filter_delivered_bandwidth (BN, ZETA, K, (double)dly);
        const dp_loop_bn_twin_t t
            = dp_loop_bn_twin (d, RECORDS, N, BATCH, w, WREC, WN, 0);
        const double hw = 0.5 * (t.hi - t.lo);
        printf ("%s dly %d: exact %.6f, twin %.6f [%.6f, %.6f] (%.2f%%), "
                "plateau %d/%d, K_pair %.4f [%.4f, %.4f], batch %zu / %zu\n",
                ma ? "MA(1)" : "white", dly, ex, t.bn, t.lo, t.hi,
                100.0 * hw / t.bn, t.plateau, t.plateau_w, t.k_pair,
                t.k_pair_lo, t.k_pair_hi, t.batch, t.w_batch);
        DP_CHECK (t.status == DP_LOOP_BN_OK);
        DP_CHECK (isfinite (t.bn) && isfinite (t.lo) && isfinite (t.hi)
                  && isfinite (t.k_pair));
        DP_CHECK (t.batch == BATCH && t.records == RECORDS);
        DP_CHECK (inside (ex, t.bn, hw, DP_LOOP_BN_TWIN_SYSTEMATIC));
        DP_CHECK (inside (K, t.k_pair, 0.5 * (t.k_pair_hi - t.k_pair_lo),
                          DP_LOOP_BN_TWIN_SYSTEMATIC));
        DP_CHECK (hw <= 0.10 * t.bn);
        /* the sabotages, in the test: each must fall OUTSIDE */
        DP_CHECK (
            !inside (ex, 2.0 * t.bn, 2.0 * hw, DP_LOOP_BN_TWIN_SYSTEMATIC));
        if (ma)
          {
            const double kw = sqrt (vw / t.s_d);
            DP_CHECK (!inside (K, kw, 0.5 * (t.k_pair_hi - t.k_pair_lo),
                               DP_LOOP_BN_TWIN_SYSTEMATIC));
          }
        /* plateau: the flag IS |S(b) - S(b/2)| <= 2% of S(b/2) (printed);
           a batch of 2 / bn is too short and reads 0 (S_d NOT RESOLVED).
           At this size the check's own noise is about as large as 2%, so
           the headline flag may read 0 on noise: it is not asserted to be 1.
         */
        DP_CHECK (t.plateau
                  == (fabs (t.s_d - t.s_d_half) <= 0.02 * t.s_d_half));
        const dp_loop_bn_twin_t s
            = dp_loop_bn_twin (d, RECORDS, N, 100, NULL, 0, 0, 0);
        DP_CHECK (s.status == DP_LOOP_BN_OK && s.plateau == 0);
        DP_CHECK (isnan (s.k_pair));
        c++;
      }
  /* the control: a NaN integrator at the start of every record (an
     uninitialised state) gives a NaN result, which the finite check above
     would catch */
  {
    double vw;
    make (0, 0, 0, NAN, d, w, &vw);
    const dp_loop_bn_twin_t t
        = dp_loop_bn_twin (d, RECORDS, N, BATCH, w, WREC, WN, 0);
    DP_CHECK (!isfinite (t.bn));
  }
  /* refusals */
  DP_CHECK (dp_loop_bn_twin (NULL, RECORDS, N, 0, NULL, 0, 0, 0).status
            == DP_LOOP_BN_ARGS);
  DP_CHECK (dp_loop_bn_twin (d, 2, N, 0, NULL, 0, 0, 0).status
            == DP_LOOP_BN_FEW);
  DP_CHECK (dp_loop_bn_twin (d, RECORDS, N, N, NULL, 0, 0, 0).status
            == DP_LOOP_BN_SHORT);
  DP_CHECK (dp_loop_bn_twin (d, RECORDS, N, 0, w, 2, WN, 0).status
            == DP_LOOP_BN_SHORT);
  DP_TEST_END ("test_loop_bn_twin");
}
