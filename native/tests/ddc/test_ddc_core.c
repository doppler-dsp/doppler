/*
 * test_ddc_core.c — C-level unit tests for the complex-input DDC.
 *
 * Covers the plain flavor (dp_ddc_create) and the matched one
 * (dp_ddc_create_matched), the two control ports, and serialization. The
 * real-input twin has its own suite in test_ddcr_core.c.
 */
#include "doppler/RateConverter/RateConverter_core.h"
#include "doppler/cic/cic_core.h"
#include "doppler/ddc/ddc_core.h"
#include "doppler/ddc/ddc_private.h"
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

  dp_ddc_state_t *ra = dp_ddc_create (norm_freq, rate, 0);
  size_t          nA = dp_ddc_execute (ra, in, L, outA, CAP);
  dp_ddc_destroy (ra);

  dp_ddc_state_t *r1   = dp_ddc_create (norm_freq, rate, 0);
  size_t          nB   = dp_ddc_execute (r1, in, cut, outB, CAP);
  size_t          sb   = dp_ddc_state_bytes (r1);
  void           *blob = malloc (sb);
  dp_ddc_get_state (r1, blob);
  dp_ddc_destroy (r1);

  dp_ddc_state_t *r2 = dp_ddc_create (norm_freq, rate, 0);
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
  dp_ddc_state_t *plain = dp_ddc_create (0.0, 0.25, 0);
  DP_CHECK (plain != NULL);
  DP_CHECK (dp_ddc_get_clipped (plain) == false);
  dp_ddc_destroy (plain);

  DP_CHECK (dp_ddc_create (0.0, 0.0, 0) == NULL);
  DP_CHECK (dp_ddc_create (0.0, -0.25, 0) == NULL);
  /* DP_RC_PULSE_NONE would hand back an object whose "matched filter" is a
     Kaiser anti-alias bank — that is what dp_ddc_create() is for. */
  DP_CHECK (
      dp_ddc_create_matched (0.0, 0.25, DP_RC_PULSE_NONE, 0.35, 8, 2.0, 1024)
      == NULL);
  DP_CHECK (
      dp_ddc_create_matched (0.0, -0.25, DP_RC_PULSE_RRC, 0.35, 8, 2.0, 1024)
      == NULL);
  DP_CHECK (
      dp_ddc_create_matched (0.0, 0.25, DP_RC_PULSE_RRC, 2.0, 8, 2.0, 1024)
      == NULL); /* beta out of range — rejected by the cascade */

  dp_ddc_state_t *m = dp_ddc_create_matched (0.0, 0.125, DP_RC_PULSE_RRC, 0.35,
                                             8, 2.0, 1024);
  DP_CHECK (m != NULL);
  dp_ddc_destroy (m);
  dp_ddc_state_t *r = dp_ddc_create_matched (0.0, 0.125, DP_RC_PULSE_IANDD,
                                             0.35, 4, 4.0, 256);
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
      = dp_ddc_create_matched (0.0, rate, DP_RC_PULSE_RRC, 0.35, 8, 2.0, 1024);
  dp_ddc_state_t *b
      = dp_ddc_create_matched (f, rate, DP_RC_PULSE_RRC, 0.35, 8, 2.0, 1024);
  dp_ddc_state_t *c
      = dp_ddc_create_matched (0.0, rate, DP_RC_PULSE_RRC, 0.35, 8, 2.0, 1024);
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

  dp_ddc_state_t *a = dp_ddc_create_matched (-0.1, rate, DP_RC_PULSE_RRC, 0.35,
                                             8, 2.0, 1024);
  dp_ddc_state_t *b = dp_ddc_create_matched (-0.1, rate, DP_RC_PULSE_RRC, 0.35,
                                             8, 2.0, 1024);
  size_t          nA = dp_ddc_execute_ctrl (a, in, L, rctrl, fctrl, outA, CAP);
  size_t          nB = 0;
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
      dp_ddc_state_t *d  = dp_ddc_create_matched (-fc, rate, DP_RC_PULSE_RRC,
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

  dp_ddc_state_t *s = dp_ddc_create_matched (tuned, rate, DP_RC_PULSE_RRC,
                                             0.35, 8, 2.0, 1024);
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
  dp_ddc_state_t *t      = dp_ddc_create_matched (tuned, rate, DP_RC_PULSE_RRC,
                                                  0.35, 8, 2.0, 1024);
  double          open_e = 0.0;
  prev                   = 0.0f;
  have_prev              = 0;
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
    in[i] = (float)(2.0 * DP_CIC_PAPR_WIDE * cos (0.11 * (double)i));

  /* rate 2/64 plans a CIC(32) + terminal stage. */
  dp_ddc_state_t *d = dp_ddc_create_matched (0.0, 2.0 / 64.0, DP_RC_PULSE_RRC,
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
      = dp_ddc_create_matched (0.0, 0.5, DP_RC_PULSE_RRC, 0.35, 8, 2.0, 1024);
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
      = dp_ddc_create_matched (nf, rate, DP_RC_PULSE_RRC, 0.35, 8, 2.0, 1024);
  size_t nA = dp_ddc_execute (a, in, L, outA, CAP);
  dp_ddc_destroy (a);

  dp_ddc_state_t *b
      = dp_ddc_create_matched (nf, rate, DP_RC_PULSE_RRC, 0.35, 8, 2.0, 1024);
  size_t nB   = dp_ddc_execute (b, in, cut, outB, CAP);
  void  *blob = malloc (dp_ddc_state_bytes (b));
  dp_ddc_get_state (b, blob);
  dp_ddc_destroy (b);

  dp_ddc_state_t *c
      = dp_ddc_create_matched (nf, rate, DP_RC_PULSE_RRC, 0.35, 8, 2.0, 1024);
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

  dp_ddc_state_t *plain = dp_ddc_create (nf, rate, 0);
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

  dp_ddc_state_t *a = dp_ddc_create (0.01, 0.5, 0);
  dp_ddc_state_t *b = dp_ddc_create (0.01, 0.5, 0);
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
        const int       arms = sc ? DP_RC_ARM_UNIT_NOISE : DP_RC_ARM_SYMBOL;
        dp_ddc_state_t *dp   = dp_ddc_create_matched_scaled (
            -0.03, rates[k], DP_RC_PULSE_IANDD, 0.0, 1, psps[k], 1024, arms);
        dp_ddc_state_t *dt = dp_ddc_create_matched_scaled (
            -0.03, rates[k], DP_RC_PULSE_IANDD, 0.0, 1, psps[k], 1024, arms);
        dp_ddc_state_t *ds = dp_ddc_create_matched (
            -0.03, rates[k], DP_RC_PULSE_IANDD, 0.0, 1, psps[k], 1024);
        dp_RateConverter_state_t *rc = dp_RateConverter_create_matched_scaled (
            rates[k], 1, DP_RC_PULSE_IANDD, 0.0, 1, psps[k], 1024, arms);
        dp_RateConverter_state_t *rt = dp_RateConverter_create_matched_scaled (
            rates[k], 1, DP_RC_PULSE_IANDD, 0.0, 1, psps[k], 1024, arms);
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
        const dp_resamp_state_t *bank
            = (const dp_resamp_state_t *)
                  dp->rc->stage_ptrs[dp->rc->n_stages - 1];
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

/* ── group_delay places a pulse (#3746 item 3) ───────────────────────────
 * A Gaussian pulse at a fractional input time t0, on a carrier, goes
 * through the DDC; the output's centre k_c must satisfy
 * k_c / rate - group_delay == t0, the header's definition.  The centre is
 * the first moment of |y|^2 over the whole output: a symmetric pulse
 * through a linear-phase cascade stays symmetric about its delayed centre,
 * so this measures the DDC and not an estimator (a three-point
 * log-parabola at the peak, exact for a sampled Gaussian, read up to 12
 * input samples off on a Resampler plan, from the bank's amplitude ripple
 * on a flat top).  Each case also runs in pieces whose boundary falls
 * inside the pulse (the bytes of one execute) and after a
 * reset following unrelated input (the bytes of a fresh one).  ALIGN_TOL is
 * input samples, from the measured worst (1.97e-2, printed below); sabotage,
 * each red: group_delay + 1 input sample (every case); the compensator's
 * centre left out of it (the compensated cases, 192 input samples off). */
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
run_pieces (dp_ddc_state_t *d, const float _Complex *x, size_t n, size_t cut,
            float _Complex *y, size_t cap)
{
  size_t got = 0;
  for (size_t i = 0; i < n; i += cut)
    {
      size_t len = n - i < cut ? n - i : cut;
      got += dp_ddc_execute (d, x + i, len, y + got, cap - got);
    }
  return got;
}

static int
test_group_delay_places_a_pulse (void)
{
  static const struct
  {
    double rate, fc;
    int    compensate, matched;
  } cs[] = {
    { 0.25, 0.0, 0, 0 },       { 0.25, 0.37, 0, 0 },
    { 1.0 / 64, -0.21, 0, 0 }, { 1.0 / 64, 0.37, 1, 0 },
    { 0.3, 0.0, 0, 0 },        { 2.0, 0.1, 0, 0 },
    { 0.1, 0.0, 1, 0 },        { 1.0 / 12, -0.21, 1, 0 },
    { 0.25, 0.37, 0, 1 },
  };
  double worst = 0;
  for (size_t c = 0; c < sizeof cs / sizeof *cs; c++)
    {
      const double    rate = cs[c].rate, fc = cs[c].fc;
      dp_ddc_state_t *d
          = cs[c].matched ? dp_ddc_create_matched (-fc, rate, DP_RC_PULSE_RRC,
                                                   0.35, 8, 2.0, 1024)
                          : dp_ddc_create (-fc, rate, cs[c].compensate);
      DP_REQUIRE (d != NULL);
      const double    gd  = dp_ddc_get_group_delay (d);
      const double    sig = 12.0 / (rate < 1.0 ? rate : 1.0);
      const double    t0  = gd + 8.0 * sig + 100.37;
      const size_t    n   = (size_t)(t0 + 8.0 * sig + 2.0 * gd + 400.0);
      const size_t    cap = (size_t)((double)n * rate) + 64;
      float _Complex *x   = malloc (n * sizeof *x);
      float _Complex *y   = malloc (cap * sizeof *y);
      float _Complex *z   = malloc (cap * sizeof *z);
      DP_REQUIRE (x && y && z);
      for (size_t i = 0; i < n; i++)
        {
          const double u = ((double)i - t0) / sig;
          x[i] = (float _Complex) (exp (-0.5 * u * u)
                                   * cexp (I * 2.0 * M_PI * fc * (double)i));
        }
      const size_t got = dp_ddc_execute (d, x, n, y, cap);
      const double err = pulse_centre (y, got) / rate - gd - t0;
      worst            = fabs (err) > worst ? fabs (err) : worst;
      if (fabs (err) > ALIGN_TOL)
        DP_TEST_ERR ("  rate %g compensate %d matched %d fc %g: centre "
                     "%+.4f input samples from k / rate - group_delay\n",
                     rate, cs[c].compensate, cs[c].matched, fc, err);
      DP_CHECK (fabs (err) <= ALIGN_TOL);

      /* pieces cut inside the pulse: the same bytes */
      dp_ddc_reset (d);
      const size_t got2
          = run_pieces (d, x, n, (size_t)t0 - (size_t)(2.0 * sig), z, cap);
      DP_CHECK_MSG (got2 == got && memcmp (y, z, got * sizeof *y) == 0,
                    "pieces give the bytes of one execute");

      /* a reset after unrelated input: the bytes of a fresh DDC */
      for (size_t i = 0; i < n; i++)
        z[i % cap] = 0;
      (void)run_pieces (d, y, got < n ? got : n, 333, z, cap);
      dp_ddc_reset (d);
      const size_t got3 = dp_ddc_execute (d, x, n, z, cap);
      DP_CHECK_MSG (got3 == got && memcmp (y, z, got * sizeof *y) == 0,
                    "reset gives the bytes of a fresh DDC");
      free (x);
      free (y);
      free (z);
      dp_ddc_destroy (d);
    }
  printf ("  group_delay places a pulse to within %.2e input samples "
          "(bound %.2f)\n",
          worst, ALIGN_TOL);
  return 0;
}

/* ── compensate flattens the channel (#1571) ─────────────────────────────
 * A complex tone at f_out (in output rates) through DDC(rate = 1/R) on a
 * CIC-only plan, against the response the stages define: the CIC's
 * (sin(pi f R) / (R sin(pi f)))^DP_CIC_N and, with compensate, the
 * compensator's taps from dp_ciccompmf(DP_CIC_N, R, 7) (RateConverter's
 * 7-tap design) at f_out -- the prediction is computed from the
 * coefficients, the gain measured from samples.  Both relative to DC.
 * 0.7 f_out is in the CIC's transition band, aliased to -0.3: there the
 * response is far from flat, so a prediction built on the wrong stage
 * cannot pass by being flat.  FLAT_TOL_DB from the measured worst
 * (7.8e-7 dB, printed below); sabotage, each red: the compensate flag
 * dropped on its way to the cascade (the compensated tones, the `+FIR`
 * label and the reject key); the prediction built for R / 2. */
#define FLAT_TOL_DB 1e-4
static double
tone_gain (double rate, int compensate, double f_out)
{
  dp_ddc_state_t *d = dp_ddc_create (0.0, rate, compensate);
  DP_CHECK (d != NULL);
  if (!d)
    return NAN;
  const size_t    n = (size_t)(4096.0 / rate), cap = 4096 + 64;
  float _Complex *x = malloc (n * sizeof *x), *y = malloc (cap * sizeof *y);
  DP_CHECK (x && y);
  if (!x || !y)
    {
      free (x);
      free (y);
      dp_ddc_destroy (d);
      return NAN;
    }
  const double f = f_out * rate; /* cycles per input sample */
  for (size_t i = 0; i < n; i++)
    x[i] = (float _Complex)cexp (I * 2.0 * M_PI * f * (double)i);
  const size_t got = dp_ddc_execute (d, x, n, y, cap);
  double       acc = 0;
  for (size_t k = got / 2; k < got; k++)
    acc += cabs ((double _Complex)y[k]);
  free (x);
  free (y);
  dp_ddc_destroy (d);
  return acc / (double)(got - got / 2);
}

static double
predicted_gain (unsigned R, int compensate, double f_out)
{
  const double f   = f_out / (double)R;
  double       cic = 1.0;
  if (f != 0.0)
    cic = pow (fabs (sin (M_PI * f * R) / (R * sin (M_PI * f))), DP_CIC_N);
  if (!compensate)
    return cic;
  double h[7];
  dp_ciccompmf (h, DP_CIC_N, R, 7);
  double _Complex hc = 0;
  for (int j = 0; j < 7; j++)
    hc += h[j] * cexp (-I * 2.0 * M_PI * f_out * (double)j);
  double h0 = 0;
  for (int j = 0; j < 7; j++)
    h0 += h[j];
  return cic * cabs (hc) / fabs (h0);
}

static int
test_compensate_flattens_the_channel (void)
{
  static const unsigned Rs[]     = { 64, 16 };
  static const double   fs[]     = { 0.1, 0.2, 0.25, 0.3, 0.4, 0.7 };
  double                worst    = 0;
  double                droop[2] = { 0, 0 };
  for (size_t r = 0; r < 2; r++)
    for (int comp = 0; comp < 2; comp++)
      {
        const double    rate = 1.0 / Rs[r];
        dp_ddc_state_t *d    = dp_ddc_create (0.0, rate, comp);
        DP_REQUIRE (d != NULL);
        DP_REQUIRE (dp_ddc_num_stages (d) == 1);
        DP_CHECK (strncmp (dp_ddc_stages_value (d, 0), "CIC(", 4) == 0);
        DP_CHECK ((strstr (dp_ddc_stages_value (d, 0), "+FIR") != NULL)
                  == (comp != 0));
        dp_ddc_destroy (d);
        const double g0 = tone_gain (rate, comp, 0.0);
        for (size_t i = 0; i < sizeof fs / sizeof *fs; i++)
          {
            const double meas
                = 20.0 * log10 (tone_gain (rate, comp, fs[i]) / g0);
            const double pred
                = 20.0 * log10 (predicted_gain (Rs[r], comp, fs[i]));
            const double e = fabs (meas - pred);
            worst          = e > worst ? e : worst;
            if (e > FLAT_TOL_DB)
              DP_TEST_ERR ("  R %u compensate %d f_out %.2f: %.3f dB, the "
                           "stages give %.3f\n",
                           Rs[r], comp, fs[i], meas, pred);
            DP_CHECK (e <= FLAT_TOL_DB);
            if (r == 0 && fs[i] == 0.25)
              droop[comp] = meas;
          }
      }
  printf ("  compensate: at 0.25 fs_out, R 64, %.2f dB without and %.2f dB "
          "with; every tone within %.1e dB of the stages' response (bound "
          "%.0e)\n",
          droop[0], droop[1], worst, FLAT_TOL_DB);
  return 0;
}

/* compensate builds a different cascade, so a blob from one setting is
   refused by the other, both ways, and nothing changes. */
static int
test_compensate_is_a_reject_key (void)
{
  dp_ddc_state_t *a = dp_ddc_create (-0.1, 1.0 / 64, 0);
  dp_ddc_state_t *b = dp_ddc_create (-0.1, 1.0 / 64, 1);
  DP_REQUIRE (a && b);
  const size_t   na = dp_ddc_state_bytes (a), nb = dp_ddc_state_bytes (b);
  unsigned char *ba = malloc (na), *bb = malloc (nb);
  DP_REQUIRE (ba && bb);
  dp_ddc_get_state (a, ba);
  dp_ddc_get_state (b, bb);
  DP_CHECK (dp_ddc_set_state (b, ba) == DP_ERR_INVALID);
  DP_CHECK (dp_ddc_set_state (a, bb) == DP_ERR_INVALID);
  DP_CHECK (dp_ddc_set_state (a, ba) == DP_OK);
  free (ba);
  free (bb);
  dp_ddc_destroy (a);
  dp_ddc_destroy (b);
  return 0;
}

/* compensate = 0 adds nothing: a DDC built without the compensator is its
 * own stages composed by hand -- an LO at norm_freq, the carrier mix, then
 * dp_RateConverter_create (rate, 0) -- to the byte, in one build.  The mix
 * is spelled the way ddc_core.c is compiled (ddc_extra.cmake: contraction
 * off), each product rounded before the sum, so the oracle shares no code
 * with the DDC's own loop.  The pre-change output was also checked once
 * against main 28d28fc0f by cmp, DDC(-0.1, 1/64) over 65536 samples:
 * identical.  Sabotage: the DDC asking for the compensator whatever
 * compensate says (red on both CIC plans; rate 0.25 is halfbands only,
 * where there is no droop to compensate). */
static float _Complex mix_uncontracted (float _Complex a, float _Complex b)
{
  volatile float rr = crealf (a) * crealf (b), ii = cimagf (a) * cimagf (b);
  volatile float ri = crealf (a) * cimagf (b), ir = cimagf (a) * crealf (b);
  float          p[2] = { rr - ii, ri + ir };
  float _Complex z;
  memcpy (&z, p, sizeof z);
  return z;
}

static int
test_compensate_off_is_its_stages (void)
{
  const size_t    n    = 65536;
  const double    fs[] = { -0.1, 0.23, 0.31 };
  const double    rs[] = { 1.0 / 64, 0.25, 0.1 };
  float _Complex *x    = malloc (n * sizeof *x);
  float _Complex *m    = malloc (n * sizeof *m);
  float _Complex *y    = malloc (n * sizeof *y);
  float _Complex *z    = malloc (n * sizeof *z);
  DP_REQUIRE (x && m && y && z);
  uint32_t st = 12345u;
  for (size_t i = 0; i < n; i++)
    {
      float a = (float)dp_uni (&st) - 0.5f;
      float b = (float)dp_uni (&st) - 0.5f;
      x[i]    = a + I * b;
    }
  for (int c = 0; c < 3; c++)
    {
      dp_ddc_state_t           *d  = dp_ddc_create (fs[c], rs[c], 0);
      dp_lo_state_t            *lo = dp_lo_create (fs[c]);
      dp_RateConverter_state_t *rc = dp_RateConverter_create (rs[c], 0);
      DP_REQUIRE (d && lo && rc);
      size_t got = dp_ddc_execute (d, x, n, y, n);
      dp_lo_steps (lo, n, m, n);
      for (size_t i = 0; i < n; i++)
        m[i] = mix_uncontracted (x[i], m[i]);
      size_t want = dp_RateConverter_execute (rc, m, n, z, n);
      DP_CHECK_MSG (got == want && memcmp (y, z, got * sizeof *y) == 0,
                    "compensate 0 is the LO, the mix and RateConverter "
                    "(rate, 0), to the byte");
      dp_ddc_destroy (d);
      dp_lo_destroy (lo);
      dp_RateConverter_destroy (rc);
    }
  free (x);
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
  float _Complex       *x       = malloc (L * sizeof *x);
  float _Complex       *ref     = malloc (L * sizeof *ref);
  float _Complex       *out     = malloc (L * sizeof *out);
  DP_REQUIRE (x && ref && out);
  for (size_t i = 0; i < L; i++)
    x[i] = (float)cos (0.6 * (double)i) + I * (float)sin (0.6 * (double)i);
  for (size_t b = 0; b < sizeof block / sizeof *block; b++)
    {
      size_t         n_ref    = 0;
      unsigned char *ref_blob = NULL;
      for (size_t d = 0; d < sizeof decim / sizeof *decim; d++)
        {
          dp_ddc_state_t *s = dp_ddc_create_matched (
              0.1, 0.25, DP_RC_PULSE_RRC, 0.35, 8, 2.0, 1024);
          DP_REQUIRE (s != NULL);
          DP_REQUIRE (dp_RateConverter_enable_agc (s->rc, 0.01, 0.01)
                      == DP_OK);
          dp_tlm_t *t = NULL;
          if (decim[d])
            {
              t = dp_tlm_create (1 << 16);
              DP_REQUIRE (t != NULL);
              DP_REQUIRE (dp_ddc_set_telemetry (s, t, "agc", decim[d])
                          == DP_OK);
            }
          size_t n = 0;
          for (size_t i = 0; i < L; i += block[b])
            n += dp_ddc_execute (s, x + i, L - i < block[b] ? L - i : block[b],
                                 out + n, L - n);
          const size_t   bytes = dp_ddc_state_bytes (s);
          unsigned char *blob  = calloc (1, bytes);
          DP_REQUIRE (blob != NULL);
          dp_ddc_get_state (s, blob);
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
              dp_ddc_execute (s, x, 1, out, L);
              dp_ddc_get_state (s, blob);
              DP_CHECK (memcmp (blob, ref_blob, bytes) != 0);
              free (blob);
            }
          dp_ddc_destroy (s);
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
 * Byte for byte, on each kind of plan: halfbands, a Resampler, a compensated
 * CIC, and the matched cascade, and at and above rate 1.  The control forgets
 * its past at each call, which is what a DDC that dropped its state would do,
 * and has to fail.  Every call gets exactly the room dp_ddc_execute_max_out()
 * asks for, and the whole call's count is held to the rate, so a call that
 * stops early is seen: rate 4 owes 80,044 samples in one call. */
typedef struct
{
  double rate;
  int    compensate, matched;
} ci_cfg_t;

static void *
ci_create (void *arg)
{
  const ci_cfg_t *c = arg;
  return c->matched ? dp_ddc_create_matched (-0.1, c->rate, DP_RC_PULSE_RRC,
                                             0.35, 8, 2.0, 1024)
                    : dp_ddc_create (-0.1, c->rate, c->compensate);
}

static void
ci_destroy (void *d)
{
  dp_ddc_destroy (d);
}

static size_t
ci_process (void *d, const void *in, size_t n, void *out, size_t cap)
{
  const size_t room = dp_ddc_execute_max_out (d, n);
  return dp_ddc_execute (d, in, n, out, room < cap ? room : cap);
}

static size_t
ci_process_forgets (void *d, const void *in, size_t n, void *out, size_t cap)
{
  dp_ddc_reset (d);
  return ci_process (d, in, n, out, cap);
}

static int
test_output_does_not_depend_on_the_cut (void)
{
  enum
  {
    N   = 20011,
    CAP = 4 * N + 64
  };
  static ci_cfg_t cs[]
      = { { 0.25, 0, 0 },  { 0.37, 0, 0 },  { 1.0 / 64, 1, 0 }, { 0.25, 0, 1 },
          { 1.0, 0, 0 },   { 1.711, 0, 0 }, { 4.0, 0, 0 },      { 1.0, 0, 1 },
          { 1.711, 0, 1 }, { 4.0, 0, 1 } };
  static float _Complex y[CAP];
  float _Complex *x = malloc (N * sizeof *x);
  DP_REQUIRE (x);
  uint32_t st = 1;
  for (size_t i = 0; i < N; i++)
    {
      const float re = (float)(dp_uni (&st) - 0.5);
      const float im = (float)(dp_uni (&st) - 0.5);
      x[i]           = CMPLXF (re, im);
    }
  for (size_t c = 0; c < sizeof cs / sizeof *cs; c++)
    {
      dp_ddc_state_t *d = ci_create (&cs[c]);
      DP_REQUIRE (d);
      DP_CHECK (dp_ddc_execute_max_out (d, 0) == 0);
      const size_t whole = ci_process (d, x, N, y, CAP);
      DP_CHECK (fabs ((double)whole - cs[c].rate * N) <= 2.0);
      dp_ddc_destroy (d);

      dp_ci_spec_t spec = {
        .name     = "ddc",
        .create   = ci_create,
        .destroy  = ci_destroy,
        .process  = ci_process,
        .arg      = &cs[c],
        .in_size  = sizeof *x,
        .out_size = sizeof *x,
        .out_cap  = CAP,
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

/* Rate 2 and a control of 2: four outputs an input, and the
 * room the size call asks for holds them all. Two blocks, so that the second
 * is asked for in midstream (#2660).
 *
 * Sabotage: leave the control out of dp_ddc_execute_ctrl_max_out() -> red. */
static int
test_a_steered_block_comes_out_whole (void)
{
  enum
  {
    N = 1000
  };
  dp_ddc_state_t *s = dp_ddc_create (0.1, 2.0, 0);
  DP_REQUIRE (s != NULL);
  float _Complex *x = calloc (N, sizeof *x);
  DP_REQUIRE (x != NULL);
  for (int k = 0; k < 2; k++)
    {
      const size_t    room = dp_ddc_execute_ctrl_max_out (s, N, 2.0);
      float _Complex *out  = malloc ((room + 1) * sizeof *out);
      DP_REQUIRE (out != NULL);
      const size_t wrote = dp_ddc_execute_ctrl (s, x, N, 2.0, 0.0, out, room);
      DP_CHECK (wrote + 1 >= 4 * N && wrote <= 4 * N + 1);
      free (out);
    }
  free (x);
  dp_ddc_destroy (s);
  return 0;
}

static size_t
consumed_ctrl (dp_ddc_state_t *s, const float _Complex *in, size_t n,
               float _Complex *out, size_t max_out)
{
  return dp_ddc_execute_ctrl (s, in, n, 0.0, 0.0, out, max_out);
}
/* `_consumed()` against room and memory. Sabotage: leave out either
   `s->consumed = 0`, or do not take the cascade's answer. */
#define CONSUMED_CREATE(rate) dp_ddc_create (0.1, rate, 0)
#define CONSUMED_FORGET(s) ((s)->rc->buf_cap = 0)
DP_CONSUMED_TEST (test_consumed_says_what_was_lost, dp_ddc, float _Complex,
                  CONSUMED_CREATE, dp_ddc_execute, consumed_ctrl,
                  CONSUMED_FORGET, 2, 0.0625, 2.0, 0.3, 0.05, 0.5)

static dp_ddc_state_t *
twin_create (double rate, int matched)
{
  if (matched)
    return dp_ddc_create_matched (0.1, rate, DP_RC_PULSE_RRC, 0.35, 8, 4.0,
                                  256);
  return dp_ddc_create (0.1, rate, 0);
}
static size_t
twin_ctrl (dp_ddc_state_t *s, const float _Complex *in, size_t n, double ctrl,
           float _Complex *out, size_t max_out)
{
  return dp_ddc_execute_ctrl (s, in, n, ctrl, 0.0, out, max_out);
}
/* `_consumed()` against a twin. Sabotage, in RateConverter_core.c: 0 for
   `owes`, or 1 for `fits`. */
DP_CONSUMED_TWIN_TEST (test_consumed_against_a_twin, dp_ddc, float _Complex,
                       twin_create, dp_ddc_execute, twin_ctrl,
                       dp_ddc_execute_max_out, dp_ddc_execute_ctrl_max_out,
                       0.0625, 1.4, 0.02, 2.7)

/* `_consumed()` after any mix of calls. Sabotage: dp__resamp_owes() answers 0;
   a push does not set the count; a push without room sets 1. */
static void *
mix_create (double rate, int matched)
{
  if (matched)
    return dp_ddc_create_matched (0.1, rate, DP_RC_PULSE_RRC, 0.35, 8, 4.0,
                                  256);
  return dp_ddc_create (0.1, rate, 0);
}
static size_t
mix_call (void *s, int kind, const void *in, size_t n, double c,
          float _Complex *y, size_t room)
{
  const float _Complex *x = in;
  float _Complex dy[16], tap[2];
  uint32_t arm[16];
  double   cu[16];
  int      m[2];
  (void)dy, (void)tap, (void)arm, (void)cu, (void)m;
  switch (kind)
    {
    case 0:
      return dp_ddc_execute (s, x, n, y, room);
    case 1:
      return dp_ddc_execute_ctrl (s, x, n, c, 0.0, y, room);
    case 2:
      return dp_ddc_execute_ctrl_push (s, *x, c, 0.0, y, room);
    case 3:
      return dp_ddc_execute_ctrl_push_tap (s, *x, c, 0.0, y, room, tap, m);
    case 4:
      return dp_ddc_execute_ctrl_push_tap2 (s, *x, c, 0.0, y, room, tap, m,
                                            tap + 1, m + 1);
    default:
      return dp_ddc_execute_ctrl_push_pair (s, *x, c, 0.0, y, dy, arm, cu,
                                            room, tap, m, tap + 1, m + 1);
    }
}
static size_t
mix_room (void *s, int kind, size_t n, double c)
{
  if (kind == 0)
    return dp_ddc_execute_max_out (s, n);
  if (kind == 1)
    return dp_ddc_execute_ctrl_max_out (s, n, c);
  return dp_ddc_execute_ctrl_push_max_out (s, c);
}
static void
mix_destroy (void *s)
{
  dp_ddc_destroy (s);
}
static size_t
mix_consumed (const void *s)
{
  return dp_ddc_consumed (s);
}
static void
mix_reset (void *s)
{
  dp_ddc_reset (s);
}
static size_t
mix_state_bytes (const void *s)
{
  return dp_ddc_state_bytes (s);
}
static void
mix_get_state (const void *s, void *blob)
{
  dp_ddc_get_state (s, blob);
}
static int
mix_set_state (void *s, const void *blob)
{
  return dp_ddc_set_state (s, blob);
}
static void
test_consumed_after_any_call (void)
{
  static const dp_consumed_ops_t ops = { "dp_ddc",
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
                                         0,
                                         0.0625,
                                         1.4,
                                         0.02,
                                         2.7 };
  dp_consumed_mix_test (&ops);
}

DP_PUSH_UNTIL_TEST (ddc, float _Complex)

/* dp__ddc_push_until() against single pushes (#4302), on plans of every shape,
 * plain and matched, with the AGC and without. The plan of one stage is the
 * one that asks nothing beforehand.
 *
 * Sabotage: the one-stage path running on past the output, the phase not
 * written back, or the block path asking for one input more -> red. */
static int
test_push_until_an_output (void)
{
  enum
  {
    N = 20000
  };
  static const double rates[] = { 0.9, 0.5, 0.26, 0.11, 0.05, 0.03, 0.008 };
  float _Complex     *x       = malloc (N * sizeof *x);
  DP_REQUIRE (x != NULL);
  uint32_t rng = 4302u;
  long_call_fill ((float *)x, sizeof *x / sizeof (float) * N, &rng);
  for (size_t r = 0; r < sizeof rates / sizeof *rates; r++)
    for (int matched = 0; matched < 2; matched++)
      for (int agc = 0; agc <= matched; agc++) /* it needs a pulse */
        {
          dp_ddc_state_t *s[2];
          for (int i = 0; i < 2; i++)
            {
              s[i] = matched ? dp_ddc_create_matched (0.07, rates[r],
                                                      DP_RC_PULSE_IANDD, 0.35,
                                                      8, 2.0, 64)
                             : dp_ddc_create (0.07, rates[r], 0);
              DP_REQUIRE (s[i] != NULL);
              if (agc)
                DP_CHECK (dp_RateConverter_enable_agc (s[i]->rc, 1e-2, 0.1)
                          == DP_OK);
            }
          const dp_RateConverter_state_t *rc = s[0]->rc;
          if (rc->stage_types[rc->n_stages - 1] != DP_RC_STAGE_RESAMP)
            {
              dp_ddc_destroy (s[0]); /* nothing to steer: not its caller */
              dp_ddc_destroy (s[1]);
              continue;
            }
          char what[64];
          snprintf (what, sizeof what, "rate %g, matched %d, AGC %d", rates[r],
                    matched, agc);
          DP_CHECK_MSG (
              ddc_push_until_test (s[0], s[1], x, N, 7u + (uint32_t)r), what);
        }
  free (x);
  return 0;
}

int
main (void)
{
  dp_ddc_state_t *obj = dp_ddc_create (0.0, 0.25, 0);
  DP_CHECK (obj != NULL);
  if (!obj)
    return 1;
  dp_ddc_reset (obj);
  dp_ddc_destroy (obj);

  test_state_roundtrip ();
  DP_CHECK (test_telemetry_changes_nothing () == 0);
  test_flavors_and_invalid_params ();
  test_consumed_says_what_was_lost ();
  test_consumed_against_a_twin ();
  test_consumed_after_any_call ();
  test_freq_port_is_the_lo_axis ();
  test_push_equals_block ();
  test_matched_recovers_symbols ();
  test_carrier_loop_pulls_in ();
  test_clipped_forwards ();
  test_matched_state_roundtrip ();
  test_huge_block_refused ();
  DP_CHECK (test_group_delay_places_a_pulse () == 0);
  DP_CHECK (test_compensate_flattens_the_channel () == 0);
  DP_CHECK (test_compensate_is_a_reject_key () == 0);
  DP_CHECK (test_pair_is_the_converters_pair () == 0);
  DP_CHECK (test_compensate_off_is_its_stages () == 0);
  DP_CHECK (test_output_does_not_depend_on_the_cut () == 0);
  DP_CHECK (test_a_steered_block_comes_out_whole () == 0);
  DP_CHECK (test_push_until_an_output () == 0);

  DP_TEST_END ("test_ddc_core");
}
