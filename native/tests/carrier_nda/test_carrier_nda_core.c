/**
 * @file test_carrier_nda_core.c
 * @brief Unit tests for the non-data-aided M-th-power carrier loop.
 *
 * Tests:
 *   1. Lifecycle / param validation / init==create parity
 *   2. Arm moving-average cadence — one output/sample, boxcar window sum
 *   3. The M-th-power discriminator: phase_error = scaled Im(z^M) (zero with
 *      positive slope at lock; period-2pi/M sawtooth), lock = scaled Re(z^M)
 *   4. Cold-start pull-in on an UNMODULATED carrier (no data)
 *   5. Cold-start pull-in on MODULATED data with NO symbol timing (the
 * headline)
 *   6. Reset reproducibility
 *      — serialized state: whole-struct snapshot resumes bit-for-bit
 *   7. bn is n-invariant: settling does not scale with the arm dumps
 *   8. set_bn reconfigures the loop filter
 *   9. Amplitude invariance, at any scale and every M (there is no AGC)
 *      — telemetry: seven sample-rate probes, attachment-independent blobs
 *  14. The lock signal is BOUNDED in +-1, at every M and every input
 *  15. The derived threshold chain, as arithmetic
 *  16. The SEEDING RULE: |df| <= bn/(4M) settles within 2/bn samples
 *  18. bn is the closed loop's: measured noise bandwidth, every M and form
 *  17. The composer's options: the update period, the denominator
 *      (averaged, unit with its clamp), the block lock, and their blob
 *
 *  23. The third order: the switch, a ramp, the coast, the way back, blobs
 *
 * This list was stale at "1-6" while the file carried sixteen sections —
 * the file's own index is a claim like any other.
 */
#include "doppler/carrier_nda/carrier_nda_core.h"
#include "doppler/dp_complex.h"
#include "doppler/dp_tlm/dp_tlm_core.h"
#include "doppler/mpsk/mpsk_core.h"
#include "dp_rng_test.h"
#include "dp_state_test.h"
#include "dp_stats_test.h"
#include "dp_test.h"
#include "dp_tlm_place_test.h"
#include <float.h>
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TWOPI 6.283185307179586

/* Run the loop over a built signal; report tracked freq + lock. */
static void
run (dp_carrier_nda_state_t *c, const float _Complex *rx, size_t n, double *f,
     double *lk)
{
  float _Complex *o = malloc (n * sizeof (*o));
  dp_carrier_nda_steps (c, rx, n, o, n);
  *f  = dp_carrier_nda_get_norm_freq (c);
  *lk = dp_carrier_nda_get_lock (c);
  free (o);
}

/* Scan a cold-start run for the sample at which the tracked frequency
 * settles on f0, probing every `step` samples.
 *
 * `last` picks the semantics, and the two are NOT the same number: 0 gives
 * the FIRST arrival inside the +-tol_frac band, 1 gives the LAST excursion
 * out of it. They differ exactly when the loop overshoots, which a
 * zeta = 0.707 type-2 loop does — and a first-arrival measure then reports
 * the overshoot's outbound crossing as the answer. Section 7 wants the
 * cheap proxy (it compares a ratio across n); section 16 pins an absolute
 * budget a caller is told to rely on, so it takes the honest one.
 *
 * Returns N when the loop never settles inside the record. */
static size_t
track_settle (size_t sps, int n, int m, double bn, double f0,
              const float _Complex *rx, size_t N, double tol_frac, size_t step,
              int last)
{
  dp_carrier_nda_state_t *c
      = dp_carrier_nda_create (bn, 0.707, 0.0, sps, n, m);
  float _Complex *o     = malloc (step * sizeof (*o));
  size_t          first = N, out_at = 0;
  int             ever_in = 0;
  for (size_t i = 0; i + step <= N; i += step)
    {
      dp_carrier_nda_steps (c, rx + i, step, o, step);
      int in = fabs (dp_carrier_nda_get_norm_freq (c) - f0) < tol_frac * f0;
      if (in && first == N)
        first = i;
      if (in)
        ever_in = 1;
      else
        out_at = i + step;
    }
  dp_carrier_nda_destroy (c);
  free (o);
  if (!ever_in)
    return N; /* never arrived at all */
  return last ? out_at : first;
}

/* Section 7's proxy, unchanged: first arrival inside 10%, probed every 50
 * samples, at the shipped sps and M = 4. */
static size_t
settle_idx (int n, double bn, double f0, const float _Complex *rx, size_t N)
{
  return track_settle (8, n, 4, bn, f0, rx, N, 0.1, 50, 0);
}

/* ── 17. The composer's options (docs/design/async-dsss-receiver.md,
 * "The pre-despread carrier loop"): the update period, the
 * denominator and the block lock, each off by default. Every check names
 * the value the option ignored would give, so it can fail. ───────────── */

/* One update of a composer's drive: T samples of x through the wipe-off,
   summed (the integrate-and-dump), then dp_carrier_nda_update(). */
static float _Complex nda_window (dp_carrier_nda_state_t *c, double df,
                                  double data, uint64_t *n0, size_t T)
{
  float _Complex acc = 0.0f;
  for (size_t k = 0; k < T; k++, (*n0)++)
    {
      const double ph = TWOPI * df * (double)*n0;
      acc += dp_carrier_nda_wipeoff (c, (float _Complex) (data * cos (ph))
                                            + I * (float)(data * sin (ph)));
    }
  return acc;
}

/* A drive of `n_upd` updates of T samples at df cycles/sample with random
   BPSK data, noise-free; the tracked frequency at the end. */
static double
nda_drive (dp_carrier_nda_state_t *c, double df, size_t T, size_t n_upd)
{
  uint32_t st = 17u;
  uint64_t n0 = 0;
  for (size_t u = 0; u < n_upd; u++)
    dp_carrier_nda_update (c, nda_window (c, df, dp_bit (&st), &n0, T), 0.0);
  return dp_carrier_nda_get_norm_freq (c);
}

