#include "doppler/carrier_mpsk/carrier_mpsk_core.h"

#include <stdlib.h>

/* Seed the loop integrator so the per-symbol frequency estimate
 * (lf.integ / tsamps, rad/sample) matches the requested carrier offset, and
 * point the NCO at the same frequency — de-rotation is correct from the first
 * sample, before any update runs. */
static void
seed (dp_carrier_mpsk_state_t *s, double init_norm_freq)
{
  dp_lo_init (&s->nco, init_norm_freq);
  s->lf.integ    = init_norm_freq * 2.0 * M_PI * (double)s->tsamps;
  s->acc         = 0.0f;
  s->acc_n       = 0;
  s->prev        = 0.0f;
  s->prev_abs    = 0.0;
  s->have_prev   = 0;
  s->lock_metric = 0.0;
  s->last_error  = 0.0;
}

void
dp_carrier_mpsk_init (dp_carrier_mpsk_state_t *s, double bn, double zeta,
                      double init_norm_freq, size_t tsamps, double bn_fll,
                      int m)
{
  s->tsamps         = tsamps ? tsamps : 1;
  s->bn             = bn;
  s->zeta           = zeta;
  s->bn_fll         = bn_fll;
  s->k_fll          = 4.0 * bn_fll; /* 1st-order FLL aiding gain */
  s->m              = m;
  s->seed_norm_freq = init_norm_freq;
  dp_loop_filter_init (&s->lf, bn, zeta, 1.0); /* updates once per symbol */
  seed (s, init_norm_freq);
}

dp_carrier_mpsk_state_t *
dp_carrier_mpsk_create (double bn, double zeta, double init_norm_freq,
                        size_t tsamps, double bn_fll, int m)
{
  if (m != 2 && m != 4 && m != 8)
    return NULL; /* only BPSK / QPSK / 8PSK */
  /* A symbol of zero samples has no integrate-and-dump period; init()
     would quietly run it as 1, a loop the caller did not ask for. */
  if (tsamps == 0)
    return NULL;
  /* The loop filter's own domain, refused before allocating: a NaN or an
     overflowing bandwidth gave gains that never recover (doppler#2112). */
  if (!dp_loop_filter_params_ok (bn, zeta, 1.0))
    return NULL;
  if (!dp_loop_filter_fll_bn_ok (bn_fll))
    return NULL; /* doppler#2646: a negative/NaN/inf FLL bandwidth */
  dp_carrier_mpsk_state_t *obj = calloc (1, sizeof (*obj));
  if (!obj)
    return NULL;
  dp_carrier_mpsk_init (obj, bn, zeta, init_norm_freq, tsamps, bn_fll, m);
  return obj;
}

void
dp_carrier_mpsk_destroy (dp_carrier_mpsk_state_t *state)
{
  free (state);
}

void
dp_carrier_mpsk_reset (dp_carrier_mpsk_state_t *state)
{
  dp_loop_filter_reset (&state->lf);
  seed (state, state->seed_norm_freq);
}

/* A snapshot this object could hold: everything create() and the setters
 * refuse is refused here too, by the same predicates (#2022, #2142). That is
 * an order create() takes (m), a symbol of at least one sample, a loop
 * filter whose gains are the ones its bn, zeta and t give (#2641), the
 * retained bn/zeta the getters report equal to the loop's own, and an FLL
 * assist set_bn_fll() would take, with its derived gain. Nothing embeds a
 * carrier_mpsk by value, so the all-zero state is not one it holds, and the
 * bare dp_loop_filter_state_ok() applies. */
static int
carrier_mpsk_state_ok (const dp_carrier_mpsk_state_t *s)
{
  return (s->m == 2 || s->m == 4 || s->m == 8) && s->tsamps >= 1
         && dp_loop_filter_state_ok (&s->lf) && s->bn == s->lf.bn
         && s->zeta == s->lf.zeta && dp_loop_filter_fll_bn_ok (s->bn_fll)
         && s->k_fll == 4.0 * s->bn_fll;
}

