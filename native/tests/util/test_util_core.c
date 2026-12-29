/*
 * test_util_core.c — the shared numeric primitives: the EMA (§1-§8),
 * complement_power, sinc and the quadrature rules (§9-§14), and the random
 * test data (§15-§18).
 *
 * `ema_step` and `ema_alpha_decim` are the library's one first-order
 * exponential moving average. Four sites had written the recursion out by
 * hand, in two different algebraic forms, before this existed; the point of
 * a single primitive is that its properties are established ONCE, here,
 * rather than assumed independently at each call site.
 *
 * Every section below is a property, not a spot value, and each was proven
 * by sabotage — breaking the implementation in the specific way the section
 * describes and watching this file go red.
 */
#include "dp_test.h"

#include "doppler/dp_splitmix64_private.h"
#include "doppler/util/util_core.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

/* A deterministic stream of (state, x) pairs. xorshift32 lives in
 * dp_rng_test.h for the C suite; this file needs only a spread of
 * magnitudes and signs, so it walks a fixed table rather than pulling in a
 * generator (tests-ssot forbids a private copy of one). */
static const double SAMPLES[] = { 0.0,     1.0,
                                  -1.0,    0.5,
                                  -0.25,   7.0,
                                  -3.5,    1e-3,
                                  -1e-3,   1e6,
                                  -1e6,    1e-9,
                                  -1e-9,   0.1,
                                  -0.7,    123.456,
                                  -987.6,  3.25e4,
                                  -5.5e-5, 2.0,
                                  -8.0,    0.3333333333333333 };
enum
{
  NS = (int)(sizeof SAMPLES / sizeof SAMPLES[0])
};

/* Whether `bins` counts could come from equally likely values: Pearson's
 * chi-square against the value a fair draw passes once in 3.5 million (five
 * sigma, by Wilson and Hilferty's cube-root normal form). The seeds are
 * fixed, so the verdict is too. */
static int
even (const unsigned *count, size_t bins, size_t draws)
{
  const double want = (double)draws / (double)bins, k = (double)bins - 1.0;
  double       x2 = 0.0;
  for (size_t i = 0; i < bins; i++)
    x2 += ((double)count[i] - want) * ((double)count[i] - want) / want;
  const double v = 2.0 / (9.0 * k), c = 1.0 - v + 5.0 * sqrt (v);
  return x2 < k * c * c * c;
}

