/**
 * @file test_loop_filter_core.c
 * @brief Unit tests for the second-order PI loop filter.
 *
 * The filter is embedded by value in seven objects (costas, carrier_mpsk,
 * carrier_nda, dll, symsync, ratesync, burst_despreader), so a claim that
 * holds here holds for every tracking loop in the library — and one that is
 * merely assumed here is assumed by all of them.
 *
 * Sections:
 *   1. Lifecycle: create/init parity, the calloc-zeroed integrator,
 *      destroy(NULL)
 *   2. The gains are the canonical form — checked against an INDEPENDENTLY
 *      written parameterisation, not a transcription of the implementation
 *   3. init stores bn, zeta and t
 *   4. The PI recurrence, and the linear ramp under a constant error
 *   5. init does NOT touch integ — the contract all seven embedders depend on
 *   6. reset zeroes the integrator and keeps BOTH gains
 *   7. configure retunes without disturbing the integrator
 *   8. steps() == repeated step(), with the integrator carried across calls
 *   9. steps() with out aliasing x
 *  10. The declared domain's edge, and what lies outside it
 *  11. Serialized state: round-trip, envelope reject, and what a restore
 *      into a differently-configured instance does
 *
 * See docs/design/loop-filter.md for the reasoning these assume.
 */
#include "doppler/loop_filter/loop_filter_core.h"
#include "dp_state_test.h"
#include "dp_test.h"
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

/* The canonical discrete PI gains, written from Rice, "Digital
 * Communications: A Discrete-Time Approach", App. C, with Kd*K0 = 1.
 *
 * This is deliberately NOT dp_loop_filter_init()'s expression. That one
 * derives wn by inverting the analog noise-bandwidth relation and carries th =
 * wn*t; this one carries theta = th/2 and a denominator scaled by 4. The two
 * are algebraically identical, so a correct implementation matches to machine
 * precision — but a sign or factor error in one does not reproduce in the
 * other, which is the whole reason for writing it twice. Re-typing the
 * implementation's own formula beside it would prove only that the file had
 * been copied correctly. */
static void
rice_gains (double bn, double zeta, double t, double *kp, double *ki)
{
  double theta = 4.0 * zeta * bn * t / (4.0 * zeta * zeta + 1.0);
  double den   = 1.0 + 2.0 * zeta * theta + theta * theta;
  *kp          = 4.0 * zeta * theta / den;
  *ki          = 4.0 * theta * theta / den;
}

/**
 * @brief dp_loop_filter_wn() against this file's INDEPENDENT derivation.
 *
 * `rice_gains` above derives `theta = 4*zeta*bn*t / (4*zeta^2 + 1)` from the
 * published form, deliberately without re-typing the implementation's
 * expression — and `theta` is exactly `wn*t/2`. So tying the new public
 * `dp_loop_filter_wn()` to it checks the primitive against a derivation that
 * was already independent, rather than against a copy of itself.
 *
 * The alternative — asserting `dp_loop_filter_wn(bn, zeta) == 8*zeta*bn /
 * (4*zeta^2 + 1)` — would be re-typing the implementation beside itself and
 * would prove only that the file had been copied correctly, which is the trap
 * this test file's own header calls out.
 */
static void
check_wn (double bn, double zeta, double t)
{
  double kp, ki, theta;
  rice_gains (bn, zeta, t, &kp, &ki);
  theta = 4.0 * zeta * bn * t / (4.0 * zeta * zeta + 1.0);
  DP_CHECK_NEAR (dp_loop_filter_wn (bn, zeta) * t / 2.0, theta, 1e-12);
}

/**
 * @brief dp_loop_filter_delivered_bandwidth() against the loop's own impulse
 *        response (Parseval), which shares nothing with the function but the
 *        gains.
 *
 * The loop e[n] = K (x[n] - phi[n - d]); phi[n+1] = phi[n] + step (e[n])
 * driven by a unit impulse has phi = h, the closed-loop impulse response H
 * (the detector gain K scales the error, not the input), so
 * Bn = 0.5 sum h^2 exactly (integer d: 0, 1, 2). Checked at K = 1, 0.8, 0.5
 * and d = 0, 1, 2, two dampings and two bandwidths, to 1e-4 (the sum's own
 * truncation). Known values: K = 1, d = 0 at bn 0.005 is bn times
 * 1 + 16 zeta^2 / (4 zeta^2 + 1)^2 bn (the header's law); a half-gain loop is
 * the closed form (2 K + 1) / 3 bn within 3%. The domain: NaN outside it.
 * Sabotage, each red here: K dropped, the delay dropped, `u^(1 + d)` taken as
 * `u^d`, the 1/2 of the one-sided integral dropped.
 */
