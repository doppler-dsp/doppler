/**
 * @file ddcr_core.c
 * @brief Real-input Digital Down-Converter implementation.
 *
 * dp_hbdecim_r2c_execute → dp_lo_steps → element-wise multiply →
 * dp_RateConverter_execute; the control-port variants replace dp_lo_steps with
 * a per-sample dp_lo_step_ctrl and dp_RateConverter_execute with
 * dp_RateConverter_execute_ctrl, and the push forms do the same one sample at
 * a time.  Identical to ddc/ddc_core.c from the LO onwards.
 */
#include "doppler/ddcr/ddcr_core.h"
#include "doppler/RateConverter/RateConverter_core.h"
#include "doppler/RateConverter/RateConverter_private.h"
#include "doppler/ddcr/ddcr_private.h"
#include "doppler/hbdecim/hbdecim_private.h"
#include "doppler/hbdecim/hbdecim_r2c_core.h"
#include "doppler/lo/lo_core.h"

#include "doppler/clib_common.h"
#include "doppler/dp_complex.h"
#include "doppler/dp_one_body_private.h"
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------
 * Default halfband FIR coefficients — 19-tap Kaiser prototype.
 *
 * Computed from _halfband_bank(atten=60.0, pb=0.4, sb=0.6), FIR branch.
 * Spectral spec (normalised to intermediate rate fs_in/2):
 *   passband  ≤ 0.4,  stopband  ≥ 0.6,  rejection ≥ 60 dB
 * ------------------------------------------------------------------ */
#define DDC_HB_TAPS 19
static const float s_hb_fir[DDC_HB_TAPS] = {
  1.5790532343089580e-03f,
  -4.6757734380662441e-03f,
  1.0443178936839104e-02f,
  -2.0174624398350716e-02f,
  3.5798925906419754e-02f,
  -6.0866370797157288e-02f,
  1.0411340743303299e-01f,
  -1.9753780961036682e-01f,
  6.3160091638565063e-01f,
  6.3160091638565063e-01f,
  -1.9753780961036682e-01f,
  1.0411340743303299e-01f,
  -6.0866370797157288e-02f,
  3.5798925906419754e-02f,
  -2.0174624398350716e-02f,
  1.0443178936839104e-02f,
  -4.6757734380662441e-03f,
  1.5790532343089580e-03f,
  0.0f,
};

static dp_ddcr_state_t *
ddcr_ddcr_new (double norm_freq, double rate, int compensate, int pulse,
               double beta, size_t span, double pulse_sps, size_t num_phases,
               int arms)
{
  if (rate <= 0.0 || rate >= 0.5)
    return NULL;
  dp_ddcr_state_t *s = malloc (sizeof *s);
  if (!s)
    return NULL;

  s->r2c = dp_hbdecim_r2c_create (DDC_HB_TAPS, s_hb_fir);
  if (!s->r2c)
    {
      free (s);
      return NULL;
    }
  s->lo = dp_lo_create (norm_freq);
  if (!s->lo)
    {
      dp_hbdecim_r2c_destroy (s->r2c);
      free (s);
      return NULL;
    }
  /*
   * The halfband decimates by 2, so the cascade sees fs_in/2.  To achieve
   * total rate = fs_out/fs_in it must run at 2*rate.  The pulse / compensate
   * contract is identical to dp_ddc_create_matched()'s.
   */
  s->rc = (pulse == DP_RC_PULSE_NONE)
              ? dp_RateConverter_create (2.0 * rate, compensate)
              : dp_RateConverter_create_matched_scaled (2.0 * rate, 1, pulse,
                                                        beta, span, pulse_sps,
                                                        num_phases, arms);
  if (!s->rc)
    {
      dp_lo_destroy (s->lo);
      dp_hbdecim_r2c_destroy (s->r2c);
      free (s);
      return NULL;
    }
  s->rate        = rate;
  s->consumed    = 0;
  s->scratch     = NULL; /* grown by the first execute */
  s->scratch_cap = 0;
  /* See ddc_core.c: a one-symbol-wide rectangle sampled fewer than four
     times per symbol is a two- or three-tap matched filter. */
  s->narrow_pulse = (pulse == DP_RC_PULSE_IANDD && pulse_sps < 4.0);
  return s;
}

dp_ddcr_state_t *
dp_ddcr_create (double norm_freq, double rate, int compensate)
{
  return ddcr_ddcr_new (norm_freq, rate, compensate, DP_RC_PULSE_NONE, 0.0, 0,
                        0.0, 0, DP_RC_ARM_SAMPLED);
}

dp_ddcr_state_t *
dp_ddcr_create_matched (double norm_freq, double rate, int pulse, double beta,
                        size_t span, double pulse_sps, size_t num_phases)
{
  return dp_ddcr_create_matched_scaled (norm_freq, rate, pulse, beta, span,
                                        pulse_sps, num_phases,
                                        DP_RC_ARM_SAMPLED);
}

