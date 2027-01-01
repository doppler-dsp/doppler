/*
 * test_resamp_core.c — C-level unit tests for the polyphase resampler.
 *
 * Tests cover:
 *   §1  Lifecycle and properties (create, rate, num_phases, num_taps)
 *   §2  set_rate and reset read back (literals only — see §15, §16)
 *   §3  R == 1 is a one-arm all-pass: flat |H|, constant group delay --
 *       and the delay is dp_resamp_get_delay(), on both entry points
 *   §4  A resampled pure tone is still a pure tone, 10 rates × both paths
 *   §5  Output counts for 2× decimation, 2× interpolation, unity ctrl
 *   §6  Serializable state round-trip, decimating / interpolating / fractional
 *   §7  dp_resamp_interp_fill == dp_resamp_execute, and block-boundary
 * invariance §8  execute_ctrl_push == execute_ctrl, incl. unity's neighbours
 *   §9  A single-phase bank selects arm 0; phase_inc survives rate 1.0
 *   §10 The ctrl accumulator names the arm the NEXT output reads
 *   §11 One wrap of `mu` buys one INPUT interval, not one output period
 *   §12 `mu` is steady at an exact rate, slewing at a rate error
 *   §13 dp_resamp_dc_gain is the bank's own gain, computed, on both paths
 *   §14 dp_resamp_destroy(NULL) is a no-op; create_custom rejects;
 *       every rate entry point refuses a non-finite or non-positive rate
 *   §14b a num_phases that is not a power of two, or above 2^32, is
 *       refused, and so is a bank whose size wraps
 *   §14c a set_rate that crosses 1 equals a fresh create at the new rate
 *   §15 set_rate preserves the accumulator and the delay line
 *   §16 reset zeroes every accumulator and every delay buffer
 *   §17 The bank's advertised 60 dB stopband and 0.4/0.6 cutoffs
 *   §17b The same bank anti-imaging: the artifact floor for R >= 1
 *   §18 execute_ctrl rides the interpolator at EVERY rate
 *   §20 interp_inputs_needed is exact at every rate, not just integer ones
 *   §21 The built-in bank is sized and shaped by the public Kaiser rules
 *   §22 Every default resampler reads one bank, computed once; a custom
 *       bank stays the state's own
 *   §23 Decimating, every output is the sum the bank and an integer phase
 *       model say it is, within its rounding bound: the 19-tap vector loop
 *       and the loop every other tap count runs. A state saved by either
 *       with its delay line running resumes in both
 *   §24 Steered, every output's arm, input and phase word are what an integer
 *       model of the documented step gives, at steady and at moving rates
 *   §25 The actual rate is the one execute() counts by, over 2^20 inputs
 *   §26 dp_resamp_execute_max_out() is the room a block needs, after any
 *       blocks before it, up to lengths past 2^32
 *   §27 Interpolating, a long call and a long fill leave the outputs, the
 *       counts and the state that short ones do, whatever the filter length
 *
 * Sections numbered §10 onward were added by the validation campaign, which
 * enumerated resamp_core.h's prose claims and asked of each whether anything
 * ran it. Three public entry points had ZERO mentions in this file
 * (dp_resamp_get_ctrl_acc, dp_resamp_dc_gain, dp_resamp_destroy(NULL)) and two
 * more were pinned only at their literals — the comment claimed more than the
 * assertion did, which is prose wearing a test's clothes. Each new section was
 * proven by sabotage before being trusted.
 *
 * §10-§12 measure the control accumulator against an EXTERNAL truth, never
 * against the other entry point. That is deliberate: §8 is a consistency test,
 * structurally blind to any defect both paths share, and it passed throughout
 * the period the ctrl accumulator was running the decimator's recurrence on
 * the interpolator's structure.
 */

#include "doppler/dp_complex.h"
#include "doppler/nco/nco_core.h"
#include "doppler/resamp/resamp_impl.h"
#include "doppler/resamp/resamp_private.h"
#include "doppler/resample/resample_core.h"
#include "dp_chunk_inv.h"
#include "dp_consumed_test.h"
#include "dp_long_call_test.h"
#include "dp_rng_test.h"
#include "dp_test.h"
#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The plain resampler as a chunk-invariance subject (dp_chunk_inv.h). */
static void *
ci_create (void *arg)
{
  return dp_resamp_create (*(const double *)arg);
}

static void
ci_destroy (void *o)
{
  dp_resamp_destroy (o);
}

static size_t
ci_execute (void *o, const void *in, size_t n, void *out, size_t out_cap)
{
  return dp_resamp_execute (o, in, n, out, out_cap);
}

/* File-scope so the §10+ section functions can CHECK for themselves rather
   than funnelling a bool back through main(). */

/* ── The two resampling gates ────────────────────────────────────────────
 *
 * They are BOTH needed, and mutation testing shows why: their sensitivities
 * are disjoint.
 *
 *   tone purity      catches the ACCUMULATOR.  Blind to any fixed LTI
 *                    response -- a constant delay, a ripple, a whole filter.
 *   R == 1 all-pass  catches the boundary, the bank origin and the arm
 *                    family.  Blind to the accumulator, because at unity
 *                    1/R == R and the interpolator's and decimator's
 *                    recurrences are the same one.
 *
 * That second blindness is not a curiosity, it is the history: running the
 * decimator's accumulator on the interpolator's structure cost 55-60 dB at
 * every non-unity rate and every unity-rate test in the suite still passed.
 * Never accept a unity-rate result as evidence about the accumulator.
 */

enum
{
  GATE_N    = 2048, /* inputs per probe */
  GATE_SKIP = 64    /* filter transient discarded before projecting */
};

/* Run `rate` over a tone, through either entry point, into `y`. */
static size_t
gate_run (double rate, double f0, int use_ctrl, float _Complex *y, size_t cap)
{
  dp_resamp_state_t *r = dp_resamp_create (rate);
  if (!r)
    return 0;
  size_t t = 0;
  for (size_t i = 0; i < (size_t)GATE_N; i++)
    {
      double ph        = 2.0 * M_PI * f0 * (double)i;
      float _Complex x = CMPLXF ((float)cos (ph), (float)sin (ph));
      float _Complex b[32];
      size_t g;
      if (use_ctrl)
        g = dp_resamp_execute_ctrl_push (r, x, 0.0, b, 32);
      else
        g = dp_resamp_execute (r, &x, 1, b, 32);
      for (size_t j = 0; j < g && t < cap; j++)
        y[t++] = b[j];
    }
  dp_resamp_destroy (r);
  return t;
}

/* Least-squares projection onto the tone the output must be. */
/* `m0` is the ABSOLUTE output index of y[0].  It must be carried, not
 * assumed zero: the discarded transient would otherwise appear as an extra
 * GATE_SKIP samples of delay in any phase comparison across frequency. */
static double _Complex gate_project (const float _Complex *y, size_t n,
                                     double f_out, size_t m0)
{
  double _Complex num = 0.0, den = 0.0;
  for (size_t m = 0; m < n; m++)
    {
      double _Complex ref = cexp (I * 2.0 * M_PI * f_out * (double)(m0 + m));
      num += (double _Complex)y[m] * conj (ref);
      den += ref * conj (ref);
    }
  return num / den;
}

/* A resampled pure tone must still be a pure tone.  Residual, in dB.
 * Needs no timing convention, so it cannot beg the question a comparison
 * against a reference implementation would. */
static double
gate_tone_evm_db (double rate, int use_ctrl)
{
  static float _Complex y[8 * GATE_N];
  const double f0 = 0.05;
  size_t       t  = gate_run (rate, f0, use_ctrl, y, sizeof y / sizeof y[0]);
  if (t <= (size_t)GATE_SKIP + 64)
    return 0.0; /* nothing produced: caller's count check will catch it */
  double _Complex a
      = gate_project (y + GATE_SKIP, t - GATE_SKIP, f0 / rate, GATE_SKIP);
  double err = 0.0, sig = 0.0;
  for (size_t m = GATE_SKIP; m < t; m++)
    {
      double _Complex ref
          = a * cexp (I * 2.0 * M_PI * (f0 / rate) * (double)m);
      double _Complex e = (double _Complex)y[m] - ref;
      err += creal (e * conj (e));
      sig += creal (ref * conj (ref));
    }
  return 10.0 * log10 (err / sig);
}

/* Serializable-state round-trip: split a stream at `cut`, hand the resampler's
 * state to a fresh instance (same rate), and resume — the concatenated output
 * must equal an uninterrupted run bit-for-bit.  Returns 1 on success. */
static int
rt_resamp (double rate)
{
  enum
  {
    L   = 400,
    CAP = 1024
  };
  const size_t cut = 157; /* odd → mid-fractional-phase split */
  float _Complex in[L], outA[CAP], outB[CAP];
  for (size_t i = 0; i < (size_t)L; i++)
    {
      double ph = 2.0 * M_PI * 0.031 * (double)i;
      in[i]     = CMPLXF ((float)cos (ph), (float)sin (ph));
    }

  dp_resamp_state_t *ra = dp_resamp_create (rate);
  size_t             nA = dp_resamp_execute (ra, in, L, outA, CAP);
  dp_resamp_destroy (ra);

  dp_resamp_state_t *r1   = dp_resamp_create (rate);
  size_t             nB   = dp_resamp_execute (r1, in, cut, outB, CAP);
  size_t             sb   = dp_resamp_state_bytes (r1);
  void              *blob = malloc (sb);
  dp_resamp_get_state (r1, blob);
  dp_resamp_destroy (r1);

  dp_resamp_state_t *r2 = dp_resamp_create (rate);
  int                ok = (dp_resamp_set_state (r2, blob) == DP_OK);
  /* standard envelope: a magic-clobbered blob is rejected, r2 untouched */
  ((char *)blob)[0] ^= (char)0xFF;
  ok = ok && (dp_resamp_set_state (r2, blob) == DP_ERR_INVALID);
  ((char *)blob)[0] ^= (char)0xFF;
  nB += dp_resamp_execute (r2, in + cut, L - cut, outB + nB, CAP - nB);
  dp_resamp_destroy (r2);
  free (blob);

  ok = ok && (nA == nB);
  for (size_t i = 0; i < nA && i < nB; i++)
    if (crealf (outA[i]) != crealf (outB[i])
        || cimagf (outA[i]) != cimagf (outB[i]))
      ok = 0;
  return ok;
}

/* A blob with only its delay-line head forged keeps the envelope's size, so
 * the size check passes it. The next output reads num_taps samples from
 * delay_buf[head], past the line for any head at delay_cap or beyond
 * (doppler#2111). Each forged head is refused by the SAME instance, which
 * then gives the same blob and resumes the stream bit-for-bit; the last head
 * inside the line is taken. Returns 1 on success. */
static int
forged_head_refused (double rate)
{
  enum
  {
    L   = 400,
    CAP = 1024
  };
  const size_t cut = 157;
  float _Complex in[L], outA[CAP], outB[CAP];
  for (size_t i = 0; i < (size_t)L; i++)
    {
      double ph = 2.0 * M_PI * 0.031 * (double)i;
      in[i]     = CMPLXF ((float)cos (ph), (float)sin (ph));
    }

  dp_resamp_state_t *ra = dp_resamp_create (rate);
  size_t             nA = dp_resamp_execute (ra, in, L, outA, CAP);
  dp_resamp_destroy (ra);

  dp_resamp_state_t *r  = dp_resamp_create (rate);
  size_t             nB = dp_resamp_execute (r, in, cut, outB, CAP);
  const size_t       sb = dp_resamp_state_bytes (r);
  /* The payload opens with the u32 phase; the head follows it. */
  const size_t   off    = sizeof (dp_state_hdr_t) + sizeof (uint32_t);
  unsigned char *before = malloc (sb), *bad = malloc (sb), *now = malloc (sb);
  if (!before || !bad || !now)
    {
      dp_resamp_destroy (r);
      free (before);
      free (bad);
      free (now);
      return 0;
    }
  int ok = 1;
  dp_resamp_get_state (r, before);

  const size_t forged[] = { r->delay_cap, 2 * r->delay_cap, SIZE_MAX };
  for (size_t k = 0; k < sizeof forged / sizeof *forged; k++)
    {
      memcpy (bad, before, sb);
      memcpy (bad + off, &forged[k], sizeof (size_t));
      const int rc = dp_resamp_set_state (r, bad);
      dp_resamp_get_state (r, now);
      if (rc != DP_ERR_INVALID || memcmp (now, before, sb) != 0)
        {
          DP_TEST_ERR ("  rate %.2f: forged head %zu taken\n", rate,
                       forged[k]);
          ok = 0;
        }
    }

  /* The edge inside the line: the last head a live instance can hold. */
  {
    dp_resamp_state_t *e    = dp_resamp_create (rate);
    const size_t       last = e->delay_cap - 1;
    memcpy (bad, before, sb);
    memcpy (bad + off, &last, sizeof (size_t));
    ok = ok && dp_resamp_set_state (e, bad) == DP_OK && e->delay_head == last;
    dp_resamp_destroy (e);
  }

  /* The refusing instance tracks on as if nothing had been offered. */
  nB += dp_resamp_execute (r, in + cut, L - cut, outB + nB, CAP - nB);
  ok = ok && nA == nB;
  for (size_t i = 0; ok && i < nA; i++)
    if (crealf (outA[i]) != crealf (outB[i])
        || cimagf (outA[i]) != cimagf (outB[i]))
      ok = 0;

  dp_resamp_destroy (r);
  free (before);
  free (bad);
  free (now);
  return ok;
}

/* dp_resamp_interp_fill must reproduce the interpolation branch of
 * dp_resamp_execute() bit-for-bit (both call the same per-output kernel), and
 * a single fill of M outputs must equal M single-output fills fed on demand
 * (block-boundary invariance) — the two properties the polyphase pulse shaper
 * relies on for step()==steps(). Uses an integer-rate custom bank so the
 * overflow count (inputs_needed) is exact. Returns 1 on success. */
static int
eq_interp_fill (size_t nphases, size_t ntaps)
{
  enum
  {
    BIG = 512,
    M   = 300
  };
  float *bank = malloc (nphases * ntaps * sizeof (float));
  for (size_t p = 0; p < nphases; p++)
    for (size_t t = 0; t < ntaps; t++)
      bank[p * ntaps + t]
          = (float)sin (0.3 * (double)(p + 1) * (double)(t + 1));
  float _Complex in[BIG], out_ref[M], out_a[M], out_b[M];
  for (size_t i = 0; i < (size_t)BIG; i++)
    {
      double ph = 2.0 * M_PI * 0.017 * (double)i;
      in[i]     = CMPLXF ((float)cos (ph), (float)sin (ph));
    }

  /* Reference: interpolation branch of dp_resamp_execute with ample input. */
  dp_resamp_state_t *rr
      = dp_resamp_create_custom (nphases, ntaps, bank, (double)nphases);
  size_t nref = dp_resamp_execute (rr, in, BIG, out_ref, M);
  dp_resamp_destroy (rr);
  int ok = (nref == (size_t)M);

  /* A: one fill of M outputs. Consumes exactly inputs_needed. */
  dp_resamp_state_t *ra
      = dp_resamp_create_custom (nphases, ntaps, bank, (double)nphases);
  size_t need = dp_resamp_interp_inputs_needed (ra, M);
  size_t ca   = dp_resamp_interp_fill (ra, in, out_a, M);
  dp_resamp_destroy (ra);
  ok = ok && (ca == need);
  for (size_t i = 0; i < (size_t)M; i++)
    ok = ok && crealf (out_a[i]) == crealf (out_ref[i])
         && cimagf (out_a[i]) == cimagf (out_ref[i]);

  /* B: M single-output fills, fed on demand (the synth's step() model). */
  dp_resamp_state_t *rb
      = dp_resamp_create_custom (nphases, ntaps, bank, (double)nphases);
  size_t xi = 0;
  for (size_t i = 0; i < (size_t)M; i++)
    xi += dp_resamp_interp_fill (rb, in + xi, out_b + i, 1);
  dp_resamp_destroy (rb);
  ok = ok && (xi == need);
  for (size_t i = 0; i < (size_t)M; i++)
    ok = ok && crealf (out_b[i]) == crealf (out_ref[i])
         && cimagf (out_b[i]) == cimagf (out_ref[i]);

  free (bank);
  return ok;
}

/* A composite rate a HAIR above unity must still consume its input.
 *
 * `1/delta` just below 1.0 rounds its fractional part up to a full period,
 * and a bare cast of 2^32 to uint32_t is undefined (C99 6.3.1.4) — on x86 it
 * yields 0, which reads as "no fraction", while `floor(1/delta)` is 0 and so
 * says "no whole interval" either. ctrl_debt came out 0, no input was ever
 * loaded, and the call emitted max_out copies of one sample off an unchanged
 * delay line. The rounded-up fraction IS one more whole interval and is
 * carried now.
 *
 * The window is `delta` in (1.0, 1.0 + ~1.16e-10], which sounds unreachable
 * and is not: a Doppler ramp through zero sweeps a receiver's composite rate
 * straight across it. It cost async_dsss_receiver_415_demo its lock at the
 * time of closest approach — tracking cleanly to within tens of Hz, then
 * -350 Hz and lock_metric -0.109 the moment the offset crossed zero.
 *
 * Asserted on the OUTPUT COUNT and on variation, not on sample values: at
 * `delta ~ 1` one output per input is the whole contract, and a stalled load
 * shows up as both a count blow-out and a constant. Returns 1 when ok. */