int
main (void)
{
  /* ── §1 — alpha == 1 is EXACT pass-through ────────────────────────
   *
   * The reason this primitive uses a branch rather than the bare
   * incremental form. `det_ema_alpha` returns exactly 1.0 for "no gain
   * requested, so no averaging", so a caller can and does hand this
   * function a 1. `state + 1*(x - state)` rounds twice and was measured
   * inexact for 9.6% of random pairs; an EMA asked not to average must
   * return the observation itself, bit for bit.
   *
   * Sabotage: drop the `alpha >= 1.0` branch — this section goes red.
   * `volatile` for the same reason as §6: folded at compile time the
   * cancellation does not exist, and the section would pass against the
   * broken form. */
  for (int i = 0; i < NS; i++)
    for (int j = 0; j < NS; j++)
      {
        volatile double s = SAMPLES[i], x = SAMPLES[j], a = 1.0;
        DP_CHECK (dp_ema_step (s, x, a) == SAMPLES[j]);
      }

  /* ── §2 — alpha == 0 EXACTLY freezes the state ────────────────────
   *
   * The other boundary, and the one the incremental form already gets
   * right: no motion at all, not merely a small step.
   *
   * Note what this does NOT establish. It was written expecting the
   * two-product form `alpha*x + (1-alpha)*state` to fail here, and
   * measurement says otherwise: that form is exact at alpha 0 too, and
   * holds §3's fixed point as well. So §2 and §3 pin a property both
   * algebraic forms have — they are a floor under any implementation,
   * not the argument for this one. The case that actually separates the
   * two is §1, plus an accuracy margin no C assertion here captures
   * (measured against a 60-digit reference: 2.7e-17 against 5.4e-15 at
   * alpha 1e-5, in this form's favour, widening as alpha shrinks). */
  for (int i = 0; i < NS; i++)
    for (int j = 0; j < NS; j++)
      DP_CHECK (dp_ema_step (SAMPLES[i], SAMPLES[j], 0.0) == SAMPLES[i]);

  /* ── §3 — the fixed point does not move ───────────────────────────
   *
   * x == state must give back state EXACTLY, at every alpha. A converged
   * average that drifts is a slow bias in every consumer, and it would be
   * invisible in a settling test that only ever looks at the transient.
   *
   * Sabotage: flip the correction's sign, or scale it — the state moves
   * and every entry fails. NOT caught by swapping in the two-product
   * form, which holds this fixed point exactly; see §2's note. */
  {
    const double alphas[] = { 0.0, 1e-7, 1e-5, 0.01, 0.05, 0.5, 0.9, 1.0 };
    for (int a = 0; a < (int)(sizeof alphas / sizeof alphas[0]); a++)
      for (int i = 0; i < NS; i++)
        DP_CHECK (dp_ema_step (SAMPLES[i], SAMPLES[i], alphas[a])
                  == SAMPLES[i]);
  }

  /* ── §4 — the step lands between the endpoints, and moves toward x ──
   *
   * The defining behaviour: an average approaches its observation and
   * never passes it. Checked as an ordering rather than a value so it
   * cannot be satisfied by a formula that happens to hit one point.
   *
   * Sabotage: flip the sign of the correction — every ordering fails. */
  {
    const double alphas[] = { 0.05, 0.25, 0.5, 0.75 };
    for (int a = 0; a < 4; a++)
      for (int i = 0; i < NS; i++)
        for (int j = 0; j < NS; j++)
          {
            double s = SAMPLES[i], x = SAMPLES[j];
            double y = dp_ema_step (s, x, alphas[a]);
            if (s < x)
              DP_CHECK (y > s - 1e-12 && y < x + 1e-12);
            else if (s > x)
              DP_CHECK (y < s + 1e-12 && y > x - 1e-12);
          }
  }

  /* ── §5 — alpha above 1 saturates to pass-through, never overshoots ──
   *
   * A coefficient greater than 1 is a caller error, but the answer must
   * still be bounded: the bare recursion would fly PAST the observation
   * and oscillate outward. Documented as saturating; pinned here.
   *
   * Sabotage: change the guard to `alpha > 1.0` — 1.0 itself still
   * passes, but this section keeps 1.5 honest either way; change it to
   * `alpha >= 2.0` and 1.5 overshoots to 1.5*x - 0.5*state. */
  DP_CHECK (dp_ema_step (0.0, 1.0, 1.5) == 1.0);
  DP_CHECK (dp_ema_step (10.0, -10.0, 4.0) == -10.0);

  /* ── §6 — ema_alpha_decim at d == 1 is EXACTLY alpha ──────────────
   *
   * The property that makes a decimated loop comparable to the
   * undecimated one at all: set the chunk to a single sample and the
   * coefficient must be the per-sample coefficient itself, not a value
   * five ulps away.
   *
   * This is the defect `dp_agc_steps` carries today — it forms the pole as
   * `1 - a1^d` by repeated multiply, and at d == 1 that is `1-(1-alpha)`,
   * measured 6 ulps off at alpha 0.05 and 26865 ulps off at 1e-5. The
   * damage grows as the average lengthens, which is the direction a
   * narrow-band estimator moves.
   *
   * Sabotage: return `1.0 - pow(1.0 - alpha, (double)d)` unconditionally
   * — every one of these fails, and the small alphas fail hugely.
   *
   * `volatile` is load-bearing, not decoration. With plain literals the
   * compiler folds the whole call at -O2 and evaluates the cancelling
   * form exactly, so the section passes against a broken implementation:
   * observed, on the first run of this sabotage. Reading alpha through a
   * volatile forces the arithmetic to happen at runtime in double, which
   * is the only place the cancellation exists. test_nco_core.c carries
   * the same guard for the same reason. */
  {
    const double as[] = { 1e-9, 1e-7, 1e-5, 6.25e-5, 1e-3, 0.01, 0.05, 0.5 };
    for (int i = 0; i < (int)(sizeof as / sizeof as[0]); i++)
      {
        volatile double a   = as[i];
        volatile size_t one = 1;
        DP_CHECK (dp_ema_alpha_decim (a, one) == as[i]);
      }
  }

  /* ── §7 — compounding is the real thing, not an approximation ──────
   *
   * d steps of alpha must equal ONE step of ema_alpha_decim(alpha, d).
   * This is what "decim does not retune the loop" means, and it is the
   * identity the whole decimated path rests on.
   *
   * Sabotage: return `(double)d * alpha` — the linear approximation —
   * and d=32 fails by 1.5e-2, far outside the tolerance. */
  {
    const double as[] = { 1e-4, 1e-3, 0.01, 0.05 };
    const size_t ds[] = { 2, 4, 8, 16, 32, 64 };
    for (int i = 0; i < 4; i++)
      for (int k = 0; k < 6; k++)
        {
          double per = 0.0;
          for (size_t n = 0; n < ds[k]; n++)
            per = dp_ema_step (per, 1.0, as[i]);
          double chunk
              = dp_ema_step (0.0, 1.0, dp_ema_alpha_decim (as[i], ds[k]));
          DP_CHECK (fabs (per - chunk) < 1e-15);
        }
  }

  /* ── §8 — the compounded coefficient stays a coefficient ───────────
   *
   * In [0, 1] and non-decreasing in d: a longer chunk can only move the
   * average further, never less far, and never past its observation.
   * Both boundaries answered directly rather than through log1p(-1),
   * which is -inf.
   *
   * Sabotage: drop the `alpha >= 1.0` early return and d>1 gives NaN. */
  DP_CHECK (dp_ema_alpha_decim (0.0, 8) == 0.0);
  DP_CHECK (dp_ema_alpha_decim (1.0, 8) == 1.0);
  DP_CHECK (dp_ema_alpha_decim (0.5, 0) == 0.5); /* d < 1 behaves as d == 1 */
  {
    const double as[] = { 1e-7, 1e-3, 0.05, 0.5, 0.99 };
    for (int i = 0; i < 5; i++)
      {
        double prev = dp_ema_alpha_decim (as[i], 1);
        for (size_t d = 2; d <= 512; d *= 2)
          {
            double v = dp_ema_alpha_decim (as[i], d);
            DP_CHECK (v >= 0.0 && v <= 1.0);
            DP_CHECK (v >= prev);
            prev = v;
          }
      }
  }

  /* ── §9 — complement_power is accurate where 1 - pow cancels ───────
   *
   * The reason it exists. Against a long-double reference, which has 11
   * more bits to lose to the cancellation, it stays within 1e-12 at
   * p = 1e-9; `1 - pow(1 - p, x)` in double is ~1e-7 off there. It is
   * exactly the kernel ema_alpha_decim runs for an integer d, and the
   * Šidák split it serves inverts: n cells at complement_power(pfa, 1/n)
   * false-alarm with probability pfa.
   *
   * Sabotage: return 1.0 - pow (1.0 - p, x) -- the accuracy check goes
   * red. */
  {
    const double ps[] = { 1e-9, 1e-6, 1e-3, 0.05, 0.5 };
    const double xs[] = { 1e-4, 0.125, 1.0 / 3.0, 7.0, 1000.0 };
    for (int i = 0; i < 5; i++)
      for (int j = 0; j < 5; j++)
        {
          const double      v = dp_complement_power (ps[i], xs[j]);
          const long double ref
              = -expm1l ((long double)xs[j] * log1pl (-(long double)ps[i]));
          DP_CHECK (fabs ((double)(((long double)v - ref) / ref)) < 1e-12);
        }
    for (size_t d = 2; d <= 64; d++)
      DP_CHECK (dp_complement_power (0.05, (double)d)
                == dp_ema_alpha_decim (0.05, d));
    DP_CHECK (dp_complement_power (0.37, 1.0) == 0.37);
    DP_CHECK (dp_complement_power (0.37, 0.0) == 0.0);
    DP_CHECK (dp_complement_power (1.0, 0.5) == 1.0);
    for (int n = 2; n <= 4096; n *= 4)
      {
        const double pc = dp_complement_power (1e-3, 1.0 / (double)n);
        DP_CHECK (fabs (dp_complement_power (pc, (double)n) - 1e-3) < 1e-15);
      }
  }

  /* ── §10 — sinc: 1 at 0, its nulls, even ───────────────────────────
   *
   * Sabotage: sin (u) / u (unnormalized) -- the nulls move off the
   * integers and the half-bin value is wrong. */
  DP_CHECK (dp_sinc (0.0) == 1.0);
  for (int k = 1; k <= 8; k++)
    {
      DP_CHECK (fabs (dp_sinc ((double)k)) < 1e-15);
      /* Even to within rounding, not bit-equal: sin() of the negated
       * argument is not guaranteed bit-symmetric under -ffast-math (#1561). */
      DP_CHECK (fabs (dp_sinc (-(double)k - 0.3) - dp_sinc ((double)k + 0.3))
                < 1e-14);
    }
  DP_CHECK (fabs (dp_sinc (0.5) - 2.0 / M_PI) < 1e-15);

  /* ── §11 — simpson_weights: a mean, exact on cubics ────────────────
   *
   * The weights sum to 1 and integrate every cubic exactly, which is what
   * the rule is; an even or short length is refused and the buffer left
   * alone.
   *
   * Sabotage: swap the 4 and the 2 -- the cubic check goes red. */
  {
    double w[65];
    for (size_t bad = 0; bad <= 4; bad += (bad == 2 ? 2 : 1))
      {
        w[0] = -7.0;
        DP_CHECK (dp_simpson_weights (w, bad) == DP_ERR_INVALID);
        DP_CHECK (w[0] == -7.0);
      }
    const size_t lens[] = { 3, 5, 9, 65 };
    for (int i = 0; i < 4; i++)
      {
        const size_t n = lens[i];
        DP_CHECK (dp_simpson_weights (w, n) == DP_OK);
        double sum = 0.0, m2 = 0.0, m3 = 0.0;
        for (size_t k = 0; k < n; k++)
          {
            const double u = (double)k / (double)(n - 1);
            sum += w[k];
            m2 += w[k] * u * u;
            m3 += w[k] * u * u * u;
          }
        DP_CHECK (fabs (sum - 1.0) < 1e-15);
        DP_CHECK (fabs (m2 - 1.0 / 3.0) < 1e-15);
        DP_CHECK (fabs (m3 - 0.25) < 1e-15);
      }
  }

  /* ── §12 — mean_sinc is the mean of sinc ───────────────────────────
   *
   * Against a 100000-cell midpoint sum of the same integral. 1 when there
   * is no range to average over.
   *
   * Sabotage: divide by 64 intervals as if they were 65 points -- off by
   * ~1.5%, red. */
  DP_CHECK (dp_mean_sinc (0.0) == 1.0);
  DP_CHECK (dp_mean_sinc (-1.0) == 1.0);
  {
    const double us[] = { 0.1, 0.5, 1.0, 2.5 };
    for (int i = 0; i < 4; i++)
      {
        const int N   = 100000;
        double    ref = 0.0;
        for (int k = 0; k < N; k++)
          ref += dp_sinc (us[i] * ((double)k + 0.5) / (double)N);
        ref /= (double)N;
        DP_CHECK (fabs (dp_mean_sinc (us[i]) - ref) < 1e-9);
      }
  }

  /* ── §13 — midpoint_nodes: cell centres, averaging to 1/2 ──────────
   *
   * Sabotage: k / n (left edges) -- red. */
  {
    double u[7];
    dp_midpoint_nodes (u, 7);
    double sum = 0.0;
    for (int k = 0; k < 7; k++)
      {
        DP_CHECK (u[k] == ((double)k + 0.5) / 7.0);
        sum += u[k];
      }
    DP_CHECK (fabs (sum / 7.0 - 0.5) < 1e-15);
  }

  /* ── §14 — gauss_hermite integrates the normal's moments exactly ───
   *
   * The defining property: exact for every polynomial of degree up to
   * 2n - 1, so E[Z^k] = 0 for odd k and (k-1)!! for even k, at every n.
   * Nodes ascend and are symmetric; weights are positive and sum to 1.
   * n = 2 is +-1 at 1/2 each, exactly the two nodes a CFAR Pd model uses.
   * Mismatched or zero lengths are refused.
   *
   * Sabotage: weight 1/(n h[n]^2) instead of h[n-1] -- the sum and the
   * moments go red; stop Newton after one step -- the moments go red. */
  {
    double z[40], pw[40];
    DP_CHECK (dp_gauss_hermite (z, 0, pw, 0) == DP_ERR_INVALID);
    DP_CHECK (dp_gauss_hermite (z, 3, pw, 4) == DP_ERR_INVALID);
    DP_CHECK (dp_gauss_hermite (z, 2, pw, 2) == DP_OK);
    DP_CHECK (z[0] == -1.0 && z[1] == 1.0 && pw[0] == 0.5 && pw[1] == 0.5);
    for (size_t n = 1; n <= 40; n++)
      {
        DP_CHECK (dp_gauss_hermite (z, n, pw, n) == DP_OK);
        double sum = 0.0;
        for (size_t i = 0; i < n; i++)
          {
            sum += pw[i];
            DP_CHECK (pw[i] > 0.0);
            DP_CHECK (i == 0 || z[i] > z[i - 1]);
            DP_CHECK (fabs (z[i] + z[n - 1 - i]) < 1e-13);
          }
        DP_CHECK (fabs (sum - 1.0) < 1e-13);
        double dfact = 1.0; /* (k-1)!! for the even k below */
        for (size_t k = 1; k <= 2 * n - 1 && k <= 12; k++)
          {
            double m = 0.0;
            for (size_t i = 0; i < n; i++)
              m += pw[i] * pow (z[i], (double)k);
            if (k & 1u)
              DP_CHECK (fabs (m) < 1e-11 * dfact);
            else
              {
                dfact *= (double)(k - 1);
                DP_CHECK (fabs (m - dfact) < 1e-11 * dfact);
              }
          }
      }
  }

  /* ── §15 — the shared generator is SplitMix64 ─────────────────────
   *
   * The published words for state 0. awgn's seeding and the composer's
   * ranged draws walk the same function, so this holds theirs as well.
   *
   * Sabotage: change any shift or constant. */
  {
    uint64_t s = 0;
    DP_CHECK (dp_splitmix64 (&s) == UINT64_C (0xe220a8397b1dcdaf));
    DP_CHECK (dp_splitmix64 (&s) == UINT64_C (0x6e789e6aa1b965f4));
    DP_CHECK (dp_splitmix64 (&s) == UINT64_C (0x06c45d188009454f));
  }

  /* ── §16 — the values of a seed are fixed ─────────────────────────
   *
   * The same numbers are in src/doppler/util/tests/test_util.py: change
   * one here and a scene a user has saved is another scene.
   *
   * Sabotage: take a word's bytes high first; walk from the seed as it is;
   * drop the last, partial word; stop the mask at 32 bits. */
  {
    static const uint8_t one[12]
        = { 30, 97, 57, 116, 8, 171, 65, 94, 238, 241, 108, 61 };
    static const uint8_t last[12]
        = { 55, 113, 162, 178, 167, 10, 194, 93, 156, 4, 215, 1 };
    static const int64_t len[8] = { 105, 728, 123, 599, 590, 869, 747, 297 };
    static const int64_t wide[3]
        = { INT64_C (-609364008161785752), INT64_C (-8590076126109246761),
            INT64_C (-8375377846752761734) };
    /* 0 to 2^40: a mask short of any bit below the top one misses numbers. */
    static const int64_t past32[4]
        = { INT64_C (729114462312), INT64_C (245226285178),
            INT64_C (618353801814), INT64_C (1097078540877) };
    uint8_t b[13];
    int64_t v[8];
    dp_random_bytes (12, 1, b);
    DP_CHECK (memcmp (b, one, 12) == 0);
    dp_random_bytes (12, UINT64_MAX, b);
    DP_CHECK (memcmp (b, last, 12) == 0);
    /* Every shorter call is the start of the longer, and writes no further. */
    for (size_t n = 0; n <= 12; n++)
      {
        memset (b, 0xa5, sizeof b);
        dp_random_bytes (n, 1, b);
        DP_CHECK (memcmp (b, one, n) == 0);
        DP_CHECK (b[n] == 0xa5);
      }
    dp_random_bytes (0, 1, NULL);
    DP_CHECK (dp_random_ints (8, 1, 1017, 1, v, NULL) == 8);
    DP_CHECK (memcmp (v, len, sizeof len) == 0);
    memset (v, 0, sizeof v);
    DP_CHECK (dp_random_ints (5, 1, 1017, 1, v, NULL) == 5);
    DP_CHECK (memcmp (v, len, 5 * sizeof *v) == 0 && v[5] == 0);
    /* The widest range there is: no overflow, and both signs. */
    DP_CHECK (dp_random_ints (3, INT64_MIN, INT64_MAX, 1, v, NULL) == 3);
    DP_CHECK (memcmp (v, wide, sizeof wide) == 0);
    DP_CHECK (dp_random_ints (4, 0, INT64_C (1) << 40, 1, v, NULL) == 4);
    DP_CHECK (memcmp (v, past32, sizeof past32) == 0);
  }

  /* ── §17 — every value is equally likely, and seeds are unrelated ──
   *
   * All 256 bytes and all 1,017 frame lengths of a 415 link, counted. The
   * control is the usual shortcut, the remainder of a 10-bit draw: it gives
   * 1 to 7 twice as often, and the same count refuses it.
   *
   * Sabotage: wrap an outside draw instead of drawing again; make the mask
   * one bit short, or `high` exclusive. */
  {
    enum
    {
      LEN = 1017,
      PER = 200
    };
    static uint8_t  b[256 * PER];
    static int64_t  v[LEN * PER];
    static unsigned byte[256], len[LEN], wrapped[LEN], first[10];
    dp_random_bytes (sizeof b, 5, b);
    for (size_t i = 0; i < sizeof b; i++)
      byte[b[i]]++;
    DP_CHECK (even (byte, 256, sizeof b));

    size_t outside = 0;
    DP_CHECK (dp_random_ints (LEN * PER, 1, LEN, 5, v, NULL) == LEN * PER);
    for (size_t i = 0; i < LEN * PER; i++)
      if (v[i] < 1 || v[i] > LEN)
        outside++;
      else
        len[v[i] - 1]++;
    DP_CHECK (outside == 0);
    DP_CHECK (even (len, LEN, LEN * PER));

    DP_CHECK (dp_random_ints (LEN * PER, 0, 1023, 5, v, NULL) == LEN * PER);
    for (size_t i = 0; i < LEN * PER; i++)
      wrapped[v[i] % LEN]++;
    DP_CHECK (!even (wrapped, LEN, LEN * PER));

    /* One draw from each of 10,000 seeds in a row, as a frame's seed + i:
       as even as one long walk. And the bytes of two neighbors agree in
       half their bits, where a seed agrees with itself in all of them. */
    size_t agree = 0, self = 0, bits = 0;
    for (uint64_t s = 0; s < 10000; s++)
      {
        uint64_t a, z, again;
        int64_t  d = -1;
        DP_CHECK (dp_random_ints (1, 0, 9, s, &d, NULL) == 1);
        DP_REQUIRE (d >= 0 && d <= 9);
        first[d]++;
        dp_random_bytes (8, s, (uint8_t *)&a);
        dp_random_bytes (8, s + 1, (uint8_t *)&z);
        dp_random_bytes (8, s, (uint8_t *)&again);
        for (int k = 0; k < 64; k++, bits++)
          {
            agree += !((a ^ z) >> k & 1u);
            self += !((a ^ again) >> k & 1u);
          }
      }
    const double half = (double)bits / 2.0, five = 2.5 * sqrt ((double)bits);
    DP_CHECK (even (first, 10, 10000));
    DP_CHECK (fabs ((double)agree - half) < five);
    DP_CHECK (self == bits);

    /* awgn fills its state with the first words walked from the seed as it
       is. The data of the same seed is not those words. */
    uint64_t walk = 5, word, data;
    word          = dp_splitmix64 (&walk);
    dp_random_ints (1, INT64_MIN, INT64_MAX, 5, (int64_t *)&data, NULL);
    DP_CHECK ((data ^ UINT64_C (0x8000000000000000)) != word);

    /* One seed for a payload and its length, both calls' default: no word
       behind the one is a word behind the other, at any place. */
    enum
    {
      WORDS = 64
    };
    uint8_t  payload[8 * WORDS];
    int64_t  number[WORDS];
    unsigned shared = 0;
    dp_random_bytes (sizeof payload, 1, payload);
    dp_random_ints (WORDS, INT64_MIN, INT64_MAX, 1, number, NULL);
    for (int i = 0; i < WORDS; i++)
      {
        uint64_t w = 0;
        for (int k = 7; k >= 0; k--)
          w = w << 8 | payload[8 * i + k];
        for (int j = 0; j < WORDS; j++)
          shared += w == ((uint64_t)number[j] ^ UINT64_C (0x8000000000000000));
      }
    DP_CHECK (shared == 0);
  }

  /* ── §18 — one value, and what is refused ─────────────────────────
   *
   * Sabotage: refuse low == high; fill the array on a refusal; swap the
   * two reasons. */
  {
    int64_t     v[4] = { 7, 7, 7, 7 };
    const char *why  = NULL;
    DP_CHECK (dp_random_ints (4, 10, 1, 1, v, &why) == 0);
    DP_CHECK (why && strstr (why, "low is above high"));
    DP_CHECK (dp_random_ints (4, 10, 1, 1, v, NULL) == 0);
    why = NULL;
    DP_CHECK (dp_random_ints (0, 1, 10, 1, v, &why) == 0);
    DP_CHECK (why && strstr (why, "n is 0"));
    DP_CHECK (v[0] == 7 && v[3] == 7);
    why = NULL;
    DP_CHECK (dp_random_ints (3, -4, -4, 1, v, &why) == 3);
    DP_CHECK (v[0] == -4 && v[1] == -4 && v[2] == -4 && v[3] == 7);
    DP_CHECK (why == NULL);
  }

  DP_TEST_END ("test_util_core");
}
