#include "doppler/detection/detection_core.h"
#include "doppler/dp_complex.h"
#include "dp_rng_test.h"
#include "dp_test.h"
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define CLOSE(a, b, tol) (fabs ((a) - (b)) < (tol))

/* ── The ratio of sums: det_ratio_threshold / _pd / _block_len ──────────
 * The numbers: at the 415.1-B-1 floor (gamma 2.397 and 1.884, jitter 4.40
 * and 4.50 deg) block_len returns 34 and 43. The measurement: blocks of n
 * terms z = sqrt(gamma) d e^{j theta} + noise, d a random sign, theta
 * Gaussian at the jitter, the noise unit complex Gaussian, and the block's
 * ratio of sums against det_ratio_threshold(1e-3, n). At n = block_len the
 * measured detection rate reaches 0.99 less its 3-sigma Monte-Carlo error,
 * and det_ratio_pd() at the delta method's n (31 and 40) is the measured
 * rate there within 3 sigma, so the probability itself is pinned, not just
 * the length. On noise alone the rate is the Pfa's, under 2e-3 at 20,000
 * blocks, and det_ratio_pd at gamma 0 is the pfa. The arguments' range is
 * refused. Sabotage: the delta method's Gaussian for the ratio in place of
 * the inversion -> 31 and 40, measured 0.982 and 0.983, red. ─────────── */
static double
ratio_mc (double g, double sg, int n, double r, int nb, uint32_t seed,
          double *pfa)
{
  uint32_t     st  = seed;
  const double amp = sqrt (g);
  int          hit = 0, fa = 0;
  for (int b = 0; b < nb; b++)
    {
      double num = 0.0, den = 0.0, n0 = 0.0, d0 = 0.0;
      for (int k = 0; k < n; k++)
        {
          const double d  = (dp_xs32 (&st) & 1u) ? 1.0 : -1.0;
          const double th = sg * dp_gauss (&st);
          /* Two draws, sequenced: e first, then w. */
          const float _Complex e = dp_cgauss (&st);
          const float _Complex w = dp_cgauss (&st);
          const double zi        = amp * d * cos (th) + (double)crealf (e);
          const double zq        = amp * d * sin (th) + (double)cimagf (e);
          const double wi = (double)crealf (w), wq = (double)cimagf (w);
          num += zi * zi - zq * zq;
          den += zi * zi + zq * zq;
          n0 += wi * wi - wq * wq;
          d0 += wi * wi + wq * wq;
        }
      hit += num / den > r;
      fa += n0 / d0 > r;
    }
  *pfa = (double)fa / nb;
  return (double)hit / nb;
}

static int
test_ratio_sizing (void)
{
  const double g[2] = { 2.397, 1.884 }, sdeg[2] = { 4.40, 4.50 };
  const int    want[2] = { 34, 43 }, delta[2] = { 31, 40 };
  const int    nb = 20000;
  const double se = 3.0 * sqrt (0.99 * 0.01 / nb);
  for (int i = 0; i < 2; i++)
    {
      const double sg = sdeg[i] * 3.141592653589793 / 180.0;
      const int    n
          = dp_det_ratio_block_len (g[i], sg * sg, 1e-3, 0.99, 10000000);
      double       pfa, pfa2;
      const double pd
          = ratio_mc (g[i], sg, n, dp_det_ratio_threshold (1e-3, n), nb,
                      9001u + (uint32_t)i, &pfa);
      const double pd_d = ratio_mc (g[i], sg, delta[i],
                                    dp_det_ratio_threshold (1e-3, delta[i]),
                                    nb, 7001u + (uint32_t)i, &pfa2);
      const double pr_d = dp_det_ratio_pd (delta[i], 1e-3, g[i], sg * sg);
      printf ("  ratio: gamma %.3f, %.2f deg: n %d, threshold %.3f, "
              "measured Pd %.4f, Pfa %.1e; at n %d derived %.4f, measured "
              "%.4f\n",
              g[i], sdeg[i], n, dp_det_ratio_threshold (1e-3, n), pd, pfa,
              delta[i], pr_d, pd_d);
      DP_CHECK (n == want[i]);
      DP_CHECK (pd > 0.99 - se);
      DP_CHECK (pfa < 2e-3);
      DP_CHECK (fabs (pr_d - pd_d) < 3.0 * sqrt (pr_d * (1.0 - pr_d) / nb));
    }
  DP_CHECK (CLOSE (dp_det_ratio_pd (31, 1e-3, 0.0, 0.0), 1e-3, 1e-6));
  DP_CHECK (dp_det_ratio_block_len (0.0, 0.0, 1e-3, 0.99, 1000) == 0);
  DP_CHECK (dp_det_ratio_block_len (2.0, -1.0, 1e-3, 0.99, 1000) == 0);
  DP_CHECK (dp_det_ratio_block_len (2.0, 0.0, 0.0, 0.99, 1000) == 0);
  DP_CHECK (dp_det_ratio_block_len (2.0, 0.0, 1e-3, 1.0, 1000) == 0);
  DP_CHECK (dp_det_ratio_block_len (2.0, 0.0, 1e-3, 0.99, 1) == 0);
  /* A signal too weak for any block under the cap. */
  DP_CHECK (dp_det_ratio_block_len (1e-6, 0.0, 1e-3, 0.99, 100000) == 0);
  DP_CHECK (isnan (dp_det_ratio_pd (0, 1e-3, 1.0, 0.0)));
  /* High n gamma: the integrand oscillates at about sqrt(n gamma / 2) a unit
     of the scaled axis, so a fixed step aliased there (doppler review C4).
     At n 200 and gamma 1000 the block's mean is hundreds of its sd's past
     the threshold: the probability is 1 to double precision, and the step
     scaled to the oscillation reads it. Past the panel cap (at n 2,
     between gamma 10^7.95 and 10^8) the function returns the limit, within
     Chebyshev's 1 / w^2 < 1.04e-8: the two sides of the cap agree within
     that, so a caller sees no step, and block_len sizes a lock at a design
     C/N0 of 120 dB-Hz (gamma 3.2e8 at the 2.2 GHz 415.1 point) at 2. The
     failing case is what it returned before: NaN past the cap, which
     block_len read as no block, refusing a receiver whose lock detects at
     certainty. */
  {
    const double hi = dp_det_ratio_pd (200, 1e-3, 1000.0, 0.0);
    printf ("  ratio Pd at n 200, gamma 1000: %.12f\n", hi);
    DP_CHECK (fabs (hi - 1.0) < 1e-9);
    const double in  = dp_det_ratio_pd (2, 1e-3, pow (10.0, 7.95), 0.0);
    const double out = dp_det_ratio_pd (2, 1e-3, 1e8, 0.0);
    printf ("  either side of the panel cap at n 2: %.15f, %.15f\n", in, out);
    DP_CHECK (!isnan (in) && !isnan (out) && fabs (in - out) < 1.04e-8);
    /* The inside point came from the quadrature, not the limit: it is not
       exactly 1 (so a cap moved lower, reading 1 on both sides, is red). */
    DP_CHECK (in != 1.0);
    DP_CHECK (out == 1.0);
    DP_CHECK (dp_det_ratio_block_len (3.18e8, 0.0, 1e-3, 0.99, 64) == 2);
  }
  DP_CHECK (isnan (dp_det_ratio_threshold (0.0, 31)));
  /* The least block that detects under a threshold cap, against a count up
     from the bottom. It must meet both conditions, and one shorter must miss
     one: at 100 a term the cap decides (block_len alone gives a few terms),
     at 1.884 the detection does. */
  for (int k = 0; k < 6; k++)
    {
      const double gk = k & 1 ? 1.884 : 100.0, v = 5.2e-3;
      const double cap = k < 2 ? 0.5 : k < 4 ? 0.9 : 0.05;
      const int    n  = dp_det_ratio_lock_len (gk, v, 1e-3, 0.99, cap, 100000);
      int          up = dp_det_ratio_block_len (gk, v, 1e-3, 0.99, 100000);
      while (dp_det_ratio_threshold (1e-3, up) > cap)
        up++;
      printf ("  lock length: gamma %.3f, threshold <= %.2f: %d (counted "
              "%d)\n",
              gk, cap, n, up);
      DP_CHECK (n == up);
    }
  DP_CHECK (dp_det_ratio_lock_len (100.0, 1e-3, 1e-3, 0.99, 0.5, 100) == 34);
  DP_CHECK (dp_det_ratio_lock_len (100.0, 1e-3, 1e-3, 0.99, 0.5, 34) == 34);
  DP_CHECK (dp_det_ratio_lock_len (100.0, 1e-3, 1e-3, 0.99, 0.5, 33) == 0);
  DP_CHECK (dp_det_ratio_lock_len (100.0, 1e-3, 1e-3, 0.99, 1.0, 100) == 5);
  DP_CHECK (dp_det_ratio_lock_len (100.0, 1e-3, 1e-3, 0.99, 0.0, 100) == 0);
  DP_CHECK (dp_det_ratio_lock_len (100.0, 1e-3, 1e-3, 0.99, NAN, 100) == 0);
  DP_CHECK (dp_det_ratio_lock_len (0.0, 1e-3, 1e-3, 0.99, 0.5, 100) == 0);
  return 0;
}