/* Serializable state — pointer-free POD whole-struct snapshot, refusing a
 * snapshot carrier_mpsk_state_ok() rejects (see DP_DEFINE_POD_STATE_CHECKED
 * in dp_state.h). */
DP_DEFINE_POD_STATE_CHECKED (dp_carrier_mpsk, dp_carrier_mpsk_state_t,
                             DP_CARRIER_MPSK_STATE_MAGIC,
                             DP_CARRIER_MPSK_STATE_VERSION,
                             carrier_mpsk_state_ok)

int
dp_carrier_mpsk_configure (dp_carrier_mpsk_state_t *state, double bn,
                           double zeta)
{
  /* The loop filter refuses outside its domain before writing anything, so
     bn and zeta are stored only once it took them: the getter never reports
     a bandwidth the loop is not running (doppler#2112). */
  if (dp_loop_filter_configure (&state->lf, bn, zeta, 1.0) != DP_OK)
    return DP_ERR_INVALID;
  state->bn   = bn;
  state->zeta = zeta;
  return DP_OK;
}

/* Output bound: emitted symbols <= x_len; the binding sizes the buffer to the
 * input length, so 0 (== "caller sizes") is the correct sentinel. */
size_t
dp_carrier_mpsk_steps_max_out (dp_carrier_mpsk_state_t *state)
{
  (void)state;
  return 0; /* one symbol per sps inputs, so symbols <= inputs */
}

size_t
dp_carrier_mpsk_steps (dp_carrier_mpsk_state_t *state, const float _Complex *x,
                       size_t x_len, float _Complex *out, size_t max_out)
{
  size_t emitted = 0;
  for (size_t n = 0; n < x_len; n++)
    {
      state->acc += dp_carrier_mpsk_wipeoff (state, x[n]);
      if (++state->acc_n < state->tsamps)
        continue;
      /* symbol boundary: dump, steer the loop, emit the prompt */
      float _Complex prompt = state->acc;
      dp_carrier_mpsk_update (state, prompt);
      if (emitted < max_out)
        out[emitted++] = prompt / (float)state->tsamps;
      state->acc   = 0.0f;
      state->acc_n = 0;
    }
  return emitted;
}

double
dp_carrier_mpsk_get_bn (const dp_carrier_mpsk_state_t *state)
{
  return state->bn;
}

int
dp_carrier_mpsk_set_bn (dp_carrier_mpsk_state_t *state, double val)
{
  return dp_carrier_mpsk_configure (state, val, state->zeta);
}

double
dp_carrier_mpsk_get_norm_freq (const dp_carrier_mpsk_state_t *state)
{
  return state->nco.norm_freq;
}

void
dp_carrier_mpsk_set_norm_freq (dp_carrier_mpsk_state_t *state, double val)
{
  state->seed_norm_freq = val;
  dp_loop_filter_reset (&state->lf);
  seed (state, val);
}

double
dp_carrier_mpsk_get_lock_metric (const dp_carrier_mpsk_state_t *state)
{
  return state->lock_metric;
}

double
dp_carrier_mpsk_get_last_error (const dp_carrier_mpsk_state_t *state)
{
  return state->last_error;
}

double
dp_carrier_mpsk_get_bn_fll (const dp_carrier_mpsk_state_t *state)
{
  return state->bn_fll;
}

int
dp_carrier_mpsk_set_bn_fll (dp_carrier_mpsk_state_t *state, double val)
{
  /* Refused before anything is written, so the getter keeps reporting the
     assist the loop is running (doppler#2646). */
  if (!dp_loop_filter_fll_bn_ok (val))
    return DP_ERR_INVALID;
  state->bn_fll = val;
  state->k_fll  = 4.0 * val;
  return DP_OK;
}

int
dp_carrier_mpsk_get_m (const dp_carrier_mpsk_state_t *state)
{
  return state->m;
}