dp_ddcr_state_t *
dp_ddcr_create_matched_scaled (double norm_freq, double rate, int pulse,
                               double beta, size_t span, double pulse_sps,
                               size_t num_phases, int arms)
{
  if (pulse == DP_RC_PULSE_NONE)
    return NULL;
  return ddcr_ddcr_new (norm_freq, rate, 1, pulse, beta, span, pulse_sps,
                        num_phases, arms);
}

void
dp_ddcr_destroy (dp_ddcr_state_t *s)
{
  if (!s)
    return;
  dp_hbdecim_r2c_destroy (s->r2c);
  dp_lo_destroy (s->lo);
  dp_RateConverter_destroy (s->rc);
  free (s->scratch);
  free (s);
}

void
dp_ddcr_reset (dp_ddcr_state_t *s)
{
  dp_hbdecim_r2c_reset (s->r2c);
  dp_lo_reset (s->lo);
  dp_RateConverter_reset (s->rc);
}

/* ── Serializable state — standard envelope + the chain's leaf serializers ───
 * Layout: [dp_state_hdr_t][dp_ddcr_extra_t][r2c][lo][rc], children in
 * signal-chain order; see dp_state.h. */

size_t
dp_ddcr_state_bytes (const dp_ddcr_state_t *s)
{
  return sizeof (dp_state_hdr_t) + sizeof (dp_ddcr_extra_t)
         + dp_hbdecim_r2c_state_bytes (s->r2c) + dp_lo_state_bytes (s->lo)
         + dp_RateConverter_state_bytes (s->rc);
}

void
dp_ddcr_get_state (const dp_ddcr_state_t *s, void *blob)
{
  DP_GET_OPEN (DP_DDCR_STATE_MAGIC, DP_DDCR_STATE_VERSION,
               dp_ddcr_state_bytes (s));
  dp_w_f64 (&_w, s->rate); /* dp_ddcr_extra_t */
  DP_W_CHILD (&_w, dp_hbdecim_r2c, s->r2c);
  DP_W_CHILD (&_w, dp_lo, s->lo);
  DP_W_CHILD (&_w, dp_RateConverter, s->rc);
}

int
dp_ddcr_set_state (dp_ddcr_state_t *s, const void *blob)
{
  DP_SET_OPEN (DP_DDCR_STATE_MAGIC, DP_DDCR_STATE_VERSION,
               dp_ddcr_state_bytes (s));
  if (dp_r_f64 (&_r) != s->rate) /* dp_ddcr_extra_t.rate is the layout key */
    return DP_ERR_INVALID;
  DP_R_CHILD (&_r, dp_hbdecim_r2c, s->r2c);
  DP_R_CHILD (&_r, dp_lo, s->lo);
  DP_R_CHILD (&_r, dp_RateConverter, s->rc);
  return DP_OK;
}

DP_DEFINE_RUN (dp_ddcr, dp_ddcr_state_t, float, float _Complex)

double
dp_ddcr_get_norm_freq (const dp_ddcr_state_t *s)
{
  return dp_lo_get_norm_freq (s->lo);
}

void
dp_ddcr_set_norm_freq (dp_ddcr_state_t *s, double norm_freq)
{
  dp_lo_set_norm_freq (s->lo, norm_freq);
}

double
dp_ddcr_get_rate (const dp_ddcr_state_t *s)
{
  return s->rate;
}

/* The R2C halfband's delay at the input rate, plus the cascade's at the
   halfband's output rate, which is half the input's: each intermediate
   sample is two input samples.  The LO mixes sample by sample and delays
   nothing. */
double
dp_ddcr_get_group_delay (const dp_ddcr_state_t *s)
{
  return dp_hbdecim_r2c_get_group_delay (s->r2c)
         + 2.0 * dp_RateConverter_get_group_delay (s->rc);
}

/* The R2C halfband first, then the cascade's stages. */
size_t
dp_ddcr_num_stages (const dp_ddcr_state_t *s)
{
  return 1 + dp_RateConverter_num_stages (s->rc);
}

const char *
dp_ddcr_stages_value (const dp_ddcr_state_t *s, size_t i)
{
  if (i == 0)
    return "HalfbandDecimatorR2C";
  return dp_RateConverter_stages_value (s->rc, i - 1);
}

/* The most the halfband gives the cascade for x_len samples: one for two, and
   it may hold one of a pair. */
static size_t
ddcr_hb_max_out (size_t x_len)
{
  return x_len / 2 + x_len % 2;
}

size_t
dp_ddcr_execute_max_out (dp_ddcr_state_t *s, size_t x_len)
{
  return dp_RateConverter_execute_max_out (s->rc, ddcr_hb_max_out (x_len));
}