static int
test_composer_options (void)
{
  /* 17a. The update period. */
  {
    dp_carrier_nda_state_t *c
        = dp_carrier_nda_create (0.02, 0.707, 0.0, 8, 1, 2);
    DP_REQUIRE (c != NULL);
    /* Refused, and nothing changes: under 1, NaN, infinite. */
    DP_CHECK (dp_carrier_nda_set_update_period (c, 0.5) == DP_ERR_INVALID);
    DP_CHECK (dp_carrier_nda_set_update_period (c, NAN) == DP_ERR_INVALID);
    DP_CHECK (dp_carrier_nda_set_update_period (c, INFINITY)
              == DP_ERR_INVALID);
    DP_CHECK (c->t_upd == 1.0);
    DP_CHECK (dp_carrier_nda_set_update_period (c, 100.0) == DP_OK);
    /* The steer spreads the filter's output, cycles an update, over the
       update's 100 samples: against an independent filter at the same bn
       (per update) and zeta, with config_loop()'s 1/2pi fold. */
    /* init leaves integ alone: zeroed here, as a fresh object's is */
    dp_loop_filter_state_t ref = { 0 };
    dp_loop_filter_init (&ref, 0.02, 0.707, 1.0);
    ref.kp *= DP_CARRIER_NDA_INV_2PI;
    ref.ki *= DP_CARRIER_NDA_INV_2PI;
    /* The filter takes the error over the discriminator's slope (#3224). */
    const double out
        = dp_loop_filter_step (&ref, 0.25 / DP_CARRIER_NDA_DISC_SLOPE);
    dp_carrier_nda_steer (c, 0.25);
    DP_CHECK (c->ctl_cyc == out / 100.0);
    DP_CHECK (c->ctl_cyc != out); /* the period ignored */
    DP_CHECK (dp_carrier_nda_get_norm_freq (c)
              == c->nco.norm_freq + ref.integ / 100.0);
    /* steps() is the per-sample loop: at any other period it writes
       nothing. */
    float _Complex x[16], y[16];
    for (int i = 0; i < 16; i++)
      {
        x[i] = 1.0f;
        y[i] = 7.0f;
      }
    DP_CHECK (dp_carrier_nda_steps (c, x, 16, y, 16) == 0);
    DP_CHECK (y[0] == 7.0f && y[15] == 7.0f);
    DP_CHECK (dp_carrier_nda_set_update_period (c, 1.0) == DP_OK);
    DP_CHECK (dp_carrier_nda_steps (c, x, 16, y, 16) == 16);
    dp_carrier_nda_destroy (c);
  }
  /* The loop closed on a composer's sums: a step of 0.2 B_L an update
     (0.004 cycles an update over 64 samples), BPSK data, noise-free, bn 0.02
     an update. With the period set it settles on the step; left at 1, the
     command it applies a sample is the one meant for a whole update, 64
     times too large, and it does not. */
  {
    const size_t            T  = 64;
    const double            df = 0.004 / (double)T;
    dp_carrier_nda_state_t *c
        = dp_carrier_nda_create (0.02, 0.707, 0.0, 8, 1, 2);
    dp_carrier_nda_state_t *w
        = dp_carrier_nda_create (0.02, 0.707, 0.0, 8, 1, 2);
    DP_REQUIRE (c != NULL && w != NULL);
    DP_REQUIRE (dp_carrier_nda_set_update_period (c, (double)T) == DP_OK);
    const double fc = nda_drive (c, df, T, 4000);
    const double fw = nda_drive (w, df, T, 4000);
    DP_CHECK (fabs (fc - df) < 1e-3 * df);
    DP_CHECK (fabs (fw - df) > 0.1 * df);
    dp_carrier_nda_destroy (c);
    dp_carrier_nda_destroy (w);
  }

  /* 17c. A level step the running average has not followed: a loop on
     unit amplitude for 1000 updates, then one update 40 dB up at 45
     degrees, where 2IQ is its whole power. Without the floor the unit
     form divides 10^4 by the running average, which has taken the burst
     at weight 1/256 before it is read: 1 + 9999/256 = 40.1, so the error
     is about 250; with it
     the error is DP_CARRIER_NDA_DEN_STEP exactly, the floor's ratio, and the
     samples before it are unchanged by the floor (their error matches
     2IQ over the average). */
  {
    dp_carrier_nda_state_t *c
        = dp_carrier_nda_create (0.02, 0.707, 0.0, 8, 1, 2);
    DP_REQUIRE (c != NULL);
    DP_REQUIRE (dp_carrier_nda_set_denominator (c, 1.0 / 256.0, 10.0)
                == DP_OK);
    DP_REQUIRE (c->den == DP_CARRIER_NDA_DEN_UNIT);
    for (int k = 0; k < 1000; k++)
      dp_carrier_nda_update (c, 1.0f, 0.0);
    DP_CHECK (dp_carrier_nda_get_last_error (c) == 0.0);
    const float _Complex burst = 100.0f * cexpf (I * (float)(M_PI / 4.0));
    dp_carrier_nda_update (c, burst, 0.0);
    const double e = dp_carrier_nda_get_last_error (c);
    printf ("  a 40 dB step: the unit denominator's error %.4f (floor "
            "%.4f)\n",
            e, DP_CARRIER_NDA_DEN_STEP);
    DP_CHECK (fabs (e - DP_CARRIER_NDA_DEN_STEP)
              < 1e-3 * DP_CARRIER_NDA_DEN_STEP);
    dp_carrier_nda_destroy (c);
    /* How often the floor engages without a step: on noise alone e^-x, the
       chosen 1e-6; with a signal at update SNR gamma, |z|^2 over the unit
       form's A^2 past x is the noncentral chi-square tail Q_1(sqrt(2
       gamma), sqrt(2 x gamma)), and over the averaged form's A^2 + N,
       Q_1(sqrt(2 gamma), sqrt(2 x (gamma + 1))). At the 415.1-B-1 floor's
       window sums, both under the noise-only rate. */
    const double x = DP_CARRIER_NDA_DEN_STEP;
    DP_CHECK (fabs (dp_marcum_q (1, 0.0, sqrt (2.0 * x)) - 1e-6) < 1e-12);
    static const double gs[2] = { 2.397, 1.884 };
    for (int k = 0; k < 2; k++)
      {
        const double u
            = dp_marcum_q (1, sqrt (2.0 * gs[k]), sqrt (2.0 * x * gs[k]));
        const double a = dp_marcum_q (1, sqrt (2.0 * gs[k]),
                                      sqrt (2.0 * x * (gs[k] + 1.0)));
        printf ("  the floor engages at gamma %.3f: unit %.2e, averaged "
                "%.2e an update (noise alone 1e-6)\n",
                gs[k], u, a);
        DP_CHECK (u < 1e-6 && a < u);
      }
  }

  /* 17b. The denominator: an exact quotient on known inputs. */
  {
    dp_carrier_nda_state_t *c
        = dp_carrier_nda_create (0.02, 0.707, 0.0, 8, 1, 2);
    dp_carrier_nda_state_t *q
        = dp_carrier_nda_create (0.02, 0.707, 0.0, 8, 1, 4);
    DP_REQUIRE (c != NULL && q != NULL);
    /* Refused, and nothing changes: alpha outside (0, 1], gamma_d negative
       or not finite. */
    DP_CHECK (dp_carrier_nda_set_denominator (c, 0.0, 0.0) == DP_ERR_INVALID);
    DP_CHECK (dp_carrier_nda_set_denominator (c, 1.5, 0.0) == DP_ERR_INVALID);
    DP_CHECK (dp_carrier_nda_set_denominator (c, 1.0 / 256.0, -1.0)
              == DP_ERR_INVALID);
    DP_CHECK (dp_carrier_nda_set_denominator (c, 1.0 / 256.0, NAN)
              == DP_ERR_INVALID);
    /* M = 4 and 8: only the limiter, whose law is the one derived there. */
    DP_CHECK (dp_carrier_nda_set_denominator (q, 1.0 / 256.0, 0.0)
              == DP_ERR_INVALID);
    DP_CHECK (dp_carrier_nda_set_denominator (q, 1.0, 0.0) == DP_OK);
    DP_CHECK (c->den == DP_CARRIER_NDA_DEN_LIMITER
              && q->den == DP_CARRIER_NDA_DEN_LIMITER);

    /* Averaged: ten updates of |z|^2 = 4 boot the cumulative mean to 4
       exactly; the eleventh, |z| = 1 at pi/8, takes it to 4 - 3/11 (weight
       1/11, over alpha = 1/256) and divides Im(z^2) by that, to the float
       input's rounding. */
    const float _Complex u = cexpf (I * (float)(M_PI / 8.0));
    DP_REQUIRE (dp_carrier_nda_set_denominator (c, 1.0 / 256.0, 0.0) == DP_OK);
    DP_CHECK (c->den == DP_CARRIER_NDA_DEN_AVERAGED);
    dp_carrier_nda_update (c, 2.0f, 0.0);
    double pe1 = c->last_error; /* boot: the first average is |z|^2 */
    DP_CHECK (pe1 == 0.0);
    for (int k = 1; k < 10; k++)
      dp_carrier_nda_update (c, 2.0f, 0.0);
    DP_CHECK (c->pow_avg == 4.0);
    dp_carrier_nda_update (c, u, 0.0);
    const double im2 = 2.0 * (double)crealf (u) * (double)cimagf (u);
    const double avg = 4.0 - 3.0 / 11.0;
    DP_CHECK_NEAR (c->pow_avg, avg, 1e-7 * avg);
    DP_CHECK_NEAR (c->last_error, im2 / avg, 1e-6 * im2 / avg);
    double lim, lk;
    dp_carrier_nda_disc (u, 2, &lim, &lk);
    DP_CHECK (fabs (lim - im2 / avg) > 0.5 * lim); /* the limiter's value */

    /* The gain against level: the same sequence 1e-3 and 1e3 times as
       large gives the same error (the quotient is degree zero). */
    for (int e = -3; e <= 3; e += 6)
      {
        dp_carrier_nda_state_t *s
            = dp_carrier_nda_create (0.02, 0.707, 0.0, 8, 1, 2);
        DP_REQUIRE (s != NULL);
        DP_REQUIRE (dp_carrier_nda_set_denominator (s, 1.0 / 256.0, 0.0)
                    == DP_OK);
        const float g = powf (10.0f, (float)e);
        for (int k = 0; k < 10; k++)
          dp_carrier_nda_update (s, 2.0f * g, 0.0);
        dp_carrier_nda_update (s, u * g, 0.0);
        DP_CHECK_NEAR (s->last_error, im2 / avg, 1e-6 * im2 / avg);
        dp_carrier_nda_destroy (s);
      }

    /* Unit, gamma_d 2.4: the average less the noise, clamped to
       [avg * 2.4/3.4, avg]. Ten updates of 2 boot the average to 4; then
       z = 2 e^{j pi/8} keeps it at 4, so Im(z^2) = 4 sin(pi/4). */
    dp_carrier_nda_state_t *v
        = dp_carrier_nda_create (0.02, 0.707, 0.0, 8, 1, 2);
    DP_REQUIRE (v != NULL);
    DP_REQUIRE (dp_carrier_nda_set_denominator (v, 1.0 / 256.0, 2.4) == DP_OK);
    DP_CHECK (v->den == DP_CARRIER_NDA_DEN_UNIT);
    for (int k = 0; k < 10; k++)
      dp_carrier_nda_update (v, 2.0f, 0.0);
    const float _Complex z2 = 2.0f * u;
    const double n4         = 2.0 * (double)crealf (z2) * (double)cimagf (z2);
    const double lo         = 4.0 * 2.4 / 3.4;
    /* inside the clamp: noise 1, so 4 - 1 */
    dp_carrier_nda_update (v, z2, 1.0);
    DP_CHECK_NEAR (v->last_error, n4 / 3.0, 1e-6);
    DP_CHECK (fabs (v->last_error - n4 / 4.0) > 0.1); /* the averaged form */
    /* below it: noise 3.9 leaves 0.1, held at the design point's share */
    dp_carrier_nda_update (v, z2, 3.9);
    DP_CHECK_NEAR (v->last_error, n4 / lo, 1e-6);
    DP_CHECK (n4 / 0.1 > 10.0 * v->last_error); /* unclamped */
    /* a noise past the power (boot, or a bad estimate) keeps the sign */
    dp_carrier_nda_update (v, z2, 10.0);
    DP_CHECK_NEAR (v->last_error, n4 / lo, 1e-6);
    DP_CHECK (n4 / (4.0 - 10.0) < 0.0); /* unclamped: the sign turns */
    /* above it: a negative noise is held at the averaged form */
    dp_carrier_nda_update (v, z2, -1.0);
    DP_CHECK_NEAR (v->last_error, n4 / 4.0, 1e-6);
    dp_carrier_nda_destroy (v);
    /* Back to the limiter: the error is dp_carrier_nda_disc()'s again. */
    DP_REQUIRE (dp_carrier_nda_set_denominator (c, 1.0, 0.0) == DP_OK);
    DP_CHECK (c->den == DP_CARRIER_NDA_DEN_LIMITER);
    dp_carrier_nda_update (c, z2, 0.0);
    dp_carrier_nda_disc (z2, 2, &lim, &lk);
    DP_CHECK_NEAR (c->last_error, lim, 1e-6); /* two inlined copies */
    dp_carrier_nda_destroy (c);
    dp_carrier_nda_destroy (q);
  }

  /* 17c. The block lock. */
  {
    dp_carrier_nda_state_t *c
        = dp_carrier_nda_create (0.02, 0.707, 0.0, 8, 1, 2);
    dp_carrier_nda_state_t *q
        = dp_carrier_nda_create (0.02, 0.707, 0.0, 8, 1, 4);
    DP_REQUIRE (c != NULL && q != NULL);
    DP_CHECK (dp_carrier_nda_set_block_lock (q, 31, 1e-3, 2, 3)
              == DP_ERR_INVALID);
    DP_CHECK (dp_carrier_nda_set_block_lock (c, 1, 1e-3, 2, 3)
              == DP_ERR_INVALID);
    DP_CHECK (dp_carrier_nda_set_block_lock (c, 31, 0.0, 2, 3)
              == DP_ERR_INVALID);
    DP_CHECK (dp_carrier_nda_set_block_lock (c, 31, 0.5, 2, 3)
              == DP_ERR_INVALID);
    DP_CHECK (dp_carrier_nda_set_block_lock (c, 31, 1.0, 2, 3)
              == DP_ERR_INVALID);
    DP_CHECK (c->blk_len == 0);
    /* The design's thresholds (async-dsss-receiver.md, the loop's lock
       statistic): 0.518 at 31 updates and 0.463 at 40, Pfa 1e-3. */
    DP_REQUIRE (dp_carrier_nda_set_block_lock (c, 40, 1e-3, 2, 3) == DP_OK);
    DP_CHECK_NEAR (dp_carrier_nda_get_block_thresh (c), 0.463, 5e-4);
    DP_REQUIRE (dp_carrier_nda_set_block_lock (c, 31, 1e-3, 2, 3) == DP_OK);
    const double thr = dp_carrier_nda_get_block_thresh (c);
    DP_CHECK_NEAR (thr, 0.518, 5e-4);

    /* On noise alone R crosses it at its Pfa: 200,000 blocks, Wilson 99%.
       The same count at 0.1 under it is far outside (the check can
       fail). */
    uint32_t     st   = 4242u;
    const size_t nb   = 200000;
    size_t       over = 0, over_lo = 0;
    for (size_t b = 0; b < nb; b++)
      {
        for (int k = 0; k < 31; k++)
          dp_carrier_nda_update (c, dp_cgauss (&st), 0.0);
        over += c->lock > thr;
        over_lo += c->lock > thr - 0.1;
      }
    double wl, wh;
    dp_wilson ((double)over, (double)nb, &wl, &wh);
    printf ("  block lock: R over %.3f on noise %zu / %zu (Pfa 1e-3)\n", thr,
            over, nb);
    DP_CHECK (wl <= 1e-3 && 1e-3 <= wh);
    dp_wilson ((double)over_lo, (double)nb, &wl, &wh);
    DP_CHECK (wl > 1e-3);

    /* The decision: lock reads the block's ratio of sums; 2 blocks to
       declare, 3 to drop, at a ratio over the 4-update threshold. */
    DP_REQUIRE (dp_carrier_nda_set_block_lock (c, 4, 1e-3, 2, 3) == DP_OK);
    DP_CHECK (!dp_carrier_nda_get_locked (c));
    DP_CHECK (dp_carrier_nda_get_block_thresh (c) < 0.99);
    for (int k = 0; k < 4; k++)
      dp_carrier_nda_update (c, 1.0f + 0.05f * I, 0.0);
    DP_CHECK_NEAR (c->lock, (1.0 - 0.0025) / 1.0025, 1e-7);
    DP_CHECK (!dp_carrier_nda_get_locked (c)); /* one block: not yet */
    for (int k = 0; k < 4; k++)
      dp_carrier_nda_update (c, 1.0f + 0.05f * I, 0.0);
    DP_CHECK (dp_carrier_nda_get_locked (c));
    for (int b = 0; b < 2; b++)
      for (int k = 0; k < 4; k++)
        dp_carrier_nda_update (c, 0.05f + 1.0f * I, 0.0);
    DP_CHECK_NEAR (c->lock, -(1.0 - 0.0025) / 1.0025, 1e-7);
    DP_CHECK (dp_carrier_nda_get_locked (c)); /* two below: still */
    for (int k = 0; k < 4; k++)
      dp_carrier_nda_update (c, 0.05f + 1.0f * I, 0.0);
    DP_CHECK (!dp_carrier_nda_get_locked (c));
    /* The step MpskReceiver shares leaves this loop's lock as its own
       arithmetic gives it, to rounding, over 200 blocks of noise. Not bit
       for bit: -ffast-math lets the compiler add the same terms in another
       order in each copy. A sum of 2n products, in any order, is off by at
       most 2n half-epsilons of the denominator, so two copies of numerator
       and denominator put the ratio at most 4n epsilons apart, |R| <= 1,
       and the two divisions one more. */
    {
      uint32_t     s2    = 77u;
      size_t       off   = 0;
      const double bound = (4.0 * 31.0 + 1.0) * DBL_EPSILON;
      DP_REQUIRE (dp_carrier_nda_set_block_lock (c, 31, 1e-3, 2, 3) == DP_OK);
      for (int b = 0; b < 200; b++)
        {
          double num = 0.0, den = 0.0;
          for (int k = 0; k < 31; k++)
            {
              const float _Complex z = dp_cgauss (&s2);
              const double i = (double)crealf (z), q2 = (double)cimagf (z);
              num += i * i - q2 * q2;
              den += i * i + q2 * q2;
              dp_carrier_nda_update (c, z, 0.0);
            }
          off += !(fabs (c->lock - num / den) <= bound);
        }
      DP_CHECK (off == 0);
    }
    /* 0 returns to the EMA and its default rule. */
    DP_REQUIRE (dp_carrier_nda_set_block_lock (c, 0, 0.0, 0, 0) == DP_OK);
    DP_CHECK (c->blk_len == 0 && c->lockdet.up_thresh == 0.5
              && c->lockdet.down_thresh == 0.4);
    dp_carrier_nda_destroy (c);
    dp_carrier_nda_destroy (q);
  }

  /* 17e. The period's change on a running loop keeps the tracked
     frequency: the integrator (cycles an update) is rescaled by new/old.
     Read unscaled it would be 64 times low and the loop would drop. */
  {
    dp_carrier_nda_state_t *c
        = dp_carrier_nda_create (0.01, 0.707, 0.0, 8, 1, 2);
    DP_REQUIRE (c != NULL);
    enum
    {
      N = 20000
    };
    static float _Complex x[N], y[N];
    for (int i = 0; i < N; i++)
      x[i] = cexpf (I * (float)(TWOPI * 0.004 * (double)i));
    DP_REQUIRE (dp_carrier_nda_steps (c, x, N, y, N) == N);
    const double f1 = dp_carrier_nda_get_norm_freq (c);
    const double i1 = c->lf.integ, k1 = c->ctl_cyc;
    DP_REQUIRE (fabs (f1 - 0.004) < 1e-4);
    DP_REQUIRE (dp_carrier_nda_set_update_period (c, 64.0) == DP_OK);
    DP_CHECK_NEAR (dp_carrier_nda_get_norm_freq (c), f1, 1e-15);
    DP_CHECK (c->ctl_cyc == k1);
    DP_CHECK (fabs (c->nco.norm_freq + i1 / 64.0 - f1) > 0.5 * f1);
    /* and back, to the value it had */
    DP_REQUIRE (dp_carrier_nda_set_update_period (c, 1.0) == DP_OK);
    DP_CHECK_NEAR (c->lf.integ, i1, 1e-15);
    dp_carrier_nda_destroy (c);
  }

  /* 17f. The average past its boot: the weight is alpha once 1/n falls
     under it. 300 updates of |z|^2 = 4, then |z|^2 = |u|^2: 4 + alpha
     (|u|^2 - 4), against the boot's 1/301 a sabotage to always-1/n gives. */
  {
    dp_carrier_nda_state_t *c
        = dp_carrier_nda_create (0.02, 0.707, 0.0, 8, 1, 2);
    DP_REQUIRE (c != NULL);
    DP_REQUIRE (dp_carrier_nda_set_denominator (c, 1.0 / 256.0, 0.0) == DP_OK);
    for (int k = 0; k < 300; k++)
      dp_carrier_nda_update (c, 2.0f, 0.0);
    const float _Complex u = cexpf (I * (float)(M_PI / 8.0));
    const double p         = (double)crealf (u) * (double)crealf (u)
                             + (double)cimagf (u) * (double)cimagf (u);
    dp_carrier_nda_update (c, u, 0.0);
    DP_CHECK_NEAR (c->pow_avg, 4.0 + (p - 4.0) / 256.0, 1e-12);
    DP_CHECK (fabs (4.0 + (p - 4.0) / 301.0 - c->pow_avg) > 1e-3);
    dp_carrier_nda_destroy (c);
  }

  /* 17g. reset() keeps the options and clears their running sums; 17h. a
     setter clears what it owns on an object that has run. */
  {
    dp_carrier_nda_state_t *c
        = dp_carrier_nda_create (0.02, 0.707, 0.0, 8, 1, 2);
    DP_REQUIRE (c != NULL);
    DP_REQUIRE (dp_carrier_nda_set_update_period (c, 64.0) == DP_OK);
    DP_REQUIRE (dp_carrier_nda_set_denominator (c, 1.0 / 256.0, 2.4) == DP_OK);
    DP_REQUIRE (dp_carrier_nda_set_block_lock (c, 31, 1e-3, 2, 3) == DP_OK);
    const double thr = c->blk_thr;
    (void)nda_drive (c, 0.001, 64, 45);
    DP_REQUIRE (c->pow_n == 45.0 && c->pow_avg > 0.0 && c->blk_n == 14
                && c->blk_den > 0.0);
    dp_carrier_nda_reset (c);
    DP_CHECK (c->t_upd == 64.0 && c->den == DP_CARRIER_NDA_DEN_UNIT
              && c->den_alpha == 1.0 / 256.0 && c->den_gamma == 2.4
              && c->blk_len == 31 && c->blk_thr == thr);
    DP_CHECK (c->pow_avg == 0.0 && c->pow_n == 0.0 && c->blk_n == 0
              && c->blk_num == 0.0 && c->blk_den == 0.0);
    (void)nda_drive (c, 0.001, 64, 45);
    DP_REQUIRE (c->pow_avg > 0.0 && c->blk_n == 14);
    DP_REQUIRE (dp_carrier_nda_set_denominator (c, 1.0 / 128.0, 0.0) == DP_OK);
    DP_CHECK (c->pow_avg == 0.0 && c->pow_n == 0.0);
    DP_CHECK (c->blk_n == 14); /* the block is not the denominator's */
    DP_REQUIRE (dp_carrier_nda_set_block_lock (c, 40, 1e-3, 2, 3) == DP_OK);
    DP_CHECK (c->blk_n == 0 && c->blk_num == 0.0 && c->blk_den == 0.0);
    /* configure_lock() re-tunes the EMA's rule: a block lock gives way, so
       block_thresh and the rule deciding agree. */
    dp_carrier_nda_configure_lock (c, 0.6, 0.5, 16, 64);
    DP_CHECK (c->blk_len == 0 && dp_carrier_nda_get_block_thresh (c) == 0.0
              && c->lockdet.up_thresh == 0.6);
    dp_carrier_nda_destroy (c);
  }

  /* 17i. .nco and get_nco_freq at a period other than 1: the command a
     sample, the filter's output over the period. */
  {
    dp_carrier_nda_state_t *c
        = dp_carrier_nda_create (0.02, 0.707, 0.001, 8, 1, 2);
    dp_tlm_t *tlm = dp_tlm_create (1 << 10);
    DP_REQUIRE (c != NULL && tlm != NULL);
    DP_REQUIRE (dp_carrier_nda_set_update_period (c, 64.0) == DP_OK);
    DP_REQUIRE (dp_carrier_nda_set_telemetry (c, tlm, "car", 1) == DP_OK);
    dp_tlm_every_event (tlm);
    /* init leaves integ alone: zeroed here, as a fresh object's is */
    dp_loop_filter_state_t ref = { 0 };
    dp_loop_filter_init (&ref, 0.02, 0.707, 1.0);
    ref.kp *= DP_CARRIER_NDA_INV_2PI;
    ref.ki *= DP_CARRIER_NDA_INV_2PI;
    const float _Complex z = cexpf (I * 0.3f);
    double pe, lk;
    dp_carrier_nda_disc (z, 2, &pe, &lk);
    const double out
        = dp_loop_filter_step (&ref, pe / DP_CARRIER_NDA_DISC_SLOPE);
    dp_carrier_nda_update (c, z, 0.0);
    dp_carrier_nda_tlm_flush (c);
    const double ctr = c->nco.norm_freq; /* the NCO's centre, as it holds it */
    DP_CHECK (dp_carrier_nda_get_nco_freq (c) == ctr + out / 64.0);
    DP_CHECK (dp_carrier_nda_get_nco_freq (c) != ctr + out); /* unspread */
    dp_tlm_rec_t recs[16];
    const size_t n = dp_tlm_read (tlm, 16, recs, 16);
    DP_REQUIRE (n == 7);
    DP_CHECK (recs[4].probe == (uint16_t)c->tlm.id_nco);
    DP_CHECK (recs[4].value == (float)(ctr + out / 64.0));
    dp_carrier_nda_destroy (c);
    dp_tlm_destroy (tlm);
  }

  /* 17j. The gains under noise, at update SNR gamma = 2.4 (3.8 dB):
     averaged gamma/(gamma + 1) = 0.706, unit 1 with the true noise power,
     against the limiter's lower one. The mean error at a phase of 0.1 rad
     over 200,000 updates, divided by sin(0.2); sd about 0.009 on each. */
  {
    const double gam = 2.4, ph = 0.1, A = sqrt (gam);
    const int    nu = 200000;
    double       g[3];
    for (int f = 0; f < 3; f++)
      {
        dp_carrier_nda_state_t *c
            = dp_carrier_nda_create (0.02, 0.707, 0.0, 8, 1, 2);
        DP_REQUIRE (c != NULL);
        DP_REQUIRE (dp_carrier_nda_set_denominator (
                        c, f == 0 ? 1.0 : 1.0 / 256.0, f == 2 ? 1.0 : 0.0)
                    == DP_OK);
        uint32_t st  = 99u;
        double   sum = 0.0;
        for (int k = 0; k < nu; k++)
          {
            const float _Complex z = (float)(A * cos (ph))
                                     + I * (float)(A * sin (ph))
                                     + dp_cgauss (&st);
            dp_carrier_nda_update (c, z, 1.0);
            sum += c->last_error;
          }
        g[f] = sum / (double)nu / sin (2.0 * ph);
        dp_carrier_nda_destroy (c);
      }
    printf ("  gains at gamma 2.4: limiter %.3f, averaged %.3f (%.3f), "
            "unit %.3f (1)\n",
            g[0], g[1], gam / (gam + 1.0), g[2]);
    DP_CHECK_NEAR (g[1], gam / (gam + 1.0), 0.03);
    DP_CHECK_NEAR (g[2], 1.0, 0.03);
    DP_CHECK (g[1] - g[0] > 0.05); /* the limiter's gain is lower */
  }

  /* 17k. M = 8: only the limiter and the EMA. */
  {
    dp_carrier_nda_state_t *e
        = dp_carrier_nda_create (0.02, 0.707, 0.0, 8, 1, 8);
    DP_REQUIRE (e != NULL);
    DP_CHECK (dp_carrier_nda_set_denominator (e, 1.0 / 256.0, 0.0)
              == DP_ERR_INVALID);
    DP_CHECK (dp_carrier_nda_set_denominator (e, 1.0 / 256.0, 2.4)
              == DP_ERR_INVALID);
    DP_CHECK (dp_carrier_nda_set_block_lock (e, 31, 1e-3, 2, 3)
              == DP_ERR_INVALID);
    DP_CHECK (dp_carrier_nda_set_denominator (e, 1.0, 0.0) == DP_OK);
    dp_carrier_nda_destroy (e);
  }

  /* 17l. The block's length is bounded where its threshold holds. */
  {
    dp_carrier_nda_state_t *c
        = dp_carrier_nda_create (0.02, 0.707, 0.0, 8, 1, 2);
    DP_REQUIRE (c != NULL);
    DP_CHECK (dp_carrier_nda_set_block_lock (c, DP_CARRIER_NDA_BLOCK_MAX_LEN,
                                             1e-3, 2, 3)
              == DP_OK);
    DP_CHECK (dp_carrier_nda_get_block_thresh (c) > 0.0);
    DP_CHECK (dp_carrier_nda_set_block_lock (
                  c, DP_CARRIER_NDA_BLOCK_MAX_LEN + 1u, 1e-3, 2, 3)
              == DP_ERR_INVALID);
    DP_CHECK (dp_carrier_nda_set_block_lock (c, 0x80000000u, 1e-3, 2, 3)
              == DP_ERR_INVALID);
    DP_CHECK (c->blk_len == DP_CARRIER_NDA_BLOCK_MAX_LEN); /* unchanged */
    dp_carrier_nda_destroy (c);
  }

  /* 17d. The options in the blob: a driven object with all three set
     round-trips, and a blob an object could not hold is refused. */
  {
    dp_carrier_nda_state_t *a
        = dp_carrier_nda_create (0.02, 0.707, 0.0, 8, 1, 2);
    dp_carrier_nda_state_t *b
        = dp_carrier_nda_create (0.02, 0.707, 0.0, 8, 1, 2);
    DP_REQUIRE (a != NULL && b != NULL);
    DP_REQUIRE (dp_carrier_nda_set_update_period (b, 64.0) == DP_OK);
    DP_REQUIRE (dp_carrier_nda_set_denominator (b, 1.0 / 256.0, 2.4) == DP_OK);
    DP_REQUIRE (dp_carrier_nda_set_block_lock (b, 31, 1e-3, 2, 3) == DP_OK);
    (void)nda_drive (b, 0.001, 64, 45); /* mid-block: blk_n = 14 */
    DP_CHECK (b->blk_n == 14);
    DP_STATE_ROUNDTRIP_TEST (dp_carrier_nda, a, b);
    dp_carrier_nda_destroy (b);
    /* The round trip leaves b as a was; the forgeries need the options
       set, so a fresh one, configured and driven the same way. */
    b = dp_carrier_nda_create (0.02, 0.707, 0.0, 8, 1, 2);
    DP_REQUIRE (b != NULL);
    DP_REQUIRE (dp_carrier_nda_set_update_period (b, 64.0) == DP_OK);
    DP_REQUIRE (dp_carrier_nda_set_denominator (b, 1.0 / 256.0, 2.4) == DP_OK);
    DP_REQUIRE (dp_carrier_nda_set_block_lock (b, 31, 1e-3, 2, 3) == DP_OK);
    (void)nda_drive (b, 0.001, 64, 45);
    DP_REQUIRE (b->blk_n == 14 && b->blk_len == 31);
    const double   half = 0.5, bad_thr = 0.4;
    const int      den7 = 7;
    const uint32_t full = 31;
    const size_t   h    = sizeof (dp_state_hdr_t);
    DP_STATE_FORGE_TEST (dp_carrier_nda, b, DP_CARRIER_NDA_STATE_MAGIC,
                         DP_CARRIER_NDA_STATE_VERSION,
                         h + offsetof (dp_carrier_nda_state_t, t_upd), &half,
                         sizeof half);
    DP_STATE_FORGE_TEST (dp_carrier_nda, b, DP_CARRIER_NDA_STATE_MAGIC,
                         DP_CARRIER_NDA_STATE_VERSION,
                         h + offsetof (dp_carrier_nda_state_t, den), &den7,
                         sizeof den7);
    DP_STATE_FORGE_TEST (dp_carrier_nda, b, DP_CARRIER_NDA_STATE_MAGIC,
                         DP_CARRIER_NDA_STATE_VERSION,
                         h + offsetof (dp_carrier_nda_state_t, blk_n), &full,
                         sizeof full);
    DP_STATE_FORGE_TEST (dp_carrier_nda, b, DP_CARRIER_NDA_STATE_MAGIC,
                         DP_CARRIER_NDA_STATE_VERSION,
                         h + offsetof (dp_carrier_nda_state_t, blk_thr),
                         &bad_thr, sizeof bad_thr);
    /* What the setters and an update could not leave: a weight out of
       range, an averaged form at M = 4, a block of 1, a negative average,
       sums the block's updates could not give, sums with the block off,
       a held flag that is neither 0 nor 1, a hold
       point's value with no point marked, and a threshold off its (len, pfa)
       by more than 1e-9. */
    const double   bad_alpha = 2.0, neg = -1.0, big = 1e9;
    const uint32_t one = 1, two = 2;
    const int      m4 = 4;
    DP_STATE_FORGE_TEST (dp_carrier_nda, b, DP_CARRIER_NDA_STATE_MAGIC,
                         DP_CARRIER_NDA_STATE_VERSION,
                         h + offsetof (dp_carrier_nda_state_t, den_alpha),
                         &bad_alpha, sizeof bad_alpha);
    DP_STATE_FORGE_TEST (dp_carrier_nda, b, DP_CARRIER_NDA_STATE_MAGIC,
                         DP_CARRIER_NDA_STATE_VERSION,
                         h + offsetof (dp_carrier_nda_state_t, m), &m4,
                         sizeof m4);
    DP_STATE_FORGE_TEST (dp_carrier_nda, b, DP_CARRIER_NDA_STATE_MAGIC,
                         DP_CARRIER_NDA_STATE_VERSION,
                         h + offsetof (dp_carrier_nda_state_t, blk_len), &one,
                         sizeof one);
    DP_STATE_FORGE_TEST (dp_carrier_nda, b, DP_CARRIER_NDA_STATE_MAGIC,
                         DP_CARRIER_NDA_STATE_VERSION,
                         h + offsetof (dp_carrier_nda_state_t, pow_avg), &neg,
                         sizeof neg);
    DP_STATE_FORGE_TEST (dp_carrier_nda, b, DP_CARRIER_NDA_STATE_MAGIC,
                         DP_CARRIER_NDA_STATE_VERSION,
                         h + offsetof (dp_carrier_nda_state_t, blk_num), &big,
                         sizeof big);
    DP_STATE_FORGE_TEST (dp_carrier_nda, b, DP_CARRIER_NDA_STATE_MAGIC,
                         DP_CARRIER_NDA_STATE_VERSION,
                         h + offsetof (dp_carrier_nda_state_t, blk_den), &neg,
                         sizeof neg);
    DP_STATE_FORGE_TEST (dp_carrier_nda, b, DP_CARRIER_NDA_STATE_MAGIC,
                         DP_CARRIER_NDA_STATE_VERSION,
                         h + offsetof (dp_carrier_nda_state_t, coast), &two,
                         sizeof two);
    DP_STATE_FORGE_TEST (dp_carrier_nda, b, DP_CARRIER_NDA_STATE_MAGIC,
                         DP_CARRIER_NDA_STATE_VERSION,
                         h + offsetof (dp_carrier_nda_state_t, held_integ),
                         &half, sizeof half);
    const double up9 = 0.9; /* the lock rule apart from the block's */
    DP_STATE_FORGE_TEST (dp_carrier_nda, b, DP_CARRIER_NDA_STATE_MAGIC,
                         DP_CARRIER_NDA_STATE_VERSION,
                         h + offsetof (dp_carrier_nda_state_t, lockdet)
                             + offsetof (dp_lockdet_state_t, up_thresh),
                         &up9, sizeof up9);
    /* A block lock's pfa of 1/2, which set_block_lock() refuses (its
       threshold is 0, deciding on noise as often as not): refused on
       restore too. */
    const double pfa_half = 0.5;
    DP_STATE_FORGE_TEST (dp_carrier_nda, b, DP_CARRIER_NDA_STATE_MAGIC,
                         DP_CARRIER_NDA_STATE_VERSION,
                         h + offsetof (dp_carrier_nda_state_t, blk_pfa),
                         &pfa_half, sizeof pfa_half);
    const double off = b->blk_thr * (1.0 + 1e-8);
    DP_STATE_FORGE_TEST (dp_carrier_nda, b, DP_CARRIER_NDA_STATE_MAGIC,
                         DP_CARRIER_NDA_STATE_VERSION,
                         h + offsetof (dp_carrier_nda_state_t, blk_thr), &off,
                         sizeof off);
    /* A threshold an ulp from its (len, pfa), with the lock detector's rule
       moved with it, is what another libm writes: restored. */
    {
      const size_t   nb = dp_carrier_nda_state_bytes (b);
      unsigned char *g  = malloc (nb);
      DP_REQUIRE (g != NULL);
      dp_carrier_nda_get_state (b, g);
      dp_carrier_nda_state_t t;
      memcpy (&t, g + h, sizeof t);
      t.blk_thr             = nextafter (t.blk_thr, 1.0);
      t.lockdet.up_thresh   = t.blk_thr;
      t.lockdet.down_thresh = t.blk_thr;
      memcpy (g + h, &t, sizeof t);
      DP_CHECK (dp_carrier_nda_set_state (b, g) == DP_OK);
      DP_CHECK (b->blk_thr == t.blk_thr);
      /* A v5 blob (the layout before the options) is refused whole. */
      ((dp_state_hdr_t *)g)->version = 5;
      DP_CHECK (dp_carrier_nda_set_state (b, g) == DP_ERR_INVALID);
      free (g);
    }
    /* With the block off, no sum may be left. */
    {
      dp_carrier_nda_state_t *o
          = dp_carrier_nda_create (0.02, 0.707, 0.0, 8, 1, 2);
      DP_REQUIRE (o != NULL);
      const double tiny = 1.0;
      DP_STATE_FORGE_TEST (dp_carrier_nda, o, DP_CARRIER_NDA_STATE_MAGIC,
                           DP_CARRIER_NDA_STATE_VERSION,
                           h + offsetof (dp_carrier_nda_state_t, blk_den),
                           &tiny, sizeof tiny);
      DP_STATE_FORGE_TEST (dp_carrier_nda, o, DP_CARRIER_NDA_STATE_MAGIC,
                           DP_CARRIER_NDA_STATE_VERSION,
                           h + offsetof (dp_carrier_nda_state_t, pow_avg),
                           &tiny, sizeof tiny);
      dp_carrier_nda_destroy (o);
    }
    dp_carrier_nda_destroy (a);
    dp_carrier_nda_destroy (b);
  }
  return 0;
}

