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
#include "doppler/ddcr/ddcr_core.h"
#include "doppler/dp_complex.h"
#include "dp_mf_test.h"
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

  dp_ddcr_state_t *ra = dp_ddcr_create (norm_freq, rate);
  size_t           nA = dp_ddcr_run (ra, NULL, NULL, in, L, outA, CAP);
  dp_ddcr_destroy (ra);

  dp_ddcr_state_t *r1   = dp_ddcr_create (norm_freq, rate);
  size_t           sb   = dp_ddcr_state_bytes (r1);
  void            *blob = malloc (sb);
  size_t           nB   = dp_ddcr_run (r1, NULL, blob, in, cut, outB, CAP);
  dp_ddcr_destroy (r1);

  dp_ddcr_state_t *r2 = dp_ddcr_create (norm_freq, rate);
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
  dp_ddcr_state_t *r3 = dp_ddcr_create (norm_freq, rate);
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

  dp_ddcr_state_t *ra = dp_ddcr_create (norm_freq, rate);
  size_t           nA = dp_ddcr_execute (ra, in, L, outA, CAP);
  dp_ddcr_destroy (ra);

  dp_ddcr_state_t *r1   = dp_ddcr_create (norm_freq, rate);
  size_t           nB   = dp_ddcr_execute (r1, in, cut, outB, CAP);
  size_t           sb   = dp_ddcr_state_bytes (r1);
  void            *blob = malloc (sb);
  dp_ddcr_get_state (r1, blob);
  dp_ddcr_destroy (r1);

  dp_ddcr_state_t *r2 = dp_ddcr_create (norm_freq, rate);
  DP_CHECK (dp_ddcr_set_state (r2, blob) == DP_OK);
  /* a mismatched-rate engine must reject the blob */
  dp_ddcr_state_t *rbad = dp_ddcr_create (norm_freq, 0.2);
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
  dp_ddcr_state_t *plain = dp_ddcr_create (0.0, 0.25);
  DP_CHECK (plain != NULL);
  DP_CHECK (dp_ddcr_get_clipped (plain) == false);
  dp_ddcr_destroy (plain);

  /* rate >= 0.5 — the halfband already took a factor of two */
  DP_CHECK (dp_ddcr_create (0.0, 0.5) == NULL);
  DP_CHECK (dp_ddcr_create (0.0, 0.0) == NULL);
  DP_CHECK (
      dp_ddcr_create_matched (0.0, 0.25, RC_PULSE_NONE, 0.35, 8, 2.0, 1024)
      == NULL);
  DP_CHECK (dp_ddcr_create_matched (0.0, 0.6, RC_PULSE_RRC, 0.35, 8, 2.0, 1024)
            == NULL);

  dp_ddcr_state_t *m
      = dp_ddcr_create_matched (0.0, 0.125, RC_PULSE_RRC, 0.35, 8, 2.0, 1024);
  DP_CHECK (m != NULL);
  dp_ddcr_destroy (m);
  dp_ddcr_state_t *r
      = dp_ddcr_create_matched (0.0, 0.125, RC_PULSE_IANDD, 0.35, 4, 4.0, 256);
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

  dp_ddcr_state_t *a
      = dp_ddcr_create_matched (0.0, rate, RC_PULSE_RRC, 0.35, 8, 2.0, 1024);
  dp_ddcr_state_t *b
      = dp_ddcr_create_matched (f, rate, RC_PULSE_RRC, 0.35, 8, 2.0, 1024);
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