static void
test_noise_bandwidth (void)
{
  const double bns[] = { 0.005, 0.02 }, zs[] = { 0.707, 1.5 };
  const double ks[] = { 1.0, 0.8, 0.5 };
  const int    ds[] = { 0, 1, 2 };
  for (size_t a = 0; a < 2; a++)
    for (size_t b = 0; b < 2; b++)
      for (size_t c = 0; c < 3; c++)
        for (size_t d = 0; d < 3; d++)
          {
            dp_loop_filter_state_t lf = { 0 };
            dp_loop_filter_init (&lf, bns[a], zs[b], 1.0);
            enum
            {
              NN = 400000
            };
            static double h[NN];
            double        phi = 0.0, sum2 = 0.0;
            for (int n = 0; n < NN; n++)
              {
                h[n] = phi;
                sum2 += phi * phi;
                const double fb = (n >= ds[d]) ? h[n - ds[d]] : 0.0;
                const double e  = ks[c] * ((n == 0 ? 1.0 : 0.0) - fb);
                phi += dp_loop_filter_step (&lf, e);
              }
            const double got = dp_loop_filter_delivered_bandwidth (
                bns[a], zs[b], ks[c], (double)ds[d]);
            DP_CHECK (fabs (got / (0.5 * sum2) - 1.0) < 1e-4);
          }
  /* known values */
  const double z   = 0.707;
  const double law = 1.0 + 16.0 * z * z / pow (4.0 * z * z + 1.0, 2.0) * 0.005;
  DP_CHECK (fabs (dp_loop_filter_delivered_bandwidth (0.005, z, 1.0, 0.0)
                      / 0.005 / law
                  - 1.0)
            < 5e-5);
  DP_CHECK_NEAR (dp_loop_filter_delivered_bandwidth (0.005, z, 0.8, 0.0),
                 0.004348, 2e-6);
  DP_CHECK (fabs (dp_loop_filter_delivered_bandwidth (0.005, z, 0.5, 0.0)
                      / 0.005 / ((2.0 * 0.5 + 1.0) / 3.0)
                  - 1.0)
            < 0.03);
  /* the delay widens it a little and is monotone */
  DP_CHECK (dp_loop_filter_delivered_bandwidth (0.005, z, 0.8, 0.5)
            > dp_loop_filter_delivered_bandwidth (0.005, z, 0.8, 0.0));
  DP_CHECK (dp_loop_filter_delivered_bandwidth (0.005, z, 0.8, 1.0)
            > dp_loop_filter_delivered_bandwidth (0.005, z, 0.8, 0.5));
  /* the object's own form: its bn and zeta, in bn's units (t = 4 here) */
  {
    dp_loop_filter_state_t lf = { 0 };
    dp_loop_filter_init (&lf, 0.002, z, 4.0);
    DP_CHECK (
        fabs (dp_loop_filter_noise_bandwidth (&lf, 0.8, 1.0)
              - dp_loop_filter_delivered_bandwidth (0.008, z, 0.8, 1.0) / 4.0)
        < 1e-15);
    DP_CHECK (isnan (dp_loop_filter_noise_bandwidth (&lf, 0.0, 0.0)));
  }
  /* the domain */
  DP_CHECK (isnan (dp_loop_filter_delivered_bandwidth (0.0, z, 1.0, 0.0)));
  DP_CHECK (isnan (dp_loop_filter_delivered_bandwidth (0.005, 0.0, 1.0, 0.0)));
  DP_CHECK (isnan (dp_loop_filter_delivered_bandwidth (0.005, z, 0.0, 0.0)));
  DP_CHECK (isnan (dp_loop_filter_delivered_bandwidth (0.005, z, 1.0, -1.0)));
  DP_CHECK (isnan (dp_loop_filter_delivered_bandwidth (NAN, z, 1.0, 0.0)));
}