/* ── 18. bn is the closed loop's (#3224): the measured noise bandwidth
 * against bn at every M and every denominator. Input a unit phasor with
 * white phase noise of variance s^2 (small: the linear region), one update
 * a sample; the NCO's phase then has variance 2 bn s^2 when bn is the
 * loop's noise bandwidth. With the discriminator's slope (2) not divided
 * out, the loop's gain is 2: wn and zeta each rise by sqrt 2 (zeta 0.707 ->
 * 1.0), and the continuous-time noise bandwidth by 5/3. Measured with the
 * division sabotaged it reads 1.75 to 1.79 at bn 0.01 (the digital loop's
 * few percent over 5/3; the correct loop reads 1.00 to 1.04 here). Not pi/2
 * (1.57) or 2 pi: the units are cycles and radians, and the factor is the
 * slope. ──────────────────────────────── */
static int
test_bn_is_the_loops (void)
{
  const double bn = 0.01, s = 0.02;
  const int    ms[3] = { 2, 4, 8 };
  for (int mi = 0; mi < 3; mi++)
    for (int f = 0; f < 3; f++)
      {
        if (ms[mi] != 2 && f > 0)
          continue; /* the averaged and unit forms are M = 2 only */
        dp_carrier_nda_state_t *c
            = dp_carrier_nda_create (bn, 0.707, 0.0, 8, 1, ms[mi]);
        DP_REQUIRE (c != NULL);
        DP_REQUIRE (dp_carrier_nda_set_denominator (
                        c, f == 0 ? 1.0 : 1.0 / 256.0, f == 2 ? 1.0 : 0.0)
                    == DP_OK);
        uint32_t  st    = 4321u + (uint32_t)(10 * mi + f);
        const int nwarm = 5000, n = 400000;
        double    s1 = 0.0, s2 = 0.0;
        for (int k = 0; k < nwarm + n; k++)
          {
            const double ph = s * dp_gauss (&st);
            const float _Complex z
                = dp_carrier_nda_wipeoff (c, cexpf (I * (float)ph));
            dp_carrier_nda_update (c, z, 0.0);
            if (k >= nwarm)
              {
                /* The NCO's phase, radians, folded about 0. */
                double th = TWOPI * (double)c->nco.phase / 4294967296.0;
                th -= TWOPI * floor (th / TWOPI + 0.5);
                s1 += th;
                s2 += th * th;
              }
          }
        const double var   = s2 / n - (s1 / n) * (s1 / n);
        const double ratio = var / (2.0 * bn * s * s);
        printf ("  bn is the loop's: M = %d, %s: measured / bn %.3f\n", ms[mi],
                f == 0   ? "limiter"
                : f == 1 ? "averaged"
                         : "unit",
                ratio);
        /* 400,000 updates against the loop's ~1/(4 bn) memory: the
           estimate's sd is a few percent. 0.85 to 1.15 holds it and refuses
           the slope-2 loop's ~1.67. */
        DP_CHECK (ratio > 0.85 && ratio < 1.15);
        dp_carrier_nda_destroy (c);
      }
  return 0;
}

/* ── 19. get_nco_phase_ahead() and get_lock_rule() ─────────────────────
 * After a steer the NCO advances by its centre increment plus the loop's
 * control a sample; the phase ahead k samples is read, then k samples are
 * wiped, and the phase word the NCO then holds is the answer, exactly, for
 * k from 0 to 3,000 (past one 2^32 wrap of the product at this rate). The
 * lock rule is the one set_block_lock() configured. Sabotage: drop the
 * control from the increment -> the answer is off by k * ctl, red. ───── */
static int
test_phase_ahead_and_rule (void)
{
  dp_carrier_nda_state_t *c
      = dp_carrier_nda_create (0.02, 0.707, 0.013, 8, 1, 2);
  DP_REQUIRE (c != NULL);
  DP_REQUIRE (dp_carrier_nda_set_update_period (c, 64.0) == DP_OK);
  DP_REQUIRE (dp_carrier_nda_set_block_lock (c, 31, 1e-3, 2, 3) == DP_OK);
  /* One update off the seed, so the control is not zero. */
  for (int k = 0; k < 64; k++)
    (void)dp_carrier_nda_wipeoff (c, 1.0f);
  dp_carrier_nda_update (c, cexpf (I * 0.3f), 0.0);
  DP_CHECK (c->ctl_cyc != 0.0);
  const size_t ks[4] = { 0, 1, 777, 3000 };
  for (int i = 0; i < 4; i++)
    {
      dp_carrier_nda_state_t t = *c;
      const double ans = dp_carrier_nda_get_nco_phase_ahead (&t, ks[i]);
      for (size_t k = 0; k < ks[i]; k++)
        (void)dp_carrier_nda_wipeoff (&t, 1.0f);
      DP_CHECK (ans == (double)t.nco.phase / 4294967296.0);
    }
  const dp_lockdet_rule_t rl = dp_carrier_nda_get_lock_rule (c);
  DP_CHECK (rl.up_thresh == dp_carrier_nda_get_block_thresh (c) && rl.n_up == 2
            && rl.n_down == 3);
  dp_carrier_nda_destroy (c);
  return 0;
}

/* ── 20. dp_carrier_nda_hold(): a held loop runs on its integrator ───────
 * An update with a large error (0.6 rad), then a hold: the NCO's command
 * is integ / t_upd exactly, and over the next 3 update intervals of wipes
 * the phase advances by exactly that frequency's increment a sample, with
 * no repeat of the proportional step. Sabotage: a hold that leaves the
 * command -> the frequency check and the phase advance are red. ──────── */
static int
test_hold_runs_on_the_integrator (void)
{
  dp_carrier_nda_state_t *c
      = dp_carrier_nda_create (0.02, 0.707, 0.001, 8, 1, 2);
  DP_REQUIRE (c != NULL);
  DP_REQUIRE (dp_carrier_nda_set_update_period (c, 64.0) == DP_OK);
  for (int k = 0; k < 64; k++)
    (void)dp_carrier_nda_wipeoff (c, 1.0f);
  dp_carrier_nda_update (c, cexpf (I * 0.6f), 0.0);
  const double kick = c->ctl_cyc - c->lf.integ / c->t_upd;
  DP_CHECK (fabs (kick) > 1e-6); /* the update did leave a proportional term */
  dp_carrier_nda_hold (c);
  DP_CHECK (c->ctl_cyc == c->lf.integ / c->t_upd);
  DP_CHECK (dp_carrier_nda_get_nco_freq (c)
            == c->nco.norm_freq + c->lf.integ / c->t_upd);
  const uint32_t ph0 = c->nco.phase;
  const uint32_t inc
      = c->nco.phase_inc + dp_nco_norm_freq_to_inc (c->lf.integ / c->t_upd);
  for (int k = 0; k < 3 * 64; k++)
    (void)dp_carrier_nda_wipeoff (c, 1.0f);
  DP_CHECK (c->nco.phase == (uint32_t)(ph0 + (uint32_t)(3 * 64) * inc));
  dp_carrier_nda_destroy (c);
  return 0;
}

