/**
 * @file test_dp_ber.c
 * @brief Tests for the error-rate harness itself (native/tests/dp_ber_test.h).
 *
 * The harness exists to stop a receiver test reporting a confidently wrong
 * number, so the harness is exactly the thing that must not be wrong. Each
 * block below pins one of its claims, and several are deliberately built to
 * fail if the historic footgun were reintroduced:
 *
 *   - the confidence interval is EXACT, checked against the closed form at
 *     `r = 1` and by Monte-Carlo coverage at `r = 20`;
 *   - the alignment is DETECTED, so a marker correlated against unrelated
 *     symbols must be REJECTED, not resolved to a plausible lag;
 *   - scoring does NOT search: handed a wrong lag it must report chance. A
 *     `min over (lag, rotation)` implementation would quietly rescue it, and
 *     that is the bug this whole file is insurance against;
 *   - the marker symbols are excluded from the scored window;
 *   - the sanity gate rejects "better than theory" and rejects a spinning
 *     constellation that both truth-free validators would otherwise pass.
 */
#include "doppler/dp_complex.h"
#include "dp_ber_test.h"
#include "dp_rng_test.h"
#include "dp_test.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* --- stimulus helpers ---------------------------------------------------- */

/* rx[i] = constellation(truth[i + lag]) rotated by `phase`, plus AWGN at the
 * given per-quadrature sigma. Exactly the convention dp_ber_sync() resolves.
 */
static void
build (float _Complex *rx, size_t n_rx, const uint8_t *truth, size_t n_truth,
       int m, long lag, double phase, double sigma, uint64_t *st)
{
  double phi0 = dp_mpsk_phi0 (m);
  for (size_t i = 0; i < n_rx; i++)
    {
      long   t  = (long)i + lag;
      double th = phase;
      if (t >= 0 && (size_t)t < n_truth)
        th += 2.0 * DP_MPSK_PI * (double)truth[t] / (double)m + phi0;
      /* Sequenced. Two calls in one expression are INDETERMINATELY
         sequenced (C11 6.5.2.2p10) — not UB, but the order is the
         compiler's, and gcc and clang genuinely differ here: gcc evaluates
         the imaginary operand first, clang the real one. `make test` is gcc
         and `make coverage` is clang, so this line drew two different noise
         streams depending on the job. Pinned to gcc's order, the one the
         assertions were tuned against. */
      double n_im = sigma * dp_gauss64 (st);
      double n_re = sigma * dp_gauss64 (st);
      rx[i]       = (float)(cos (th) + n_re) + (float)(sin (th) + n_im) * I;
    }
}

/* --- 1. theory ----------------------------------------------------------- */

static void
test_theory (void)
{
  /* The textbook anchors. BPSK hits 1e-5 at 9.6 dB; QPSK's SER is ~2x BPSK's
     at the same Es/N0 because it carries two bits in the same energy. */
  DP_CHECK (fabs (dp_ber_theory_ser (2, pow (10.0, 0.96)) - 9.7e-6) < 1.0e-6);
  DP_CHECK_NEAR (dp_ber_theory_ser (4, 10.0), 2.0 * dp_ber_qfunc (sqrt (10.0)),
                 1e-15);
  DP_CHECK (dp_ber_theory_ser (8, 10.0) > dp_ber_theory_ser (4, 10.0));

  /* Gray QPSK is BPSK per bit: same BER at the same Eb/N0, i.e. QPSK at
     3 dB more Es/N0 than BPSK. */
  DP_CHECK_NEAR (dp_ber_theory_ber (4, 2.0 * 10.0),
                 dp_ber_theory_ber (2, 10.0), 1e-12);

  /* The SER=1e-3 operating points quoted in the loop-design rules. */
  DP_CHECK_NEAR (dp_ber_esn0_db_for_ser (2, 1e-3), 6.8, 0.15);
  DP_CHECK_NEAR (dp_ber_esn0_db_for_ser (4, 1e-3), 10.3, 0.15);
  DP_CHECK_NEAR (dp_ber_esn0_db_for_ser (8, 1e-3), 15.7, 0.15);

  /* Round-trip: the inverse really inverts. */
  for (int m = 2; m <= 8; m *= 2)
    for (double db = 4.0; db <= 18.0; db += 2.0)
      {
        double s = dp_ber_theory_ser (m, pow (10.0, db / 10.0));
        DP_CHECK_NEAR (dp_ber_esn0_db_for_ser (m, s), db, 0.01);
      }

  /* Outside the bracket there is no answer: NaN, never a bracket end. A
     zero SER used to return -10 dB ("very noisy"), and a rate above the
     bound at -10 dB returned -10 too, so a gate on the result read a
     fabricated Es/N0 as a measurement. */
  for (int m = 2; m <= 8; m *= 2)
    {
      DP_CHECK (isnan (dp_ber_esn0_db_for_ser (m, 0.0)));
      DP_CHECK (isnan (dp_ber_esn0_db_for_ser (m, -1.0e-3)));
      DP_CHECK (isnan (dp_ber_esn0_db_for_ser (m, 0.9)));
      DP_CHECK (isnan (dp_ber_esn0_db_for_ser (m, 1.0)));
    }

  /* #2651: no signal is a coin flip per bit, for every M -- as theory_ser
     gives its chance rate there. A negative ratio used to reach sqrt() and
     return NaN for BPSK/QPSK. 0.5 is CHOSEN, not the formulas' limit: BPSK
     and QPSK approach it from just above 0, but 8PSK's SER/3 approaches
     2Q(0)/3 = 1/3, so its curve steps there by design. */
  {
    static const int ms[] = { 2, 4, 8 };
    for (size_t i = 0; i < 3; i++)
      {
        DP_CHECK (dp_ber_theory_ber (ms[i], -1.0) == 0.5);
        DP_CHECK (dp_ber_theory_ber (ms[i], 0.0) == 0.5);
      }
    DP_CHECK (fabs (dp_ber_theory_ber (2, 1e-12) - 0.5) < 1e-5);
    DP_CHECK (fabs (dp_ber_theory_ber (4, 1e-12) - 0.5) < 1e-5);
    DP_CHECK (fabs (dp_ber_theory_ber (8, 1e-12) - 1.0 / 3.0) < 1e-5);
  }

  /* An M with no closed form here is refused, never answered with another
     M's formula: 16 used to read as 8-PSK and 0/1 as BPSK (#1913). The
     inverse needs its own guard -- a NaN bound passes every comparison in
     its range test, and the bisection would walk down to -10 dB. */
  {
    static const int bad_m[] = { -2, 0, 1, 3, 5, 16, 32 };
    for (size_t i = 0; i < sizeof bad_m / sizeof bad_m[0]; i++)
      {
        const int m = bad_m[i];
        DP_CHECK (isnan (dp_ber_theory_ser (m, 10.0)));
        DP_CHECK (isnan (dp_ber_theory_ser (m, 0.0)));
        DP_CHECK (isnan (dp_ber_theory_ber (m, 10.0)));
        DP_CHECK (isnan (dp_ber_esn0_db_for_ser (m, 1e-3)));
      }
    DP_CHECK (isnan (dp_ber_evm_scatter_floor_db (1)));
    DP_CHECK (isnan (dp_ber_evm_scatter_floor_db (0)));
    /* The EVM floor IS general in M: 16 is a real constellation. */
    DP_CHECK (!isnan (dp_ber_evm_scatter_floor_db (16)));
    {
      float _Complex ones[32];
      for (size_t i = 0; i < 32; i++)
        ones[i] = 1.0f;
      DP_CHECK (isnan (dp_ber_evm_db (ones, 32, 0, 32, 1)));
      DP_CHECK (!isnan (dp_ber_evm_db (ones, 32, 0, 32, 2)));
    }
  }

  /* The endpoints are in-bracket: a rate equal to the bound at -10 dB is
     -10 dB, not NaN, and the bisection lands on it. */
  DP_CHECK_NEAR (
      dp_ber_esn0_db_for_ser (2, dp_ber_theory_ser (2, pow (10.0, -1.0))),
      -10.0, 1e-9);
}