/**
 * @brief dp_loop_filter_settle_time() against the loop itself.
 *
 * The filter closed around a unit-gain integrator, given a phase step of 1:
 * the last update whose error is over eps, counted, beside the closed form.
 * The simulation shares nothing with the function but the filter's gains,
 * so a wrong form in any damping regime (under, critical, over) moves the
 * two apart. bn*t is 0.002, where the discrete loop is the continuous one
 * to a part in a thousand; the tolerance is 1% plus two updates.
 * Sabotage, each red here: the under-damped phase dropped (asin(zeta) -> 0),
 * the envelope's rate halved, the critical form's (1 - wn*t) -> 1, the
 * over-damped slow pole swapped for the fast one, and the under-damped
 * bracket closed at three times eps.
 */
static void
test_settle_time (void)
{
  const double zs[]   = { 0.3, 0.5, 0.707, 0.95, 1.0, 1.5, 2.0 };
  const double es[]   = { 0.1, 0.02, 0.001 };
  const double sim_bn = 0.002;
  for (size_t i = 0; i < sizeof zs / sizeof zs[0]; i++)
    for (size_t j = 0; j < sizeof es / sizeof es[0]; j++)
      {
        /* Zeroed first: dp_loop_filter_init() sets the gains and leaves
           the integrator alone, so a loop on the stack starts from
           whatever was there. */
        dp_loop_filter_state_t lf = { 0 };
        dp_loop_filter_init (&lf, sim_bn, zs[i], 1.0);
        double th = 0.0, last = 0.0;
        for (int n = 0; n < 40000; n++)
          {
            const double e = 1.0 - th;
            if (fabs (e) > es[j])
              last = (double)n + 1.0;
            th += dp_loop_filter_step (&lf, e);
          }
        const double st = dp_loop_filter_settle_time (sim_bn, zs[i], es[j]);
        if (fabs (st - last) > 0.01 * last + 2.0)
          printf ("settle zeta %.3f eps %.3f: %.1f, the loop took %.1f\n",
                  zs[i], es[j], st, last);
        DP_CHECK (fabs (st - last) <= 0.01 * last + 2.0);
      }

  /* The numbers the header quotes, and the 1/bn law they are quoted in. */
  DP_CHECK_NEAR (dp_loop_filter_settle_time (1.0, 0.707, 0.02), 2.59, 0.005);
  DP_CHECK_NEAR (dp_loop_filter_settle_time (1.0, 0.707, 0.001), 4.91, 0.005);
  DP_CHECK_NEAR (dp_loop_filter_settle_time (0.005, 0.707, 0.02),
                 200.0 * dp_loop_filter_settle_time (1.0, 0.707, 0.02), 1e-6);

  /* Continuous through critical damping: the three forms meet. */
  DP_CHECK_NEAR (dp_loop_filter_settle_time (1.0, 1.0 - 1e-5, 0.02),
                 dp_loop_filter_settle_time (1.0, 1.0, 0.02), 1e-3);
  DP_CHECK_NEAR (dp_loop_filter_settle_time (1.0, 1.0 + 1e-5, 0.02),
                 dp_loop_filter_settle_time (1.0, 1.0, 0.02), 1e-3);

  /* The edges: settled at once, and never. */
  DP_CHECK (dp_loop_filter_settle_time (0.01, 0.707, 1.0) == 0.0);
  DP_CHECK (isinf (dp_loop_filter_settle_time (0.0, 0.707, 0.02)));
  DP_CHECK (isinf (dp_loop_filter_settle_time (0.01, 0.0, 0.02)));
  DP_CHECK (isinf (dp_loop_filter_settle_time (0.01, 0.707, 0.0)));
  DP_CHECK (isinf (dp_loop_filter_settle_time (NAN, 0.707, 0.02)));
  DP_CHECK (isinf (dp_loop_filter_settle_time (0.01, 0.707, NAN)));
}

