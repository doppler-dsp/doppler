/*
 * test_ddcr_core.c — C-level unit tests for the real-input DDC.
 *
 * The real twin of test_ddc_core.c: same two flavors (dp_ddcr_create /
 * dp_ddcr_create_matched), same two control ports, plus the halfband R2C front
 * end this type adds. Also the integration gate for the whole chain's
 * serializers (hbdecim_r2c -> LO -> RateConverter), none of which have a
 * standalone C target.
 */
#include "doppler/RateConverter/RateConverter_core.h"
#include "doppler/cic/cic_core.h"
#include "doppler/ddcr/ddcr_core.h"
#include "doppler/ddcr/ddcr_private.h"
#include "doppler/dp_complex.h"
#include "doppler/lo/lo_core.h"
#include "doppler/resample/resample_core.h"
#include "dp_chunk_inv.h"
#include "dp_consumed_test.h"
#include "dp_mf_test.h"
#include "dp_push_until_test.h"
#include "dp_rng_test.h"
#include "dp_round_test.h"
#include "dp_test.h"
#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ── dp_ddcr_run pure-transducer round-trip ──────────────────────────────────
 * The stateless `dp_ddcr_run(state_in, state_out, …)` face: a whole-stream
 * reference run, then a split where the first half emits its state and a
 * fresh engine restores it, plus the corrupted-blob path (set_state rejects
 * -> run returns 0).
 *
 * The rate steers the RateConverter plan, so this also exercises the CIC and
 * Resampler stage serializers: ddcr's cascade runs at 2*rate, so rate 0.0625
 * -> RC 0.125 -> CIC(/8), and rate 0.375 -> RC 0.75 -> Resampler. The
 * rate=0.25 case below covers the halfband plan. */
static void
test_run_roundtrip (double norm_freq, double rate)
{
  const size_t    L = 1024, cut = 391, CAP = 2048;
  float          *in   = malloc (L * sizeof (float));
  float _Complex *outA = malloc (CAP * sizeof (float _Complex));
  float _Complex *outB = malloc (CAP * sizeof (float _Complex));
  for (size_t i = 0; i < L; i++)
    in[i] = (float)cos (0.11 * (double)i) + 0.5f * (float)sin (0.029 * i);

  dp_ddcr_state_t *ra = dp_ddcr_create (norm_freq, rate, 0);
  size_t           nA = dp_ddcr_run (ra, NULL, NULL, in, L, outA, CAP);
  dp_ddcr_destroy (ra);

  dp_ddcr_state_t *r1   = dp_ddcr_create (norm_freq, rate, 0);
  size_t           sb   = dp_ddcr_state_bytes (r1);
  void            *blob = malloc (sb);
  size_t           nB   = dp_ddcr_run (r1, NULL, blob, in, cut, outB, CAP);
  dp_ddcr_destroy (r1);

  dp_ddcr_state_t *r2 = dp_ddcr_create (norm_freq, rate, 0);
  nB += dp_ddcr_run (r2, blob, NULL, in + cut, L - cut, outB + nB, CAP - nB);
  dp_ddcr_destroy (r2);

  DP_CHECK (nA == nB);
  int bad = 0;
  for (size_t i = 0; i < nA && i < nB; i++)
    /* Restored vs continuous output matches up to FMA-grouping ULPs at the
     * split boundary: the CIC / Resampler taps contract differently across
     * the cut on arm64 (the halfband plan is grouping-invariant, hence exact
     * there). A real state-restore bug would be O(1) — far above tol. */
    if (!dp_cnearf (outA[i], outB[i], 1e-3f))
      bad++;
  DP_CHECK (bad == 0);

  /* a corrupted state_in must make dp_ddcr_run reject (set_state != 0) -> 0
   * out
   */
  dp_ddcr_state_t *r3 = dp_ddcr_create (norm_freq, rate, 0);
  dp_ddcr_get_state (r3, blob);
  ((char *)blob)[0] ^= (char)0xFF; /* clobber the header magic */
  DP_CHECK (dp_ddcr_run (r3, blob, NULL, in, cut, outB, CAP) == 0);
  dp_ddcr_destroy (r3);

  free (blob);
  free (in);
  free (outA);
  free (outB);
}

/* Full-chain serialize / restore mid-stream, bit-for-bit. */
static void
test_state_roundtrip (void)
{
  const double    norm_freq = -0.3, rate = 0.25;
  const size_t    L = 4096, cut = 1503, CAP = 2048;
  float          *in   = malloc (L * sizeof (float));
  float _Complex *outA = malloc (CAP * sizeof (float _Complex));
  float _Complex *outB = malloc (CAP * sizeof (float _Complex));
  for (size_t i = 0; i < L; i++)
    in[i] = (float)cos (0.17 * (double)i) + 0.5f * (float)sin (0.013 * i);

  dp_ddcr_state_t *ra = dp_ddcr_create (norm_freq, rate, 0);
  size_t           nA = dp_ddcr_execute (ra, in, L, outA, CAP);
  dp_ddcr_destroy (ra);

  dp_ddcr_state_t *r1   = dp_ddcr_create (norm_freq, rate, 0);
  size_t           nB   = dp_ddcr_execute (r1, in, cut, outB, CAP);
  size_t           sb   = dp_ddcr_state_bytes (r1);
  void            *blob = malloc (sb);
  dp_ddcr_get_state (r1, blob);
  dp_ddcr_destroy (r1);

  dp_ddcr_state_t *r2 = dp_ddcr_create (norm_freq, rate, 0);
  DP_CHECK (dp_ddcr_set_state (r2, blob) == DP_OK);
  /* a mismatched-rate engine must reject the blob */
  dp_ddcr_state_t *rbad = dp_ddcr_create (norm_freq, 0.2, 0);
  DP_CHECK (dp_ddcr_set_state (rbad, blob) == DP_ERR_INVALID);
  dp_ddcr_destroy (rbad);

  nB += dp_ddcr_execute (r2, in + cut, L - cut, outB + nB, CAP - nB);
  dp_ddcr_destroy (r2);
  free (blob);

  DP_CHECK (nA == nB);
  int bad = 0;
  for (size_t i = 0; i < nA && i < nB; i++)
    if (crealf (outA[i]) != crealf (outB[i])
        || cimagf (outA[i]) != cimagf (outB[i]))
      bad++;
  DP_CHECK (bad == 0);
  free (in);
  free (outA);
  free (outB);
}

/* The two constructors are the two flavors; the rate bound is the halfband's.
 */