/* --- 2. the confidence interval ------------------------------------------ */

static void
test_ci_exact (void)
{
  /* r = 1 has a closed form: the interval is [-ln(1-a/2)/N, -ln(a/2)/N].
     At 99% that is [0.0050125/N, 5.29832/N]. This is the case a normal
     approximation gets worst, and the one that proves the quantiles really
     come from the exact Gamma relation. */
  dp_ber_ci_t c = dp_ber_ci (1, 1000, 0.99);
  DP_CHECK_NEAR (c.lo * 1000.0, -log (0.995), 1e-6);
  DP_CHECK_NEAR (c.hi * 1000.0, -log (0.005), 1e-6);
  DP_CHECK_NEAR (c.rel, 1.0, 1e-12);

  /* r = 0 is not an error: the one-sided exact bound p <= -ln(alpha)/N still
     holds, and reporting it is how "no errors in N symbols" is stated. */
  c = dp_ber_ci (0, 10000, 0.99);
  DP_CHECK (c.p_hat == 0.0);
  DP_CHECK (c.lo == 0.0);
  DP_CHECK_NEAR (c.hi * 10000.0, -log (0.01), 1e-6);

  /* The point estimate is the UNBIASED (r-1)/(N-1), not the naive r/N. */
  c = dp_ber_ci (200, 200000, 0.99);
  DP_CHECK_NEAR (c.p_hat, 199.0 / 199999.0, 1e-15);
  DP_CHECK_NEAR (c.rel, 1.0 / sqrt (200.0), 1e-12);
  DP_CHECK (c.lo < c.p_hat && c.p_hat < c.hi);

  /* The width is set by the ERROR count alone -- the property that makes
     inverse binomial sampling worth the trouble. Two runs with the same r and
     wildly different N must have the same RELATIVE interval. (Not to the last
     bit: the limits scale as 1/N while the unbiased point estimate carries a
     1/(N-1), so the ratios agree to O(1/N), not exactly.) */
  {
    dp_ber_ci_t a = dp_ber_ci (200, 200000, 0.99);
    dp_ber_ci_t b = dp_ber_ci (200, 20000000, 0.99);
    DP_CHECK_NEAR (a.hi / a.p_hat, b.hi / b.p_hat, 1e-3);
    DP_CHECK_NEAR (a.lo / a.p_hat, b.lo / b.p_hat, 1e-3);
    DP_CHECK_NEAR (a.hi * 200000.0, b.hi * 20000000.0,
                   1e-9); /* exact in N*p */
  }

  /* More errors -> tighter, monotonically. */
  {
    double prev = INFINITY;
    for (unsigned long r = 2; r <= 512; r *= 2)
      {
        dp_ber_ci_t k = dp_ber_ci (r, r * 1000, 0.99);
        double      w = k.hi / k.lo;
        DP_CHECK (w < prev);
        prev = w;
      }
  }

  /* 200 errors is the documented ~7% relative / ~+-18% at 99%. */
  {
    dp_ber_ci_t k = dp_ber_ci (200, 200000, 0.99);
    DP_CHECK (k.hi / k.p_hat > 1.13 && k.hi / k.p_hat < 1.25);
    DP_CHECK (k.lo / k.p_hat > 0.79 && k.lo / k.p_hat < 0.89);
  }

  /* A wider confidence level must give a wider interval. */
  {
    dp_ber_ci_t a = dp_ber_ci (50, 50000, 0.95);
    dp_ber_ci_t b = dp_ber_ci (50, 50000, 0.99);
    DP_CHECK (b.lo < a.lo && b.hi > a.hi);
  }
}

/* Monte-Carlo the actual coverage: run true inverse binomial sampling at a
 * known rate and count how often the 99% interval contains it. This is the
 * only test that can catch a quantile that is subtly the wrong tail. */
static void
test_ci_coverage (void)
{
  const unsigned long r = 20;
  const double        p = 0.01, conf = 0.99;
  const int           trials  = 3000;
  uint64_t            st      = 0xC0FFEEu;
  int                 covered = 0;

  for (int t = 0; t < trials; t++)
    {
      unsigned long errs = 0, n = 0;
      dp_ber_ci_t   c;
      while (errs < r)
        {
          n++;
          if (dp_uni64 (&st) < p)
            errs++;
        }
      c = dp_ber_ci (errs, n, conf);
      if (c.lo <= p && p <= c.hi)
        covered++;
    }
  /* Exact intervals are conservative, so coverage sits at or a little above
     the nominal level; a one-tail slip would drop it far below. */
  DP_CHECK ((double)covered / trials >= 0.975);
  DP_CHECK ((double)covered / trials <= 1.0);
  printf ("  CI coverage at 99%%, r=%lu: %.3f\n", r, (double)covered / trials);
}

/* --- 3. alignment is detected, not searched ------------------------------ */

static void
test_sync_resolves (void)
{
  enum
  {
    NSYM = 6000
  };
  static uint8_t truth[NSYM];
  static float _Complex rx[NSYM];
  uint64_t st = 12345u;
  int      m  = 4;

  for (int i = 0; i < NSYM; i++)
    truth[i] = (uint8_t)(dp_xs64 (&st) % 4u);

  /* Several (lag, phase) combinations, including the negative lags an RRC
     front end really produces and a phase far from any constellation point. */
  {
    long   lags[]   = { 0, 7, -34, 137, -180 };
    double phases[] = { 0.0, 0.31, -1.9, 2.7 };
    for (size_t li = 0; li < sizeof lags / sizeof *lags; li++)
      for (size_t pi = 0; pi < sizeof phases / sizeof *phases; pi++)
        {
          dp_ber_sync_t   sy;
          dp_ber_marker_t mk = { NULL, 256, 1000, 0, 0 };
          double          d;
          build (rx, NSYM, truth, NSYM, m, lags[li], phases[pi], 0.15, &st);
          sy = dp_ber_sync (rx, NSYM, truth, NSYM, &mk, m, DP_BER_LAG_SPAN,
                            DP_BER_SYNC_PFA);
          DP_CHECK (sy.ok);
          DP_CHECK (sy.lag == lags[li]);
          d = sy.phase - phases[pi];
          while (d > DP_MPSK_PI)
            d -= 2.0 * DP_MPSK_PI;
          while (d < -DP_MPSK_PI)
            d += 2.0 * DP_MPSK_PI;
          DP_CHECK_NEAR (d, 0.0, 0.05);
          DP_CHECK (sy.margin_db > 6.0);
          DP_CHECK (!sy.saturated);
        }
  }

  /* A lag outside the search must SATURATE and be reported as untrustworthy,
     not silently resolved to the nearest in-range peak. That saturation flag
     is what turned an "SER 0.48" mystery into a one-line diagnosis. */
  {
    dp_ber_sync_t   sy;
    dp_ber_marker_t mk = { NULL, 256, 1000, 0, 0 };
    build (rx, NSYM, truth, NSYM, m, 0, 0.0, 0.15, &st);
    sy = dp_ber_sync (rx, NSYM, truth, NSYM, &mk, m, 20, DP_BER_SYNC_PFA);
    DP_CHECK (sy.ok); /* lag 0 is inside +-20 */
    build (rx, NSYM, truth, NSYM, m, 137, 0.0, 0.15, &st);
    sy = dp_ber_sync (rx, NSYM, truth, NSYM, &mk, m, 20, DP_BER_SYNC_PFA);
    DP_CHECK (!sy.ok);
  }
}

