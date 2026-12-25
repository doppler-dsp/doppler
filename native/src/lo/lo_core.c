/**
 * @file lo_core.c
 * @brief Local oscillator: NCO + 2^16 sin/cos LUT → CF32 phasors.
 *
 * Scalar throughout.  Two AVX-512 kernels lived here and were removed:
 * `-march=x86-64-v2` is the shipped baseline, so `__AVX512F__` was never
 * defined in any wheel or CI job and neither kernel was compiled, let
 * alone tested — while the `steps_ctrl` one folded its control in
 * float32 where the scalar path folds in double through the shared
 * primitive, so the same object would have produced different phase
 * increments on the one configuration that did build it.  Two
 * implementations, one of them unreachable and the two disagreeing, is
 * strictly worse than one.  See docs/design/nco.md §10.
 */
#include "doppler/lo/lo_core.h"
#include "doppler/dp_once.h"

#include <math.h>
#include <string.h>

/* ------------------------------------------------------------------
 * Sine LUT — 2^16 single-precision entries.
 *
 * LUT index is the top 16 bits of the 32-bit phase accumulator:
 *   idx    = (uint16_t)(phase >> 16)
 *   sin(θ) = dp_lo_sin_lut[idx]
 *   cos(θ) = dp_lo_sin_lut[(uint16_t)(idx + DP_LO_LUT_QTR)]
 *
 * DP_LO_LUT_QTR = N/4 = 16384 shifts by π/2, mapping sin → cos without
 * extra storage.  The uint16_t cast wraps at 65536 branchlessly.
 *
 * 65536 floats × 4 bytes = 256 KB — fits in L2 on all modern CPUs.
 * SFDR: ~96 dBc from 16-bit phase truncation.
 * ------------------------------------------------------------------ */
/* DP_LO_LUT_BITS / DP_LO_LUT_SIZE / DP_LO_LUT_QTR are defined in lo_core.h so
 * the inline dp_lo_step() in the header can share them. */

/* Definition of the LUT declared `extern` in lo_core.h.  Filled lazily by
 * lut_init() on the first dp_lo_create()/dp_lo_init(); read-only afterwards.
 * Under dp_once, never a plain ready flag: the first create can come from
 * several threads at once (Plan.prepare's parallel builds, any GIL-free
 * caller), and a flag let one read a half-written table (doppler#2328).
 */
float            dp_lo_sin_lut[DP_LO_LUT_SIZE];
static dp_once_t lut_once = DP_ONCE_INIT;

static void
lut_build (void)
{
  for (unsigned i = 0; i < DP_LO_LUT_SIZE; i++)
    dp_lo_sin_lut[i]
        = sinf (2.0f * (float)M_PI * (float)i / (float)DP_LO_LUT_SIZE);
}

static void
lut_init (void)
{
  dp_once (&lut_once, lut_build);
}

/* ================================================================== */
/* Lifecycle                                                           */
/* ================================================================== */

void
dp_lo_init (dp_lo_state_t *state, double norm_freq)
{
  lut_init ();
  state->phase     = 0;
  state->phase_inc = dp_nco_norm_freq_to_inc (norm_freq);
  state->norm_freq = norm_freq;
}

dp_lo_state_t *
dp_lo_create (double norm_freq)
{
  dp_lo_state_t *state = malloc (sizeof (*state));
  if (!state)
    return NULL;
  dp_lo_init (state, norm_freq);
  return state;
}

void
dp_lo_destroy (dp_lo_state_t *state)
{
  free (state);
}

void
dp_lo_reset (dp_lo_state_t *state)
{
  state->phase = 0;
}

/* ================================================================== */
/* Properties                                                          */
/* ================================================================== */

double
dp_lo_get_norm_freq (const dp_lo_state_t *state)
{
  return state->norm_freq;
}

void
dp_lo_set_norm_freq (dp_lo_state_t *state, double norm_freq)
{
  state->phase_inc = dp_nco_norm_freq_to_inc (norm_freq);
  state->norm_freq = norm_freq;
}

uint32_t
dp_lo_get_phase (const dp_lo_state_t *state)
{
  return state->phase;
}

void
dp_lo_set_phase (dp_lo_state_t *state, uint32_t phase)
{
  state->phase = phase;
}

/* ── Serializable state — standard envelope + phase (the only per-sample
 * state); see dp_state.h. ───────────────────────────────────────────────── */

size_t
dp_lo_state_bytes (const dp_lo_state_t *state)
{
  (void)state;
  return sizeof (dp_state_hdr_t) + sizeof (uint32_t);
}

void
dp_lo_get_state (const dp_lo_state_t *state, void *blob)
{
  dp_writer_t w = dp_writer_init (blob, dp_lo_state_bytes (state));
  dp_w_hdr (&w, DP_LO_STATE_MAGIC, DP_LO_STATE_VERSION,
            dp_lo_state_bytes (state));
  dp_w_u32 (&w, state->phase);
}

int
dp_lo_set_state (dp_lo_state_t *state, const void *blob)
{
  int rc = dp_state_validate (blob, dp_lo_state_bytes (state),
                              DP_LO_STATE_MAGIC, DP_LO_STATE_VERSION);
  if (rc != DP_OK)
    return rc;
  dp_reader_t r = dp_reader_init (blob, dp_lo_state_bytes (state));
  r.off         = sizeof (dp_state_hdr_t);
  state->phase  = dp_r_u32 (&r);
  return DP_OK;
}

uint32_t
dp_lo_get_phase_inc (const dp_lo_state_t *state)
{
  return state->phase_inc;
}

/* ================================================================== */
/* Block generators                                                    */
/* ================================================================== */