static void
test_flavors_and_invalid_params (void)
{
  dp_ddcr_state_t *plain = dp_ddcr_create (0.0, 0.25, 0);
  DP_CHECK (plain != NULL);
  DP_CHECK (dp_ddcr_get_clipped (plain) == false);
  dp_ddcr_destroy (plain);

  /* rate >= 0.5 — the halfband already took a factor of two */
  DP_CHECK (dp_ddcr_create (0.0, 0.5, 0) == NULL);
  DP_CHECK (dp_ddcr_create (0.0, 0.0, 0) == NULL);
  DP_CHECK (
      dp_ddcr_create_matched (0.0, 0.25, DP_RC_PULSE_NONE, 0.35, 8, 2.0, 1024)
      == NULL);
  DP_CHECK (
      dp_ddcr_create_matched (0.0, 0.6, DP_RC_PULSE_RRC, 0.35, 8, 2.0, 1024)
      == NULL);

  dp_ddcr_state_t *m = dp_ddcr_create_matched (0.0, 0.125, DP_RC_PULSE_RRC,
                                               0.35, 8, 2.0, 1024);
  DP_CHECK (m != NULL);
  dp_ddcr_destroy (m);
  dp_ddcr_state_t *r = dp_ddcr_create_matched (0.0, 0.125, DP_RC_PULSE_IANDD,
                                               0.35, 4, 4.0, 256);
  DP_CHECK (r != NULL);
  dp_ddcr_destroy (r);
}

/* The frequency port is the fine LO's own axis — at the INTERMEDIATE rate,
 * which is where this type's LO lives. */
static void
test_freq_port_is_the_lo_axis (void)
{
  const double    f = 0.037, rate = 0.125;
  const size_t    L = 2048, CAP = 512;
  float          *in   = malloc (L * sizeof (float));
  float _Complex *outA = malloc (CAP * sizeof (float _Complex));
  float _Complex *outB = malloc (CAP * sizeof (float _Complex));
  for (size_t i = 0; i < L; i++)
    in[i] = (float)(0.25 * cos (0.11 * (double)i));

  dp_ddcr_state_t *a = dp_ddcr_create_matched (0.0, rate, DP_RC_PULSE_RRC,
                                               0.35, 8, 2.0, 1024);
  dp_ddcr_state_t *b
      = dp_ddcr_create_matched (f, rate, DP_RC_PULSE_RRC, 0.35, 8, 2.0, 1024);
  size_t nA = dp_ddcr_execute_ctrl (a, in, L, 0.0, f, outA, CAP);
  size_t nB = dp_ddcr_execute_ctrl (b, in, L, 0.0, 0.0, outB, CAP);

  DP_CHECK (nA == nB);
  /* The same LO reached two ways: equal to float rounding, not to the bit.
   * Under -ffast-math aarch64 contracts the two paths' multiply-adds
   * differently (#1561). The bound is relative to the output's own peak:
   * rounding through this chain is ~1e-6 of it, while a 0.1% LO error
   * (f * 1.001 on one path) already misses by 2e-3 of it. */
  float dmax = 0.0f, amax = 0.0f;
  for (size_t i = 0; i < nA && i < nB; i++)
    {
      dmax = fmaxf (dmax, cabsf (outA[i] - outB[i]));
      amax = fmaxf (amax, cabsf (outB[i]));
    }
  if (!(dmax <= 1e-4f * amax))
    DP_TEST_ERR ("freq port vs LO: max |diff| %.3g at peak |out| %.3g\n",
                 (double)dmax, (double)amax);
  DP_CHECK (amax > 0.0f && dmax <= 1e-4f * amax);
  DP_CHECK (dp_ddcr_get_norm_freq (a) == 0.0); /* centre untouched */

  dp_ddcr_destroy (a);
  dp_ddcr_destroy (b);
  free (in);
  free (outA);
  free (outB);
}

/* Push == block with both ports off centre, bit for bit. The halfband
 * consumes two inputs per LO step, so half the pushes emit nothing at all and
 * the parity must survive the split. On AArch64 it did not, in the last bit,
 * until the mixes were kept scalar and unfused (doppler#1896). */
static void
test_push_equals_block (void)
{
  const double    rate = 0.125, rctrl = 0.002, fctrl = 0.01;
  const size_t    L = 2048, CAP = 512;
  float          *in   = malloc (L * sizeof (float));
  float _Complex *outA = malloc (CAP * sizeof (float _Complex));
  float _Complex *outB = malloc (CAP * sizeof (float _Complex));
  for (size_t i = 0; i < L; i++)
    in[i] = (float)(0.25 * cos (0.11 * (double)i));

  dp_ddcr_state_t *a = dp_ddcr_create_matched (-0.7, rate, DP_RC_PULSE_RRC,
                                               0.35, 8, 2.0, 1024);
  dp_ddcr_state_t *b = dp_ddcr_create_matched (-0.7, rate, DP_RC_PULSE_RRC,
                                               0.35, 8, 2.0, 1024);
  size_t nA = dp_ddcr_execute_ctrl (a, in, L, rctrl, fctrl, outA, CAP);
  size_t nB = 0;
  for (size_t i = 0; i < L; i++)
    nB += dp_ddcr_execute_ctrl_push (b, in[i], rctrl, fctrl, outB + nB,
                                     CAP - nB);
  DP_CHECK (nA == nB);
  DP_CHECK (nA > 0 && memcmp (outA, outB, nA * sizeof *outA) == 0);
  dp_ddcr_destroy (a);
  dp_ddcr_destroy (b);
  free (in);
  free (outA);
  free (outB);
}

/* End to end from a real ADC stream: the same RRC-BPSK the complex suite
 * measures, real-sampled. This chain reaches -60 dB where the complex one
 * reaches -45: its cascade sees 2*rate and plans halfbands instead of the
 * CIC(8) whose alias floor limits the other. */
static void
test_matched_recovers_symbols (void)
{
  const double sps = 16.0, fc = 0.09375, rate = 2.0 / 16.0;
  double       best = 1e9;

  for (int j = 0; j < 16; j++)
    {
      size_t          n;
      float _Complex *x  = mf_tx (sps, j / 16.0, fc, &n);
      float _Complex *y  = calloc (n, sizeof *y);
      float          *xr = malloc (n * sizeof (float));
      DP_CHECK (x != NULL && y != NULL && xr != NULL);
      if (!x || !y || !xr)
        {
          free (x);
          free (y);
          free (xr);
          return;
        }
      for (size_t i = 0; i < n; i++)
        xr[i] = crealf (x[i]); /* the same signal, real-sampled */

      /* Tuning is at the intermediate rate: -(2*fc + 0.5). */
      dp_ddcr_state_t *r
          = dp_ddcr_create_matched (-(2.0 * fc + 0.5), rate, DP_RC_PULSE_RRC,
                                    MF_BETA, MF_SPAN, 2.0, 1024);
      size_t ny = dp_ddcr_execute (r, xr, n, y, n);
      double e  = mf_evm_db (y, ny);
      if (e < best)
        best = e;
      dp_ddcr_destroy (r);
      free (x);
      free (y);
      free (xr);
    }

  DP_CHECK (best < -50.0); /* measured -59.8 dB (halfband cascade) */
  if (best >= -50.0)
    DP_TEST_ERR ("  matched DdcR EVM: %.1f dB\n", best);
}

