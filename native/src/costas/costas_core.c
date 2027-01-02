#include "doppler/costas/costas_core.h"
#include "doppler/dp_one_body_private.h"
#include "doppler/nco/nco_core.h"

#include <stdio.h>
#include <string.h>

/* Default carrier lock-detector rule (see dp_costas_configure_lock's header
 * doc for the full derivation). Under H0 the |Re P|/|P| metric is
 * |cos(theta)| for uniform theta: mean 2/pi (~0.637), per-symbol std
 * ~0.31, reduced to ~0.071 by the DP_COSTAS_LOCK_ALPHA = 0.1 EMA — so the
 * declare threshold sits ~3 sigma above the no-carrier mean and the drop
 * threshold ~2 sigma, with declare-fast / drop-reluctant verify counts
 * (the EMA correlates adjacent looks; the counts guard band-edge dwell). */
#define COSTAS_LOCK_DEFAULT_UP 0.85
#define COSTAS_LOCK_DEFAULT_DOWN 0.78
#define COSTAS_LOCK_DEFAULT_N_UP 8u
#define COSTAS_LOCK_DEFAULT_N_DOWN 32u

/* Seed the loop integrator so the per-symbol frequency estimate
 * (lf.integ / tsamps, rad/sample) matches the requested carrier offset,
 * and point the NCO at the same frequency — de-rotation is correct from
 * the first sample, before any update runs. */
static void
seed (dp_costas_state_t *s, double init_norm_freq)
{
  dp_lo_init (&s->nco, init_norm_freq);
  s->lf.integ = init_norm_freq * 2.0 * M_PI * (double)s->tsamps;
  if (s->order == 3) /* the active filter starts at the seed, rate 0 */
    dp_state_filter_seed (&s->sf, s->lf.integ, 0.0);
  s->acc         = 0.0f;
  s->acc_n       = 0;
  s->prev        = 0.0f;
  s->have_prev   = 0;
  s->lock_metric = 0.0;
  s->last_error  = 0.0;
  dp_lockdet_reset (&s->lock); /* drop the lock; keep the configured rule */
}

void
dp_costas_init (dp_costas_state_t *s, double bn, double zeta,
                double init_norm_freq, size_t tsamps, double bn_fll)
{
  s->tsamps         = tsamps ? tsamps : 1;
  s->bn             = bn;
  s->zeta           = zeta;
  s->bn_fll         = bn_fll;
  s->k_fll          = 4.0 * bn_fll; /* 1st-order FLL aiding gain */
  s->seed_norm_freq = init_norm_freq;
  /* In-place (stack-embedded) init: start detached — dp_costas_create's calloc
   * gets this for free, a caller-owned struct would otherwise carry a
   * garbage telemetry pointer into the emit gates. */
  memset (&s->tlm, 0, sizeof s->tlm);
  s->_pad = 0; /* the struct is the blob: no byte of it left undefined */
  /* Order 2, the third-order filter all zero until selected. */
  memset (&s->sf, 0, sizeof s->sf);
  s->order      = 2;
  s->_pad_order = 0;
  dp_loop_filter_init (&s->lf, bn, zeta, 1.0); /* updates once per symbol */
  dp_lockdet_init (&s->lock, COSTAS_LOCK_DEFAULT_UP, COSTAS_LOCK_DEFAULT_DOWN,
                   COSTAS_LOCK_DEFAULT_N_UP, COSTAS_LOCK_DEFAULT_N_DOWN);
  seed (s, init_norm_freq);
}

dp_costas_state_t *
dp_costas_create (double bn, double zeta, double init_norm_freq, size_t tsamps,
                  double bn_fll)
{
  /* The loop filter's own domain, refused before allocating: a NaN or an
     overflowing bandwidth gave gains that never recover (doppler#2112). */
  if (!dp_loop_filter_params_ok (bn, zeta, 1.0))
    return NULL;
  if (!dp_loop_filter_fll_bn_ok (bn_fll))
    return NULL; /* doppler#2646: a negative/NaN/inf FLL bandwidth */
  dp_costas_state_t *obj = calloc (1, sizeof (*obj));
  if (!obj)
    return NULL;
  dp_costas_init (obj, bn, zeta, init_norm_freq, tsamps, bn_fll);
  return obj;
}

void
dp_costas_destroy (dp_costas_state_t *state)
{
  free (state);
}