/* ── 22. hold_here() and set_coast() ────────────────────────────────────
 * Marked, then kicked by noise-like updates, then held: the loop is back at
 * the mark in everything an update writes, the NCO runs on from the phase it
 * has at the mark's frequency, an update does nothing, and the lock is down.
 * Run again, it updates. Without a mark the hold keeps its own frequency.
 * Sabotage: no restore -> the frequency red; the mark's phase -> the phase
 * red; an update taken while held -> the last block red. ─────────────── */
static int
test_hold_here_and_coast (void)
{
  for (int marked = 1; marked >= 0; marked--)
    {
      dp_carrier_nda_state_t *c
          = dp_carrier_nda_create (0.02, 0.707, 0.013, 8, 1, 2);
      DP_REQUIRE (c != NULL);
      DP_REQUIRE (dp_carrier_nda_set_update_period (c, 64.0) == DP_OK);
      DP_REQUIRE (dp_carrier_nda_set_denominator (c, 0.1, 2.0) == DP_OK);
      DP_REQUIRE (dp_carrier_nda_set_block_lock (c, 4, 1e-3, 1, 1) == DP_OK);
      float _Complex x[64], y[64];
      for (int k = 0; k < 64; k++)
        x[k] = 1.0f;
      for (int u = 0; u < 9; u++) /* two blocks and one update */
        {
          dp_carrier_nda_wipeoff_block (c, x, 64, y);
          dp_carrier_nda_update (c, 1.0f + 0.1f * I, 0.01);
        }
      DP_CHECK (dp_carrier_nda_get_locked (c) == 1 && c->blk_n == 1);
      const dp_carrier_nda_state_t at = *c;
      if (marked)
        dp_carrier_nda_hold_here (c);
      for (int u = 0; u < 2; u++)
        {
          dp_carrier_nda_wipeoff_block (c, x, 64, y);
          dp_carrier_nda_update (c, 0.5f - 0.5f * I, 0.01);
        }
      const dp_carrier_nda_state_t lost = *c;
      DP_CHECK (lost.lf.integ != at.lf.integ && lost.nco.phase != at.nco.phase
                && lost.pow_avg != at.pow_avg && lost.blk_n == 3);

      dp_carrier_nda_set_coast (c, 1);
      const dp_carrier_nda_state_t *to = marked ? &at : &lost;
      DP_CHECK (c->lf.integ == to->lf.integ && c->pow_avg == to->pow_avg
                && c->pow_n == to->pow_n && c->blk_n == to->blk_n
                && c->blk_num == to->blk_num && c->blk_den == to->blk_den
                && c->lock == to->lock && c->last_error == to->last_error);
      DP_CHECK (c->nco.phase == lost.nco.phase);
      DP_CHECK (c->ctl_cyc == to->lf.integ / 64.0);
      DP_CHECK (dp_carrier_nda_get_locked (c) == 0);

      const dp_carrier_nda_state_t held = *c;
      dp_carrier_nda_update (c, 0.5f - 0.5f * I, 0.01);
      dp_carrier_nda_set_coast (c, 1); /* no second entry */
      DP_CHECK (memcmp (c, &held, sizeof held) == 0);
      dp_carrier_nda_set_coast (c, 0);
      dp_carrier_nda_update (c, 0.5f - 0.5f * I, 0.01);
      DP_CHECK (c->lf.integ != held.lf.integ);

      /* A new seed forgets the mark and the hold. */
      dp_carrier_nda_set_coast (c, 1);
      dp_carrier_nda_reset (c);
      DP_CHECK (c->coast == 0 && c->held == 0 && c->held_integ == 0.0);
      dp_carrier_nda_destroy (c);
    }
  return 0;
}

/* ── 21. get_lock_interval(): the samples between two decisions ────────
 * Counted: the block lock's statistic changes once a decision, so the wipes
 * between two changes are the interval. 0 with the EMA, before and after.
 * Sabotage: the block without the update period -> 31 for 1984, red. ─── */
static int
test_lock_interval (void)
{
  dp_carrier_nda_state_t *c
      = dp_carrier_nda_create (0.02, 0.707, 0.0, 8, 1, 2);
  DP_REQUIRE (c != NULL);
  DP_CHECK (dp_carrier_nda_get_lock_interval (c) == 0.0);
  DP_REQUIRE (dp_carrier_nda_set_update_period (c, 64.0) == DP_OK);
  DP_CHECK (dp_carrier_nda_get_lock_interval (c) == 0.0);
  DP_REQUIRE (dp_carrier_nda_set_block_lock (c, 31, 1e-3, 2, 3) == DP_OK);
  size_t samples = 0, last = 0, decisions = 0;
  double was = dp_carrier_nda_get_lock (c);
  for (int u = 0; u < 10 * 31; u++)
    {
      for (int k = 0; k < 64; k++, samples++)
        (void)dp_carrier_nda_wipeoff (c, 1.0f);
      /* No two blocks alike, so every decision shows. */
      dp_carrier_nda_update (c, cexpf (I * 0.001f * (float)u), 0.0);
      const double now = dp_carrier_nda_get_lock (c);
      if (now == was)
        continue;
      DP_CHECK ((double)(samples - last)
                == dp_carrier_nda_get_lock_interval (c));
      was  = now;
      last = samples;
      decisions++;
    }
  DP_CHECK (decisions == 10);
  dp_carrier_nda_destroy (c);
  return 0;
}

/* ── 23. The third order ────────────────────────────────────────────── */

/* A composed loop as a receiver runs it: 64 samples an update, M = 2, and a
   block lock, so lock takes blocks to declare. */
static dp_carrier_nda_state_t *
composed (double bn)
{
  dp_carrier_nda_state_t *c
      = dp_carrier_nda_create (bn, 0.707, 0.013, 8, 1, 2);
  if (c
      && (dp_carrier_nda_set_update_period (c, 64.0) != DP_OK
          || dp_carrier_nda_set_block_lock (c, 32, 1e-3, 1, 1) != DP_OK))
    {
      dp_carrier_nda_destroy (c);
      c = NULL;
    }
  return c;
}

/* The error dp_carrier_nda_steer() handed the third-order filter: the loop's
 * own last one, since a second dp_carrier_nda_disc() inlined here may round
 * its single-precision arithmetic differently under -ffast-math. */
static double
filter_error (const dp_carrier_nda_state_t *c)
{
  return c->last_error / DP_CARRIER_NDA_DISC_SLOPE / TWOPI;
}

/* 23a. The switch: what it refuses, what it carries. Every refusal leaves the
 * loop byte for byte. Sabotage: a set_order that skips the state filter's own
 * check -> the bn over its largest is taken, red; a switch that does not carry
 * the held frequency -> its check red. */
static int
test_order_switch (void)
{
  dp_carrier_nda_state_t *c = composed (0.02);
  DP_REQUIRE (c != NULL);
  for (int u = 0; u < 40; u++)
    dp_carrier_nda_update (c, 1.0f + 0.1f * I, 0.0);
  dp_carrier_nda_hold_here (c);
  for (int u = 0; u < 5; u++)
    dp_carrier_nda_update (c, 1.0f + 0.1f * I, 0.0);
  DP_CHECK (dp_carrier_nda_get_order (c) == 2);
  DP_CHECK (dp_carrier_nda_get_norm_rate (c) == 0.0);

  const double over = 1.01 * DP_STATE_FILTER_BNT_MAX;
  DP_CHECK (dp_loop_filter_params_ok (over, 0.707, 1.0)); /* order 2 has it */
  dp_carrier_nda_state_t was = *c;
  DP_CHECK (dp_carrier_nda_set_order (c, 1, 0.02) == DP_ERR_INVALID);
  DP_CHECK (dp_carrier_nda_set_order (c, 4, 0.02) == DP_ERR_INVALID);
  DP_CHECK (dp_carrier_nda_set_order (c, 3, over) == DP_ERR_INVALID);
  DP_CHECK (dp_carrier_nda_set_order (c, 3, NAN) == DP_ERR_INVALID);
  DP_CHECK (dp_carrier_nda_set_norm_rate (c, 1e-9) == DP_ERR_INVALID);
  DP_CHECK (dp_carrier_nda_set_rate_average (c, 10.0) == DP_ERR_INVALID);
  DP_CHECK (memcmp (c, &was, sizeof was) == 0);

  /* There and back with no update between is the loop that never went. */
  const double f = dp_carrier_nda_get_norm_freq (c);
  DP_CHECK (was.held_integ != was.lf.integ && was.held_integ != 0.0);
  DP_CHECK (dp_carrier_nda_set_order (c, 3, 0.02) == DP_OK);
  DP_CHECK (dp_carrier_nda_get_order (c) == 3);
  DP_CHECK (dp_carrier_nda_get_norm_freq (c) == f);
  DP_CHECK (dp_carrier_nda_get_norm_rate (c) == 0.0);
  DP_CHECK (c->sf.held_integ == was.held_integ);
  dp_carrier_nda_state_t three = *c;
  DP_CHECK (dp_carrier_nda_set_update_period (c, 32.0) == DP_ERR_INVALID);
  DP_CHECK (dp_carrier_nda_set_bn (c, over) == DP_ERR_INVALID);
  DP_CHECK (dp_carrier_nda_set_rate_average (c, -1.0) == DP_ERR_INVALID);
  DP_CHECK (memcmp (c, &three, sizeof three) == 0);
  DP_CHECK (dp_carrier_nda_set_order (c, 2, 0.02) == DP_OK);
  DP_CHECK (memcmp (c, &was, sizeof was) == 0);

  /* A retune at order 3 reaches its filter; the rate is per sample squared. */
  DP_CHECK (dp_carrier_nda_set_order (c, 3, 0.02) == DP_OK);
  DP_CHECK (dp_carrier_nda_set_bn (c, 0.01) == DP_OK && c->sf.bn == 0.01);
  DP_CHECK (dp_carrier_nda_set_norm_rate (c, 1e-8) == DP_OK);
  DP_CHECK (c->sf.rate == 1e-8 * 64.0 * 64.0);
  DP_CHECK (fabs (dp_carrier_nda_get_norm_rate (c) - 1e-8) < 1e-20);
  DP_CHECK (dp_carrier_nda_get_norm_freq (c) == f);
  /* A reset drops the rate and keeps the order. */
  dp_carrier_nda_reset (c);
  DP_CHECK (dp_carrier_nda_get_order (c) == 3
            && dp_carrier_nda_get_norm_rate (c) == 0.0);
  dp_carrier_nda_destroy (c);
  return 0;
}

/* 23b. A ramp, through the wipe-off: order 2 stands off by rate / ki, order 3
 * by nothing, and it reads the ramp's rate in cycles a sample squared.
 * Sabotage: the error left in radians -> the gain is 2 pi too high and the
 * loop does not settle, red; a rate not divided by the period squared -> red.
 */
static int
test_order_3_ramp (void)
{
  const double r = 2e-9; /* cycles a sample squared */
  double       off[2];
  for (int order = 2; order <= 3; order++)
    {
      dp_carrier_nda_state_t *c = composed (0.02);
      DP_REQUIRE (c != NULL);
      DP_REQUIRE (dp_carrier_nda_set_order (c, order, 0.02) == DP_OK);
      double n = 0.0, sum = 0.0;
      for (int u = 0; u < 2000; u++)
        {
          float _Complex acc = 0.0f;
          for (int k = 0; k < 64; k++, n += 1.0)
            {
              const double ph = 0.013 * n + 0.5 * r * n * n;
              acc += dp_carrier_nda_wipeoff (
                  c, (float _Complex)cexp (I * TWOPI * (ph - floor (ph))));
            }
          dp_carrier_nda_update (c, acc, 0.0);
          if (u >= 1500)
            sum += dp_carrier_nda_loop_error (c->last_error) / 500.0;
        }
      off[order - 2] = sum;
      if (order == 2)
        {
          const double lag = r * 64.0 * 64.0 / c->lf.ki;
          DP_CHECK_MSG (fabs (sum - lag) < 0.02 * lag,
                        "order 2 stands off a ramp by rate / ki");
        }
      else
        DP_CHECK_MSG (fabs (dp_carrier_nda_get_norm_rate (c) - r) < 0.02 * r,
                      "order 3 reads the ramp's rate");
      dp_carrier_nda_destroy (c);
    }
  DP_CHECK_MSG (fabs (off[1]) < 0.02 * off[0],
                "order 3 follows a ramp with no steady error");
  return 0;
}

/* 23c. The coast. Against a state filter driven beside the loop with the same
 * errors: every command is the filter's own. A coast goes on along the marked
 * ramp from where it is now, whatever the noise did, one period a hold() or an
 * update(), and set_coast() itself is no period. A coast that ends and starts
 * again in one fade lands where the unbroken one does. Sabotage: set_coast()
 * calling hold() -> a period too many, red; hold() not advancing the filter ->
 * red; a second coast that marks -> the last check red; order 3 handed the
 * detector's error times 1.001 -> red. */
static int
test_order_3_coast (void)
{
  dp_carrier_nda_state_t *c = composed (0.02);
  dp_state_filter_state_t ref;
  DP_REQUIRE (c != NULL);
  memset (&ref, 0, sizeof ref);
  dp_state_filter_init (&ref, 0.02, 1.0);
  DP_REQUIRE (dp_carrier_nda_set_order (c, 3, 0.02) == DP_OK);
  DP_REQUIRE (dp_carrier_nda_set_rate_average (c, 50.0) == DP_OK);
  DP_REQUIRE (dp_state_filter_set_rate_average (&ref, 50.0) == DP_OK);
  int same = 1, read = 1;
  for (int u = 0; u < 200; u++)
    {
      const float _Complex z = cexpf (I * 0.02f * (float)(1 + u % 7));
      dp_carrier_nda_update (c, z, 0.0);
      const double cmd = dp_state_filter_step (&ref, filter_error (c));
      same &= fabs (c->ctl_cyc - cmd / 64.0) <= 1e-12 * fabs (cmd);
      double pe, lk;
      dp_carrier_nda_disc (z, 2, &pe, &lk);
      read &= fabs (c->last_error - pe) <= 1e-6; /* a second inlined copy */
    }
  DP_CHECK_MSG (same, "an update's command is the state filter's");
  DP_CHECK_MSG (read, "the error order 3 is handed is the detector's");
  /* A period with no measurement moves on by the rate. */
  dp_carrier_nda_hold (c);
  (void)dp_state_filter_step (&ref, 0.0);
  DP_CHECK (fabs (c->sf.integ - ref.integ) <= 1e-12 * fabs (ref.integ));
  DP_CHECK (c->ctl_cyc == c->sf.integ / 64.0);

  dp_carrier_nda_hold_here (c);
  const double f0 = c->sf.held_integ, r0 = c->sf.held_rate;
  DP_CHECK (r0 != 0.0 && r0 != c->sf.rate); /* it is the averaged one */
  const double walk = 1e-6; /* a million times the 1e-12 it comes back to */
  dp_carrier_nda_state_t one;
  for (int broken = 0; broken < 2; broken++)
    {
      dp_carrier_nda_state_t t = *c;
      int                    n = 0;
      for (; n < 10; n++) /* on noise, before the flags drop */
        dp_carrier_nda_update (&t, 0.5f - 0.5f * I, 0.0);
      DP_CHECK (fabs (t.sf.integ - (f0 + n * r0)) > walk); /* it did */
      dp_carrier_nda_set_coast (&t, 1);
      DP_CHECK (fabs (t.sf.integ - (f0 + n * r0)) < 1e-12);
      DP_CHECK (t.ctl_cyc == t.sf.integ / 64.0 && t.sf.rate == r0);
      for (; n < 60; n++)
        if (n % 2) /* either is the period's update */
          dp_carrier_nda_hold (&t);
        else
          dp_carrier_nda_update (&t, 0.5f - 0.5f * I, 0.0);
      if (broken)
        {
          dp_carrier_nda_set_coast (&t, 0); /* a false return */
          for (; n < 75; n++)
            dp_carrier_nda_update (&t, 0.5f - 0.5f * I, 0.0);
          DP_CHECK (fabs (t.sf.integ - (f0 + n * r0)) > walk);
          dp_carrier_nda_set_coast (&t, 1);
        }
      for (; n < 100; n++)
        dp_carrier_nda_hold (&t);
      DP_CHECK (fabs (dp_carrier_nda_get_norm_freq (&t) - c->nco.norm_freq
                      - (f0 + 100.0 * r0) / 64.0)
                < 1e-12);
      if (!broken)
        one = t;
      else
        DP_CHECK_MSG (t.sf.integ == one.sf.integ && t.sf.rate == one.sf.rate,
                      "a broken coast lands where the unbroken one does");
    }
  dp_carrier_nda_destroy (c);

  /* Marked while its average is young, the loop gets that average back with
   * its weight, from the first coast and from the second: the updates on noise
   * are not in it. Sabotage: set_coast() returning the rate alone -> red. */
  c = composed (0.02);
  DP_REQUIRE (c != NULL);
  DP_REQUIRE (dp_carrier_nda_set_order (c, 3, 0.02) == DP_OK);
  DP_REQUIRE (dp_carrier_nda_set_rate_average (c, 1000.0) == DP_OK);
  for (int u = 0; u < 5; u++)
    dp_carrier_nda_update (c, cexpf (I * 0.02f * (float)(1 + u)), 0.0);
  dp_carrier_nda_hold_here (c);
  const double w5 = c->sf.w_avg;
  for (int k = 0; k < 2; k++)
    {
      for (int u = 0; u < 300; u++) /* over the 250 a returned rate is held */
        dp_carrier_nda_update (c, 0.5f - 0.5f * I, 0.0);
      DP_CHECK (c->sf.w_avg < 0.5 * w5); /* they aged it */
      dp_carrier_nda_set_coast (c, 1);
      DP_CHECK (c->sf.w_avg == w5);
      dp_carrier_nda_hold (c);
      dp_carrier_nda_set_coast (c, 0);
    }
  dp_carrier_nda_destroy (c);
  return 0;
}