/* The CIC's silent input bound reaches through the real front end too. */
static void
test_clipped_forwards (void)
{
  const size_t    L   = 1024;
  float          *in  = malloc (L * sizeof (float));
  float _Complex *out = malloc (L * sizeof (float _Complex));
  for (size_t i = 0; i < L; i++)
    /* Past the CIC's full scale as built, DP_CIC_PAPR_WIDE. */
    in[i] = (float)(2.0 * DP_CIC_PAPR_WIDE * cos (0.11 * (double)i));

  dp_ddcr_state_t *r = dp_ddcr_create_matched (
      0.0, 2.0 / 64.0, DP_RC_PULSE_RRC, 0.35, 8, 2.0, 1024);
  DP_CHECK (dp_ddcr_get_clipped (r) == false);
  dp_ddcr_execute (r, in, L, out, L);
  DP_CHECK (dp_ddcr_get_clipped (r) == true);
  dp_ddcr_reset (r);
  DP_CHECK (dp_ddcr_get_clipped (r) == false);
  dp_ddcr_destroy (r);

  free (in);
  free (out);
}

/* The execute scratch persists in the state (doppler#2650): grown once to
 * the largest block, then reused -- the same buffer for an equal or smaller
 * block, both faces -- and the output is unchanged by where a stream is
 * cut, so keeping the buffer carries nothing between calls. */
static void
test_scratch_persists (void)
{
  const size_t     L  = 4096;
  float           *in = malloc (2 * L * sizeof *in);
  float _Complex  *a  = malloc (2 * L * sizeof *a);
  float _Complex  *b  = malloc (2 * L * sizeof *b);
  dp_ddcr_state_t *r1 = dp_ddcr_create (-0.1, 0.25, 0);
  dp_ddcr_state_t *r2 = dp_ddcr_create (-0.1, 0.25, 0);
  DP_CHECK (in && a && b && r1 && r2);
  for (size_t i = 0; i < 2 * L; i++)
    in[i] = cosf (0.11f * (float)i);

  DP_CHECK (r1->scratch == NULL && r1->scratch_cap == 0);
  size_t                na  = dp_ddcr_execute (r1, in, L, a, 2 * L);
  const float _Complex *p   = r1->scratch;
  const size_t          cap = r1->scratch_cap;
  DP_CHECK (p != NULL && cap >= L / 2 + 2);
  na += dp_ddcr_execute (r1, in + L, L, a + na, 2 * L - na);
  DP_CHECK (r1->scratch == p && r1->scratch_cap == cap);
  (void)dp_ddcr_execute_ctrl (r1, in, L / 2, 0.0, 0.0, b, 2 * L);
  DP_CHECK (r1->scratch == p && r1->scratch_cap == cap);

  /* The same stream in one block: the same samples. */
  size_t nb = dp_ddcr_execute (r2, in, 2 * L, b, 2 * L);
  DP_CHECK (na == nb);
  DP_CHECK (memcmp (a, b, na * sizeof *a) == 0);

  dp_ddcr_destroy (r1);
  dp_ddcr_destroy (r2);
  free (in);
  free (a);
  free (b);
}

/* The paired push is RateConverter's own pair behind this front end
   (ratesync-timing.md 9.1): fed the same post-LO samples, a converter
   built with the same arms returns the same out, dout, arm, cu and
   pre-terminal tap, byte for byte: that is STRUCTURAL, the same external
   function (dp_RateConverter_execute_ctrl_push_pair) on the same inputs.
   The tap call is held the same way against a converter's TAP call on
   its own post-LO samples. The pair's out is the tap call's to a T-tap
   dot product's rounding (dp_round_test.h),
   T * FLT_EPSILON * sum|h[arm]| * max|terminal input|, never to the byte:
   the tap and the pair reach the terminal stage through separately
   inlined copies of one body, and -O3 with fast math reassociates each
   copy's reduction in its own order (#3462's flag bisection). The arm
   kind reaches the cascade (has_derivative). Two plans, the two optimum
   kinds, both ports steered. */
static int
test_pair_is_the_converters_pair (void)
{
  enum
  {
    N   = 6000,
    CAP = 8
  };
  /* the halfband halves the input, so the cascade runs RateConverter's
     two pair plans, 0.99 and 0.0625 */
  static const double rates[2] = { 0.495, 0.03125 };
  static const double psps[2]  = { 3.663, 4.0 };
  for (int k = 0; k < 2; k++)
    for (int sc = 0; sc < 2; sc++)
      {
        const int        arms = sc ? DP_RC_ARM_UNIT_NOISE : DP_RC_ARM_SYMBOL;
        dp_ddcr_state_t *dp   = dp_ddcr_create_matched_scaled (
            -0.03, rates[k], DP_RC_PULSE_IANDD, 0.0, 1, psps[k], 1024, arms);
        dp_ddcr_state_t *dt = dp_ddcr_create_matched_scaled (
            -0.03, rates[k], DP_RC_PULSE_IANDD, 0.0, 1, psps[k], 1024, arms);
        dp_ddcr_state_t *ds = dp_ddcr_create_matched (
            -0.03, rates[k], DP_RC_PULSE_IANDD, 0.0, 1, psps[k], 1024);
        dp_RateConverter_state_t *rc = dp_RateConverter_create_matched_scaled (
            2.0 * rates[k], 1, DP_RC_PULSE_IANDD, 0.0, 1, psps[k], 1024, arms);
        dp_RateConverter_state_t *rt = dp_RateConverter_create_matched_scaled (
            2.0 * rates[k], 1, DP_RC_PULSE_IANDD, 0.0, 1, psps[k], 1024, arms);
        DP_REQUIRE (dp && dt && ds && rc && rt);
        DP_CHECK (dp_ddcr_has_derivative (dp) == 1);
        DP_CHECK (dp_ddcr_has_derivative (ds) == 0);
        size_t total = 0, nd = 0;
        int    same = 1, tap = 1, live = 0, pre_seen = 0;
        float  pmax = 0.0f;
        static float _Complex po[2 * N], pto[2 * N];
        static uint32_t darm[2 * N];
        for (size_t n = 0; n < N; n++)
          {
            const float x
                = cosf (0.37f * (float)n) + 0.5f * sinf (0.11f * (float)n);
            const double rctl = 2e-3 * sin (0.0037 * (double)n);
            const double fctl = 1e-4 * cos (0.0011 * (double)n);
            float _Complex o[CAP], d[CAP], ot[CAP], ro[CAP], rd[CAP];
            uint32_t a[CAP], ra[CAP];
            double   c[CAP], rcu[CAP];
            float _Complex lo = 0.0f, lot = 0.0f, pp = 0.0f, pt = 0.0f;
            float _Complex rp = 0.0f, rtp = 0.0f, rto[CAP];
            int nlo = 0, nlot = 0, npp = -1, npt = -1, rnp = -1, rtnp = -1;
            const size_t np = dp_ddcr_execute_ctrl_push_pair (
                dp, x, rctl, fctl, o, d, a, c, CAP, &lo, &nlo, &pp, &npp);
            const size_t nt = dp_ddcr_execute_ctrl_push_tap2 (
                dt, x, rctl, fctl, ot, CAP, &lot, &nlot, &pt, &npt);
            const size_t nr
                = nlo ? dp_RateConverter_execute_ctrl_push_pair (
                            rc, lo, rctl, ro, rd, ra, rcu, CAP, &rp, &rnp)
                      : 0;
            /* the tap call against the converter's tap call, on tap2's
               own post-LO sample: structural, like the pair's */
            const size_t nrt = nlot ? dp_RateConverter_execute_ctrl_push_tap (
                                          rt, lot, rctl, rto, CAP, &rtp, &rtnp)
                                    : 0;
            same &= nt == nrt
                    && (!nlot
                        || (npt == rtnp
                            && (npt != 1
                                || memcmp (&pt, &rtp, sizeof pt) == 0)));
            for (size_t j = 0; j < nt && j < nrt; j++)
              same &= memcmp (&ot[j], &rto[j], sizeof ot[j]) == 0;
            same &= np == nr;
            tap &= np == nt;
            /* the pre-terminal tap rides the pair as the converter's own */
            same &= !nlo
                    || (npp == rnp
                        && (npp != 1 || memcmp (&pp, &rp, sizeof pp) == 0));
            pre_seen |= npp == 1;
            if (npp == 1)
              pmax = fmaxf (pmax, cabsf (pp));
            for (size_t j = 0; j < np && j < nr && j < nt; j++)
              {
                if (nd < 2 * N)
                  {
                    po[nd]   = o[j];
                    pto[nd]  = ot[j];
                    darm[nd] = a[j];
                    nd++;
                  }
                same &= memcmp (&o[j], &ro[j], sizeof o[j]) == 0
                        && memcmp (&d[j], &rd[j], sizeof d[j]) == 0
                        && a[j] == ra[j]
                        && memcmp (&c[j], &rcu[j], sizeof c[j]) == 0;
                live |= crealf (d[j]) != 0.0f || cimagf (d[j]) != 0.0f;
              }
            total += np;
          }
        DP_CHECK_MSG (total > 100, "the plan emits outputs");
        /* the bound, per output, from the terminal bank's own taps */
        const dp_resamp_state_t *bank
            = (const dp_resamp_state_t *)
                  dp->rc->stage_ptrs[dp->rc->n_stages - 1];
        DP_CHECK_MSG (nd == total, "every output is compared");
        const double worst
            = dp_round_worst_ratio (po, pto, darm, nd, bank->bank,
                                    bank->num_phases, bank->num_taps, pmax);
        printf ("%s plan %d arms %d: pair vs tap2, worst |diff| / bound "
                "%.3g\n",
                "ddcr", k, sc, worst);
        tap &= worst <= 1.0;
        DP_CHECK_MSG (
            same, "the pair and the tap are the converter's, byte for byte");
        DP_CHECK_MSG (tap, "the pair's out is the tap call's, to rounding");
        DP_CHECK_MSG (pre_seen, "the pre-terminal tap is written");
        DP_CHECK_MSG (live, "the derivative bank is read");
        dp_RateConverter_destroy (rt);
        dp_RateConverter_destroy (rc);
        dp_ddcr_destroy (ds);
        dp_ddcr_destroy (dt);
        dp_ddcr_destroy (dp);
      }
  return 0;
}

