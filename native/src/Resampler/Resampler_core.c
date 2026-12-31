#include "doppler/Resampler/Resampler_core.h"
#include <math.h>

dp_Resampler_state_t *
dp_Resampler_create (double rate)
{
  return dp_resamp_create (rate);
}

dp_Resampler_state_t *
dp_Resampler_create_custom (size_t num_phases, size_t num_taps,
                            const float *bank, double rate)
{
  return dp_resamp_create_custom (num_phases, num_taps, bank, rate);
}

void
dp_Resampler_destroy (dp_Resampler_state_t *state)
{
  dp_resamp_destroy (state);
}

void
dp_Resampler_reset (dp_Resampler_state_t *state)
{
  dp_resamp_reset (state);
}

/* Serializable state — forwarded to the resamp leaf (this type is a typedef
 * alias for dp_resamp_state_t), so the blob carries the leaf's RSMP envelope.
 */

size_t
dp_Resampler_state_bytes (const dp_Resampler_state_t *state)
{
  return dp_resamp_state_bytes (state);
}

void
dp_Resampler_get_state (const dp_Resampler_state_t *state, void *blob)
{
  dp_resamp_get_state (state, blob);
}

int
dp_Resampler_set_state (dp_Resampler_state_t *state, const void *blob)
{
  return dp_resamp_set_state (state, blob);
}

size_t
dp_Resampler_execute_max_out (dp_Resampler_state_t *state, size_t x_len)
{
  return dp_resamp_execute_max_out (state, x_len);
}

size_t
dp_Resampler_execute (dp_Resampler_state_t *state, const float _Complex *x,
                      size_t x_len, float _Complex *out, size_t max_out)
{
  /* The leaf already clamps; hand it the caller's real capacity instead
     of the fixed cap (jm gh-138). */
  return dp_resamp_execute (state, x, x_len, out, max_out);
}

/* The largest of a block's controls. A NaN fails every comparison, so it is
   passed over: the resampler runs one at its lowest rate. Sixteen
   running maxima, because one alone took a quarter of the block's time. */
static double
largest_ctrl (const double *ctrl, size_t n)
{
  double most[16];
  for (size_t k = 0; k < 16; k++)
    most[k] = -INFINITY;
  size_t i = 0;
  for (; i + 16 <= n; i += 16)
    for (size_t k = 0; k < 16; k++)
      most[k] = ctrl[i + k] > most[k] ? ctrl[i + k] : most[k];
  for (; i < n; i++)
    most[0] = ctrl[i] > most[0] ? ctrl[i] : most[0];
  for (size_t k = 1; k < 16; k++)
    most[0] = most[k] > most[0] ? most[k] : most[0];
  return most[0];
}

size_t
dp_Resampler_execute_ctrl_max_out (dp_Resampler_state_t *state, size_t x_len,
                                   const double *ctrl, size_t ctrl_len)
{
  return ctrl_len < x_len ? 0u
                          : dp_resamp_execute_ctrl_push_max_out (
                                state, x_len, largest_ctrl (ctrl, x_len));
}

int64_t
dp_Resampler_execute_ctrl (dp_Resampler_state_t *state,
                           const float _Complex *x, size_t x_len,
                           const double *ctrl, size_t ctrl_len,
                           float _Complex *out, size_t max_out)
{
  /* A short ctrl is a refusal, not an empty result: 0 outputs is valid. */
  if (ctrl_len < x_len)
    return DP_ERR_INVALID;
  /* The leaf already clamps; hand it the caller's real capacity instead
     of the fixed cap (jm gh-138). */
  return (int64_t)dp_resamp_execute_ctrl (state, x, ctrl, x_len, out, max_out);
}

dp_Resampler_state_t *
dp_Resampler_create_banks (double rate, const float *bank, size_t num_phases,
                           size_t num_taps, const float *dbank,
                           size_t dbank_phases, size_t dbank_taps)
{
  dp_Resampler_state_t *s
      = bank ? dp_Resampler_create_custom (num_phases, num_taps, bank, rate)
             : dp_Resampler_create (rate);
  if (!s || !dbank)
    return s;
  /* the second bank is read at the first's arm, so it is the first's shape */
  if (dbank_phases != dp_resamp_get_num_phases (s)
      || dbank_taps != dp_resamp_get_num_taps (s)
      || dp_resamp_set_dbank (s, dbank) != 0)
    {
      dp_Resampler_destroy (s);
      return NULL;
    }
  return s;
}

size_t
dp_Resampler_execute_ctrl_pair_max_out (dp_Resampler_state_t *state,
                                        size_t x_len, const double *ctrl,
                                        size_t ctrl_len)
{
  return dp_Resampler_execute_ctrl_max_out (state, x_len, ctrl, ctrl_len);
}

int64_t
dp_Resampler_execute_ctrl_pair (dp_Resampler_state_t *state,
                                const float _Complex *x, size_t x_len,
                                const double *ctrl, size_t ctrl_len,
                                float _Complex *out, float _Complex *out1,
                                uint32_t *out2, size_t max_out)
{
  if (ctrl_len < x_len)
    return DP_ERR_INVALID;
  return (int64_t)dp_resamp_execute_ctrl_pair (state, x, ctrl, x_len, out,
                                               out1, out2, max_out);
}

double
dp_Resampler_get_rate (const dp_Resampler_state_t *state)
{
  return dp_resamp_get_rate (state);
}

int
dp_Resampler_set_rate (dp_Resampler_state_t *state, double rate)
{
  return dp_resamp_set_rate (state, rate);
}

double
dp_Resampler_get_actual_rate (const dp_Resampler_state_t *state)
{
  return dp_resamp_get_actual_rate (state);
}

double
dp_Resampler_get_ctrl_acc (const dp_Resampler_state_t *state)
{
  return dp_resamp_get_ctrl_acc (state);
}

size_t
dp_Resampler_get_consumed (const dp_Resampler_state_t *state)
{
  return dp_resamp_consumed (state);
}

size_t
dp_Resampler_get_num_phases (const dp_Resampler_state_t *state)
{
  return dp_resamp_get_num_phases (state);
}

size_t
dp_Resampler_get_num_taps (const dp_Resampler_state_t *state)
{
  return dp_resamp_get_num_taps (state);
}

double
dp_Resampler_get_delay (const dp_Resampler_state_t *state)
{
  return dp_resamp_get_delay (state);
}

double
dp_Resampler_get_execute_delay (const dp_Resampler_state_t *state)
{
  return dp_resamp_get_execute_delay (state);
}