/* The symbols are numbered from here on, the input as from its start. */
static void
costas_tlm_restart (dp_costas_state_t *s)
{
  dp_tlm_event_restart (s->tlm.ctx, &s->tlm.symbol);
}

void
dp_costas_reset (dp_costas_state_t *state)
{
  /* The order is configuration, kept as bn and zeta are; the estimates
     rewind to the seed (rate 0). */
  dp_loop_filter_reset (&state->lf);
  if (state->order == 3)
    dp_state_filter_reset (&state->sf);
  seed (state, state->seed_norm_freq);
  costas_tlm_restart (state);
}

int
dp_costas_set_telemetry (dp_costas_state_t *state, dp_tlm_t *tlm,
                         const char *prefix, uint32_t decim)
{
  return dp_costas_set_telemetry_on (state, tlm, prefix, decim, DP_TLM_OWN);
}

int
dp_costas_set_telemetry_on (dp_costas_state_t *state, dp_tlm_t *tlm,
                            const char *prefix, uint32_t decim, int enable)
{
  if (!tlm) /* detach: probe sites revert to the single-branch cost */
    {
      state->tlm.ctx = NULL;
      return DP_OK;
    }
  const char              *p = prefix ? prefix : "car";
  static const char *const sfx[7]
      = { "lock", "e", "freq", "locked", "nco", "freq_rate", "order" };
  char name[7][DP_TLM_NAME_MAX];
  for (size_t i = 0; i < 7; i++) /* all names before any registration */
    if (dp_tlm_name_join (name[i], p, sfx[i]) != DP_OK)
      return DP_ERR_INVALID; /* overlong prefix: nothing registered */
  dp_tlm_event_t ev;
  const int      en = dp_tlm_event_attach (&ev, tlm, enable, p, "symbol");
  if (en < 0)
    return DP_ERR_INVALID; /* no room for the enable, or not one of tlm's */
  int id_lock   = dp_tlm_probe_on (tlm, name[0], decim, en);
  int id_e      = dp_tlm_probe_on (tlm, name[1], decim, en);
  int id_freq   = dp_tlm_probe_on (tlm, name[2], decim, en);
  int id_locked = dp_tlm_probe_state (tlm, name[3], en);
  int id_nco    = dp_tlm_probe_on (tlm, name[4], decim, en);
  int id_frate  = dp_tlm_probe_on (tlm, name[5], decim, en);
  int id_order  = dp_tlm_probe_on (tlm, name[6], decim, en);
  if (id_lock < 0 || id_e < 0 || id_freq < 0 || id_locked < 0 || id_nco < 0
      || id_frate < 0 || id_order < 0)
    return DP_ERR_INVALID; /* table full: attach fails whole */
  state->tlm.id_nco       = id_nco;
  state->tlm.id_freq_rate = id_frate;
  state->tlm.id_order     = id_order;
  state->tlm.id_lock      = id_lock;
  state->tlm.id_e         = id_e;
  state->tlm.id_freq      = id_freq;
  state->tlm.id_locked    = id_locked;
  state->tlm.symbol       = ev;
  state->tlm.ctx          = tlm; /* set last: emit sites gate on ctx */
  return DP_OK;
}

void
dp_costas_tlm_cols (const dp_costas_state_t *s, int32_t *id, double *v,
                    size_t stride, size_t n)
{
  const int32_t own[DP_COSTAS_TLM_COLS]
      = { s->tlm.id_lock,   s->tlm.id_e,   s->tlm.id_freq,
          s->tlm.id_locked, s->tlm.id_nco, s->tlm.id_freq_rate,
          s->tlm.id_order };
  memcpy (id, own, sizeof own);
  /* dp_costas_get_nco_freq() and dp_costas_get_norm_rate(), of each row. */
  const double ts    = (double)s->tsamps;
  const double kp    = s->order == 3 ? s->sf.kp : s->lf.kp;
  const double nudge = kp / (2.0 * M_PI * ts);
  const double rate  = s->order == 3 ? 1.0 / (2.0 * M_PI * ts * ts) : 0.0;
  for (; n--; v += stride)
    {
      v[4] = v[2] + nudge * v[1];
      v[5] *= rate;
      v[6] = s->order;
    }
}