/* ── group_delay places a pulse (#3746 item 3) ───────────────────────────
 * test_ddc_core.c's alignment test, on real input: a Gaussian pulse on a
 * real carrier f_c at fractional input time t0, tuned to DC with
 * norm_freq = -(2 f_c + 0.5); the output's centre (first moment of |y|^2)
 * k_c must give k_c / rate - group_delay == t0.  Each case also runs in
 * pieces cut inside the pulse and after a reset following unrelated input,
 * for the bytes of one fresh execute.  ALIGN_TOL is input samples, from
 * the measured worst (printed below, 9.6e-3); sabotage, each red: the R2C
 * halfband's term left out of group_delay (every case, 18 input samples
 * off); the cascade's term not doubled (every case); the R2C halfband
 * dropping its held odd sample (the pieces check, 6 cases). */
#define ALIGN_TOL 0.05
static double
pulse_centre (const float _Complex *y, size_t n)
{
  long double m0 = 0, m1 = 0;
  for (size_t i = 0; i < n; i++)
    {
      long double p = (long double)crealf (y[i]) * crealf (y[i])
                      + (long double)cimagf (y[i]) * cimagf (y[i]);
      m0 += p;
      m1 += p * (long double)i;
    }
  return (double)(m1 / m0);
}

static size_t
run_pieces (dp_ddcr_state_t *d, const float *x, size_t n, size_t cut,
            float _Complex *y, size_t cap)
{
  size_t got = 0;
  for (size_t i = 0; i < n; i += cut)
    {
      size_t len = n - i < cut ? n - i : cut;
      got += dp_ddcr_execute (d, x + i, len, y + got, cap - got);
    }
  return got;
}

static int
test_group_delay_places_a_pulse (void)
{
  static const struct
  {
    double rate, fc;
    int    compensate;
  } cs[] = {
    { 0.25, 0.1, 0 }, { 0.25, 0.31, 0 },     { 0.2, 0.23, 0 },
    { 0.1, 0.1, 1 },  { 1.0 / 64, 0.23, 0 }, { 1.0 / 64, 0.31, 1 },
    { 0.3, 0.1, 0 },  { 0.45, 0.23, 0 },
  };
  double worst = 0;
  for (size_t c = 0; c < sizeof cs / sizeof *cs; c++)
    {
      const double     rate = cs[c].rate, fc = cs[c].fc;
      dp_ddcr_state_t *d
          = dp_ddcr_create (-(2.0 * fc + 0.5), rate, cs[c].compensate);
      DP_REQUIRE (d != NULL);
      const double    gd  = dp_ddcr_get_group_delay (d);
      const double    sig = 12.0 / rate;
      const double    t0  = gd + 8.0 * sig + 100.37;
      const size_t    n   = (size_t)(t0 + 8.0 * sig + 2.0 * gd + 400.0);
      const size_t    cap = (size_t)((double)n * rate) + 64;
      float          *x   = malloc (n * sizeof *x);
      float _Complex *y   = malloc (cap * sizeof *y);
      float _Complex *z   = malloc (cap * sizeof *z);
      DP_REQUIRE (x && y && z);
      for (size_t i = 0; i < n; i++)
        {
          const double u = ((double)i - t0) / sig;
          x[i]           = (float)(exp (-0.5 * u * u)
                                   * cos (2.0 * M_PI * fc * (double)i));
        }
      const size_t got = dp_ddcr_execute (d, x, n, y, cap);
      const double err = pulse_centre (y, got) / rate - gd - t0;
      worst            = fabs (err) > worst ? fabs (err) : worst;
      if (fabs (err) > ALIGN_TOL)
        DP_TEST_ERR ("  rate %g compensate %d fc %g: centre %+.4f input "
                     "samples from k / rate - group_delay\n",
                     rate, cs[c].compensate, fc, err);
      DP_CHECK (fabs (err) <= ALIGN_TOL);

      dp_ddcr_reset (d);
      const size_t got2
          = run_pieces (d, x, n, (size_t)t0 - (size_t)(2.0 * sig) + 1, z, cap);
      /* Not the bytes: the mix loop is vectorised under -ffast-math, and
         its vector body and scalar tail contract the complex multiply
         differently, so which products land in the tail -- set by the
         block length -- moves them by an ULP (reproduced on that loop
         alone: 43 of 10000 products, 3.0e-8 at unit magnitude).  The
         LO, the halfbands and the cascade are each byte-identical in
         pieces.  Within 4 u of the peak, then. */
      double peak = 0, diff = 0;
      for (size_t k = 0; k < got && k < got2; k++)
        {
          peak = fmax (peak, cabs ((double _Complex)y[k]));
          diff = fmax (diff, cabs ((double _Complex)y[k] - z[k]));
        }
      DP_CHECK_MSG (got2 == got && diff <= 4.0 * 0x1p-24 * peak,
                    "pieces agree with one execute to rounding");

      (void)run_pieces (d, x, n / 2, 333, z, cap);
      dp_ddcr_reset (d);
      const size_t got3 = dp_ddcr_execute (d, x, n, z, cap);
      DP_CHECK_MSG (got3 == got && memcmp (y, z, got * sizeof *y) == 0,
                    "reset gives the bytes of a fresh DDCR");
      free (x);
      free (y);
      free (z);
      dp_ddcr_destroy (d);
    }
  printf ("  group_delay places a pulse to within %.2e input samples "
          "(bound %.2f)\n",
          worst, ALIGN_TOL);
  return 0;
}

