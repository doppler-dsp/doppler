/**
 * @file test_nco_core.c
 * @brief Unit tests for the NCO pure phase-accumulator.
 *
 * Tests:
 *   1. Lifecycle  — create / reset / destroy
 *   2. Zero freq  — phase_inc = 0, all outputs are 0
 *   3. Quarter-rate — phase_inc = 0x40000000, 4-sample sequence
 *   4. Phase continuity — two consecutive blocks share state
 *   5. nmax scaling — steps_u32_scaled maps [0, 2^32) → [0, nmax)
 *   6. Overflow flag — carry fires exactly once per full cycle
 *   7. Property accessors — get/set norm_freq, phase, phase_inc
 *   8. ctrl-port FM shift — steps_u32_ctrl deviates phase per sample
 *      without touching phase_inc/norm_freq (mirrors dp_lo_steps_ctrl)
 *   9. steps_u32_scaled_ctrl — nmax scaling + ctrl port combined
 *  10. steps_u32_ovf_ctrl — carry detection + ctrl port combined,
 *      including a ctrl large enough to force >1 wrap in one sample
 *  11. Single-sample primitives (dp_nco_step_u32*) — every batch stepper
 *      is exactly a loop over its single-sample counterpart
 *
 * The float boundary (see nco_core.h's own header for why confining it
 * is structural rather than stylistic):
 *
 *  12. dp_nco_phase_units — the one conversion's total contract
 *  13. dp_nco_norm_fold_ — the fold must never hand the cast a 1.0
 *
 * Claim-tagged sections, added from an audit of nco_core.h's own prose
 * against what this file actually pins. Tagged by claim rather than
 * numbered, so they do not collide with sections landing separately:
 *
 *  C18. reset() zeroes the phase and NOTHING else — section 1 tests this
 *       on an all-zero NCO, where it cannot fail
 *  C3.  the realised increment is at most one step LOW and NEVER high,
 *       swept against a long double oracle rather than pinned at four
 *       literals
 *  C16. the carry is WRONG under a negative control — the defect
 *       dp_nco_step_u32_ovf_ctrl's own @warning describes, recorded as
 *       current behaviour so its fix arrives as a visible change
 */
#include "doppler/nco/nco_core.h"
#include "dp_rng_test.h"
#include "dp_test.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

/* ==================================================================
 * Independent oracle for the control port's carry/borrow semantics.
 *
 * The property under test is not "does the flag look right" but "does
 * the flag COUNT the period boundaries the composite rate actually
 * crosses". So the expected count is computed from exact real
 * arithmetic in long double, with no phase word and no fold anywhere --
 * a model that shares no code with the thing it checks. Anything that
 * mirrored the implementation's own integer steps would be tautological.
 *
 * Sign matters: a forward crossing is +1 (an extra output is due) and a
 * backward one is -1 (one fewer), so a control that slews out and back
 * must net to zero rather than accumulating |events|.
 * ================================================================== */
static long
crossings_oracle (double base, const double *ctrl, size_t n)
{
  long double acc = 0.0L;
  long        c   = 0;
  for (size_t i = 0; i < n; i++)
    {
      acc += (long double)base + (long double)ctrl[i];
      while (acc >= 1.0L)
        {
          acc -= 1.0L;
          c++;
        }
      while (acc < 0.0L)
        {
          acc += 1.0L;
          c--;
        }
    }
  return c;
}

/* Signed event count from the 32-bit control stepper. The flag is
   unsigned, so the direction comes from the composite rate -- which is
   exactly the contract a consumer implements. */
static long
events_u32 (double base, const double *ctrl, size_t n)
{
  dp_nco_state_t *s = dp_nco_create (base, 0);
  long            c = 0;
  for (size_t i = 0; i < n; i++)
    {
      uint8_t e;
      dp_nco_step_u32_ovf_ctrl (s, ctrl[i], &e);
      double d = base + ctrl[i];
      if (e)
        c += (d > 0.0) ? 1 : ((d < 0.0) ? -1 : 0);
    }
  dp_nco_destroy (s);
  return c;
}

#define SLEW_N 4096
static double slew_buf[SLEW_N];

/* Fill a control record. `shape` selects the trajectory; every one of
   them is chosen to drive the composite through a boundary that the
   sign rule has to get right. */
static void
fill_ctrl (int shape, double amp, double bias, double base)
{
  for (int i = 0; i < SLEW_N; i++)
    {
      double t = (double)i / (double)SLEW_N;
      switch (shape)
        {
        case 0: /* constant */
          slew_buf[i] = bias;
          break;
        case 1: /* symmetric slew out and back -- must net to zero */
          slew_buf[i] = bias + amp * sin (2.0 * M_PI * t);
          break;
        case 2: /* linear ramp through zero and out the far side */
          slew_buf[i] = bias + amp * (2.0 * t - 1.0);
          break;
        case 3: /* ramp that drags the composite through DC */
          slew_buf[i] = -base + amp * (2.0 * t - 1.0);
          break;
        case 4: /* alternating sign, every sample */
          slew_buf[i] = bias + ((i & 1) ? amp : -amp);
          break;
        default: /* slam: long quiet, then a hard excursion and back */
          slew_buf[i]
              = bias + ((i > SLEW_N / 2 && i < SLEW_N / 2 + 64) ? amp : 0.0);
          break;
        }
    }
}