/*
 * Pre-allocated buffer size for all generator methods: what the Python
 * binding allocates at create time, NOT a ceiling on the call.  Since
 * pass_capacity (jm gh-138) every generator here is told the caller's
 * capacity and clamps to it, and the binding grows its buffer on demand,
 * so a larger request is served rather than overrunning anything.  This
 * comment claimed the opposite until it was measured.
 */
#define LO_MAX_OUT 65536u

size_t
dp_lo_steps_max_out (dp_lo_state_t *state)
{
  (void)state;
  return LO_MAX_OUT;
}

size_t
dp_lo_steps_ctrl_max_out (dp_lo_state_t *state)
{
  (void)state;
  return LO_MAX_OUT;
}

size_t
dp_lo_mix_down_max_out (dp_lo_state_t *state)
{
  (void)state;
  return LO_MAX_OUT;
}

/* ================================================================== */
/* Execute — free-running                                              */
/* ================================================================== */

size_t
dp_lo_steps (dp_lo_state_t *state, size_t n, float _Complex *out,
             size_t max_out)
{
  /* Emission stops at the caller's capacity (jm gh-138). */
  if (n > max_out)
    n = max_out;
  uint32_t ph  = state->phase;
  uint32_t inc = state->phase_inc;
  for (size_t i = 0; i < n; i++)
    {
      uint16_t idx = (uint16_t)(ph >> (32u - DP_LO_LUT_BITS));
      out[i]
          = CMPLXF (dp_lo_sin_lut[(uint16_t)(idx + (uint16_t)DP_LO_LUT_QTR)],
                    dp_lo_sin_lut[idx]);
      ph += inc;
    }
  state->phase = ph;
  return n;
}

/* ================================================================== */
/* Execute — with per-sample FM control port                           */
/* ================================================================== */

size_t
dp_lo_steps_ctrl (dp_lo_state_t *state, const double *ctrl, size_t ctrl_len,
                  float _Complex *out, size_t max_out)
{
  /* Emission stops at the caller's capacity (jm gh-138). */
  if (ctrl_len > max_out)
    ctrl_len = max_out;
  uint32_t ph  = state->phase;
  uint32_t inc = state->phase_inc;
  for (size_t i = 0; i < ctrl_len; i++)
    {
      uint32_t ctrl_inc = dp_nco_norm_freq_to_inc (ctrl[i]);
      uint16_t idx      = (uint16_t)(ph >> (32u - DP_LO_LUT_BITS));
      out[i]
          = CMPLXF (dp_lo_sin_lut[(uint16_t)(idx + (uint16_t)DP_LO_LUT_QTR)],
                    dp_lo_sin_lut[idx]);
      ph += inc + ctrl_inc;
    }
  state->phase = ph;
  return ctrl_len;
}

/* ================================================================== */
/* Mix a block down at one control word                                */
/* ================================================================== */

/* Samples between exact phasors. Longer spreads the cost of one over more
 * samples and holds a longer table of steps. */
#define LO_MIX_BLOCK 128u

/* The phasor at any phase word: the table's, turned by the low 16 bits its
 * index drops. That angle d is under 2 pi / 65536, so cos d = 1 and
 * sin d = d are within d^2 / 2 = 5e-9. */
static JM_FORCEINLINE void
lo_phasor (uint32_t ph, float *c, float *s)
{
  const uint16_t idx = (uint16_t)(ph >> (32u - DP_LO_LUT_BITS));
  const float    c0 = dp_lo_sin_lut[(uint16_t)(idx + (uint16_t)DP_LO_LUT_QTR)];
  const float    s0 = dp_lo_sin_lut[idx];
  const float d = (float)(2.0 * 3.14159265358979323846
                          * dp_nco_word_to_norm (ph & (DP_LO_LUT_SIZE - 1u)));
  *c            = c0 - d * s0;
  *s            = s0 + d * c0;
}

size_t
dp_lo_mix_down (dp_lo_state_t *state, const float _Complex *x, size_t x_len,
                double ctrl, float _Complex *out, size_t max_out)
{
  /* Emission stops at the caller's capacity (jm gh-138). */
  const size_t   len = x_len < max_out ? x_len : max_out;
  size_t         n   = len;
  const uint32_t inc = state->phase_inc + dp_nco_norm_freq_to_inc (ctrl);
  uint32_t       ph  = state->phase;
  /* The phasor m samples on from any phase, m below a block. */
  float        uc[LO_MIX_BLOCK], us[LO_MIX_BLOCK];
  const size_t steps = n < LO_MIX_BLOCK ? n : LO_MIX_BLOCK;
  for (size_t m = 0; m < steps; m++)
    lo_phasor ((uint32_t)m * inc, &uc[m], &us[m]);
  /* Written on the real and imaginary parts, so the compiler makes lanes of
     it at whatever width the build has. */
  const float *JM_RESTRICT xf = (const float *)x;
  float *JM_RESTRICT       yf = (float *)out;
  while (n > 0)
    {
      const size_t k = n < LO_MIX_BLOCK ? n : LO_MIX_BLOCK;
      float        ac, as;
      lo_phasor (ph, &ac, &as);
      for (size_t m = 0; m < k; m++)
        {
          const float c = ac * uc[m] - as * us[m];
          const float s = as * uc[m] + ac * us[m];
          yf[2 * m]     = xf[2 * m] * c + xf[2 * m + 1] * s;
          yf[2 * m + 1] = xf[2 * m + 1] * c - xf[2 * m] * s;
        }
      ph += (uint32_t)k * inc;
      xf += 2 * k;
      yf += 2 * k;
      n -= k;
    }
  state->phase = ph;
  return len;
}