/* det_ratio_pd() against values from elsewhere. Without jitter R is a ratio of
 * a noncentral and a central chi-square, so these are scipy.stats.ncf.sf (f,
 * n, n, 2 n gamma) at f = scipy.stats.f.isf (pfa, n, n), which an integral
 * over the two densities gives to 12 digits too. With jitter they are this
 * function's own on 75 times the steps, 4 times the angles and 3 times the
 * axis. Sabotages, each -> red: DET_RATIO_PD_TAIL at 10; the axis cut at 30;
 * 60 panel pairs. And the worst of a short block, whose integrand the axis
 * cuts off: what the header says it is off by, and no less than half. */
static int
test_ratio_pd_accuracy (void)
{
  static const struct
  {
    int    n;
    double pfa, gamma, phase_var, pd;
  } at[] = {
    { 5, 1e-3, 10.0, 0.0, 0.378502458050089 },
    { 13, 1e-3, 2.4, 0.0, 0.445197287727304 },
    { 34, 1e-3, 2.397, 0.0, 0.994418938472370 },
    { 43, 1e-5, 1.884, 0.0, 0.806465298145307 },
    { 128, 1e-3, 0.5, 0.0, 0.807849345255873 },
    { 400, 1e-8, 0.3, 0.0, 0.162729280794340 },
    { 2000, 1e-3, 0.1, 0.0, 0.839411142399270 },
    { 5, 1e-3, 10.0, 0.03, 0.177900633142489 },
    { 13, 0.03, 2.069, 5.224e-3, 0.893438030342169 },
    { 34, 1e-3, 2.398, 5.224e-3, 0.992342008714368 },
    { 37, 0.03, 2.069, 5.224e-3, 0.999943071034209 },
    { 43, 1e-5, 1.884, 0.02, 0.696250386367465 },
    { 64, 1e-3, 100.0, 0.2, 0.999999783445057 },
    { 400, 1e-3, 0.3, 0.1, 0.773901893816628 },
  };
  double worst = 0.0;
  for (size_t i = 0; i < sizeof at / sizeof *at; i++)
    {
      const double pd
          = dp_det_ratio_pd (at[i].n, at[i].pfa, at[i].gamma, at[i].phase_var);
      const double off = fabs (pd - at[i].pd);
      DP_CHECK (off < 1e-9);
      worst = off > worst ? off : worst;
    }
  printf ("  ratio Pd against values from elsewhere: within %.1e\n", worst);
  /* Each where the error is largest over pfa 0.03 to 1e-5 and gamma 1e-3 to
     1e3: scipy.stats.ncf.sf's again, and with jitter the integral over 75
     times the axis. */
  static const struct
  {
    int    n;
    double pfa, gamma, phase_var, pd, says;
  } cut[] = {
    { 1, 1e-5, 1e-3, 0.0, 1.000999833e-05, 0.06 },
    { 3, 1e-5, 7.498942093, 0.0, 5.340730811e-04, 1e-3 },
    { 5, 1e-5, 1.77827941, 0.0, 3.039444276e-04, 2.3e-5 },
    { 8, 1e-5, 1e-3, 0.0, 1.007717897e-05, 2e-7 },
    { 8, 0.0127, 500.0, 0.37, 0.1262448, 4.3e-4 },
    { 13, 0.0044, 939.0, 0.19, 0.651206046, 2.5e-5 },
    { 13, 1e-5, 1e-3, 0.0, 1.011641591e-05, 1e-10 },
  };
  for (size_t i = 0; i < sizeof cut / sizeof *cut; i++)
    {
      const double off = fabs (dp_det_ratio_pd (cut[i].n, cut[i].pfa,
                                                cut[i].gamma, cut[i].phase_var)
                               - cut[i].pd);
      DP_CHECK (off < cut[i].says);
      DP_CHECK (i == 6 || off > 0.5 * cut[i].says);
    }
  return 0;
}

/* ── The two-sample lock sizer and the transition hold (D9 §12 row 1) ──────
 * Pins: the rectangle at 3.37 dB (H1 mean 0.462, H0 S(0) 0.914, pd 0.99)
 * gives B = 126, threshold 0.2636, n_up 2, n_down 3. Symsync's convention
 * (mean 0.440, S(0) 1.3426, pd 0.9) gives its 133 and 0.311. The hold's
 * gap tail at B = 126, Pe = 0.019 is 8.46e-5 at k = 19 and 3.9e-4 at k = 18.
 * The design's target is alpha = 5e-4 (measurements log, D9 §12): the
 * smallest k meeting it at Pe = 0.019 is 17, and k = 19 is the choice whose
 * Pe ceiling, the largest Pe with tail(19) <= alpha, sits at 0.02378. The
 * pins are the design's own rule, not a target chosen for the test.
 * Sabotage: the tail under independent flips, 2 Pe (1 - Pe) per pair, gives
 * a far smaller tail and a smaller threshold, which the alpha pin refuses. ─
 */
static int
test_onmid_sizer (void)
{
  dp_det_onmid_t z = dp_det_size_onmid (0.462, 0.914, 1e-3, 0.99, 1e-6);
  DP_CHECK (z.avgs == 126);
  DP_CHECK (CLOSE (z.threshold, 0.2636, 2e-4));
  DP_CHECK (z.n_up == 2 && z.n_down == 3);

  z = dp_det_size_onmid (0.440, 1.3426, 1e-3, 0.9, 1e-6);
  DP_CHECK (z.avgs == 133);
  DP_CHECK (CLOSE (z.threshold, 0.311, 1e-3));

  /* Refusals: out-of-range arguments are not sized, and say so with
   * avgs == 0. */
  DP_CHECK (dp_det_size_onmid (0.0, 0.914, 1e-3, 0.99, 1e-6).avgs == 0);
  DP_CHECK (dp_det_size_onmid (0.462, 0.914, 0.99, 0.5, 1e-6).avgs == 0);
  DP_CHECK (dp_det_size_onmid (0.462, 0.914, 1e-3, 0.99, 1.5).avgs == 0);
  return 0;
}

/* Independent of the DP: enumerate every error pattern of B decisions,
 * weight each by pe^errors (1 - pe)^(B - errors), and count its adjacent
 * flips. That is the exact gap law the DP computes, with no shared code.
 * B <= 14 keeps 2^B small; the DP and the enumeration agree to rounding. */
static int
test_transition_enumeration (void)
{
  static const size_t Bs[]  = { 2, 3, 5, 8, 12, 14 };
  static const double pes[] = { 0.019, 0.1, 0.4 };
  for (size_t bi = 0; bi < sizeof Bs / sizeof Bs[0]; bi++)
    for (size_t pi = 0; pi < sizeof pes / sizeof pes[0]; pi++)
      {
        size_t B         = Bs[bi];
        double pe        = pes[pi];
        double tail[16]  = { 0 }; /* tail[k] = P(N_c >= k), k < B */
        double count[16] = { 0 };
        for (unsigned long m = 0; m < (1ul << B); m++)
          {
            int    e  = __builtin_popcountl (m);
            double pr = 1.0;
            for (int i = 0; i < e; i++)
              pr *= pe;
            for (size_t i = 0; i < B - (size_t)e; i++)
              pr *= 1.0 - pe;
            unsigned long flips = (m ^ (m >> 1)) & ((1ul << (B - 1)) - 1);
            count[__builtin_popcountl (flips)] += pr;
          }
        for (size_t k = B; k-- > 0;)
          tail[k] = count[k] + (k + 1 < B ? tail[k + 1] : 0.0);
        for (size_t k = 0; k < B; k++)
          DP_CHECK (CLOSE (
              dp_det_transition_tail (B, pe, (uint32_t)k, DP_DET_TRANS_GAP),
              tail[k], 1e-12));
      }
  return 0;
}