static int
ctrl_near_unity_consumes_input (void)
{
  enum
  {
    L   = 512,
    CAP = 8192
  };
  /* Straddle the window: inside it, at its edges, and well outside on both
     sides. The negative side is the control — it never had the defect, so a
     fix that broke it would show here. */
  static const double dev[] = { 0.0,     2.3e-16, 1.0e-12, 1.0e-11,  5.0e-11,
                                1.0e-10, 1.0e-9,  1.0e-6,  -1.0e-10, -1.0e-6 };

  float _Complex in[L], out[CAP];
  double ctrl[L];
  for (size_t i = 0; i < (size_t)L; i++)
    {
      double ph = 2.0 * M_PI * 0.037 * (double)i;
      in[i]     = CMPLXF ((float)cos (ph), (float)sin (ph));
    }

  int ok = 1;
  for (size_t k = 0; k < sizeof dev / sizeof dev[0]; k++)
    {
      for (size_t i = 0; i < (size_t)L; i++)
        ctrl[i] = dev[k];

      dp_resamp_state_t *r = dp_resamp_create (1.0);
      if (!r)
        return 0;
      size_t n = dp_resamp_execute_ctrl (r, in, ctrl, L, out, CAP);
      dp_resamp_destroy (r);

      /* One output per input, give or take the boundary sample. A stall
         runs to CAP. */
      if (n < (size_t)L - 2 || n > (size_t)L + 2)
        {
          DP_TEST_ERR ("  ctrl dev %+.3e: %zu outputs from %d inputs "
                       "(expected ~%d)\n",
                       dev[k], n, L, L);
          ok = 0;
          continue;
        }
      /* And it must be a signal, not one sample repeated. */
      size_t repeats = 0;
      for (size_t i = 1; i < n; i++)
        if (crealf (out[i]) == crealf (out[i - 1])
            && cimagf (out[i]) == cimagf (out[i - 1]))
          repeats++;
      if (repeats > n / 8)
        {
          DP_TEST_ERR ("  ctrl dev %+.3e: %zu/%zu outputs repeat\n", dev[k],
                       repeats, n);
          ok = 0;
        }
    }
  return ok;
}

/* Two forms of the same interpolation agree to a few float ULPs, not to the
 * bit.  Each call site inlines its own copy of the polyphase dot product,
 * and under -ffast-math a compiler is free to sum each copy in a different
 * order: GCC 15 on aarch64 does, and the forms then differ by 1-2 ULPs at
 * unit amplitude (doppler#2697).  A last-bit difference is not a defect
 * (owner ruling, #1561); what these checks exist to catch is a TIMING
 * defect -- a load one sample early or late, a lost or doubled tick --
 * and that moves a unit-amplitude tone at 0.023 cycles/sample by ~0.14,
 * five orders above this bound. */
#define RESAMP_FORMS_ULPS 8.0f

static int
cf32_forms_agree (float _Complex a, float _Complex b)
{
  float tol = RESAMP_FORMS_ULPS * FLT_EPSILON
              * fmaxf (1.0f, fmaxf (cabsf (a), cabsf (b)));
  return fabsf (crealf (a) - crealf (b)) <= tol
         && fabsf (cimagf (a) - cimagf (b)) <= tol;
}

/* dp_resamp_execute_ctrl_push (one input at a time) must reproduce the block
 * dp_resamp_execute_ctrl on the same (in, ctrl[]): the same outputs at the
 * same ticks, each within RESAMP_FORMS_ULPS -- the property a closed timing
 * loop relies on to steer the strobe per output. Returns 1 ok.
 */
static int
eq_ctrl_push (double rate)
{
  enum
  {
    L   = 400,
    CAP = 1024
  };
  float _Complex in[L], out_ref[CAP], out_push[CAP];
  double ctrl[L];
  for (size_t i = 0; i < (size_t)L; i++)
    {
      double ph = 2.0 * M_PI * 0.023 * (double)i;
      in[i]     = CMPLXF ((float)cos (ph), (float)sin (ph));
      /* a slowly-varying rate deviation, both signs */
      ctrl[i] = 0.01 * sin (0.05 * (double)i);
    }

  dp_resamp_state_t *rb = dp_resamp_create (rate);
  size_t nref = dp_resamp_execute_ctrl (rb, in, ctrl, L, out_ref, CAP);
  dp_resamp_destroy (rb);

  dp_resamp_state_t *rp = dp_resamp_create (rate);
  size_t             np = 0;
  for (size_t i = 0; i < (size_t)L && np < CAP; i++)
    np += dp_resamp_execute_ctrl_push (rp, in[i], ctrl[i], out_push + np,
                                       CAP - np);
  dp_resamp_destroy (rp);

  int ok = (np == nref);
  for (size_t i = 0; i < nref && i < np; i++)
    if (!cf32_forms_agree (out_ref[i], out_push[i]))
      ok = 0;
  return ok;
}

/* The paired output (docs/design/ratesync-timing.md §9.1, §9.6 step 3):
 * a second bank read beside the first at the arm the phase word selects.
 * One stimulus for every pin: a tone, steered by a slow rate deviation of
 * both signs, on the built-in bank. */
enum
{
  PAIR_L   = 400,
  PAIR_CAP = 1024
};

static void
pair_stimulus (float _Complex *in, double *ctrl)
{
  for (size_t i = 0; i < (size_t)PAIR_L; i++)
    {
      const double ph = 2.0 * M_PI * 0.023 * (double)i;
      in[i]           = CMPLXF ((float)cos (ph), (float)sin (ph));
      ctrl[i]         = 0.01 * sin (0.05 * (double)i);
    }
}

/* The pair's push loop over the whole stimulus. */
static size_t
pair_push_all (dp_resamp_state_t *r, const float _Complex *in,
               const double *ctrl, float _Complex *out, float _Complex *dout,
               uint32_t *arm)
{
  size_t n = 0;
  for (size_t i = 0; i < (size_t)PAIR_L && n < PAIR_CAP; i++)
    n += dp_resamp_execute_ctrl_push_pair (r, in[i], ctrl[i], out + n,
                                           dout + n, arm + n, PAIR_CAP - n);
  return n;
}

/* A second bank of the built-in bank's shape: `kind` 0 is the bank itself,
   1 a different one (each arm reversed and negated), 2 the arm's own index
   at tap 0 and zeros elsewhere. */
static float *
pair_dbank (const dp_resamp_state_t *r, int kind)
{
  const size_t np = r->num_phases, nt = r->num_taps;
  float       *d = calloc (np * nt, sizeof *d);
  for (size_t a = 0; d && a < np; a++)
    for (size_t t = 0; t < nt; t++)
      d[a * nt + t] = kind == 0   ? r->bank[a * nt + t]
                      : kind == 1 ? -r->bank[a * nt + (nt - 1 - t)]
                                  : (t == 0 ? (float)a : 0.0f);
  return d;
}

/* Pins, at a rate that decimates, at unity and at one that interpolates,
   each steered both ways:
   P1 the pair's `out` is the unpaired call's, bit for bit (Rejects: the
      pair reading a different tap or advancing the accumulator twice);
   P2 a second bank equal to the first returns `dout == out` (Rejects: the
      second bank read at another arm);
   P3 `dout` is what a resampler built on the second bank alone returns from
      the same stream, since the accumulator does not depend on the bank
      (Rejects: dy read over another delay line, or with the delay line
      advanced);
   P4 the block pair is the push pair: the same count and arms exactly, y
      and dy to the forms' ULPs as eq_ctrl_push holds the unpaired forms
      (Rejects: the block form skipping the pair on a resumed call);
   P5 attach and detach: has_dbank says so, and with none dout is 0;
   P6 the reported arm is the arm the second bank was read at: a bank whose
      arm `a` holds `a` at tap 0, on a constant input, returns dout == arm
      (Rejects: an arm reported off by one).
   Returns 1 ok. */
static int
pair_pins (double rate)
{
  float _Complex in[PAIR_L], o0[PAIR_CAP], o1[PAIR_CAP], d1[PAIR_CAP],
      o2[PAIR_CAP], d2[PAIR_CAP];
  double   ctrl[PAIR_L];
  uint32_t a1[PAIR_CAP], a2[PAIR_CAP];
  int      ok = 1;
  pair_stimulus (in, ctrl);

  /* P1 */
  dp_resamp_state_t *r0 = dp_resamp_create (rate);
  size_t             n0 = 0;
  for (size_t i = 0; i < (size_t)PAIR_L && n0 < PAIR_CAP; i++)
    n0 += dp_resamp_execute_ctrl_push (r0, in[i], ctrl[i], o0 + n0,
                                       PAIR_CAP - n0);
  dp_resamp_state_t *r1 = dp_resamp_create (rate);
  float             *db = pair_dbank (r1, 1);
  ok &= db && dp_resamp_set_dbank (r1, db) == 0 && dp_resamp_has_dbank (r1);
  const size_t n1 = pair_push_all (r1, in, ctrl, o1, d1, a1);
  ok &= n1 == n0 && n1 > 0;
  for (size_t j = 0; j < n0 && j < n1; j++)
    ok &= memcmp (&o0[j], &o1[j], sizeof o0[j]) == 0;
  DP_CHECK_MSG (ok, "P1: the pair's out is the unpaired call's");

  /* P3: a resampler on the second bank alone, the same stream */
  dp_resamp_state_t *rd
      = dp_resamp_create_custom (r1->num_phases, r1->num_taps, db, rate);
  size_t nd = 0;
  for (size_t i = 0; i < (size_t)PAIR_L && nd < PAIR_CAP; i++)
    nd += dp_resamp_execute_ctrl_push (rd, in[i], ctrl[i], o2 + nd,
                                       PAIR_CAP - nd);
  int p3 = nd == n1;
  for (size_t j = 0; j < nd && j < n1; j++)
    p3 &= memcmp (&o2[j], &d1[j], sizeof o2[j]) == 0;
  DP_CHECK_MSG (p3, "P3: dy is the second bank over the same delay line");
  for (size_t j = 0; j < n1; j++)
    ok &= a1[j] < r1->num_phases;

  /* P4: the block pair */
  dp_resamp_state_t *rb = dp_resamp_create (rate);
  ok &= dp_resamp_set_dbank (rb, db) == 0;
  const size_t nb = dp_resamp_execute_ctrl_pair (rb, in, ctrl, PAIR_L, o2, d2,
                                                 a2, PAIR_CAP);
  int          p4 = nb == n1;
  /* the arms exactly; y and dy to the forms' ULPs, as the unpaired block
     and push forms agree (fast math may order the dot product differently
     at the two call sites: eq_ctrl_push) */
  for (size_t j = 0; j < nb && j < n1; j++)
    p4 &= cf32_forms_agree (o2[j], o1[j]) && cf32_forms_agree (d2[j], d1[j])
          && a2[j] == a1[j];
  DP_CHECK_MSG (p4, "P4: the block pair is the push pair");
  free (db);

  /* P2: the second bank equal to the first */
  dp_resamp_state_t *re = dp_resamp_create (rate);
  float             *de = pair_dbank (re, 0);
  ok &= de && dp_resamp_set_dbank (re, de) == 0;
  const size_t ne = pair_push_all (re, in, ctrl, o2, d2, a2);
  int          p2 = ne == n0;
  for (size_t j = 0; j < ne; j++)
    p2 &= memcmp (&o2[j], &d2[j], sizeof o2[j]) == 0;
  DP_CHECK_MSG (p2, "P2: a second bank equal to the first returns dy == y");
  free (de);

  /* P5: detach */
  ok &= dp_resamp_set_dbank (re, NULL) == 0 && !dp_resamp_has_dbank (re);
  dp_resamp_reset (re);
  const size_t nz = pair_push_all (re, in, ctrl, o2, d2, a2);
  int          p5 = nz == n0;
  for (size_t j = 0; j < nz; j++)
    p5 &= crealf (d2[j]) == 0.0f && cimagf (d2[j]) == 0.0f;
  DP_CHECK_MSG (p5, "P5: with no second bank, dy is 0");

  /* P6: the arm reported is the arm read, on a constant input */
  dp_resamp_state_t *ra = dp_resamp_create (rate);
  float             *dk = pair_dbank (ra, 2);
  ok &= dk && dp_resamp_set_dbank (ra, dk) == 0;
  float _Complex one[PAIR_L];
  for (size_t i = 0; i < (size_t)PAIR_L; i++)
    one[i] = 1.0f;
  const size_t na = dp_resamp_execute_ctrl_pair (ra, one, ctrl, PAIR_L, o2, d2,
                                                 a2, PAIR_CAP);
  int          p6 = na > 0;
  /* tap 0 holds the newest input once one is loaded: an interpolator
     emits up to ceil(rate) ticks before its first load, all reading zeros */
  for (size_t j = (size_t)ceil (rate) + 1; j < na; j++)
    p6 &= crealf (d2[j]) == (float)a2[j];
  DP_CHECK_MSG (p6, "P6: the arm reported is the arm the second bank read");
  free (dk);

  dp_resamp_destroy (ra);
  dp_resamp_destroy (re);
  dp_resamp_destroy (rb);
  dp_resamp_destroy (rd);
  dp_resamp_destroy (r1);
  dp_resamp_destroy (r0);
  return ok && p2 && p3 && p4 && p5 && p6;
}

/* dp_resamp_execute_ctrl_pos is dp_resamp_execute_ctrl plus one read per
 * output, and the read has to be the position the accumulator holds. Three
 * claims, each of which a plausible bug breaks on its own:
 *
 *   1. the OUTPUTS are bit-identical to execute_ctrl -- adding the position
 *      must not perturb the accumulator it reads;
 *   2. the position obeys the rate law: output k sits at k/rate - 1 on the
 *      input timeline (the -1 is the pipeline: the first tick of a fresh
 *      stream precedes any load), to the accumulator's 2^-32 quantum per
 *      output;
 *   3. positions are relative to in[0] of the CALL, so a stream split in two
 *      reports, once the earlier call's input count is added back, the same
 *      absolute positions as the whole -- chunking cannot move a position.
 *
 * Returns 1 ok.
 */
static int
eq_ctrl_pos (double rate)
{
  enum
  {
    L   = 600,
    CAP = 2048
  };
  float _Complex in[L], out_ref[CAP], out_pos[CAP], out_a[CAP], out_b[CAP];
  double ctrl[L], pos[CAP], pos_a[CAP], pos_b[CAP];
  for (size_t i = 0; i < (size_t)L; i++)
    {
      double ph = 2.0 * M_PI * 0.023 * (double)i;
      in[i]     = CMPLXF ((float)cos (ph), (float)sin (ph));
      ctrl[i]   = 0.0;
    }

  dp_resamp_state_t *r0 = dp_resamp_create (rate);
  size_t nref = dp_resamp_execute_ctrl (r0, in, ctrl, L, out_ref, CAP);
  dp_resamp_destroy (r0);

  dp_resamp_state_t *r1 = dp_resamp_create (rate);
  size_t np = dp_resamp_execute_ctrl_pos (r1, in, ctrl, L, out_pos, pos, CAP);
  dp_resamp_destroy (r1);

  int ok = (np == nref);
  for (size_t i = 0; i < nref && i < np; i++)
    if (crealf (out_ref[i]) != crealf (out_pos[i])
        || cimagf (out_ref[i]) != cimagf (out_pos[i]))
      ok = 0;

  /* 2. rate law. Tolerance: 2^-32 of an input interval per output, times the
        outputs so far, plus slack for the double arithmetic of the check. */
  for (size_t k = 0; k < np; k++)
    {
      double want = (double)k / rate - 1.0;
      double tol  = (double)(k + 1) * 4.0 / 4294967296.0 + 1e-9;
      if (fabs (pos[k] - want) > tol)
        ok = 0;
    }

  /* 3. split invariance. */
  size_t             half = L / 2;
  dp_resamp_state_t *r2   = dp_resamp_create (rate);
  size_t             na
      = dp_resamp_execute_ctrl_pos (r2, in, ctrl, half, out_a, pos_a, CAP);
  size_t nb = dp_resamp_execute_ctrl_pos (r2, in + half, ctrl + half, L - half,
                                          out_b, pos_b, CAP);
  dp_resamp_destroy (r2);
  ok = ok && (na + nb == np);
  for (size_t j = 0; j < nb && na + j < np; j++)
    if (pos_b[j] + (double)half != pos[na + j])
      ok = 0;
  return ok;
}

/* ── §10 — `mu` is in [0, 1), and it names the arm the NEXT output reads ──
 *
 * dp_resamp_get_ctrl_acc() is the control port's only observable, and before
 * the validation campaign nothing ran it: zero mentions in this file. The
 * header claims the value is in [0, 1) and that it identifies a polyphase arm
 * as floor(mu * num_phases).
 *
 * The arm is made OBSERVABLE rather than inferred. A one-tap bank whose arm p
 * holds the single tap (p + 1) turns the dot product into
 * `delay[0] * (arm + 1)`, so a constant unit input makes every output the gain
 * of the arm that produced it — the index is read off the output, with no
 * reference implementation and no timing convention to beg the question.
 *
 * WHICH output mu names is the substance, and it is where the header was
 * wrong. The accumulator advances AFTER the emit (resamp_core.c: the dot
 * product reads get_branch(s, ctrl_phase), and only then does ctrl_phase +=
 * frac), so on return mu names the arm the NEXT output will read. The header
 * said "the arm the last output read", and conceded the true reading in its
 * next paragraph as though it were a peculiarity of a decimating terminal
 * stage. It holds at every rate, which is what the sweep below covers. */
static int
ctrl_acc_names_next_arm (double rate)
{
  enum
  {
    P     = 16,
    CALLS = 400
  };
  float bank[P];
  for (int p = 0; p < P; p++)
    bank[p] = (float)(p + 1);

  dp_resamp_state_t *r = dp_resamp_create_custom (P, 1, bank, rate);
  if (!r)
    return 0;

  int ok        = 1;
  int predicted = -1; /* the arm floor(mu * P) said would come next */
  for (int k = 0; k < CALLS; k++)
    {
      float _Complex o[8];
      size_t g
          = dp_resamp_execute_ctrl_push (r, CMPLXF (1.0f, 0.0f), 0.0, o, 8);
      if (g && predicted >= 0)
        {
          int arm = (int)lrintf (crealf (o[0])) - 1;
          if (arm != predicted)
            {
              DP_TEST_ERR (
                  "  §10 rate=%.3f call %d: arm %d, mu predicted %d\n", rate,
                  k, arm, predicted);
              ok = 0;
            }
        }
      double mu = dp_resamp_get_ctrl_acc (r);
      if (!(mu >= 0.0 && mu < 1.0))
        {
          DP_TEST_ERR ("  §10 rate=%.3f: mu %.17g outside [0,1)\n", rate, mu);
          ok = 0;
        }
      predicted = (int)floor (mu * (double)P);
    }
  dp_resamp_destroy (r);
  return ok;
}