/* ── compensate flattens the channel (#1571) ─────────────────────────────
 * A real tone through Ddcr(rate = 1/(2R)) on a CIC(R) plan, tuned so it
 * lands at f_out (output rates).  The R2C halfband and the CIC are in both
 * settings, so the ratio of the compensated gain to the uncompensated one
 * is the compensator alone: dp_ciccompmf(DP_CIC_N, R, 7)'s response at f_out
 * over its DC gain, from the coefficients; the gains are measured from
 * samples.  0.7 f_out is in the CIC's transition band, aliased to -0.3.
 * FLAT_TOL_DB from the measured worst (4.0e-7 dB, printed below); sabotage,
 * each red:
 * the compensate flag dropped on its way to the cascade; the prediction
 * built for R / 2. */
#define FLAT_TOL_DB 1e-4
static double
tone_gain (unsigned R, int compensate, double f_out)
{
  const double rate = 1.0 / (2.0 * R);
  /* the tone at f_c lands at 2 f_c + 0.5 + norm_freq at the halfband's
     output; f_c = 0.1 and norm_freq = -(2 f_c + 0.5) + f_out / R puts it
     at f_out / R there, which the cascade takes to f_out */
  const double     fc = 0.1;
  dp_ddcr_state_t *d
      = dp_ddcr_create (-(2.0 * fc + 0.5) + f_out / R, rate, compensate);
  DP_CHECK (d != NULL);
  if (!d)
    return NAN;
  const size_t    n = (size_t)(4096.0 / rate), cap = 4096 + 64;
  float          *x = malloc (n * sizeof *x);
  float _Complex *y = malloc (cap * sizeof *y);
  DP_CHECK (x && y);
  if (!x || !y)
    {
      free (x);
      free (y);
      dp_ddcr_destroy (d);
      return NAN;
    }
  for (size_t i = 0; i < n; i++)
    x[i] = (float)cos (2.0 * M_PI * fc * (double)i);
  const size_t got = dp_ddcr_execute (d, x, n, y, cap);
  double       acc = 0;
  for (size_t k = got / 2; k < got; k++)
    acc += cabs ((double _Complex)y[k]);
  free (x);
  free (y);
  dp_ddcr_destroy (d);
  return acc / (double)(got - got / 2);
}

static double
compensator_gain (unsigned R, double f_out)
{
  double h[7], h0 = 0;
  dp_ciccompmf (h, DP_CIC_N, R, 7);
  double _Complex hc = 0;
  for (int j = 0; j < 7; j++)
    {
      hc += h[j] * cexp (-I * 2.0 * M_PI * f_out * (double)j);
      h0 += h[j];
    }
  return cabs (hc) / fabs (h0);
}

static int
test_compensate_flattens_the_channel (void)
{
  static const unsigned Rs[]  = { 32, 8 };
  static const double   fs[]  = { 0.0, 0.1, 0.2, 0.25, 0.3, 0.4, 0.7 };
  double                worst = 0;
  for (size_t r = 0; r < 2; r++)
    {
      dp_ddcr_state_t *d = dp_ddcr_create (-0.7, 1.0 / (2.0 * Rs[r]), 1);
      DP_REQUIRE (d != NULL);
      DP_REQUIRE (dp_ddcr_num_stages (d) == 2);
      DP_CHECK (strcmp (dp_ddcr_stages_value (d, 0), "HalfbandDecimatorR2C")
                == 0);
      DP_CHECK (strstr (dp_ddcr_stages_value (d, 1), "+FIR") != NULL);
      dp_ddcr_destroy (d);
      for (size_t i = 0; i < sizeof fs / sizeof *fs; i++)
        {
          const double meas = 20.0
                              * log10 (tone_gain (Rs[r], 1, fs[i])
                                       / tone_gain (Rs[r], 0, fs[i]));
          const double pred = 20.0 * log10 (compensator_gain (Rs[r], fs[i]));
          const double e    = fabs (meas - pred);
          worst             = e > worst ? e : worst;
          if (e > FLAT_TOL_DB)
            DP_TEST_ERR ("  R %u f_out %.2f: compensated over plain %.4f dB, "
                         "the compensator gives %.4f\n",
                         Rs[r], fs[i], meas, pred);
          DP_CHECK (e <= FLAT_TOL_DB);
        }
    }
  printf ("  compensate: the gain it adds is the compensator's to within "
          "%.1e dB (bound %.0e)\n",
          worst, FLAT_TOL_DB);
  return 0;
}

/* compensate is a reject key, both ways, and the refusing DDCR is left
   as it was. */
static int
test_compensate_is_a_reject_key (void)
{
  dp_ddcr_state_t *a = dp_ddcr_create (-0.7, 1.0 / 64, 0);
  dp_ddcr_state_t *b = dp_ddcr_create (-0.7, 1.0 / 64, 1);
  DP_REQUIRE (a && b);
  const size_t   na = dp_ddcr_state_bytes (a), nb = dp_ddcr_state_bytes (b);
  unsigned char *ba = malloc (na), *bb = malloc (nb);
  DP_REQUIRE (ba && bb);
  dp_ddcr_get_state (a, ba);
  dp_ddcr_get_state (b, bb);
  DP_CHECK (dp_ddcr_set_state (b, ba) == DP_ERR_INVALID);
  DP_CHECK (dp_ddcr_set_state (a, bb) == DP_ERR_INVALID);
  DP_CHECK (dp_ddcr_set_state (a, ba) == DP_OK);
  free (ba);
  free (bb);
  dp_ddcr_destroy (a);
  dp_ddcr_destroy (b);
  return 0;
}

/* compensate = 0 adds nothing: a Ddcr built without the compensator is its
 * own stages composed by hand -- the R2C halfband (a second Ddcr's, built
 * from the same taps), an LO at norm_freq at the intermediate rate, the
 * mix, then dp_RateConverter_create (2 rate, 0).  Within 4 u of the peak,
 * not the bytes: Ddcr's mix loop is vectorised and contracted under
 * -ffast-math (the pieces check above says how), so a loop compiled
 * elsewhere may round a product differently.  Sabotage: the Ddcr asking
 * for the compensator whatever compensate says (red on both CIC plans). */