/* A blind marker that lands in a run of identical symbols can fix no
 * alignment at any Es/N0: the run correlates alike at every lag. The
 * stimulus is the async DSSS receiver's at the 415.1-B-1 point: BPSK with
 * a 275-symbol all-zero code-only window in each 1000-symbol frame, the
 * frame start drawn. A caller that places its marker at "settle + span"
 * sits inside that window for some draws -- a clean 10 dB burst read as
 * unaligned, 281 of 960 in the run that found it. dp_ber_marker_place()
 * moves it to the first stretch the detector can resolve, and leaves a
 * resolvable position where it is. */
static void
test_marker_skips_a_degenerate_stretch (void)
{
  enum
  {
    NSYM  = 6000,
    FRAME = 1000,
    IDLE  = 275,
    OFF   = 619 /* the frame start, drawn: the window opens at 381 */
  };
  static uint8_t truth[NSYM];
  static float _Complex rx[NSYM];
  uint64_t     st     = 2026u;
  const int    m      = 2;
  const long   lag    = 37;
  const double sigma  = sqrt (0.5 / pow (10.0, 10.0 / 10.0));
  const size_t settle = 185; /* + the span puts the marker at 385 */

  for (int i = 0; i < NSYM; i++)
    {
      size_t pos = ((size_t)i + OFF) % FRAME;
      truth[i]   = pos < IDLE ? 0u : (uint8_t)(dp_xs64 (&st) & 1u);
    }
  build (rx, NSYM, truth, NSYM, m, lag, 0.4, sigma, &st);

  /* Where the old rule put it: inside the window, refused. */
  const size_t    t_old = settle + (size_t)DP_BER_LAG_SPAN;
  dp_ber_marker_t mk    = { NULL, DP_BER_SYNC_SYMS, t_old, 0, 0 };
  DP_CHECK ((t_old + OFF) % FRAME < IDLE);
  dp_ber_sync_t sy = dp_ber_sync (rx, NSYM, truth, NSYM, &mk, m,
                                  DP_BER_LAG_SPAN, DP_BER_SYNC_PFA);
  DP_CHECK (!sy.ok);

  /* Placed: past the window, and the same detector resolves the lag. */
  size_t t = dp_ber_marker_place (truth, NSYM, rx, NSYM, m, t_old, 0,
                                  DP_BER_LAG_SPAN, DP_BER_SYNC_PFA, 1);
  DP_CHECK (t != SIZE_MAX && t > t_old);
  mk.t0 = t;
  sy    = dp_ber_sync (rx, NSYM, truth, NSYM, &mk, m, DP_BER_LAG_SPAN,
                       DP_BER_SYNC_PFA);
  DP_CHECK (sy.ok);
  DP_CHECK (sy.lag == lag);

  /* Backward from the end, the same: the last frame's window is at
     5381..5655, and a marker asked for at 5400 moves earlier. */
  t = dp_ber_marker_place (truth, NSYM, rx, NSYM, m, 5400, 0, DP_BER_LAG_SPAN,
                           DP_BER_SYNC_PFA, -1);
  DP_CHECK (t != SIZE_MAX && t < 5400);
  mk.t0 = t;
  sy    = dp_ber_sync (rx, NSYM, truth, NSYM, &mk, m, DP_BER_LAG_SPAN,
                       DP_BER_SYNC_PFA);
  DP_CHECK (sy.ok && sy.lag == lag);

  /* A resolvable position is left where it is, so no caller that never sat
     in a degenerate stretch changes the symbols it measures. */
  DP_CHECK ((2881u + OFF) % FRAME == 500u); /* data either side */
  DP_CHECK (dp_ber_marker_place (truth, NSYM, rx, NSYM, m, 2881, 0,
                                 DP_BER_LAG_SPAN, DP_BER_SYNC_PFA, 1)
            == 2881);

  /* At the record's end there is no lag span of truth past the marker,
     and the detector needs none: the last whole marker, on data, stays.
     (A placement that wanted the span refused here, and a validator's
     end-of-burst slip check read a clean burst as SLIPPED.) */
  DP_CHECK (((size_t)NSYM - DP_BER_SYNC_SYMS + OFF) % FRAME == 363u);
  DP_CHECK (dp_ber_marker_place (truth, NSYM, rx, NSYM, m,
                                 NSYM - DP_BER_SYNC_SYMS, 0, DP_BER_LAG_SPAN,
                                 DP_BER_SYNC_PFA, -1)
            == (size_t)NSYM - DP_BER_SYNC_SYMS);

  /* And the one-call path aligns the burst the old placement lost. */
  {
    dp_ber_t        acc;
    dp_ber_report_t r;
    dp_ber_init (&acc, m, DP_BER_TARGET_ERRORS);
    r = dp_ber_measure (&acc, rx, NSYM, truth, NSYM, 10.0, settle, 1, NULL);
    DP_CHECK (r.aligned);
    DP_CHECK (r.lag == lag);
    dp_ber_free (&acc);
  }

  /* A record that is all one run has nowhere to place one. */
  memset (truth, 0, sizeof truth);
  DP_CHECK (dp_ber_marker_place (truth, NSYM, NULL, 0, m, t_old, 0,
                                 DP_BER_LAG_SPAN, DP_BER_SYNC_PFA, 1)
            == SIZE_MAX);
}

/* The placement asks the detector itself, so it knows what a narrow search
 * costs: the floor of +-8 lags is a mean of 10, and a clean 64-symbol BPSK
 * marker cannot pass 1e-6 on it, at any start (doppler#3568). The same
 * marker over +-32 lags can. */
static void
test_marker_placement_knows_a_narrow_search (void)
{
  enum
  {
    NSYM = 2000,
    MARK = 64
  };
  static uint8_t truth[NSYM];
  uint64_t       st = 3568u;
  for (int i = 0; i < NSYM; i++)
    truth[i] = (uint8_t)(dp_xs64 (&st) & 1u);
  DP_CHECK (dp_ber_marker_place (truth, NSYM, NULL, 0, 2, 200, MARK, 8,
                                 DP_BER_SYNC_PFA, 1)
            == SIZE_MAX);
  DP_CHECK (dp_ber_marker_place (truth, NSYM, NULL, 0, 2, 200, MARK, 32,
                                 DP_BER_SYNC_PFA, 1)
            != SIZE_MAX);
}