/* ── §11 — a wrap of `mu` is one INPUT interval, not one output period ───
 *
 * The counting law, and it holds independently of the bank, the tone and the
 * filtering: every output owes floor(1/rate) whole input intervals, plus one
 * more each time the fractional accumulator wraps. The push form consumes
 * exactly one input per call, so
 *
 *     calls == outputs * floor(1/rate) + wraps - debt still outstanding
 *
 * with the outstanding debt bounded by one output's worth. That fixes what a
 * wrap COSTS, which the header stated in a unit it cannot mean: a wrap buys
 * one extra INPUT interval, and an output period is 1/rate of them, so the
 * two coincide only at unity.
 *
 * Decimating rates only. Above unity an emit is followed by at most one
 * consumption, so a call can wrap at most once and the identity degenerates
 * into `calls == wraps`, which would pass against almost anything. */
static int
ctrl_wrap_is_one_input (double rate)
{
  enum
  {
    CALLS = 4000
  };
  if (rate >= 1.0)
    return 0;
  dp_resamp_state_t *r = dp_resamp_create (rate);
  if (!r)
    return 0;

  size_t outs = 0, wraps = 0;
  double prev = dp_resamp_get_ctrl_acc (r);
  for (int k = 0; k < CALLS; k++)
    {
      float _Complex o[8];
      outs += dp_resamp_execute_ctrl_push (r, CMPLXF (1.0f, 0.0f), 0.0, o, 8);
      double mu = dp_resamp_get_ctrl_acc (r);
      if (mu < prev)
        wraps++;
      prev = mu;
    }
  dp_resamp_destroy (r);

  size_t skip    = (size_t)floor (1.0 / rate);
  long   created = (long)(outs * skip + wraps);
  long   left    = created - (long)CALLS;
  DP_TEST_ERR (
      "  §11 rate=%.3f: %zu outs, %zu wraps, skip %zu, debt left %ld\n", rate,
      outs, wraps, skip, left);
  return left >= 0 && left <= (long)skip + 1;
}

/* ── §12 — a steady `mu` is a settled loop, a slewing one is rate error ──
 *
 * Both halves of the header's diagnostic claim, made quantitative.
 *
 * STEADY: where the input interval is a whole number of samples the fraction
 * is exactly zero — the conversion folds into [0, 1) and truncates, so a
 * 1/rate of 2.0 becomes the phase word 0, not 2^32. mu must then be
 * bit-exactly 0.0 forever, not merely small, which is a far tighter statement
 * than "settled" and the reason this is asserted with ==.
 *
 * An assertion that a number STAYS zero is satisfied by an accessor that can
 * only ever return zero, so this one carries its vacuity precondition with it:
 * the second half steers the same rate off-exact and requires mu to move. A
 * `dp_resamp_get_ctrl_acc` hard-wired to 0.0 takes §10, §11 and the slew case
 * below red, and without these four lines would have left this one GREEN —
 * measured, by doing exactly that.
 *
 * SLEWING: a rate a hair off one of those settles nothing. mu advances by
 * frac(1/rate) per output and wraps every 1/frac of them, so the wrap COUNT
 * is predicted rather than merely observed to be non-zero. */
static int
ctrl_acc_steady_at_exact_rate (double rate)
{
  dp_resamp_state_t *r = dp_resamp_create (rate);
  if (!r)
    return 0;
  int ok = 1;
  for (int k = 0; k < 2000; k++)
    {
      float _Complex o[8];
      dp_resamp_execute_ctrl_push (r, CMPLXF (1.0f, 0.0f), 0.0, o, 8);
      if (dp_resamp_get_ctrl_acc (r) != 0.0)
        {
          DP_TEST_ERR ("  §12 rate=%.3f: mu drifted to %.17g at %d\n", rate,
                       dp_resamp_get_ctrl_acc (r), k);
          ok = 0;
          break;
        }
    }

  /* The precondition: mu is observable at this rate, so the zero above is
     the loop being settled and not the accessor being dead. */
  int moved = 0;
  for (int k = 0; k < 2000 && !moved; k++)
    {
      float _Complex o[8];
      dp_resamp_execute_ctrl_push (r, CMPLXF (1.0f, 0.0f), 0.01, o, 8);
      moved = dp_resamp_get_ctrl_acc (r) != 0.0;
    }
  if (!moved)
    {
      DP_TEST_ERR ("  §12 rate=%.3f: mu never moved under a steer — the "
                   "zero above is vacuous\n",
                   rate);
      ok = 0;
    }

  dp_resamp_destroy (r);
  return ok;
}

static int
ctrl_acc_slews_at_rate_error (double rate)
{
  enum
  {
    CALLS = 8000
  };
  dp_resamp_state_t *r = dp_resamp_create (rate);
  if (!r)
    return 0;

  size_t outs = 0, wraps = 0;
  double prev = dp_resamp_get_ctrl_acc (r);
  for (int k = 0; k < CALLS; k++)
    {
      float _Complex o[8];
      outs += dp_resamp_execute_ctrl_push (r, CMPLXF (1.0f, 0.0f), 0.0, o, 8);
      double mu = dp_resamp_get_ctrl_acc (r);
      if (mu < prev)
        wraps++;
      prev = mu;
    }
  dp_resamp_destroy (r);

  double t_in     = 1.0 / rate;
  double expected = (double)outs * (t_in - floor (t_in));
  DP_TEST_ERR ("  §12 rate=%.4f: %zu wraps, predicted %.2f\n", rate, wraps,
               expected);
  return fabs ((double)wraps - expected) <= 1.0;
}

/* ── §13 — `dp_resamp_dc_gain` is the bank's own gain, on BOTH paths ────────
 *
 * Three claims in one docblock, none of them run before now:
 *   (a) the default Kaiser bank's DC gain is 1.0 — the header's own @code
 *       block prints "1.000", so that doctest is a claim about this function;
 *   (b) arm 0 answers for every arm, because a polyphase bank's arms are one
 *       filter at different fractional delays and so share a DC gain;
 *   (c) it is COMPUTED, not measured — so a measurement has to agree with it,
 *       on the decimating path too, where the `rate` pre-scale and the
 *       integrate-and-dump over the whole bank are claimed to cancel.
 *
 * (b) is what justifies reading only arm 0, and it is precisely the claim a
 * measurement of arm 0 can never catch. */
static double
dc_gain_worst_arm_deviation (void)
{
  dp_resamp_state_t *r = dp_resamp_create (0.5);
  if (!r)
    return -1.0;
  double g0    = dp_resamp_dc_gain (r);
  double worst = 0.0;
  for (size_t p = 0; p < r->num_phases; p++)
    {
      double s = 0.0;
      for (size_t t = 0; t < r->num_taps; t++)
        s += (double)r->bank[p * r->num_taps + t];
      if (fabs (s - g0) > worst)
        worst = fabs (s - g0);
    }
  dp_resamp_destroy (r);
  return worst;
}

/* Measured DC response: a constant input through dp_resamp_execute, settled.
 */
static double
dc_gain_measured (double rate)
{
  enum
  {
    NIN = 4096,
    CAP = 16384
  };
  static float _Complex in[NIN], out[CAP];
  dp_resamp_state_t *r = dp_resamp_create (rate);
  if (!r)
    return 0.0;
  for (size_t i = 0; i < NIN; i++)
    in[i] = CMPLXF (1.0f, 0.0f);
  size_t n = dp_resamp_execute (r, in, NIN, out, CAP);
  dp_resamp_destroy (r);
  if (n < 128)
    return 0.0;
  double acc = 0.0;
  size_t cnt = 0;
  for (size_t k = n / 2; k < n; k++, cnt++) /* skip the startup transient */
    acc += (double)crealf (out[k]);
  return acc / (double)cnt;
}

/* ── §14 — dp_resamp_destroy(NULL) is a no-op, and create_custom rejects ────
 *
 * "NULL is a no-op" is a header sentence nothing executed. The custom
 * constructor's guards are in the same position: each is a documented
 * rejection with no test behind it. */
static int
lifecycle_rejects (void)
{
  const float ok_bank[4] = { 1.0f, 0.0f, 1.0f, 0.0f };
  int         ok         = 1;

  dp_resamp_destroy (NULL); /* must simply return */

  if (dp_resamp_create_custom (0, 2, ok_bank, 1.0) != NULL)
    ok = 0; /* num_phases == 0 */
  if (dp_resamp_create_custom (2, 0, ok_bank, 1.0) != NULL)
    ok = 0; /* num_taps == 0   */
  if (dp_resamp_create_custom (2, 2, NULL, 1.0) != NULL)
    ok = 0; /* no bank         */
  if (dp_resamp_create_custom (2, 2, ok_bank, 0.0) != NULL)
    ok = 0; /* rate == 0       */
  if (dp_resamp_create_custom (2, 2, ok_bank, -1.0) != NULL)
    ok = 0; /* rate < 0        */
  if (dp_resamp_create_custom (2, 2, ok_bank, NAN) != NULL)
    ok = 0; /* rate NaN: `rate <= 0` let it through (doppler#2640) */
  if (dp_resamp_create_custom (2, 2, ok_bank, INFINITY) != NULL)
    ok = 0; /* rate infinite   */

  /* The built-in constructor checked nothing at all (doppler#2640). */
  const double bad[] = { 0.0, -1.0, -0.5, NAN, INFINITY, -INFINITY };
  for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++)
    {
      if (dp_resamp_rate_ok (bad[i]))
        ok = 0;
      dp_resamp_state_t *r = dp_resamp_create (bad[i]);
      if (r)
        {
          DP_TEST_ERR ("  §14 dp_resamp_create(%g) accepted\n", bad[i]);
          dp_resamp_destroy (r);
          ok = 0;
        }
    }
  if (!dp_resamp_rate_ok (1e-3) || !dp_resamp_rate_ok (1.0)
      || !dp_resamp_rate_ok (37.5))
    ok = 0;

  /* set_rate refuses the same values, and changes nothing when it does. */
  dp_resamp_state_t *r = dp_resamp_create (0.75);
  if (!r)
    return 0;
  uint32_t inc = r->phase_inc;
  for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++)
    if (dp_resamp_set_rate (r, bad[i]) != DP_ERR_INVALID
        || dp_resamp_get_rate (r) != 0.75 || r->phase_inc != inc
        || r->upsample != 0)
      {
        DP_TEST_ERR ("  §14 dp_resamp_set_rate(%g) accepted\n", bad[i]);
        ok = 0;
      }
  if (dp_resamp_set_rate (r, 0.5) != DP_OK || dp_resamp_get_rate (r) != 0.5)
    ok = 0;
  dp_resamp_destroy (r);
  return ok;
}

/* ── §14b — a phase count that is not a power of two is refused ──────────
 *
 * get_branch() takes the arm from the top log2(num_phases) bits of the
 * phase word, rounded UP: 48 phases use 6 bits and reach arm 63, so arms
 * 48-63 read bank[48 * num_taps ...] past a 48-arm allocation -- a heap
 * out-of-bounds read on the interpolator, the decimator and the push path
 * (doppler#2640). The refusal is the fix. If one is ever accepted again the
 * object is driven through all three paths anyway, so an ASan build reports
 * the read instead of this test merely counting a non-NULL. */
static int
non_power_of_two_phases_refused (void)
{
  const size_t counts[] = { 3, 5, 6, 12, 48, 100, 4095 };
  int          ok       = 1;
  for (size_t c = 0; c < sizeof counts / sizeof counts[0]; c++)
    {
      size_t P    = counts[c];
      float *bank = calloc (P * 2, sizeof (float));
      if (!bank)
        return 0;
      dp_resamp_state_t *r = dp_resamp_create_custom (P, 2, bank, 0.37);
      free (bank);
      if (!r)
        continue;
      DP_TEST_ERR ("  §14b num_phases=%zu accepted\n", P);
      ok = 0;
      float _Complex x[256], y[512];
      for (int k = 0; k < 256; k++)
        x[k] = CMPLXF (1.0f, 0.0f);
      dp_resamp_execute (r, x, 256, y, 512); /* decimator  */
      for (int k = 0; k < 256; k++)
        dp_resamp_execute_ctrl_push (r, x[k], 0.0, y, 512); /* push */
      dp_resamp_set_rate (r, 1.37);
      dp_resamp_execute (r, x, 256, y, 512); /* interpolator */
      dp_resamp_destroy (r);
    }
  /* Every power of two, 1 included, is still accepted. */
  for (size_t P = 1; P <= 4096; P <<= 1)
    {
      float *bank = calloc (P * 2, sizeof (float));
      if (!bank)
        return 0;
      dp_resamp_state_t *r = dp_resamp_create_custom (P, 2, bank, 0.37);
      free (bank);
      if (!r)
        {
          DP_TEST_ERR ("  §14b num_phases=%zu refused\n", P);
          ok = 0;
        }
      dp_resamp_destroy (r);
    }
  return ok;
}

/* ── §14c — a set_rate that crosses 1 is a fresh create at the new rate ──
 *
 * Crossing 1 hands dp_resamp_execute() to the other path. That path's state
 * was never advanced by the old one, and the phase word meant a different
 * step, so the header promises the crossing starts it as a fresh create
 * would. Measured both ways, bit for bit, after enough history that a stale
 * delay line or accumulator would show (doppler#2640). */
static int
crossing_set_rate_is_a_fresh_create (void)
{
  enum
  {
    NX = 300,
    NY = 1024
  };
  static float _Complex x[NX], y_a[NY], y_b[NY], scratch[NY];
  for (int k = 0; k < NX; k++)
    x[k] = CMPLXF ((float)cos (0.031 * k), (float)sin (0.017 * k));

  const double pairs[][2]
      = { { 0.5, 2.0 }, { 2.0, 0.5 }, { 0.7, 1.0 }, { 1.0, 0.3 } };
  int ok = 1;
  for (size_t i = 0; i < sizeof pairs / sizeof pairs[0]; i++)
    {
      dp_resamp_state_t *a = dp_resamp_create (pairs[i][0]);
      dp_resamp_state_t *b = dp_resamp_create (pairs[i][1]);
      if (!a || !b)
        return 0;
      /* History on the old path, then on the ctrl port, then cross. */
      dp_resamp_execute (a, x, NX, scratch, NY);
      for (int k = 0; k < 17; k++)
        dp_resamp_execute_ctrl_push (a, x[k], 0.01, scratch, NY);
      if (dp_resamp_set_rate (a, pairs[i][1]) != DP_OK)
        ok = 0;
      size_t na = dp_resamp_execute (a, x, NX, y_a, NY);
      size_t nb = dp_resamp_execute (b, x, NX, y_b, NY);
      int    eq = na == nb && na > 0;
      for (size_t k = 0; eq && k < na; k++)
        eq = crealf (y_a[k]) == crealf (y_b[k])
             && cimagf (y_a[k]) == cimagf (y_b[k]);
      if (!eq)
        {
          DP_TEST_ERR ("  §14c %.2f -> %.2f: %zu vs %zu outputs, not a "
                       "fresh create\n",
                       pairs[i][0], pairs[i][1], na, nb);
          ok = 0;
        }
      dp_resamp_destroy (a);
      dp_resamp_destroy (b);
    }
  return ok;
}

/* ── §17 — the bank's own claim: 60 dB, 0.4/0.6 pass/stop ───────────────
 *
 * `resamp_core.h` advertises the built-in bank twice — "Built-in 4096x19
 * Kaiser bank (60 dB, 0.4/0.6 pass/stop)" — and nothing ran either number.
 * It is the claim a decimating caller leans on hardest: below unity every
 * input above the output Nyquist folds back into the band, and the stopband
 * is the only thing keeping it out.
 *
 * The cutoffs are normalised to **fs_out**, not fs_in, and for R < 1 that
 * is the whole content of the claim: the filter's job is to protect the
 * LOWER of the two rates, which when decimating is the output. So a
 * passband edge quoted as 0.4 sits at 0.4 * fs_out — i.e. at 0.4 * R in
 * input-normalised terms, which is the frequency this test has to sweep
 * because the input grid is what a caller feeds.
 *
 * Getting that backwards produces the same two numbers at one rate and the
 * wrong ones everywhere else, which is why both rates below are swept: 0.4
 * and 0.6 of fs_out land at 0.20/0.30 of fs_in at R = 0.5, and at
 * 0.10/0.15 at R = 0.25. A rule read as "the bank's own grid, scaled by
 * rate" happens to agree numerically and explains nothing.
 *
 * Measured by driving a pure tone through and reading the settled output
 * magnitude — a response measurement, needing no reference filter. */
static double
band_response_db (double rate, double f0)
{
  enum
  {
    NIN = 4096,
    CAP = 16384
  };
  static float _Complex in[NIN], out[CAP];
  dp_resamp_state_t *r = dp_resamp_create (rate);
  if (!r)
    return 1.0; /* impossible value: caller's check will fail */
  for (size_t i = 0; i < NIN; i++)
    {
      double ph = 2.0 * M_PI * f0 * (double)i;
      in[i]     = CMPLXF ((float)cos (ph), (float)sin (ph));
    }
  size_t n = dp_resamp_execute (r, in, NIN, out, CAP);
  dp_resamp_destroy (r);
  if (n < 128)
    return 1.0;
  /* Settled half only, so the filter's startup is not read as response. */
  double acc = 0.0;
  size_t cnt = 0;
  for (size_t k = n / 2; k < n; k++, cnt++)
    acc += (double)cabsf (out[k]);
  double mag = acc / (double)cnt;
  return 20.0 * log10 (mag + 1e-20);
}