static int
test_compensate_off_is_its_stages (void)
{
  const size_t    n    = 65536;
  const double    fs[] = { -0.1, 0.23, 0.31 };
  const double    rs[] = { 1.0 / 64, 0.125, 0.05 };
  float          *x    = malloc (n * sizeof *x);
  float _Complex *h    = malloc (n * sizeof *h);
  float _Complex *m    = malloc (n * sizeof *m);
  float _Complex *y    = malloc (n * sizeof *y);
  float _Complex *z    = malloc (n * sizeof *z);
  DP_REQUIRE (x && h && m && y && z);
  uint32_t st = 12345u;
  for (size_t i = 0; i < n; i++)
    {
      x[i] = (float)dp_uni (&st) - 0.5f;
    }
  for (int c = 0; c < 3; c++)
    {
      dp_ddcr_state_t          *d  = dp_ddcr_create (fs[c], rs[c], 0);
      dp_ddcr_state_t          *hb = dp_ddcr_create (fs[c], rs[c], 0);
      dp_lo_state_t            *lo = dp_lo_create (fs[c]);
      dp_RateConverter_state_t *rc = dp_RateConverter_create (2.0 * rs[c], 0);
      DP_REQUIRE (d && hb && lo && rc);
      size_t got = dp_ddcr_execute (d, x, n, y, n);
      size_t nh  = dp_hbdecim_r2c_execute (hb->r2c, x, n, h, n);
      dp_lo_steps (lo, nh, m, nh);
      for (size_t i = 0; i < nh; i++)
        m[i] = h[i] * m[i];
      size_t want = dp_RateConverter_execute (rc, m, nh, z, n);
      double peak = 0, diff = 0;
      for (size_t k = 0; k < got && k < want; k++)
        {
          peak = fmax (peak, cabs ((double _Complex)y[k]));
          diff = fmax (diff, cabs ((double _Complex)y[k] - z[k]));
        }
      DP_CHECK_MSG (got == want && diff <= 4.0 * 0x1p-24 * peak,
                    "compensate 0 is the R2C halfband, the LO, the mix and "
                    "RateConverter (2 rate, 0), to rounding");
      dp_ddcr_destroy (d);
      dp_ddcr_destroy (hb);
      dp_lo_destroy (lo);
      dp_RateConverter_destroy (rc);
    }
  free (x);
  free (h);
  free (m);
  free (y);
  free (z);
  return 0;
}

/* Telemetry changes nothing: the same input with the AGC's probes attached,
   thinned and detached gives the same samples and the same state, to the byte.
   No Python class has these probes, so test_tlm_changes_nothing.py cannot
   hold this one. */
static int
test_telemetry_changes_nothing (void)
{
  enum
  {
    L = 20000
  };
  static const size_t   block[] = { 1, 1000, 4096 };
  static const uint32_t decim[] = { 0, 1, 7 }; /* 0: detached */
  float                *x       = malloc (L * sizeof *x);
  float _Complex       *ref     = malloc (L * sizeof *ref);
  float _Complex       *out     = malloc (L * sizeof *out);
  DP_REQUIRE (x && ref && out);
  for (size_t i = 0; i < L; i++)
    x[i] = (float)cos (0.6 * (double)i);
  for (size_t b = 0; b < sizeof block / sizeof *block; b++)
    {
      size_t         n_ref    = 0;
      unsigned char *ref_blob = NULL;
      for (size_t d = 0; d < sizeof decim / sizeof *decim; d++)
        {
          dp_ddcr_state_t *s = dp_ddcr_create_matched (
              0.1, 0.25, DP_RC_PULSE_RRC, 0.35, 8, 2.0, 1024);
          DP_REQUIRE (s != NULL);
          DP_REQUIRE (dp_RateConverter_enable_agc (s->rc, 0.01, 0.01)
                      == DP_OK);
          dp_tlm_t *t = NULL;
          if (decim[d])
            {
              t = dp_tlm_create (1 << 16);
              DP_REQUIRE (t != NULL);
              DP_REQUIRE (dp_ddcr_set_telemetry (s, t, "agc", decim[d])
                          == DP_OK);
            }
          size_t n = 0;
          for (size_t i = 0; i < L; i += block[b])
            n += dp_ddcr_execute (
                s, x + i, L - i < block[b] ? L - i : block[b], out + n, L - n);
          const size_t   bytes = dp_ddcr_state_bytes (s);
          unsigned char *blob  = calloc (1, bytes);
          DP_REQUIRE (blob != NULL);
          dp_ddcr_get_state (s, blob);
          if (!t)
            {
              n_ref    = n;
              ref_blob = blob;
              memcpy (ref, out, n * sizeof *ref);
              DP_REQUIRE (n > 0);
            }
          else
            {
              dp_tlm_rec_t r;
              DP_CHECK (dp_tlm_read (t, 1, &r, 1) == 1); /* it was watched */
              DP_CHECK (n == n_ref);
              DP_CHECK (memcmp (out, ref, n_ref * sizeof *ref) == 0);
              DP_CHECK (memcmp (blob, ref_blob, bytes) == 0);
              /* and the comparison can fail: one input more is seen */
              dp_ddcr_execute (s, x, 1, out, L);
              dp_ddcr_get_state (s, blob);
              DP_CHECK (memcmp (blob, ref_blob, bytes) != 0);
              free (blob);
            }
          dp_ddcr_destroy (s);
          dp_tlm_destroy (t);
        }
      free (ref_blob);
    }
  free (x);
  free (ref);
  free (out);
  return 0;
}

/* ── the output does not depend on how the input is cut (#1896) ──────────
 * Byte for byte, on each kind of plan, for execute() and for the control
 * port. The control forgets its past at each call and has to fail.
 *
 * Sabotage, on AArch64: drop ddcr_extra.cmake -> red wherever a call gives
 * the mix a count that is not a multiple of four. */
typedef struct
{
  double rate;
  int    compensate, matched, steered;
} ci_cfg_t;

typedef struct
{
  const ci_cfg_t  *cfg;
  dp_ddcr_state_t *d;
} ci_obj_t;

static void *
ci_create (void *arg)
{
  ci_obj_t *o = malloc (sizeof *o);
  if (!o)
    return NULL;
  o->cfg = arg;
  o->d   = o->cfg->matched
               ? dp_ddcr_create_matched (-0.7, o->cfg->rate, DP_RC_PULSE_RRC,
                                         0.35, 8, 2.0, 1024)
               : dp_ddcr_create (-0.7, o->cfg->rate, o->cfg->compensate);
  if (!o->d)
    {
      free (o);
      return NULL;
    }
  return o;
}

static void
ci_destroy (void *obj)
{
  ci_obj_t *o = obj;
  dp_ddcr_destroy (o->d);
  free (o);
}