/* A stretch the clean replay resolves can still refuse a perfect link: the
 * received noise adds to every off-peak lag's power, the CFAR floor rises,
 * and a marker that overlaps a constant run (whose own correlation already
 * lifts that floor) falls under the threshold with every decision right
 * (doppler#3131: 256 of 256 correct at 10 dB, 0.63 dB short, at the 415.1
 * pull-in's seed 8). The same stimulus as above, 10 dB, every start across
 * one frame:
 *   - the defect exists: some start the noiseless guard (rx NULL) accepts
 *     is refused by the sync on the received symbols;
 *   - the fix holds: from EVERY start, the guarded placement (rx given)
 *     lands where the sync aligns, at the true lag.
 * Sabotage: drop the measured noise (s2 = 0), fix the lag sweep at 0, or
 * drop the peak's quantile -> some placement is refused, red. The
 * runner's noise term does not bind here; it is pinned on its own, by
 * test_marker_runner_bears_the_noise(). */
/* The guard as it was before doppler#3131, the control: the truth replayed
   noiselessly around the marker, aligned at lag 0 by the detector. */
static int
_clean_replay_aligns (const uint8_t *truth, size_t n_truth, int m, size_t t)
{
  const size_t span = (size_t)DP_BER_LAG_SPAN, n = DP_BER_SYNC_SYMS;
  const size_t a = t > span ? t - span : 0;
  const size_t b = t + n + span < n_truth ? t + n + span : n_truth;
  float _Complex rep[DP_BER_SYNC_SYMS + 2 * DP_BER_LAG_SPAN];
  if (t + n > n_truth)
    return 0;
  for (size_t i = 0; i < b - a; i++)
    rep[i] = cexpf (
        I * (float)(2.0 * M_PI * truth[a + i] / m + dp_mpsk_phi0 (m)));
  const dp_ber_align_t al
      = dp_ber_align_detect (rep, b - a, truth + a, b - a, m, t - a, n, 0,
                             (int)DP_BER_LAG_SPAN, DP_BER_SYNC_PFA);
  return al.ok && al.lag == 0;
}

/* The placement scan over one frame: a constant run of IDLE zero symbols in
   every FRAME, the rest uniform over the m symbols, the link at lag 37 and
   Es/N0 `esn0_db`, every start in [1000, 2000). Counts the starts the clean
   replay accepts that the sync refuses (the defect), the starts placed,
   and the placements the sync refuses (the guard's failures). */
static void
_placement_scan (int m, double esn0_db, uint64_t seed, size_t *clean_refused,
                 size_t *placed, size_t *guarded_refused)
{
  enum
  {
    NSYM  = 6000,
    FRAME = 1000,
    IDLE  = 275,
    OFF   = 619
  };
  static uint8_t truth[NSYM];
  static float _Complex rx[NSYM];
  uint64_t     st    = seed;
  const long   lag   = 37;
  const double sigma = sqrt (0.5 / pow (10.0, esn0_db / 10.0));
  for (int i = 0; i < NSYM; i++)
    {
      size_t pos = ((size_t)i + OFF) % FRAME;
      if (pos < IDLE)
        {
          truth[i] = 0u;
          continue;
        }
      /* one draw a data symbol, as the m = 2 scan always drew */
      const uint64_t r = dp_xs64 (&st);
      truth[i] = m == 2 ? (uint8_t)(r & 1u) : (uint8_t)(r % (uint64_t)m);
    }
  build (rx, NSYM, truth, NSYM, m, lag, 0.4, sigma, &st);
  *clean_refused = *guarded_refused = *placed = 0;
  for (size_t t = 1000; t < 2000; t++)
    {
      dp_ber_marker_t mk = { NULL, DP_BER_SYNC_SYMS, 0, 0, 0 };
      dp_ber_sync_t   sy;
      if (_clean_replay_aligns (truth, NSYM, m, t))
        {
          mk.t0 = t;
          sy    = dp_ber_sync (rx, NSYM, truth, NSYM, &mk, m, DP_BER_LAG_SPAN,
                               DP_BER_SYNC_PFA);
          *clean_refused += !(sy.ok && sy.lag == lag);
        }
      const size_t at = dp_ber_marker_place (
          truth, NSYM, rx, NSYM, m, t, 0, DP_BER_LAG_SPAN, DP_BER_SYNC_PFA, 1);
      if (at == SIZE_MAX)
        continue;
      (*placed)++;
      mk.t0 = at;
      sy    = dp_ber_sync (rx, NSYM, truth, NSYM, &mk, m, DP_BER_LAG_SPAN,
                           DP_BER_SYNC_PFA);
      *guarded_refused += !(sy.ok && sy.lag == lag);
    }
}

static void
test_marker_placement_survives_the_noise (void)
{
  size_t clean_refused, placed, guarded_refused;
  _placement_scan (2, 10.0, 2026u, &clean_refused, &placed, &guarded_refused);
  printf ("  placement over one frame at 10 dB: starts the clean replay "
          "accepted refused %zu, the guarded placement's %zu of %zu\n",
          clean_refused, guarded_refused, placed);
  DP_CHECK_MSG (clean_refused > 0,
                "the defect exists: a clean-accepted start refuses the link");
  DP_CHECK_MSG (placed == 1000, "every start finds a placement");
  DP_CHECK_MSG (guarded_refused == 0,
                "the guarded placement never refuses a link that aligns");
}

/* The same guard at 8PSK (doppler#3387). Its noise term s2 is per complex
 * symbol and its self-correlation R(d) takes the M-PSK phase difference
 * 2 pi (b' - b) / m: written for any m, and pinned at m = 2 above. Here the
 * same frame, symbols uniform over 8, at 25 dB:
 *   - the defect exists at m = 8 too: some start the noiseless guard
 *     accepts is refused by the sync (3 of them);
 *   - the guarded placement never refuses a link that aligns.
 * Why 25 dB: the phase convention decides the floor only where the truth's
 * own correlation, not the noise, dominates it. Measured with this
 * stimulus, the guard with R(d) at the BPSK convention (2 pi (b' - b) / 2)
 * places 0 of 1000 refused starts from 4 to 12 dB, 1 to 2 from 14 to
 * 20 dB, and 3 at 25 and 30 dB. Sabotage: /2 in place of /m in
 * ber_marker_holds()'s R(d) -> 3 placements refused, red. */
static void
test_marker_placement_8psk (void)
{
  size_t clean_refused, placed, guarded_refused;
  _placement_scan (8, 25.0, 2026u, &clean_refused, &placed, &guarded_refused);
  printf ("  8PSK placement over one frame at 25 dB: starts the clean replay "
          "accepted refused %zu, the guarded placement's %zu of %zu\n",
          clean_refused, guarded_refused, placed);
  DP_CHECK_MSG (clean_refused > 0, "the defect exists at m = 8 too");
  DP_CHECK_MSG (placed == 1000, "every start finds a placement at m = 8");
  DP_CHECK_MSG (guarded_refused == 0,
                "at m = 8 the guarded placement never refuses a link");
}

