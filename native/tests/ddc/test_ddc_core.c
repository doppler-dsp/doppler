/*
 * test_ddc_core.c — C-level unit tests for the complex-input DDC.
 *
 * Covers the plain flavor (dp_ddc_create) and the matched one
 * (dp_ddc_create_matched), the two control ports, and serialization. The
 * real-input twin has its own suite in test_ddcr_core.c.
 */
#include "doppler/RateConverter/RateConverter_core.h"
#include "doppler/ddc/ddc_core.h"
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

/* ── Serializable state: mid-stream split resumes bit-for-bit ──────────────
 */
static void
test_state_roundtrip (void)
{
  const double    norm_freq = -0.1, rate = 0.25;
  const size_t    L = 4096, cut = 1201, CAP = 4096;
  float _Complex *in   = malloc (L * sizeof (float _Complex));
  float _Complex *outA = malloc (CAP * sizeof (float _Complex));
  float _Complex *outB = malloc (CAP * sizeof (float _Complex));
  for (size_t i = 0; i < L; i++)
    in[i] = (float)cos (0.17 * (double)i) + I * (float)sin (0.013 * (double)i);

  dp_ddc_state_t *ra = dp_ddc_create (norm_freq, rate);
  size_t          nA = dp_ddc_execute (ra, in, L, outA, CAP);
  dp_ddc_destroy (ra);

  dp_ddc_state_t *r1   = dp_ddc_create (norm_freq, rate);
  size_t          nB   = dp_ddc_execute (r1, in, cut, outB, CAP);
  size_t          sb   = dp_ddc_state_bytes (r1);
  void           *blob = malloc (sb);
  dp_ddc_get_state (r1, blob);
  dp_ddc_destroy (r1);

  dp_ddc_state_t *r2 = dp_ddc_create (norm_freq, rate);
  DP_CHECK (dp_ddc_set_state (r2, blob) == DP_OK);
  ((char *)blob)[0] ^= (char)0xFF; /* clobber envelope -> reject */
  DP_CHECK (dp_ddc_set_state (r2, blob) == DP_ERR_INVALID);
  ((char *)blob)[0] ^= (char)0xFF;
  nB += dp_ddc_execute (r2, in + cut, L - cut, outB + nB, CAP - nB);
  dp_ddc_destroy (r2);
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

/* ══════════════════════════════════════════════════════════════════════════
 * The matched flavor and the two control ports
 *
 * The pulse itself is RateConverter's (tested there); what these pin is what
 * this layer adds: that the pulse survives the composition, that the two
 * ports are exactly the LO's and the terminal stage's own accumulators, and
 * that a loop closed around either one behaves.
 * ══════════════════════════════════════════════════════════════════════════
 */

/* The two constructors are the two flavors: the matched one refuses to build
 * an unmatched object, and everything else is rejected rather than coerced. */
static void
test_flavors_and_invalid_params (void)
{
  dp_ddc_state_t *plain = dp_ddc_create (0.0, 0.25);
  DP_CHECK (plain != NULL);
  DP_CHECK (dp_ddc_get_clipped (plain) == false);
  dp_ddc_destroy (plain);

  DP_CHECK (dp_ddc_create (0.0, 0.0) == NULL);
  DP_CHECK (dp_ddc_create (0.0, -0.25) == NULL);
  /* RC_PULSE_NONE would hand back an object whose "matched filter" is a
     Kaiser anti-alias bank — that is what dp_ddc_create() is for. */
  DP_CHECK (
      dp_ddc_create_matched (0.0, 0.25, RC_PULSE_NONE, 0.35, 8, 2.0, 1024)
      == NULL);
  DP_CHECK (
      dp_ddc_create_matched (0.0, -0.25, RC_PULSE_RRC, 0.35, 8, 2.0, 1024)
      == NULL);
  DP_CHECK (dp_ddc_create_matched (0.0, 0.25, RC_PULSE_RRC, 2.0, 8, 2.0, 1024)
            == NULL); /* beta out of range — rejected by the cascade */

  dp_ddc_state_t *m
      = dp_ddc_create_matched (0.0, 0.125, RC_PULSE_RRC, 0.35, 8, 2.0, 1024);
  DP_CHECK (m != NULL);
  dp_ddc_destroy (m);
  dp_ddc_state_t *r
      = dp_ddc_create_matched (0.0, 0.125, RC_PULSE_IANDD, 0.35, 4, 4.0, 256);
  DP_CHECK (r != NULL);
  dp_ddc_destroy (r);
}

/* The frequency port IS the LO's frequency axis: steering by `f` from a
 * centre of zero is bit-for-bit the same stream as tuning the LO to `f` and
 * steering by nothing. That equivalence is the whole claim — the port adds no
 * scaling, no smoothing and no state of its own. */
static void
test_freq_port_is_the_lo_axis (void)
{
  const double    f = 0.037, rate = 0.125;
  const size_t    L = 2048, CAP = 512;
  float _Complex *in   = malloc (L * sizeof (float _Complex));
  float _Complex *outA = malloc (CAP * sizeof (float _Complex));
  float _Complex *outB = malloc (CAP * sizeof (float _Complex));
  float _Complex *outC = malloc (CAP * sizeof (float _Complex));
  for (size_t i = 0; i < L; i++)
    in[i] = (float)(0.25 * cos (0.11 * (double)i))
            + I * (float)(0.25 * sin (0.029 * (double)i));

  dp_ddc_state_t *a
      = dp_ddc_create_matched (0.0, rate, RC_PULSE_RRC, 0.35, 8, 2.0, 1024);
  dp_ddc_state_t *b
      = dp_ddc_create_matched (f, rate, RC_PULSE_RRC, 0.35, 8, 2.0, 1024);
  dp_ddc_state_t *c
      = dp_ddc_create_matched (0.0, rate, RC_PULSE_RRC, 0.35, 8, 2.0, 1024);
  size_t nA = dp_ddc_execute_ctrl (a, in, L, 0.0, f, outA, CAP);
  size_t nB = dp_ddc_execute_ctrl (b, in, L, 0.0, 0.0, outB, CAP);
  size_t nC = dp_ddc_execute_ctrl (c, in, L, 0.0, 0.0, outC, CAP);

  DP_CHECK (nA == nB);
  int bad = 0;
  for (size_t i = 0; i < nA && i < nB; i++)
    if (crealf (outA[i]) != crealf (outB[i])
        || cimagf (outA[i]) != cimagf (outB[i]))
      bad++;
  DP_CHECK (bad == 0);

  /* Teeth: the same comparison against an unsteered LO must fail loudly, or
     the equality above would be vacuous. */
  int differs = 0;
  for (size_t i = 0; i < nA && i < nC; i++)
    if (cabsf (outA[i] - outC[i]) > 1e-3f)
      differs++;
  DP_CHECK (differs > (int)(nA / 4));

  /* And the centre frequency is untouched — the deviation is per-sample and
     transient, so the object holds no loop state. */
  DP_CHECK (dp_ddc_get_norm_freq (a) == 0.0);

  dp_ddc_destroy (a);
  dp_ddc_destroy (b);
  dp_ddc_destroy (c);
  free (in);
  free (outA);
  free (outB);
  free (outC);
}

/* Push == block, bit-for-bit, with BOTH ports held off centre. The block form
 * is the cheap open-loop path (a fixed Doppler offset, a rate trim); the push
 * form is the only one a closed loop can use. They must not drift. */
static void
test_push_equals_block (void)
{
  const double    rate = 0.125, rctrl = 0.002, fctrl = 0.01;
  const size_t    L = 2048, CAP = 512;
  float _Complex *in   = malloc (L * sizeof (float _Complex));
  float _Complex *outA = malloc (CAP * sizeof (float _Complex));
  float _Complex *outB = malloc (CAP * sizeof (float _Complex));
  for (size_t i = 0; i < L; i++)
    in[i] = (float)(0.25 * cos (0.11 * (double)i))
            + I * (float)(0.25 * sin (0.029 * (double)i));

  dp_ddc_state_t *a
      = dp_ddc_create_matched (-0.1, rate, RC_PULSE_RRC, 0.35, 8, 2.0, 1024);
  dp_ddc_state_t *b
      = dp_ddc_create_matched (-0.1, rate, RC_PULSE_RRC, 0.35, 8, 2.0, 1024);
  size_t nA = dp_ddc_execute_ctrl (a, in, L, rctrl, fctrl, outA, CAP);
  size_t nB = 0;
  for (size_t i = 0; i < L; i++)
    nB += dp_ddc_execute_ctrl_push (b, in[i], rctrl, fctrl, outB + nB,
                                    CAP - nB);
  DP_CHECK (nA == nB);
  int bad = 0;
  for (size_t i = 0; i < nA && i < nB; i++)
    if (crealf (outA[i]) != crealf (outB[i])
        || cimagf (outA[i]) != cimagf (outB[i]))
      bad++;
  DP_CHECK (bad == 0);
  dp_ddc_destroy (a);
  dp_ddc_destroy (b);
  free (in);
  free (outA);
  free (outB);
}

/* End to end: a carrier at 0.09375*fs carrying RRC-BPSK at 16 samples/symbol
 * comes out as symbols at two samples/symbol, matched-filtered by the same
 * dot product that decimated it. rate = 2/16 is an exact power of two, so the
 * ordinary planner would drop the fractional stage entirely — the matched
 * flavor appends it anyway, which is what makes the result steerable.
 *
 * The floor here is the plan's, not the matched filter's: this rate plans
 * CIC(8), whose alias bands fold back at about -30 dB. (The real-input twin
 * sees 2*rate, plans halfbands, and reaches -60 dB — see test_ddcr_core.c.) */
static void
test_matched_recovers_symbols (void)
{
  const double sps = 16.0, fc = 0.09375, rate = 2.0 / 16.0;
  double       best = 1e9;

  for (int j = 0; j < 16; j++)
    {
      size_t          n;
      float _Complex *x = mf_tx (sps, j / 16.0, fc, &n);
      float _Complex *y = calloc (n, sizeof *y);
      DP_CHECK (x != NULL && y != NULL);
      if (!x || !y)
        {
          free (x);
          free (y);
          return;
        }
      dp_ddc_state_t *d  = dp_ddc_create_matched (-fc, rate, RC_PULSE_RRC,
                                                  MF_BETA, MF_SPAN, 2.0, 1024);
      size_t          ny = dp_ddc_execute (d, x, n, y, n);
      double          e  = mf_evm_db (y, ny);
      if (e < best)
        best = e;
      dp_ddc_destroy (d);
      free (x);
      free (y);
    }

  DP_CHECK (best < -40.0); /* measured -45.4 dB (CIC(8) alias floor) */
  if (best >= -40.0)
    DP_TEST_ERR ("  matched DDC EVM: %.1f dB\n", best);
}

/* The carrier port closes. A tone 0.01 cycles/sample away from where the LO
 * is tuned comes out spinning; a first-order loop reading the output phase
 * increment and writing `freq_ctrl` drives that to zero. This is the point of
 * the port being the dual of the timing one — same loop shape, other
 * accumulator — and it is the only thing here that runs closed.
 *
 * The gain is small for a reason worth stating: the loop closes AROUND the
 * matched filter, so its dead time is that filter's group delay (tens of
 * output samples for a span-8 RRC plus the cascade in front). Measured on
 * this configuration, mu = 0.01 and 0.02 converge to the mistune within 1e-9,
 * mu = 0.05 is marginal (6e-3 left after 2048 outputs) and mu = 0.1 diverges
 * outright and wanders — the same reason a real receiver's carrier loop
 * bandwidth is a small fraction of the symbol rate. */
static void
test_carrier_loop_pulls_in (void)
{
  const double f0 = 0.05, tuned = -0.04, rate = 0.25, mu = 0.01;
  const size_t L = 8192;
  float _Complex o[8];

  dp_ddc_state_t *s
      = dp_ddc_create_matched (tuned, rate, RC_PULSE_RRC, 0.35, 8, 2.0, 1024);
  DP_CHECK (s != NULL);

  double freq_ctrl = 0.0, e_last = 0.0;
  float _Complex prev = 0.0f;
  int have_prev       = 0;
  for (size_t i = 0; i < L; i++)
    {
      double ph        = 2.0 * M_PI * f0 * (double)i;
      float _Complex x = (float _Complex) (0.25 * (cos (ph) + I * sin (ph)));
      size_t n         = dp_ddc_execute_ctrl_push (s, x, 0.0, freq_ctrl, o, 8);
      for (size_t j = 0; j < n; j++)
        {
          if (have_prev && i > 1024) /* let the cascade's delay lines fill */
            {
              /* Residual frequency in cycles per OUTPUT sample; the port
                 wants cycles per INPUT sample, hence the rate factor. */
              e_last = carg (o[j] * conjf (prev)) / (2.0 * M_PI);
              freq_ctrl -= mu * e_last * rate;
            }
          prev      = o[j];
          have_prev = 1;
        }
    }
  DP_CHECK (fabs (f0 + tuned + freq_ctrl) < 1e-6); /* measured 6e-11 */
  DP_CHECK (fabs (e_last) < 1e-5);
  DP_CHECK (dp_ddc_get_norm_freq (s) == tuned); /* the centre never moved */
  dp_ddc_destroy (s);

  /* Teeth: hold the port at zero and the same stream keeps spinning at
     0.01/rate cycles per output sample. */
  dp_ddc_state_t *t
      = dp_ddc_create_matched (tuned, rate, RC_PULSE_RRC, 0.35, 8, 2.0, 1024);
  double open_e = 0.0;
  prev          = 0.0f;
  have_prev     = 0;
  for (size_t i = 0; i < L; i++)
    {
      double ph        = 2.0 * M_PI * f0 * (double)i;
      float _Complex x = (float _Complex) (0.25 * (cos (ph) + I * sin (ph)));
      size_t n         = dp_ddc_execute_ctrl_push (t, x, 0.0, 0.0, o, 8);
      for (size_t j = 0; j < n; j++)
        {
          if (have_prev && i > 1024)
            open_e = carg (o[j] * conjf (prev)) / (2.0 * M_PI);
          prev      = o[j];
          have_prev = 1;
        }
    }
  DP_CHECK (fabs (open_e - (f0 + tuned) / rate) < 1e-3);
  dp_ddc_destroy (t);
}

/* The CIC's silent input bound is observable through the composition: a DDC
 * that plans a CIC inherits it, and nothing in the samples says so. */
static void
test_clipped_forwards (void)
{
  const size_t    L   = 1024;
  float _Complex *in  = malloc (L * sizeof (float _Complex));
  float _Complex *out = malloc (L * sizeof (float _Complex));
  for (size_t i = 0; i < L; i++)
    /* twice the CIC's full scale as built */
    in[i] = (float)(2.0 * CIC_PAPR_WIDE * cos (0.11 * (double)i));

  /* rate 2/64 plans a CIC(32) + terminal stage. */
  dp_ddc_state_t *d = dp_ddc_create_matched (0.0, 2.0 / 64.0, RC_PULSE_RRC,
                                             0.35, 8, 2.0, 1024);
  DP_CHECK (dp_ddc_get_clipped (d) == false);
  dp_ddc_execute (d, in, L, out, L);
  DP_CHECK (dp_ddc_get_clipped (d) == true);
  dp_ddc_reset (d);
  DP_CHECK (dp_ddc_get_clipped (d)
            == false); /* sticky until reset, not forever */
  dp_ddc_destroy (d);

  /* A halfband plan has no CIC, so the honest answer is false however hard it
     is driven — those plans are scale-free. */
  dp_ddc_state_t *h
      = dp_ddc_create_matched (0.0, 0.5, RC_PULSE_RRC, 0.35, 8, 2.0, 1024);
  dp_ddc_execute (h, in, L, out, L);
  DP_CHECK (dp_ddc_get_clipped (h) == false);
  dp_ddc_destroy (h);

  free (in);
  free (out);
}

/* A matched DDC serializes like any other: same descriptor in, bit-exact
 * resume. And a blob from a matched cascade must not restore into a plain one
 * at the same rate — the stage plans differ, so the envelope rejects it
 * rather than reinterpreting the bytes. */
static void
test_matched_state_roundtrip (void)
{
  const double    rate = 0.125, nf = -0.1;
  const size_t    L = 4096, cut = 1201, CAP = 1024;
  float _Complex *in   = malloc (L * sizeof (float _Complex));
  float _Complex *outA = malloc (CAP * sizeof (float _Complex));
  float _Complex *outB = malloc (CAP * sizeof (float _Complex));
  for (size_t i = 0; i < L; i++)
    in[i] = (float)(0.25 * cos (0.17 * (double)i))
            + I * (float)(0.25 * sin (0.013 * (double)i));

  dp_ddc_state_t *a
      = dp_ddc_create_matched (nf, rate, RC_PULSE_RRC, 0.35, 8, 2.0, 1024);
  size_t nA = dp_ddc_execute (a, in, L, outA, CAP);
  dp_ddc_destroy (a);

  dp_ddc_state_t *b
      = dp_ddc_create_matched (nf, rate, RC_PULSE_RRC, 0.35, 8, 2.0, 1024);
  size_t nB   = dp_ddc_execute (b, in, cut, outB, CAP);
  void  *blob = malloc (dp_ddc_state_bytes (b));
  dp_ddc_get_state (b, blob);
  dp_ddc_destroy (b);

  dp_ddc_state_t *c
      = dp_ddc_create_matched (nf, rate, RC_PULSE_RRC, 0.35, 8, 2.0, 1024);
  DP_CHECK (dp_ddc_set_state (c, blob) == DP_OK);
  nB += dp_ddc_execute (c, in + cut, L - cut, outB + nB, CAP - nB);
  dp_ddc_destroy (c);

  DP_CHECK (nA == nB);
  int bad = 0;
  for (size_t i = 0; i < nA && i < nB; i++)
    if (crealf (outA[i]) != crealf (outB[i])
        || cimagf (outA[i]) != cimagf (outB[i]))
      bad++;
  DP_CHECK (bad == 0);

  dp_ddc_state_t *plain = dp_ddc_create (nf, rate);
  DP_CHECK (dp_ddc_set_state (plain, blob) == DP_ERR_INVALID);
  dp_ddc_destroy (plain);

  free (blob);
  free (in);
  free (outA);
  free (outB);
}

/* A block too long to size is refused, the state untouched.
 *
 * Both block forms mix into a scratch of n_in complex samples. n_in =
 * 2^(w-3) is 2^w bytes, which used to wrap to a 0-byte scratch the LO then
 * wrote n_in phasors into. Each form now returns 0 before reading any input.
 * The positive control: the same object then runs the same input at a sane
 * length bit-exact against a fresh twin, so the refusal came from the
 * wrapping length and left nothing behind. */
static int
test_huge_block_refused (void)
{
  enum
  {
    N = 256
  };
  const size_t wrap = SIZE_MAX / sizeof (float _Complex) + 1u;
  float _Complex x[N], ya[N], yb[N];
  for (int k = 0; k < N; k++)
    x[k] = CMPLXF ((float)cos (0.05 * k), (float)sin (0.03 * k));

  dp_ddc_state_t *a = dp_ddc_create (0.01, 0.5);
  dp_ddc_state_t *b = dp_ddc_create (0.01, 0.5);
  DP_REQUIRE (a && b);
  DP_CHECK (dp_ddc_execute (a, x, wrap, ya, N) == 0);
  DP_CHECK (dp_ddc_execute_ctrl (a, x, wrap, 0.0, 0.0, ya, N) == 0);

  size_t na = dp_ddc_execute (a, x, N, ya, N);
  size_t nb = dp_ddc_execute (b, x, N, yb, N);
  DP_CHECK (na > 0 && na == nb);
  DP_CHECK (memcmp (ya, yb, na * sizeof ya[0]) == 0);
  na = dp_ddc_execute_ctrl (a, x, N, 0.0, 0.0, ya, N);
  nb = dp_ddc_execute_ctrl (b, x, N, 0.0, 0.0, yb, N);
  DP_CHECK (na > 0 && na == nb);
  DP_CHECK (memcmp (ya, yb, na * sizeof ya[0]) == 0);
  dp_ddc_destroy (a);
  dp_ddc_destroy (b);
  return 0;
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
  static const double rates[2] = { 0.99, 0.0625 };
  static const double psps[2]  = { 3.663, 4.0 };
  for (int k = 0; k < 2; k++)
    for (int sc = 0; sc < 2; sc++)
      {
        const int       arms = sc ? RC_ARM_UNIT_NOISE : RC_ARM_SYMBOL;
        dp_ddc_state_t *dp   = dp_ddc_create_matched_scaled (
            -0.03, rates[k], RC_PULSE_IANDD, 0.0, 1, psps[k], 1024, arms);
        dp_ddc_state_t *dt = dp_ddc_create_matched_scaled (
            -0.03, rates[k], RC_PULSE_IANDD, 0.0, 1, psps[k], 1024, arms);
        dp_ddc_state_t *ds = dp_ddc_create_matched (
            -0.03, rates[k], RC_PULSE_IANDD, 0.0, 1, psps[k], 1024);
        dp_RateConverter_state_t *rc = dp_RateConverter_create_matched_scaled (
            rates[k], 1, RC_PULSE_IANDD, 0.0, 1, psps[k], 1024, arms);
        dp_RateConverter_state_t *rt = dp_RateConverter_create_matched_scaled (
            rates[k], 1, RC_PULSE_IANDD, 0.0, 1, psps[k], 1024, arms);
        DP_REQUIRE (dp && dt && ds && rc && rt);
        DP_CHECK (dp_ddc_has_derivative (dp) == 1);
        DP_CHECK (dp_ddc_has_derivative (ds) == 0);
        size_t total = 0, nd = 0;
        int    same = 1, tap = 1, live = 0, pre_seen = 0;
        float  pmax = 0.0f;
        static float _Complex po[2 * N], pto[2 * N];
        static uint32_t darm[2 * N];
        for (size_t n = 0; n < N; n++)
          {
            const float _Complex x = (float _Complex) (
                cosf (0.37f * (float)n) + 0.5f * I * sinf (0.11f * (float)n));
            const double rctl = 2e-3 * sin (0.0037 * (double)n);
            const double fctl = 1e-4 * cos (0.0011 * (double)n);
            float _Complex o[CAP], d[CAP], ot[CAP], ro[CAP], rd[CAP];
            uint32_t a[CAP], ra[CAP];
            double   c[CAP], rcu[CAP];
            float _Complex lo = 0.0f, lot = 0.0f, pp = 0.0f, pt = 0.0f;
            float _Complex rp = 0.0f, rtp = 0.0f, rto[CAP];
            int nlo = 0, nlot = 0, npp = -1, npt = -1, rnp = -1, rtnp = -1;
            const size_t np = dp_ddc_execute_ctrl_push_pair (
                dp, x, rctl, fctl, o, d, a, c, CAP, &lo, &nlo, &pp, &npp);
            const size_t nt = dp_ddc_execute_ctrl_push_tap2 (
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
                "ddc", k, sc, worst);
        tap &= worst <= 1.0;
        DP_CHECK_MSG (
            same, "the pair and the tap are the converter's, byte for byte");
        DP_CHECK_MSG (tap, "the pair's out is the tap call's, to rounding");
        DP_CHECK_MSG (pre_seen, "the pre-terminal tap is written");
        DP_CHECK_MSG (live, "the derivative bank is read");
        dp_RateConverter_destroy (rt);
        dp_RateConverter_destroy (rc);
        dp_ddc_destroy (ds);
        dp_ddc_destroy (dt);
        dp_ddc_destroy (dp);
      }
  return 0;
}

int
main (void)
{
  dp_ddc_state_t *obj = dp_ddc_create (0.0, 0.25);
  DP_CHECK (obj != NULL);
  if (!obj)
    return 1;
  dp_ddc_reset (obj);
  dp_ddc_destroy (obj);

  test_state_roundtrip ();
  test_flavors_and_invalid_params ();
  test_freq_port_is_the_lo_axis ();
  test_push_equals_block ();
  test_matched_recovers_symbols ();
  test_carrier_loop_pulls_in ();
  test_clipped_forwards ();
  test_matched_state_roundtrip ();
  test_huge_block_refused ();
  DP_CHECK (test_pair_is_the_converters_pair () == 0);

  DP_TEST_END ("test_ddc_core");
}