size_t
dp_ddcr_execute_ctrl_max_out (dp_ddcr_state_t *s, size_t x_len,
                              double rate_ctrl)
{
  return dp_RateConverter_execute_ctrl_max_out (s->rc, ddcr_hb_max_out (x_len),
                                                rate_ctrl);
}

size_t
dp_ddcr_execute_ctrl_push_max_out (dp_ddcr_state_t *s, double rate_ctrl)
{
  return dp_ddcr_execute_ctrl_max_out (s, 1u, rate_ctrl);
}

/* The scratch, grown to at least @p need samples and kept (doppler#2650):
 * a steady stream allocates once, not per call. The growth aborts on OOM
 * (dp_xrealloc, the library's grow-on-demand scratch rule): returning 0 for
 * a failed growth looked exactly like "no output yet", and no caller could
 * tell it to retry (#2647). */
static float _Complex *
ddcr_scratch (dp_ddcr_state_t *s, size_t need)
{
  if (s->scratch_cap < need)
    {
      s->scratch     = dp_xreallocn (s->scratch, need, sizeof *s->scratch);
      s->scratch_cap = need;
    }
  return s->scratch;
}

size_t
dp_ddcr_consumed (const dp_ddcr_state_t *s)
{
  /* The cascade was handed the halfband's samples, not the block's: only
     whether it lost some is its answer. */
  return dp_RateConverter_consumed (s->rc) ? s->consumed : 0;
}

size_t
dp_ddcr_execute (dp_ddcr_state_t *s, const float *in, size_t n_in,
                 float _Complex *out, size_t max_out)
{
  s->consumed = n_in;
  if (n_in == 0)
    return 0;

  /* One buffer holds the halfband output and the mixed block. */
  size_t          hb_max = n_in / 2 + 2;
  float _Complex *hb_buf = ddcr_scratch (s, 2 * hb_max);
  float _Complex *mix    = hb_buf + hb_max;

  /* Step 1: halfband R2C decimation (2:1). */
  size_t n_hb = dp_hbdecim_r2c_execute (s->r2c, in, n_in, hb_buf, hb_max);
  if (n_hb == 0)
    {
      dp__RateConverter_set_consumed (s->rc, 1); /* only held */
      return 0;
    }

  /* Step 2: LO mix at intermediate rate. Every sample is multiplied by the
     same scalar code, here, on the control port and in the push form, so the
     three agree to the last bit (ddcr_extra.cmake turns contraction off). */
  dp_lo_steps (s->lo, n_hb, mix, n_hb);
  DP_SCALAR_LOOP
  for (size_t i = 0; i < n_hb; i++)
    mix[i] = hb_buf[i] * mix[i];

  /* Step 3: rate-convert to target output rate. */
  return dp_RateConverter_execute (s->rc, mix, n_hb, out, max_out);
}

size_t
dp_ddcr_execute_ctrl (dp_ddcr_state_t *s, const float *x, size_t n_in,
                      double rate_ctrl, double freq_ctrl, float _Complex *out,
                      size_t max_out)
{
  s->consumed = n_in;
  if (n_in == 0)
    return 0;

  size_t          hb_max = n_in / 2 + 2;
  float _Complex *hb_buf = ddcr_scratch (s, hb_max);

  size_t n_hb = dp_hbdecim_r2c_execute (s->r2c, x, n_in, hb_buf, hb_max);
  if (n_hb == 0)
    {
      dp__RateConverter_set_consumed (s->rc, 1); /* only held */
      return 0;
    }

  /* The LO runs at the intermediate rate, so the frequency control is applied
     once per halfband output — not once per ADC sample. */
  DP_SCALAR_LOOP
  for (size_t i = 0; i < n_hb; i++)
    hb_buf[i] = hb_buf[i] * dp_lo_step_ctrl (s->lo, freq_ctrl);

  return dp_RateConverter_execute_ctrl (s->rc, hb_buf, n_hb, rate_ctrl, out,
                                        max_out);
}

size_t
dp_ddcr_execute_ctrl_push_tap (dp_ddcr_state_t *s, float x, double rate_ctrl,
                               double freq_ctrl, float _Complex *out,
                               size_t max_out, float _Complex *lo_out,
                               int *n_lo)
{
  return dp_ddcr_execute_ctrl_push_tap2 (s, x, rate_ctrl, freq_ctrl, out,
                                         max_out, lo_out, n_lo, NULL, NULL);
}

/* One body for the tap and the paired push (see ddc_core.c): a NULL
   @p dout is the tap form. */