/* The runner gate bears the received noise too. A stretch whose truth
 * repeats 164 of the marker's 256 symbols 300 symbols on (the other 92
 * alternate agree and disagree, so they sum to 0) has its runner-up at
 * |R(300)| = 164 exactly: 20 log10 (256 / 164) = 3.9 dB clean, outside
 * the clean replay's +-200 search, and inside the window of every true
 * lag of 100 or more. At 10 dB the peak's low quantile (Q^-1(1e-6) noise
 * sigmas, about 17) leaves 3.3 dB, still over the detector's 3 dB gate;
 * the runner's own noise term (sqrt (n s2 ln 401), about 12) takes it
 * under. So: the noiseless question accepts the stretch, the guard on the
 * received symbols refuses it. That shows the term binds, not that this
 * link is lost: the rx here sits at lag 37, whose search never reaches
 * offset 300 (its sync reads the runner 12.8 dB down), and even at a lag
 * of 100 or more the noise adds in random phase, so the expected runner
 * stays near 3.9 dB. The noise term and the quantile bound the runner at
 * the sync's own Pfa, not at its mean: conservative by construction.
 * Sabotage: drop the runner's noise term -> accepted, red. */
/* The stretch, at any even m: the truth's marker at T repeats KEEP of its
   256 symbols D on, and the other 92 alternate a phase step of 0 and pi
   (+0 and +m/2), so they cancel and |R(D)| = KEEP exactly; the link at
   lag 37 and 10 dB. Returns whether the clean replay accepts T, whether the
   noiseless question accepts it, and whether the guard on the received
   symbols does. At m = 2 the step is the XOR the BPSK test always used. */
static void
_runner_scan (int m, unsigned keep, uint64_t seed, int *clean_ok,
              int *noiseless_ok, int *received_ok)
{
  enum
  {
    NSYM = 3000,
    T    = 1000,
    D    = 300
  };
  static uint8_t truth[NSYM];
  static float _Complex rx[NSYM];
  uint64_t     st    = seed;
  const double sigma = sqrt (0.5 / pow (10.0, 10.0 / 10.0));
  for (int i = 0; i < NSYM; i++)
    {
      const uint64_t r = dp_xs64 (&st);
      truth[i] = m == 2 ? (uint8_t)(r & 1u) : (uint8_t)(r % (uint64_t)m);
    }
  for (unsigned j = 0; j < DP_BER_SYNC_SYMS; j++)
    truth[T + D + j]
        = (uint8_t)((truth[T + j]
                     + (j < keep ? 0u : (j & 1u) * (unsigned)(m / 2)))
                    % (unsigned)m);
  build (rx, NSYM, truth, NSYM, m, 37, 0.4, sigma, &st);
  *clean_ok     = _clean_replay_aligns (truth, NSYM, m, T);
  *noiseless_ok = dp_ber_marker_place (truth, NSYM, NULL, 0, m, T, 0,
                                       DP_BER_LAG_SPAN, DP_BER_SYNC_PFA, 1)
                  == T;
  *received_ok  = dp_ber_marker_place (truth, NSYM, rx, NSYM, m, T, 0,
                                       DP_BER_LAG_SPAN, DP_BER_SYNC_PFA, 1)
                  == T;
}

static void
test_marker_runner_bears_the_noise (void)
{
  int clean_ok, noiseless_ok, received_ok;
  _runner_scan (2, 164u, 3131u, &clean_ok, &noiseless_ok, &received_ok);
  DP_CHECK_MSG (clean_ok,
                "premise: the offset is outside the clean replay's search");
  DP_CHECK_MSG (noiseless_ok, "the noiseless question accepts the stretch");
  DP_CHECK_MSG (!received_ok,
                "the runner's noise refuses it on the received symbols");
}

/* The runner's noise terms at 8PSK (doppler#3387): s2 is the output noise
 * PER COMPLEX SYMBOL, the M2M4 estimate, whatever m is, and the peak's low
 * quantile splits it between the two quadratures, sqrt (n s2 / 2). The
 * same stretch at m = 8, its cancelling symbols a step of 0 and pi (+0,
 * +4), with KEEP = 160 so |R(300)| = 160 (4.08 dB clean): sized so BOTH
 * terms decide. At 10 dB, s2 = 0.1, k = Q^-1(1e-6) = 4.75:
 *   head:            a_lo = 256 - k sqrt (256 s2 / 2) = 239.0 against a
 *                    runner of 160 + sqrt (256 s2 ln 401) = 172.4: 2.84 dB,
 *                    under the 3 dB gate, refused;
 *   /8 in a_lo:      247.5 against 172.4: 3.14 dB, accepted;
 *   s2 scaled 2/m:   247.5 against 166.2: 3.46 dB, accepted.
 * KEEP = 164 (the BPSK test's) leaves /8 at 2.96 dB, which nothing sees;
 * the window for KEEP is (156.8, 162.8]. The margins are 0.16 and 0.14 dB
 * against the measured s2, on this seed: a change to the noise draw can
 * move them, and the case says which way. Sabotages: s2 *= 2.0 / m in
 * ber_marker_holds(), or sqrt (nn * s2 / 8.0) in a_lo -> accepted, red;
 * the m = 2 twin stays green under the first, where 2/m is 1. */
static void
test_marker_runner_bears_the_noise_8psk (void)
{
  int clean_ok, noiseless_ok, received_ok;
  _runner_scan (8, 160u, 3131u, &clean_ok, &noiseless_ok, &received_ok);
  DP_CHECK_MSG (clean_ok, "premise at m = 8: outside the clean replay");
  DP_CHECK_MSG (noiseless_ok, "at m = 8 the noiseless question accepts it");
  DP_CHECK_MSG (!received_ok,
                "at m = 8 the runner's noise refuses it on the received "
                "symbols");
}

/* The false-alarm gate: a marker correlated against a stream that does NOT
 * contain it must be rejected. A `min over lag` search cannot fail this test
 * because it never asks the question -- it always returns its best lag. */
static void
test_sync_rejects_garbage (void)
{
  enum
  {
    NSYM = 4000
  };
  static uint8_t truth[NSYM], other[NSYM];
  static float _Complex rx[NSYM];
  uint64_t  st = 777u;
  int       m = 4, alarms = 0;
  const int trials = 50;

  for (int t = 0; t < trials; t++)
    {
      dp_ber_sync_t   sy;
      dp_ber_marker_t mk = { NULL, 256, 1000, 0, 0 };
      for (int i = 0; i < NSYM; i++)
        {
          truth[i] = (uint8_t)(dp_xs64 (&st) % 4u);
          other[i] = (uint8_t)(dp_xs64 (&st) % 4u);
        }
      /* rx carries `other`; the marker is taken from `truth`. */
      build (rx, NSYM, other, NSYM, m, 0, 0.0, 0.15, &st);
      sy = dp_ber_sync (rx, NSYM, truth, NSYM, &mk, m, DP_BER_LAG_SPAN,
                        DP_BER_SYNC_PFA);
      if (sy.ok)
        alarms++;
    }
  /* 50 trials x 401 lags at a 1e-6 whole-search Pfa: zero expected. */
  DP_CHECK (alarms == 0);
  printf ("  sync false alarms on unrelated data: %d/%d\n", alarms, trials);

  /* Pure noise, likewise. */
  {
    dp_ber_sync_t   sy;
    dp_ber_marker_t mk = { NULL, 256, 1000, 0, 0 };
    for (int i = 0; i < NSYM; i++)
      {
        truth[i]    = (uint8_t)(dp_xs64 (&st) % 4u);
        double n_im = dp_gauss64 (&st); /* gcc's order — see build() */
        double n_re = dp_gauss64 (&st);
        rx[i]       = (float)n_re + (float)n_im * I;
      }
    sy = dp_ber_sync (rx, NSYM, truth, NSYM, &mk, m, DP_BER_LAG_SPAN,
                      DP_BER_SYNC_PFA);
    DP_CHECK (!sy.ok);
  }

  /* A marker too short to identify an alignment says so, rather than
     returning a plausible wrong lag. sqrt(2*K*L) is the whole processing
     gain available, so 16 symbols genuinely cannot clear a 1e-6 gate over
     401 lags -- and the honest answer is "I cannot tell". */
  {
    dp_ber_sync_t   sy;
    dp_ber_marker_t mk = { NULL, 16, 1000, 0, 0 };
    for (int i = 0; i < NSYM; i++)
      truth[i] = (uint8_t)(dp_xs64 (&st) % 4u);
    build (rx, NSYM, truth, NSYM, m, 11, 0.0, 0.15, &st);
    sy = dp_ber_sync (rx, NSYM, truth, NSYM, &mk, m, DP_BER_LAG_SPAN,
                      DP_BER_SYNC_PFA);
    DP_CHECK (!sy.ok);
  }
}

