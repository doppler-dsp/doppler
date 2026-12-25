/**
 * @file ddc_core.c
 * @brief Digital Down-Converter implementation.
 *
 * Ddc: dp_lo_steps → element-wise multiply → dp_RateConverter_execute.  The
 * real-input twin lives in ddcr/ddcr_core.c.
 *
 * execute() allocates a temporary mix buffer per call.
 * For typical SDR block sizes (1 k–64 k samples) the Python GIL and
 * NumPy overhead dominate the malloc cost.
 *
 * RateConverter selects the cheapest cascade (CIC + optional HB +
 * polyphase) at create time, matching the rate automatically.
 *
 * The control-port variants replace dp_lo_steps with a per-sample
 * dp_lo_step_ctrl and dp_RateConverter_execute with
 * dp_RateConverter_execute_ctrl; the push forms do the same one sample at a
 * time.  Nothing else differs — the two ports are the LO's and the terminal
 * stage's own accumulators, steered in place.
 */
#include "doppler/ddc/ddc_core.h"
#include "doppler/RateConverter/RateConverter_core.h"
#include "doppler/RateConverter/RateConverter_private.h"
#include "doppler/ddc/ddc_private.h"
#include "doppler/lo/lo_core.h"

#include "doppler/dp_complex.h"
#include <stdlib.h>
#include <string.h>

/* The plain and matched constructors share everything but the terminal
   stage's bank, so they share a body; the two public entry points exist
   because they are different objects to a caller (and different Python
   flavors: DDC and MatchedDDC). */
static dp_ddc_state_t *
ddc_ddc_new (double norm_freq, double rate, int compensate, int pulse,
             double beta, size_t span, double pulse_sps, size_t num_phases,
             int arms)
{
  if (rate <= 0.0)
    return NULL;
  dp_ddc_state_t *s = malloc (sizeof *s);
  if (!s)
    return NULL;
  s->lo = dp_lo_create (norm_freq);
  if (!s->lo)
    {
      free (s);
      return NULL;
    }
  /* With a pulse, compensate = 1 unconditionally: on a CIC plan the droop
     fold is worth 28 dB for six taps per arm, folded into a bank the cascade
     already evaluates, so no matched-filter operating point wants it off. */
  s->rc = (pulse == DP_RC_PULSE_NONE)
              ? dp_RateConverter_create (rate, compensate)
              : dp_RateConverter_create_matched_scaled (
                    rate, 1, pulse, beta, span, pulse_sps, num_phases, arms);
  if (!s->rc)
    {
      dp_lo_destroy (s->lo);
      free (s);
      return NULL;
    }
  /* The rectangle is exactly one symbol wide, so its matched filter is a
     boxcar of pulse_sps taps: at 2 output samples per symbol that is a
     two-tap sum, which barely opens the eye (measured on the timing loop
     this feeds: lock statistic -0.34 at 2 against +0.95 at 4). The RRC
     spans many symbols and is unaffected. */
  s->narrow_pulse = (pulse == DP_RC_PULSE_IANDD && pulse_sps < 4.0);
  return s;
}

dp_ddc_state_t *
dp_ddc_create (double norm_freq, double rate, int compensate)
{
  return ddc_ddc_new (norm_freq, rate, compensate, DP_RC_PULSE_NONE, 0.0, 0,
                      0.0, 0, DP_RC_ARM_SAMPLED);
}

dp_ddc_state_t *
dp_ddc_create_matched (double norm_freq, double rate, int pulse, double beta,
                       size_t span, double pulse_sps, size_t num_phases)
{
  return dp_ddc_create_matched_scaled (norm_freq, rate, pulse, beta, span,
                                       pulse_sps, num_phases,
                                       DP_RC_ARM_SAMPLED);
}

dp_ddc_state_t *
dp_ddc_create_matched_scaled (double norm_freq, double rate, int pulse,
                              double beta, size_t span, double pulse_sps,
                              size_t num_phases, int arms)
{
  if (pulse
      == DP_RC_PULSE_NONE) /* use dp_ddc_create() for a plain conversion */
    return NULL;
  return ddc_ddc_new (norm_freq, rate, 1, pulse, beta, span, pulse_sps,
                      num_phases, arms);
}

void
dp_ddc_destroy (dp_ddc_state_t *s)
{
  if (!s)
    return;
  dp_lo_destroy (s->lo);
  dp_RateConverter_destroy (s->rc);
  free (s);
}

void
dp_ddc_reset (dp_ddc_state_t *s)
{
  dp_lo_reset (s->lo);
  dp_RateConverter_reset (s->rc);
}

double
dp_ddc_get_norm_freq (const dp_ddc_state_t *s)
{
  return dp_lo_get_norm_freq (s->lo);
}

void
dp_ddc_set_norm_freq (dp_ddc_state_t *s, double norm_freq)
{
  dp_lo_set_norm_freq (s->lo, norm_freq);
}

double
dp_ddc_get_rate (const dp_ddc_state_t *s)
{
  return s->rc->rate;
}