static int
test_transition_hold (void)
{
  DP_CHECK (CLOSE (dp_det_transition_tail (126, 0.019, 19, DP_DET_TRANS_GAP),
                   8.46e-5, 2e-7));
  DP_CHECK (CLOSE (dp_det_transition_tail (126, 0.019, 18, DP_DET_TRANS_GAP),
                   3.918e-4, 5e-7));
  /* Data: a fair block is almost never held. */
  DP_CHECK (dp_det_transition_tail (126, 0.019, 19, DP_DET_TRANS_DATA)
            < 1e-12);

  uint32_t k    = 0;
  double   miss = 0.0;
  /* The design's rule at alpha = 5e-4: the smallest k at Pe = 0.019 is 17,
   * and k = 19 is the choice whose ceiling is 0.02378 (the largest Pe at
   * which tail(19) still meets alpha). The bracket pins the ceiling. */
  DP_CHECK (dp_det_transition_threshold (126, 0.019, 5e-4, &k, &miss)
            == DP_OK);
  DP_CHECK (k == 17);
  DP_CHECK (dp_det_transition_tail (126, 0.02377, 19, DP_DET_TRANS_GAP)
            <= 5e-4);
  DP_CHECK (dp_det_transition_tail (126, 0.02379, 19, DP_DET_TRANS_GAP)
            > 5e-4);
  /* Unreachable target: no k meets both sides; the miss is reported. */
  DP_CHECK (dp_det_transition_threshold (4, 0.4, 1e-12, &k, &miss)
            == DP_ERR_INVALID);
  DP_CHECK (miss > 0.0);
  /* The bisection must agree with a scan over every k on the public tails:
   * the smallest k meeting both sides, and the minimal worst-side miss on
   * refusal. The grid spans small and paper-sized blocks, and both regimes
   * of the target. */
  {
    static const size_t Bs[]  = { 2, 4, 33, 126 };
    static const double Pes[] = { 0.019, 0.1, 0.4 };
    static const double Ts[]  = { 1e-4, 1e-2, 1e-12 };
    for (size_t i = 0; i < sizeof Bs / sizeof Bs[0]; i++)
      for (size_t j = 0; j < sizeof Pes / sizeof Pes[0]; j++)
        for (size_t q = 0; q < sizeof Ts / sizeof Ts[0]; q++)
          {
            size_t B  = Bs[i];
            double pe = Pes[j], t = Ts[q];
            int    want_k    = -1;
            double want_miss = 2.0;
            for (uint32_t k = 0; k < B; k++)
              {
                double f = dp_det_transition_tail (B, pe, k, DP_DET_TRANS_GAP);
                double g
                    = dp_det_transition_tail (B, pe, k, DP_DET_TRANS_DATA);
                double worst = f > g ? f : g;
                if (want_k < 0 && f <= t && g <= t)
                  want_k = (int)k;
                if (worst < want_miss)
                  want_miss = worst;
              }
            uint32_t got_k    = 0;
            double   got_miss = -1.0;
            int rc = dp_det_transition_threshold (B, pe, t, &got_k, &got_miss);
            if (want_k >= 0)
              {
                DP_CHECK (rc == DP_OK && (int)got_k == want_k);
              }
            else
              {
                DP_CHECK (rc == DP_ERR_INVALID);
                DP_CHECK (CLOSE (got_miss, want_miss, 1e-12));
              }
          }
  }
  /* Argument range. */
  DP_CHECK (dp_det_transition_tail (1, 0.019, 1, DP_DET_TRANS_GAP) < 0.0);
  DP_CHECK (dp_det_transition_tail (126, 0.019, 200, DP_DET_TRANS_GAP) < 0.0);
  return 0;
}

/* dp_det_rate_interval(): the interval on a rate over a fixed number of
   trials. Its coverage is computed, not sampled: at each true rate, the
   binomial weight of the counts whose interval holds it. */
static void
test_rate_interval (void)
{
  dp_det_rate_t r = dp_det_rate_interval (95.0, 100.0, 0.95);
  DP_CHECK (fabs (r.p_hat - 0.95) < 1e-12);
  DP_CHECK (fabs (r.lo - 0.88825) < 1e-5 && fabs (r.hi - 0.97846) < 1e-5);
  DP_CHECK (r.conf == 0.95 && r.successes == 95.0 && r.trials == 100.0);

  enum
  {
    N = 50
  };
  double cover = 0.0, normal = 0.0;
  for (int j = 1; j < 100; j++)
    {
      const double p   = j / 100.0;
      double       pmf = pow (1.0 - p, N);
      for (int k = 0; k <= N; k++)
        {
          r = dp_det_rate_interval (k, N, 0.95);
          if (r.lo <= p && p <= r.hi)
            cover += pmf / 99.0;
          /* The failing case: the normal approximation at the ESTIMATED
             rate, a point at none and at all. */
          const double q = (double)k / N;
          if (fabs (q - p) <= 1.959964 * sqrt (q * (1.0 - q) / N))
            normal += pmf / 99.0;
          pmf *= (double)(N - k) / (double)(k + 1) * p / (1.0 - p);
        }
    }
  DP_CHECK (cover > 0.945 && cover < 0.965);
  DP_CHECK (normal < 0.94);

  /* None and all are not certainties, and the ends are exact. */
  r = dp_det_rate_interval (0.0, 100.0, 0.95);
  DP_CHECK (r.lo == 0.0 && r.hi > 0.03 && r.hi < 0.04);
  r = dp_det_rate_interval (100.0, 100.0, 0.95);
  DP_CHECK (r.hi == 1.0 && r.lo > 0.96 && r.lo < 0.97);
  /* More confidence is wider; anything outside (0, 1) selects 0.95. */
  DP_CHECK (dp_det_rate_interval (5.0, 100.0, 0.99).hi
            > dp_det_rate_interval (5.0, 100.0, 0.95).hi);
  DP_CHECK (dp_det_rate_interval (5.0, 100.0, 0.0).conf == 0.95);
  /* An expected count need not be whole. */
  DP_CHECK (dp_det_rate_interval (4.5, 100.0, 0.95).hi
            < dp_det_rate_interval (5.0, 100.0, 0.95).hi);
  /* No trials say nothing; an impossible count is refused. */
  r = dp_det_rate_interval (0.0, 0.0, 0.95);
  DP_CHECK (isnan (r.p_hat) && r.lo == 0.0 && r.hi == 1.0);
  r = dp_det_rate_interval (3.0, 2.0, 0.95);
  DP_CHECK (isnan (r.p_hat) && isnan (r.lo) && isnan (r.hi));
  r = dp_det_rate_interval (-1.0, 2.0, 0.95);
  DP_CHECK (isnan (r.p_hat) && isnan (r.lo) && isnan (r.hi));
}