/* --- 4. scoring does not search ------------------------------------------ */

static void
test_score_counts_exactly (void)
{
  enum
  {
    NSYM = 4000
  };
  static uint8_t truth[NSYM];
  static float _Complex rx[NSYM];
  uint64_t        st = 24680u;
  int             m  = 4;
  dp_ber_sync_t   sy;
  dp_ber_marker_t mk = { NULL, 256, 500, 0, 0 };
  dp_ber_t        acc;

  for (int i = 0; i < NSYM; i++)
    truth[i] = (uint8_t)(dp_xs64 (&st) % 4u);
  build (rx, NSYM, truth, NSYM, m, 5, 0.4, 0.0, &st); /* noise-free */

  /* Inject exactly 37 symbol errors, each a single-step neighbour so the
     Gray mapping makes it exactly one bit error too. */
  for (int k = 0; k < 37; k++)
    {
      size_t i = 1200 + (size_t)k * 13;
      long   t = (long)i + 5;
      double th
          = 0.4 + dp_mpsk_phi0 (m)
            + 2.0 * DP_MPSK_PI * (double)((truth[t] + 1) % m) / (double)m;
      rx[i] = (float)cos (th) + (float)sin (th) * I;
    }

  sy = dp_ber_sync (rx, NSYM, truth, NSYM, &mk, m, DP_BER_LAG_SPAN,
                    DP_BER_SYNC_PFA);
  DP_CHECK (sy.ok);
  DP_CHECK (sy.lag == 5);

  dp_ber_init (&acc, m, 200);
  dp_ber_score (&acc, rx, 1000, NSYM, truth, NSYM, &mk, &sy);
  DP_CHECK (acc.errors == 37);
  DP_CHECK (acc.bit_errors == 37); /* Gray: one neighbour step == one bit */
  DP_CHECK (acc.bits == acc.symbols * 2);

  /* The marker symbols were EXCLUDED. The marker sits at truth [500, 756),
     i.e. rx [495, 751) -- entirely before the scored window here -- so widen
     the window and check the exclusion bites. */
  {
    dp_ber_t a2;
    dp_ber_init (&a2, m, 200);
    dp_ber_score (&a2, rx, 400, NSYM, truth, NSYM, &mk, &sy);
    DP_CHECK (a2.skipped >= 256);
    DP_CHECK (a2.symbols == (NSYM - 400) - a2.skipped);
    dp_ber_free (&a2);
  }

  /* THE anti-footgun assertion. Hand scoring a deliberately wrong lag and it
     must report chance (0.75 for QPSK), because it uses the alignment it was
     given and searches for nothing. If someone reintroduces a
     `min over (lag, rotation)` this drops to ~0 and the test fails. */
  {
    dp_ber_t      bad;
    dp_ber_sync_t wrong = sy;
    double        rate;
    wrong.lag = sy.lag + 17;
    dp_ber_init (&bad, m, 200);
    dp_ber_score (&bad, rx, 1000, NSYM, truth, NSYM, NULL, &wrong);
    rate = (double)bad.errors / (double)bad.symbols;
    DP_CHECK (rate > 0.6);
    printf ("  wrong-lag scoring reports %.3f (chance is 0.75)\n", rate);
    dp_ber_free (&bad);
  }

  /* Likewise a wrong ROTATION: no rotation search either. */
  {
    dp_ber_t      bad;
    dp_ber_sync_t wrong = sy;
    double        rate;
    wrong.phase = sy.phase + DP_MPSK_PI / 2.0;
    dp_ber_init (&bad, m, 200);
    dp_ber_score (&bad, rx, 1000, NSYM, truth, NSYM, NULL, &wrong);
    rate = (double)bad.errors / (double)bad.symbols;
    DP_CHECK (rate > 0.9);
    dp_ber_free (&bad);
  }
  dp_ber_free (&acc);
}

/* --- 5. the settled window ----------------------------------------------- */