int
main (void)
{
  const double bn = 0.02, zeta = 0.707, t = 1.0;

  /* ------------------------------------------------------------------ *
   * 1. Lifecycle: create/init parity, calloc-zeroed integ, destroy(NULL)
   * ------------------------------------------------------------------ */
  {
    dp_loop_filter_state_t *lf = dp_loop_filter_create (bn, zeta, t);
    DP_CHECK (lf != NULL);
    if (!lf)
      return 1;

    /* create() is calloc + init(), so the integrator starts at zero on the
       heap path. Section 5 covers the path where it does not. */
    DP_CHECK (lf->integ == 0.0);

    dp_loop_filter_state_t emb;
    memset (&emb, 0, sizeof emb);
    dp_loop_filter_init (&emb, bn, zeta, t);
    DP_CHECK (emb.kp == lf->kp);
    DP_CHECK (emb.ki == lf->ki);
    DP_CHECK (emb.bn == lf->bn);
    DP_CHECK (emb.zeta == lf->zeta);
    DP_CHECK (emb.t == lf->t);
    DP_CHECK (emb.integ == lf->integ);

    dp_loop_filter_destroy (lf);

    /* "@param state May be NULL" — the claim is that this is a no-op, and
       until now nothing ran it. */
    dp_loop_filter_destroy (NULL);

    /* gh-740: create() is the UNTRUSTED boundary — a Python caller's
       arbitrary doubles arrive through it — and rejects every domain
       violation. init() is deliberately left unguarded (§10): it is the
       by-value path whose seven embedders all validate upstream, and the
       asymmetry is the decision, not an oversight. */
    dp_loop_filter_state_t *edge = dp_loop_filter_create (0.0, zeta, t);
    DP_CHECK (edge != NULL); /* bn = 0 is IN the domain — see §10 */
    dp_loop_filter_destroy (edge);

    DP_CHECK (dp_loop_filter_create (-1e-9, zeta, t) == NULL);
    DP_CHECK (dp_loop_filter_create (bn, zeta, 0.0) == NULL);
    DP_CHECK (dp_loop_filter_create (bn, zeta, -1.0) == NULL);
    DP_CHECK (dp_loop_filter_create (bn, 0.0, t) == NULL);
    DP_CHECK (dp_loop_filter_create (bn, -1.0, t) == NULL);
    /* Non-finite in any argument: t = INFINITY used to give NaN gains, and
       a NaN gain poisons every later update permanently. */
    DP_CHECK (dp_loop_filter_create (INFINITY, zeta, t) == NULL);
    DP_CHECK (dp_loop_filter_create (bn, INFINITY, t) == NULL);
    DP_CHECK (dp_loop_filter_create (bn, zeta, INFINITY) == NULL);
    DP_CHECK (dp_loop_filter_create (NAN, zeta, t) == NULL);
    DP_CHECK (dp_loop_filter_create (bn, NAN, t) == NULL);
    DP_CHECK (dp_loop_filter_create (bn, zeta, NAN) == NULL);
  }

  /* ------------------------------------------------------------------ *
   * 2. The gains are the canonical form (independent parameterisation)
   * ------------------------------------------------------------------ */
  {
    static const double bns[]   = { 0.001, 0.005, 0.01, 0.02, 0.05, 0.2 };
    static const double zetas[] = { 0.5, 0.707, 0.9 };
    static const double ts[]    = { 0.125, 0.5, 1.0, 4.0 };

    for (size_t i = 0; i < sizeof bns / sizeof *bns; i++)
      for (size_t j = 0; j < sizeof zetas / sizeof *zetas; j++)
        for (size_t k = 0; k < sizeof ts / sizeof *ts; k++)
          {
            double want_kp, want_ki;
            rice_gains (bns[i], zetas[j], ts[k], &want_kp, &want_ki);

            dp_loop_filter_state_t s;
            memset (&s, 0, sizeof s);
            dp_loop_filter_init (&s, bns[i], zetas[j], ts[k]);

            /* Relative tolerance: the two forms differ by a factor of 4 top
               and bottom, so they are not bit-identical even when exact. */
            DP_CHECK_NEAR (s.kp, want_kp, 1e-12 * fabs (want_kp) + 1e-15);
            DP_CHECK_NEAR (s.ki, want_ki, 1e-12 * fabs (want_ki) + 1e-15);

            /* Both gains are positive across the whole declared domain —
               the sign convention every embedder's steer depends on. */
            DP_CHECK (s.kp > 0.0 && s.ki > 0.0);
          }
  }

  /* ------------------------------------------------------------------ *
   * 3. init stores bn, zeta and t
   * ------------------------------------------------------------------ */
  {
    dp_loop_filter_state_t s;
    memset (&s, 0, sizeof s);
    dp_loop_filter_init (&s, 0.031, 0.61, 2.5);
    DP_CHECK (s.bn == 0.031);
    DP_CHECK (s.zeta == 0.61);
    DP_CHECK (s.t == 2.5);
  }

  /* ------------------------------------------------------------------ *
   * 4. The PI recurrence, and the ramp under a constant error
   * ------------------------------------------------------------------ */
  {
    dp_loop_filter_state_t *lf = dp_loop_filter_create (bn, zeta, t);

    /* First update on a unit error: integ = ki, control = ki + kp. */
    double ctl = dp_loop_filter_step (lf, 1.0);
    DP_CHECK_NEAR (lf->integ, lf->ki, 1e-15);
    DP_CHECK_NEAR (ctl, lf->ki + lf->kp, 1e-15);

    /* The integrator ramps LINEARLY for a constant error, which is what
       makes it a rate estimate rather than a smoothed error. */
    for (int i = 0; i < 9; i++)
      (void)dp_loop_filter_step (lf, 1.0);
    DP_CHECK_NEAR (lf->integ, 10.0 * lf->ki, 1e-12);

    /* The proportional term is instantaneous: with the integrator held, the
       control tracks the error's sign and scale with no memory at all. */
    lf->integ  = 0.0;
    double neg = dp_loop_filter_step (lf, -1.0);
    DP_CHECK_NEAR (neg, -(lf->ki + lf->kp), 1e-15);

    dp_loop_filter_destroy (lf);
  }

  /* ------------------------------------------------------------------ *
   * 5. init does NOT touch integ — the embedding contract
   *
   * Every one of the seven embedders relies on this, and two of them
   * (costas, carrier_mpsk) rely on it POSITIVELY: they seed the integrator
   * to a known carrier offset and would lose it if init zeroed. It is also
   * what makes dp_loop_filter_init() usable as a retune (section 7).
   * ------------------------------------------------------------------ */
  {
    dp_loop_filter_state_t s;
    memset (&s, 0, sizeof s);
    dp_loop_filter_init (&s, bn, zeta, t);

    const double sentinel = -3.25;
    s.integ               = sentinel;
    double kp_before      = s.kp;

    dp_loop_filter_init (&s, 0.05, zeta, t); /* a real retune */

    DP_CHECK (s.integ == sentinel); /* untouched, bit-exact */
    DP_CHECK (s.kp != kp_before);   /* and the gains really did move */
  }

  /* ------------------------------------------------------------------ *
   * 6. reset zeroes the integrator and keeps BOTH gains
   * ------------------------------------------------------------------ */
  {
    dp_loop_filter_state_t *lf = dp_loop_filter_create (bn, zeta, t);
    for (int i = 0; i < 10; i++)
      (void)dp_loop_filter_step (lf, 1.0);
    DP_CHECK (lf->integ != 0.0);

    double kp_before = lf->kp, ki_before = lf->ki;
    dp_loop_filter_reset (lf);

    DP_CHECK (lf->integ == 0.0);
    DP_CHECK (lf->kp == kp_before);
    DP_CHECK (lf->ki == ki_before); /* ki was never checked before */
    DP_CHECK (lf->bn == bn && lf->zeta == zeta && lf->t == t);

    dp_loop_filter_destroy (lf);
  }

  /* ------------------------------------------------------------------ *
   * 7. configure retunes without disturbing the integrator
   * ------------------------------------------------------------------ */
  {
    dp_loop_filter_state_t *lf = dp_loop_filter_create (bn, zeta, t);
    (void)dp_loop_filter_step (lf, 2.0);

    double integ_before = lf->integ, kp_before = lf->kp;
    DP_CHECK (dp_loop_filter_configure (lf, 0.05, zeta, t) == DP_OK);

    DP_CHECK (lf->integ == integ_before); /* the estimate survives */
    DP_CHECK (lf->bn == 0.05);
    DP_CHECK (lf->kp != kp_before);

    /* A retune outside dp_loop_filter_params_ok() is refused and writes
       nothing: a NaN poisoned the gains for good, and a negative bn with
       zeta >= 1 zeroed the denominator (doppler#2103). */
    {
      const dp_loop_filter_state_t held     = *lf;
      const double                 bad[][3] = { { NAN, zeta, t },
                                                { -1.25, 1.0, t },
                                                { 0.05, INFINITY, t },
                                                { 0.05, zeta, 0.0 },
                                                { 0.05, 0.0, t } };
      for (size_t k = 0; k < sizeof bad / sizeof *bad; k++)
        DP_CHECK (
            dp_loop_filter_configure (lf, bad[k][0], bad[k][1], bad[k][2])
            == DP_ERR_INVALID);
      DP_CHECK (memcmp (lf, &held, sizeof held) == 0);
    }
    /* The predicate is total: a finite bn whose gains overflow (th^2 = inf,
       ki = inf/inf) is outside it, and a large one whose gains stay finite
       is inside it, so it refuses exactly what would run NaN
       (doppler#2128). */
    DP_CHECK (!dp_loop_filter_params_ok (1e200, 0.707, 1.0));
    DP_CHECK (dp_loop_filter_create (1e200, 0.707, 1.0) == NULL);
    DP_CHECK (dp_loop_filter_configure (lf, 1e200, 0.707, 1.0)
              == DP_ERR_INVALID);
    DP_CHECK (dp_loop_filter_params_ok (1e100, 0.707, 1.0));

    /* configure and init are the same operation; a caller with an embedded
       state uses init and must get the identical result. */
    dp_loop_filter_state_t viaInit;
    memset (&viaInit, 0, sizeof viaInit);
    dp_loop_filter_init (&viaInit, 0.05, zeta, t);
    DP_CHECK (viaInit.kp == lf->kp && viaInit.ki == lf->ki);

    dp_loop_filter_destroy (lf);
  }

  /* ------------------------------------------------------------------ *
   * 8. steps() == repeated step(), integrator carried across calls
   *
   * The block entry point had no C-level caller and no C-level test; its
   * only caller in the tree is the Python binding.
   * ------------------------------------------------------------------ */
  {
    enum
    {
      N = 64
    };
    double x[N], got[N];

    /* A varied, sign-changing error — a constant one would pass even if the
       loop dropped or reordered elements. */
    for (int i = 0; i < N; i++)
      x[i] = sin (0.37 * i) + 0.25 * cos (1.9 * i);

    dp_loop_filter_state_t *blk = dp_loop_filter_create (bn, zeta, t);
    dp_loop_filter_state_t *ref = dp_loop_filter_create (bn, zeta, t);

    /* Split the block in two so the carry ACROSS calls is exercised, not
       just the carry within one. */
    dp_loop_filter_steps (blk, x, got, 20);
    dp_loop_filter_steps (blk, x + 20, got + 20, (size_t)(N - 20));

    for (int i = 0; i < N; i++)
      {
        double want = dp_loop_filter_step (ref, x[i]);
        /* Same inline function, but inlined at two different call sites, so
           an FMA contraction can differ by an ULP on arm64 — the same
           allowance section 11 makes. A real ordering bug is O(1). */
        DP_CHECK_NEAR (got[i], want, 1e-12);
      }

    /* The integrator itself must agree, not merely the outputs. */
    DP_CHECK_NEAR (blk->integ, ref->integ, 1e-12);

    /* n == 0 is a no-op, not a read of x. */
    double before = blk->integ;
    dp_loop_filter_steps (blk, NULL, NULL, 0);
    DP_CHECK (blk->integ == before);

    dp_loop_filter_destroy (blk);
    dp_loop_filter_destroy (ref);
  }

  /* ------------------------------------------------------------------ *
   * 9. steps() with out aliasing x
   *
   * "@param out Control-value array (length >= n; may alias @p x)". A
   * two-pass implementation would satisfy section 8 and fail here, which is
   * why this is its own section rather than a line in that one.
   * ------------------------------------------------------------------ */
  {
    enum
    {
      N = 48
    };
    double x[N], sep[N], both[N];

    for (int i = 0; i < N; i++)
      x[i] = sin (0.11 * i) - 0.4;

    dp_loop_filter_state_t *a = dp_loop_filter_create (bn, zeta, t);
    dp_loop_filter_state_t *b = dp_loop_filter_create (bn, zeta, t);

    dp_loop_filter_steps (a, x, sep, N); /* separate buffers */

    memcpy (both, x, sizeof both);
    dp_loop_filter_steps (b, both, both, N); /* fully aliased */

    for (int i = 0; i < N; i++)
      DP_CHECK_NEAR (both[i], sep[i], 1e-12);

    dp_loop_filter_destroy (a);
    dp_loop_filter_destroy (b);
  }

  /* ------------------------------------------------------------------ *
   * 10. The declared domain's edge, and what lies outside it
   *
   * The header declares bn >= 0 and t > 0. create() enforces them (§1);
   * init() deliberately does not, because it is the by-value path and its
   * seven embedders validate upstream — guarding an internal guarantee is
   * error handling this project does not write. gh-740 is where that split
   * was decided; this section is what pins the unguarded half.
   * ------------------------------------------------------------------ */
  {
    /* bn = 0 is IN the declared domain, and it means a frozen loop: both
       gains are exactly zero, so the control is whatever the integrator
       already held and no error can ever change it. A caller can rely on
       this — it is how a loop is held open. */
    dp_loop_filter_state_t z;
    memset (&z, 0, sizeof z);
    dp_loop_filter_init (&z, 0.0, zeta, t);
    DP_CHECK (z.kp == 0.0 && z.ki == 0.0);

    z.integ = 0.75;
    for (int i = 0; i < 100; i++)
      DP_CHECK (dp_loop_filter_step (&z, 1.0) == 0.75);
    DP_CHECK (z.integ == 0.75);

    /* Outside the domain the object does not complain. These assert only
       that the gains stay FINITE — deliberately weaker than the values,
       so that adding the validation the header implies does not turn this
       section red. What the values ARE is recorded in the certification
       report, and the missing validation is filed as an issue. */
    dp_loop_filter_state_t bad;

    memset (&bad, 0, sizeof bad);
    dp_loop_filter_init (&bad, bn, zeta, 0.0); /* t = 0, declared t > 0 */
    DP_CHECK (isfinite (bad.kp) && isfinite (bad.ki));

    memset (&bad, 0, sizeof bad);
    dp_loop_filter_init (&bad, -0.01, zeta, t); /* bn < 0, declared bn >= 0 */
    DP_CHECK (isfinite (bad.kp) && isfinite (bad.ki));
  }

  /* ------------------------------------------------------------------ *
   * 11. Serialized state
   * ------------------------------------------------------------------ */
  {
    dp_loop_filter_state_t *a = dp_loop_filter_create (0.01, 0.707, 1.0);
    for (int i = 0; i < 30; i++)
      (void)dp_loop_filter_step (a, 0.1);

    unsigned char blob[64];
    DP_CHECK (dp_loop_filter_state_bytes (a) <= sizeof blob);
    dp_loop_filter_get_state (a, blob);

    double refv = 0.0;
    for (int i = 0; i < 10; i++)
      refv = dp_loop_filter_step (a, 0.1); /* reference continuation */

    dp_loop_filter_state_t *b = dp_loop_filter_create (0.01, 0.707, 1.0);
    DP_CHECK (dp_loop_filter_set_state (b, blob) == DP_OK);

    /* The envelope rejects a clobbered blob rather than reinterpreting it,
       and leaves the target untouched when it does. */
    double integ_after_restore = b->integ;
    blob[0] ^= (unsigned char)0xFF;
    DP_CHECK (dp_loop_filter_set_state (b, blob) == DP_ERR_INVALID);
    DP_CHECK (b->integ == integ_after_restore);
    blob[0] ^= (unsigned char)0xFF;

    double gotv = 0.0;
    for (int i = 0; i < 10; i++)
      gotv = dp_loop_filter_step (b, 0.1);
    /* The restored integrator is bit-identical (whole-struct snapshot); the
     * two continuation loops can still differ by an FMA-contraction ULP on
     * arm64 (clang fuses `integ + kp*x` differently per call site), so compare
     * with a tolerance — a real restore bug would be O(1), far above this. */
    DP_CHECK_NEAR (refv, gotv, 1e-12);
    dp_loop_filter_destroy (b);

    /* A restore into a DIFFERENTLY-configured instance: the snapshot is the
       whole struct, so the blob's configuration wins and the target is
       silently retuned to the source's bandwidth. That is the documented
       POD design, and it is a caller-visible consequence worth pinning —
       a restore is not only a memory transfer. */
    dp_loop_filter_state_t *c = dp_loop_filter_create (0.05, 0.5, 4.0);
    DP_CHECK (c->bn == 0.05);
    DP_CHECK (dp_loop_filter_set_state (c, blob) == DP_OK);
    DP_CHECK (c->bn == 0.01);
    DP_CHECK (c->zeta == 0.707);
    DP_CHECK (c->t == 1.0);
    DP_CHECK (c->kp == a->kp && c->ki == a->ki);
    dp_loop_filter_destroy (c);

    dp_loop_filter_destroy (a);
  }

  /* The natural frequency, now public because every closed form about this
     loop is written in it (loop_filter_core.h). */
  check_wn (bn, zeta, t);
  check_wn (0.005, 0.707, 1.0);
  check_wn (0.05, 1.0, 4.0);

  /* The number the header quotes: wn = 1.8857*bn at zeta = 0.707. Callers
     size ramp tolerances against it, so it is pinned as a value and not only
     as a relationship. */
  DP_CHECK_NEAR (dp_loop_filter_wn (0.005, 0.707), 1.8857 * 0.005, 1e-6);

  /* Linear in bn, which is what makes a symbol-rate-normalised bn give a
     per-symbol wn — the property every ramp law here depends on. */
  DP_CHECK_NEAR (dp_loop_filter_wn (0.02, 0.707),
                 4.0 * dp_loop_filter_wn (0.005, 0.707), 1e-12);

  /* And it is the SAME number dp_loop_filter_init() used: theta = wn*t/2
     drives the gains, so a wn that drifted from the gains would break this. */
  {
    dp_loop_filter_state_t s;
    double                 kp, ki;
    dp_loop_filter_init (&s, bn, zeta, t);
    rice_gains (bn, zeta, t, &kp, &ki);
    DP_CHECK_NEAR (s.kp, kp, 1e-12);
    DP_CHECK_NEAR (s.ki, ki, 1e-12);
  }

  /* set_state refuses a payload dp_loop_filter_state_ok() refuses
     (doppler#2641): the gains are restored verbatim, so a forged NaN or
     infinite gain -- what create() refuses (#2103) -- used to land. The
     integrator is deliberately not checked: a NaN in it is garbage in
     (#2128). Each
     forged blob passes the envelope; the target's own blob is
     byte-identical after the refusal. */
  {
    dp_loop_filter_state_t *a = dp_loop_filter_create (0.01, 0.707, 1.0);
    for (int i = 0; i < 30; i++)
      (void)dp_loop_filter_step (a, 0.1);
    unsigned char blob[64], before[64];
    size_t        sb = dp_loop_filter_state_bytes (a);
    DP_CHECK (sb <= sizeof blob);
    dp_loop_filter_get_state (a, before);
    const size_t off[] = {
      offsetof (dp_loop_filter_state_t, kp),
      offsetof (dp_loop_filter_state_t, ki),
      offsetof (dp_loop_filter_state_t, bn),
      offsetof (dp_loop_filter_state_t, zeta),
      offsetof (dp_loop_filter_state_t, t),
    };
    const double bad[] = { NAN, INFINITY, -INFINITY };
    for (size_t f = 0; f < sizeof off / sizeof off[0]; f++)
      for (size_t k = 0; k < sizeof bad / sizeof bad[0]; k++)
        DP_STATE_FORGE_TEST (dp_loop_filter, a, LOOP_FILTER_STATE_MAGIC,
                             LOOP_FILTER_STATE_VERSION,
                             sizeof (dp_state_hdr_t) + off[f], &bad[k],
                             sizeof (double));
    /* A finite but absurd gain is not one this bn, zeta and t give. */
    memcpy (blob, before, sb);
    double absurd = 1e6;
    memcpy (blob + sizeof (dp_state_hdr_t)
                + offsetof (dp_loop_filter_state_t, kp),
            &absurd, sizeof absurd);
    DP_CHECK (dp_loop_filter_set_state (a, blob) == DP_ERR_INVALID);
    /* Positive control: the undoctored blob restores. */
    DP_CHECK (dp_loop_filter_set_state (a, before) == DP_OK);
    dp_loop_filter_destroy (a);
  }

  /* dp_loop_filter_embedded_ok(): an embedding's all-zero struct (its owner
     has not run init) is accepted, a seeded filter is accepted, and anything
     else must still match its own bn, zeta and t. The standalone predicate
     refuses the zero struct, which is why the two exist. */
  {
    dp_loop_filter_state_t z;
    memset (&z, 0, sizeof z);
    DP_CHECK (dp_loop_filter_embedded_ok (&z));
    DP_CHECK (!dp_loop_filter_state_ok (&z));
    dp_loop_filter_state_t s;
    dp_loop_filter_init (&s, 0.01, 0.707, 1.0);
    DP_CHECK (dp_loop_filter_embedded_ok (&s));
    s.kp = NAN;
    DP_CHECK (!dp_loop_filter_embedded_ok (&s));
    dp_loop_filter_init (&s, 0.01, 0.707, 1.0);
    z.integ = 1.0; /* not all-zero, and not a live filter either */
    DP_CHECK (!dp_loop_filter_embedded_ok (&z));
    s.ki = 0.0; /* gains that do not match this bn, zeta, t */
    DP_CHECK (!dp_loop_filter_embedded_ok (&s));
  }

  test_settle_time ();
  test_noise_bandwidth ();

  DP_TEST_END ("test_loop_filter_core");
}