static size_t
ci_process (void *obj, const void *in, size_t n, void *out, size_t cap)
{
  const ci_obj_t *o = obj;
  return o->cfg->steered
             ? dp_ddcr_execute_ctrl (o->d, in, n, 0.002, 0.01, out, cap)
             : dp_ddcr_execute (o->d, in, n, out, cap);
}

static size_t
ci_process_forgets (void *obj, const void *in, size_t n, void *out, size_t cap)
{
  dp_ddcr_reset (((const ci_obj_t *)obj)->d);
  return ci_process (obj, in, n, out, cap);
}

static int
test_output_does_not_depend_on_the_cut (void)
{
  enum
  {
    N = 20011
  };
  static ci_cfg_t cs[] = {
    { 0.25, 0, 0, 0 },  { 0.37, 0, 0, 0 }, { 1.0 / 64, 1, 0, 0 },
    { 0.125, 0, 1, 0 }, { 0.37, 0, 0, 1 }, { 0.125, 0, 1, 1 },
  };
  float *x = malloc (N * sizeof *x);
  DP_REQUIRE (x);
  uint32_t st = 1;
  for (size_t i = 0; i < N; i++)
    x[i] = (float)(dp_uni (&st) - 0.5);
  for (size_t c = 0; c < sizeof cs / sizeof *cs; c++)
    {
      dp_ci_spec_t spec = {
        .name     = "ddcr",
        .create   = ci_create,
        .destroy  = ci_destroy,
        .process  = ci_process,
        .arg      = &cs[c],
        .in_size  = sizeof *x,
        .out_size = sizeof (float _Complex),
        .out_cap  = N,
      };
      DP_CHECK (dp_chunk_invariance (&spec, x, N) == 0);

      dp_ci_spec_t control = spec;
      control.process      = ci_process_forgets;
      control.quiet        = 1;
      DP_CHECK (dp_chunk_invariance (&control, x, N) > 0);
    }
  free (x);
  return 0;
}

/* The rate is 0.98 behind the 2:1 halfband, and 4 with the control: two
 * outputs an input, and the room the size call asks for holds them all. Two
 * blocks, so that the second is asked for in midstream (#2660).
 *
 * Sabotage: leave the control out of dp_ddcr_execute_ctrl_max_out() -> red. */
static int
test_a_steered_block_comes_out_whole (void)
{
  enum
  {
    N = 1000
  };
  dp_ddcr_state_t *s = dp_ddcr_create (0.1, 0.49, 0);
  DP_REQUIRE (s != NULL);
  float *x = calloc (N, sizeof *x);
  DP_REQUIRE (x != NULL);
  for (int k = 0; k < 2; k++)
    {
      const size_t    room = dp_ddcr_execute_ctrl_max_out (s, N, 3.02);
      float _Complex *out  = malloc ((room + 1) * sizeof *out);
      DP_REQUIRE (out != NULL);
      const size_t wrote
          = dp_ddcr_execute_ctrl (s, x, N, 3.02, 0.0, out, room);
      DP_CHECK (wrote + 1 >= 2 * N && wrote <= 2 * N + 1);
      free (out);
    }
  free (x);
  dp_ddcr_destroy (s);
  return 0;
}

/* One sample a call, in the room the size call asks for, is the long call. At
 * these rates the cascade is a CIC and then a resampler above 1, so a call of
 * one sample can owe two outputs (#4283). The two flavors run the stage by
 * different paths.
 *
 * Sabotage: answer x_len in dp_ddcr_execute_max_out() -> red, as the room the
 * binding made before. */
static int
test_one_sample_a_call_is_the_long_call (void)
{
  enum
  {
    N = 6000
  };
  static const double rates[] = { 0.00904, 0.0045 };
  float              *x       = malloc (N * sizeof *x);
  float _Complex     *whole   = calloc (N, sizeof *whole);
  float _Complex     *parts   = calloc (N, sizeof *parts);
  DP_REQUIRE (x && whole && parts);
  uint32_t st = 1;
  for (size_t i = 0; i < N; i++)
    x[i] = (float)(dp_uni (&st) - 0.5);
  for (int k = 0; k < 4; k++)
    {
      const double     rate = rates[k / 2];
      dp_ddcr_state_t *o[2];
      for (int j = 0; j < 2; j++)
        {
          o[j] = k % 2 ? dp_ddcr_create_matched (0.1, rate, DP_RC_PULSE_RRC,
                                                 0.35, 8, 4.0, 1024)
                       : dp_ddcr_create (0.1, rate, 0);
          DP_REQUIRE (o[j] != NULL);
        }
      const size_t want  = dp_ddcr_execute (o[0], x, N, whole, N);
      size_t       n     = 0;
      size_t       twice = 0;
      for (size_t i = 0; i < N; i++)
        {
          const size_t room = dp_ddcr_execute_max_out (o[1], 1);
          const size_t got = dp_ddcr_execute (o[1], x + i, 1, parts + n, room);
          DP_CHECK (got <= room && dp_ddcr_consumed (o[1]) == 1);
          twice += got > 1;
          n += got;
        }
      DP_CHECK (twice > 0); /* or the case says nothing */
      DP_CHECK (n == want);
      DP_CHECK (memcmp (whole, parts, want * sizeof *whole) == 0);
      DP_CHECK (dp_ddcr_execute_max_out (o[1], 0) == 0);
      dp_ddcr_destroy (o[0]);
      dp_ddcr_destroy (o[1]);
    }
  free (x);
  free (whole);
  free (parts);
  return 0;
}

static size_t
consumed_ctrl (dp_ddcr_state_t *s, const float *in, size_t n,
               float _Complex *out, size_t max_out)
{
  return dp_ddcr_execute_ctrl (s, in, n, 0.0, 0.0, out, max_out);
}
/* `_consumed()` against room and memory. Sabotage: in ddcr_took(), answer n_in
   always; or leave out `s->consumed = n_in`, which answers for the blocks the
   halfband holds. */
#define CONSUMED_CREATE(rate) dp_ddcr_create (0.1, rate, 0)
#define CONSUMED_FORGET(s) ((s)->rc->buf_cap = 0)
DP_CONSUMED_TEST (test_consumed_says_what_was_lost, dp_ddcr, float,
                  CONSUMED_CREATE, dp_ddcr_execute, consumed_ctrl,
                  CONSUMED_FORGET, 1, 0.03125, 0.15, 0.025, 0.25)

static dp_ddcr_state_t *
twin_create (double rate, int matched)
{
  if (matched)
    return dp_ddcr_create_matched (0.1, rate, DP_RC_PULSE_RRC, 0.35, 8, 4.0,
                                   256);
  return dp_ddcr_create (0.1, rate, 0);
}
static size_t
twin_ctrl (dp_ddcr_state_t *s, const float *in, size_t n, double ctrl,
           float _Complex *out, size_t max_out)
{
  return dp_ddcr_execute_ctrl (s, in, n, ctrl, 0.0, out, max_out);
}
/* `_consumed()` against a twin. Sabotage, in RateConverter_core.c: 0 for
   `owes`, or 1 for `fits`. */