static void
test_settle (void)
{
  enum
  {
    N = 3000
  };
  static unsigned char f[N];

  /* The analytic budget: 2*(5/0.01 + 5/0.01) = 2000, never 500. */
  DP_CHECK (dp_test_settle_syms (0.01, 0.01) == 2000);
  DP_CHECK (dp_ber_settle (0.01, 0.01, NULL, NULL, 0, NULL) == 2000);

  /* A flag that goes high at 800 and stays high: lock at 800. */
  memset (f, 0, sizeof f);
  for (int i = 800; i < N; i++)
    f[i] = 1;
  DP_CHECK (dp_ber_lock_symbol (f, N, 200, 0.9) == 800);
  /* #2651: the index is 64-bit, so a lock past 2^31 symbols is returned
     whole; it used to return `int` and truncate. */
  DP_CHECK (sizeof (dp_ber_lock_symbol (f, N, 200, 0.9)) == sizeof (int64_t));

  /* One late dip must NOT move the reported lock -- the failure that once
     reported 2286 instead of 415 and left no measurement window. */
  f[2500] = 0;
  DP_CHECK (dp_ber_lock_symbol (f, N, 200, 0.9) == 800);

  /* The toggles after it: the late dip is one drop and one recovery,
     the first at 2500, counted from the sustained lock. */
  {
    int64_t first = 0;
    DP_CHECK (dp_ber_lock_transitions (f, NULL, N, 800, &first) == 2);
    DP_CHECK (first == 2500);
    /* The reference is the value at `from`: from inside the dip the flag
       starts down and the recovery is the one change. */
    DP_CHECK (dp_ber_lock_transitions (f, NULL, N, 2500, &first) == 1);
    DP_CHECK (first == 2501);
    /* Indices not looked at are skipped, not compared. A dip wholly
       inside them is never seen ... */
    static unsigned char look[N];
    memset (look, 1, sizeof look);
    for (int i = 2450; i < 2550; i++)
      look[i] = 0;
    DP_CHECK (dp_ber_lock_transitions (f, look, N, 800, &first) == 0);
    DP_CHECK (first == -1);
    /* ... and one still down at the next index looked at counts once,
       there, not where it happened. */
    for (int i = 2500; i < 2600; i++)
      f[i] = 0;
    DP_CHECK (dp_ber_lock_transitions (f, look, N, 800, &first) == 2);
    DP_CHECK (first == 2550);
    for (int i = 2501; i < 2600; i++)
      f[i] = 1; /* back to the one late dip at 2500 */
    DP_CHECK (dp_ber_lock_transitions (NULL, NULL, N, 0, &first) == 0);
    DP_CHECK (first == -1);
  }

  /* A detector that declares early then flaps fails the fraction test. */
  memset (f, 0, sizeof f);
  for (int i = 100; i < 400; i++)
    f[i] = 1;
  for (int i = 400; i < N; i++)
    f[i] = (i % 3) == 0;
  DP_CHECK (dp_ber_lock_symbol (f, N, 200, 0.9) < 0);

  /* Never locked -> -1, and dp_ber_settle reports ok = 0: there is no valid
     steady-state window and the caller must say so. */
  memset (f, 0, sizeof f);
  DP_CHECK (dp_ber_lock_symbol (f, N, 200, 0.9) == -1);
  {
    int ok = 1;
    dp_ber_settle (0.01, 0.01, f, NULL, N, &ok);
    DP_CHECK (!ok);
  }

  /* A lock LATER than the budget wins. */
  {
    static unsigned char t[N];
    int                  ok = 0;
    memset (t, 0, sizeof t);
    for (int i = 2400; i < N; i++)
      t[i] = 1;
    DP_CHECK (dp_ber_settle (0.01, 0.01, t, NULL, N, &ok) == 2400);
    DP_CHECK (ok);
  }

  /* The LATEST indicator decides, and the budget is a floor under all of
     them. The handover term this case used to check is gone with the
     handover itself (doppler#877); what remains is that two indicators are
     combined by max, which is checked with them DIFFERING so an
     implementation that read only one would fail. */
  {
    static unsigned char t[N], c[N];
    size_t               s;
    int                  ok = 0;
    memset (t, 0, sizeof t);
    memset (c, 0, sizeof c);
    for (int i = 500; i < N; i++)
      t[i] = 1;
    for (int i = 2600; i < N; i++)
      c[i] = 1;
    s = dp_ber_settle (0.01, 0.01, t, c, N, &ok);
    DP_CHECK (ok);
    /* 2600 > the 2000-symbol budget and > the timing lock at 500. */
    DP_CHECK (s == 2600);
    DP_CHECK (s > dp_test_settle_syms (0.01, 0.01));
  }

  /* The error-rate window (dp_ber_lock_all): the LATEST of every flag's
     sustained index, refused past the allocation. Three flags DIFFER, so
     a form that read one, or took the earliest, opens elsewhere. */
  {
    static unsigned char a[N], b[N], c[N];
    const unsigned char *fl[3] = { a, b, c };
    size_t               w     = 99;
    memset (a, 0, sizeof a);
    memset (b, 0, sizeof b);
    memset (c, 0, sizeof c);
    for (int i = 300; i < N; i++)
      a[i] = 1;
    for (int i = 1700; i < N; i++)
      b[i] = 1;
    for (int i = 900; i < N; i++)
      c[i] = 1;
    DP_CHECK (dp_ber_lock_all (fl, 3, N, 200, 0.9, N, &w) == 1700);
    DP_CHECK (w == 1);
    /* The allocation is inclusive: a start AT the limit is locked, one
       past it is not, and the late flag is named. */
    DP_CHECK (dp_ber_lock_all (fl, 3, N, 200, 0.9, 1700, NULL) == 1700);
    DP_CHECK (dp_ber_lock_all (fl, 3, N, 200, 0.9, 1699, &w) == -1);
    DP_CHECK (w == 1);
    /* A flag that never sustains is "not locked", whatever the others do,
       and is the one named. */
    memset (c, 0, sizeof c);
    DP_CHECK (dp_ber_lock_all (fl, 3, N, 200, 0.9, N, &w) == -1);
    DP_CHECK (w == 2);
  }
}

/* --- 6. the sanity gate -------------------------------------------------- */

static void
test_sanity_gate (void)
{
  enum
  {
    NSYM = 20000
  };
  static uint8_t truth[NSYM];
  static float _Complex rx[NSYM];
  uint64_t        st      = 99991u;
  int             m       = 4;
  double          esn0_db = 10.3; /* QPSK's SER = 1e-3 anchor */
  double          sigma   = sqrt (0.5 / pow (10.0, esn0_db / 10.0));
  dp_ber_t        acc;
  dp_ber_report_t r;

  for (int i = 0; i < NSYM; i++)
    truth[i] = (uint8_t)(dp_xs64 (&st) % 4u);
  build (rx, NSYM, truth, NSYM, m, 9, 0.7, sigma, &st);

  /* The honest path: a clean measurement should PASS every gate and land
     within a fraction of a dB of the bound (this stimulus is the bound --
     there is no receiver in the loop, so the loss must be ~0). */
  dp_ber_init (&acc, m, 200);
  r = dp_ber_measure (&acc, rx, NSYM, truth, NSYM, esn0_db, 0, 1, NULL);
  dp_ber_print ("ideal QPSK @10.3dB", &r);
  DP_CHECK (r.aligned);
  DP_CHECK (r.sane);
  DP_CHECK (r.ser.lo <= dp_ber_theory_ser (m, pow (10.0, esn0_db / 10.0)));
  DP_CHECK (fabs (r.loss_db) < 1.0);
  DP_CHECK (fabs (r.evm_db + esn0_db) < 1.5);
  DP_CHECK (fabs (r.m2m4_db - esn0_db) < 1.5);

  /* "Better than theory" must be rejected. Forge an impossibly good count at
     the same Es/N0: this is what an alignment optimised over the answer, or
     scoring known symbols, actually looks like in the numbers. */
  {
    dp_ber_t        fake = acc;
    dp_ber_report_t f;
    dp_ber_sync_t   sy = { 0, 0.0, 100.0, 1.0, 40.0, 20.0, 1, 0, 0, 1, "ok" };
    fake.errors        = 2;
    fake.symbols       = 200000;
    f                  = dp_ber_report (&fake, esn0_db, &sy, 0, NSYM, 1, 0.99);
    DP_CHECK (!f.sane);
    DP_CHECK (!f.ok);
    printf ("  too-good-to-be-true rejected: %s\n", f.why);
  }

  /* The EVM floor is M-dependent, and knowing it is what makes the spin test
     below meaningful: a QPSK constellation with NO carrier recovery at all
     still reads -7.0 dB, not 0 dB. */
  DP_CHECK_NEAR (dp_test_evm_scatter_floor_db (2), -1.39, 0.02);
  DP_CHECK_NEAR (dp_test_evm_scatter_floor_db (4), -7.00, 0.02);
  DP_CHECK_NEAR (dp_test_evm_scatter_floor_db (8), -12.92, 0.02);

  /* A SPINNING constellation. Both truth-free validators are individually
     fooled -- M2M4 is rotation-blind and still reads a healthy SNR, the
     self-referenced EVM collapses to its scatter floor -- which is exactly
     how the real diagnosis was made (ber=0.404 evm=-2.5 dB m2m4=15.3 dB ->
     unrecovered carrier phase). Note it reads -6.3 dB, NOT ~0 dB: at QPSK
     that is only 0.7 dB above the floor, so the gate must compare against the
     floor rather than against zero. */
  {
    dp_ber_t        spin;
    dp_ber_report_t f;
    dp_ber_sync_t   sy = { 9, 0.7, 100.0, 1.0, 40.0, 20.0, 1, 0, 0, 1, "ok" };
    for (int i = 0; i < NSYM; i++)
      {
        double a  = 0.01 * (double)i;
        double cr = cos (a), sr = sin (a);
        double re = (double)crealf (rx[i]), im = (double)cimagf (rx[i]);
        rx[i] = (float)(re * cr - im * sr) + (float)(re * sr + im * cr) * I;
      }
    dp_ber_init (&spin, m, 200);
    dp_ber_score (&spin, rx, 1000, NSYM, truth, NSYM, NULL, &sy);
    f = dp_ber_report (&spin, esn0_db, &sy, 1000, NSYM, 1, 0.99);
    DP_CHECK (!f.sane);
    printf ("  spinning constellation rejected: %s  (evm %.1f m2m4 %.1f)\n",
            f.why, f.evm_db, f.m2m4_db);
    dp_ber_free (&spin);
  }

  /* An unsettled window is rejected on its own gate, because NEITHER
     truth-free validator can see one. Both truth-free validators PASS here --
     this exact stimulus was called sane a few lines above -- which is the
     whole point: a rotation-blind metric cannot see an unsettled window, so
     it will happily "confirm" a wrong one. Gate 1 is not redundant with
     gate 3. */
  {
    dp_ber_sync_t   sy = { 9, 0.7, 100.0, 1.0, 40.0, 20.0, 1, 0, 0, 1, "ok" };
    dp_ber_report_t f  = dp_ber_report (&acc, esn0_db, &sy, 0, NSYM, 0, 0.99);
    DP_CHECK (!f.ok);
    DP_CHECK (!f.settled);
    DP_CHECK (!f.sane); /* gate 1 fails first and shadows the rest */
  }

  /* dp_ber_measure() must PROPAGATE the caller's settled flag rather than
     assume it. Same stimulus, same everything, settled = 0 -> BAD. */
  {
    dp_ber_t        a3;
    dp_ber_report_t f;
    dp_ber_init (&a3, m, 200);
    f = dp_ber_measure (&a3, rx, NSYM, truth, NSYM, esn0_db, 0, 0, NULL);
    DP_CHECK (!f.settled);
    DP_CHECK (!f.ok);
    dp_ber_free (&a3);
  }
  dp_ber_free (&acc);
}

