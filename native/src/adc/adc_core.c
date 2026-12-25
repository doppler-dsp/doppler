#include "doppler/adc/adc_core.h"
#include "doppler/jm_simd.h"

#define ADC_RNG_SEED 0x12345678u

dp_adc_state_t *
dp_adc_create (int bits, float dbfs, int dithering)
{
  if (bits < 1 || bits > 64 || dithering < 0)
    return NULL;
  dp_adc_state_t *obj = calloc (1, sizeof (*obj));
  if (!obj)
    return NULL;
  obj->bits      = bits;
  obj->dbfs      = dbfs;
  obj->dithering = dithering;
  obj->rng       = ADC_RNG_SEED;
  /* ldexp(1.0, bits-1) == 2^(bits-1) exactly in double for bits<=64. */
  obj->scale = ldexp (1.0, bits - 1) * pow (10.0, -(double)dbfs / 20.0);
  /* For bits==64, 1u<<63 is INT64_MIN; handle via bit pattern directly. */
  if (bits < 64)
    {
      obj->clip_max = (int64_t)((UINT64_C (1) << (bits - 1)) - 1);
      obj->clip_min = -(int64_t)(UINT64_C (1) << (bits - 1));
    }
  else
    {
      obj->clip_max = INT64_MAX;
      obj->clip_min = INT64_MIN;
    }
  return obj;
}

void
dp_adc_destroy (dp_adc_state_t *state)
{
  free (state);
}

void
dp_adc_reset (dp_adc_state_t *state)
{
  state->clipped = 0;
  state->rng     = ADC_RNG_SEED;
}

/* A blob's rng must be nonzero. create and reset seed it nonzero, and
 * xorshift32 never reaches 0 from a nonzero state; a 0 would stop the dither
 * silently, so the checked form refuses it (#2142). */
static int
adc_state_ok (const dp_adc_state_t *s)
{
  return s->rng != 0;
}

/* Serializable state — whole-struct POD snapshot, pointer-free, refusing a
 * snapshot adc_state_ok() rejects (see DP_DEFINE_POD_STATE_CHECKED in
 * dp_state.h). */
DP_DEFINE_POD_STATE_CHECKED (dp_adc, dp_adc_state_t, DP_ADC_STATE_MAGIC,
                             DP_ADC_STATE_VERSION, adc_state_ok)

JM_HOT void
dp_adc_steps (dp_adc_state_t *state, const float *input, int64_t *output,
              size_t n)
{
  if (!state->dithering)
    {
      /* Hot path: SIMD-width float multiply, scalar int64 convert.
       * The multiply is the dominant cost; the per-lane scalar round
       * and clamp are cheap relative to the float load + scale. */
      size_t i = 0;
#if JM_SIMD_WIDTH_F32 > 1
      const float  scale_f = (float)state->scale;
      const size_t stride  = JM_SIMD_WIDTH_F32;
      JM_VEC_F32   sv      = JM_SPLAT_F32 (scale_f);
      float        tmp[JM_SIMD_WIDTH_F32];
      for (; i + stride <= n; i += stride)
        {
          JM_VEC_F32 v = JM_MUL_F32 (JM_LOAD_F32 (input + i), sv);
          JM_STORE_F32 (tmp, v);
          for (size_t k = 0; k < stride; k++)
            {
              /* The flag latches on the quantity step() latches on -- the
                 double-precision scaled value, BEFORE rounding -- so
                 whether a sample in (clip_max, clip_max + 0.5) clips does
                 not depend on which path it took (#2651). Only the code
                 comes from the float32 product. */
              const double sd = (double)input[i + k] * state->scale;
              state->clipped |= (uint8_t)(sd > (double)state->clip_max
                                          || sd < (double)state->clip_min);
              int64_t q = llroundf (tmp[k]);
              if (q > state->clip_max)
                q = state->clip_max;
              else if (q < state->clip_min)
                q = state->clip_min;
              output[i + k] = q;
            }
        }
#endif
      for (; i < n; i++)
        output[i] = dp_adc_step (state, input[i]);
      return;
    }
  /* Dither path: sequential PRNG — scalar loop preserves state ordering. */
  for (size_t i = 0; i < n; i++)
    output[i] = dp_adc_step (state, input[i]);
}