int
main (void)
{

  /* ── marcum_q: special cases ─────────────────────────────────────── */

  /* b <= 0 must return 1.0 regardless of a and m. */
  DP_CHECK (dp_marcum_q (1, 0.0, 0.0) == 1.0);
  DP_CHECK (dp_marcum_q (1, 3.0, 0.0) == 1.0);
  DP_CHECK (dp_marcum_q (3, 2.0, -1.0) == 1.0);

  /* ── marcum_q: Q_M(0, b) = exp(-v) * sum_{j=0}^{M-1} v^j/j! ──── */

  /* M=1: Q_1(0, b) = exp(-b^2/2) */
  DP_CHECK (CLOSE (dp_marcum_q (1, 0.0, 1.0), exp (-0.5), 1e-12));
  DP_CHECK (CLOSE (dp_marcum_q (1, 0.0, 2.0), exp (-2.0), 1e-12));

  /* M=2: Q_2(0, b) = exp(-v)*(1 + v),  v = b^2/2 */
  /* v = 2: Q_2(0, 2) = exp(-2)*(1+2) = 3*exp(-2) */
  DP_CHECK (CLOSE (dp_marcum_q (2, 0.0, 2.0), 3.0 * exp (-2.0), 1e-12));

  /* ── marcum_q: values with nonzero a (reference: Python series) ── */
  DP_CHECK (CLOSE (dp_marcum_q (1, 2.0, 1.0), 0.9181076963694063, 1e-10));
  DP_CHECK (CLOSE (dp_marcum_q (1, 1.0, 2.0), 0.2690120600359100, 1e-10));
  DP_CHECK (CLOSE (dp_marcum_q (2, 1.0, 1.0), 0.9407902191465286, 1e-10));
  DP_CHECK (CLOSE (dp_marcum_q (1, 3.0, 2.0), 0.8867207544023923, 1e-10));

  /* ── marcum_q: monotonicity ──────────────────────────────────────── */
  /* Larger a  =>  higher probability (better SNR helps detection). */
  DP_CHECK (dp_marcum_q (1, 1.0, 2.0) < dp_marcum_q (1, 2.0, 2.0));
  /* Larger b  =>  lower probability (harder threshold to cross). */
  DP_CHECK (dp_marcum_q (1, 2.0, 3.0) < dp_marcum_q (1, 2.0, 1.0));
  /* Higher order M (more integration) with same a, b. */
  DP_CHECK (dp_marcum_q (1, 1.5, 1.5) < dp_marcum_q (2, 1.5, 1.5));

  /* ── det_threshold ───────────────────────────────────────────────── */
  /* Roundtrip: exp(-eta^2/2) must recover pfa. */
  {
    double eta4  = dp_det_threshold (1e-4);
    double eta6  = dp_det_threshold (1e-6);
    double eta10 = dp_det_threshold (1e-10);
    DP_CHECK (CLOSE (exp (-0.5 * eta4 * eta4), 1e-4, 1e-14));
    DP_CHECK (CLOSE (exp (-0.5 * eta6 * eta6), 1e-6, 1e-14));
    DP_CHECK (CLOSE (exp (-0.5 * eta10 * eta10), 1e-10, 1e-14));
    /* Known value. */
    DP_CHECK (CLOSE (eta6, 5.256521769756932, 1e-10));
  }

  /* ── det_pd ──────────────────────────────────────────────────────── */
  {
    double eta = dp_det_threshold (1e-6);

    /* At snr=0, Pd must equal Pfa (noise-only regime). */
    DP_CHECK (CLOSE (dp_det_pd (0.0, 1, eta), 1e-6, 1e-14));
    DP_CHECK (CLOSE (dp_det_pd (0.0, 4, eta), 1e-6, 1e-14));

    /* Higher SNR improves Pd. */
    DP_CHECK (dp_det_pd (0.5, 4, eta) < dp_det_pd (1.0, 4, eta));

    /* More dwell improves Pd at fixed SNR. */
    DP_CHECK (dp_det_pd (0.5, 1, eta) < dp_det_pd (0.5, 8, eta));

    /* Pd is bounded in [0, 1]. */
    DP_CHECK (dp_det_pd (10.0, 64, eta) <= 1.0);
    DP_CHECK (dp_det_pd (0.0, 1, eta) >= 0.0);
  }

  /* ── det_dwell ───────────────────────────────────────────────────── */
  {
    /* Very high SNR: single dwell is enough. */
    DP_CHECK (dp_det_dwell (100.0, 0.9, 1e-6, 256) == 1);

    /* Extremely low SNR: cannot meet target within max_dwell. */
    DP_CHECK (dp_det_dwell (0.001, 0.9, 1e-6, 10) == -1);

    /* Returned dwell achieves the target. */
    int m = dp_det_dwell (0.5, 0.9, 1e-6, 512);
    DP_CHECK (m > 0);
    if (m > 0)
      {
        double eta = dp_det_threshold (1e-6);
        DP_CHECK (dp_det_pd (0.5, m, eta) >= 0.9);
        /* Previous dwell should not suffice (minimum dwell property). */
        if (m > 1)
          DP_CHECK (dp_det_pd (0.5, m - 1, eta) < 0.9);
      }
  }

  /* ── det_snr ─────────────────────────────────────────────────────── */
  {
    /* Roundtrip: det_pd at returned SNR must meet pd_min. */
    double snr4  = dp_det_snr (4, 0.9, 1e-6);
    double snr8  = dp_det_snr (8, 0.9, 1e-6);
    double snr16 = dp_det_snr (16, 0.9, 1e-6);
    double eta   = dp_det_threshold (1e-6);

    DP_CHECK (dp_det_pd (snr4, 4, eta) >= 0.9 - 1e-12);
    DP_CHECK (dp_det_pd (snr8, 8, eta) >= 0.9 - 1e-12);
    DP_CHECK (dp_det_pd (snr16, 16, eta) >= 0.9 - 1e-12);

    /* More dwell requires less SNR (coherent gain). */
    DP_CHECK (snr16 < snr8);
    DP_CHECK (snr8 < snr4);

    /* Result is non-negative. */
    DP_CHECK (snr4 >= 0.0);
  }

  /* ── det_threshold_power ─────────────────────────────────────────── */
  {
    /* Roundtrip: exp(-p) must recover pfa. */
    double p4  = dp_det_threshold_power (1e-4);
    double p6  = dp_det_threshold_power (1e-6);
    double p10 = dp_det_threshold_power (1e-10);
    DP_CHECK (CLOSE (exp (-p4), 1e-4, 1e-14));
    DP_CHECK (CLOSE (exp (-p6), 1e-6, 1e-14));
    DP_CHECK (CLOSE (exp (-p10), 1e-10, 1e-14));
    /* Known value: -ln(1e-6) = 6·ln(10). */
    DP_CHECK (CLOSE (p6, 6.0 * log (10.0), 1e-12));
    /* Relationship to amplitude threshold: p = eta^2/2. */
    double eta6 = dp_det_threshold (1e-6);
    DP_CHECK (CLOSE (p6, 0.5 * eta6 * eta6, 1e-12));
  }

  /* ── det_pd_power ────────────────────────────────────────────────── */
  {
    double p   = dp_det_threshold_power (1e-6);
    double eta = dp_det_threshold (1e-6);

    /* At snr_power=0, Pd must equal Pfa. */
    DP_CHECK (CLOSE (dp_det_pd_power (0.0, 1, p), 1e-6, 1e-14));

    /* Equivalence with amplitude detector:
     * det_pd_power(snr^2, M, p) == det_pd(snr, M, eta)
     * because Q_1(sqrt(2M)*snr, eta) == Q_1(sqrt(2M*snr^2), sqrt(2p))
     * and eta = sqrt(2p). */
    DP_CHECK (
        CLOSE (dp_det_pd_power (4.0, 1, p), dp_det_pd (2.0, 1, eta), 1e-12));
    DP_CHECK (
        CLOSE (dp_det_pd_power (1.0, 4, p), dp_det_pd (1.0, 4, eta), 1e-12));

    /* Higher snr_power improves Pd. */
    DP_CHECK (dp_det_pd_power (0.5, 4, p) < dp_det_pd_power (2.0, 4, p));
    /* More dwell improves Pd at fixed snr_power. */
    DP_CHECK (dp_det_pd_power (1.0, 1, p) < dp_det_pd_power (1.0, 8, p));
  }

  /* ── det_dwell_power ─────────────────────────────────────────────── */
  {
    /* Equivalence: det_dwell_power(snr^2) == det_dwell(snr). */
    int m_amp = dp_det_dwell (0.5, 0.9, 1e-6, 512);
    int m_pow = dp_det_dwell_power (0.25, 0.9, 1e-6, 512); /* 0.25 = 0.5^2 */
    DP_CHECK (m_amp == m_pow);
    DP_CHECK (m_pow > 0);

    /* Returned dwell achieves the target for power detector. */
    if (m_pow > 0)
      {
        double p = dp_det_threshold_power (1e-6);
        DP_CHECK (dp_det_pd_power (0.25, m_pow, p) >= 0.9);
        if (m_pow > 1)
          DP_CHECK (dp_det_pd_power (0.25, m_pow - 1, p) < 0.9);
      }
  }

  /* ── det_snr_power ───────────────────────────────────────────────── */
  {
    /* Roundtrip: det_pd_power at returned snr_power must meet pd_min. */
    double sp4 = dp_det_snr_power (4, 0.9, 1e-6);
    double sp8 = dp_det_snr_power (8, 0.9, 1e-6);
    double p   = dp_det_threshold_power (1e-6);

    DP_CHECK (dp_det_pd_power (sp4, 4, p) >= 0.9 - 1e-12);
    DP_CHECK (dp_det_pd_power (sp8, 8, p) >= 0.9 - 1e-12);

    /* More dwell requires less power SNR. */
    DP_CHECK (sp8 < sp4);

    /* Equivalence: det_snr_power = det_snr^2. */
    double sa4 = dp_det_snr (4, 0.9, 1e-6);
    DP_CHECK (CLOSE (sp4, sa4 * sa4, 1e-8));
  }

  /* ── det_ema_alpha ───────────────────────────────────────────────── */
  {
    /* No gain requested (or possible): no averaging. */
    DP_CHECK (dp_det_ema_alpha (0.0, 0.0) == 1.0);
    DP_CHECK (dp_det_ema_alpha (10.0, 5.0) == 1.0);

    /* alpha = 2*gin/(gin+gout): 20 dB gain -> 1/alpha = 50.5 regardless
       of where the pair sits on the dB axis (only the gain matters). */
    double a20 = dp_det_ema_alpha (0.0, 20.0);
    DP_CHECK (CLOSE (1.0 / a20, 50.5, 1e-9));
    DP_CHECK (CLOSE (dp_det_ema_alpha (10.0, 30.0), a20, 1e-12));

    /* The forward relation holds: SNR_out = SNR_in * (2 - a) / a. */
    double a    = dp_det_ema_alpha (3.0, 27.0);
    double gain = (2.0 - a) / a;
    DP_CHECK (CLOSE (10.0 * log10 (gain), 24.0, 1e-9));
  }

  /* ── det_verify_count / det_verify_delay ─────────────────────────── */
  {
    /* Compounding: p^n <= target at the returned n, not at n-1. */
    DP_CHECK (dp_det_verify_count (1e-3, 1e-6) == 2);
    DP_CHECK (dp_det_verify_count (1e-3, 1e-9) == 3);
    DP_CHECK (dp_det_verify_count (0.5, 1e-3) == 10);
    DP_CHECK (pow (0.5, 10) <= 1e-3 && pow (0.5, 9) > 1e-3);

    /* Exact log multiple stays exact (the pre-ceil nudge): 0.1^6 = 1e-6. */
    DP_CHECK (dp_det_verify_count (0.1, 1e-6) == 6);

    /* Degenerate edges. */
    DP_CHECK (dp_det_verify_count (1e-3, 0.5) == 1); /* budget already met  */
    DP_CHECK (dp_det_verify_count (0.0, 1e-6) == 1); /* impossible look     */
    DP_CHECK (dp_det_verify_count (1.0, 0.5) == INT_MAX); /* unreachable     */
    /* A look just short of certain needs ~1.4e13 looks, past an int: the
     * count saturates like the certain look's, never wraps (#2112). */
    DP_CHECK (dp_det_verify_count (1.0 - 1e-12, 1e-6) == INT_MAX);
    DP_CHECK (dp_det_verify_count (0.9999999999999999, 0.5) == INT_MAX);

    /* Run waiting time: classic 2-straight-heads = 6 tosses; the p -> 1
     * limit is exactly n; p = 0 never completes. */
    DP_CHECK (CLOSE (dp_det_verify_delay (0.5, 2), 6.0, 1e-12));
    DP_CHECK (dp_det_verify_delay (1.0, 8) == 8.0);
    DP_CHECK (isinf (dp_det_verify_delay (0.0, 3)));
    DP_CHECK (CLOSE (dp_det_verify_delay (0.9, 8),
                     (1.0 - pow (0.9, 8)) / (pow (0.9, 8) * 0.1), 1e-9));

    /* n clamps to 1: a run of one success is a plain geometric wait. */
    DP_CHECK (CLOSE (dp_det_verify_delay (0.5, 0), 2.0, 1e-12));
  }

  /* ── det_threshold_f ─────────────────────────────────────────────── */
  {
    /* Exact special cases: F(2,2) tail is 1/(1+g), so the quantile is
     * (1-pfa)/pfa; F(4,4) reduces to the cubic I_x(2,2) = x^2(3-2x). */
    DP_CHECK (CLOSE (dp_det_threshold_f (1e-3, 2), 999.0, 1e-6));
    DP_CHECK (CLOSE (dp_det_threshold_f (1e-3, 4), 53.4358291, 1e-4));
    DP_CHECK (CLOSE (dp_det_threshold_f (1e-3, 16), 5.2048, 5e-4));
    DP_CHECK (CLOSE (dp_det_threshold_f (1e-3, 64), 2.1931, 5e-4));

    /* Monotone: more DOF hardens the estimate (smaller quantile); a
     * looser pfa lowers the gate. */
    DP_CHECK (dp_det_threshold_f (1e-3, 8) > dp_det_threshold_f (1e-3, 9));
    DP_CHECK (dp_det_threshold_f (1e-2, 16) < dp_det_threshold_f (1e-3, 16));

    /* Odd n is first-class (no even-n restriction). */
    double g15 = dp_det_threshold_f (1e-3, 15),
           g16 = dp_det_threshold_f (1e-3, 16);
    DP_CHECK (g15 > g16 && g16 > 1.0);

    /* Invalid inputs fail closed, to NaN (gh-1513). */
    DP_CHECK (isnan (dp_det_threshold_f (0.0, 16)));
    DP_CHECK (isnan (dp_det_threshold_f (1.0, 16)));
    DP_CHECK (isnan (dp_det_threshold_f (1e-3, 0)));
  }

  /* ── det_threshold_f_dof ─────────────────────────────────────────── */
  {
    /* scipy.stats.f.isf (pfa, d1, d2), 1.17.1: odd and even DOF, either one
     * the larger, a median, and a floor of 2e9 DOF. */
    static const struct
    {
      double pfa;
      int    d1, d2;
      double f;
    } ref[] = {
      { 1e-3, 1, 1, 405284.0679028482 },
      { 1e-6, 1, 26, 40.344107638385445 },
      { 1e-6, 2, 52, 18.23261127611839 },
      { 1e-8, 3, 1200, 13.597106937674047 },
      { 1e-3, 7, 40, 4.435546743950183 },
      { 0.5, 5, 9, 0.939160205675872 },
      { 1e-9, 2, 2000000000, 20.723266079955216 },
    };
    for (size_t i = 0; i < sizeof ref / sizeof ref[0]; i++)
      {
        const double f
            = dp_det_threshold_f_dof (ref[i].pfa, ref[i].d1, ref[i].d2);
        DP_CHECK (fabs (f / ref[i].f - 1.0) < 1e-6);
      }

    /* The closed form at d1 = 2: d2/2 (pfa^(-2/d2) - 1). */
    DP_CHECK (fabs (dp_det_threshold_f_dof (1e-6, 2, 10)
                        / (5.0 * (pow (1e-6, -0.2) - 1.0))
                    - 1.0)
              < 1e-9);

    /* The floor known, it is the chi-square gate; estimated from few
     * cells it is far above it, which is what the gate is for. */
    const double known = pow (dp_det_threshold_noncoherent (1e-6, 2), 2) / 4.0;
    DP_CHECK (fabs (dp_det_threshold_f_dof (1e-6, 4, 200000000) / known - 1.0)
              < 1e-5);
    DP_CHECK (dp_det_threshold_f_dof (1e-6, 4, 32) > 1.5 * known);

    /* The equal-DOF spelling is the same law, to the bit. */
    DP_CHECK (dp_det_threshold_f_dof (1e-3, 15, 15)
              == dp_det_threshold_f (1e-3, 15));

    DP_CHECK (isnan (dp_det_threshold_f_dof (0.0, 1, 16)));
    DP_CHECK (isnan (dp_det_threshold_f_dof (1.0, 1, 16)));
    DP_CHECK (isnan (dp_det_threshold_f_dof (NAN, 1, 16)));
    DP_CHECK (isnan (dp_det_threshold_f_dof (1e-3, 0, 16)));
    DP_CHECK (isnan (dp_det_threshold_f_dof (1e-3, 1, 0)));
  }

  /* ── det_q_inv ───────────────────────────────────────────────────── */
  {
    /* Inverts the tail it claims to: Q(eta) must come back to p. A stub
     * returning any constant fails this at every p. */
    const double ps[] = { 5e-6, 1e-5, 1e-3, 1e-2, 0.1, 0.3 };
    for (size_t i = 0; i < sizeof (ps) / sizeof (ps[0]); i++)
      {
        double eta = dp_det_q_inv (ps[i]);
        DP_CHECK (eta > 0.0);
        DP_CHECK (
            CLOSE (0.5 * erfc (eta * M_SQRT1_2), ps[i], 1e-12 + 1e-9 * ps[i]));
      }

    /* The anchor the carrier lock metric is stated in: 0.5 / 0.1132 is
     * 4.42 sigma, a per-look Pfa of 5e-6 (carrier_nda_core.h). */
    DP_CHECK (CLOSE (dp_det_q_inv (5e-6), 4.4172, 1e-4));

    /* It is NOT det_threshold, and that is why it exists: the envelope
     * law gives 4.9409 where this gives 4.4172. A check for "about 4-5"
     * would pass on the wrong function, so pin the GAP. */
    DP_CHECK (CLOSE (dp_det_threshold (5e-6), 4.9409, 1e-4));
    DP_CHECK (dp_det_threshold (5e-6) - dp_det_q_inv (5e-6) > 0.5);

    /* Monotone decreasing, exactly 0 at the median, and NaN -- not the
     * median's 0.0 -- outside (0, 1) (gh-1513). */
    DP_CHECK (dp_det_q_inv (1e-6) > dp_det_q_inv (1e-3));
    DP_CHECK (dp_det_q_inv (0.5) == 0.0);
    DP_CHECK (isnan (dp_det_q_inv (0.0)));
    DP_CHECK (isnan (dp_det_q_inv (1.0)));
  }

  /* ── det_dwell_gauss / det_threshold_gauss ───────────────────────── */
  {
    /* Definitional: both formulas re-derived from det_q_inv itself, so a
     * transcription error in either implementation shows up here. */
    double mean = 0.4, var = 0.5, pd = 0.99, pfa = 1e-5;
    double qa = dp_det_q_inv (pfa), qd = dp_det_q_inv (pd), sep = qa - qd;
    DP_CHECK (dp_det_dwell_gauss (mean, var, pd, pfa)
              == (int)ceil (var * (sep / mean) * (sep / mean)));
    DP_CHECK (CLOSE (dp_det_threshold_gauss (mean, pd, pfa), qa * mean / sep,
                     1e-12));

    /* Q_inv(pd) is NEGATIVE above the median, so the separation is a sum
     * of two tails. Getting that sign wrong halves the dwell, which is
     * the transcription error worth pinning explicitly. */
    DP_CHECK (qd < 0.0 && sep > qa);

    /* Equivalence with symsync's shipped erfcinv-direct convention:
     *   avgs = 2*var*((erfcinv(2*pfa) - erfcinv(2*pd))/mean)^2
     * The sqrt(2) cancels in the threshold and the leading 2 absorbs it
     * in the dwell, so the two forms are the SAME formula. This pins
     * that, so the promotion cannot silently move symsync's numbers. */
    {
      double ea = dp_det_q_inv (pfa) * M_SQRT1_2; /* == erfcinv(2*pfa) */
      double ed = dp_det_q_inv (pd) * M_SQRT1_2;  /* == erfcinv(2*pd)  */
      double avgs_symsync
          = 2.0 * var * ((ea - ed) / mean) * ((ea - ed) / mean);
      double thr_symsync = ea * mean / (ea - ed);
      DP_CHECK (CLOSE (avgs_symsync, var * (sep / mean) * (sep / mean), 1e-9));
      DP_CHECK (
          CLOSE (thr_symsync, dp_det_threshold_gauss (mean, pd, pfa), 1e-12));
    }

    /* Scaling laws: the threshold is linear in the mean and blind to the
     * variance; the dwell falls as mean^2 and rises with var. */
    DP_CHECK (CLOSE (dp_det_threshold_gauss (0.8, pd, pfa),
                     2.0 * dp_det_threshold_gauss (0.4, pd, pfa), 1e-12));
    DP_CHECK (dp_det_threshold_gauss (mean, pd, pfa)
              == dp_det_threshold_gauss (mean, pd, pfa));
    DP_CHECK (dp_det_dwell_gauss (0.8, var, pd, pfa)
              < dp_det_dwell_gauss (0.4, var, pd, pfa));
    DP_CHECK (dp_det_dwell_gauss (mean, 2.0 * var, pd, pfa)
              > dp_det_dwell_gauss (mean, var, pd, pfa));
    /* A stricter budget costs looks. */
    DP_CHECK (dp_det_dwell_gauss (mean, var, 0.999, pfa)
              > dp_det_dwell_gauss (mean, var, 0.99, pfa));
    DP_CHECK (dp_det_dwell_gauss (mean, var, pd, 1e-9)
              > dp_det_dwell_gauss (mean, var, pd, 1e-5));

    /* Fail closed on every invalid input, and never return 0 looks. */
    DP_CHECK (dp_det_dwell_gauss (0.0, var, pd, pfa) == -1);  /* no signal   */
    DP_CHECK (dp_det_dwell_gauss (mean, 0.0, pd, pfa) == -1); /* no noise    */
    DP_CHECK (dp_det_dwell_gauss (mean, var, pfa, pd) == -1); /* pd <= pfa   */
    DP_CHECK (dp_det_dwell_gauss (mean, var, 1.0, pfa) == -1);
    DP_CHECK (dp_det_dwell_gauss (mean, var, pd, 0.0) == -1);
    DP_CHECK (dp_det_dwell_gauss (1e6, var, pd, pfa) >= 1); /* clamps, not 0 */
    DP_CHECK (isnan (dp_det_threshold_gauss (0.0, pd, pfa)));
    DP_CHECK (isnan (dp_det_threshold_gauss (mean, pfa, pd)));
  }

  /* ── det_threshold_noncoherent / det_pd_noncoherent / det_n_noncoh ─────
   *
   * The non-coherent trio, in C. It was covered only by
   * src/doppler/detection/tests/test_detection.py -- real coverage, in the
   * wrong language for the object whose header is the SSOT, and these three
   * are what correlator_core.c sizes its entire (M, N_nc) split with
   * (correlator_core.c:237, :275, :308). */
  {
    const double pfa = 1e-3;

    /* Reduce to the coherent helpers EXACTLY at one look. The header states
     * this as an equality, not an approximation, for both functions. */
    for (double p = 1e-6; p < 1e-1; p *= 100.0)
      DP_CHECK (dp_det_threshold_noncoherent (p, 1) == dp_det_threshold (p));
    {
      double eta = dp_det_threshold (1e-6);
      DP_CHECK (dp_det_pd_noncoherent (0.5, 8, 1, eta)
                == dp_det_pd (0.5, 8, eta));
      DP_CHECK (dp_det_pd_noncoherent (0.0, 8, 1, eta)
                == dp_det_pd (0.0, 8, eta));
    }

    /* The threshold SOLVES what it claims to solve: eta_nc is the b with
     * marcum_q(n_noncoh, 0, b) == pfa. Measured against marcum_q itself,
     * which is independently pinned above -- not against a literal. */
    for (int nc = 1; nc <= 16; nc *= 2)
      {
        double eta = dp_det_threshold_noncoherent (pfa, nc);
        DP_CHECK (CLOSE (dp_marcum_q (nc, 0.0, eta), pfa, 1e-9));
      }

    /* It GROWS with the look count -- §3 of docs/design/detection.md, and
     * the reason det_n_noncoh must re-derive it every iteration rather than
     * size against a fixed threshold. */
    {
      double prev = dp_det_threshold_noncoherent (pfa, 1);
      for (int nc = 2; nc <= 32; nc *= 2)
        {
          double eta = dp_det_threshold_noncoherent (pfa, nc);
          DP_CHECK (eta > prev);
          prev = eta;
        }
    }

    /* Pd at zero SNR is the per-test Pfa, for every look count. */
    for (int nc = 2; nc <= 8; nc *= 2)
      {
        double eta = dp_det_threshold_noncoherent (pfa, nc);
        DP_CHECK (CLOSE (dp_det_pd_noncoherent (0.0, 16, nc, eta), pfa, 1e-9));
      }

    /* Monotone in SNR, and bounded. */
    {
      double eta = dp_det_threshold_noncoherent (pfa, 4);
      DP_CHECK (dp_det_pd_noncoherent (0.2, 16, 4, eta)
                < dp_det_pd_noncoherent (0.4, 16, 4, eta));
      DP_CHECK (dp_det_pd_noncoherent (0.4, 16, 4, eta)
                < dp_det_pd_noncoherent (0.8, 16, 4, eta));
      DP_CHECK (dp_det_pd_noncoherent (10.0, 16, 4, eta) <= 1.0);
    }

    /* det_n_noncoh returns the MINIMUM look count meeting pd_min -- the
     * value one below must fail, at ITS OWN threshold (the whole point:
     * the threshold moves with the count, so re-deriving it is what makes
     * the minimality claim meaningful). */
    {
      const double snr = 0.25, pd_min = 0.9;
      const int    n_coh = 16;
      int          k     = dp_det_n_noncoh (snr, n_coh, pd_min, pfa, 256);
      DP_CHECK (k > 1);
      if (k > 1)
        {
          DP_CHECK (dp_det_pd_noncoherent (
                        snr, n_coh, k, dp_det_threshold_noncoherent (pfa, k))
                    >= pd_min);
          DP_CHECK (
              dp_det_pd_noncoherent (snr, n_coh, k - 1,
                                     dp_det_threshold_noncoherent (pfa, k - 1))
              < pd_min);
        }
      /* A strong signal needs one look; an impossible one is refused. */
      DP_CHECK (dp_det_n_noncoh (2.0, 16, 0.9, pfa, 64) == 1);
      DP_CHECK (dp_det_n_noncoh (1e-4, 1, 0.99, 1e-9, 4) == -1);
      /* Weaker signal, more looks. */
      DP_CHECK (dp_det_n_noncoh (0.25, 16, 0.9, pfa, 256)
                > dp_det_n_noncoh (0.40, 16, 0.9, pfa, 256));
    }
  }

  /* ── det_threshold_f: the header's 41x, re-derived ────────────────────
   *
   * Nothing here is a defect. A threshold built on a noise reference
   * estimated from n samples inherits that estimate's uncertainty --
   * sigma_hat^2 = sum Im^2 / n is sigma^2*chi2(n)/n, good to sqrt(2/n) --
   * and det_threshold_f exists precisely because doppler prices that
   * correctly. What was missing is that the header quotes one number for
   * it ("41x at n = 16, pfa = 1e-3") and no code re-derived it, so the
   * figure could drift from the arithmetic with no gate noticing.
   *
   * The ratio is a multiplier on the false-alarm RATE, which is not a
   * cost and cannot be added to a link budget. The number a caller
   * actually budgets is the same shortfall taken in the threshold
   * instead -- 3.27 dB at n = 16, about 1 dB at n = 100 -- and that table
   * lives in the certification report (section 2.4), which regenerates it
   * rather than quoting it.
   *
   * THE DEGREES OF FREEDOM ARE THE TRAP, so the derivation comes first --
   * a comparator picked because it reproduces 41 would be fitting, not
   * measuring. Under H0 a burst's n prompts give sum Re^2 ~ s^2*chi2(n)
   * and sum Im^2 ~ s^2*chi2(n), so R^2 = n*F(n,n), which is the header's
   * law. A caller who treats sum Im^2 / n as though it were exactly s^2
   * believes R^2 ~ chi2(n) instead, and gates at that distribution's
   * upper-pfa quantile. det_threshold_noncoherent(pfa, M) solves
   * marcum_q(M, 0, b) = pfa, which IS P(chi2(2M) > b^2) -- so 2M = n and
   * the comparator sits at M = n/2. Pricing it at M = n gives 4.8x here:
   * a plausible number, off by almost ten.
   *
   * EVEN n ONLY, enforced below rather than left to the sweep to avoid.
   * `n / 2` is integer division, so at odd n this prices chi2(n-1) -- the
   * same gate as n-1 -- and overstates the penalty by about a fifth (89x
   * against a true 73.7x at n = 5). doppler cannot express an odd-dof
   * known-noise gate at all, while det_threshold_f handles odd n
   * deliberately, because a burst's prompt count is whatever the burst
   * contained. So the COMPARISON is an even-n statement even though the
   * gate it recommends is not.
   *
   * Cross-checked against scipy while this was written, as a third
   * opinion sharing no code with either: det_threshold_noncoherent(pfa,
   * n/2) matches chi2(n).isf(pfa) to 1e-15, det_threshold_f matches
   * f.isf(pfa, n, n), and f.sf(eta^2/n, n, n) gives the same 41.0x. */
  {
    const double pfa = 1e-3;
    /* Invert det_threshold_f: it is monotone DECREASING in pfa, so bisect
     * on the geometric mean to find the pfa a given quantile really buys. */
    for (int n = 4; n <= 64; n *= 4)
      {
        DP_CHECK (n % 2 == 0); /* see the even-n note above */
        double eta = dp_det_threshold_noncoherent (pfa, n / 2); /* chi2(n) */
        double g   = eta * eta / (double)n;                     /* F units */
        double lo = 1e-15, hi = 0.9999;
        for (int it = 0; it < 200; it++)
          {
            double mid = sqrt (lo * hi);
            if (dp_det_threshold_f (mid, n) > g)
              lo = mid;
            else
              hi = mid;
          }
        double realized = sqrt (lo * hi);

        /* The correct gate is always the stricter one ... */
        DP_CHECK (dp_det_threshold_f (pfa, n) > g);
        /* ... and the chi-square gate is off by the ratio the header
         * quotes: tens of times, shrinking as the estimate hardens. */
        DP_CHECK (realized > 20.0 * pfa);
        if (n == 16)
          DP_CHECK (CLOSE (realized / pfa, 41.0, 0.5));
      }
    /* Hardening is monotone: more dof, less penalty. */
    {
      double r[3];
      int    ns[3] = { 4, 16, 64 };
      for (int i = 0; i < 3; i++)
        {
          int n = ns[i];
          DP_CHECK (n % 2 == 0);
          double eta = dp_det_threshold_noncoherent (pfa, n / 2);
          double g   = eta * eta / (double)n;
          double lo = 1e-15, hi = 0.9999;
          for (int it = 0; it < 200; it++)
            {
              double mid = sqrt (lo * hi);
              if (dp_det_threshold_f (mid, n) > g)
                lo = mid;
              else
                hi = mid;
            }
          r[i] = sqrt (lo * hi);
        }
      DP_CHECK (r[0] > r[1] && r[1] > r[2]);
    }
  }

  /* ── the even-dof restriction, pinned rather than described ───────────
   *
   * det_threshold_noncoherent takes a LOOK COUNT and prices chi2(2M), so
   * there is no argument that yields an odd-dof gate: M = n/2 and
   * M = (n-1)/2 are the same integer for odd n, and the helper returns the
   * same threshold for both. That is what makes the 41x comparison above
   * an even-n statement, and it is asserted here so the restriction cannot
   * quietly stop being true -- a future helper that DID accept odd dof
   * would take this red, which is the correct signal to widen the section
   * above rather than a regression. */
  {
    const double pfa = 1e-3;
    for (int n = 3; n <= 17; n += 2)
      {
        DP_CHECK (dp_det_threshold_noncoherent (pfa, n / 2)
                  == dp_det_threshold_noncoherent (pfa, (n - 1) / 2));
        /* ... and the even neighbours genuinely differ, so the equality
           above is the collapse and not a constant function. */
        DP_CHECK (dp_det_threshold_noncoherent (pfa, (n + 1) / 2)
                  > dp_det_threshold_noncoherent (pfa, (n - 1) / 2));
      }
  }

  /* ── marcum_q across its STATED envelope (a, b <= 15) ──────────────────
   *
   * The header claims the Poisson-weighted series "converges in ~60 terms
   * for practical a, b <= 15". Every value pinned above sits at a <= 3 --
   * comfortably inside, and blind to a series that stops converging near
   * the edge of what the header promises. Measured against Monte-Carlo,
   * which is external to the series in a way another closed form would not
   * be: draw Rice(a, 1) directly and count exceedances.
   *
   * The tolerance is 5 binomial sigma at N draws, so it cannot flake: at
   * p ~ 0.5 that is 5*sqrt(0.25/N) = 0.0079 for N = 100k. */
  {
    const int    N        = 100000;
    const double pts[][2] = { { 8.0, 8.0 }, { 12.0, 14.0 }, { 15.0, 15.0 } };
    for (size_t i = 0; i < sizeof pts / sizeof pts[0]; i++)
      {
        const double a = pts[i][0], b = pts[i][1];
        uint32_t     st   = 12345u + (uint32_t)i * 777u;
        int          hits = 0;
        for (int k = 0; k < N; k++)
          {
            /* Rice(a, 1): |a + n|, n complex with unit variance per
             * component. Named locals -- two dp_gauss calls inside one
             * expression would evaluate in the compiler's chosen order. */
            double nr = dp_gauss (&st);
            double ni = dp_gauss (&st);
            double re = a + nr, im = ni;
            if (sqrt (re * re + im * im) > b)
              hits++;
          }
        double mc  = (double)hits / (double)N;
        double q   = dp_marcum_q (1, a, b);
        double tol = 5.0 * sqrt (q * (1.0 - q) / (double)N) + 1e-6;
        DP_CHECK (fabs (mc - q) < tol);
      }
    /* Still a probability at the very edge, and still monotone there --
     * a series that has stopped converging typically fails one of these
     * before it fails the Monte-Carlo comparison. */
    for (int m = 1; m <= 4; m++)
      {
        double q = dp_marcum_q (m, 15.0, 15.0);
        DP_CHECK (q >= 0.0 && q <= 1.0);
        DP_CHECK (dp_marcum_q (m, 15.0, 15.0) > dp_marcum_q (m, 15.0, 15.5));
      }
  }

  /* ── A probability outside its range fails closed (gh-1513) ─────────
   *
   * design/detection.md section 6 promises it. Before gh-1513 det_snr and
   * det_snr_power never returned on a bad pfa (the bracket doubled
   * forever), det_threshold gave NaN or inf and det_threshold_power a
   * finite wrong value. One block per helper, each over every shape of
   * "not a probability": both endpoints, both sides, NaN and both
   * infinities. A double helper returns NaN -- a threshold every
   * comparison is false against, so it never fires; an int helper returns
   * -1, its existing "not achievable". The valid-argument slot in each
   * call is a real design point, so only the probed argument is bad. */
  {
    const double bad[] = { 0.0, 1.0, -0.5, 1.5, NAN, INFINITY, -INFINITY };
    const size_t nbad  = sizeof (bad) / sizeof (bad[0]);
    const double pfa = 1e-3, pd = 0.9;

    /* pfa-only thresholds. */
    for (size_t i = 0; i < nbad; i++)
      DP_CHECK (isnan (dp_det_threshold (bad[i])));
    for (size_t i = 0; i < nbad; i++)
      DP_CHECK (isnan (dp_det_threshold_power (bad[i])));
    for (size_t i = 0; i < nbad; i++)
      {
        DP_CHECK (isnan (dp_det_threshold_noncoherent (bad[i], 1)));
        DP_CHECK (isnan (dp_det_threshold_noncoherent (bad[i], 4)));
      }
    for (size_t i = 0; i < nbad; i++)
      DP_CHECK (isnan (dp_det_threshold_f (bad[i], 16)));
    for (size_t i = 0; i < nbad; i++)
      DP_CHECK (isnan (dp_det_q_inv (bad[i])));

    /* (pd, pfa) helpers: each probability probed on its own. */
    for (size_t i = 0; i < nbad; i++)
      {
        DP_CHECK (isnan (dp_det_threshold_gauss (0.4, bad[i], pfa)));
        DP_CHECK (isnan (dp_det_threshold_gauss (0.4, pd, bad[i])));
      }
    for (size_t i = 0; i < nbad; i++)
      {
        DP_CHECK (dp_det_dwell_gauss (0.4, 1.0, bad[i], pfa) == -1);
        DP_CHECK (dp_det_dwell_gauss (0.4, 1.0, pd, bad[i]) == -1);
      }
    for (size_t i = 0; i < nbad; i++)
      {
        DP_CHECK (isnan (dp_det_snr (8, bad[i], pfa)));
        DP_CHECK (isnan (dp_det_snr (8, pd, bad[i])));
      }
    for (size_t i = 0; i < nbad; i++)
      {
        DP_CHECK (isnan (dp_det_snr_power (8, bad[i], pfa)));
        DP_CHECK (isnan (dp_det_snr_power (8, pd, bad[i])));
      }
    for (size_t i = 0; i < nbad; i++)
      {
        DP_CHECK (dp_det_dwell (100.0, bad[i], pfa, 64) == -1);
        DP_CHECK (dp_det_dwell (100.0, pd, bad[i], 64) == -1);
      }
    for (size_t i = 0; i < nbad; i++)
      {
        DP_CHECK (dp_det_dwell_power (100.0, bad[i], pfa, 64) == -1);
        DP_CHECK (dp_det_dwell_power (100.0, pd, bad[i], 64) == -1);
      }
    for (size_t i = 0; i < nbad; i++)
      {
        DP_CHECK (dp_det_n_noncoh (100.0, 1, bad[i], pfa, 64) == -1);
        DP_CHECK (dp_det_n_noncoh (100.0, 1, pd, bad[i], 64) == -1);
      }

    /* The lock-detector pair takes p_look on the CLOSED [0, 1]: an
     * impossible or a certain look is a real configuration with a pinned
     * answer above, so only the four shapes past the ends are invalid.
     * det_verify_count's budget stays open: 0 is never reached. */
    const double past[] = { -0.5, 1.5, NAN, INFINITY, -INFINITY };
    const size_t npast  = sizeof (past) / sizeof (past[0]);
    for (size_t i = 0; i < npast; i++)
      DP_CHECK (dp_det_verify_count (past[i], 1e-6) == -1);
    for (size_t i = 0; i < nbad; i++)
      DP_CHECK (dp_det_verify_count (1e-3, bad[i]) == -1);
    for (size_t i = 0; i < npast; i++)
      DP_CHECK (isnan (dp_det_verify_delay (past[i], 8)));
    /* ...and the closed ends still answer, not fail. */
    DP_CHECK (dp_det_verify_count (0.0, 1e-6) == 1);
    DP_CHECK (dp_det_verify_count (1.0, 0.5) == INT_MAX);
    DP_CHECK (dp_det_verify_delay (1.0, 8) == 8.0);
    DP_CHECK (isinf (dp_det_verify_delay (0.0, 3)));
  }

  /* ── det_pfa_cell: the Sidak split, inverted exactly ─────────────────
   *
   * n cells at det_pfa_cell(pfa, n) false-alarm together with
   * probability pfa -- the definition, checked by recomposing it. One
   * cell is pfa itself, and the split sits just above Bonferroni's pfa/n.
   *
   * Sabotage: return pfa / n_cells (Bonferroni) -- the recomposition
   * goes red. */
  {
    DP_CHECK (dp_det_pfa_cell (1e-3, 1.0) == 1e-3);
    DP_CHECK (isnan (dp_det_pfa_cell (0.0, 10.0)));
    DP_CHECK (isnan (dp_det_pfa_cell (1e-3, 0.5)));
    const double ns[] = { 2.0, 37.0, 1000.0, 1e6 };
    for (int i = 0; i < 4; i++)
      {
        const double pc   = dp_det_pfa_cell (1e-3, ns[i]);
        const double back = -expm1 (ns[i] * log1p (-pc));
        DP_CHECK (fabs (back - 1e-3) < 1e-15);
        DP_CHECK (pc > 1e-3 / ns[i] && pc < 1e-3);
      }
  }

  /* ── det_cn0_to_snr / det_snr_to_cn0: one convention, both ways ──────
   *
   * 60 dB-Hz at 1 MHz is 0 dB per sample, amplitude 1; and the two are
   * inverses. Sabotage: drop the sqrt -- the anchor goes red. Tolerances
   * are a few thousand ULP, not 1: pow under -ffast-math rounds differently
   * on aarch64, and a last-bit difference is not a defect (#1561). */
  DP_CHECK (fabs (dp_det_cn0_to_snr (60.0, 1e6) - 1.0) < 1e-12);
  DP_CHECK (fabs (dp_det_cn0_to_snr (70.0, 1e6) - sqrt (10.0)) < 1e-14);
  for (double c = 20.0; c <= 90.0; c += 7.5)
    DP_CHECK (
        fabs (dp_det_snr_to_cn0 (dp_det_cn0_to_snr (c, 2.5e6), 2.5e6) - c)
        < 1e-12);

  /* ── det_pd_cfar: a model of the detector it names ───────────────────
   *
   * A Monte-Carlo of the cell-averaging test itself -- the peak Rice(a, 1)
   * against T = eta sqrt(2/pi) times the mean magnitude of k cells, its
   * own included -- must match the model: within 0.02 at k = 16 and 128
   * (5 standard errors at 20000 trials; measured 0.003), and with signal
   * leaked into 4 reference cells the model must not be optimistic by
   * more than one standard error (measured 0.007 CONSERVATIVE). The known-
   * noise det_pd is 0.17 high at k = 16, which is why this exists. The
   * limits: k -> infinity is det_pd; a reference too small to hold the
   * gate is answered as det_pd; more leak can only lower Pd.
   *
   * Sabotage: g = t (drop the peak's own share of the reference) -- the
   * Monte-Carlo comparison goes red; return det_pd -- both go red. */
  {
    const double eta = dp_det_threshold (1e-3);
    const double T   = eta * sqrt (2.0 / M_PI);
    uint32_t     st  = 20260925u;
    struct
    {
      int    k, m;
      double leak;
    } cs[] = { { 16, 0, 0.0 }, { 128, 0, 0.0 }, { 32, 4, 40.0 } };
    for (int c = 0; c < 3; c++)
      {
        const double a   = sqrt (2.0 * 64.0) * 0.3;
        const double nu  = cs[c].m ? sqrt (cs[c].leak / cs[c].m) : 0.0;
        const int    N   = 20000;
        int          hit = 0;
        for (int t = 0; t < N; t++)
          {
            const double pk
                = cabs (a + M_SQRT2 * (double _Complex)dp_cgauss (&st));
            double sum = pk;
            for (int i = 1; i < cs[c].k; i++)
              sum += cabs ((i <= cs[c].m ? nu : 0.0)
                           + M_SQRT2 * (double _Complex)dp_cgauss (&st));
            hit += pk > T * sum / (double)cs[c].k;
          }
        const double mc    = (double)hit / (double)N;
        const double model = dp_det_pd_cfar (0.3, 64, eta, (double)cs[c].k,
                                             cs[c].leak, (double)cs[c].m);
        if (cs[c].m == 0)
          DP_CHECK (fabs (model - mc) < 0.02);
        else
          DP_CHECK (model < mc + 0.0035 && mc - model < 0.03);
        if (cs[c].k == 16)
          DP_CHECK (dp_det_pd (0.3, 64, eta) - mc > 0.1);
      }
    DP_CHECK (fabs (dp_det_pd_cfar (0.3, 64, eta, 1e12, 0.0, 0.0)
                    - dp_det_pd (0.3, 64, eta))
              < 1e-5);
    DP_CHECK (dp_det_pd_cfar (0.3, 64, eta, T + 0.5, 0.0, 0.0)
              == dp_det_pd (0.3, 64, eta));
    DP_CHECK (dp_det_pd_cfar (0.3, 64, eta, 32.0, 10.0, 0.0)
              == dp_det_pd_cfar (0.3, 64, eta, 32.0, 10.0, 31.0));
    double prev = 2.0;
    for (double l = 0.0; l <= 100.0; l += 10.0)
      {
        const double v = dp_det_pd_cfar (0.3, 64, eta, 32.0, l, 4.0);
        DP_CHECK (v <= prev);
        prev = v;
      }
  }

  DP_CHECK (test_ratio_sizing () == 0);
  DP_CHECK (test_ratio_pd_accuracy () == 0);
  DP_CHECK (test_onmid_sizer () == 0);
  DP_CHECK (test_transition_enumeration () == 0);
  DP_CHECK (test_transition_hold () == 0);
  test_rate_interval ();

  DP_TEST_END ("test_detection_core");
}