/* --- 7. the accumulate-until-enough loop --------------------------------- */

static void
test_inverse_sampling_loop (void)
{
  enum
  {
    NSYM = 4000
  };
  static uint8_t truth[NSYM];
  static float _Complex rx[NSYM];
  uint64_t        st      = 5150u;
  int             m       = 2;
  double          esn0_db = 6.8; /* BPSK's SER = 1e-3 anchor */
  double          sigma   = sqrt (0.5 / pow (10.0, esn0_db / 10.0));
  double          theory  = dp_ber_theory_ser (m, pow (10.0, esn0_db / 10.0));
  dp_ber_t        acc;
  dp_ber_report_t r;
  int             bursts = 0;

  dp_ber_init (&acc, m, 60); /* 60 errors: ~13% relative, fast */
  while (!dp_ber_enough (&acc) && bursts < 400)
    {
      for (int i = 0; i < NSYM; i++)
        truth[i] = (uint8_t)(dp_xs64 (&st) & 1u);
      build (rx, NSYM, truth, NSYM, m, 3, -0.9, sigma, &st);
      dp_ber_measure (&acc, rx, NSYM, truth, NSYM, esn0_db, 0, 1, NULL);
      bursts++;
    }
  DP_CHECK (dp_ber_enough (&acc));
  r = dp_ber_report (&acc, esn0_db, NULL, 0, NSYM, 1, 0.99);
  printf ("  inverse sampling: %d bursts, r=%lu N=%lu, SER %.3e "
          "[%.3e, %.3e] vs theory %.3e\n",
          bursts, acc.errors, acc.symbols, r.ser.p_hat, r.ser.lo, r.ser.hi,
          theory);
  /* The stimulus IS the bound, so the interval must contain theory. This is
     the end-to-end proof that alignment, exclusion, counting and the interval
     are all mutually consistent. */
  DP_CHECK (r.ser.lo <= theory && theory <= r.ser.hi);
  DP_CHECK (r.ber.lo <= theory && theory <= r.ber.hi); /* BPSK: BER == SER */
  dp_ber_free (&acc);
}

/* dp_ber_align_at() on records it must and must not align (#3978). The first
   marker's stretch carries other bits, at full level, so the placement takes
   it and the detection there is refused: a later position gives the lag. A
   record that is other bits throughout is refused at every position, and one
   whose lag is the span's last is refused as a peak on the edge. */
static void
test_align_at_moves_on_or_refuses (void)
{
  enum
  {
    N    = 4000,
    AT   = 1000,
    LAG  = 7,
    SEED = 3978
  };
  static uint8_t truth[N];
  static float _Complex rx[N], other[N], edge[N];
  uint32_t st = SEED;
  for (size_t i = 0; i < N; i++)
    truth[i] = (uint8_t)(dp_uni (&st) < 0.5);
  for (size_t i = 0; i < N; i++)
    {
      const float at_random = dp_uni (&st) < 0.5 ? -1.0f : 1.0f;
      other[i]              = at_random;
      rx[i]                 = i + LAG < N && truth[i + LAG] ? -1.0f : 1.0f;
      if (i + LAG >= AT && i + LAG < AT + DP_BER_SYNC_SYMS)
        rx[i] = at_random;
      edge[i] = i + DP_BER_LAG_SPAN < N && truth[i + DP_BER_LAG_SPAN] ? -1.0f
                                                                      : 1.0f;
    }
  dp_ber_marker_t mk;
  int             tries = 0;
  dp_ber_sync_t sy = dp_ber_align_at (rx, N, truth, N, AT, 0, DP_BER_LAG_SPAN,
                                      1, &mk, &tries);
  DP_CHECK_MSG (sy.ok && sy.lag == LAG && tries > 1 && mk.t0 > AT,
                "a refused marker moves on, and a later one finds the lag");
  sy = dp_ber_align_at (other, N, truth, N, AT, 0, DP_BER_LAG_SPAN, 1, &mk,
                        &tries);
  DP_CHECK_MSG (!sy.ok && tries == DP_BER_ALIGN_TRIES,
                "bits that are not the truth's are refused at every try");
  sy = dp_ber_align_at (edge, N, truth, N, AT, 0, DP_BER_LAG_SPAN, 1, &mk,
                        &tries);
  DP_CHECK_MSG (!sy.ok && sy.saturated,
                "a peak on the edge of the span is refused");
}

int
main (void)
{
  printf ("test_dp_ber\n");
  test_theory ();
  test_ci_exact ();
  test_ci_coverage ();
  test_sync_resolves ();
  test_sync_rejects_garbage ();
  test_marker_skips_a_degenerate_stretch ();
  test_marker_placement_knows_a_narrow_search ();
  test_marker_placement_survives_the_noise ();
  test_marker_placement_8psk ();
  test_marker_runner_bears_the_noise ();
  test_marker_runner_bears_the_noise_8psk ();
  test_align_at_moves_on_or_refuses ();
  test_score_counts_exactly ();
  test_settle ();
  test_sanity_gate ();
  test_inverse_sampling_loop ();
  DP_TEST_END ("test_dp_ber");
}