/* The LO mixes sample by sample at the input rate and delays nothing, so
   the DDC's delay, stages and labels are its cascade's. */
double
dp_ddc_get_group_delay (const dp_ddc_state_t *s)
{
  return dp_RateConverter_get_group_delay (s->rc);
}

size_t
dp_ddc_num_stages (const dp_ddc_state_t *s)
{
  return dp_RateConverter_num_stages (s->rc);
}

const char *
dp_ddc_stages_value (const dp_ddc_state_t *s, size_t i)
{
  return dp_RateConverter_stages_value (s->rc, i);
}

size_t
dp_ddc_execute_max_out (dp_ddc_state_t *s, size_t x_len)
{
  /* gh-607: the binding sizes the output buffer to this per-call bound and
     resizes down to the actual count. A DDC decimates (or passes at unity),
     so the output never exceeds the input length — x_len is a safe upper
     bound, matching the old n_in fallback exactly. */
  (void)s;
  return x_len;
}

/* The carrier mix multiplies every sample by the same scalar code in every
   path (block, control port, one-sample push), so the paths agree to the
   last bit on every compiler: ddc_extra.cmake turns contraction off for this
   file, and clang, which fuses a vectorised complex multiply into FCMLA on
   ARMv8.3+ whatever the contraction setting, is kept from vectorising these
   loops. */
#if defined(__clang__)
#define DDC_SCALAR_MIX                                                        \
  _Pragma ("clang loop vectorize(disable) interleave(disable)")
#else
#define DDC_SCALAR_MIX
#endif

size_t
dp_ddc_execute (dp_ddc_state_t *s, const float _Complex *in, size_t n_in,
                float _Complex *out, size_t max_out)
{
  if (n_in == 0)
    return 0;

  float _Complex *mix = dp_mallocn (n_in, sizeof (float _Complex));
  if (!mix)
    return 0;

  /* Generate LO phasors and multiply with input in one pass. */
  dp_lo_steps (s->lo, n_in, mix, n_in);
  DDC_SCALAR_MIX
  for (size_t i = 0; i < n_in; i++)
    mix[i] = in[i] * mix[i];

  size_t nout = dp_RateConverter_execute (s->rc, mix, n_in, out, max_out);
  free (mix);
  return nout;
}

size_t
dp_ddc_execute_ctrl_max_out (dp_ddc_state_t *s, size_t x_len)
{
  /* Output never exceeds the input length (see dp_ddc_execute_max_out). */
  (void)s;
  return x_len;
}

size_t
dp_ddc_execute_ctrl_push_max_out (dp_ddc_state_t *s)
{
  /* A single input completes at most ceil(rate) + 1 output periods, and the
     binding has no input block to size its buffer from here — unlike the
     block forms, whose 0 means "size it from the input". */
  double rate = dp_ddc_get_rate (s);
  return (size_t)(rate > 1.0 ? rate : 1.0) + 2;
}

size_t
dp_ddc_execute_ctrl (dp_ddc_state_t *s, const float _Complex *in, size_t n_in,
                     double rate_ctrl, double freq_ctrl, float _Complex *out,
                     size_t max_out)
{
  if (n_in == 0)
    return 0;

  float _Complex *mix = dp_mallocn (n_in, sizeof (float _Complex));
  if (!mix)
    return 0;

  /* One LO step per input, carrying the frequency control.  dp_lo_step_ctrl
     with ctrl == 0 is bit-identical to the vectorised dp_lo_steps() path (both
     index the same LUT off the same integer accumulator), so no fast path is
     worth the branch here. */
  DDC_SCALAR_MIX
  for (size_t i = 0; i < n_in; i++)
    mix[i] = in[i] * dp_lo_step_ctrl (s->lo, freq_ctrl);

  size_t nout = dp_RateConverter_execute_ctrl (s->rc, mix, n_in, rate_ctrl,
                                               out, max_out);
  free (mix);
  return nout;
}

size_t
dp_ddc_execute_ctrl_push_tap (dp_ddc_state_t *s, float _Complex x,
                              double rate_ctrl, double freq_ctrl,
                              float _Complex *out, size_t max_out,
                              float _Complex *lo_out, int *n_lo)
{
  return dp_ddc_execute_ctrl_push_tap2 (s, x, rate_ctrl, freq_ctrl, out,
                                        max_out, lo_out, n_lo, NULL, NULL);
}

/* One body for the tap and the paired push: the mix, then the cascade's
   own call. A NULL @p dout is the tap form, so the pair cannot steer the
   LO or the cascade differently from the tap. */