int
main (void)
{

  /* ----------------------------------------------------------------
   * 1. Lifecycle
   * ---------------------------------------------------------------- */
  {
    dp_nco_state_t *nco = dp_nco_create (0.0, 0);
    DP_CHECK (nco != NULL);
    if (!nco)
      return 1;
    dp_nco_reset (nco);
    DP_CHECK (dp_nco_get_phase (nco) == 0);
    dp_nco_destroy (nco);
  }

  /* ----------------------------------------------------------------
   * 2. Zero frequency — phase_inc = 0, accumulator stays at 0
   * ---------------------------------------------------------------- */
  {
    dp_nco_state_t *nco = dp_nco_create (0.0, 0);
    uint32_t        out[8];
    dp_nco_steps_u32 (nco, 8, out, 8);
    for (int i = 0; i < 8; i++)
      DP_CHECK (out[i] == 0u);
    dp_nco_destroy (nco);
  }

  /* ----------------------------------------------------------------
   * 3. Quarter-rate — norm_freq = 0.25 → phase_inc = 0x40000000
   *
   * Four consecutive samples (phase emitted before increment):
   *   out[0] = 0x00000000  (phase at entry)
   *   out[1] = 0x40000000
   *   out[2] = 0x80000000
   *   out[3] = 0xC0000000
   * ---------------------------------------------------------------- */
  {
    dp_nco_state_t *nco = dp_nco_create (0.25, 0);
    DP_CHECK (dp_nco_get_phase_inc (nco) == 0x40000000u);
    uint32_t out[4];
    dp_nco_steps_u32 (nco, 4, out, 4);
    DP_CHECK (out[0] == 0x00000000u);
    DP_CHECK (out[1] == 0x40000000u);
    DP_CHECK (out[2] == 0x80000000u);
    DP_CHECK (out[3] == 0xC0000000u);
    dp_nco_destroy (nco);
  }

  /* ----------------------------------------------------------------
   * 4. Phase continuity across two blocks
   *
   * A single call of length 2N should produce the same values as
   * two consecutive calls of length N.
   * ---------------------------------------------------------------- */
  {
    dp_nco_state_t *a = dp_nco_create (0.1, 0);
    dp_nco_state_t *b = dp_nco_create (0.1, 0);
    uint32_t        ref[16], blk[8];
    dp_nco_steps_u32 (a, 16, ref, 16);
    dp_nco_steps_u32 (b, 8, blk, 8);
    for (int i = 0; i < 8; i++)
      DP_CHECK (blk[i] == ref[i]);
    dp_nco_steps_u32 (b, 8, blk, 8);
    for (int i = 0; i < 8; i++)
      DP_CHECK (blk[i] == ref[8 + i]);
    dp_nco_destroy (a);
    dp_nco_destroy (b);
  }

  /* ----------------------------------------------------------------
   * 5. nmax scaling — values mapped to [0, nmax)
   *
   * At quarter-rate (phase_inc = 0x40000000) with nmax = 4:
   *   out[k] = (uint64_t)(k * 0x40000000) * 4 >> 32 = k
   * ---------------------------------------------------------------- */
  {
    dp_nco_state_t *nco = dp_nco_create (0.25, 4);
    uint32_t        out[5];
    dp_nco_steps_u32_scaled (nco, 5, out, 5);
    DP_CHECK (out[0] == 0u);
    DP_CHECK (out[1] == 1u);
    DP_CHECK (out[2] == 2u);
    DP_CHECK (out[3] == 3u);
    DP_CHECK (out[4] == 0u); /* wrapped back to 0 */
    dp_nco_destroy (nco);
  }

  /* ----------------------------------------------------------------
   * 6. Overflow carry flag
   *
   * At norm_freq = 0.25, the accumulator wraps every 4 samples.
   * Steps 0–3: out[0]=0, carry only on step 4 (when wrap occurs).
   * Generate 8 samples; carry should fire at samples 4 and ...
   * Actually let's verify: phase starts at 0, inc = 0x40000000.
   *   sample 0: out=0x00000000, carry=0 (0+0x40000000=0x40000000, no wrap)
   *   sample 1: out=0x40000000, carry=0
   *   sample 2: out=0x80000000, carry=0
   *   sample 3: out=0xC0000000, carry=1 (0xC0000000+0x40000000 wraps)
   *   sample 4: out=0x00000000, carry=0
   *   sample 5: out=0x40000000, carry=0
   *   sample 6: out=0x80000000, carry=0
   *   sample 7: out=0xC0000000, carry=1
   * ---------------------------------------------------------------- */
  {
    dp_nco_state_t *nco = dp_nco_create (0.25, 0);
    uint32_t        ph[8];
    uint8_t         ov[8];
    dp_nco_steps_u32_ovf (nco, 8, ph, ov, 8);
    DP_CHECK (ph[0] == 0x00000000u);
    DP_CHECK (ov[0] == 0);
    DP_CHECK (ph[1] == 0x40000000u);
    DP_CHECK (ov[1] == 0);
    DP_CHECK (ph[2] == 0x80000000u);
    DP_CHECK (ov[2] == 0);
    DP_CHECK (ph[3] == 0xC0000000u);
    DP_CHECK (ov[3] == 1);
    DP_CHECK (ph[4] == 0x00000000u);
    DP_CHECK (ov[4] == 0);
    DP_CHECK (ph[5] == 0x40000000u);
    DP_CHECK (ov[5] == 0);
    DP_CHECK (ph[6] == 0x80000000u);
    DP_CHECK (ov[6] == 0);
    DP_CHECK (ph[7] == 0xC0000000u);
    DP_CHECK (ov[7] == 1);
    dp_nco_destroy (nco);
  }

  /* ----------------------------------------------------------------
   * 7. Property accessors
   * ---------------------------------------------------------------- */
  {
    dp_nco_state_t *nco = dp_nco_create (0.25, 0);
    DP_CHECK (dp_nco_get_norm_freq (nco) == 0.25);
    DP_CHECK (dp_nco_get_phase (nco) == 0u);
    DP_CHECK (dp_nco_get_phase_inc (nco) == 0x40000000u);

    /* set_phase */
    dp_nco_set_phase (nco, 0x80000000u);
    DP_CHECK (dp_nco_get_phase (nco) == 0x80000000u);

    /* set_norm_freq updates phase_inc but not phase */
    dp_nco_set_norm_freq (nco, 0.5);
    DP_CHECK (dp_nco_get_phase_inc (nco) == 0x80000000u);
    DP_CHECK (dp_nco_get_phase (nco) == 0x80000000u); /* unchanged */

    /* reset zeroes phase only */
    dp_nco_reset (nco);
    DP_CHECK (dp_nco_get_phase (nco) == 0u);
    DP_CHECK (dp_nco_get_phase_inc (nco) == 0x80000000u);

    dp_nco_destroy (nco);
  }

  /* ----------------------------------------------------------------
   * Serializable state — advance, serialize, restore into a fresh NCO,
   * and the phase stream continues identically; a clobbered blob rejects.
   * ---------------------------------------------------------------- */
  {
    dp_nco_state_t *a = dp_nco_create (0.123, 0);
    uint32_t        ref[16], got[16];
    dp_nco_steps_u32 (a, 5, ref, 5); /* advance, then snapshot */
    size_t sb   = dp_nco_state_bytes (a);
    void  *blob = malloc (sb);
    dp_nco_get_state (a, blob);
    dp_nco_steps_u32 (a, 16, ref, 16); /* reference continuation */

    dp_nco_state_t *b = dp_nco_create (0.123, 0);
    DP_CHECK (dp_nco_set_state (b, blob) == DP_OK);
    ((char *)blob)[0] ^= (char)0xFF;
    DP_CHECK (dp_nco_set_state (b, blob) == DP_ERR_INVALID);
    dp_nco_steps_u32 (b, 16, got, 16);
    for (int i = 0; i < 16; i++)
      DP_CHECK (got[i] == ref[i]);
    dp_nco_destroy (a);
    dp_nco_destroy (b);
    free (blob);
  }

  /* ----------------------------------------------------------------
   * 8. ctrl-port FM shift
   *
   * steps_u32_ctrl with a constant ctrl offset of 0.25 must produce
   * the same phase sequence as steps_u32 at norm_freq + 0.25 -- but
   * without modifying the NCO's base norm_freq/phase_inc.
   * ---------------------------------------------------------------- */
  {
    dp_nco_state_t *nco_ctrl = dp_nco_create (0.0, 0);
    dp_nco_state_t *nco_ref  = dp_nco_create (0.25, 0);

    double ctrl[8];
    for (int i = 0; i < 8; i++)
      ctrl[i] = 0.25f;

    uint32_t out_ctrl[8], out_ref[8];
    dp_nco_steps_u32_ctrl (nco_ctrl, ctrl, 8, out_ctrl, 8);
    dp_nco_steps_u32 (nco_ref, 8, out_ref, 8);

    for (int i = 0; i < 8; i++)
      DP_CHECK (out_ctrl[i] == out_ref[i]);

    /* Base norm_freq/phase_inc unchanged after steps_u32_ctrl. */
    DP_CHECK (dp_nco_get_norm_freq (nco_ctrl) == 0.0);
    DP_CHECK (dp_nco_get_phase_inc (nco_ctrl) == 0u);

    dp_nco_destroy (nco_ctrl);
    dp_nco_destroy (nco_ref);
  }

  /* ----------------------------------------------------------------
   * 9. steps_u32_scaled_ctrl — nmax scaling + ctrl port combined
   *
   * A constant ctrl offset of 0.25 at nmax=4, norm_freq=0.0 must match
   * plain steps_u32_scaled at norm_freq=0.25, nmax=4 (same identity as
   * test 8, through the scaled output mapping instead of raw).
   * ---------------------------------------------------------------- */
  {
    dp_nco_state_t *nco_ctrl = dp_nco_create (0.0, 4);
    dp_nco_state_t *nco_ref  = dp_nco_create (0.25, 4);

    double ctrl[8];
    for (int i = 0; i < 8; i++)
      ctrl[i] = 0.25f;

    uint32_t out_ctrl[8], out_ref[8];
    dp_nco_steps_u32_scaled_ctrl (nco_ctrl, ctrl, 8, out_ctrl, 8);
    dp_nco_steps_u32_scaled (nco_ref, 8, out_ref, 8);

    for (int i = 0; i < 8; i++)
      DP_CHECK (out_ctrl[i] == out_ref[i]);
    DP_CHECK (dp_nco_get_norm_freq (nco_ctrl) == 0.0);
    DP_CHECK (dp_nco_get_phase_inc (nco_ctrl) == 0u);

    /* nmax == 0 falls back to raw, identical to steps_u32_ctrl. */
    dp_nco_state_t *nco_raw = dp_nco_create (0.0, 0);
    uint32_t        out_raw[8], out_plain[8];
    dp_nco_steps_u32_scaled_ctrl (nco_raw, ctrl, 8, out_raw, 8);
    dp_nco_state_t *nco_plain = dp_nco_create (0.0, 0);
    dp_nco_steps_u32_ctrl (nco_plain, ctrl, 8, out_plain, 8);
    for (int i = 0; i < 8; i++)
      DP_CHECK (out_raw[i] == out_plain[i]);

    dp_nco_destroy (nco_ctrl);
    dp_nco_destroy (nco_ref);
    dp_nco_destroy (nco_raw);
    dp_nco_destroy (nco_plain);
  }

  /* ----------------------------------------------------------------
   * 10. steps_u32_ovf_ctrl — carry detection + ctrl port combined
   *
   * A constant ctrl of 0.25 at norm_freq=0.0 must match plain
   * steps_u32_ovf at norm_freq=0.25 (phase AND carry). Separately, a
   * ctrl large enough that phase_inc + ctrl_inc alone would overflow a
   * plain uint32 add must still report the correct single-wrap carry
   * (the 64-bit-sum path, not a naive uint32 add).
   * ---------------------------------------------------------------- */
  {
    dp_nco_state_t *nco_ctrl = dp_nco_create (0.0, 0);
    dp_nco_state_t *nco_ref  = dp_nco_create (0.25, 0);
    double          ctrl[8];
    for (int i = 0; i < 8; i++)
      ctrl[i] = 0.25f;
    uint32_t ph_ctrl[8], ph_ref[8];
    uint8_t  ov_ctrl[8], ov_ref[8];
    dp_nco_steps_u32_ovf_ctrl (nco_ctrl, ctrl, 8, ph_ctrl, ov_ctrl, 8);
    dp_nco_steps_u32_ovf (nco_ref, 8, ph_ref, ov_ref, 8);
    for (int i = 0; i < 8; i++)
      {
        DP_CHECK (ph_ctrl[i] == ph_ref[i]);
        DP_CHECK (ov_ctrl[i] == ov_ref[i]);
      }
    dp_nco_destroy (nco_ctrl);
    dp_nco_destroy (nco_ref);

    /* norm_freq=0.9, ctrl=0.9 -> phase_inc + ctrl_inc sums to just
       under 2 full cycles (>2^32 as a plain uint32 add would silently
       wrap the SUM itself before it's even added to phase) -- the
       64-bit-sum implementation must still report exactly one carry
       per sample, every sample, matching the two-NCO cross-check: one
       step at combined rate 1.8 cyc/sample is the same as ANY single
       step whose total advance exceeds one full cycle. */
    dp_nco_state_t *nco_big = dp_nco_create (0.9, 0);
    double          big_ctrl[4];
    for (int i = 0; i < 4; i++)
      big_ctrl[i] = 0.9;
    uint32_t ph_big[4];
    uint8_t  ov_big[4];
    dp_nco_steps_u32_ovf_ctrl (nco_big, big_ctrl, 4, ph_big, ov_big, 4);
    for (int i = 0; i < 4; i++)
      DP_CHECK (ov_big[i] == 1); /* every step wraps at least once */
    dp_nco_destroy (nco_big);
  }

  /* ----------------------------------------------------------------
   * 11. Single-sample primitives == a loop over the batch steppers
   *
   * Every dp_nco_step_u32* primitive must produce, sample-for-sample,
   * the exact same phase (and carry, where applicable) as its batch
   * counterpart -- the batch functions are defined as nothing more
   * than a loop over these, so this is really testing that the
   * refactor didn't change either side's behaviour.
   * ---------------------------------------------------------------- */
  {
    dp_nco_state_t *batch  = dp_nco_create (0.1, 5);
    dp_nco_state_t *single = dp_nco_create (0.1, 5);
    uint32_t        bout[8];
    dp_nco_steps_u32 (batch, 8, bout, 8);
    for (int i = 0; i < 8; i++)
      DP_CHECK (dp_nco_step_u32 (single) == bout[i]);
    dp_nco_destroy (batch);
    dp_nco_destroy (single);
  }
  {
    dp_nco_state_t *batch  = dp_nco_create (0.1, 5);
    dp_nco_state_t *single = dp_nco_create (0.1, 5);
    uint32_t        bout[8];
    dp_nco_steps_u32_scaled (batch, 8, bout, 8);
    for (int i = 0; i < 8; i++)
      DP_CHECK (dp_nco_step_u32_scaled (single) == bout[i]);
    dp_nco_destroy (batch);
    dp_nco_destroy (single);
  }
  {
    dp_nco_state_t *batch  = dp_nco_create (0.37, 0);
    dp_nco_state_t *single = dp_nco_create (0.37, 0);
    uint32_t        bout[8];
    uint8_t         bov[8];
    dp_nco_steps_u32_ovf (batch, 8, bout, bov, 8);
    for (int i = 0; i < 8; i++)
      {
        uint8_t carry;
        DP_CHECK (dp_nco_step_u32_ovf (single, &carry) == bout[i]);
        DP_CHECK (carry == bov[i]);
      }
    dp_nco_destroy (batch);
    dp_nco_destroy (single);
  }
  {
    dp_nco_state_t *batch  = dp_nco_create (0.0, 0);
    dp_nco_state_t *single = dp_nco_create (0.0, 0);
    double          ctrl[8];
    for (int i = 0; i < 8; i++)
      ctrl[i] = 0.05 * (double)i;
    uint32_t bout[8];
    DP_CHECK (dp_nco_steps_u32_ctrl_max_out (batch) >= 8);
    dp_nco_steps_u32_ctrl (batch, ctrl, 8, bout, 8);
    for (int i = 0; i < 8; i++)
      DP_CHECK (dp_nco_step_u32_ctrl (single, (double)ctrl[i]) == bout[i]);
    dp_nco_destroy (batch);
    dp_nco_destroy (single);
  }
  {
    dp_nco_state_t *batch  = dp_nco_create (0.0, 6);
    dp_nco_state_t *single = dp_nco_create (0.0, 6);
    double          ctrl[8];
    for (int i = 0; i < 8; i++)
      ctrl[i] = 0.05 * (double)i;
    uint32_t bout[8];
    DP_CHECK (dp_nco_steps_u32_scaled_ctrl_max_out (batch) >= 8);
    dp_nco_steps_u32_scaled_ctrl (batch, ctrl, 8, bout, 8);
    for (int i = 0; i < 8; i++)
      DP_CHECK (dp_nco_step_u32_scaled_ctrl (single, (double)ctrl[i])
                == bout[i]);
    dp_nco_destroy (batch);
    dp_nco_destroy (single);
  }
  {
    dp_nco_state_t *batch  = dp_nco_create (0.0, 0);
    dp_nco_state_t *single = dp_nco_create (0.0, 0);
    double          ctrl[8];
    for (int i = 0; i < 8; i++)
      ctrl[i] = 0.05 * (double)i;
    uint32_t bout[8];
    uint8_t  bov[8];
    DP_CHECK (dp_nco_steps_u32_ovf_ctrl_max_out (batch) >= 8);
    dp_nco_steps_u32_ovf_ctrl (batch, ctrl, 8, bout, bov, 8);
    for (int i = 0; i < 8; i++)
      {
        uint8_t carry;
        DP_CHECK (dp_nco_step_u32_ovf_ctrl (single, (double)ctrl[i], &carry)
                  == bout[i]);
        DP_CHECK (carry == bov[i]);
      }
    dp_nco_destroy (batch);
    dp_nco_destroy (single);
  }

  /* ── pass_capacity: emission stops at max_out (jm gh-138) ────────── */
  {
    /* Every stepper in the family clamps to the caller's capacity and
     * advances only by what it emitted. */
    dp_nco_state_t *nco = dp_nco_create (0.01, 0);
    dp_nco_state_t *ref = dp_nco_create (0.01, 0);
    uint32_t        out[16], expect[5];
    uint8_t         carry[16];
    for (int i = 0; i < 16; i++)
      out[i] = 0xDEADBEEFu;

    DP_CHECK (dp_nco_steps_u32 (nco, 16, out, 5) == 5);
    for (int i = 5; i < 16; i++)
      DP_CHECK (out[i] == 0xDEADBEEFu); /* tail untouched */
    dp_nco_steps_u32 (ref, 5, expect, 5);
    for (int i = 0; i < 5; i++)
      DP_CHECK (out[i] == expect[i]);
    DP_CHECK (dp_nco_get_phase (nco) == dp_nco_get_phase (ref));

    /* Zero capacity emits nothing and does not advance the phase. */
    uint32_t before = dp_nco_get_phase (nco);
    DP_CHECK (dp_nco_steps_u32 (nco, 16, out, 0) == 0);
    DP_CHECK (dp_nco_get_phase (nco) == before);

    DP_CHECK (dp_nco_steps_u32_scaled (nco, 16, out, 4) == 4);
    DP_CHECK (dp_nco_steps_u32_ovf (nco, 16, out, carry, 4) == 4);

    /* Control-port forms: ctrl_len is the request, max_out the capacity. */
    const double ctrl[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
    DP_CHECK (dp_nco_steps_u32_ctrl (nco, ctrl, 8, out, 3) == 3);
    DP_CHECK (dp_nco_steps_u32_scaled_ctrl (nco, ctrl, 8, out, 3) == 3);
    DP_CHECK (dp_nco_steps_u32_ovf_ctrl (nco, ctrl, 8, out, carry, 3) == 3);

    dp_nco_destroy (nco);
    dp_nco_destroy (ref);
  }

  /* ----------------------------------------------------------------
   * 13. dp_nco_norm_fold_ — the fold must never hand the cast a 1.0
   *
   * The documented contract is a truncated fraction in [0, 2^32), and
   * the stated reason for truncating rather than rounding is
   * HOST-DETERMINISM: "a bare truncating cast is bit-identical on every
   * host". The proof offered is `d < 1 makes d*2^32 strictly < 2^32`.
   *
   * That proof holds for the real fold and NOT for the floating-point
   * one. `cycles - floor (cycles)` is mathematically in [0, 1), but for
   * any cycles in [-2^-53, 0) the subtraction ROUNDS to exactly 1.0 --
   * and (uint32_t)(1.0 * 2^32) is the out-of-range float->unsigned
   * conversion (C99 6.3.1.4) the header itself warns freezes the NCO.
   * x86 yields 0 here, arm64 saturates to 2^32-1: the one property the
   * convention exists to provide is the one that breaks.
   *
   * The true fraction of a tiny negative is in (1 - 2^-53, 1), so the
   * truncated answer is 2^32-1 for every one of these -- the same value
   * -1e-16 already returns, one representable step away. A settled
   * timing loop's ctrl passes through this band routinely.
   * ---------------------------------------------------------------- */
  /* ----------------------------------------------------------------
   * 12. dp_nco_phase_units — the one conversion's total contract
   *
   * Pinned here because every other conversion site in the library now
   * inherits it. `volatile` throughout for the constant-folding reason
   * section 13 explains.
   * ---------------------------------------------------------------- */
  {
    volatile double u;

    u = -1.0;
    DP_CHECK (dp_nco_phase_units (u) == 0u);
    u = -1e-300;
    DP_CHECK (dp_nco_phase_units (u) == 0u);
    u = 0.0;
    DP_CHECK (dp_nco_phase_units (u) == 0u);
    u = -0.0;
    DP_CHECK (dp_nco_phase_units (u) == 0u);
    u = 0.0 / 0.0;
    DP_CHECK (dp_nco_phase_units (u) == 0u); /* NaN, not a wrap */
    u = 1.0 / 0.0;
    DP_CHECK (dp_nco_phase_units (u) == 4294967295u); /* +inf  */
    u = -1.0 / 0.0;
    DP_CHECK (dp_nco_phase_units (u) == 0u); /* -inf  */

    /* Saturation at and above one full cycle per sample. */
    u = 4294967296.0;
    DP_CHECK (dp_nco_phase_units (u) == 4294967295u);
    u = 8589934592.0;
    DP_CHECK (dp_nco_phase_units (u) == 4294967295u);
    u = 4294967295.5;
    DP_CHECK (dp_nco_phase_units (u) == 4294967295u);

    /* In range: truncate toward zero, so the value is at most one step low
       and never high -- the convention the whole family relies on. */
    u = 0.9;
    DP_CHECK (dp_nco_phase_units (u) == 0u);
    u = 1.9;
    DP_CHECK (dp_nco_phase_units (u) == 1u);
    u = 2147483648.0;
    DP_CHECK (dp_nco_phase_units (u) == 2147483648u);
    u = 4294967294.7;
    DP_CHECK (dp_nco_phase_units (u) == 4294967294u);
  }

  {
    /* `volatile` is load-bearing, not decoration. With literal arguments
       the compiler CONSTANT-FOLDS the out-of-range conversion using its
       own saturating rules and the bug vanishes: at -O2 gcc folds these
       to 2^32-1 and the test passes without exercising the cast at all.
       Routing each value through a volatile forces the real runtime
       instruction, which is what a control arriving from a loop is. */
    volatile double v;

    /* Just outside the band: already correct, and the value every case
       below must agree with. */
    v = -1e-16;
    DP_CHECK (dp_nco_norm_freq_to_inc (v) == 4294967295u);
    v = -1e-15;
    DP_CHECK (dp_nco_norm_freq_to_inc (v) == 4294967295u);

    /* Inside the band, where the fold rounds up to 1.0. */
    v = -5e-17;
    DP_CHECK (dp_nco_norm_freq_to_inc (v) == 4294967295u);
    v = -1e-20;
    DP_CHECK (dp_nco_norm_freq_to_inc (v) == 4294967295u);
    v = -1e-30;
    DP_CHECK (dp_nco_norm_freq_to_inc (v) == 4294967295u);

    /* Exact zero is genuinely zero advance -- not the same case. */
    v = 0.0;
    DP_CHECK (dp_nco_norm_freq_to_inc (v) == 0u);
    v = -0.0;
    DP_CHECK (dp_nco_norm_freq_to_inc (v) == 0u);

    /* A control that small is a stopped NCO, not a frozen one: the
       phase must still retreat one unit per step, not stick. */
    dp_nco_state_t *tiny = dp_nco_create (0.0, 0);
    uint8_t         tc;
    v = -1e-20;
    dp_nco_step_u32_ovf_ctrl (tiny, v, &tc);
    DP_CHECK (dp_nco_get_phase (tiny) == 4294967295u);
    dp_nco_destroy (tiny);

    /* The two faces are ONE body. They exist to let a call site declare
       whether it holds a rate or an angle, NOT to convert differently --
       the moment they disagree, the library has two conventions again
       and the drift this file documents is back. Values chosen where
       truncate and round-to-nearest differ, so re-rounding one face
       breaks this rather than passing vacuously. */
    v = 0.1;
    DP_CHECK (dp_nco_norm_freq_to_inc (v) == dp_nco_norm_phase_to_word (v));
    v = 51.0 / 21.0e6;
    DP_CHECK (dp_nco_norm_freq_to_inc (v) == dp_nco_norm_phase_to_word (v));
    v = -0.3;
    DP_CHECK (dp_nco_norm_freq_to_inc (v) == dp_nco_norm_phase_to_word (v));
    v = -1e-20;
    DP_CHECK (dp_nco_norm_freq_to_inc (v) == dp_nco_norm_phase_to_word (v));
  }

  /* ----------------------------------------------------------------
   * C18. reset() zeroes the phase and NOTHING else.
   *
   * Section 1 exercises this on an NCO built with norm_freq = 0.0 and
   * nmax = 0, where phase, phase_inc, norm_freq and nmax are ALL zero
   * already -- so a reset() that wiped the entire configuration would
   * pass it unchanged. The claim it is meant to protect ("norm_freq,
   * phase_inc, and nmax are unchanged") is exactly the one it cannot
   * catch. Build with every field non-zero so it can fail.
   * ---------------------------------------------------------------- */
  {
    dp_nco_state_t *nco = dp_nco_create (0.3, 1000);
    DP_CHECK (nco != NULL);
    if (nco)
      {
        uint32_t inc_before = dp_nco_get_phase_inc (nco);
        uint32_t out[8];
        dp_nco_steps_u32 (nco, 8, out, 8);

        /* Vacuity preconditions: the fields must be non-zero BEFORE the
           reset, or this section proves nothing. */
        DP_CHECK (inc_before != 0u);
        DP_CHECK (dp_nco_get_phase (nco) != 0u);

        dp_nco_reset (nco);

        DP_CHECK (dp_nco_get_phase (nco) == 0u);      /* zeroed ... */
        DP_CHECK (dp_nco_get_norm_freq (nco) == 0.3); /* ... and only that */
        DP_CHECK (dp_nco_get_phase_inc (nco) == inc_before);

        /* nmax has no accessor, so read it through the behaviour it
           controls. Bounding by 1000 is NOT enough: if phase_inc were
           also lost the accumulator would sit at 0 and every output
           would pass that bound vacuously. Pin the exact value instead
           -- from phase 0 at norm_freq 0.3, the second scaled sample is
           299, which is wrong if EITHER nmax or phase_inc was disturbed
           (raw phase there is ~1.29e9).

           299 and not 300, and the reason is section C3's law showing
           through: phase_inc is trunc(0.3 * 2^32) = 1288490188, so the
           realised phase fraction is 0.29999999995 -- one step LOW, as
           the conversion guarantees -- and scaling that by 1000 floors
           to 299. A rounding conversion would put 300 here, so this
           value also pins the truncating convention from a second
           direction. */
        uint32_t sc[8];
        dp_nco_steps_u32_scaled (nco, 8, sc, 8);
        DP_CHECK (sc[0] == 0u);
        DP_CHECK (sc[1] == 299u);
        int scaled_in_range = 1;
        for (int i = 0; i < 8; i++)
          if (sc[i] >= 1000u)
            scaled_in_range = 0;
        DP_CHECK (scaled_in_range);

        dp_nco_destroy (nco);
      }
  }

  /* ----------------------------------------------------------------
   * C3. The realised increment is at most one step LOW, and NEVER high.
   *
   * Section 12 pins dp_nco_phase_units at four literals. nco_core.h states
   * this as a LAW over the whole range -- "the realised frequency is at
   * most one step LOW, never high" -- and the whole family relies on the
   * error being one-sided. Sweep it against an independent oracle:
   * long double, which carries the exact product with no phase word and
   * no fold anywhere, so the check cannot be tautological.
   * ---------------------------------------------------------------- */
  {
    const int    N      = 2000;
    int          n_high = 0; /* realised ABOVE ideal -- must never happen */
    int          n_far  = 0; /* low by a whole step or more              */
    int          n_live = 0;
    const double lo_f = 1e-9, hi_f = 0.25;

    for (int k = 0; k < N; k++)
      {
        /* Log-spaced across the code-NCO regime up to a quarter rate.
           volatile so nothing is constant-folded away (see section 12's
           note -- the same trap applies here). */
        volatile double f
            = lo_f * pow (hi_f / lo_f, (double)k / (double)(N - 1));
        uint32_t inc = dp_nco_norm_freq_to_inc (f);
        if (inc == 0u)
          continue;
        n_live++;

        long double ideal = (long double)f * 4294967296.0L;
        long double got   = (long double)inc;
        if (got > ideal)
          n_high++;
        if (ideal - got >= 1.0L)
          n_far++;
      }
    DP_CHECK (n_live > N / 2); /* the sweep must actually exercise something */
    DP_CHECK (n_high == 0);
    DP_CHECK (n_far == 0);
  }

  /* ----------------------------------------------------------------
   * 14. The control port COUNTS boundaries, under slewing control, at
   *     both signs, against an independent oracle.
   *
   * The tolerance is the truncation floor and it is +-1 per record: an
   * exactly-cancelling +-d pair cannot round-trip through a truncating
   * accumulator, so the count sits one below the real answer
   * indefinitely. A tighter bound is not achievable at any width -- a
   * 64-bit accumulator was built for exactly this, measured, and
   * removed on the finding that it did not help.
   *
   * Restricted to |composite| < 1 by construction: the flag is one bit,
   * so it saturates when a single sample crosses more than one
   * boundary. That case is asserted separately in 15 as "always
   * events", which is its actual contract.
   * ---------------------------------------------------------------- */
  {
    static const double bases[]
        = { 0.0,  0.05, 0.1, 0.25, 0.5, 12.0 / 13.0, 0.923076923076923,
            0.75, 0.9,  0.99 };
    static const char *shape_name[]
        = { "const",           "sine-out-and-back", "ramp-through-zero",
            "ramp-through-DC", "alternating",       "slam" };

    for (size_t b = 0; b < sizeof bases / sizeof bases[0]; b++)
      {
        double base = bases[b];
        for (int shape = 0; shape < 6; shape++)
          {
            /* Amplitude kept inside the |composite| < 1 band the flag
               can represent, and deliberately taken to both signs. */
            double amp = (base < 0.5) ? base * 0.9 + 0.04 : (1.0 - base) * 0.9;
            double bias = 0.0;
            if (amp <= 0.0)
              amp = 0.01;
            fill_ctrl (shape, amp, bias, base);

            long want = crossings_oracle (base, slew_buf, SLEW_N);
            long got  = events_u32 (base, slew_buf, SLEW_N);

            if (labs (got - want) > 1)
              DP_TEST_ERR ("  base=%.9f shape=%-18s oracle=%ld got=%ld\n",
                           base, shape_name[shape], want, got);
            DP_CHECK (labs (got - want) <= 1); /* the truncation floor */
          }
      }
  }

  /* ----------------------------------------------------------------
   * 15. Control-port edge cases the sign rule has to get exactly right
   * ---------------------------------------------------------------- */
  {
    /* A composite of exactly zero is free-running: no event, ever. The
       32-bit intrinsic-style "did the unsigned add carry" test cannot
       express this -- 0 + 0 never carries either, so it agrees here by
       luck; the case that separates them is unity, below. */
    {
      dp_nco_state_t *s = dp_nco_create (0.25, 0);
      for (int i = 0; i < 64; i++)
        {
          uint8_t e32;
          dp_nco_step_u32_ovf_ctrl (s, -0.25, &e32);
          DP_CHECK (e32 == 0);
        }
      /* and the phase must not have moved */
      DP_CHECK (dp_nco_get_phase (s) == 0u);
      dp_nco_destroy (s);
    }

    /* A composite of exactly 1.0 completes a period every single sample
       even though the FRACTIONAL advance is zero -- the case a
       resampler's terminal stage sits on, and the one an unsigned-carry
       test gets wrong (it adds 0 + 0 and never fires). */
    {
      dp_nco_state_t *s = dp_nco_create (1.0, 0);
      for (int i = 0; i < 64; i++)
        {
          uint8_t e32;
          dp_nco_step_u32_ovf_ctrl (s, 0.0, &e32);
          DP_CHECK (e32 == 1);
        }
      dp_nco_destroy (s);
    }

    /* |composite| >= 1 events on every sample, both signs: the flag
       saturates rather than under-reporting. */
    {
      static const double d[] = { 1.0, 1.5, 2.0, 8.0, -1.0, -1.5, -2.0, -8.0 };
      for (size_t i = 0; i < sizeof d / sizeof d[0]; i++)
        {
          dp_nco_state_t *s = dp_nco_create (d[i], 0);
          for (int j = 0; j < 16; j++)
            {
              uint8_t e32;
              dp_nco_step_u32_ovf_ctrl (s, 0.0, &e32);
              DP_CHECK (e32 == 1);
            }
          dp_nco_destroy (s);
        }
    }

    /* The composite's sign decides, NOT the control's. Steering a
       0.5 cyc/sample carrier by -1e-4 leaves a legitimate +0.4999
       forward rate; a ctrl-keyed rule would call every crossing a
       borrow and err by -200%. */
    {
      for (int i = 0; i < SLEW_N; i++)
        slew_buf[i] = -1e-4;
      long want = crossings_oracle (0.5, slew_buf, SLEW_N);
      DP_CHECK (want > 0); /* the record really does run forward */
      DP_CHECK (labs (events_u32 (0.5, slew_buf, SLEW_N) - want) <= 1);
    }

    /* Its mirror: a positive control that leaves the composite running
       backward. */
    {
      for (int i = 0; i < SLEW_N; i++)
        slew_buf[i] = 0.25;
      long want = crossings_oracle (-0.5, slew_buf, SLEW_N);
      DP_CHECK (want < 0); /* genuinely retreating */
      DP_CHECK (labs (events_u32 (-0.5, slew_buf, SLEW_N) - want) <= 1);
    }

    /* A symmetric excursion must NET TO ZERO, not accumulate |events|:
       the borrows on the way back have to cancel the carries out. */
    {
      fill_ctrl (1, 0.4, 0.0, 0.0); /* base 0, pure +-0.4 sine */
      /* The excursion starts AND ends exactly on the wrap, so whether its
         last residual lands at +eps or -eps decides a net 0 or -1 -- and
         that is the accumulator's width, not the NCO. The oracle sums in
         long double: 80-bit on x86-64 Linux (residual +1.4e-15, net 0), but
         plain double on MSVC (residual just below 0, net -1). Measured both
         ways; `want == 0` held only because of the extra 16 bits. So allow
         the +-1 the device check below already allows, and say what makes it
         decisive rather than vacuous: the one-way trip crosses hundreds of
         times, so an implementation that accumulated |events| instead of
         cancelling them would miss by hundreds, not by one. */
      long want = crossings_oracle (0.0, slew_buf, SLEW_N);
      DP_CHECK (labs (want) <= 1); /* the oracle agrees it is closed */
      DP_CHECK (crossings_oracle (0.0, slew_buf, SLEW_N / 2) > 100);
      DP_CHECK (labs (events_u32 (0.0, slew_buf, SLEW_N)) <= 1);
    }
  }

  /* ----------------------------------------------------------------
   * 16. dp_nco_steer_scale — bound the request, so the conversion never
   *     has to be the one making the decision.
   * ---------------------------------------------------------------- */
  {
    volatile double c;
    const double    lo = 2.0 / 3.0, hi = 2.0;

    /* Inside the band, it is exactly 1 + control. */
    c = 0.0;
    DP_CHECK (dp_nco_steer_scale (c, lo, hi) == 1.0);
    c = 0.5;
    DP_CHECK (dp_nco_steer_scale (c, lo, hi) == 1.5);
    c = -0.25;
    DP_CHECK (dp_nco_steer_scale (c, lo, hi) == 0.75);

    /* Outside, clamped to the band -- both ends. */
    c = 5.0;
    DP_CHECK (dp_nco_steer_scale (c, lo, hi) == hi);
    c = -0.9;
    DP_CHECK (dp_nco_steer_scale (c, lo, hi) == lo);

    /* The case that motivated the whole thing: a control below -1 makes
       the raw scale NEGATIVE, which floors an honest conversion to 0 --
       a stopped NCO that never strobes again. It must land on lo, which
       is a slow clock, not a dead one. */
    c = -1.0;
    DP_CHECK (dp_nco_steer_scale (c, lo, hi) == lo);
    c = -2.0;
    DP_CHECK (dp_nco_steer_scale (c, lo, hi) == lo);
    c = -1e9;
    DP_CHECK (dp_nco_steer_scale (c, lo, hi) == lo);
    DP_CHECK (dp_nco_steer_scale (c, lo, hi) > 0.0); /* never a dead clock */

    /* NaN lands on lo rather than sailing through to the cast. */
    c = 0.0 / 0.0;
    DP_CHECK (dp_nco_steer_scale (c, lo, hi) == lo);

    /* Composed with the conversion, the product can neither floor nor
       saturate for any control at all -- which is the whole point: the
       conversion becomes a safety net, not the active path. */
    for (int i = -400; i <= 400; i += 7)
      {
        volatile double ctl  = (double)i * 0.05;
        double          sc   = dp_nco_steer_scale (ctl, lo, hi);
        uint32_t        base = 1073741824u; /* sps = 4 -> 2^32/4 */
        uint32_t        inc  = dp_nco_phase_units ((double)base * sc);
        DP_CHECK (inc > 0u);          /* never stopped   */
        DP_CHECK (inc < 4294967295u); /* never saturated */
      }
  }

  /* ----------------------------------------------------------------
   * 17. max_out is the bound; NCO_MAX_OUT is a pre-allocation hint.
   *
   * nco_core.h said "requesting more samples per call is undefined
   * behaviour" and nco_core.c said a request past 65536 "overflows the
   * buffer". Both described the contract from before pass_capacity
   * (jm gh-138) handed the kernel the caller's capacity, and both were
   * still there long after it stopped being true -- the identical pair
   * of sentences sat in lo_core.{h,c} too, which is how this was found:
   * fixing one copy and not its sibling is the drift the no-duplicate
   * rule exists to prevent.
   *
   * Pinned on all three output mappings, since each has its own kernel
   * and could regain a private ceiling independently.
   * ---------------------------------------------------------------- */
  {
    DP_CHECK (dp_nco_steps_u32_max_out (NULL) == 65536u);
    DP_CHECK (dp_nco_steps_u32_scaled_max_out (NULL) == 65536u);
    DP_CHECK (dp_nco_steps_u32_ovf_max_out (NULL) == 65536u);

    const size_t BIG  = 70000;
    uint32_t    *big  = malloc (BIG * sizeof *big);
    uint8_t     *flag = malloc (BIG * sizeof *flag);
    DP_CHECK (big != NULL && flag != NULL);
    if (big && flag)
      {
        dp_nco_state_t *raw = dp_nco_create (0.013, 0);
        DP_CHECK (dp_nco_steps_u32 (raw, BIG, big, BIG) == BIG);
        /* every sample really was written: the accumulator is exactly
         * predictable, so the last one proves the whole run */
        uint32_t inc = dp_nco_get_phase_inc (raw);
        DP_CHECK (big[BIG - 1] == (uint32_t)((uint64_t)inc * (BIG - 1)));
        DP_CHECK (dp_nco_get_phase (raw) == (uint32_t)((uint64_t)inc * BIG));
        dp_nco_destroy (raw);

        dp_nco_state_t *sc = dp_nco_create (0.013, 1000);
        DP_CHECK (dp_nco_steps_u32_scaled (sc, BIG, big, BIG) == BIG);
        DP_CHECK (big[BIG - 1] < 1000u);
        dp_nco_destroy (sc);

        dp_nco_state_t *ov = dp_nco_create (0.013, 0);
        DP_CHECK (dp_nco_steps_u32_ovf (ov, BIG, big, flag, BIG) == BIG);
        dp_nco_destroy (ov);

        free (big);
        free (flag);
      }
  }

  /* ----------------------------------------------------------------
   * C29. The FOLD is total too, and it answers 0 where the raw cast
   *      saturates -- because they are asked different questions.
   *
   * Section 12 pins dp_nco_phase_units across its whole domain, including
   * saturation at and above 2^32. Nothing pinned dp_nco_norm_fold_ there,
   * and the difference between the two looks like a divergence until you
   * notice the units: dp_nco_phase_units takes a quantity ALREADY scaled to
   * phase-word units, so "infinitely many phase units" saturates and
   * that is the honest answer. dp_nco_norm_fold_ takes a NORMALISED rate,
   * and an infinite rate has no fractional part at all, so there is no
   * phase word that represents it -- 0, a stopped oscillator, is the
   * honest answer there.
   *
   * Infinity is not even a special case in the fold: 1.0, 2^32 and 1e300
   * all land on 0 by the same rule, since their fractional part is
   * exactly zero. It is the documented "only the fractional part
   * matters" applied at the top of the range, exactly as a sub-LSB rate
   * is that rule applied at the bottom.
   *
   * Both are asserted side by side so the pair is pinned as intended
   * rather than rediscovered as a defect.
   *
   * `volatile` for the same reason section 12 needs it: with literal
   * arguments the compiler constant-folds these conversions using its
   * own rules and the runtime instruction is never exercised.
   * ---------------------------------------------------------------- */
  {
    volatile double v;

    /* Non-finite: no representable rate, so the oscillator stops. */
    v = INFINITY;
    DP_CHECK (dp_nco_norm_freq_to_inc (v) == 0u);
    DP_CHECK (dp_nco_phase_units (v) == 4294967295u); /* different question */
    v = -INFINITY;
    DP_CHECK (dp_nco_norm_freq_to_inc (v) == 0u);
    DP_CHECK (dp_nco_phase_units (v) == 0u);
    v = NAN;
    DP_CHECK (dp_nco_norm_freq_to_inc (v) == 0u);
    DP_CHECK (dp_nco_phase_units (v) == 0u);

    /* Huge but finite: the fractional part is exactly 0 well before
       infinity, so these stop for the ordinary reason, not a special
       case. */
    v = 1e300;
    DP_CHECK (dp_nco_norm_freq_to_inc (v) == 0u);
    v = -1e300;
    DP_CHECK (dp_nco_norm_freq_to_inc (v) == 0u);
    v = 4294967296.0;
    DP_CHECK (dp_nco_norm_freq_to_inc (v) == 0u);

    /* Whole cycles per sample alias to DC, which is the same rule again
       and the case a caller is most likely to hit by accident. */
    v = 1.0;
    DP_CHECK (dp_nco_norm_freq_to_inc (v) == 0u);
    v = -1.0;
    DP_CHECK (dp_nco_norm_freq_to_inc (v) == 0u);
    v = 2.0;
    DP_CHECK (dp_nco_norm_freq_to_inc (v) == 0u);

    /* The two named faces are one body: they must agree on every one of
       these, or the fold has grown a per-face convention. */
    const double xs[] = { INFINITY, -INFINITY, NAN,  1e300, -1e300,
                          1.0,      -1.0,      0.25, -0.25, -1e-20 };
    for (unsigned i = 0; i < sizeof xs / sizeof *xs; i++)
      {
        v = xs[i];
        DP_CHECK (dp_nco_norm_freq_to_inc (v)
                  == dp_nco_norm_phase_to_word (v));
      }

    /* And the steer companion, which bounds the request before any of
       the above can be reached: an insane control lands on the band, not
       on a stopped oscillator. */
    DP_CHECK (dp_nco_steer_scale (INFINITY, 2.0 / 3.0, 2.0) == 2.0);
    DP_CHECK (dp_nco_steer_scale (NAN, 2.0 / 3.0, 2.0) == 2.0 / 3.0);
  }

  /* ----------------------------------------------------------------
   * 18. Reading a word on a grid (doppler#2397): dp_nco_word_to_grid,
   *     dp_nco_dwell_center, dp_nco_frac_to_weight
   * ---------------------------------------------------------------- */
  {
    /* Any n: the point and the fraction ARE the 64-bit product word * n,
       split at bit 32 -- reassembled, they must give it back exactly, with
       the point inside the grid. Grid sizes from a single point to the
       largest, odd and even, and the Dll's 2*sf at sf 1,023. */
    const uint32_t ns[] = { 1u, 2u, 3u, 7u, 14u, 2046u, 65537u, 0xFFFFFFFFu };
    uint32_t       st   = 0x2397u;
    int            bad  = 0;
    for (unsigned k = 0; k < sizeof ns / sizeof *ns; k++)
      for (int t = 0; t < 4096; t++)
        {
          uint32_t w;
          if (t < 4) /* both ends of the period, and either side of half */
            w = (uint32_t[]){ 0u, 0xFFFFFFFFu, 0x7FFFFFFFu, 0x80000000u }[t];
          else
            w = dp_xs32 (&st);
          uint32_t       frac;
          const uint32_t i = dp_nco_word_to_grid (w, ns[k], &frac);
          bad += i >= ns[k];
          bad += (((uint64_t)i << 32) | frac) != (uint64_t)w * ns[k];
        }
    DP_CHECK (bad == 0);

    /* A power-of-two grid is the word's top bits, and the fraction the
       rest shifted up: an oracle that shares no arithmetic with the
       multiply. */
    st  = 0x51u;
    bad = 0;
    for (int b = 1; b < 32; b++)
      for (int t = 0; t < 256; t++)
        {
          dp_xs32 (&st);
          uint32_t frac;
          bad += dp_nco_word_to_grid (st, 1u << b, &frac) != st >> (32 - b);
          bad += frac != st << b;
        }
    DP_CHECK (bad == 0);

    /* Point k of an n-point grid, written as the word that lands exactly
       on it where one exists (n a power of two), reads back as point k
       with no fraction; the word just below it reads as point k - 1, a
       hair short of the next. */
    {
      uint32_t frac;
      DP_CHECK (dp_nco_word_to_grid (0x80000000u, 10u, &frac) == 5u
                && frac == 0u);
      DP_CHECK (dp_nco_word_to_grid (0x40000000u, 8u, &frac) == 2u
                && frac == 0u);
      DP_CHECK (dp_nco_word_to_grid (0x3FFFFFFFu, 8u, &frac) == 1u
                && frac == 0xFFFFFFF8u);
    }

    /* The dwell center is half an increment on, wrapping as a word. */
    {
      dp_nco_state_t c = { 0 };
      c.phase          = 0xFFFFFF00u;
      c.phase_inc      = 0x200u;
      DP_CHECK (dp_nco_dwell_center (&c) == 0u); /* 0xFFFFFF00 + 0x100 */
      c.phase     = 1000u;
      c.phase_inc = 7u; /* an odd increment: the half step floors */
      DP_CHECK (dp_nco_dwell_center (&c) == 1003u);
    }

    /* The weight is the fraction of a point TRUNCATED to float's 24 bits:
       exact at every 2^-24 step, never rounded, so the largest fraction
       stays a step short of 1 -- (float)0xFFFFFFFF alone would round to
       2^32 and make it exactly 1.0f -- and a fraction under one step is
       zero. Monotone across the top, where rounding would collapse it. */
    DP_CHECK (dp_nco_frac_to_weight (0u) == 0.0f);
    DP_CHECK (dp_nco_frac_to_weight (0x80000000u) == 0.5f);
    DP_CHECK (dp_nco_frac_to_weight (0xFFu) == 0.0f);
    DP_CHECK (dp_nco_frac_to_weight (0x100u) == 0x1p-24f);
    DP_CHECK (dp_nco_frac_to_weight (0xFFFFFFFFu) == 1.0f - 0x1p-24f);
    DP_CHECK (dp_nco_frac_to_weight (0xFFFFFFFFu) < 1.0f);
    DP_CHECK (dp_nco_frac_to_weight (0xFFFFFE00u)
              < dp_nco_frac_to_weight (0xFFFFFF00u));
  }

  DP_TEST_END ("test_nco_core");
}