/* ── §17b — the same bank's OTHER face: anti-imaging, R >= 1 ─────────────
 *
 * Interpolating, the lower of the two rates is the INPUT, so the same 60 dB
 * stopband is normalised to fs_in and does an anti-imaging job. That face
 * looked unprobeable at first — its stopband lives above fs_in/2, where no
 * input tone can reach — but it does not need a swept response at all,
 * because the structure MANUFACTURES its own probe: interpolation replicates
 * the input spectrum at every multiple of fs_in, and the stopband's whole
 * purpose is to suppress those replicas. So measure the artifact floor.
 *
 * The measurement is the SPECTRAL FLOOR across the whole rejection band,
 * not the level at a few predicted image frequencies. Naming the images
 * works only at integer R: at a fractional rate they are not stationary in
 * the output grid, so a fixed-frequency projection reads their drift rather
 * than the rejection. A resampler exists to do fractional rates, so a test
 * that cannot reach them certifies the easy half. **Any artifact anywhere
 * in the band, above -60 dBc, fails** — which is a floor scan, and does not
 * care what produced the artifact or whether it sits still.
 *
 * The band follows from §17's fs_in normalisation: interpolating, the bank
 * passes to 0.4 and stops from 0.6 of fs_in, so in fs_out units everything
 * from 0.6/R up to Nyquist is rejection band.
 *
 * Two mechanics the number depends on, both chosen rather than inherited:
 *
 *   WINDOW. The fundamental sits at 0 dBc in the same record, and a
 *   rectangular window's sidelobes decay far too slowly to read a -60 dB
 *   floor beside it — the leakage would BE the measurement. A 4-term
 *   Blackman-Harris (-92 dB sidelobes) leaves the headroom.
 *
 *   GRID. Stepped at 2 DFT bins. BH's main lobe is ~8 bins wide, so a tone
 *   anywhere in the band lands within 1 bin of a grid point and reads back
 *   under a dB low; a sparser grid would let an image hide between samples,
 *   which is the one way a floor scan can lie.
 *
 * Evaluated by a recursive phasor rather than calling cexp per sample per
 * bin: same arithmetic, and it keeps the scan inside a unit test's budget.
 * File-scope rather than nested — a nested function is a GNU extension and
 * this suite also builds under clang for `make coverage`. */
static double
dft_bin_mag (const double _Complex *yw, size_t m, double f)
{
  double _Complex rot = cexp (-I * 2.0 * M_PI * f);
  double _Complex ph = 1.0, acc = 0.0;
  for (size_t i = 0; i < m; i++)
    {
      acc += yw[i] * ph;
      ph *= rot;
    }
  return cabs (acc);
}

static double
image_floor_db (double rate, double f0)
{
  enum
  {
    NIN  = 4096,
    CAP  = 65536,
    NUSE = 4096 /* windowed record actually scanned */
  };
  static float _Complex in[NIN], out[CAP];
  static double _Complex yw[NUSE];

  /* Below 1.2 the rejection band 0.6/R .. 0.5 is empty; 1.5 keeps a
     usable width. */
  if (rate < 1.5)
    return 1.0; /* impossible value: caller's check will fail */

  dp_resamp_state_t *r = dp_resamp_create (rate);
  if (!r)
    return 1.0;
  for (size_t i = 0; i < NIN; i++)
    {
      double ph = 2.0 * M_PI * f0 * (double)i;
      in[i]     = CMPLXF ((float)cos (ph), (float)sin (ph));
    }
  size_t n = dp_resamp_execute (r, in, NIN, out, CAP);
  dp_resamp_destroy (r);
  if (n < (size_t)GATE_SKIP + 1024)
    return 1.0;

  size_t m = n - GATE_SKIP;
  if (m > (size_t)NUSE)
    m = NUSE;

  /* 4-term Blackman-Harris, applied once. */
  {
    static const double a0 = 0.35875, a1 = 0.48829, a2 = 0.14128, a3 = 0.01168;
    for (size_t i = 0; i < m; i++)
      {
        double t = 2.0 * M_PI * (double)i / (double)(m - 1);
        double w = a0 - a1 * cos (t) + a2 * cos (2.0 * t) - a3 * cos (3.0 * t);
        yw[i]    = (double _Complex)out[GATE_SKIP + i] * w;
      }
  }

  double fund = dft_bin_mag (yw, m, f0 / rate);
  if (fund <= 0.0)
    return 1.0;

  const double lo    = 0.6 / rate;
  const double step  = 2.0 / (double)m; /* 2 DFT bins */
  double       worst = -999.0;
  for (double f = lo; f <= 0.5; f += step)
    for (int sign = 0; sign < 2; sign++)
      {
        double db
            = 20.0 * log10 (dft_bin_mag (yw, m, sign ? -f : f) / fund + 1e-30);
        if (db > worst)
          worst = db;
      }
  return worst;
}

/* ── §18 — execute_ctrl rides the INTERPOLATOR at every rate ─────────────
 *
 * The header's most load-bearing structural sentence, and the one whose
 * violation cost 55-60 dB at every non-unity rate: "dp_resamp_execute_ctrl —
 * unified, and it rides the INTERPOLATOR at every rate."
 *
 * `execute` dispatches on rate and uses the TRANSPOSED decimator below
 * unity. So the sentence has an observable consequence in both directions,
 * and asserting only one of them proves nothing:
 *
 *   rate >= 1  both are the interpolator -> identical to a few ULPs
 *   rate <  1  different structures      -> must DIFFER
 *
 * The inequality alone would be satisfied by any corruption, so it is
 * paired with a tone-purity floor: execute_ctrl must differ from `execute`
 * AND still be a correct resampler. That pairing is the test — a defect
 * that made it agree below unity, and a defect that made it garbage, are
 * caught by different halves. */
static int
ctrl_rides_interpolator (double rate)
{
  enum
  {
    NIN = 2048,
    CAP = 8192
  };
  static float _Complex in[NIN], a[CAP], b[CAP];
  static double zero[NIN];
  const double  f0 = 0.05;
  for (size_t i = 0; i < NIN; i++)
    {
      double ph = 2.0 * M_PI * f0 * (double)i;
      in[i]     = CMPLXF ((float)cos (ph), (float)sin (ph));
      zero[i]   = 0.0;
    }

  dp_resamp_state_t *r1 = dp_resamp_create (rate);
  dp_resamp_state_t *r2 = dp_resamp_create (rate);
  if (!r1 || !r2)
    return 0;
  size_t na = dp_resamp_execute (r1, in, NIN, a, CAP);
  size_t nb = dp_resamp_execute_ctrl (r2, in, zero, NIN, b, CAP);
  dp_resamp_destroy (r1);
  dp_resamp_destroy (r2);

  int same = (na == nb);
  for (size_t i = 0; i < na && i < nb && same; i++)
    if (!cf32_forms_agree (a[i], b[i]))
      same = 0;

  if (rate >= 1.0)
    {
      if (!same)
        DP_TEST_ERR ("  §18 rate=%.3f: ctrl path differs from execute at or "
                     "above unity (na %zu, nb %zu)\n",
                     rate, na, nb);
      return same;
    }

  /* Below unity the two structures must NOT coincide — and the ctrl path
     must still be a resampler, not merely different. */
  double resid = gate_tone_evm_db (rate, 1);
  DP_TEST_ERR ("  §18 rate=%.3f: differs=%d, ctrl residual %.1f dB\n", rate,
               !same, resid);
  return !same && resid < -60.0;
}

/* ── §20 — `interp_inputs_needed` is exact, and more broadly than claimed ─
 *
 * The streaming contract: a caller asks how many inputs a fill of `max_out`
 * outputs will consume, generates exactly that many, and calls
 * dp_resamp_interp_fill. Over- or under-production is a desync, so "exact" is
 * the whole value of the function.
 *
 * §7 already pins it at ONE point — a custom power-of-two bank at
 * `rate == num_phases`, which is the integer interpolation factor the header
 * scopes the guarantee to:
 *
 *   "For an integer interpolation factor ... this is exact, so a caller can
 *    generate precisely this many inputs — no over- or under-production."
 *
 * Measured, it is exact far outside that scope: every rate tried, fractional
 * included, mid-stream, for arbitrary `max_out`. That follows from the
 * construction — the prediction and the fill run the SAME recurrence on the
 * same phase_inc, so they cannot disagree — and it means a caller may rely
 * on the streaming contract at any rate, which the header currently tells
 * them not to.
 *
 * Which is also why the prediction-vs-fill comparison alone is worth little:
 * it is a consistency test between two users of one recurrence, structurally
 * blind to any defect they share (a wrong phase_inc moves both). So the
 * external truth is asserted alongside it — the inputs consumed across the
 * whole run must satisfy the counting law, `inputs ~= outputs / rate`,
 * which depends on phase_inc being RIGHT rather than merely used twice. */
static int
inputs_needed_is_exact (double rate)
{
  enum
  {
    CALLS = 200,
    NIN   = 1 << 16,
    CAP   = 4096
  };
  static float _Complex in[NIN], out[CAP];
  for (size_t i = 0; i < NIN; i++)
    in[i] = CMPLXF (1.0f, 0.0f);

  dp_resamp_state_t *r = dp_resamp_create (rate);
  if (!r)
    return 0;

  uint32_t seed   = 20250811u;
  size_t   tot_in = 0, tot_out = 0;
  int      ok = 1;
  for (int k = 0; k < CALLS && ok; k++)
    {
      /* Varied, and never the same twice: a fixed max_out would only ever
         exercise one phase alignment. */
      size_t m    = 1 + (size_t)(dp_xs32 (&seed) % (CAP - 1));
      size_t need = dp_resamp_interp_inputs_needed (r, m);
      if (need > NIN)
        break;
      size_t got = dp_resamp_interp_fill (r, in, out, m);
      if (got != need)
        {
          DP_TEST_ERR ("  §20 rate=%.3f call %d: predicted %zu inputs, "
                       "consumed %zu\n",
                       rate, k, need, got);
          ok = 0;
        }
      tot_in += got;
      tot_out += m;
    }
  dp_resamp_destroy (r);
  if (!ok)
    return 0;

  /* The external truth: phase_inc has to be the right number, not just the
     same number in two places. One output period is 1/rate inputs, and the
     accumulated total may lag by at most the final partial period. */
  double expect = (double)tot_out / rate;
  double err    = fabs ((double)tot_in - expect);
  DP_TEST_ERR ("  §20 rate=%.3f: %zu outputs consumed %zu inputs, law says "
               "%.1f (err %.1f)\n",
               rate, tot_out, tot_in, expect, err);
  return err <= 2.0;
}

/* ── §15 — set_rate preserves the accumulator and the delay line ─────────
 *
 * The header promises "Accumulator phase and delay line are preserved"; the
 * test carrying that sentence asserted only that get_rate() read back. A
 * retune mid-stream is exactly when the promise matters — a cleared
 * accumulator is a timing jump and a cleared delay line is a transient,
 * neither of which get_rate() can see. */
static int
set_rate_preserves_state (void)
{
  dp_resamp_state_t *r = dp_resamp_create (2.0);
  if (!r)
    return 0;

  /* Drive it until every preserved field is non-trivial. */
  for (int k = 0; k < 37; k++)
    {
      float _Complex o[8];
      dp_resamp_execute_ctrl_push (r, CMPLXF ((float)(k + 1), -1.0f), 0.03, o,
                                   8);
    }

  uint32_t     phase = r->phase, cph = r->ctrl_phase, cdebt = r->ctrl_debt;
  uint32_t     cahead = r->ctrl_ahead, inc0 = r->phase_inc;
  size_t       head = r->delay_head, ncopy = 2 * r->delay_cap;
  const float *bank = r->bank;
  float _Complex snap[128];
  if (ncopy > 128)
    ncopy = 128;
  for (size_t i = 0; i < ncopy; i++)
    snap[i] = r->delay_buf[i];

  dp_resamp_set_rate (r, 3.0);

  int ok = dp_resamp_get_rate (r) == 3.0 && r->phase_inc != inc0
           && r->phase == phase && r->ctrl_phase == cph
           && r->ctrl_debt == cdebt && r->ctrl_ahead == cahead
           && r->delay_head == head && r->bank == bank;
  for (size_t i = 0; i < ncopy; i++)
    if (r->delay_buf[i] != snap[i])
      ok = 0;
  dp_resamp_destroy (r);
  return ok;
}

/* ── §16 — reset zeroes every accumulator and every delay buffer ─────────
 *
 * Same shape as §15 and the same gap: the header promises "Zero phase
 * accumulator, ctrl accumulator, and delay line. Rate and bank are
 * preserved", and the test asserted only that the rate survived — so a reset
 * that zeroed nothing at all passed it. Both halves are checked here, and so
 * is the vacuity precondition: a reset test proves nothing if the state was
 * already zero when it ran. */
static int
reset_zeroes_state (void)
{
  dp_resamp_state_t *r = dp_resamp_create (0.7);
  if (!r)
    return 0;

  for (int k = 0; k < 53; k++)
    {
      float _Complex o[8];
      dp_resamp_execute_ctrl_push (r, CMPLXF ((float)(k + 1), 0.5f), -0.02, o,
                                   8);
      float _Complex x = CMPLXF (1.0f, (float)k);
      dp_resamp_execute (r, &x, 1, o, 8);
    }

  /* The vacuity precondition: there is something here to zero. */
  int dirty = r->phase || r->ctrl_phase || r->ctrl_debt || r->delay_head;
  for (size_t i = 0; i < 2 * r->delay_cap; i++)
    if (r->delay_buf[i] != 0.0f)
      dirty = 1;
  double gain0 = dp_resamp_dc_gain (r);

  dp_resamp_reset (r);

  int ok = dirty && r->phase == 0 && r->ctrl_phase == 0 && r->ctrl_debt == 0
           && r->ctrl_ahead == 0 && r->delay_head == 0
           && dp_resamp_get_rate (r) == 0.7 && dp_resamp_dc_gain (r) == gain0;
  for (size_t i = 0; i < 2 * r->delay_cap; i++)
    if (r->delay_buf[i] != 0.0f)
      ok = 0;
  for (size_t i = 0; i < r->num_taps; i++)
    if (r->decim_iad[i] != 0.0f)
      ok = 0;
  for (size_t i = 0; i + 1 < r->num_taps; i++)
    if (r->decim_tfd[i] != 0.0f)
      ok = 0;
  dp_resamp_destroy (r);
  return ok;
}

/* ── §21b — the built-in bank's TAPS follow the public Kaiser design ─────
 *
 * §21 pins the sizing and the formulas' agreement, but nothing pinned the
 * taps themselves: scaling resamp's beta by 1.01 inside its bank builder
 * left the suite green (review of #2659). This rebuilds a sample of taps
 * from the published design -- a windowed sinc at the bank's centre cutoff,
 * the window a Kaiser one with beta = dp_kaiser_beta (60 dB) -- and holds
 * the bank to it. The tolerance absorbs float32 rounding and a libm's last
 * bit in sin(), so it does not ride on a byte hash: the bank's sha256 is
 * the same here (be0a7f3c...) on two machines, but a hash cannot say which
 * of two differing banks is right, and a hash of anything but the float32
 * bank itself (the a6481fff in #2652's commit body matches none of the
 * bank's float32, float64, transposed, .npy or text forms) pins nothing. */
static double
ref_bessel_i0 (double x)
{
  /* The power series, summed to convergence: an independent I0, not the
     builder's. */
  double sum = 1.0, term = 1.0;
  for (int k = 1; k < 500; k++)
    {
      double q = x / (2.0 * k);
      term *= q * q;
      sum += term;
      if (term < 1e-18 * sum)
        break;
    }
  return sum;
}

static int
builtin_bank_taps_follow_the_public_design (void)
{
  dp_resamp_state_t *r = dp_resamp_create (1.0);
  if (!r)
    return 0;
  const size_t P    = dp_resamp_get_num_phases (r),
               T    = dp_resamp_get_num_taps (r);
  const double beta = dp_kaiser_beta (60.0), pb = 0.4 / (double)P,
               sb    = 0.6 / (double)P;
  const double wc    = 2.0 * M_PI * (pb + (sb - pb) * 0.5);
  size_t       proto = P * T;
  if (proto % 2 == 0)
    proto++;
  const double half = (double)(proto / 2), mid = (double)(proto - 1) * 0.5;
  const double i0b   = ref_bessel_i0 (beta);
  double       worst = 0.0;
  for (size_t p = 0; p < P; p += 37)
    for (size_t t = 0; t < T; t++)
      {
        size_t idx = t * P + p;
        double g   = 0.0;
        if (idx < proto)
          {
            double m = (double)idx - half;
            double u = 2.0 * ((double)idx - mid) / (double)(proto - 1);
            double w = ref_bessel_i0 (beta * sqrt (1.0 - u * u)) / i0b;
            double s = (m == 0.0) ? 1.0 : sin (wc * m) / (wc * m);
            g        = w * wc / M_PI * s * (double)P;
          }
        double e = fabs ((double)r->bank[p * T + t] - g);
        if (e > worst)
          worst = e;
      }
  dp_resamp_destroy (r);
  /* The taps peak near 1; float32 holds them to ~6e-8. */
  if (!(worst < 1e-6))
    {
      DP_TEST_ERR ("  §21b built-in bank differs from the public Kaiser "
                   "design by %g\n",
                   worst);
      return 0;
    }
  return 1;
}

/* ── §21 — the built-in bank uses the library's Kaiser rules ─────────────
 *
 * resamp used to carry private copies of dp_kaiser_beta() and
 * dp_kaiser_num_taps(); the formulas now live once, header-inline in
 * resample_core.h, and the public functions call them (doppler#2652). This
 * holds both ends to each other: the default bank's size is exactly what
 * dp_kaiser_num_taps() says for its spec, and the inline beta and sizing
 * agree with the public functions bit for bit across a sweep -- so a third
 * copy, or a public function that grows its own formula, goes red here. */