static inline size_t
ddcr_push_impl (dp_ddcr_state_t *s, float x, double rate_ctrl,
                double freq_ctrl, float _Complex *out, float _Complex *dout,
                uint32_t *arm, double *cu, size_t max_out,
                float _Complex *lo_out, int *n_lo, float _Complex *pre_out,
                int *n_pre)
{
  /* The 2:1 halfband is the block API's own state machine — one sample in,
     0 or 1 intermediate samples out.  Half the pushes end here, and on those
     the LO does not step at all, so there is no post-LO sample to tap. */
  s->consumed = 1;
  float _Complex z;
  if (dp_hbdecim_r2c_execute (s->r2c, &x, 1, &z, 1) == 0)
    {
      dp__RateConverter_set_consumed (s->rc, 1); /* only held */
      if (n_lo)
        *n_lo = 0;
      if (n_pre)
        *n_pre = 0;
      return 0;
    }

  z = z * dp_lo_step_ctrl (s->lo, freq_ctrl);
  if (lo_out)
    *lo_out = z;
  if (n_lo)
    *n_lo = 1;
  if (dout)
    return dp_RateConverter_execute_ctrl_push_pair (
        s->rc, z, rate_ctrl, out, dout, arm, cu, max_out, pre_out, n_pre);
  return dp_RateConverter_execute_ctrl_push_tap (s->rc, z, rate_ctrl, out,
                                                 max_out, pre_out, n_pre);
}

size_t
dp_ddcr_execute_ctrl_push_tap2 (dp_ddcr_state_t *s, float x, double rate_ctrl,
                                double freq_ctrl, float _Complex *out,
                                size_t max_out, float _Complex *lo_out,
                                int *n_lo, float _Complex *pre_out, int *n_pre)
{
  return ddcr_push_impl (s, x, rate_ctrl, freq_ctrl, out, NULL, NULL, NULL,
                         max_out, lo_out, n_lo, pre_out, n_pre);
}

size_t
dp__ddcr_push_until (dp_ddcr_state_t *s, const float *x, size_t *n, size_t k,
                     double rate_ctrl, double freq_ctrl, float _Complex *mix,
                     float _Complex *out, size_t max_out)
{
  /* Two inputs an output of the half-band, less the one it may hold. */
  size_t m          = 2u * dp__RateConverter_inputs_until (s->rc, k, rate_ctrl)
                      - (size_t)dp__hbdecim_r2c_holds (s->r2c);
  m                 = m < *n ? m : *n;
  *n                = m;
  s->consumed       = 1; /* as the last push leaves it */
  const size_t n_hb = dp_hbdecim_r2c_execute (s->r2c, x, m, mix, m / 2u + 1u);
  if (n_hb == 0)
    {
      dp__RateConverter_set_consumed (s->rc, 1); /* only held */
      return 0;
    }
  /* On a copy: the phase then stays in a register through the loop. */
  dp_lo_state_t lo = *s->lo;
  DP_SCALAR_LOOP
  for (size_t i = 0; i < n_hb; i++)
    mix[i] = mix[i] * dp_lo_step_ctrl (&lo, freq_ctrl);
  *s->lo = lo;
  return dp__RateConverter_push_block (s->rc, mix, n_hb, rate_ctrl, out,
                                       max_out);
}

size_t
dp_ddcr_execute_ctrl_push_pair (dp_ddcr_state_t *s, float x, double rate_ctrl,
                                double freq_ctrl, float _Complex *out,
                                float _Complex *dout, uint32_t *arm,
                                double *cu, size_t max_out,
                                float _Complex *lo_out, int *n_lo,
                                float _Complex *pre_out, int *n_pre)
{
  return ddcr_push_impl (s, x, rate_ctrl, freq_ctrl, out, dout, arm, cu,
                         max_out, lo_out, n_lo, pre_out, n_pre);
}

int
dp_ddcr_has_derivative (const dp_ddcr_state_t *s)
{
  return dp_RateConverter_has_derivative (s->rc);
}

double
dp_ddcr_get_bank_sps (const dp_ddcr_state_t *s)
{
  return dp_RateConverter_get_bank_sps (s->rc);
}

size_t
dp_ddcr_execute_ctrl_push (dp_ddcr_state_t *s, float x, double rate_ctrl,
                           double freq_ctrl, float _Complex *out,
                           size_t max_out)
{
  return dp_ddcr_execute_ctrl_push_tap (s, x, rate_ctrl, freq_ctrl, out,
                                        max_out, NULL, NULL);
}

bool
dp_ddcr_get_narrow_pulse (const dp_ddcr_state_t *s)
{
  return s->narrow_pulse;
}

bool
dp_ddcr_get_clipped (const dp_ddcr_state_t *s)
{
  return dp_RateConverter_get_clipped (s->rc) != 0;
}

int
dp_ddcr_set_telemetry (dp_ddcr_state_t *s, dp_tlm_t *tlm, const char *prefix,
                       uint32_t decim)
{
  return dp_RateConverter_set_telemetry (s->rc, tlm, prefix, decim);
}