/* 23c'. steps() at order 3 is the loop a caller writes out, with telemetry
 * attached and without. Sabotage: either branch of steps() running the second
 * order's code -> red. */
static int
test_order_3_steps (void)
{
  enum
  {
    N = 4000
  };
  static float _Complex x[N], got[N], want[N];
  for (int i = 0; i < N; i++)
    {
      const double ph = 0.013 * i + 0.5 * 1e-6 * i * i;
      x[i]            = (float _Complex)cexp (I * TWOPI * (ph - floor (ph)));
    }
  for (int attached = 0; attached < 2; attached++)
    {
      dp_carrier_nda_state_t *a
          = dp_carrier_nda_create (0.02, 0.707, 0.013, 8, 4, 2);
      dp_carrier_nda_state_t *b
          = dp_carrier_nda_create (0.02, 0.707, 0.013, 8, 4, 2);
      dp_tlm_t *t = dp_tlm_create (1u << 16);
      DP_REQUIRE (a != NULL && b != NULL && t != NULL);
      DP_REQUIRE (dp_carrier_nda_set_order (a, 3, 0.02) == DP_OK);
      DP_REQUIRE (dp_carrier_nda_set_order (b, 3, 0.02) == DP_OK);
      if (attached)
        DP_REQUIRE (dp_carrier_nda_set_telemetry (a, t, "car", 1) == DP_OK);
      dp_tlm_every_event (t);
      DP_CHECK (dp_carrier_nda_steps (a, x, N, got, N) == N);
      for (int i = 0; i < N; i++)
        {
          want[i] = dp_carrier_nda_wipeoff (b, x[i]);
          dp_carrier_nda_update (b, dp_boxcar_step (&b->arm, want[i]), 0.0);
        }
      DP_CHECK_MSG (memcmp (got, want, sizeof got) == 0,
                    "steps() at order 3 is wipeoff and update");
      DP_CHECK (a->sf.rate == b->sf.rate && b->sf.rate != 0.0);
      DP_CHECK (a->sf.integ == b->sf.integ);
      dp_carrier_nda_destroy (a);
      dp_carrier_nda_destroy (b);
      dp_tlm_destroy (t);
    }
  return 0;
}

/* 23d. The way back: the rate is held until lock, or for 5/bn updates (250
 * here), counted from the coast's end; then it moves. Nothing but a coast
 * starts it. Sabotage: no limit, no release at lock, or a hold that never
 * starts -> each red. */
static int
test_order_3_back (void)
{
  const float _Complex off = cexpf (I * (float)(TWOPI / 8.0)); /* R = 0 */
  for (int lock = 0; lock < 2; lock++)
    {
      dp_carrier_nda_state_t *c = composed (0.02);
      DP_REQUIRE (c != NULL);
      DP_REQUIRE (dp_carrier_nda_set_order (c, 3, 0.02) == DP_OK);
      DP_REQUIRE (dp_carrier_nda_set_norm_rate (c, 1e-9) == DP_OK);
      dp_carrier_nda_hold_here (c);
      const double r0 = c->sf.rate;
      dp_carrier_nda_set_coast (c, 1);
      dp_carrier_nda_hold (c);
      dp_carrier_nda_set_coast (c, 0);
      int held = 0, locked_at = -1;
      for (int u = 0; u < 400; u++)
        {
          const double was = c->sf.rate, f = c->sf.integ;
          dp_carrier_nda_update (c, lock ? 1.0f + 0.2f * I : off, 0.0);
          DP_CHECK (c->sf.integ != f + was); /* the error is always used */
          if (c->sf.rate != r0)
            break;
          held++;
          if (locked_at < 0 && dp_carrier_nda_get_locked (c))
            locked_at = held;
        }
      if (lock)
        DP_CHECK_MSG (locked_at == -1 && held == 31,
                      "the rate moves on the update that declares lock");
      else
        DP_CHECK_MSG (held == 250 && locked_at == -1,
                      "with no lock the rate is held for 5/bn updates");
      dp_carrier_nda_destroy (c);
    }
  return 0;
}

/* 23e. The blob: a split inside the held-rate stretch resumes bit for bit, and
 * a blob no loop could have written is refused. Sabotage: back_n out of the
 * blob -> the split red; each clause of the order's check dropped -> its
 * forged blob is taken, red. */
static int
test_order_3_blob (void)
{
  const float _Complex off  = cexpf (I * (float)(TWOPI / 8.0));
  dp_carrier_nda_state_t *a = composed (0.02), *b = composed (0.02);
  DP_REQUIRE (a != NULL && b != NULL);
  DP_REQUIRE (dp_carrier_nda_set_order (a, 3, 0.02) == DP_OK);
  DP_REQUIRE (dp_carrier_nda_set_rate_average (a, 20.0) == DP_OK);
  DP_REQUIRE (dp_carrier_nda_set_norm_rate (a, 1e-9) == DP_OK);
  dp_carrier_nda_hold_here (a);
  dp_carrier_nda_set_coast (a, 1);
  dp_carrier_nda_hold (a);
  dp_carrier_nda_set_coast (a, 0);
  for (int u = 0; u < 100; u++)
    dp_carrier_nda_update (a, off, 0.0);
  DP_REQUIRE (a->back_n == 101u);
  const size_t   sb   = dp_carrier_nda_state_bytes (a);
  unsigned char *blob = malloc (sb), *bad = malloc (sb);
  DP_REQUIRE (blob != NULL && bad != NULL);
  dp_carrier_nda_get_state (a, blob);
  DP_CHECK (dp_carrier_nda_set_state (b, blob) == DP_OK);
  for (int u = 0; u < 200; u++) /* past the 250th */
    {
      dp_carrier_nda_update (a, off, 0.0);
      dp_carrier_nda_update (b, off, 0.0);
    }
  DP_CHECK (a->back_n == 0u);
  DP_CHECK (memcmp (a, b, sizeof *a) == 0);

  const dp_carrier_nda_state_t was = *b;
  dp_carrier_nda_state_t       s;
  const size_t                 h = sizeof (dp_state_hdr_t);
  DP_REQUIRE (sb == h + sizeof s);
  for (int k = 0; k < 6; k++)
    {
      memcpy (&s, blob + h, sizeof s);
      switch (k)
        {
        case 0:
          s.order = 4;
          break;
        case 1:
          s.order  = 2; /* with a third-order filter still in it */
          s.back_n = 0u;
          break;
        case 2:
          s.coast = 1u; /* coasting and coming back */
          break;
        case 3:
          s.sf.kr *= 1.01; /* gains no bandwidth gives */
          break;
        case 4: /* a sound filter, at another bandwidth than the loop's */
          (void)dp_state_filter_configure (&s.sf, 0.01, 1.0);
          break;
        default: /* second order, clean, but coming back */
          memset (&s.sf, 0, sizeof s.sf);
          s.order = 2;
          break;
        }
      memcpy (bad, blob, sb);
      memcpy (bad + h, &s, sizeof s);
      DP_CHECK_MSG (dp_carrier_nda_set_state (b, bad) == DP_ERR_INVALID,
                    "a forged order-3 blob is refused");
      DP_CHECK (memcmp (b, &was, sizeof was) == 0);
    }
  free (blob);
  free (bad);
  dp_carrier_nda_destroy (a);
  dp_carrier_nda_destroy (b);
  return 0;
}

/* 23f. What ends or forgets a coast, one state each. Every break below was
 * green in the sections above (#4145's review). */
static int
test_order_3_edges (void)
{
  const float _Complex noise = 0.5f - 0.5f * I;
  dp_carrier_nda_state_t *c = composed (0.02), *b = composed (0.02);
  DP_REQUIRE (c != NULL && b != NULL);
  const size_t   sb   = dp_carrier_nda_state_bytes (c);
  unsigned char *blob = malloc (sb);
  DP_REQUIRE (blob != NULL);

  /* A coast with no hold_here() marks where it starts, and a second one in
   * the same dropout goes on along the first. Once the loop is back, the next
   * coast starts from where the loop then is. Sabotage: no mark of its own ->
   * the first pair red; a mark that never ages -> the last check red. */
  DP_REQUIRE (dp_carrier_nda_set_order (c, 3, 0.02) == DP_OK);
  DP_REQUIRE (dp_carrier_nda_set_rate_average (c, 50.0) == DP_OK);
  for (int u = 0; u < 200; u++)
    dp_carrier_nda_update (c, cexpf (I * 0.02f * (float)(1 + u % 7)), 0.0);
  DP_REQUIRE (c->held == 0u);
  const double f0 = c->sf.integ, r0 = c->sf.rate_avg;
  dp_carrier_nda_set_coast (c, 1);
  DP_CHECK (c->sf.integ == f0 && c->sf.rate == r0 && r0 != 0.0);
  for (int u = 0; u < 50; u++)
    dp_carrier_nda_hold (c);
  dp_carrier_nda_set_coast (c, 0);
  for (int u = 0; u < 100; u++) /* under the 250 a return has */
    dp_carrier_nda_update (c, noise, 0.0);
  DP_CHECK (fabs (c->sf.integ - (f0 + 150 * r0)) > 1e-6);
  dp_carrier_nda_get_state (c, blob); /* its mark is in the blob */
  DP_CHECK (dp_carrier_nda_set_state (b, blob) == DP_OK);
  dp_carrier_nda_set_coast (c, 1);
  dp_carrier_nda_set_coast (b, 1);
  DP_CHECK_MSG (fabs (c->sf.integ - (f0 + 150 * r0)) < 1e-12,
                "with no hold_here() a broken coast is one coast");
  DP_CHECK (memcmp (b, c, sizeof *b) == 0);
  dp_carrier_nda_set_coast (c, 0);
  for (int u = 0; u < 251; u++)
    dp_carrier_nda_update (c, noise, 0.0);
  DP_REQUIRE (c->back_n == 0u);
  const double f1 = c->sf.integ;
  dp_carrier_nda_set_coast (c, 1);
  DP_CHECK_MSG (c->sf.integ == f1, "a later dropout has a mark of its own");
  /* At order 2 that mark is nobody's: the loop coasts from where it is. */
  DP_CHECK (dp_carrier_nda_set_order (c, 2, 0.02) == DP_OK);
  DP_CHECK (c->held == 0u && c->coast == 1u);
  dp_carrier_nda_get_state (c, blob);
  DP_CHECK (dp_carrier_nda_set_state (b, blob) == DP_OK);
  /* Back to order 3 with that coast still in force: it marks there, so a
   * second coast in the same dropout goes on from it. Sabotage: no mark ->
   * the second one starts where the noise left the loop, red. */
  DP_CHECK (dp_carrier_nda_set_order (c, 3, 0.02) == DP_OK);
  DP_CHECK (c->held == 2u && c->coast == 1u);
  const double f2 = c->sf.integ;
  dp_carrier_nda_set_coast (c, 0);
  for (int u = 0; u < 100; u++)
    dp_carrier_nda_update (c, noise, 0.0);
  DP_CHECK (fabs (c->sf.integ - f2) > 1e-6);
  dp_carrier_nda_set_coast (c, 1);
  DP_CHECK (fabs (c->sf.integ - f2) < 1e-12);

  /* A new denominator ends a coast as set_coast (0) does. Sabotage: the
   * return not started -> the rate moves, red. */
  dp_carrier_nda_destroy (c);
  c = composed (0.02);
  DP_REQUIRE (c != NULL);
  DP_REQUIRE (dp_carrier_nda_set_order (c, 3, 0.02) == DP_OK);
  DP_REQUIRE (dp_carrier_nda_set_rate_average (c, 50.0) == DP_OK);
  DP_REQUIRE (dp_carrier_nda_set_norm_rate (c, 1e-9) == DP_OK);
  dp_carrier_nda_set_coast (c, 1);
  dp_carrier_nda_hold (c);
  DP_CHECK (dp_carrier_nda_set_denominator (c, 1.0, 0.0) == DP_OK);
  DP_CHECK (c->coast == 0u && c->back_n == 1u);
  const double held = c->sf.rate, w = c->sf.w_avg;
  dp_carrier_nda_update (c, noise, 0.0);
  DP_CHECK (c->sf.rate == held);
  /* A period with no update on the way back holds the rate's average too.
   * Sabotage: hold() taking the free step -> its weight falls, red. */
  dp_carrier_nda_hold (c);
  DP_CHECK (c->sf.rate == held && c->sf.w_avg == w);

  /* Each of these ends the way back, and leaves a blob a loop can have.
   * Sabotage: back_n kept by any of the three -> its line red. */
  const dp_carrier_nda_state_t back = *c;
  DP_REQUIRE (back.back_n == 2u);
  dp_carrier_nda_set_coast (c, 1);
  DP_CHECK (c->back_n == 0u);
  dp_carrier_nda_get_state (c, blob);
  DP_CHECK (dp_carrier_nda_set_state (b, blob) == DP_OK);
  *c = back;
  DP_CHECK (dp_carrier_nda_set_order (c, 2, 0.02) == DP_OK);
  DP_CHECK (c->back_n == 0u);
  dp_carrier_nda_get_state (c, blob);
  DP_CHECK (dp_carrier_nda_set_state (b, blob) == DP_OK);
  *c = back;
  dp_carrier_nda_reset (c);
  DP_CHECK (c->back_n == 0u);

  /* A filter at another period than the loop's one update is no loop's.
   * Sabotage: that clause dropped -> taken, red. */
  *c = back;
  dp_state_filter_init (&c->sf, 0.02, 2.0);
  DP_REQUIRE (dp_state_filter_state_ok (&c->sf));
  dp_carrier_nda_get_state (c, blob);
  DP_CHECK (dp_carrier_nda_set_state (b, blob) == DP_ERR_INVALID);
  /* Nor is a caller's order-2 loop with a third-order coast's mark. */
  dp_carrier_nda_destroy (c);
  c = composed (0.02);
  DP_REQUIRE (c != NULL);
  dp_carrier_nda_hold_here (c);
  dp_carrier_nda_get_state (c, blob);
  DP_CHECK (dp_carrier_nda_set_state (b, blob) == DP_OK);
  c->held = 2u;
  dp_carrier_nda_get_state (c, blob);
  DP_CHECK (dp_carrier_nda_set_state (b, blob) == DP_ERR_INVALID);
  c->held = 1u;

  /* A rate written is a new mark, at the present frequency. Sabotage: the
   * rate alone set -> the coast goes back to the old mark, red. */
  DP_REQUIRE (dp_carrier_nda_set_order (c, 3, 0.02) == DP_OK);
  dp_carrier_nda_hold_here (c);
  for (int u = 0; u < 20; u++)
    dp_carrier_nda_update (c, noise, 0.0);
  const dp_carrier_nda_state_t was = *c;
  DP_CHECK (was.sf.held_integ != was.sf.integ);
  DP_CHECK (dp_carrier_nda_set_norm_rate (c, 1e-9) == DP_OK);
  dp_carrier_nda_set_coast (c, 1);
  DP_CHECK (c->sf.integ == was.sf.integ && c->sf.rate == 1e-9 * 64.0 * 64.0);

  free (blob);
  dp_carrier_nda_destroy (b);
  dp_carrier_nda_destroy (c);
  return 0;
}

/* settle_time against the loop: a noise-free phase step of 0.2 / M rad on a
 * settled loop, and the last sample whose error is over 2 % of it. Both
 * orders, every M, arms of 1 to 16 samples; the 16's delay is past what the
 * filter's own model holds. Then an owner that sums each update itself, at a
 * period of 64. The step is not small enough for the discriminator to be
 * straight at M = 8, hence 1 %.
 *
 * Sabotage: the second-order filter's answer at order 3 -> red; the 2 pi of
 * the second-order gains dropped -> red; the arm's delay dropped -> red (the
 * 16-sample arm is 1.2 % off without it at order 2). */