static int
builtin_bank_uses_public_kaiser (void)
{
  int                ok = 1;
  dp_resamp_state_t *r  = dp_resamp_create (1.0);
  if (!r)
    return 0;
  if (dp_resamp_get_num_phases (r) != 4096
      || dp_resamp_get_num_taps (r)
             != (size_t)dp_kaiser_num_taps (4096, 60.0, 0.4, 0.6)
      || dp_resamp_get_num_taps (r) != 19)
    {
      DP_TEST_ERR ("  §21 built-in bank %zu x %zu, dp_kaiser_num_taps %d\n",
                   dp_resamp_get_num_phases (r), dp_resamp_get_num_taps (r),
                   dp_kaiser_num_taps (4096, 60.0, 0.4, 0.6));
      ok = 0;
    }
  dp_resamp_destroy (r);

  for (double atten = 0.0; atten <= 140.0; atten += 0.25)
    {
      if (dp_kaiser_beta (atten) != dp_kaiser_beta_eval (atten))
        {
          DP_TEST_ERR ("  §21 beta(%g) differs\n", atten);
          ok = 0;
        }
      for (int lg = 0; lg <= 14; lg++)
        {
          int P = 1 << lg;
          /* Below 8 dB the length formula goes negative; the eval floors
             the prototype at one tap there rather than casting a negative
             double to size_t, which is undefined (UBSan caught this sweep
             doing it), so the two faces agree across the whole range. */
          size_t t = dp_kaiser_num_taps_eval ((size_t)P, atten, 0.4, 0.6);
          if ((size_t)dp_kaiser_num_taps (P, atten, 0.4, 0.6) != t
              || (atten <= 8.0 && t != 1u / (size_t)P + 1u))
            {
              DP_TEST_ERR ("  §21 num_taps(%d, %g) differs\n", P, atten);
              ok = 0;
            }
        }
    }
  return ok;
}

/* ── §22 — one built-in bank, computed once and shared (doppler#3775) ─────
 *
 * Every default create used to compute the bank again. The proof that a
 * later one does not is a mark left in the shared table: a create that
 * recomputes erases it if it writes in place, and hands back another table
 * if it builds a fresh one. The mark comes out before the test returns. The
 * table is not const, so writing it through the cast is defined; the public
 * pointer is const because no caller should. */
static int
default_bank_is_computed_once (void)
{
  dp_resamp_state_t *a = dp_resamp_create (0.5);
  if (!a)
    return 0;
  float      *shared   = (float *)a->bank;
  const float was      = shared[7];
  shared[7]            = 42.0f;
  dp_resamp_state_t *b = dp_resamp_create (1.7);
  const int ok = b && b->bank == a->bank && b->bank[7] == 42.0f && !a->bank_own
                 && !b->bank_own;
  shared[7]    = was;
  dp_resamp_destroy (a);
  dp_resamp_destroy (b);
  return ok;
}

/* A bank passed in is copied: overwriting the caller's array after the
   create changes nothing. The control is a create over the overwritten
   array, which must differ. Sabotage: keep the caller's pointer -> red. */
static int
custom_bank_is_a_copy (void)
{
  const float _Complex in[8]
      = { 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 7.0f, 8.0f };
  float _Complex y[3][8];
  float  bank[4] = { 1.0f, 0.5f, 0.25f, 0.125f };
  size_t n[3]    = { 0, 0, 0 };
  int    ok      = 1;
  for (int k = 0; k < 3; k++)
    {
      /* 0: untouched; 1: overwritten after the create; 2: before it */
      const float f = k == 2 ? 9.0f : 1.0f;
      const float own[4]
          = { f * bank[0], f * bank[1], f * bank[2], f * bank[3] };
      float mine[4];
      memcpy (mine, own, sizeof mine);
      /* 1.3, not 1: at rate 1 the phase stays on arm 0. */
      dp_resamp_state_t *r = dp_resamp_create_custom (4, 1, mine, 1.3);
      if (k == 1)
        for (int i = 0; i < 4; i++)
          mine[i] = 9.0f * own[i];
      ok   = ok && r;
      n[k] = r ? dp_resamp_execute (r, in, 8, y[k], 8) : 0;
      dp_resamp_destroy (r);
    }
  return ok && n[0] > 0 && n[1] == n[0] && n[2] == n[0]
         && memcmp (y[1], y[0], n[0] * sizeof *y[0]) == 0
         && memcmp (y[2], y[0], n[0] * sizeof *y[0]) != 0;
}

/* Sharing changes nothing a caller can see: a default resampler and one
   handed a copy of the same bank emit the same bytes, before and after a
   blob crosses from one to the other, with another sharer destroyed and
   another one's second bank attached and dropped in between. */
static int
shared_bank_state_equals_owned (double rate)
{
  enum
  {
    L   = 512,
    CUT = 200,
    CAP = 2048
  };
  float _Complex in[L], x[CAP], y[CAP];
  for (size_t i = 0; i < L; i++)
    in[i] = (float)cos (0.21 * (double)i) + I * (float)sin (0.05 * (double)i);

  dp_resamp_state_t *gone = dp_resamp_create (rate);
  dp_resamp_state_t *a    = dp_resamp_create (rate);
  dp_resamp_state_t *peer = dp_resamp_create (rate);
  dp_resamp_state_t *c
      = a ? dp_resamp_create_custom (a->num_phases, a->num_taps, a->bank, rate)
          : NULL;
  int ok = gone && a && peer && c;
  if (ok)
    {
      ok        = c->bank == c->bank_own && c->bank != a->bank;
      size_t nx = dp_resamp_execute (a, in, CUT, x, CAP);
      size_t ny = dp_resamp_execute (c, in, CUT, y, CAP);
      ok = ok && nx == ny && nx > 0 && memcmp (x, y, nx * sizeof *x) == 0;

      /* the other sharers come and go; the bank stays */
      dp_resamp_destroy (gone);
      gone = NULL;
      ok   = ok && dp_resamp_set_dbank (peer, peer->bank) == 0
             && peer->dbank != peer->bank && !a->dbank
             && dp_resamp_set_dbank (peer, NULL) == 0;

      /* each resumes from the other's blob */
      size_t nb = dp_resamp_state_bytes (a);
      void  *ba = malloc (nb), *bc = malloc (nb);
      ok = ok && ba && bc && dp_resamp_state_bytes (c) == nb;
      if (ok)
        {
          dp_resamp_get_state (a, ba);
          dp_resamp_get_state (c, bc);
          ok = dp_resamp_set_state (a, bc) == DP_OK
               && dp_resamp_set_state (c, ba) == DP_OK;
          nx = dp_resamp_execute (a, in + CUT, L - CUT, x, CAP);
          ny = dp_resamp_execute (c, in + CUT, L - CUT, y, CAP);
          ok = ok && nx == ny && nx > 0 && memcmp (x, y, nx * sizeof *x) == 0;
        }
      free (ba);
      free (bc);
    }
  dp_resamp_destroy (gone);
  dp_resamp_destroy (a);
  dp_resamp_destroy (peer);
  dp_resamp_destroy (c);
  return ok;
}

/* ── §25 — the actual rate is the one execute() counts by ────────────────
 * Over N ticks the count and the phase word say exactly how far the other
 * timeline moved: whole samples, and the fraction left in the phase. That
 * over the ticks is the rate the resampler ran at, and dp_resamp_execute()'s
 * own, whatever was asked for. The asked rate misses it by up to N * 2^-32
 * samples, so at each rate whose step was cut it is held to miss: the rows
 * are ones where get_rate() in the accessor's place is red. Powers of two and
 * rate 1 lose nothing to the cut, and there the two are the same number. A
 * step cut to 0 runs at rate 1 on either path. After a set_rate() the count
 * goes on from the phase it had. */
static void
one_actual_rate (dp_resamp_state_t *r, const char *what, int cut)
{
  enum
  {
    N     = 1 << 20, /* inputs, at least */
    BLOCK = 4096
  };
  static float _Complex in[BLOCK], out[4 * BLOCK];
  const double actual = dp_resamp_get_actual_rate (r);
  const double asked  = dp_resamp_get_rate (r);
  const double from   = dp_nco_word_to_norm (r->phase);
  /* It reads the step and keeps nothing: the state's bytes are the same
     before and after, and a state restored gives the same rate. */
  const size_t   bytes = dp_resamp_state_bytes (r);
  unsigned char *was = calloc (1, bytes), *now = calloc (1, bytes);
  DP_CHECK (was && now);
  if (was && now)
    {
      dp_resamp_get_state (r, was);
      DP_CHECK (dp_resamp_get_actual_rate (r) == actual);
      dp_resamp_get_state (r, now);
      DP_CHECK (dp_resamp_state_bytes (r) == bytes
                && memcmp (was, now, bytes) == 0);
      DP_CHECK (dp_resamp_set_state (r, was) == DP_OK
                && dp_resamp_get_actual_rate (r) == actual);
    }
  free (was);
  free (now);
  uint64_t nin = 0, nout = 0;
  while (nin < N)
    {
      nout += dp_resamp_execute (r, in, BLOCK, out, 4 * BLOCK);
      nin += dp_resamp_consumed (r);
    }
  /* The phase is the fraction of the next input interpolating, of the next
     output decimating. */
  const double frac = dp_nco_word_to_norm (r->phase) - from;
  const double x    = (double)nin + (r->upsample ? frac : 0.0);
  const double y    = (double)nout + (r->upsample ? 0.0 : frac);
  const double miss = fabs (x * actual - y), miss_asked = fabs (x * asked - y);
  printf ("  §25 %s: %.0f outputs, off by %.1e at the actual rate, %.1e at "
          "the one asked for\n",
          what, y, miss, miss_asked);
  DP_CHECK_MSG (miss < 1e-8, what);
  if (cut)
    DP_CHECK_MSG (miss_asked > 1e-5, what);
  else
    DP_CHECK_MSG (actual == asked, what);
}

static void
the_actual_rate_is_the_one_it_counts_by (void)
{
  static const struct
  {
    double      rate;
    int         cut;
    const char *what;
  } rows[] = { { 0.3, 1, "decimating, 0.3" },
               { 0.91, 1, "decimating, 0.91" },
               { 1.37, 1, "interpolating, 1.37" },
               { 3.0, 1, "interpolating, 3" },
               { 1.0, 0, "rate 1" },
               { 0.25, 0, "a power of two, 0.25" },
               { 2.0, 0, "a power of two, 2" } };
  for (size_t k = 0; k < sizeof rows / sizeof rows[0]; k++)
    {
      dp_resamp_state_t *r = dp_resamp_create (rows[k].rate);
      DP_CHECK (r != NULL);
      if (!r)
        return;
      one_actual_rate (r, rows[k].what, rows[k].cut);
      /* On from the phase that run left: the same side of 1, then across. */
      DP_CHECK (dp_resamp_set_rate (r, rows[k].rate < 1.0 ? 0.7 : 1.7)
                == DP_OK);
      one_actual_rate (r, "after set_rate(), the same side", 1);
      DP_CHECK (dp_resamp_set_rate (r, rows[k].rate < 1.0 ? 1.1 : 0.9)
                == DP_OK);
      one_actual_rate (r, "after set_rate(), across 1", 1);
      dp_resamp_destroy (r);
    }
  /* A rate the step cannot hold: one input an output, either way. */
  static const double zero[] = { 1e-10, 1e10 };
  for (int k = 0; k < 2; k++)
    {
      dp_resamp_state_t *r = dp_resamp_create (zero[k]);
      DP_CHECK (r != NULL);
      if (!r)
        return;
      float _Complex x[64] = { 0 }, y[128];
      DP_CHECK (dp_resamp_execute (r, x, 64, y, 128) == 64);
      DP_CHECK (dp_resamp_get_actual_rate (r) == 1.0);
      dp_resamp_destroy (r);
    }
}

/* ── §23 — a decimated output is the sum the bank says it is ─────────────
 *
 * A bank of 19 taps runs a vector loop of its own; every other tap count runs
 * the scalar one. Both are held here to a model neither shares code with.
 *
 * Exact, in 64-bit integers: input i has phase word (i inc) mod 2^32 and
 * falls in output interval (i inc) >> 32, inc being the integer part of
 * rate 2^32. So the count, the inputs taken and the phase word are known after
 * every call, under uneven input blocks and output rooms.
 *
 * Bounded: input i adds x r h[arm][NT - 1 - j] to output (interval + j), for
 * each tap j. The model sums that in double, and |x r h| beside it. An output
 * of n inputs is a float sum of at most n products and NT partial sums. A
 * product carries three roundings (r to float, x r, times h), so the sum is
 * within (n + NT + 3) u of the exact one times the sum of |x r h|, u = 2^-24,
 * in any order (Higham, Accuracy and Stability of Numerical Algorithms, 3.1);
 * one more u covers the second-order terms.
 *
 * The banks are custom ones too, so under ASan this is also the proof that
 * neither loop reads past a caller's bank: *last_arm is set when the phase
 * reached the last arm (a rate of 1/2 reads two arms only). */
static int
decim_is_the_banks_sum (double rate, size_t np, size_t nt, const float *bank,
                        double *worst, int *last_arm)
{
  enum
  {
    L   = 6000,
    CAP = 6100
  };
  int                ok = 0;
  dp_resamp_state_t *v  = dp_resamp_create_custom (np, nt, bank, rate);
  float _Complex    *x  = calloc (L, sizeof *x);
  float _Complex    *y  = calloc (CAP, sizeof *y);
  double            *yr = calloc (CAP + 64, sizeof *yr);
  double            *yi = calloc (CAP + 64, sizeof *yi);
  double            *ar = calloc (CAP + 64, sizeof *ar);
  double            *ai = calloc (CAP + 64, sizeof *ai);
  double            *n  = calloc (CAP + 64, sizeof *n);
  *worst                = -1.0;
  if (v && x && y && yr && yi && ar && ai && n && nt < 64)
    {
      const uint64_t inc = (uint64_t)(rate * 4294967296.0);
      uint32_t       rng = 3970u;
      for (size_t i = 0; i < L; i++)
        {
          /* Two statements: the order of two draws in one call's arguments is
             the compiler's. */
          const float re     = (float)(2.0 * dp_uni (&rng) - 1.0);
          const float im     = (float)(2.0 * dp_uni (&rng) - 1.0);
          x[i]               = CMPLXF (re, im);
          const uint64_t at  = (uint64_t)i * inc;
          const size_t   arm = (size_t)((at & 0xffffffffu) * np >> 32);
          const size_t   k0  = (size_t)(at >> 32);
          const double   xr  = (double)crealf (x[i]) * rate;
          const double   xi  = (double)cimagf (x[i]) * rate;
          *last_arm |= arm == np - 1;
          for (size_t j = 0; j < nt; j++)
            {
              const double h = (double)bank[arm * nt + nt - 1 - j];
              yr[k0 + j] += xr * h;
              yi[k0 + j] += xi * h;
              ar[k0 + j] += fabs (xr * h);
              ai[k0 + j] += fabs (xi * h);
              n[k0 + j] += 1.0;
            }
        }
      size_t in = 0, ny = 0;
      ok = 1;
      for (size_t c = 0; in < L && ok; c++)
        {
          const size_t want = 1 + (c * 37) % 211, room = 1 + (c * 53) % 173;
          const size_t m    = want < L - in ? want : L - in;
          const size_t w    = dp_resamp_execute (v, x + in, m, y + ny, room);
          const size_t took = dp_resamp_consumed (v);
          in += took;
          ny += w;
          ok = took <= m && (took == m || w == room)
               && ny == (size_t)(((uint64_t)in * inc) >> 32)
               && v->phase == (uint32_t)((uint64_t)in * inc);
        }
      ok = ok && ny > 40;
      for (size_t k = 0; ok && k < ny; k++)
        {
          const double b = (n[k] + (double)nt + 4.0) * ldexp (1.0, -24);
          *worst         = fmax (
              *worst,
              fmax (fabs ((double)crealf (y[k]) - yr[k]) / (b * ar[k]),
                    fabs ((double)cimagf (y[k]) - yi[k]) / (b * ai[k])));
        }
      ok = ok && *worst >= 0.0 && *worst <= 1.0;
    }
  free (n);
  free (ai);
  free (ar);
  free (yi);
  free (yr);
  free (y);
  free (x);
  dp_resamp_destroy (v);
  return ok;
}

/* A state saved with both register sets running resumes. The scalar loop
   leaves its delay line, decim_tfd, non-zero between calls, and so does a
   blob from 0.92.0 at 19 taps; the 19-tap loop folds it into decim_iad and
   leaves it zero, so no round trip of its own carries one. Under zero input
   output k is iad[k] + tfd[k], then 0: small integers, so exact. A few
   inputs a call and room for one output, so the fold is crossed again and
   again. Sabotage: skip adding decim_tfd, or skip clearing it -> red. */
static int
decim_resumes_a_running_delay_line (size_t nt)
{
  enum
  {
    NP = 64,
    L  = 90
  };
  static const float zeros[NP * 20];
  int                ok   = nt <= 20;
  dp_resamp_state_t *a    = dp_resamp_create_custom (NP, nt, zeros, 0.37);
  dp_resamp_state_t *b    = dp_resamp_create_custom (NP, nt, zeros, 0.37);
  void              *blob = a ? malloc (dp_resamp_state_bytes (a)) : NULL;
  float _Complex want[L] = { 0 }, x[L] = { 0 }, y[L];
  size_t n = 0, in = 0;
  if (ok && a && b && blob)
    {
      for (size_t t = 0; t < nt; t++)
        {
          const float k   = (float)t;
          a->decim_iad[t] = CMPLXF (1.0f + k, -2.0f * (k + 3.0f));
          want[t]         = a->decim_iad[t];
          if (t + 1 < nt)
            {
              a->decim_tfd[t] = CMPLXF (100.0f * (k + 1.0f), 1000.0f + k);
              want[t] += a->decim_tfd[t];
            }
        }
      dp_resamp_get_state (a, blob);
      ok = dp_resamp_set_state (b, blob) == DP_OK;
      while (ok && in < L)
        {
          const size_t m = L - in < 4 ? L - in : 4;
          n += dp_resamp_execute (b, x + in, m, y + n, 1);
          ok = dp_resamp_consumed (b) > 0;
          in += dp_resamp_consumed (b);
        }
      ok = ok && n > nt;
      for (size_t k = 0; ok && k < n; k++)
        ok = y[k] == want[k];
    }
  else
    ok = 0;
  free (blob);
  dp_resamp_destroy (b);
  dp_resamp_destroy (a);
  return ok;
}