/* What the kernel leaves of each symbol. */
typedef struct
{
  size_t at[DP_TLM_ROWS]; /* the sample of the block it was dumped on */
  double v[DP_TLM_ROWS][DP_COSTAS_TLM_COLS];
} costas_rows_t;

static void
costas_tlm (const dp_costas_state_t *s, costas_rows_t *r, size_t n)
{
  int32_t id[DP_COSTAS_TLM_COLS];
  if (!s->tlm.ctx || !n)
    return;
  dp_costas_tlm_cols (s, id, r->v[0], DP_COSTAS_TLM_COLS, n);
  dp_tlm_events (s->tlm.ctx, &s->tlm.symbol, id, DP_COSTAS_TLM_COLS, r->at,
                 r->v[0], n);
}

void
dp_costas_tlm_flush (const dp_costas_state_t *s)
{
  costas_rows_t r;
  r.at[0] = 0;
  dp_costas_tlm_row (s, r.v[0]);
  costas_tlm (s, &r, 1);
}

/* A snapshot this object could hold: its embedded loop filter's gains are
 * the ones its bn, zeta and t give (the check LoopFilter's own restore
 * makes), its detector's verdict is 0 or 1 (dp_lockdet_state_ok, #2142), and
 * the rest is below. */
static int
costas_state_ok (const dp_costas_state_t *s)
{
  /* Everything create() and the setters refuse is refused here too, by the
     same predicates (#2022). A receiver holds its Costas loops all-zero
     until it seeds them, and that state round-trips, so `tsamps` is at
     least 1 OR the loop filter is the all-zero one: embedded_ok without
     state_ok is exactly the all-zero struct. The retained bn/zeta the
     getters report equal the loop's own, and the FLL assist is one
     set_bn_fll() would take, with its derived gain (0 for the zero state). */
  const int seeded = s->tsamps >= 1;
  const int lf_ok  = seeded ? dp_loop_filter_state_ok (&s->lf)
                            : dp_loop_filter_embedded_ok (&s->lf)
                                  && !dp_loop_filter_state_ok (&s->lf);
  /* The order (dp_costas_set_order): 2 or 3, or 0 in the all-zero loop a
     receiver holds before it seeds it; the third-order filter is
     the all-zero one it starts as, or one a live filter could hold; at
     order 3 it runs at the retained bn and the FLL assist is off. */
  static const dp_state_filter_state_t zero_sf;
  const int sf_zero = memcmp (&s->sf, &zero_sf, sizeof zero_sf) == 0;
  const int sf_ok   = sf_zero || dp_state_filter_state_ok (&s->sf);
  const int order_ok
      = s->_pad_order == 0
        && ((s->order == 0 && !seeded && sf_zero) || s->order == 2
            || (s->order == 3 && s->sf.bn == s->bn && s->sf.t == 1.0
                && s->bn_fll == 0.0));
  return lf_ok && s->bn == s->lf.bn && s->zeta == s->lf.zeta
         && dp_loop_filter_fll_bn_ok (s->bn_fll) && s->k_fll == 4.0 * s->bn_fll
         && dp_lockdet_state_ok (&s->lock) && sf_ok && order_ok;
}

/* Serializable state — pointer-free POD whole-struct snapshot, with the
 * telemetry attachment zeroed in blobs and kept live across restore, and a
 * snapshot costas_state_ok() rejects refused untouched (see
 * DP_DEFINE_POD_STATE_TLM_RESTART in dp_state.h). */
DP_DEFINE_POD_STATE_TLM_RESTART (dp_costas, dp_costas_state_t,
                                 DP_COSTAS_STATE_MAGIC,
                                 DP_COSTAS_STATE_VERSION, tlm, costas_state_ok,
                                 costas_tlm_restart)

int
dp_costas_configure (dp_costas_state_t *state, double bn, double zeta)
{
  /* The loop filter refuses outside its domain before writing anything, so
     bn and zeta are stored only once it took them: the getter never reports
     a bandwidth the loop is not running (doppler#2112). */
  /* At order 3 the active filter takes bn too, keeping its frequency and
     rate; both domains are checked before either filter is written. */
  if (state->order == 3
      && (!dp_state_filter_params_ok (bn, 1.0)
          || !dp_loop_filter_params_ok (bn, zeta, 1.0)))
    return DP_ERR_INVALID;
  if (dp_loop_filter_configure (&state->lf, bn, zeta, 1.0) != DP_OK)
    return DP_ERR_INVALID;
  if (state->order == 3)
    (void)dp_state_filter_configure (&state->sf, bn, 1.0);
  state->bn   = bn;
  state->zeta = zeta;
  return DP_OK;
}