DP_CONSUMED_TWIN_TEST (test_consumed_against_a_twin, dp_ddcr, float,
                       twin_create, dp_ddcr_execute, twin_ctrl,
                       dp_ddcr_execute_max_out, dp_ddcr_execute_ctrl_max_out,
                       0.03125, 0.00904, 0.01, 0.45)

/* `_consumed()` after any mix of calls. Sabotage: dp__resamp_owes() answers 0;
   a push does not set the count; a push without room sets 1. */
static void *
mix_create (double rate, int matched)
{
  if (matched)
    return dp_ddcr_create_matched (0.1, rate, DP_RC_PULSE_RRC, 0.35, 8, 4.0,
                                   256);
  return dp_ddcr_create (0.1, rate, 0);
}
static size_t
mix_call (void *s, int kind, const void *in, size_t n, double c,
          float _Complex *y, size_t room)
{
  const float *x = in;
  float _Complex dy[16], tap[2];
  uint32_t arm[16];
  double   cu[16];
  int      m[2];
  (void)dy, (void)tap, (void)arm, (void)cu, (void)m;
  switch (kind)
    {
    case 0:
      return dp_ddcr_execute (s, x, n, y, room);
    case 1:
      return dp_ddcr_execute_ctrl (s, x, n, c, 0.0, y, room);
    case 2:
      return dp_ddcr_execute_ctrl_push (s, *x, c, 0.0, y, room);
    case 3:
      return dp_ddcr_execute_ctrl_push_tap (s, *x, c, 0.0, y, room, tap, m);
    case 4:
      return dp_ddcr_execute_ctrl_push_tap2 (s, *x, c, 0.0, y, room, tap, m,
                                             tap + 1, m + 1);
    default:
      return dp_ddcr_execute_ctrl_push_pair (s, *x, c, 0.0, y, dy, arm, cu,
                                             room, tap, m, tap + 1, m + 1);
    }
}
static size_t
mix_room (void *s, int kind, size_t n, double c)
{
  if (kind == 0)
    return dp_ddcr_execute_max_out (s, n);
  if (kind == 1)
    return dp_ddcr_execute_ctrl_max_out (s, n, c);
  return dp_ddcr_execute_ctrl_push_max_out (s, c);
}
static void
mix_destroy (void *s)
{
  dp_ddcr_destroy (s);
}
static size_t
mix_consumed (const void *s)
{
  return dp_ddcr_consumed (s);
}
static void
mix_reset (void *s)
{
  dp_ddcr_reset (s);
}
static size_t
mix_state_bytes (const void *s)
{
  return dp_ddcr_state_bytes (s);
}
static void
mix_get_state (const void *s, void *blob)
{
  dp_ddcr_get_state (s, blob);
}
static int
mix_set_state (void *s, const void *blob)
{
  return dp_ddcr_set_state (s, blob);
}
static void
test_consumed_after_any_call (void)
{
  static const dp_consumed_ops_t ops = { "dp_ddcr",
                                         mix_create,
                                         mix_destroy,
                                         mix_call,
                                         mix_room,
                                         mix_consumed,
                                         mix_reset,
                                         mix_state_bytes,
                                         mix_get_state,
                                         mix_set_state,
                                         2,
                                         6,
                                         0,
                                         1,
                                         0.03125,
                                         0.00904,
                                         0.01,
                                         0.45 };
  dp_consumed_mix_test (&ops);
}

DP_PUSH_UNTIL_TEST (ddcr, float)

/* dp__ddcr_push_until() against single pushes (#4302), on plans of every
 * shape, plain and matched, with the AGC and without. A half-band that holds a
 * sample is one input nearer.
 *
 * Sabotage: the sample the half-band holds not counted, the phase not written
 * back, or consumed() left alone -> red. */
static int
test_push_until_an_output (void)
{
  enum
  {
    N = 20000
  };
  static const double rates[]
      = { 0.45, 0.25, 0.13, 0.055, 0.025, 0.015, 0.008 };
  float *x = malloc (N * sizeof *x);
  DP_REQUIRE (x != NULL);
  uint32_t rng = 4302u;
  long_call_fill ((float *)x, sizeof *x / sizeof (float) * N, &rng);
  for (size_t r = 0; r < sizeof rates / sizeof *rates; r++)
    for (int matched = 0; matched < 2; matched++)
      for (int agc = 0; agc <= matched; agc++) /* it needs a pulse */
        {
          dp_ddcr_state_t *s[2];
          for (int i = 0; i < 2; i++)
            {
              s[i] = matched ? dp_ddcr_create_matched (0.07, rates[r],
                                                       DP_RC_PULSE_IANDD, 0.35,
                                                       8, 2.0, 64)
                             : dp_ddcr_create (0.07, rates[r], 0);
              DP_REQUIRE (s[i] != NULL);
              if (agc)
                DP_CHECK (dp_RateConverter_enable_agc (s[i]->rc, 1e-2, 0.1)
                          == DP_OK);
            }
          const dp_RateConverter_state_t *rc = s[0]->rc;
          if (rc->stage_types[rc->n_stages - 1] != DP_RC_STAGE_RESAMP)
            {
              dp_ddcr_destroy (s[0]); /* nothing to steer: not its caller */
              dp_ddcr_destroy (s[1]);
              continue;
            }
          char what[64];
          snprintf (what, sizeof what, "rate %g, matched %d, AGC %d", rates[r],
                    matched, agc);
          DP_CHECK_MSG (
              ddcr_push_until_test (s[0], s[1], x, N, 7u + (uint32_t)r), what);
        }
  free (x);
  return 0;
}

int
main (void)
{
  dp_ddcr_state_t *obj = dp_ddcr_create (0.0, 0.25, 0);
  DP_CHECK (obj != NULL);
  if (!obj)
    return 1;
  dp_ddcr_reset (obj);
  dp_ddcr_destroy (obj);

  test_state_roundtrip ();
  DP_CHECK (test_telemetry_changes_nothing () == 0);
  test_run_roundtrip (-0.1, 0.0625); /* RC 0.125 -> CIC(/8)   */
  test_run_roundtrip (0.2, 0.375);   /* RC 0.75  -> Resampler */
  test_flavors_and_invalid_params ();
  test_consumed_says_what_was_lost ();
  test_consumed_against_a_twin ();
  test_consumed_after_any_call ();
  DP_CHECK (test_one_sample_a_call_is_the_long_call () == 0);
  test_freq_port_is_the_lo_axis ();
  test_push_equals_block ();
  test_matched_recovers_symbols ();
  test_clipped_forwards ();
  test_scratch_persists ();
  DP_CHECK (test_pair_is_the_converters_pair () == 0);
  DP_CHECK (test_group_delay_places_a_pulse () == 0);
  DP_CHECK (test_compensate_flattens_the_channel () == 0);
  DP_CHECK (test_compensate_is_a_reject_key () == 0);
  DP_CHECK (test_compensate_off_is_its_stages () == 0);
  DP_CHECK (test_output_does_not_depend_on_the_cut () == 0);
  DP_CHECK (test_a_steered_block_comes_out_whole () == 0);
  DP_CHECK (test_push_until_an_output () == 0);

  DP_TEST_END ("test_ddcr_core");
}