/* ── §24 — the exact sequence of steps under a steered rate ──────────────
 *
 * §23 holds a decimator to its phase word. test_dp_air.c holds the
 * free-running step up and down, and the steered port's end position at a
 * constant rate next to 1. This holds the steered port output by output, at
 * rates away from 1 and while the rate moves, as the timing loops drive it.
 *
 * The rule, written out in 64-bit integers. Time is counted in input
 * intervals with 32 bits of fraction. An output is at P, the first at 0: its
 * arm is the fraction's top bits, and it reads the P >> 32 inputs taken so
 * far. Then P grows by the step, which for a rate of p / q is 2^32 q / p with
 * the fraction dropped. Nothing dropped is carried on. Each step has the rate
 * of the input on offer, and an output is due while P >> 32 is that input's
 * index.
 *
 * One tap a bank, and arm a's tap is a + 1. Input k is 1 + j (k + 1). So an
 * output is (a + 1) (1 + j newest), which names its arm and its input in
 * integers under 2^24: exact in float on every machine.
 *
 * The three wrong rules a change could bring are run through the same
 * comparison and must each be told apart: the step rounded, the dropped part
 * carried into the next step, and the step one unit long. */
enum
{
  STEP_RULE,  /* truncate, then accumulate */
  STEP_ROUND, /* control: round the step */
  STEP_CARRY, /* control: carry what truncating dropped */
  STEP_LONG,  /* control: one unit too long */
  STEP_KINDS,
  STEP_NP = 64
};

typedef struct
{
  uint32_t p, q; /* the rate is p / q */
} step_ratio_t;

typedef struct
{
  int      kind;
  uint64_t at; /* P */
  double   rem;
} step_model_t;

static void
step_advance (step_model_t *m, step_ratio_t r)
{
  const uint64_t num = (uint64_t)r.q << 32, left = num % r.p;
  m->at += num / r.p;
  if (m->kind == STEP_ROUND)
    m->at += 2u * left >= r.p;
  if (m->kind == STEP_LONG)
    m->at += 1u;
  if (m->kind == STEP_CARRY)
    {
      m->rem += (double)left / (double)r.p;
      if (m->rem >= 1.0)
        {
          m->rem -= 1.0;
          m->at += 1u;
        }
    }
}

/* What the output at P must be. */
static int
step_output_is (const step_model_t *m, float _Complex y)
{
  const uint32_t tap = (uint32_t)((m->at & 0xffffffffu) * STEP_NP >> 32) + 1u;
  const uint64_t newest = m->at >> 32;
  return crealf (y) == (float)(newest ? tap : 0u)
         && cimagf (y) == (float)(tap * newest);
}

static dp_resamp_state_t *
step_resampler (double rate)
{
  float bank[STEP_NP];
  for (int a = 0; a < STEP_NP; a++)
    bank[a] = (float)(a + 1);
  return dp_resamp_create_custom (STEP_NP, 1, bank, rate);
}

/* The steered port about a base rate of 1, the rate moving on to the next of
   r[] every hold inputs: the block call with its positions, or one input a
   call with the arm it read. */
static int
steered_steps_are (const step_ratio_t *r, size_t nr, size_t hold, int push,
                   int kind)
{
  enum
  {
    L    = 60000,
    ROOM = 1024
  };
  dp_resamp_state_t *v    = step_resampler (1.0);
  float _Complex    *x    = malloc (L * sizeof *x);
  double            *ctrl = malloc (L * sizeof *ctrl);
  float _Complex y[ROOM];
  double       pos[ROOM];
  uint32_t     arm[ROOM];
  step_model_t m  = { kind, 0u, 0.0 };
  int          ok = v && x && ctrl;
  for (size_t i = 0; ok && i < L; i++)
    {
      const step_ratio_t now = r[i / hold % nr];
      x[i]                   = CMPLXF (1.0f, (float)(i + 1));
      ctrl[i]                = (double)now.p / (double)now.q - 1.0;
    }
  for (size_t in = 0, c = 0; ok && in < L; c++)
    {
      const size_t want = push ? 1 : 1 + (c * 37) % 211;
      const size_t give = want < L - in ? want : L - in;
      size_t       n = 0, k = 0;
      if (push)
        n = dp_resamp_execute_ctrl_push_pair (v, x[in], ctrl[in], y, NULL, arm,
                                              ROOM);
      else
        n = dp_resamp_execute_ctrl_pos (v, x + in, ctrl + in, give, y, pos,
                                        ROOM);
      for (size_t i = in; ok && i < in + give; i++)
        for (; ok && m.at >> 32 == i; k++)
          {
            ok = k < n && step_output_is (&m, y[k]);
            if (ok && push)
              ok = arm[k] == (uint32_t)m.at >> 26; /* 64 arms */
            else if (ok)
              ok = pos[k] == ldexp ((double)m.at, -32) - 1.0 - (double)in;
            step_advance (&m, r[i / hold % nr]);
          }
      in += give;
      ok = ok && k == n && v->ctrl_phase == (uint32_t)m.at
           && v->ctrl_debt == (m.at >> 32) - in;
    }
  free (ctrl);
  free (x);
  dp_resamp_destroy (v);
  return ok;
}

static void
the_steered_steps_are_the_rules (void)
{
  /* Each step drops more than half a unit, so rounding, carrying and
     dropping all give different words. */
  static const step_ratio_t r[]
      = { { 13, 10 },    { 9, 11 }, { 1009, 1000 }, { 11, 24 },
          { 997, 1000 }, { 7, 3 },  { 5, 14 } };
  /* These drop nothing. */
  static const step_ratio_t whole[] = { { 1, 1 }, { 2, 1 }, { 1, 2 } };
  enum
  {
    N = sizeof r / sizeof *r
  };
  for (size_t i = 0; i < N; i++)
    DP_CHECK (2u * (((uint64_t)r[i].q << 32) % r[i].p) > r[i].p);

  for (int push = 0; push < 2; push++)
    {
      for (int kind = 0; kind < STEP_KINDS; kind++)
        {
          const int is = kind == STEP_RULE;
          for (size_t i = 0; i < N; i++)
            DP_CHECK_MSG (steered_steps_are (&r[i], 1, 1, push, kind) == is,
                          "§24 a steady steer's steps are the rule's");
          DP_CHECK_MSG (steered_steps_are (r, N, 5, push, kind) == is,
                        "§24 a moving steer's steps are the rule's");
        }
      for (size_t i = 0; i < sizeof whole / sizeof *whole; i++)
        DP_CHECK (steered_steps_are (&whole[i], 1, 1, push, STEP_RULE));
    }
}

/* §26: the room a block is said to need is what it needs. Two resamplers get
   the same blocks, one with exactly that room and one with plenty: the same
   samples and all the input taken. The control: one place fewer, and a block
   above rate 1 leaves input behind. */
static int
the_room_a_block_needs (void)
{
  static const double rates[]
      = { 1e-4, 0.1,       0.25, 0.37,  0.5, 0.9, 0.9999999,
          1.0,  1.0000001, 1.3,  1.711, 2.0, 4.0, 37.3 };
  static const size_t n[] = { 5000, 1, 0, 1, 2, 3, 7, 64, 1001, 4999, 5000 };
  enum
  {
    LONG = 5000
  };
  float _Complex *in = malloc (LONG * sizeof *in);
  DP_REQUIRE (in != NULL);
  for (size_t i = 0; i < LONG; i++)
    in[i] = CMPLXF ((float)cos (0.013 * (double)i),
                    (float)sin (0.0071 * (double)i));
  for (size_t k = 0; k < sizeof rates / sizeof *rates; k++)
    {
      dp_resamp_state_t *a = dp_resamp_create (rates[k]);
      dp_resamp_state_t *b = dp_resamp_create (rates[k]);
      DP_REQUIRE (a && b);
      const size_t    cap = dp_resamp_execute_max_out (a, LONG);
      float _Complex *ya  = malloc ((cap + 1) * sizeof *ya);
      float _Complex *yb  = malloc ((cap + 64) * sizeof *yb);
      DP_REQUIRE (ya && yb);
      for (size_t j = 0; j < sizeof n / sizeof *n; j++)
        {
          const size_t c = dp_resamp_execute_max_out (a, n[j]);
          DP_CHECK (c <= cap && (c == 0) == (n[j] == 0));
          const size_t ga = dp_resamp_execute (a, in, n[j], ya, c);
          const size_t gb = dp_resamp_execute (b, in, n[j], yb, cap + 64);
          DP_CHECK (dp_resamp_consumed (a) == n[j]);
          DP_CHECK (ga == gb && c <= gb + 2);
          DP_CHECK (memcmp (ya, yb, (ga < gb ? ga : gb) * sizeof *ya) == 0);
        }
      if (rates[k] > 1.0)
        {
          dp_resamp_reset (a);
          DP_CHECK (dp_resamp_execute (a, in, LONG, ya, cap - 1) == cap - 1);
          DP_CHECK (dp_resamp_consumed (a) < LONG);
        }
      free (ya);
      free (yb);
      dp_resamp_destroy (a);
      dp_resamp_destroy (b);
    }
  free (in);

  /* Lengths whose count needs more than 64 bits on the way: exact where it
     fits, SIZE_MAX where it does not, never a small wrapped number. */
#if SIZE_MAX > UINT32_MAX
  {
    static const size_t big[]
        = { (size_t)1 << 32, ((size_t)1 << 32) + 1, (size_t)1 << 40 };
    dp_resamp_state_t *one = dp_resamp_create (1.0);
    dp_resamp_state_t *two = dp_resamp_create (2.0);
    dp_resamp_state_t *hlf = dp_resamp_create (0.5);
    DP_REQUIRE (one && two && hlf);
    for (size_t j = 0; j < sizeof big / sizeof *big; j++)
      {
        const size_t m = big[j];
        DP_CHECK (dp_resamp_execute_max_out (one, m) == m);
        DP_CHECK (dp_resamp_execute_max_out (two, m) == 2 * m);
        const size_t h = dp_resamp_execute_max_out (hlf, m);
        DP_CHECK (h >= m / 2 && h <= m / 2 + 2);
      }
    DP_CHECK (dp_resamp_execute_max_out (two, SIZE_MAX) == SIZE_MAX);
    dp_resamp_destroy (one);
    dp_resamp_destroy (two);
    dp_resamp_destroy (hlf);
  }
#endif
  return 0;
}

/* The room a steered block needs, from the size call for one control. It has
 * to hold from any phase, so it is asked once, before the stream, and every
 * block is given just that. The block is taken whole, and the answer is at
 * most two more than it writes. After a push that found its output full, whose
 * sample is still to be served, it is asked again. A control that moves inside
 * the block is test_Resampler_core.c's.
 *
 * Sabotage: the control left out of ctrl_step_words() -> red; ctrl_ahead left
 * out -> red; ctrl_room() without its one more -> red. */
static int
the_room_a_steered_block_needs (void)
{
  enum
  {
    B    = 257,
    CAP  = 8 * B,
    RUNS = 60
  };
  const double    rates[] = { 0.3, 1.0, 1.711, 4.0 };
  float _Complex *in      = malloc (B * sizeof *in);
  float _Complex *out     = malloc (CAP * sizeof *out);
  double         *ctrl    = malloc (B * sizeof *ctrl);
  DP_REQUIRE (in != NULL && out != NULL && ctrl != NULL);
  uint32_t rng = 2660u;
  for (size_t r = 0; r < sizeof rates / sizeof rates[0]; r++)
    {
      dp_resamp_state_t *s = dp_resamp_create (rates[r]);
      DP_REQUIRE (s != NULL);
      const double fixed = 3.0 * dp_uni (&rng) - 0.29;
      size_t       cut = 0, loose = 0;
      DP_CHECK (dp_resamp_execute_ctrl_push_max_out (s, 0, 1.0) == 0);
      const size_t room = dp_resamp_execute_ctrl_push_max_out (s, B, fixed);
      DP_REQUIRE (room <= CAP);
      for (int k = 0; k < RUNS; k++)
        {
          for (size_t i = 0; i < B; i++)
            {
              in[i]   = (float)dp_uni (&rng);
              ctrl[i] = fixed;
            }
          const size_t wrote
              = dp_resamp_execute_ctrl (s, in, ctrl, B, out, room);
          cut += dp_resamp_consumed (s) != B;
          loose += room > wrote + 2u;
        }
      DP_CHECK (cut == 0);
      DP_CHECK (loose == 0);
      /* One control, a sample pushed ahead of it: one input more. */
      dp_resamp_execute_ctrl_push (s, 1.0f, 0.0, out, 0);
      for (size_t i = 0; i < B; i++)
        ctrl[i] = 0.5;
      dp_resamp_execute_ctrl (s, in, ctrl, B, out,
                              dp_resamp_execute_ctrl_push_max_out (s, B, 0.5));
      DP_CHECK (dp_resamp_consumed (s) == B);
      dp_resamp_destroy (s);
    }
  free (in);
  free (out);
  free (ctrl);
  return 0;
}

/* dp_resamp_execute_ctrl() at one control for the whole block. */
static size_t
mix_ctrl (dp_resamp_state_t *s, const float _Complex *x, size_t n, double c,
          float _Complex *y, size_t room)
{
  static double ctrl[2000];
  DP_REQUIRE_EXIT (n <= 2000, "a block of %zu", n);
  for (size_t i = 0; i < n; i++)
    ctrl[i] = c;
  return dp_resamp_execute_ctrl (s, x, ctrl, n, y, room);
}

/* `_consumed()` after any mix of calls. Sabotage: dp__resamp_owes() answers 0;
   a push does not set the count; a push without room sets 1. */
static void *
mix_create (double rate, int matched)
{
  (void)matched;
  return dp_resamp_create (rate);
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
      return dp_resamp_execute (s, x, n, y, room);
    case 1:
      return mix_ctrl (s, x, n, c, y, room);
    case 2:
      return dp_resamp_execute_ctrl_push (s, *x, c, y, room);
    case 3:
      return dp_resamp_execute_ctrl_push_pos (s, *x, c, y, cu, room);
    default:
      return dp_resamp_execute_ctrl_push_pair (s, *x, c, y, dy, arm, room);
    }
}
static size_t
mix_room (void *s, int kind, size_t n, double c)
{
  return kind == 0 ? dp_resamp_execute_max_out (s, n)
                   : dp_resamp_execute_ctrl_push_max_out (s, n, c);
}
static void
mix_destroy (void *s)
{
  dp_resamp_destroy (s);
}
static size_t
mix_consumed (const void *s)
{
  return dp_resamp_consumed (s);
}
static void
mix_reset (void *s)
{
  dp_resamp_reset (s);
}
static size_t
mix_state_bytes (const void *s)
{
  return dp_resamp_state_bytes (s);
}
static void
mix_get_state (const void *s, void *blob)
{
  dp_resamp_get_state (s, blob);
}
static int
mix_set_state (void *s, const void *blob)
{
  return dp_resamp_set_state (s, blob);
}
static void
test_consumed_after_any_call (void)
{
  static const dp_consumed_ops_t ops = { "dp_resamp",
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
                                         5,
                                         1,
                                         0,
                                         0.0,
                                         1.4,
                                         0.05,
                                         2.7 };
  dp_consumed_mix_test (&ops);
}

/* A caller who ignored a push's loss and goes on with blocks, each from where
   the last one stopped, gets to the end. Sabotage: dp_resamp_consumed()
   answers 0 for a block too while an output is owed. */
static void
test_blocks_go_on_after_a_lost_output (void)
{
  enum
  {
    N = 1000
  };
  static const double rates[] = { 0.7, 2.7 };
  float _Complex     *x       = calloc (N, sizeof *x);
  float _Complex y[100];
  DP_REQUIRE_EXIT (x != NULL, "no memory");
  for (size_t k = 0; k < sizeof rates / sizeof *rates; k++)
    {
      dp_resamp_state_t *s = dp_resamp_create (rates[k]);
      DP_REQUIRE_EXIT (s != NULL, "rate %g", rates[k]);
      (void)dp_resamp_execute_ctrl_push (s, x[0], 0.0, y, 0);
      DP_CHECK (dp_resamp_consumed (s) == 0);
      size_t off = 0, calls = 0;
      for (; off < N && calls < N; calls++)
        {
          (void)dp_resamp_execute (s, x + off, N - off, y, 100);
          off += dp_resamp_consumed (s);
        }
      DP_CHECK (off == N);
      dp_resamp_destroy (s);
    }
  free (x);
}

/* ── §27 — long calls are short calls (doppler#4295) ────────────────────────
 *
 * From a few inputs up, execute() and interp_fill() lay a block of them out
 * before they filter it; the 129-tap bank is longer than that path takes. */
DP_LONG_CALL_TEST (dp_resamp, float _Complex)

/* One fill of @p n outputs against fills of LONG_CALL_PIECE. */
static int
long_fill (dp_resamp_state_t *a, dp_resamp_state_t *b,
           const float _Complex *in, size_t n)
{
  const size_t    sz = dp_resamp_state_bytes (a);
  float _Complex *ya = calloc (n, sizeof *ya), *yb = calloc (n, sizeof *yb);
  unsigned char  *sa = calloc (1, sz), *sb = calloc (1, sz);
  DP_REQUIRE_EXIT (ya && yb && sa && sb, "memory");
  const size_t ca = dp_resamp_interp_fill (a, in, ya, n);
  size_t       cb = 0;
  for (size_t at = 0; at < n; at += LONG_CALL_PIECE)
    cb += dp_resamp_interp_fill (b, in + cb, yb + at,
                                 n - at < LONG_CALL_PIECE ? n - at
                                                          : LONG_CALL_PIECE);
  dp_resamp_get_state (a, sa);
  dp_resamp_get_state (b, sb);
  const int ok = ca == cb && memcmp (ya, yb, n * sizeof *ya) == 0
                 && memcmp (sa, sb, sz) == 0;
  free (ya);
  free (yb);
  free (sa);
  free (sb);
  dp_resamp_destroy (a);
  dp_resamp_destroy (b);
  return ok;
}