/* Output bound: emitted symbols <= x_len; the binding sizes the buffer to the
 * input length, so 0 (== "caller sizes") is the correct sentinel. */
size_t
dp_costas_steps_max_out (dp_costas_state_t *state)
{
  (void)state;
  return 0; /* one symbol per tsamps >= 1 inputs, so symbols <= inputs */
}

/* dp_tlm_want()'s: the one flag. */
JM_FORCEINLINE static unsigned
costas_flags (const dp_costas_state_t *s)
{
  return s->lock.locked != 0;
}

/* The samples from x[*at] on, until the block ends or the rows are full;
   returns the rows. No probe in it and nothing that asks for one: with
   telemetry attached or not, the same machine code runs, and no call in the
   loop makes the compiler spill the NCO and the sum it keeps in registers.

   The sum is a local, taken from the state and put back once a symbol or a
   block, and each addition is fenced: under -ffast-math GCC otherwise sums the
   block's own samples first and adds what the last block left to that, or
   keeps a second sum for the steer, and then the loop depends on where the
   input was cut into blocks. */
DP_ONE_BODY static size_t
costas_run (dp_costas_state_t *state, const float _Complex *x, size_t x_len,
            size_t *at, float _Complex *out, size_t max_out, size_t *n_out,
            costas_rows_t *rows, dp_tlm_want_t *want)
{
  size_t n       = *at;
  size_t emitted = *n_out;
  size_t r       = 0;
  while (n < x_len)
    {
      const size_t left
          = state->acc_n < state->tsamps ? state->tsamps - state->acc_n : 1u;
      const size_t  k   = left < x_len - n ? left : x_len - n;
      dp_sum_cf32_t run = dp_sum_cf32 (state->acc);
      for (size_t i = 0; i < k; i++)
        run = dp_sum_cf32_add (run, dp_costas_wipeoff (state, x[n + i]));
      const float _Complex sum = dp_sum_cf32_value (run);
      n += k;
      if (k < left)
        {
          state->acc = sum;
          state->acc_n += k;
          break;
        }
      /* symbol boundary: dump, steer the loop, emit the prompt */
      dp_costas_update (state, sum);
      if (emitted < max_out)
        out[emitted++] = sum / (float)state->tsamps;
      state->acc   = 0.0f;
      state->acc_n = 0;
      if (!dp_tlm_wanted (want, n - 1, costas_flags (state)))
        continue;
      rows->at[r] = n - 1;
      dp_costas_tlm_row (state, rows->v[r]);
      if (++r == want->rows)
        break;
    }
  *at    = n;
  *n_out = emitted;
  return r;
}

size_t
dp_costas_steps (dp_costas_state_t *state, const float _Complex *x,
                 size_t x_len, float _Complex *out, size_t max_out)
{
  costas_rows_t rows;
  size_t        at = 0, emitted = 0;
  dp_tlm_event_take (state->tlm.ctx, &state->tlm.symbol, x_len);
  while (at < x_len)
    {
      dp_tlm_want_t want
          = dp_tlm_want (state->tlm.ctx, &state->tlm.symbol, at, x_len,
                         &state->tlm.id_locked, 1, costas_flags (state));
      costas_tlm (state, &rows,
                  costas_run (state, x, x_len, &at, out, max_out, &emitted,
                              &rows, &want));
      dp_tlm_left (state->tlm.ctx, &state->tlm.symbol, &want);
    }
  return emitted;
}

double
dp_costas_get_bn (const dp_costas_state_t *state)
{
  return state->bn;
}

int
dp_costas_set_bn (dp_costas_state_t *state, double val)
{
  return dp_costas_configure (state, val, state->zeta);
}

double
dp_costas_get_norm_freq (const dp_costas_state_t *state)
{
  return state->nco.norm_freq;
}