/* Push == block with both ports off centre. The halfband consumes two inputs
 * per LO step, so half the pushes emit nothing at all and the parity must
 * survive the split.
 *
 * Compared to a tolerance rather than bit-for-bit, unlike the complex chain:
 * the R2C front end's block loop contracts its multiply-adds differently from
 * its one-sample-at-a-time path, so on a machine that contracts
 * (arm64/macOS) the two groupings differ in the last ULP and the cascade
 * carries that through. A real parity or ordering bug is O(1) here — a whole
 * sample out of place, orders of magnitude above this bound. */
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

  dp_ddcr_state_t *a
      = dp_ddcr_create_matched (-0.7, rate, RC_PULSE_RRC, 0.35, 8, 2.0, 1024);
  dp_ddcr_state_t *b
      = dp_ddcr_create_matched (-0.7, rate, RC_PULSE_RRC, 0.35, 8, 2.0, 1024);
  size_t nA = dp_ddcr_execute_ctrl (a, in, L, rctrl, fctrl, outA, CAP);
  size_t nB = 0;
  for (size_t i = 0; i < L; i++)
    nB += dp_ddcr_execute_ctrl_push (b, in[i], rctrl, fctrl, outB + nB,
                                     CAP - nB);
  DP_CHECK (nA == nB);
  int bad = 0;
  for (size_t i = 0; i < nA && i < nB; i++)
    if (!dp_cnearf (outA[i], outB[i], 1e-5f))
      bad++;
  DP_CHECK (bad == 0);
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
      dp_ddcr_state_t *r = dp_ddcr_create_matched (
          -(2.0 * fc + 0.5), rate, RC_PULSE_RRC, MF_BETA, MF_SPAN, 2.0, 1024);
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
    /* Past the CIC's full scale as built, CIC_PAPR_WIDE. */
    in[i] = (float)(2.0 * CIC_PAPR_WIDE * cos (0.11 * (double)i));

  dp_ddcr_state_t *r = dp_ddcr_create_matched (0.0, 2.0 / 64.0, RC_PULSE_RRC,
                                               0.35, 8, 2.0, 1024);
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
  dp_ddcr_state_t *r1 = dp_ddcr_create (-0.1, 0.25);
  dp_ddcr_state_t *r2 = dp_ddcr_create (-0.1, 0.25);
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
        const int        arms = sc ? RC_ARM_UNIT_NOISE : RC_ARM_SYMBOL;
        dp_ddcr_state_t *dp   = dp_ddcr_create_matched_scaled (
            -0.03, rates[k], RC_PULSE_IANDD, 0.0, 1, psps[k], 1024, arms);
        dp_ddcr_state_t *dt = dp_ddcr_create_matched_scaled (
            -0.03, rates[k], RC_PULSE_IANDD, 0.0, 1, psps[k], 1024, arms);
        dp_ddcr_state_t *ds = dp_ddcr_create_matched (
            -0.03, rates[k], RC_PULSE_IANDD, 0.0, 1, psps[k], 1024);
        dp_RateConverter_state_t *rc = dp_RateConverter_create_matched_scaled (
            2.0 * rates[k], 1, RC_PULSE_IANDD, 0.0, 1, psps[k], 1024, arms);
        dp_RateConverter_state_t *rt = dp_RateConverter_create_matched_scaled (
            2.0 * rates[k], 1, RC_PULSE_IANDD, 0.0, 1, psps[k], 1024, arms);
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
        const resamp_state_t *bank
            = (const resamp_state_t *)dp->rc->stage_ptrs[dp->rc->n_stages - 1];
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

int
main (void)
{
  dp_ddcr_state_t *obj = dp_ddcr_create (0.0, 0.25);
  DP_CHECK (obj != NULL);
  if (!obj)
    return 1;
  dp_ddcr_reset (obj);
  dp_ddcr_destroy (obj);

  test_state_roundtrip ();
  test_run_roundtrip (-0.1, 0.0625); /* RC 0.125 -> CIC(/8)   */
  test_run_roundtrip (0.2, 0.375);   /* RC 0.75  -> Resampler */
  test_flavors_and_invalid_params ();
  test_freq_port_is_the_lo_axis ();
  test_push_equals_block ();
  test_matched_recovers_symbols ();
  test_clipped_forwards ();
  test_scratch_persists ();
  DP_CHECK (test_pair_is_the_converters_pair () == 0);

  DP_TEST_END ("test_ddcr_core");
}