static void
test_long_calls (void)
{
  enum
  {
    ARMS = 8
  };
  static const double rates[] = { 1.0, 1.3, 2.0, 3.7 };
  static float        bank[ARMS * 129];
  static float _Complex x[2000];
  uint32_t rng = 4295u;
  long_call_fill (bank, LONG_CALL_COUNT (bank), &rng);
  long_call_fill ((float *)x, 2u * LONG_CALL_COUNT (x), &rng);
  for (size_t t = 0; t < LONG_CALL_COUNT (LONG_CALL_TAPS); t++)
    for (size_t k = 0; k < LONG_CALL_COUNT (rates); k++)
      for (size_t l = 0; l < LONG_CALL_COUNT (LONG_CALL_N); l++)
        {
          const size_t taps = LONG_CALL_TAPS[t], n = LONG_CALL_N[l];
#define FRESH() dp_resamp_create_custom (ARMS, taps, bank, rates[k])
          for (size_t r = 0; r < LONG_CALL_COUNT (LONG_CALL_ROOM); r++)
            DP_CHECK_MSG (
                dp_resamp_long_call (FRESH (), FRESH (), x, n, 1,
                                     LONG_CALL_ROOM[r]),
                long_call_name (taps, rates[k], n, 1, LONG_CALL_ROOM[r]));
          DP_CHECK_MSG (long_fill (FRESH (), FRESH (), x, n),
                        long_call_name (taps, rates[k], n, 0, 0));
#undef FRESH
        }
}

/* dp__resamp_pushes_until() against the pushes themselves (#4302): the k-th
 * output comes from the push it names and from none before, for a decimator,
 * an interpolator and every state a run of changing controls leaves, a push
 * without room for what it makes included: outputs then come no sooner.
 *
 * Sabotage: the samples loaded ahead left out, the steps of the outputs before
 * it left out, or the words of a step taken without the control -> red. */
static int
the_pushes_until_an_output (void)
{
  static const double rates[] = { 0.004, 0.11, 0.25, 0.5, 0.73, 1.0, 1.7 };
  uint32_t            rng     = 4302u;
  float _Complex y[8];
  for (size_t r = 0; r < sizeof rates / sizeof *rates; r++)
    {
      dp_resamp_state_t *s = dp_resamp_create (rates[r]);
      DP_REQUIRE (s != NULL);
      size_t seen = 0;
      for (int t = 0; t < 2000; t++)
        {
          const double ctrl  = 0.3 * rates[r] * (dp_uni (&rng) - 0.5);
          const size_t k     = 1 + (size_t)(dp_uni (&rng) * 4);
          const int    tight = t % 8 == 7; /* room for one output a push */
          const size_t until = dp__resamp_pushes_until (s, k, ctrl);
          size_t       got = 0, pushes = 0, before = 0;
          while (got < k)
            {
              before = got;
              got += dp_resamp_execute_ctrl_push (s, 1.0f, ctrl, y,
                                                  tight ? 1 : 8);
              pushes++;
            }
          const int as_said = tight ? pushes >= until : pushes == until;
          if (!as_said || before >= k)
            {
              printf ("  rate %g, turn %d: output %zu at push %zu, said %zu\n",
                      rates[r], t, k, pushes, until);
              break;
            }
          seen++;
        }
      DP_CHECK (seen == 2000);
      dp_resamp_destroy (s);
    }
  return 0;
}