static inline size_t
ddc_push_impl (dp_ddc_state_t *s, float _Complex x, double rate_ctrl,
               double freq_ctrl, float _Complex *out, float _Complex *dout,
               uint32_t *arm, double *cu, size_t max_out,
               float _Complex *lo_out, int *n_lo, float _Complex *pre_out,
               int *n_pre, double *pos)
{
  float _Complex z = x * dp_lo_step_ctrl (s->lo, freq_ctrl);
  if (lo_out)
    *lo_out = z;
  if (n_lo)
    *n_lo = 1; /* a complex front end mixes every input it is given */
  if (pos)     /* the tap form, with each output's place (doppler#3177) */
    return dp__RateConverter_execute_ctrl_push_pos (s->rc, z, rate_ctrl, out,
                                                    pos, max_out);
  if (dout)
    return dp_RateConverter_execute_ctrl_push_pair (
        s->rc, z, rate_ctrl, out, dout, arm, cu, max_out, pre_out, n_pre);
  return dp_RateConverter_execute_ctrl_push_tap (s->rc, z, rate_ctrl, out,
                                                 max_out, pre_out, n_pre);
}

size_t
dp_ddc_execute_ctrl_push_tap2 (dp_ddc_state_t *s, float _Complex x,
                               double rate_ctrl, double freq_ctrl,
                               float _Complex *out, size_t max_out,
                               float _Complex *lo_out, int *n_lo,
                               float _Complex *pre_out, int *n_pre)
{
  return ddc_push_impl (s, x, rate_ctrl, freq_ctrl, out, NULL, NULL, NULL,
                        max_out, lo_out, n_lo, pre_out, n_pre, NULL);
}

size_t
dp__ddc_execute_ctrl_push_pos (dp_ddc_state_t *s, float _Complex x,
                               double rate_ctrl, double freq_ctrl,
                               float _Complex *out, double *pos,
                               size_t max_out)
{
  return ddc_push_impl (s, x, rate_ctrl, freq_ctrl, out, NULL, NULL, NULL,
                        max_out, NULL, NULL, NULL, NULL, pos);
}

size_t
dp_ddc_execute_ctrl_push_pair (dp_ddc_state_t *s, float _Complex x,
                               double rate_ctrl, double freq_ctrl,
                               float _Complex *out, float _Complex *dout,
                               uint32_t *arm, double *cu, size_t max_out,
                               float _Complex *lo_out, int *n_lo,
                               float _Complex *pre_out, int *n_pre)
{
  return ddc_push_impl (s, x, rate_ctrl, freq_ctrl, out, dout, arm, cu,
                        max_out, lo_out, n_lo, pre_out, n_pre, NULL);
}

int
dp_ddc_has_derivative (const dp_ddc_state_t *s)
{
  return dp_RateConverter_has_derivative (s->rc);
}

double
dp_ddc_get_bank_sps (const dp_ddc_state_t *s)
{
  return dp_RateConverter_get_bank_sps (s->rc);
}

size_t
dp_ddc_execute_ctrl_push (dp_ddc_state_t *s, float _Complex x,
                          double rate_ctrl, double freq_ctrl,
                          float _Complex *out, size_t max_out)
{
  return dp_ddc_execute_ctrl_push_tap (s, x, rate_ctrl, freq_ctrl, out,
                                       max_out, NULL, NULL);
}

bool
dp_ddc_get_narrow_pulse (const dp_ddc_state_t *s)
{
  return s->narrow_pulse;
}

bool
dp_ddc_get_clipped (const dp_ddc_state_t *s)
{
  return dp_RateConverter_get_clipped (s->rc) != 0;
}

int
dp_ddc_set_telemetry (dp_ddc_state_t *s, dp_tlm_t *tlm, const char *prefix,
                      uint32_t decim)
{
  return dp_RateConverter_set_telemetry (s->rc, tlm, prefix, decim);
}

/* ── Serializable state — standard envelope + LO + RateConverter ─────────────
 * Layout: [dp_state_hdr_t][dp_ddc_extra_t][lo][rc]; see dp_state.h. */

size_t
dp_ddc_state_bytes (const dp_ddc_state_t *s)
{
  return sizeof (dp_state_hdr_t) + sizeof (dp_ddc_extra_t)
         + dp_lo_state_bytes (s->lo) + dp_RateConverter_state_bytes (s->rc);
}

void
dp_ddc_get_state (const dp_ddc_state_t *s, void *blob)
{
  DP_GET_OPEN (DP_DDC_STATE_MAGIC, DP_DDC_STATE_VERSION,
               dp_ddc_state_bytes (s));
  dp_w_f64 (&_w, s->rc->rate); /* dp_ddc_extra_t */
  DP_W_CHILD (&_w, dp_lo, s->lo);
  DP_W_CHILD (&_w, dp_RateConverter, s->rc);
}

int
dp_ddc_set_state (dp_ddc_state_t *s, const void *blob)
{
  DP_SET_OPEN (DP_DDC_STATE_MAGIC, DP_DDC_STATE_VERSION,
               dp_ddc_state_bytes (s));
  if (dp_r_f64 (&_r)
      != s->rc->rate) /* dp_ddc_extra_t.rate is the layout key */
    return DP_ERR_INVALID;
  DP_R_CHILD (&_r, dp_lo, s->lo);
  DP_R_CHILD (&_r, dp_RateConverter, s->rc);
  return DP_OK;
}

DP_DEFINE_RUN (dp_ddc, dp_ddc_state_t, float _Complex, float _Complex)