static int
test_settle_time (void)
{
  enum
  {
    N = 6000
  };
  float _Complex *x = malloc (N * sizeof *x), *y = malloc (N * sizeof *y);
  DP_REQUIRE (x != NULL && y != NULL);
  for (int ord = 2; ord <= 3; ord++)
    for (int m = 2; m <= 8; m *= 2)
      for (size_t arm = 1; arm <= 16; arm *= 4)
        {
          dp_carrier_nda_state_t *c
              = dp_carrier_nda_create (0.002, 0.707, 0.0, 4 * arm, 4, m);
          DP_REQUIRE (c != NULL);
          DP_REQUIRE (dp_carrier_nda_set_order (c, ord, 0.002) == DP_OK);
          for (size_t i = 0; i < N; i++)
            x[i] = 1.0f;
          (void)dp_carrier_nda_steps (c, x, N, y, N);
          const double th = 0.2 / m;
          for (size_t i = 0; i < N; i++)
            x[i] = cexpf (I * (float)th);
          (void)dp_carrier_nda_steps (c, x, N, y, N);
          size_t took = 0;
          for (size_t i = 0; i < N; i++)
            if (fabs (cargf (y[i])) > 0.02 * th)
              took = i + 1;
          const double said = dp_carrier_nda_get_settle_time (c);
          DP_CHECK_NEAR (said / (double)took, 1.0, 0.01);
          dp_carrier_nda_destroy (c);
        }

  /* An owner's update: the mean of 64 de-rotated samples. */
  for (int ord = 2; ord <= 3; ord++)
    {
      dp_carrier_nda_state_t *c
          = dp_carrier_nda_create (0.02, 0.707, 0.0, 8, 1, 2);
      DP_REQUIRE (c != NULL);
      DP_REQUIRE (dp_carrier_nda_set_update_period (c, 64.0) == DP_OK);
      DP_REQUIRE (dp_carrier_nda_set_order (c, ord, 0.02) == DP_OK);
      const float _Complex in = cexpf (I * 0.1f);
      size_t took             = 0;
      for (size_t u = 0; u < 1000; u++)
        {
          float _Complex sum = 0.0f;
          for (size_t k = 0; k < 64; k++)
            {
              const float _Complex d = dp_carrier_nda_wipeoff (c, in);
              sum += d / 64.0f;
              if (fabs (cargf (d)) > 0.02 * 0.1)
                took = 64 * u + k + 1;
            }
          dp_carrier_nda_update (c, sum, 0.0);
        }
      const double said = dp_carrier_nda_get_settle_time (c);
      DP_CHECK_NEAR (said / (double)took, 1.0, 0.02);
      DP_CHECK (said == dp_carrier_nda_settle_time (c, 0.5));
      DP_REQUIRE (dp_carrier_nda_set_bn (c, 0.0) == DP_OK);
      DP_CHECK (isinf (dp_carrier_nda_get_settle_time (c)));
      dp_carrier_nda_destroy (c);
    }
  free (x);
  free (y);
  return 0;
}

/* The steepest rate a second-order loop rests on: started at rest on a ramp
 * just under it the phase error stays put, and on one just over it the loop
 * slips. Every M, and the same answer with an update period set.
 *
 * Sabotage: the 1/m dropped, or 2 pi of the gain -> red; order 3 answered as
 * order 2 -> red; the update period not divided out -> red. */
static int
test_max_norm_rate (void)
{
  enum
  {
    N = 20000
  };
  float _Complex *x = malloc (N * sizeof *x), *y = malloc (N * sizeof *y);
  DP_REQUIRE (x != NULL && y != NULL);
  for (int m = 2; m <= 8; m *= 2)
    for (int over = 0; over < 2; over++)
      {
        dp_carrier_nda_state_t *c
            = dp_carrier_nda_create (0.02, 0.707, 0.0, 1, 1, m);
        DP_REQUIRE (c != NULL);
        const double share = over ? 1.05 : 0.95;
        const double rate  = share / DP_CARRIER_NDA_HOLD_SHARE
                             * dp_carrier_nda_max_norm_rate (c, 1.0);
        const double at    = asin (fmin (share, 1.0)) / m;
        for (int i = 0; i < N; i++)
          {
            const double cyc = 0.5 * rate * (double)i * (double)i;
            x[i] = cexpf (I * (float)(at + 2.0 * M_PI * (cyc - floor (cyc))));
          }
        (void)dp_carrier_nda_steps (c, x, N, y, N);
        double most = 0.0;
        for (int i = 0; i < N; i++)
          most = fmax (most, fabs (cargf (y[i])));
        if (over)
          DP_CHECK (most > M_PI / m);
        else
          DP_CHECK (most < 0.5 * M_PI / m);
        /* Where it rests is what rest_phase() says, and past the last such
           angle there is none. A shallower detector is the same as a steeper
           rate. */
        const double rest = dp_carrier_nda_rest_phase (c, -rate, 1.0);
        if (over)
          DP_CHECK (isnan (rest));
        else
          {
            DP_CHECK_NEAR (rest, at, 1e-9);
            DP_CHECK_NEAR (fabs (cargf (y[N - 1])), rest, 0.02);
          }
        DP_CHECK_NEAR (dp_carrier_nda_rest_phase (c, 0.4 * rate, 0.5),
                       dp_carrier_nda_rest_phase (c, 0.8 * rate, 1.0), 1e-12);
        DP_CHECK_NEAR (dp_carrier_nda_max_norm_rate (c, 0.5)
                           / dp_carrier_nda_max_norm_rate (c, 1.0),
                       0.5, 1e-12);
        const double one = dp_carrier_nda_max_norm_rate (c, 1.0);
        DP_REQUIRE (dp_carrier_nda_set_update_period (c, 64.0) == DP_OK);
        DP_CHECK_NEAR (dp_carrier_nda_max_norm_rate (c, 1.0) * 64.0 * 64.0
                           / one,
                       1.0, 1e-12);
        DP_REQUIRE (dp_carrier_nda_set_order (c, 3, 0.02) == DP_OK);
        DP_CHECK (isinf (dp_carrier_nda_max_norm_rate (c, 1.0)));
        DP_CHECK (dp_carrier_nda_rest_phase (c, rate, 1.0) == 0.0);
        dp_carrier_nda_destroy (c);
      }
  free (x);
  free (y);

  /* The start's budget: each error alone at its limit is all of it, they add,
     and the sign does not count. That a start inside it pulls in and one at
     both limits may not is carrier_nda_fade.c --check's. */
  const double bn = 0.01, r = DP_CARRIER_NDA_START_RATE * bn * bn,
               f = DP_CARRIER_NDA_START_FREQ * bn;
  DP_CHECK_NEAR (dp_carrier_nda_start_share (bn, r, 0.0), 1.0, 1e-12);
  DP_CHECK_NEAR (dp_carrier_nda_start_share (bn, 0.0, -f), 1.0, 1e-12);
  DP_CHECK_NEAR (dp_carrier_nda_start_share (bn, -r, f), 2.0, 1e-12);
  DP_CHECK_NEAR (dp_carrier_nda_start_share (0.5 * bn, r, f), 6.0, 1e-12);
  return 0;
}

/* 23g. The rate probes, cycles a sample squared: `.freq_rate` is the rate in
 * use, `.freq_rate_held` the average a mark takes. Sabotage: the second not
 * divided by the period squared, or reading the rate in use -> red. */
static int
test_order_3_probes (void)
{
  dp_carrier_nda_state_t *c = composed (0.02);
  dp_tlm_t               *t = dp_tlm_create (1u << 12);
  DP_REQUIRE (c != NULL && t != NULL);
  DP_REQUIRE (dp_carrier_nda_set_order (c, 3, 0.02) == DP_OK);
  DP_REQUIRE (dp_carrier_nda_set_rate_average (c, 50.0) == DP_OK);
  DP_REQUIRE (dp_carrier_nda_set_telemetry (c, t, "car", 1) == DP_OK);
  dp_tlm_every_event (t);
  for (int u = 0; u < 40; u++)
    dp_carrier_nda_update (c, cexpf (I * 0.02f * (float)(1 + u % 7)), 0.0);
  DP_REQUIRE (c->sf.rate != c->sf.rate_avg && c->sf.rate_avg != 0.0);
  dp_carrier_nda_tlm_flush (c);
  dp_tlm_rec_t rec[256];
  size_t       n;
  double       now = NAN, held = NAN;
  while ((n = dp_tlm_read (t, 256, rec, 256)) > 0)
    for (size_t i = 0; i < n; i++)
      {
        if ((int)rec[i].probe == c->tlm.id_rate)
          now = rec[i].value;
        if ((int)rec[i].probe == c->tlm.id_rate_held)
          held = rec[i].value;
      }
  DP_CHECK (now == (float)dp_carrier_nda_get_norm_rate (c));
  DP_CHECK (held == (float)(c->sf.rate_avg / (64.0 * 64.0)));
  dp_carrier_nda_destroy (c);
  dp_tlm_destroy (t);
  return 0;
}

DP_TLM_PLACE_OPS (dp_carrier_nda, dp_carrier_nda_state_t)

/* A record is on the sample whose update it reports, at both orders, however
 * the input is cut. Sabotage: rows->at[] left at 0, or no
 * dp_tlm_event_take() -> red. */
static int
test_record_places (void)
{
  enum
  {
    N = 1000
  };
  static float _Complex x[N];
  uint32_t st = 4164u;
  for (int i = 0; i < N; i++)
    x[i] = (float _Complex)cexp (I * TWOPI * 0.003 * i)
           + 0.1f * dp_cgauss (&st);
  for (int order = 2; order <= 3; order++)
    {
      dp_carrier_nda_state_t *c
          = dp_carrier_nda_create (0.02, 0.707, 0.0, 8, 4, 2);
      DP_REQUIRE (c != NULL);
      if (order == 3)
        DP_CHECK (dp_carrier_nda_set_order (c, 3, 0.02) == DP_OK);
      DP_TLM_PLACE_CHECK (dp_carrier_nda, c, x, N);
      dp_carrier_nda_destroy (c);
    }
  return 0;
}