int
main (void)
{
  test_long_calls ();

  /* ---- create / destroy ---- */
  dp_resamp_state_t *r = dp_resamp_create (1.0);
  DP_CHECK (r != NULL);
  if (!r)
    return 1;

  /* ---- properties ---- */
  DP_CHECK (dp_resamp_get_rate (r) == 1.0);
  DP_CHECK (dp_resamp_get_num_phases (r) == 4096);
  DP_CHECK (dp_resamp_get_num_taps (r) == 19);

  /* ---- set_rate preserves phase ---- */
  dp_resamp_set_rate (r, 2.0);
  DP_CHECK (dp_resamp_get_rate (r) == 2.0);

  /* ---- reset: zeroes phase/delay, preserves rate ---- */
  dp_resamp_reset (r);
  DP_CHECK (dp_resamp_get_rate (r) == 2.0); /* rate must survive reset */

  dp_resamp_destroy (r);

  /* Buffers shared by the count checks and the execute_ctrl check below. */
  static const size_t N = 64;
  size_t              n;
  float _Complex in[64], out[64];

  /* ---- R == 1 is a ONE-ARM ALL-PASS, not a pass-through ----
     Every sample gets filtered; there is no short-circuit.  At unity the
     step is one whole period, which is 0 in a phase word, so the
     accumulator never advances, ONE arm is used forever, and the path is
     that arm: a pure delay.

     The invariant is flat |H| and CONSTANT group delay -- not out == in,
     which is what the deleted memcpy used to provide and what this test
     used to assert.  Constancy is asserted against the MEAN, and the mean
     against dp_resamp_get_delay(): the prototype's centre plus the one input
     the pipeline holds back, 10.5 for the built-in bank. Both entry points
     read the same value (the push form once loaded on entry and sat one
     sample apart; that was the gh-fix the header's push-form note records,
     and this is the gate that would see it return). Until the accessor
     existed this was pinned only at literals, 8 to 12.

     Group delay by adjacent-frequency phase differencing, so there is
     nothing to unwrap.  Thresholds come from the bank's own design (a 60 dB
     Kaiser ripples ~1e-3), not an arbitrary epsilon; a wrong accumulator
     gives a 0.1-0.5 sample sawtooth, two orders clear. */
  for (int use_ctrl = 0; use_ctrl < 2; use_ctrl++)
    {
      static float _Complex y[8 * GATE_N];
      const double df = 0.005;
      double       dly[8], worst_h = 0.0, mean = 0.0;
      for (int k = 0; k < 8; k++)
        {
          double f = 0.04 * (k + 1);
          double _Complex h[2];
          for (int s = 0; s < 2; s++)
            {
              double fs = f + (s ? df / 2 : -df / 2);
              size_t t
                  = gate_run (1.0, fs, use_ctrl, y, sizeof y / sizeof y[0]);
              DP_CHECK (t == (size_t)GATE_N); /* unity is 1:1, every sample */
              h[s]
                  = gate_project (y + GATE_SKIP, t - GATE_SKIP, fs, GATE_SKIP);
            }
          double m = 0.5 * (cabs (h[0]) + cabs (h[1]));
          if (fabs (m - 1.0) > worst_h)
            worst_h = fabs (m - 1.0);
          dly[k] = -carg (h[1] * conj (h[0])) / (2.0 * M_PI * df);
          mean += dly[k] / 8.0;
        }
      double spread = 0.0;
      for (int k = 0; k < 8; k++)
        if (fabs (dly[k] - mean) > spread)
          spread = fabs (dly[k] - mean);
      DP_TEST_ERR ("  R==1 all-pass %s: |H| dev %.3e, delay %.4f +/- %.3e\n",
                   use_ctrl ? "ctrl" : "free", worst_h, mean, spread);
      DP_CHECK (worst_h < 5e-3); /* all-pass */
      DP_CHECK (spread < 2e-2);  /* PURE delay: no frequency dependence */
      /* and it is the one the accessor states, to a twentieth of a sample
         (the differencing itself is good to ~6e-3 here) */
      dp_resamp_state_t *ref = dp_resamp_create (1.0);
      DP_CHECK (ref != NULL);
      DP_CHECK (fabs (mean - dp_resamp_get_delay (ref)) < 0.05);
      dp_resamp_destroy (ref);
    }

  /* ---- §3b: dp_resamp_execute()'s delay below unity is its accessor's ----
     The free form decimates there through the transposed form, at the
     OUTPUT rate, so its delay is (centre - 1) output samples, 8.5 / rate
     input samples for the built-in bank, not the interpolating structure's
     10.5 input samples (which the ctrl and push forms keep at every rate):
     the async DSSS receiver's hand-off, reading the decimator's timeline
     through dp_resamp_get_delay(), landed 1.2 to 6.5 input samples off.
     Measured here on the output timeline itself: a slow tone x[i] = e^{j 2 pi
     f i}, whose output k sits at input index k / rate - delay, so the delay is
     the phase of y[k] e^{-j 2 pi f k/rate} over 2 pi f. Sabotage, red: return
     dp_resamp_get_delay() on this path (all four ratios). */
  {
    static const double rates[] = { 0.90998, 0.80078, 0.66732, 0.50049 };
    const size_t        n       = 60000;
    const double        f       = 0.003; /* cycles per input sample */
    float _Complex     *x       = malloc (n * sizeof *x);
    float _Complex     *y       = malloc (n * sizeof *y);
    DP_REQUIRE (x && y);
    for (size_t i = 0; i < n; i++)
      x[i] = (float _Complex)cexp (I * 2.0 * M_PI * f * (double)i);
    for (size_t k = 0; k < sizeof rates / sizeof rates[0]; k++)
      {
        dp_resamp_state_t *r = dp_resamp_create (rates[k]);
        DP_REQUIRE (r != NULL);
        const size_t ny     = dp_resamp_execute (r, x, n, y, n);
        double _Complex acc = 0.0;
        for (size_t j = 1000; j + 1000 < ny; j++)
          acc += (double _Complex)y[j]
                 * cexp (-I * 2.0 * M_PI * f * (double)j / rates[k]);
        const double d = -carg (acc) / (2.0 * M_PI * f);
        DP_TEST_ERR ("  decimator at %.5f: delay %.4f, accessor %.4f\n",
                     rates[k], d, dp_resamp_get_execute_delay (r));
        DP_CHECK (fabs (d - dp_resamp_get_execute_delay (r)) < 0.02);
        dp_resamp_destroy (r);
      }
    free (y);
    free (x);
  }

  /* ---- a resampled pure tone must still be a pure tone ----
     THE gate for the accumulator.  Running the decimator's accumulator on
     the interpolator's structure reads -12 to -17 dB here; the correct rule
     reads -70 to -75.  The bound sits between them with an order of margin
     on both sides.  Exact rates (0.5, 1.0) need no interpolation at all and
     land near -145, so they are covered by the same bound. */
  {
    static const double gate_rates[]
        = { 0.5, 0.6, 0.8, 0.95, 1.0, 1.05, 1.25, 1.5, 2.0, 3.0 };
    for (size_t k = 0; k < sizeof gate_rates / sizeof gate_rates[0]; k++)
      for (int use_ctrl = 0; use_ctrl < 2; use_ctrl++)
        {
          double evm = gate_tone_evm_db (gate_rates[k], use_ctrl);
          if (!(evm < -60.0))
            DP_TEST_ERR ("  tone purity rate=%.2f %s: %.1f dB\n",
                         gate_rates[k], use_ctrl ? "ctrl" : "free", evm);
          DP_CHECK (evm < -60.0);
        }
  }

  /* ---- 2x decimation: output count ---- */
  r = dp_resamp_create (0.5);
  DP_CHECK (r != NULL);
  if (!r)
    return 1;

  float _Complex in2[128], out2[64];
  for (size_t i = 0; i < 128; i++)
    in2[i] = CMPLXF (1.0f, 0.0f);

  n = dp_resamp_execute (r, in2, 128, out2, 64);
  /* expect ~64 output samples (allow filter startup delay) */
  DP_CHECK (n >= 56 && n <= 64);
  dp_resamp_destroy (r);

  /* ---- 2x interpolation: output count ---- */
  r = dp_resamp_create (2.0);
  DP_CHECK (r != NULL);
  if (!r)
    return 1;

  float _Complex in3[64], out3[132];
  for (size_t i = 0; i < 64; i++)
    in3[i] = CMPLXF (1.0f, 0.0f);

  n = dp_resamp_execute (r, in3, 64, out3, 132);
  DP_CHECK (n >= 120 && n <= 132);
  dp_resamp_destroy (r);

  /* ---- execute_ctrl unity rate, zero ctrl ---- */
  r = dp_resamp_create (1.0);
  DP_CHECK (r != NULL);
  if (!r)
    return 1;

  double ctrl[64];
  for (size_t i = 0; i < N; i++)
    {
      in[i]   = CMPLXF (1.0f, 0.0f);
      ctrl[i] = 0.0;
    }
  n = dp_resamp_execute_ctrl (r, in, ctrl, N, out, N);
  DP_CHECK (n == N);
  dp_resamp_destroy (r);

  /* Serializable-state round-trip across rates (decimate, interpolate,
   * non-integer) — bit-exact resume from the handed-off state blob. */
  DP_CHECK (rt_resamp (0.5)); /* decimation: decim_iad/decim_tfd path */
  DP_CHECK (rt_resamp (2.0)); /* interpolation: delay_buf path        */
  DP_CHECK (rt_resamp (0.4)); /* non-integer: fractional phase + ctrl */
  DP_CHECK (forged_head_refused (2.0)); /* each output reads from the head */
  DP_CHECK (forged_head_refused (0.4));

  /* Chunk-invariance of the plain resampler across the same three regimes:
   * single samples, 7, 64, a prime and random splits all reproduce the
   * one-shot call, bit for bit (dp_chunk_inv.h). The cut above moves ONE
   * boundary and hands the state across; this moves every boundary. */
  {
    enum
    {
      CI_L   = 1500,
      CI_CAP = 4096
    };
    static float _Complex ci_in[CI_L];
    for (size_t i = 0; i < (size_t)CI_L; i++)
      {
        double ph = 2.0 * M_PI * 0.031 * (double)i;
        ci_in[i]  = CMPLXF ((float)cos (ph), (float)sin (ph));
      }
    static const double ci_rates[] = { 0.5, 2.0, 0.4, 1.7 };
    for (size_t k = 0; k < sizeof ci_rates / sizeof *ci_rates; k++)
      {
        dp_ci_spec_t spec = {
          .name     = "resamp execute",
          .create   = ci_create,
          .destroy  = ci_destroy,
          .process  = ci_execute,
          .arg      = (void *)&ci_rates[k],
          .in_size  = sizeof (float _Complex),
          .out_size = sizeof (float _Complex),
          .out_cap  = CI_CAP,
        };
        DP_CHECK (dp_chunk_invariance (&spec, ci_in, CI_L) == 0);
      }
  }

  /* Streaming interpolation fill == dp_resamp_execute, and block-invariant
   * (single M-fill == M on-demand 1-fills). pow-2 nphases → exact overflow
   * count. Both the pulse-shaper's steps() and step() paths depend on this. */
  DP_CHECK (eq_interp_fill (8, 4));
  DP_CHECK (eq_interp_fill (4, 17));
  DP_CHECK (eq_interp_fill (16, 3));

  /* Streaming control port: one-input-at-a-time execute_ctrl_push == the block
   * execute_ctrl, for decimation, interpolation, and unity — the property a
   * closed-loop timing/rate tracker relies on to steer the strobe per output.
   */
  /* A composite rate a hair above unity must not stall the load — the
   * boundary a Doppler ramp crosses at closest approach. */
  DP_CHECK (ctrl_near_unity_consumes_input ());

  /* Decimating, unity NEIGHBOURHOOD, and interpolating. The neighbourhood
   * is the part worth spelling out: 1.0 alone is the one rate where the
   * interpolator's and decimator's recurrences coincide, so it cannot
   * distinguish them, and the rates a hair either side of it are where the
   * ctrl accumulator's boundary handling actually lives. 0.923 is the
   * terminal rate a CIC(8) cascade plans at sps = 17.333 -- a real
   * operating point rather than a round number. */
  /* the paired output: decimating, unity, interpolating */
  DP_CHECK (pair_pins (0.4));
  DP_CHECK (pair_pins (1.0));
  DP_CHECK (pair_pins (2.5));
  DP_CHECK (eq_ctrl_push (0.4));
  DP_CHECK (eq_ctrl_push (0.923));
  DP_CHECK (eq_ctrl_push (0.999));
  DP_CHECK (eq_ctrl_push (1.0));
  DP_CHECK (eq_ctrl_push (1.001));
  DP_CHECK (eq_ctrl_push (2.0));
  DP_CHECK (eq_ctrl_push (3.0));

  /* Same neighbourhood, for the position-reporting form. */
  DP_CHECK (eq_ctrl_pos (0.4));
  DP_CHECK (eq_ctrl_pos (0.923));
  DP_CHECK (eq_ctrl_pos (0.999));
  DP_CHECK (eq_ctrl_pos (1.0));
  DP_CHECK (eq_ctrl_pos (1.001));
  DP_CHECK (eq_ctrl_pos (2.0));
  DP_CHECK (eq_ctrl_pos (3.0));

  /* A SINGLE-PHASE bank must select arm 0, not shift by 32.
   *
   * num_phases == 1 gives log2_phases == 0, so get_branch()'s
   * `ph >> (32 - log2_phases)` is a 32-bit shift of a uint32_t -- undefined
   * (C99 6.5.7p3). x86 masks the count to 5 bits, so it returns `ph` itself
   * and indexes bank[ph * num_taps]: a wild read gigabytes past a one-arm
   * bank. Any non-zero phase reaches it, so rate 2.0 (phase_inc = 2^31) is
   * enough -- no other defect required.
   *
   * The real user is wfm_synth's polyphase RRC shaper at sps == 1. There the
   * rate is exactly 1.0, whose own phase_inc conversion was also undefined
   * and yielded 0, pinning `ph` at 0 and hiding this. Fixing either alone
   * turns a silently dead waveform into a segfault, which is why this is
   * pinned independently of that conversion.
   *
   * With one arm and taps {1, 0} the output is just the newest sample. */
  {
    const float        bank1[2] = { 1.0f, 0.0f };
    dp_resamp_state_t *r1       = dp_resamp_create_custom (1, 2, bank1, 2.0);
    DP_CHECK (r1 != NULL);
    if (r1)
      {
        DP_CHECK (r1->num_phases == 1);
        float _Complex in[4] = { 1.0f + 0.0f * I, 2.0f + 0.0f * I,
                                 3.0f + 0.0f * I, 4.0f + 0.0f * I };
        float _Complex out[8];
        size_t used = dp_resamp_interp_fill (r1, in, out, 8);
        DP_CHECK (used <= 4);
        for (size_t i = 0; i < 8; i++)
          {
            /* Every output must be a real dot product over the delay line,
               not whatever lay past the end of a one-arm bank. */
            DP_CHECK (isfinite (crealf (out[i])));
            DP_CHECK (isfinite (cimagf (out[i])));
            DP_CHECK (fabsf (crealf (out[i])) <= 4.0f);
          }
        dp_resamp_destroy (r1);
      }
  }

  /* The phase_inc conversion must survive rate == 1.0.
   *
   * `upsample` is `rate >= 1.0`, so rate == 1.0 takes the DIVIDE branch and
   * computes (uint32_t)(2^32 / 1.0) -- the out-of-range float->unsigned
   * conversion (C99 6.3.1.4). x86 yields 0, which is a phase_inc that never
   * advances. dp_resamp_interp_inputs_needed() reads phase_inc directly and is
   * the observable: at unity rate, N outputs must consume ~N inputs, and a
   * zero increment reports 0 inputs for any N.
   *
   * rate == 1.0 is not a corner: it is the rate ratesync's terminal stage
   * runs at. */
  {
    dp_resamp_state_t *r1 = dp_resamp_create (1.0);
    DP_CHECK (r1 != NULL);
    if (r1)
      {
        size_t need = dp_resamp_interp_inputs_needed (r1, 1000);
        DP_CHECK (need >= 999 && need <= 1000);
        /* Neighbours either side must agree to within a sample -- the
           conversion should be continuous across the branch boundary. */
        dp_resamp_state_t *rlo = dp_resamp_create (0.9999999);
        dp_resamp_state_t *rhi = dp_resamp_create (1.0000001);
        size_t             nlo = dp_resamp_interp_inputs_needed (rlo, 1000);
        size_t             nhi = dp_resamp_interp_inputs_needed (rhi, 1000);
        DP_CHECK (nhi >= 999 && nhi <= 1000);
        DP_CHECK (need >= nhi); /* unity consumes no fewer than faster */
        (void)nlo;
        dp_resamp_destroy (rlo);
        dp_resamp_destroy (rhi);
        dp_resamp_destroy (r1);
      }
  }

  /* ── §10 — the control accumulator names the NEXT output's arm ──────── */
  DP_CHECK (ctrl_acc_names_next_arm (0.7));
  DP_CHECK (ctrl_acc_names_next_arm (0.923));
  DP_CHECK (ctrl_acc_names_next_arm (1.3));
  DP_CHECK (ctrl_acc_names_next_arm (2.5));

  /* ── §11 — one wrap buys one INPUT interval ─────────────────────────── */
  DP_CHECK (ctrl_wrap_is_one_input (0.7));
  DP_CHECK (ctrl_wrap_is_one_input (0.3));

  /* ── §12 — steady where the interval is whole, slewing where it is not ─
     0.5, 1.0 and 0.25 all give an integer 1/rate, so the fraction is exactly
     zero. 0.499 is 0.5 with a residual rate error a loop would have to
     absorb, and its wrap count is predicted rather than merely non-zero. */
  DP_CHECK (ctrl_acc_steady_at_exact_rate (0.5));
  DP_CHECK (ctrl_acc_steady_at_exact_rate (1.0));
  DP_CHECK (ctrl_acc_steady_at_exact_rate (0.25));
  DP_CHECK (ctrl_acc_slews_at_rate_error (0.499));

  /* ── §13 — dc_gain is computed, and a measurement must agree ────────── */
  {
    dp_resamp_state_t *rg = dp_resamp_create (0.5);
    DP_CHECK (rg != NULL);
    if (rg)
      {
        double g = dp_resamp_dc_gain (rg);
        DP_TEST_ERR ("  §13 default Kaiser dc_gain %.6f\n", g);
        DP_CHECK (fabs (g - 1.0) < 1e-3); /* the header's @code says 1.000 */
        dp_resamp_destroy (rg);
      }

    double worst = dc_gain_worst_arm_deviation ();
    DP_TEST_ERR ("  §13 worst arm deviation from arm 0: %.3e\n", worst);
    DP_CHECK (worst >= 0.0
              && worst < 1e-3); /* arm 0 answers for all of them */

    /* Computed vs measured, on the interpolating and the decimating path —
       the latter is where the `rate` pre-scale has to cancel. */
    for (int i = 0; i < 2; i++)
      {
        double             rate = i ? 0.5 : 2.0;
        dp_resamp_state_t *rr   = dp_resamp_create (rate);
        DP_CHECK (rr != NULL);
        if (!rr)
          continue;
        double want = dp_resamp_dc_gain (rr);
        dp_resamp_destroy (rr);
        double got = dc_gain_measured (rate);
        DP_TEST_ERR ("  §13 rate %.2f: computed %.6f, measured %.6f\n", rate,
                     want, got);
        DP_CHECK (fabs (got - want) < 5e-3);
      }

    /* A custom bank answers with its own tap sum, not with 1.0. */
    const float b2[8] = { 0.75f, 1.25f, 0.5f, 1.5f, 0.25f, 1.75f, 1.0f, 1.0f };
    dp_resamp_state_t *rc = dp_resamp_create_custom (4, 2, b2, 1.0);
    DP_CHECK (rc != NULL);
    if (rc)
      {
        DP_CHECK (dp_resamp_dc_gain (rc) == 2.0);
        dp_resamp_destroy (rc);
      }
  }

  /* ── §14 — destroy(NULL) is a no-op; create_custom rejects ──────────── */
  DP_CHECK (lifecycle_rejects ());

  /* ── §14b — num_phases above 2^32 is refused before any allocation ────
   * get_branch() shifts the 32-bit phase word right by 32 - log2(num_phases),
   * defined only while log2(num_phases) <= 32. 2^33 is the first power of
   * two past the cap (2^32 + 1 is refused as a non-power of two, so it would
   * not reach the cap at all). One tap keeps the bank product far from
   * wrapping, so only the cap can refuse it. The positive control is a
   * small count over the same bank. Sabotage, red: drop the cap -- the
   * guard then copies 2^33 floats (32 GiB) from this 4-float bank, which
   * under ASan is reported (an OOM abort or the over-read); a plain build
   * whose malloc refuses 32 GiB returns NULL for that other reason. */
#if SIZE_MAX > UINT32_MAX
  {
    const float  bank4[4] = { 1.0f, 0.0f, 1.0f, 0.0f };
    const size_t over     = (size_t)1 << 33;
    DP_REQUIRE ((over & (over - 1u)) == 0u);
    DP_REQUIRE (over <= SIZE_MAX / sizeof (float)); /* no wrap: cap only */
    dp_resamp_state_t *sane = dp_resamp_create_custom (4, 1, bank4, 1.0);
    DP_REQUIRE (sane != NULL);
    dp_resamp_destroy (sane);
    DP_CHECK (dp_resamp_create_custom (over, 1, bank4, 1.0) == NULL);
  }

  /* ── §14b — a bank whose size num_phases * num_taps wraps is refused ───
   * Still reachable under the cap: 2^32 phases (the cap itself) of 2^32
   * taps is 2^64 coefficients, which wraps to 0 -- a 0-byte copy that
   * create_custom() would accept, after which every execute reads arms
   * past it. The preconditions put the count past the other guards: a
   * power of two at the cap, and a product that really wraps. The positive
   * control is the same bank and rate at 2 x 2. Sabotage, red under ASan:
   * a plain `num_phases * num_taps` (the create then asks for a 64 GiB
   * delay line, which ASan either grants -- a live state for the wrapped
   * bank -- or aborts on). A plain build whose calloc refuses 64 GiB returns
   * NULL for that other reason, so only a machine that can grant it shows
   * the wrong answer, and the sanitizer is that machine. */
  {
    const float  bank4[4] = { 1.0f, 0.0f, 1.0f, 0.0f };
    const size_t phases   = (size_t)1 << 32;
    const size_t taps     = (size_t)1 << 32;
    DP_REQUIRE ((phases & (phases - 1u)) == 0u);
    DP_REQUIRE ((uint64_t)phases <= (uint64_t)1 << 32);
    DP_REQUIRE (phases * taps == 0u);
    dp_resamp_state_t *sane = dp_resamp_create_custom (2, 2, bank4, 1.0);
    DP_REQUIRE (sane != NULL);
    dp_resamp_destroy (sane);
    DP_CHECK (dp_resamp_create_custom (phases, taps, bank4, 1.0) == NULL);
  }
#endif
  DP_CHECK (non_power_of_two_phases_refused ());
  DP_CHECK (crossing_set_rate_is_a_fresh_create ());
  DP_CHECK (builtin_bank_uses_public_kaiser ());
  DP_CHECK (builtin_bank_taps_follow_the_public_design ());

  /* ── §15 / §16 — the two promises the old literals could not see ────── */
  DP_CHECK (set_rate_preserves_state ());
  DP_CHECK (reset_zeroes_state ());

  /* ── §17 — the bank's advertised 60 dB / 0.4-0.6 pass-stop ──────────
     The cutoffs are normalised to fs_out, so a frequency quoted as `f` of
     fs_out is sought at `f * rate` of fs_in — which is the grid a caller
     feeds. Swept at TWO rates: one rate cannot tell the rule from a pair
     of literals that happen to hold there. */
  {
    const double rates[2] = { 0.5, 0.25 };
    for (int i = 0; i < 2; i++)
      {
        double rate = rates[i];
        /* `of_out(f)` — f as a fraction of fs_out, expressed on fs_in. */
#define of_out(f) ((f) * rate)
        double pb_in   = band_response_db (rate, of_out (0.2));
        double pb_edge = band_response_db (rate, of_out (0.4));
        double sb_edge = band_response_db (rate, of_out (0.6));
        double sb_deep = band_response_db (rate, of_out (0.9));
#undef of_out
        DP_TEST_ERR ("  §17 rate=%.2f: fs_out 0.2/0.4 -> %.2f/%.2f dB, "
                     "0.6/0.9 -> %.1f/%.1f dB\n",
                     rate, pb_in, pb_edge, sb_edge, sb_deep);
        DP_CHECK (fabs (pb_in) < 0.5);   /* well inside the passband  */
        DP_CHECK (fabs (pb_edge) < 1.0); /* at the advertised edge    */
        DP_CHECK (sb_edge < -60.0);      /* the advertised rejection  */
        DP_CHECK (sb_deep < -60.0);      /* and it stays down         */
      }
  }

  /* ── §17b — the same 60 dB, on the interpolating face ───────────────
     The structure makes its own probe: interpolation replicates the input
     spectrum at every multiple of fs_in, so the rejection band is full of
     samples of the stopband. Scanned, not sampled at named frequencies --
     ANY artifact above -60 dBc anywhere in the band fails.

     FRACTIONAL rates are the point of the scan: at 2.5 and 3.7 the images
     do not sit still in the output grid, so nothing here could name them.
     Two tones each -- one mid-band, one near the passband edge, where the
     images crowd the transition and the measurement is tightest. */
  {
    const double rates[5] = { 1.5, 2.0, 2.5, 3.7, 8.0 };
    for (int i = 0; i < 5; i++)
      {
        double lo = image_floor_db (rates[i], 0.05);
        double hi = image_floor_db (rates[i], 0.35);
        DP_TEST_ERR ("  §17b rate=%.1f: image floor %.1f dBc (f0 .05), "
                     "%.1f dBc (f0 .35)\n",
                     rates[i], lo, hi);
        DP_CHECK (lo < -60.0);
        DP_CHECK (hi < -60.0);
      }
  }

  /* ── §18 — execute_ctrl rides the interpolator at EVERY rate ────────
     Both directions: identical to `execute` at or above unity, and
     necessarily different below it, where `execute` is the transposed
     decimator. */
  DP_CHECK (ctrl_rides_interpolator (2.0));
  DP_CHECK (ctrl_rides_interpolator (1.0));
  DP_CHECK (ctrl_rides_interpolator (0.7));
  DP_CHECK (ctrl_rides_interpolator (0.5));

  /* §19 retired: it pinned "only the real part of `ctrl` is used", and the
     port is a `double` now, so there is no imaginary half to discard. The
     claim it guarded no longer exists rather than having gone untested. */

  /* ── §20 — the streaming contract holds at every rate ───────────────
     Fractional rates included, which is where the header's "integer
     interpolation factor" scoping says not to rely on it. */
  DP_CHECK (inputs_needed_is_exact (1.0));
  DP_CHECK (inputs_needed_is_exact (1.5));
  DP_CHECK (inputs_needed_is_exact (2.0));
  DP_CHECK (inputs_needed_is_exact (2.5));
  DP_CHECK (inputs_needed_is_exact (3.7));
  DP_CHECK (inputs_needed_is_exact (7.3));

  /* ── §22 — the built-in bank is computed once and shared ──────────── */
  DP_CHECK (default_bank_is_computed_once ());
  DP_CHECK (custom_bank_is_a_copy ());
  DP_CHECK (shared_bank_state_equals_owned (0.37));
  DP_CHECK (shared_bank_state_equals_owned (1.7));

  /* ── §23 — a decimated output is the sum the bank says it is ──────── */
  {
    const double rates[]  = { 0.05, 0.37, 0.5, 0.58504, 0.74459, 0.9999 };
    int          last_arm = 0;
    /* The built-in bank, then random ones: no tap small, no symmetry. */
    dp_resamp_state_t *d = dp_resamp_create (0.5);
    DP_REQUIRE (d != NULL && d->num_taps == 19);
    static float random[4096 * 20];
    uint32_t     rng = 23u;
    for (size_t i = 0; i < sizeof random / sizeof *random; i++)
      random[i] = (float)(2.0 * dp_uni (&rng) - 1.0);
    const struct
    {
      const char  *name;
      size_t       np, nt;
      const float *bank;
    } banks[] = {
      { "built-in, 4096 x 19", d->num_phases, 19, d->bank },
      { "random, 64 x 19", 64, 19, random },
      { "random, 4096 x 20", 4096, 20, random },
    };
    for (size_t b = 0; b < sizeof banks / sizeof *banks; b++)
      {
        last_arm = 0;
        for (size_t i = 0; i < sizeof rates / sizeof *rates; i++)
          {
            double    worst = -1.0;
            const int ok
                = decim_is_the_banks_sum (rates[i], banks[b].np, banks[b].nt,
                                          banks[b].bank, &worst, &last_arm);
            printf ("  §23 %s, rate %.5f: worst %.3f of the bound\n",
                    banks[b].name, rates[i], worst);
            DP_CHECK (ok);
          }
        DP_CHECK (last_arm);
      }
    dp_resamp_destroy (d);
    DP_CHECK (decim_resumes_a_running_delay_line (19));
    DP_CHECK (decim_resumes_a_running_delay_line (20));
  }

  /* The ctrl block forms report what they took (doppler#2643): they stop
     offering input once out is full, and re-offering in + consumed gives
     output identical to one whole call. The rate is above 1, so out fills
     with ticks still owed before a sample: the block form declines that
     sample rather than load it ahead, which used to emit those ticks one
     sample late. */
  {
    enum
    {
      L   = 400,
      CAP = 1024
    };
    float _Complex in[L], ref[CAP], got[CAP];
    double ctrl[L], pos[CAP];
    for (size_t i = 0; i < L; i++)
      {
        in[i]   = (float)cos (0.21 * (double)i)
                  + I * (float)sin (0.05 * (double)i);
        ctrl[i] = 0.05 * sin (0.01 * (double)i);
      }
    dp_resamp_state_t *a = dp_resamp_create (1.37);
    size_t nref          = dp_resamp_execute_ctrl (a, in, ctrl, L, ref, CAP);
    DP_CHECK (dp_resamp_consumed (a) == L);
    for (int form = 0; form < 2; form++)
      {
        dp_resamp_state_t *b   = dp_resamp_create (1.37);
        size_t             off = 0, ngot = 0, k = 0, calls = 0;
        while (off < L && calls++ < 4 * L)
          {
            size_t cap = 1 + (k++) % 5;
            ngot += form ? dp_resamp_execute_ctrl_pos (b, in + off, ctrl + off,
                                                       L - off, got + ngot,
                                                       pos, cap)
                         : dp_resamp_execute_ctrl (b, in + off, ctrl + off,
                                                   L - off, got + ngot, cap);
            off += dp_resamp_consumed (b);
          }
        DP_CHECK (off == L);
        DP_CHECK (ngot == nref);
        DP_CHECK (memcmp (ref, got, nref * sizeof *ref) == 0);
        dp_resamp_destroy (b);
      }
    dp_resamp_destroy (a);
  }

  /* The plain block form reports what it took too (doppler#2643, review
     of #2659): execute() also stops when out fills, and before
     dp_resamp_consumed() covered it a caller had no count of the input it
     left unread. Both engines -- output-driven interpolation (rate > 1)
     and input-driven decimation (rate < 1) -- split by a short out resume
     bit-exact from in + consumed. */
  {
    enum
    {
      L   = 400,
      CAP = 1024
    };
    float _Complex in[L], ref[CAP], got[CAP];
    for (size_t i = 0; i < L; i++)
      in[i]
          = (float)cos (0.21 * (double)i) + I * (float)sin (0.05 * (double)i);
    const double rates[] = { 1.37, 2.0, 0.61, 0.25 };
    for (size_t r = 0; r < sizeof rates / sizeof rates[0]; r++)
      {
        dp_resamp_state_t *a    = dp_resamp_create (rates[r]);
        size_t             nref = dp_resamp_execute (a, in, L, ref, CAP);
        DP_CHECK (dp_resamp_consumed (a) == L);
        dp_resamp_state_t *b   = dp_resamp_create (rates[r]);
        size_t             off = 0, ngot = 0, k = 0, calls = 0;
        while (off < L && calls++ < 4 * L)
          {
            size_t cap = 1 + (k++) % 5;
            ngot += dp_resamp_execute (b, in + off, L - off, got + ngot, cap);
            off += dp_resamp_consumed (b);
          }
        DP_CHECK (off == L);
        DP_CHECK (ngot == nref);
        DP_CHECK (memcmp (ref, got, nref * sizeof *ref) == 0);
        dp_resamp_destroy (a);
        dp_resamp_destroy (b);
      }
  }

  the_steered_steps_are_the_rules ();
  the_actual_rate_is_the_one_it_counts_by ();
  DP_CHECK (the_room_a_block_needs () == 0);
  DP_CHECK (the_room_a_steered_block_needs () == 0);
  test_consumed_after_any_call ();
  test_blocks_go_on_after_a_lost_output ();
  DP_CHECK (the_pushes_until_an_output () == 0);

  DP_TEST_END ("test_resamp_core");
}