double
dp_costas_get_nco_freq (const dp_costas_state_t *state)
{
  /* Effective NCO frequency command = the loop-filter OUTPUT: the NCO
   * frequency register (which holds the integrator, set each symbol) PLUS
   * the proportional term applied to phase as a per-symbol nudge
   * (kp*e radians every tsamps samples == kp*e/(2*pi*tsamps) cycles/sample).
   * Its mean rides a frequency ramp with no lag; the integrator-only
   * get_norm_freq lags by the constant Type-II ramp error. */
  const double kp = state->order == 3 ? state->sf.kp : state->lf.kp;
  return state->nco.norm_freq
         + (kp * state->last_error) / (2.0 * M_PI * (double)state->tsamps);
}

void
dp_costas_set_norm_freq (dp_costas_state_t *state, double val)
{
  state->seed_norm_freq = val;
  dp_loop_filter_reset (&state->lf);
  if (state->order == 3)
    dp_state_filter_reset (&state->sf);
  seed (state, val);
}

double
dp_costas_get_lock_metric (const dp_costas_state_t *state)
{
  return state->lock_metric;
}

void
dp_costas_configure_lock (dp_costas_state_t *state, double up_thresh,
                          double down_thresh, uint32_t n_up, uint32_t n_down)
{
  dp_lockdet_configure (&state->lock, up_thresh, down_thresh, n_up, n_down);
}

int
dp_costas_get_locked (const dp_costas_state_t *state)
{
  return state->lock.locked;
}

dp_lockdet_rule_t
dp_costas_get_lock_rule (const dp_costas_state_t *state)
{
  return dp_lockdet_rule (&state->lock);
}

double
dp_costas_get_nco_phase_ahead (const dp_costas_state_t *state, size_t ahead)
{
  /* Unsigned wrap is the NCO's own modulus: (ahead mod 2^32) * inc mod
     2^32 is exactly ahead increments. */
  const uint32_t ph
      = state->nco.phase + (uint32_t)ahead * state->nco.phase_inc;
  return dp_nco_word_to_norm (ph);
}

double
dp_costas_get_last_error (const dp_costas_state_t *state)
{
  return state->last_error;
}

double
dp_costas_get_bn_fll (const dp_costas_state_t *state)
{
  return state->bn_fll;
}

int
dp_costas_set_bn_fll (dp_costas_state_t *state, double val)
{
  /* Refused before anything is written, so the getter keeps reporting the
     assist the loop is running (doppler#2646). */
  if (!dp_loop_filter_fll_bn_ok (val))
    return DP_ERR_INVALID;
  /* Not measured with a rate integrator behind it (costas.md 3.2). */
  if (state->order == 3 && val > 0.0)
    return DP_ERR_INVALID;
  state->bn_fll = val;
  state->k_fll  = 4.0 * val;
  return DP_OK;
}

int
dp_costas_set_order (dp_costas_state_t *state, int order, double bn)
{
  if (order != 2 && order != 3)
    return DP_ERR_INVALID;
  if (!dp_loop_filter_params_ok (bn, state->zeta, 1.0))
    return DP_ERR_INVALID;
  if (order == 3
      && (!dp_state_filter_params_ok (bn, 1.0) || state->bn_fll > 0.0))
    return DP_ERR_INVALID;
  /* Domains checked: nothing below can refuse. The frequency estimate is
     the active filter's, carried into the one selected. */
  const double integ = state->order == 3 ? state->sf.integ : state->lf.integ;
  (void)dp_loop_filter_configure (&state->lf, bn, state->zeta, 1.0);
  if (order == 3)
    {
      if (state->order == 3)
        (void)dp_state_filter_configure (&state->sf, bn, 1.0);
      else
        {
          dp_state_filter_init (&state->sf, bn, 1.0);
          dp_state_filter_seed (&state->sf, integ, 0.0);
        }
    }
  else
    state->lf.integ = integ;
  state->order = order;
  state->bn    = bn;
  return DP_OK;
}

int
dp_costas_get_order (const dp_costas_state_t *state)
{
  return state->order;
}

int
dp_costas_set_norm_rate (dp_costas_state_t *state, double val)
{
  if (state->order != 3)
    return DP_ERR_INVALID;
  const double ts = (double)state->tsamps;
  state->sf.rate  = 2.0 * M_PI * val * ts * ts;
  return DP_OK;
}

double
dp_costas_get_norm_rate (const dp_costas_state_t *state)
{
  if (state->order != 3)
    return 0.0;
  const double ts = (double)state->tsamps;
  return state->sf.rate / (2.0 * M_PI * ts * ts);
}