int
main (void)
{

  /* ---------------------------------------------------------------- *
   * 1. Lifecycle, param validation, init==create parity              *
   * ---------------------------------------------------------------- */
  {
    dp_carrier_nda_state_t *c
        = dp_carrier_nda_create (0.01, 0.707, 0.01, 8, 4, 4);
    DP_CHECK (c != NULL);
    if (!c)
      return 1;
    DP_CHECK (c->lf.kp > 0.0 && c->lf.ki > 0.0);
    DP_CHECK (fabs (dp_carrier_nda_get_norm_freq (c) - 0.01) < 1e-12);
    DP_CHECK (dp_carrier_nda_get_m (c) == 4);
    DP_CHECK (dp_carrier_nda_get_n (c) == 4);
    DP_CHECK (dp_carrier_nda_get_sps (c) == 8);
    DP_CHECK (c->arm_len == 2); /* sps/n = 8/4 */

    dp_carrier_nda_state_t v;
    dp_carrier_nda_init (&v, 0.01, 0.707, 0.01, 8, 4, 4);
    DP_CHECK (v.lf.kp == c->lf.kp && v.lf.ki == c->lf.ki);
    DP_CHECK (v.nco.phase_inc == c->nco.phase_inc);
    DP_CHECK (v.arm_len == c->arm_len && v.m == c->m);
    dp_carrier_nda_destroy (c);

    /* M in {2,4,8}; sps % n == 0; n > 0; sps > 0 */
    /* The ACCEPTING cases hand back a state, so the test that proves
       they are accepted also has to release it; only the rejecting
       ones below have nothing to free. */
    dp_carrier_nda_state_t *ok;
    ok = dp_carrier_nda_create (0.01, 0.707, 0.0, 8, 4, 2);
    DP_CHECK (ok != NULL);
    dp_carrier_nda_destroy (ok);
    ok = dp_carrier_nda_create (0.01, 0.707, 0.0, 8, 4, 8);
    DP_CHECK (ok != NULL);
    dp_carrier_nda_destroy (ok);
    DP_CHECK (dp_carrier_nda_create (0.01, 0.707, 0.0, 8, 4, 3) == NULL);
    DP_CHECK (dp_carrier_nda_create (0.01, 0.707, 0.0, 8, 3, 4)
              == NULL); /* 8%3 */
    DP_CHECK (dp_carrier_nda_create (0.01, 0.707, 0.0, 8, 0, 4) == NULL);
    DP_CHECK (dp_carrier_nda_create (0.01, 0.707, 0.0, 0, 4, 4) == NULL);
  }

  /* ---------------------------------------------------------------- *
   * 2. Arm moving-average: one output per input sample (no rate       *
   *    change), and the running window holds a boxcar sum of the last  *
   *    arm_len samples.                                                *
   * ---------------------------------------------------------------- */
  {
    int                     sps = 8, n = 4; /* arm_len = sps/n = 2 */
    dp_carrier_nda_state_t *c
        = dp_carrier_nda_create (0.01, 0.707, 0.0, sps, n, 4);
    int outs = 0;
    for (int i = 0; i < sps; i++) /* ramp 1..8 through the boxcar */
      {
        double pe, lk;
        if (dp_carrier_nda_arm_step (c, (float)(i + 1) + 0.0f * I, &pe, &lk))
          outs++;
      }
    DP_CHECK (outs == sps); /* one output per input sample (no decimation) */
    /* boxcar window = last arm_len=2 samples: 7 + 8 = 15 (running sum) */
    DP_CHECK (fabs (crealf (c->arm.acc) - 15.0f) < 1e-4);
    DP_CHECK (fabs (cimagf (c->arm.acc)) < 1e-6);
    dp_carrier_nda_destroy (c);

    /* arm_len > DP_BOXCAR_MAX_LEN is rejected (fixed in-struct ring) */
    DP_CHECK (dp_carrier_nda_create (0.01, 0.707, 0.0, 128, 1, 4) == NULL);
    dp_carrier_nda_state_t *cmax
        = dp_carrier_nda_create (0.01, 0.707, 0.0, DP_BOXCAR_MAX_LEN, 1, 4);
    DP_CHECK (cmax != NULL); /* arm_len == DP_BOXCAR_MAX_LEN is allowed */
    dp_carrier_nda_destroy (cmax);
  }

  /* ---------------------------------------------------------------- *
   * 3. The M-th-power discriminator characteristic                   *
   * ---------------------------------------------------------------- */
  {
    for (int mi = 0; mi < 3; mi++)
      {
        int    m   = (mi == 0) ? 2 : (mi == 1) ? 4 : 8;
        double seg = TWOPI / m;
        double pe0, lk0;
        dp_carrier_nda_disc (1.0f + 0.0f * I, m, &pe0, &lk0);
        DP_CHECK (fabs (pe0) < 1e-9); /* e(0) = 0          */
        DP_CHECK (lk0 > 0.0);         /* lock peaks at 0   */
        /* constant-gain property: phase_error slope at 0 is ~2 for all M */
        double h = 1e-3 / m, peh, pemh, lk;
        dp_carrier_nda_disc ((float _Complex)cexp (I * h), m, &peh, &lk);
        dp_carrier_nda_disc ((float _Complex)cexp (-I * h), m, &pemh, &lk);
        double slope = (peh - pemh) / (2.0 * h);
        DP_CHECK (fabs (slope - 2.0) < 2e-2);
        /* sawtooth period 2pi/M: e(phi) == e(phi + 2pi/M) */
        double pa, pb;
        dp_carrier_nda_disc ((float _Complex)cexp (I * 0.05), m, &pa, &lk);
        dp_carrier_nda_disc ((float _Complex)cexp (I * (0.05 + seg)), m, &pb,
                             &lk);
        DP_CHECK (fabs (pa - pb) < 1e-6);
      }
  }

  /* ---------------------------------------------------------------- *
   * 4. Cold-start pull-in on an UNMODULATED carrier (no data)        *
   * ---------------------------------------------------------------- */
  {
    size_t          N    = 40000;
    float _Complex *rx   = malloc (N * sizeof (*rx));
    double          f0   = 0.001;
    int             ms[] = { 2, 4, 8 };
    for (int mi = 0; mi < 3; mi++)
      {
        uint32_t ns = 5u;
        for (size_t k = 0; k < N; k++)
          {
            /* Sequenced: two draws in one expression are indeterminately
               sequenced, and gcc takes the imaginary operand first while
               clang takes the real one. gcc's order is pinned. */
            float n_im = 0.05f * (float)dp_gauss (&ns);
            float n_re = 0.05f * (float)dp_gauss (&ns);
            rx[k] = (float _Complex)cexp (I * TWOPI * f0 * (double)k) + n_re
                    + n_im * I;
          }
        dp_carrier_nda_state_t *c
            = dp_carrier_nda_create (0.01, 0.707, 0.0, 8, 4, ms[mi]);
        double f, lk;
        run (c, rx, N, &f, &lk);
        DP_CHECK (fabs (f - f0) < 5e-4); /* acquired the bare carrier */
        DP_CHECK (lk > 0.3);             /* locked (normalised: ~1)   */
        dp_carrier_nda_destroy (c);
      }
    free (rx);
  }

  /* ---------------------------------------------------------------- *
   * 5. Cold-start on MODULATED data with NO symbol timing            *
   * ---------------------------------------------------------------- */
  {
    int             sps  = 8;
    size_t          nsym = 6000, N = nsym * (size_t)sps;
    float _Complex *rx   = malloc (N * sizeof (*rx));
    double          f0   = 0.001;
    int             ms[] = { 2, 4, 8 };
    for (int mi = 0; mi < 3; mi++)
      {
        int      m  = ms[mi];
        uint32_t ds = 99u, ns = 7u;
        for (size_t s = 0; s < nsym; s++)
          {
            float _Complex a = dp_mpsk_constellation (
                (int)(dp_xs32 (&ds) % (uint32_t)m), m);
            for (int i = 0; i < sps; i++)
              {
                size_t k    = s * (size_t)sps + (size_t)i;
                float  n_im = 0.1f * (float)dp_gauss (&ns); /* gcc's order */
                float  n_re = 0.1f * (float)dp_gauss (&ns);
                rx[k] = a * (float _Complex)cexp (I * TWOPI * f0 * (double)k)
                        + n_re + n_im * I;
              }
          }
        dp_carrier_nda_state_t *c
            = dp_carrier_nda_create (0.01, 0.707, 0.0, sps, 4, m);
        double f, lk;
        run (c, rx, N, &f, &lk);
        DP_CHECK (fabs (f - f0) < 5e-4); /* locked despite NO timing  */
        DP_CHECK (lk > 0.3);
        dp_carrier_nda_destroy (c);
      }
    free (rx);
  }

  /* ---------------------------------------------------------------- *
   * 6. Reset reproducibility                                         *
   * ---------------------------------------------------------------- */
  {
    size_t          N  = 8000;
    float _Complex *rx = malloc (N * sizeof (*rx));
    uint32_t        ns = 3u;
    for (size_t k = 0; k < N; k++)
      {
        float n_im = 0.05f * (float)dp_gauss (&ns); /* gcc's order */
        float n_re = 0.05f * (float)dp_gauss (&ns);
        rx[k] = (float _Complex)cexp (I * TWOPI * 0.0012 * (double)k) + n_re
                + n_im * I;
      }
    dp_carrier_nda_state_t *c
        = dp_carrier_nda_create (0.01, 0.707, 0.0, 8, 4, 4);
    double f1, lk1, f2, lk2;
    run (c, rx, N, &f1, &lk1);
    dp_carrier_nda_reset (c);
    run (c, rx, N, &f2, &lk2);
    DP_CHECK (f1 == f2 && lk1 == lk2);
    dp_carrier_nda_destroy (c);
    free (rx);
  }

  /* serializable state — whole-struct snapshot resumes the loop bit-for-bit.
   */
  {
    enum
    {
      L   = 600,
      CUT = 251,
      CAP = 600
    };
    float _Complex *rx   = malloc (L * sizeof (float _Complex));
    float _Complex *outA = malloc (CAP * sizeof (float _Complex));
    float _Complex *outB = malloc (CAP * sizeof (float _Complex));
    for (size_t i = 0; i < L; i++)
      rx[i] = cosf (0.02f * (float)i) + I * sinf (0.02f * (float)i);

    dp_carrier_nda_state_t *a
        = dp_carrier_nda_create (0.01, 0.707, 0.0, 4, 2, 4);
    size_t nA = dp_carrier_nda_steps (a, rx, L, outA, CAP);
    dp_carrier_nda_destroy (a);

    dp_carrier_nda_state_t *r1
        = dp_carrier_nda_create (0.01, 0.707, 0.0, 4, 2, 4);
    size_t nB   = dp_carrier_nda_steps (r1, rx, CUT, outB, CAP);
    size_t sb   = dp_carrier_nda_state_bytes (r1);
    void  *blob = malloc (sb);
    dp_carrier_nda_get_state (r1, blob);
    dp_carrier_nda_destroy (r1);

    dp_carrier_nda_state_t *r2
        = dp_carrier_nda_create (0.01, 0.707, 0.0, 4, 2, 4);
    DP_CHECK (dp_carrier_nda_set_state (r2, blob) == DP_OK);
    ((char *)blob)[0] ^= (char)0xFF;
    DP_CHECK (dp_carrier_nda_set_state (r2, blob) == DP_ERR_INVALID);
    ((char *)blob)[0] ^= (char)0xFF;
    nB += dp_carrier_nda_steps (r2, rx + CUT, L - CUT, outB + nB, CAP - nB);
    dp_carrier_nda_destroy (r2);
    free (blob);

    DP_CHECK (nA == nB);
    for (size_t i = 0; i < nA && i < nB; i++)
      DP_CHECK (crealf (outA[i]) == crealf (outB[i])
                && cimagf (outA[i]) == cimagf (outB[i]));
    free (rx);
    free (outA);
    free (outB);
  }

  /* ---------------------------------------------------------------- *
   * 7. Bn is n-invariant: at a fixed bn the closed-loop settling time *
   *    is ~independent of n (arm dumps/symbol). Before the fix bn was  *
   *    applied per arm-dump, so the real-time loop bandwidth — and     *
   *    settling — scaled ~n x. Noiseless carrier → deterministic.      *
   * ---------------------------------------------------------------- */
  {
    size_t          N  = 40000;
    float _Complex *rx = malloc (N * sizeof (*rx));
    double          f0 = 0.0015;
    for (size_t k = 0; k < N; k++)
      rx[k] = (float _Complex)cexp (I * TWOPI * f0 * (double)k);
    size_t s1 = settle_idx (1, 0.005, f0, rx, N);
    size_t s2 = settle_idx (2, 0.005, f0, rx, N);
    size_t s4 = settle_idx (4, 0.005, f0, rx, N);
    DP_CHECK (s1 < N && s2 < N && s4 < N); /* all settle */
    double smin
        = (double)(s1 < s2 ? (s1 < s4 ? s1 : s4) : (s2 < s4 ? s2 : s4));
    double smax
        = (double)(s1 > s2 ? (s1 > s4 ? s1 : s4) : (s2 > s4 ? s2 : s4));
    /* n-invariant: settling within ~2x across n (would be ~4x apart with
     * the old per-dump bn). */
    DP_CHECK ((smax + 50.0) / (smin + 50.0) < 2.5);
    free (rx);
  }

  /* ---------------------------------------------------------------- *
   * 8. set_bn reconfigures the loop filter.                           *
   * ---------------------------------------------------------------- */
  {
    dp_carrier_nda_state_t *c
        = dp_carrier_nda_create (0.01, 0.707, 0.0, 8, 4, 4);
    double kp0 = c->lf.kp;
    dp_carrier_nda_set_bn (c, 0.02);
    DP_CHECK (dp_carrier_nda_get_bn (c) == 0.02);
    DP_CHECK (c->lf.kp != kp0);
    dp_carrier_nda_destroy (c);
  }

  /* ---------------------------------------------------------------- *
   * 9. Amplitude invariance, at ANY scale and at every M.             *
   *                                                                    *
   *    There is no AGC in this loop; dp_carrier_nda_disc divides out its   *
   *    own |z|^M, so input scale must not reach the loop at all. This   *
   *    is a range gate as much as a gain gate: forming |z|^M explicitly *
   *    (which the pre-gh-657 form did, because an arm AGC pinned |z|=1  *
   *    and hid it) dies at BOTH ends in float — M=8 returned exactly 0  *
   *    below |z|=0.032, where the eps guard on |z|^8 trips, and NaN     *
   *    above |z|=1e4, where |z|^8 passes FLT_MAX. The scales below      *
   *    straddle both, so this fails if the divide is ever un-hoisted.   *
   * ---------------------------------------------------------------- */
  {
    /* Discriminator level first: exact, and it localises a failure to the
     * detector rather than to the loop wrapped around it. */
    const int    ms[] = { 2, 4, 8 };
    const double th   = 0.11; /* off lock, so pe and lock are both nonzero */
    for (int mi = 0; mi < 3; mi++)
      {
        double ref_pe, ref_lk;
        float _Complex z1 = (float)cos (th) + (float)sin (th) * I;
        dp_carrier_nda_disc (z1, ms[mi], &ref_pe, &ref_lk);
        DP_CHECK (fabs (ref_pe) > 0.1 && fabs (ref_lk) > 0.1);
        const double amps[] = { 1e-5, 1e-3, 3.2e-2, 1.0, 1e3, 1e5, 1e8 };
        for (size_t ai = 0; ai < sizeof amps / sizeof *amps; ai++)
          {
            double A = amps[ai];
            float _Complex z
                = (float)(A * cos (th)) + (float)(A * sin (th)) * I;
            double pe, lk;
            dp_carrier_nda_disc (z, ms[mi], &pe, &lk);
            DP_CHECK (fabs (pe - ref_pe) <= 1e-5 * fabs (ref_pe));
            DP_CHECK (fabs (lk - ref_lk) <= 1e-5 * fabs (ref_lk));
          }
        /* Degenerate input yields zero, never a NaN into the loop filter. */
        double pe0, lk0;
        dp_carrier_nda_disc (0.0f + 0.0f * I, ms[mi], &pe0, &lk0);
        DP_CHECK (pe0 == 0.0 && lk0 == 0.0);
      }
  }
  {
    size_t          N  = 40000;
    float _Complex *rx = malloc (N * sizeof (*rx));
    double          f0 = 0.001;
    uint32_t        ns = 23u;
    for (size_t k = 0; k < N; k++)
      {
        float n_im = 0.05f * (float)dp_gauss (&ns); /* gcc's order */
        float n_re = 0.05f * (float)dp_gauss (&ns);
        rx[k]      = (float _Complex)cexp (I * TWOPI * f0 * (double)k) + n_re
                     + n_im * I;
      }
    /* The DISCRIMINATOR's own invariance, which is the claim the loop test
     * below only exercises indirectly. The header states both outputs are
     * "invariant to input scale over the whole float range: measured
     * identical to 1e-6 relative from an amplitude of 1e-5 to 1e15, at
     * every M" -- twenty decades, where the loop sweep below covers eight
     * and reads a converged frequency rather than the detector. The header
     * said 5e-7 until this test measured it: the true worst case is 6.5e-7,
     * at M = 8 and a scale of 1e15, which is ~5 float eps and exactly the
     * rounding floor a float detector has. Substance unchanged, tolerance
     * corrected to what holds.
     *
     * This is the claim that retired the arm AGC, so it is worth pinning as
     * stated. It is also the regression test for the hoisted divide: forming
     * |z|^M at the END overflows float in both directions at M = 8, which
     * returned exactly zero below |z| = 0.032 and NaN above |z| = 1e5 --
     * both inside the range asserted here, and both unreachable while an AGC
     * upstream manufactured |z| ~ 1. */
    {
      const double sc[] = { 1e-5, 1e-2, 1.0, 1e2, 1e8, 1e15 };
      const int    ms[] = { 2, 4, 8 };
      for (size_t mi = 0; mi < sizeof ms / sizeof *ms; mi++)
        {
          /* An off-axis phase, so both outputs are non-trivial and a
             relative comparison means something. */
          float _Complex z0 = (float)cos (0.3) + (float)sin (0.3) * I;
          double pe0, lk0;
          dp_carrier_nda_disc (z0, ms[mi], &pe0, &lk0);
          DP_CHECK (fabs (pe0) > 1e-3 && fabs (lk0) > 1e-3);
          for (size_t si = 0; si < sizeof sc / sizeof *sc; si++)
            {
              double pe, lk;
              dp_carrier_nda_disc ((float _Complex) ((float)sc[si]) * z0,
                                   ms[mi], &pe, &lk);
              DP_CHECK (isfinite (pe) && isfinite (lk));
              DP_CHECK (fabs (pe - pe0) <= 1e-6 * fabs (pe0));
              DP_CHECK (fabs (lk - lk0) <= 1e-6 * fabs (lk0));
            }
        }
    }

    /* 1e-4 .. 1e4 — eight decades, centred on the unit scale the retired
     * AGC used to be the only way to reach. */
    double scales[] = { 1e-4, 1e-2, 1.0, 1e2, 1e4 };
    enum
    {
      NS = sizeof scales / sizeof *scales
    };
    float _Complex *rs = malloc (N * sizeof (*rs));
    for (int m = 4; m <= 8; m += 4) /* QPSK and the 8PSK worst case */
      {
        double fs[NS];
        for (int si = 0; si < NS; si++)
          {
            for (size_t k = 0; k < N; k++)
              rs[k] = (float)scales[si] * rx[k];
            dp_carrier_nda_state_t *c
                = dp_carrier_nda_create (0.01, 0.707, 0.0, 8, 4, m);
            double f, lk;
            run (c, rs, N, &f, &lk);
            DP_CHECK (fabs (f - f0) < 5e-4); /* converges at any scale */
            DP_CHECK (lk > 0.3);             /* lock metric level-invariant */
            fs[si] = f;
            dp_carrier_nda_destroy (c);
          }
        for (int si = 0; si < NS; si++)
          DP_CHECK (fabs (fs[si] - fs[NS / 2]) < 1e-4); /* same carrier */
      }
    free (rs);
    free (rx);
  }

  /* telemetry attach — seven sample-rate probes; blobs stay
   * attachment-independent (the attachment is zeroed in the bytes). */
  {
    enum
    {
      N = 1024
    };
    float _Complex rx[N], out[N];
    dp_tlm_rec_t recs[8192];
    for (int i = 0; i < N; i++)
      rx[i] = (float _Complex)cexp (I * TWOPI * 0.005 * (double)i);
    dp_tlm_t               *tlm = dp_tlm_create (1 << 13);
    dp_carrier_nda_state_t *c
        = dp_carrier_nda_create (0.01, 0.707, 0.0, 8, 4, 4);
    DP_CHECK (tlm != NULL && c != NULL);
    DP_CHECK (dp_carrier_nda_set_telemetry (c, tlm, "car", 1) == DP_OK);
    dp_tlm_every_event (tlm);
    DP_CHECK (dp_tlm_probe_id (tlm, "car.lock") == c->tlm.id_lock);
    DP_CHECK (dp_tlm_probe_id (tlm, "car.e") == c->tlm.id_e);
    DP_CHECK (dp_tlm_probe_id (tlm, "car.freq") == c->tlm.id_freq);
    DP_CHECK (dp_tlm_probe_id (tlm, "car.locked") == c->tlm.id_locked);
    DP_CHECK (dp_tlm_probe_id (tlm, "car.nco") == c->tlm.id_nco);
    DP_CHECK (dp_tlm_probe_id (tlm, "car.freq_rate") == c->tlm.id_rate);
    DP_CHECK (dp_tlm_probe_id (tlm, "car.freq_rate_held")
              == c->tlm.id_rate_held);
    DP_CHECK (dp_tlm_probe_count (tlm) == 7);

    size_t k = dp_carrier_nda_steps (c, rx, N, out, N);
    DP_CHECK (k == N);
    size_t n_rec = dp_tlm_read (tlm, 8192, recs, 8192);
    DP_REQUIRE (n_rec == 7 * N); /* seven per sample, nothing else */
    /* Per-sample emit order is lock, e, freq, locked, nco, rate, rate_held.
     * This loop is second order, so the last two are 0. Before them is the
     * full command (centre + integ + kp*e: the proportional term makes it
     * differ from .freq, which is the integrator alone), then the lockdet
     * decision, then the tracked carrier. */
    DP_CHECK (recs[n_rec - 1].probe == (uint16_t)c->tlm.id_rate_held
              && recs[n_rec - 1].value == 0.0f);
    DP_CHECK (recs[n_rec - 2].probe == (uint16_t)c->tlm.id_rate
              && recs[n_rec - 2].value == 0.0f);
    n_rec -= 2;
    DP_CHECK (recs[n_rec - 1].probe == (uint16_t)c->tlm.id_nco);
    DP_CHECK (recs[n_rec - 1].value == (float)(c->nco.norm_freq + c->ctl_cyc));
    DP_CHECK (recs[n_rec - 1].value != recs[n_rec - 3].value);
    DP_CHECK (recs[n_rec - 2].probe == (uint16_t)c->tlm.id_locked);
    DP_CHECK (recs[n_rec - 2].value == (float)c->lockdet.locked);
    DP_CHECK (recs[n_rec - 3].value
              == (float)(c->nco.norm_freq + c->lf.integ));

    /* Blobs zero the attachment (deterministic) and set_state into an
     * attached instance preserves that instance's live attachment. */
    size_t sb = dp_carrier_nda_state_bytes (c);
    void  *b1 = malloc (sb), *b2 = malloc (sb);
    dp_carrier_nda_get_state (c, b1);
    dp_carrier_nda_state_t *d
        = dp_carrier_nda_create (0.01, 0.707, 0.0, 8, 4, 4);
    DP_CHECK (d != NULL);
    DP_CHECK (dp_carrier_nda_set_telemetry (d, tlm, "car2", 4) == DP_OK);
    dp_tlm_every_event (tlm);
    DP_CHECK (dp_carrier_nda_set_state (d, b1) == DP_OK);
    DP_CHECK (d->tlm.ctx == tlm);
    DP_CHECK (d->tlm.id_e == dp_tlm_probe_id (tlm, "car2.e"));
    dp_carrier_nda_get_state (d, b2);
    DP_CHECK (memcmp (b1, b2, sb) == 0); /* attachment-independent bytes */
    free (b1);
    free (b2);
    dp_carrier_nda_destroy (d);

    DP_CHECK (dp_carrier_nda_set_telemetry (c, NULL, "car", 1) == DP_OK);
    DP_CHECK (c->tlm.ctx == NULL);
    (void)dp_carrier_nda_steps (c, rx, N, out, N);
    DP_CHECK (dp_tlm_read (tlm, 8192, recs, 8192) == 0);

    /* A full probe table fails the attach whole. */
    char pname[DP_TLM_NAME_MAX];
    for (size_t i = 0; dp_tlm_probe_count (tlm) < DP_TLM_MAX_PROBES; i++)
      {
        (void)snprintf (pname, sizeof (pname), "fill%zu", i);
        (void)dp_tlm_probe (tlm, pname, 1);
      }
    DP_CHECK (dp_carrier_nda_set_telemetry (c, tlm, "nope", 1)
              == DP_ERR_INVALID);
    DP_CHECK (c->tlm.ctx == NULL);
    dp_carrier_nda_destroy (c);
    dp_tlm_destroy (tlm);
  }

  /* ---------------------------------------------------------------- *
   * 14. The lock signal is BOUNDED in +-1, at every M and every input. *
   *                                                                    *
   *    Half of the argument that made this statistic a detector you    *
   *    can put a number on. The header's case for limiting is two      *
   *    properties: bounded, and M-independent under H0. The second is  *
   *    measured (carrier_nda_lock asserts mean 0 / var 1/2 at every    *
   *    M); the first was asserted in prose and by nothing else.        *
   *                                                                    *
   *    It is not implied by the H0 law. A statistic can have the right *
   *    variance and still excurse: the RAW form Re(z^M) has exactly    *
   *    this shape and, at M = 8 on Gaussian noise, an sd of 137 per    *
   *    look against a value of 1.0 at lock. Bounding is what the       *
   *    limiter buys, so it is what a regression would take away.       *
   *                                                                    *
   *    Swept over phase AND over the scales section 9 uses, because    *
   *    the bound has to survive the same range the divide does -- an   *
   *    un-hoisted |z|^M breaks boundedness long before it breaks       *
   *    finiteness.                                                     *
   * ---------------------------------------------------------------- */
  {
    const int ms[] = { 2, 4, 8 };
    /* Straddles the eps guard (3.2e-2) and the old FLT_MAX cliff (1e5). */
    const double amps[] = { 1e-5, 3.2e-2, 1.0, 1e5, 1e15 };
    for (int mi = 0; mi < 3; mi++)
      {
        double worst = 0.0;
        for (int k = 0; k < 512; k++)
          {
            /* A full period at this M, so every phase of the M-th power
               is visited including the peaks. */
            double th = -M_PI + 2.0 * M_PI * (double)k / 512.0;
            for (size_t ai = 0; ai < sizeof amps / sizeof *amps; ai++)
              {
                double A = amps[ai];
                float _Complex z
                    = (float)(A * cos (th)) + (float)(A * sin (th)) * I;
                double pe, lk;
                dp_carrier_nda_disc (z, ms[mi], &pe, &lk);
                DP_CHECK (isfinite (lk) && isfinite (pe));
                DP_CHECK (fabs (lk) <= 1.0 + 1e-6);
                if (fabs (lk) > worst)
                  worst = fabs (lk);
              }
          }
        /* Precondition, so the bound is not passing vacuously: a lock
           signal pinned at zero would satisfy every check above. The
           sweep covers a full period, so it must REACH the bound. */
        DP_CHECK (worst > 0.99);
      }
  }

  /* ---------------------------------------------------------------- *
   * 15. The derived threshold chain, as arithmetic.                    *
   *                                                                    *
   *    The header derives three numbers rather than picking them:      *
   *      alpha  = 0.05                  -> N_eff = (2-a)/a = 39 looks  *
   *      sd_H0  = sqrt(1/2 * a/(2-a))   = 0.1132                       *
   *      thresh = eta * sd_H0, and the shipped default 0.5 is          *
   *               eta = 4.416, a per-look Pfa of 5e-6                  *
   *                                                                    *
   *    All three reach a caller as macros, and nothing checked that    *
   *    the macros still satisfy the identities they were derived from. *
   *    This is pure arithmetic -- no Monte-Carlo, no seeds -- so it    *
   *    belongs here rather than in a sweep, and it is exactly the      *
   *    class of claim that rots silently when a constant is retuned:   *
   *    change DP_CARRIER_NDA_LOCK_ALPHA alone and the sd macro beside it  *
   *    becomes a number with no derivation behind it.                  *
   * ---------------------------------------------------------------- */
  {
    const double a = DP_CARRIER_NDA_LOCK_ALPHA;
    /* N_eff = (2-a)/a, the effective look count the alpha was chosen for
       (>= the 30-look floor the header cites). */
    const double n_eff = (2.0 - a) / a;
    DP_CHECK (fabs (n_eff - 39.0) < 0.5);

    /* Var per look is 1/2 EXACTLY at every M (H0, theta uniform), so the
       post-EMA sd follows in closed form. The macro must BE this. */
    const double sd = sqrt (0.5 * a / (2.0 - a));
    DP_CHECK (fabs (sd - DP_CARRIER_NDA_LOCK_NORM_SD) < 1e-12);

    /* The shipped up-threshold, read back as its Pfa multiplier. 0.5 was
       a long-standing default that turned out to BE the Pfa-derived value
       once the statistic became M-independent; that coincidence is the
       claim, so it is what gets pinned.

       Read off a CONSTRUCTED object rather than from the macro the header
       names. `CARRIER_NDA_LOCK_DEFAULT_UP` is defined in carrier_nda_core.c
       and is invisible from the header, so the header's derivation cites a
       symbol its own reader cannot reach -- and a test that hard-coded 0.5
       would not notice create() installing something else. What matters to
       a caller is the threshold the object actually runs with. */
    dp_carrier_nda_state_t *cd
        = dp_carrier_nda_create (0.01, 0.707, 0.0, 8, 4, 4);
    DP_CHECK (cd != NULL);
    const double eta = cd->lockdet.up_thresh / DP_CARRIER_NDA_LOCK_NORM_SD;
    DP_CHECK (fabs (eta - 4.416) < 5e-3);
    dp_carrier_nda_destroy (cd);
  }

  /* ---------------------------------------------------------------- *
   * 16. The SEEDING RULE — the number a composer sizes its coarse      *
   *     acquisition to.                                                *
   *                                                                    *
   *    This loop is meant to be handed a residual, not to find one by  *
   *    grinding, so the contract a caller needs is "how close must the  *
   *    seed be, and how long until it is locked". The validation report *
   *    (src/doppler/track/tests/validation/carrier_nda, section 2.5)    *
   *    measured it across three M and three bn:                         *
   *                                                                    *
   *      seed within |df| <= bn/(4M)  ->  settled within 2/bn samples   *
   *                                                                    *
   *    and found the behaviour splits into two regimes about that       *
   *    point. Normalising the offset as u = |df|*M/bn and the time as   *
   *    T*bn, nine (M, bn) pairs collapse onto ONE curve: flat for       *
   *    u <= 1/4, then quadratic (bn/M while the loop ran 1.67x wide,    *
   *    before #3224 made bn the closed loop's).                        *
   *                                                                    *
   *    Three separate claims, because they fail in different ways:      *
   *      (a) the BUDGET holds at the window edge, at every M;           *
   *      (b) inside the window settling does not depend on the offset   *
   *          at all — a linear 2nd-order loop settles in a fixed number *
   *          of time constants whatever the step size. This is the      *
   *          "predictable" the rule is worth having: constant, not      *
   *          merely bounded;                                            *
   *      (c) outside it, it is far slower — which is what stops (a)     *
   *          passing vacuously. An accessor wired to "settled" would    *
   *          satisfy (a) and (b) and fail (c).                          *
   *    And across M, since the whole point of the bn/M form is that M   *
   *    scales out.                                                      *
   * ---------------------------------------------------------------- */
  {
    enum
    {
      NS16 = 40000
    };
    const int    ms[] = { 2, 4, 8 };
    const double bn   = 0.01;
    const size_t bud  = (size_t)(2.5 / bn); /* the 2/bn rule, with margin
                                               for platform variation --
                                               measured worst case 1.92 */
    float _Complex *rx = malloc (NS16 * sizeof (*rx));
    size_t          s_in[3], s_edge[3], s_out[3];
    for (int mi = 0; mi < 3; mi++)
      {
        const int m = ms[mi];
        /* u = 1/16, 1/4 (the window edge) and 4.0 (well outside it). */
        const double us[3]  = { 0.0625, 0.25, 4.0 };
        size_t      *dst[3] = { &s_in[mi], &s_edge[mi], &s_out[mi] };
        for (int ui = 0; ui < 3; ui++)
          {
            double f0 = us[ui] * bn / (double)m;
            for (size_t k = 0; k < NS16; k++)
              rx[k] = (float _Complex)cexp (I * TWOPI * f0 * (double)k);
            /* Noiseless, so the tolerance is purely relative: an absolute
               floor would be a different criterion at each M, because f0
               scales as 1/M. That error cost the report a wrong result
               before a limit caught it. */
            *dst[ui] = track_settle (8, 4, m, bn, f0, rx, NS16, 0.05, 8, 1);
          }
        /* (a) the budget, at the window edge. */
        DP_CHECK (s_edge[mi] <= bud);
        /* (b) offset-independent inside the window: a quarter of the way
               in costs the same as the edge, within the probe's own
               resolution plus a little. */
        DP_CHECK (s_in[mi] <= bud);
        DP_CHECK (fabs ((double)s_edge[mi] - (double)s_in[mi])
                  <= 0.25 * (double)bud);
        /* (c) and outside it, far slower — the regime boundary is real. */
        DP_CHECK (s_out[mi] > 4 * s_edge[mi]);
      }
    /* M scales out: that is what makes bn/M the form of the rule rather
       than a per-order table. */
    for (int mi = 1; mi < 3; mi++)
      DP_CHECK (fabs ((double)s_edge[mi] - (double)s_edge[0])
                <= 0.25 * (double)s_edge[0]);
    free (rx);
  }

  /* A bad loop parameter is refused at create and by every setter, and a
     refused retune changes nothing -- bn, zeta and the gains -- so the
     getter never reports a bandwidth the loop is not running. A finite bn
     of 1e200 overflows the gains to NaN, which the predicate now refuses
     (doppler#2112). */
  {
    DP_CHECK (dp_carrier_nda_create (NAN, 0.707, 0.0, 8, 2, 4) == NULL);
    DP_CHECK (dp_carrier_nda_create (1e200, 0.707, 0.0, 8, 2, 4) == NULL);
    dp_carrier_nda_state_t *c
        = dp_carrier_nda_create (0.01, 0.707, 0.0, 8, 2, 4);
    DP_CHECK (c != NULL);
    if (c)
      {
        /* The whole object, not its loop filter: a refusal changes no byte. */
        const size_t   cb     = dp_carrier_nda_state_bytes (c);
        unsigned char *before = malloc (cb), *after = malloc (cb);
        dp_carrier_nda_get_state (c, before);
        const double bn = c->bn, zeta = c->zeta;
        /* Twice: a refusal must not compound (CarrierNda rescaled its
           unchanged gains by 1/2pi on each). */
        DP_CHECK (dp_carrier_nda_set_bn (c, NAN) == DP_ERR_INVALID);
        DP_CHECK (dp_carrier_nda_set_bn (c, NAN) == DP_ERR_INVALID);
        dp_carrier_nda_get_state (c, after);
        DP_CHECK (memcmp (after, before, cb) == 0);
        free (before);
        free (after);
        DP_CHECK (c->bn == bn && c->zeta == zeta);
        /* The control: a good retune is taken. */
        DP_CHECK (dp_carrier_nda_set_bn (c, 0.02) == DP_OK && c->bn == 0.02);
        /* Scaled exactly once on success: the loop filter is then the one a
           fresh create at the new bandwidth builds, byte for byte. */
        dp_carrier_nda_state_t *f
            = dp_carrier_nda_create (0.02, 0.707, 0.0, 8, 2, 4);
        DP_CHECK (f != NULL);
        if (f)
          {
            DP_CHECK (memcmp (&c->lf, &f->lf, sizeof c->lf) == 0);
            dp_carrier_nda_destroy (f);
          }
        dp_carrier_nda_destroy (c);
      }
  }

  /* ---------------------------------------------------------------- *
   * #2142: a forged arm or verdict is refused, the object untouched          *
   * ---------------------------------------------------------------- */
  {
    /* The boxcar arm is embedded by value, so its forged pos wrote past the
       struct exactly as a standalone boxcar's did; the lock verdict is 0/1. */
    dp_carrier_nda_state_t *s
        = dp_carrier_nda_create (0.01, 0.707, 0.01, 8, 4, 4);
    DP_CHECK (s != NULL);
    const size_t pos_off  = sizeof (dp_state_hdr_t)
                            + offsetof (dp_carrier_nda_state_t, arm)
                            + offsetof (dp_boxcar_state_t, pos);
    const size_t lock_off = sizeof (dp_state_hdr_t)
                            + offsetof (dp_carrier_nda_state_t, lockdet)
                            + offsetof (dp_lockdet_state_t, locked);
    const size_t past     = DP_BOXCAR_MAX_LEN;
    const int    seven    = 7;
    DP_STATE_FORGE_TEST (dp_carrier_nda, s, DP_CARRIER_NDA_STATE_MAGIC,
                         DP_CARRIER_NDA_STATE_VERSION, pos_off, &past,
                         sizeof past);
    DP_STATE_FORGE_TEST (dp_carrier_nda, s, DP_CARRIER_NDA_STATE_MAGIC,
                         DP_CARRIER_NDA_STATE_VERSION, lock_off, &seven,
                         sizeof seven);
    /* The embedded loop filter's gains are the ones its bn, zeta and t give
       (folded by 1/2pi): a forged NaN or absurd gain is refused, as
       LoopFilter's own restore refuses it (#2641). */
    const size_t kp_off = sizeof (dp_state_hdr_t)
                          + offsetof (dp_carrier_nda_state_t, lf)
                          + offsetof (dp_loop_filter_state_t, kp);
    const double nan_g  = NAN;
    const double big_g  = 1e6;
    DP_STATE_FORGE_TEST (dp_carrier_nda, s, DP_CARRIER_NDA_STATE_MAGIC,
                         DP_CARRIER_NDA_STATE_VERSION, kp_off, &nan_g,
                         sizeof nan_g);
    DP_STATE_FORGE_TEST (dp_carrier_nda, s, DP_CARRIER_NDA_STATE_MAGIC,
                         DP_CARRIER_NDA_STATE_VERSION, kp_off, &big_g,
                         sizeof big_g);
    /* A zeroed filter (t = 0 too) is no state an NDA can hold: nothing
       embeds one, and create and set_bn always configure it. A zeroed
       filter alone would also break bn == lf.bn, so the forge zeroes the
       retained bn and zeta with it: lf..zeta is one contiguous run, written
       back with only those three zeroed, and only the bare loop-filter
       predicate is left to refuse it. */
    {
      const size_t H = sizeof (dp_state_hdr_t);
      const size_t a = offsetof (dp_carrier_nda_state_t, lf);
      const size_t e
          = offsetof (dp_carrier_nda_state_t, zeta) + sizeof (double);
      unsigned char *blob = malloc (dp_carrier_nda_state_bytes (s));
      unsigned char  run[sizeof (dp_carrier_nda_state_t)];
      DP_REQUIRE (blob != NULL && e - a <= sizeof run);
      dp_carrier_nda_get_state (s, blob);
      memcpy (run, blob + H + a, e - a);
      memset (run, 0, sizeof (dp_loop_filter_state_t));
      memset (run + offsetof (dp_carrier_nda_state_t, bn) - a, 0,
              2 * sizeof (double));
      DP_STATE_FORGE_TEST (dp_carrier_nda, s, DP_CARRIER_NDA_STATE_MAGIC,
                           DP_CARRIER_NDA_STATE_VERSION, H + a, run, e - a);
      free (blob);
    }
    /* The retained bn and zeta the getters report are the loop's own. */
    const double bn2 = 0.02, z2 = 0.5;
    DP_STATE_FORGE_TEST (dp_carrier_nda, s, DP_CARRIER_NDA_STATE_MAGIC,
                         DP_CARRIER_NDA_STATE_VERSION,
                         sizeof (dp_state_hdr_t)
                             + offsetof (dp_carrier_nda_state_t, zeta),
                         &z2, sizeof z2);
    DP_STATE_FORGE_TEST (dp_carrier_nda, s, DP_CARRIER_NDA_STATE_MAGIC,
                         DP_CARRIER_NDA_STATE_VERSION,
                         sizeof (dp_state_hdr_t)
                             + offsetof (dp_carrier_nda_state_t, bn),
                         &bn2, sizeof bn2);
    /* The order is one create() takes (#2022). */
    const int m3 = 3;
    DP_STATE_FORGE_TEST (dp_carrier_nda, s, DP_CARRIER_NDA_STATE_MAGIC,
                         DP_CARRIER_NDA_STATE_VERSION,
                         sizeof (dp_state_hdr_t)
                             + offsetof (dp_carrier_nda_state_t, m),
                         &m3, sizeof m3);
    dp_carrier_nda_destroy (s);
  }

  /* The shared round trip, on a driven object. a and b come from create()
   * with nothing driven into either. b is then stepped, so its state differs
   * from a's, and the single DP_STATE_ROUNDTRIP_TEST call runs its
   * determinism, fidelity, every-byte and envelope-reject legs against that
   * driven b. Two fresh objects would make the fidelity leg unable to fail
   * (#2142). */
  {
    dp_carrier_nda_state_t *a
        = dp_carrier_nda_create (0.01, 0.707, 0.0, 8, 4, 4);
    dp_carrier_nda_state_t *b
        = dp_carrier_nda_create (0.01, 0.707, 0.0, 8, 4, 4);
    DP_CHECK (a != NULL && b != NULL);
    if (a && b)
      {
        float _Complex x[256], y[256];
        for (size_t i = 0; i < 256; i++)
          x[i] = (0.3f + 0.01f * (float)i) + I * (0.2f - 0.003f * (float)i);
        (void)dp_carrier_nda_steps (b, x, 256, y, 256);
        DP_STATE_ROUNDTRIP_TEST (dp_carrier_nda, a, b);
      }
    dp_carrier_nda_destroy (a);
    dp_carrier_nda_destroy (b);
  }

  if (test_composer_options () != 0)
    return 1;
  if (test_bn_is_the_loops () != 0)
    return 1;
  if (test_phase_ahead_and_rule () != 0)
    return 1;
  if (test_hold_here_and_coast () != 0)
    return 1;
  if (test_lock_interval () != 0)
    return 1;
  if (test_hold_runs_on_the_integrator () != 0)
    return 1;
  if (test_order_switch () != 0)
    return 1;
  if (test_order_3_ramp () != 0)
    return 1;
  if (test_order_3_coast () != 0)
    return 1;
  if (test_order_3_steps () != 0)
    return 1;
  if (test_order_3_back () != 0)
    return 1;
  if (test_order_3_edges () != 0)
    return 1;
  if (test_record_places () != 0)
    return 1;
  if (test_order_3_probes () != 0)
    return 1;
  if (test_order_3_blob () != 0)
    return 1;
  if (test_max_norm_rate () != 0)
    return 1;
  if (test_settle_time () != 0)
    return 1;

  DP_TEST_END ("test_carrier_nda_core");
}
