#include "doppler/carrier_nda/carrier_nda_core.h"
#include "doppler/detection/detection_core.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Default carrier lock-detector rule (see dp_carrier_nda_configure_lock's
 * header doc). up_thresh/down_thresh (0.5/0.4) are a hysteresis band on this
 * `lock` statistic. n_up cannot be chosen by the usual "consecutive looks
 * compound independently" argument (~p^n_up): `lock` is a fast per-sample
 * EMA (DP_CARRIER_NDA_LOCK_ALPHA, ~20-sample memory), so consecutive samples
 * are highly autocorrelated and that assumption does not hold. Direct Monte
 * Carlo against the real object (noise-only, no carrier) measured the risk
 * before shipping:
 *   n_up=8:                         4/30 trials falsely locked
 *   n_up=16:                        7/100 trials falsely locked
 *   n_up=32:                        1/100 trials falsely locked
 *   n_up=64:                        0/300 trials falsely locked
 * n_up=64 is the shipped default (real carrier still locks reliably,
 * 20/20 trials at ~15 dB) -- 64 samples is a small fraction of a
 * typical acquisition window, so this buys reliability at negligible
 * latency cost. */
#define CARRIER_NDA_LOCK_DEFAULT_UP 0.5
#define CARRIER_NDA_LOCK_DEFAULT_DOWN 0.4
#define CARRIER_NDA_LOCK_DEFAULT_N_UP 64u
#define CARRIER_NDA_LOCK_DEFAULT_N_DOWN 32u

/* `held`: no mark, the caller's, or the one a third-order coast made for
 * itself where the caller had made none. The last is good until the loop is
 * back (`back_n` 0 outside a coast); the next coast then marks afresh. */
enum
{
  HELD_NONE   = 0,
  HELD_CALLER = 1,
  HELD_OWN    = 2
};

static void
clear_mark (dp_carrier_nda_state_t *s)
{
  s->held       = HELD_NONE;
  s->held_blk_n = 0u;
  s->held_integ = s->held_pow_avg = s->held_pow_n = 0.0;
  s->held_blk_num = s->held_blk_den = 0.0;
  s->held_lock = s->held_error = 0.0;
}

/* Forget the marked point and run: what it holds belongs to the seed, the
 * denominator and the lock it was marked under. A hold in force ends too. */
static void
drop_hold_point (dp_carrier_nda_state_t *s)
{
  if (s->order == 3 && s->coast)
    s->back_n = 1u; /* this ends a coast as set_coast (0) does */
  s->coast = 0u;
  clear_mark (s);
}

/* Seed the loop integrator so the per-sample frequency estimate (lf.integ,
 * rad/sample) matches the requested carrier offset, and point the NCO at the
 * same frequency — de-rotation is correct from the first sample, before any
 * update runs. */
static void
seed (dp_carrier_nda_state_t *s, double init_norm_freq)
{
  dp_lo_init (&s->nco,
              init_norm_freq); /* centre freq lives in nco.phase_inc */
  s->lf.integ = 0.0;           /* loop filter integrates the correction
                                  from zero; the NCO control port adds it
                                  on top of the centre each sample.      */
  s->ctl_cyc = 0.0;
  /* The boxcar arm starts at unit gain; dp_boxcar_init clears its whole fixed
   * ring, so the pointer-free POD snapshot is deterministic regardless of
   * allocation — which is what dp_carrier_nda_init exists for: an embedder can
   * hold this by value, with no calloc, and still get identical state bytes.
   */
  dp_boxcar_init (&s->arm, s->arm_len, 1.0);
  s->lock       = 0.0;
  s->last_error = 0.0;
  /* The options' running sums restart; their settings are config. */
  s->pow_avg = s->pow_n = 0.0;
  s->blk_n              = 0;
  s->blk_num = s->blk_den = 0.0;
  dp_lockdet_reset (&s->lockdet); /* drop the lock; keep the configured rule */
  drop_hold_point (s);
  if (s->order == 3)
    dp_state_filter_reset (&s->sf); /* the rate too: gains and average kept */
  s->back_n = 0u;
}

/* The active filter's frequency correction, cycles an update. */
static double
loop_integ (const dp_carrier_nda_state_t *s)
{
  return s->order == 3 ? s->sf.integ : s->lf.integ;
}

/* Configure the carrier PI loop for the current (bn, zeta) and scale its gains
 * by 1/(2*pi) so the loop filter natively outputs the NCO's unit (cycles per
 * sample) from the discriminator's radian phase error. The whole loop then
 * runs in NCO cycles: dp_carrier_nda_steer is a pure dp_loop_filter_step (no
 * per-sample conversion) and lf.integ is the frequency correction in
 * cycles/sample.
 *
 * bn is the loop noise bandwidth in cycles/sample. The moving-average arm
 * emits one sample per input sample, so the loop updates every sample (period
 * t = 1); n only sets the window length, so the gains are n-invariant. Folding
 * the radian->cycle constant into the gains leaves the open-loop product (disc
 * slope x gains x NCO gain) unchanged, so the dynamics are identical. */
static int
config_loop (dp_carrier_nda_state_t *s, double bn, double zeta)
{
  /* Scaled, and bn/zeta stored, only once the loop filter took them: it
     refuses outside its domain and writes nothing, and scaling its
     unchanged gains anyway divided the live loop by 2 pi again on every
     refused retune while the getter reported the refused value
     (doppler#2112). */
  if (s->order == 3 && !dp_state_filter_params_ok (bn, 1.0))
    return DP_ERR_INVALID;
  if (dp_loop_filter_configure (&s->lf, bn, zeta, 1.0) != DP_OK)
    return DP_ERR_INVALID;
  if (s->order == 3)
    (void)dp_state_filter_configure (&s->sf, bn, 1.0);
  s->lf.kp *= DP_CARRIER_NDA_INV_2PI;
  s->lf.ki *= DP_CARRIER_NDA_INV_2PI;
  s->bn   = bn;
  s->zeta = zeta;
  return DP_OK;
}

void
dp_carrier_nda_init (dp_carrier_nda_state_t *s, double bn, double zeta,
                     double init_norm_freq, size_t sps, int n, int m)
{
  s->sps     = sps ? sps : 1;
  s->m       = m;
  s->n       = n > 0 ? n : 1;
  s->arm_len = s->sps / (size_t)s->n;
  if (s->arm_len == 0)
    s->arm_len = 1;
  s->seed_norm_freq = init_norm_freq;
  /* In-place (stack/by-value-embedded) init: start detached. seed() is the
   * reset path and deliberately never touches `tlm`, so a reset keeps a live
   * attachment; that leaves init responsible for the initial zero.
   * dp_carrier_nda_create's calloc gets this for free. */
  memset (&s->tlm, 0, sizeof s->tlm);
  /* The composer's options, all off: one update a sample, the limiter, the
     lock EMA. */
  s->t_upd     = 1.0;
  s->den       = DP_CARRIER_NDA_DEN_LIMITER;
  s->den_alpha = 1.0;
  s->den_gamma = 0.0;
  s->blk_len   = 0;
  s->blk_thr   = 0.0;
  s->blk_pfa   = 0.0;
  s->order     = 2;
  s->back_n    = 0u;
  s->coast     = 0u;
  memset (&s->sf, 0, sizeof s->sf);
  /* By-value init is unguarded: the caller checks (bn, zeta) with
     dp_loop_filter_params_ok() first, as dp_carrier_nda_create() does. */
  (void)config_loop (s, bn, zeta);
  dp_lockdet_init (
      &s->lockdet, CARRIER_NDA_LOCK_DEFAULT_UP, CARRIER_NDA_LOCK_DEFAULT_DOWN,
      CARRIER_NDA_LOCK_DEFAULT_N_UP, CARRIER_NDA_LOCK_DEFAULT_N_DOWN);
  seed (s, init_norm_freq);
}

dp_carrier_nda_state_t *
dp_carrier_nda_create (double bn, double zeta, double init_norm_freq,
                       size_t sps, int n, int m)
{
  if (m != 2 && m != 4 && m != 8)
    return NULL; /* only BPSK / QPSK / 8PSK */
  if (sps == 0 || n <= 0 || sps % (size_t)n != 0)
    return NULL; /* arm length must be a whole number of samples */
  if (sps / (size_t)n > DP_BOXCAR_MAX_LEN)
    return NULL; /* boxcar arm window is a fixed in-struct ring */
  /* The loop filter's own domain, refused before allocating: a NaN or an
     overflowing bandwidth gave gains that never recover (doppler#2112). */
  if (!dp_loop_filter_params_ok (bn, zeta, 1.0))
    return NULL;
  dp_carrier_nda_state_t *obj = calloc (1, sizeof (*obj));
  if (!obj)
    return NULL;
  dp_carrier_nda_init (obj, bn, zeta, init_norm_freq, sps, n, m);
  return obj;
}

void
dp_carrier_nda_destroy (dp_carrier_nda_state_t *state)
{
  free (state);
}

/* The updates are numbered from here on, the input as from its start. */
static void
carrier_nda_tlm_restart (dp_carrier_nda_state_t *s)
{
  dp_tlm_event_restart (s->tlm.ctx, &s->tlm.update);
}

void
dp_carrier_nda_reset (dp_carrier_nda_state_t *state)
{
  dp_loop_filter_reset (&state->lf);
  seed (state, state->seed_norm_freq);
  carrier_nda_tlm_restart (state);
}

int
dp_carrier_nda_set_telemetry (dp_carrier_nda_state_t *state, dp_tlm_t *tlm,
                              const char *prefix, uint32_t decim)
{
  return dp_carrier_nda_set_telemetry_on (state, tlm, prefix, decim,
                                          DP_TLM_OWN);
}

int
dp_carrier_nda_set_telemetry_on (dp_carrier_nda_state_t *state, dp_tlm_t *tlm,
                                 const char *prefix, uint32_t decim,
                                 int enable)
{
  if (!tlm)
    {
      state->tlm.ctx = NULL;
      return DP_OK;
    }
  const char              *p      = prefix ? prefix : "car";
  static const char *const sfx[7] = { "lock",          "e",   "freq",
                                      "locked",        "nco", "freq_rate",
                                      "freq_rate_held" };
  char                     name[7][DP_TLM_NAME_MAX];
  for (size_t i = 0; i < 7; i++) /* all names before any registration */
    if (dp_tlm_name_join (name[i], p, sfx[i]) != DP_OK)
      return DP_ERR_INVALID; /* overlong prefix: nothing registered */
  dp_tlm_event_t ev;
  const int      en = dp_tlm_event_attach (&ev, tlm, enable, p, "update");
  if (en < 0)
    return DP_ERR_INVALID; /* no room for the enable, or not one of tlm's */
  int id_lock   = dp_tlm_probe_on (tlm, name[0], decim, en);
  int id_e      = dp_tlm_probe_on (tlm, name[1], decim, en);
  int id_freq   = dp_tlm_probe_on (tlm, name[2], decim, en);
  int id_locked = dp_tlm_probe_state (tlm, name[3], en);
  int id_nco    = dp_tlm_probe_on (tlm, name[4], decim, en);
  int id_rate   = dp_tlm_probe_on (tlm, name[5], decim, en);
  int id_held   = dp_tlm_probe_on (tlm, name[6], decim, en);
  if (id_lock < 0 || id_e < 0 || id_freq < 0 || id_locked < 0 || id_nco < 0
      || id_rate < 0 || id_held < 0)
    return DP_ERR_INVALID; /* table full: attach fails whole */
  state->tlm.id_lock      = id_lock;
  state->tlm.id_e         = id_e;
  state->tlm.id_freq      = id_freq;
  state->tlm.id_locked    = id_locked;
  state->tlm.id_nco       = id_nco;
  state->tlm.id_rate      = id_rate;
  state->tlm.id_rate_held = id_held;
  state->tlm.update       = ev;
  state->tlm.ctx          = tlm; /* set last: emit sites gate on ctx */
  return DP_OK;
}

/* A column for each probe. */
enum
{
  NDA_COLS = 7
};

/* What the kernel leaves of each update. */
typedef struct
{
  size_t at[DP_TLM_ROWS]; /* the sample of the block it was made on */
  double v[DP_TLM_ROWS][NDA_COLS];
} nda_rows_t;

/* The update just made, the fields as the loop holds them; nda_tlm() names
   and converts them after the kernel. */
static JM_FORCEINLINE void
nda_row (const dp_carrier_nda_state_t *s, double *v)
{
  v[0] = s->lock;
  v[1] = s->last_error;
  v[2] = s->order == 3 ? s->sf.integ : s->lf.integ;
  v[3] = s->lockdet.locked;
  v[4] = s->ctl_cyc;
  v[5] = s->sf.rate;
  v[6] = s->sf.rate_avg;
}

/* dp_tlm_want()'s: the one flag. */
static JM_FORCEINLINE unsigned
nda_flags (const dp_carrier_nda_state_t *s)
{
  return s->lockdet.locked != 0;
}

static void
nda_tlm (const dp_carrier_nda_state_t *s, nda_rows_t *r, size_t n)
{
  const int32_t id[NDA_COLS]
      = { s->tlm.id_lock, s->tlm.id_e,    s->tlm.id_freq,     s->tlm.id_locked,
          s->tlm.id_nco,  s->tlm.id_rate, s->tlm.id_rate_held };
  /* dp_carrier_nda_get_norm_freq(), _get_nco_freq() and _get_norm_rate(), of
     each row. The last column is what mark() would hold then: the average. */
  const double ctr = s->nco.norm_freq;
  const double t   = s->t_upd;
  for (size_t i = 0; i < n; i++)
    {
      double *v = r->v[i];
      v[2]      = ctr + v[2] / t;
      v[4]      = ctr + v[4];
      v[5] /= t * t;
      v[6] /= t * t;
    }
  dp_tlm_events (s->tlm.ctx, &s->tlm.update, id, NDA_COLS, r->at, r->v[0], n);
}

void
dp_carrier_nda_tlm_flush (const dp_carrier_nda_state_t *s)
{
  nda_rows_t r;
  if (!s->tlm.ctx)
    return;
  dp_tlm_want_t want = dp_tlm_want (s->tlm.ctx, &s->tlm.update, 0, 1,
                                    &s->tlm.id_locked, 1, nda_flags (s));
  if (dp_tlm_wanted (&want, 0, nda_flags (s)))
    {
      r.at[0] = 0;
      nda_row (s, r.v[0]);
      nda_tlm (s, &r, 1);
    }
  dp_tlm_left (s->tlm.ctx, &s->tlm.update, &want);
}

/* A snapshot this object could hold: its embedded loop filter's gains are
 * the ones its bn, zeta and t give, its boxcar arm writes `ring[pos]`
 * (dp_boxcar_state_ok) and its lock detector's verdict is 0 or 1
 * (dp_lockdet_state_ok). A forged arm wrote past the struct (#2142).
 *
 * config_loop() folds 1/2pi into the filter's gains, so the stored ones are
 * the loop filter's own divided by it. The question dp_loop_filter_state_ok
 * answers is about the filter's own gains, so it is asked of a copy with the
 * fold undone, rather than a second gains check living here. It is the bare
 * predicate: every path that sets the filter (create, init, set_bn) goes
 * through dp_loop_filter_configure's domain check, so a zeroed filter is a
 * forgery that freezes the loop. A composer that embeds one by value (the
 * async receiver's car) initializes it before any blob is
 * taken, so a zeroed embedding is refused, not read as an unseeded loop. */
/* The block lock's threshold on R at a Pfa, dp_det_ratio_threshold()'s:
   set_block_lock sets it and the state check recomputes it. */
static double
carrier_nda_block_thresh (uint32_t len, double pfa)
{
  return dp_det_ratio_threshold (pfa, (int)len);
}

/* A hold point updates could have left: each value under the rule of the
   field it is a copy of, and all of it zero when none is marked. */
static int
carrier_nda_hold_ok (const dp_carrier_nda_state_t *s)
{
  if (s->held > HELD_OWN || s->coast > 1u
      || (s->held == HELD_OWN && s->order != 3))
    return 0;
  if (!s->held)
    return s->held_blk_n == 0 && s->held_integ == 0.0 && s->held_pow_avg == 0.0
           && s->held_pow_n == 0.0 && s->held_blk_num == 0.0
           && s->held_blk_den == 0.0 && s->held_lock == 0.0
           && s->held_error == 0.0;
  return isfinite (s->held_integ) && isfinite (s->held_lock)
         && isfinite (s->held_error) && isfinite (s->held_pow_avg)
         && s->held_pow_avg >= 0.0 && isfinite (s->held_pow_n)
         && s->held_pow_n >= 0.0
         && (s->den != DP_CARRIER_NDA_DEN_LIMITER
             || (s->held_pow_avg == 0.0 && s->held_pow_n == 0.0))
         && (s->blk_len ? s->held_blk_n < s->blk_len : s->held_blk_n == 0)
         && isfinite (s->held_blk_num) && isfinite (s->held_blk_den)
         && s->held_blk_den >= 0.0
         && fabs (s->held_blk_num) <= s->held_blk_den * (1.0 + 1e-12)
         && (s->held_blk_n > 0
             || (s->held_blk_num == 0.0 && s->held_blk_den == 0.0));
}

static int
carrier_nda_state_ok (const dp_carrier_nda_state_t *s)
{
  dp_loop_filter_state_t lf = s->lf;
  lf.kp /= DP_CARRIER_NDA_INV_2PI;
  lf.ki /= DP_CARRIER_NDA_INV_2PI;
  /* `m` is the order create() takes, and the retained bn/zeta the getters
     report are the loop's own, as config_loop() stores them (#2022). */
  /* The options as their setters, and an update, could leave them:
     - a period >= 1;
     - a known denominator with its own weight and design SNR in range (M =
       2 for every form but the limiter), and a running average that is
       finite and >= 0, and zero with its count while the limiter is in
       force;
     - a block lock of 2 to DP_CARRIER_NDA_BLOCK_MAX_LEN updates whose count is
       inside it, whose sums are what updates leave (finite, den >= 0,
       |num| <= den, zero at a block's start), whose threshold is the one
       its (len, pfa) gives and is the rule the lock detector holds; and
       with the block lock off, nothing of it left.
     The threshold is compared within 1e-9 relative, not bit for bit: it
     comes out of a bisection over lgamma and a continued fraction, so a
     blob written on one libm and restored on another may differ by ulps,
     and 1e-9 is far under any difference a Pfa would notice. */
  const int den_ok
      = s->den_alpha > 0.0 && s->den_alpha <= 1.0 && isfinite (s->pow_avg)
        && s->pow_avg >= 0.0 && isfinite (s->pow_n) && s->pow_n >= 0.0
        && (s->den == DP_CARRIER_NDA_DEN_LIMITER
                ? s->den_alpha == 1.0 && s->den_gamma == 0.0
                      && s->pow_avg == 0.0 && s->pow_n == 0.0
            : s->den == DP_CARRIER_NDA_DEN_AVERAGED
                ? s->m == 2 && s->den_alpha < 1.0 && s->den_gamma == 0.0
            : s->den == DP_CARRIER_NDA_DEN_UNIT
                ? s->m == 2 && isfinite (s->den_gamma) && s->den_gamma > 0.0
                : 0);
  int blk_ok;
  if (s->blk_len == 0)
    blk_ok = s->blk_n == 0 && s->blk_thr == 0.0 && s->blk_pfa == 0.0
             && s->blk_num == 0.0 && s->blk_den == 0.0;
  else
    {
      const double r = s->m == 2 && s->blk_len >= 2
                               && s->blk_len <= DP_CARRIER_NDA_BLOCK_MAX_LEN
                               && s->blk_pfa > 0.0 && s->blk_pfa < 0.5
                           ? carrier_nda_block_thresh (s->blk_len, s->blk_pfa)
                           : NAN;
      blk_ok = isfinite (r) && s->blk_n < s->blk_len
               && fabs (s->blk_thr - r) <= 1e-9 * fabs (r)
               && s->lockdet.up_thresh == s->blk_thr
               && s->lockdet.down_thresh == s->blk_thr && isfinite (s->blk_num)
               && isfinite (s->blk_den) && s->blk_den >= 0.0
               && fabs (s->blk_num) <= s->blk_den * (1.0 + 1e-12)
               && (s->blk_n > 0 || (s->blk_num == 0.0 && s->blk_den == 0.0));
    }
  /* The order: at 2 the third-order filter is all zero; at 3 it is one a
     live filter could hold, at this loop's bn, and only a loop that runs is
     coming back. */
  static const dp_state_filter_state_t zero_sf;
  const int                            order_ok
      = s->order == 2
            ? s->back_n == 0u && memcmp (&s->sf, &zero_sf, sizeof zero_sf) == 0
            : s->order == 3 && dp_state_filter_state_ok (&s->sf)
                  && s->sf.bn == s->bn && s->sf.t == 1.0
                  && (!s->coast || s->back_n == 0u);
  return order_ok && (s->m == 2 || s->m == 4 || s->m == 8)
         && dp_loop_filter_state_ok (&lf) && s->bn == s->lf.bn
         && s->zeta == s->lf.zeta && dp_boxcar_state_ok (&s->arm)
         && dp_lockdet_state_ok (&s->lockdet) && isfinite (s->t_upd)
         && s->t_upd >= 1.0
         && (s->den == DP_CARRIER_NDA_DEN_LIMITER
             || s->den == DP_CARRIER_NDA_DEN_AVERAGED
             || s->den == DP_CARRIER_NDA_DEN_UNIT)
         && den_ok && blk_ok && carrier_nda_hold_ok (s);
}

/* Serializable state — pointer-free POD whole-struct snapshot, with the
 * telemetry attachment zeroed in blobs and kept live across restore, and a
 * snapshot carrier_nda_state_ok() rejects refused untouched. */
DP_DEFINE_POD_STATE_TLM_RESTART (dp_carrier_nda, dp_carrier_nda_state_t,
                                 DP_CARRIER_NDA_STATE_MAGIC,
                                 DP_CARRIER_NDA_STATE_VERSION, tlm,
                                 carrier_nda_state_ok, carrier_nda_tlm_restart)

/* Output bound: emitted samples == input length (the de-rotated stream). */
size_t
dp_carrier_nda_steps_max_out (dp_carrier_nda_state_t *state)
{
  (void)state;
  return 0; /* one symbol per sps inputs, so symbols <= inputs */
}

/* The samples from x[*at] on, with what does not change in a call as
   constants: the order, and whether anyone watches. Watched, it ends where
   the rows `want` asks for are full, *n_rows of them. Returns the samples
   written. */
static JM_FORCEINLINE JM_HOT size_t
steps_loop (dp_carrier_nda_state_t *state, const float _Complex *x, size_t *at,
            size_t to, float _Complex *out, size_t max_out, int order,
            nda_rows_t *rows, dp_tlm_want_t *want, size_t *n_rows)
{
  size_t emitted = 0, i = *at, r = 0;
  while (i < to)
    {
      float _Complex d = dp_carrier_nda_wipeoff (state, x[i]);
      /* The arm's moving average, then one update: at the defaults,
         dp_carrier_nda_disc(), the lock EMA and its decision, the steer. */
      dp_carrier_nda_update_at (state, dp_boxcar_step (&state->arm, d), 0.0,
                                order);
      if (emitted < max_out)
        out[emitted++] = d;
      i++;
      if (rows && dp_tlm_wanted (want, i - 1, nda_flags (state)))
        {
          rows->at[r] = i - 1;
          nda_row (state, rows->v[r]);
          if (++r == want->rows)
            break;
        }
    }
  *at = i;
  if (rows)
    *n_rows = r;
  return emitted;
}

/* A watched call: the same loop, a stretch of rows at a time. */
static size_t
steps_watched (dp_carrier_nda_state_t *state, const float _Complex *x,
               size_t x_len, float _Complex *out, size_t max_out)
{
  nda_rows_t rows;
  size_t     emitted = 0, i = 0, n = 0;
  dp_tlm_event_take (state->tlm.ctx, &state->tlm.update, x_len);
  while (i < x_len)
    {
      dp_tlm_want_t want
          = dp_tlm_want (state->tlm.ctx, &state->tlm.update, i, x_len,
                         &state->tlm.id_locked, 1, nda_flags (state));
      emitted += state->order == 3
                     ? steps_loop (state, x, &i, x_len, out + emitted,
                                   max_out - emitted, 3, &rows, &want, &n)
                     : steps_loop (state, x, &i, x_len, out + emitted,
                                   max_out - emitted, 2, &rows, &want, &n);
      if (n)
        nda_tlm (state, &rows, n);
      dp_tlm_left (state->tlm.ctx, &state->tlm.update, &want);
    }
  return emitted;
}

size_t
dp_carrier_nda_steps (dp_carrier_nda_state_t *state, const float _Complex *x,
                      size_t x_len, float _Complex *out, size_t max_out)
{
  /* steps() is the per-sample loop: an update every sample. A composer's
     period is the composition API's (set_update_period). */
  if (state->t_upd != 1.0)
    return 0;
  /* The telemetry check and the order are hoisted to loop entry (neither
   * changes inside a call): this loop updates every sample, so an unwatched
   * one pays for no row. */
  if (state->tlm.ctx)
    return steps_watched (state, x, x_len, out, max_out);
  size_t at = 0;
  return state->order == 3 ? steps_loop (state, x, &at, x_len, out, max_out, 3,
                                         NULL, NULL, NULL)
                           : steps_loop (state, x, &at, x_len, out, max_out, 2,
                                         NULL, NULL, NULL);
}

double
dp_carrier_nda_get_norm_freq (const dp_carrier_nda_state_t *state)
{
  /* Tracked carrier = NCO centre (nco.norm_freq) + the loop's integrated
   * frequency correction (lf.integ, already in cycles/sample — the loop gains
   * carry the rad->cycle scale, see config_loop). This is the SMOOTHED
   * (integrator-only) frequency estimate: under a frequency ramp a
   * second-order loop's lags the true carrier by a constant (the standing
   * phase error lives in the omitted proportional path — see
   * dp_carrier_nda_get_nco_freq), and a third-order one's does not.
   */
  return state->nco.norm_freq + loop_integ (state) / state->t_upd;
}

double
dp_carrier_nda_get_nco_freq (const dp_carrier_nda_state_t *state)
{
  /* The instantaneous NCO frequency command = centre + the FULL loop-filter
   * output (ctl_cyc = integ + kp*e, cycles/sample), i.e. the exact frequency
   * dp_carrier_nda_wipeoff de-rotates by this sample. Unlike get_norm_freq's
   * integrator, this includes the proportional term, so its MEAN rides a
   * frequency ramp with no lag; its per-sample variance IS the loop stress.
   * The right readout for observing the loop track dynamics; not a smoothed
   * estimate. */
  return state->nco.norm_freq + state->ctl_cyc;
}

void
dp_carrier_nda_set_norm_freq (dp_carrier_nda_state_t *state, double val)
{
  state->seed_norm_freq = val;
  dp_loop_filter_reset (&state->lf);
  seed (state, val);
}

double
dp_carrier_nda_get_lock (const dp_carrier_nda_state_t *state)
{
  return state->lock;
}

double
dp_carrier_nda_get_last_error (const dp_carrier_nda_state_t *state)
{
  return state->last_error;
}

double
dp_carrier_nda_get_bn (const dp_carrier_nda_state_t *state)
{
  return state->bn;
}

int
dp_carrier_nda_set_bn (dp_carrier_nda_state_t *state, double val)
{
  return config_loop (state, val, state->zeta);
}

int
dp_carrier_nda_get_m (const dp_carrier_nda_state_t *state)
{
  return state->m;
}

int
dp_carrier_nda_get_n (const dp_carrier_nda_state_t *state)
{
  return state->n;
}

size_t
dp_carrier_nda_get_sps (const dp_carrier_nda_state_t *state)
{
  return state->sps;
}

void
dp_carrier_nda_configure_lock (dp_carrier_nda_state_t *state, double up_thresh,
                               double down_thresh, uint32_t n_up,
                               uint32_t n_down)
{
  /* The EMA's rule: a block lock in force gives way to it, so the reported
     block_thresh and the rule deciding never disagree. */
  if (state->blk_len)
    {
      state->blk_len = state->blk_n = 0;
      state->blk_thr = state->blk_pfa = 0.0;
      state->blk_num = state->blk_den = 0.0;
      state->lock                     = 0.0;
      drop_hold_point (state);
    }
  dp_lockdet_configure (&state->lockdet, up_thresh, down_thresh, n_up, n_down);
}

int
dp_carrier_nda_get_locked (const dp_carrier_nda_state_t *state)
{
  return state->lockdet.locked;
}

int
dp_carrier_nda_set_update_period (dp_carrier_nda_state_t *state, double t_upd)
{
  if (!(isfinite (t_upd) && t_upd >= 1.0) || state->order == 3)
    return DP_ERR_INVALID;
  /* bn and zeta are kept and now mean per update; the filter's gains do
     not depend on the period (the loop is designed at t = 1 an update), so
     only the spread over the update's samples changes. The integrator holds
     cycles an update: rescaled by new/old it keeps the tracked frequency,
     integ / t_upd cycles a sample, through the call. ctl_cyc is already
     cycles a sample and stays. */
  state->lf.integ *= t_upd / state->t_upd;
  state->held_integ *= t_upd / state->t_upd;
  state->t_upd = t_upd;
  return DP_OK;
}

int
dp_carrier_nda_set_denominator (dp_carrier_nda_state_t *state, double alpha,
                                double gamma_d)
{
  if (!(alpha > 0.0 && alpha <= 1.0)
      || !(isfinite (gamma_d) && gamma_d >= 0.0))
    return DP_ERR_INVALID;
  /* alpha 1 with no noise subtracted is one update's own power: the limiter,
     kept on dp_carrier_nda_disc()'s exact arithmetic. */
  const int den = gamma_d > 0.0 ? DP_CARRIER_NDA_DEN_UNIT
                  : alpha < 1.0 ? DP_CARRIER_NDA_DEN_AVERAGED
                                : DP_CARRIER_NDA_DEN_LIMITER;
  if (den != DP_CARRIER_NDA_DEN_LIMITER && state->m != 2)
    return DP_ERR_INVALID;
  state->den       = den;
  state->den_alpha = alpha;
  state->den_gamma = gamma_d;
  state->pow_avg = state->pow_n = 0.0;
  drop_hold_point (state);
  return DP_OK;
}

int
dp_carrier_nda_set_block_lock (dp_carrier_nda_state_t *state, uint32_t len,
                               double pfa, uint32_t n_up, uint32_t n_down)
{
  if (len == 0)
    {
      state->blk_len = 0;
      state->blk_thr = state->blk_pfa = 0.0;
      dp_lockdet_configure (&state->lockdet, CARRIER_NDA_LOCK_DEFAULT_UP,
                            CARRIER_NDA_LOCK_DEFAULT_DOWN,
                            CARRIER_NDA_LOCK_DEFAULT_N_UP,
                            CARRIER_NDA_LOCK_DEFAULT_N_DOWN);
    }
  else
    {
      if (state->m != 2 || len < 2 || len > DP_CARRIER_NDA_BLOCK_MAX_LEN
          || !(pfa > 0.0 && pfa < 0.5))
        return DP_ERR_INVALID;
      state->blk_len = len;
      state->blk_pfa = pfa;
      state->blk_thr = carrier_nda_block_thresh (len, pfa);
      dp_lockdet_configure (&state->lockdet, state->blk_thr, state->blk_thr,
                            n_up, n_down);
    }
  state->blk_n   = 0;
  state->blk_num = state->blk_den = 0.0;
  state->lock                     = 0.0;
  dp_lockdet_reset (&state->lockdet);
  drop_hold_point (state);
  return DP_OK;
}

double
dp_carrier_nda_get_block_thresh (const dp_carrier_nda_state_t *state)
{
  return state->blk_thr;
}

double
dp_carrier_nda_get_lock_interval (const dp_carrier_nda_state_t *state)
{
  return state->t_upd * (double)state->blk_len;
}

double
dp_carrier_nda_settle_time (const dp_carrier_nda_state_t *state, double delay)
{
  /* The second-order gains take radians: per cycle they are 2 pi larger. */
  const double c = 1.0 / DP_CARRIER_NDA_INV_2PI;
  return state->t_upd
         * (state->order == 3
                ? dp_state_filter_loop_settle_time (
                      3, state->sf.kp, state->sf.ki, state->sf.kr, delay,
                      DP_LOOP_FILTER_SETTLE_EPS)
                : dp_state_filter_loop_settle_time (
                      2, state->lf.kp * c, state->lf.ki * c, 0.0, delay,
                      DP_LOOP_FILTER_SETTLE_EPS));
}

double
dp_carrier_nda_get_settle_time (const dp_carrier_nda_state_t *state)
{
  return dp_carrier_nda_settle_time (
      state, state->t_upd > 1.0 ? 0.5 : 0.5 * (double)(state->arm_len - 1u));
}

void
dp_carrier_nda_hold (dp_carrier_nda_state_t *state)
{
  /* The integrator's frequency, cycles a sample: the proportional term was
     one update's phase step and is not repeated. The third-order filter
     moves on by one update. */
  if (state->order == 3)
    {
      if (state->coast)
        (void)dp_state_filter_coast (&state->sf);
      else if (state->back_n)
        (void)dp_state_filter_step_held (&state->sf, 0.0);
      else
        (void)dp_state_filter_step (&state->sf, 0.0);
    }
  state->ctl_cyc = loop_integ (state) / state->t_upd;
}

void
dp_carrier_nda_hold_here (dp_carrier_nda_state_t *state)
{
  state->held         = HELD_CALLER;
  state->held_integ   = state->lf.integ;
  state->held_pow_avg = state->pow_avg;
  state->held_pow_n   = state->pow_n;
  state->held_blk_n   = state->blk_n;
  state->held_blk_num = state->blk_num;
  state->held_blk_den = state->blk_den;
  state->held_lock    = state->lock;
  state->held_error   = state->last_error;
  if (state->order == 3)
    dp_state_filter_mark (&state->sf);
}

/* A coast's own mark, where the caller has made none. */
static void
own_mark (dp_carrier_nda_state_t *s)
{
  dp_carrier_nda_hold_here (s);
  s->held = HELD_OWN;
}

void
dp_carrier_nda_set_coast (dp_carrier_nda_state_t *state, int coast)
{
  if (coast && !state->coast)
    {
      if (state->order == 3
          && (state->held == HELD_NONE
              || (state->held == HELD_OWN && !state->back_n)))
        own_mark (state);
      if (state->held)
        {
          state->lf.integ   = state->held_integ;
          state->pow_avg    = state->held_pow_avg;
          state->pow_n      = state->held_pow_n;
          state->blk_n      = state->held_blk_n;
          state->blk_num    = state->held_blk_num;
          state->blk_den    = state->held_blk_den;
          state->lock       = state->held_lock;
          state->last_error = state->held_error;
        }
      if (state->order == 3)
        {
          /* The period's own update is the hold() or update() still to
             come. */
          dp_state_filter_to_mark (&state->sf);
          state->back_n  = 0u;
          state->ctl_cyc = state->sf.integ / state->t_upd;
        }
      else
        dp_carrier_nda_hold (state);
      dp_lockdet_reset (&state->lockdet);
    }
  else if (!coast && state->coast && state->order == 3)
    state->back_n = 1u;
  state->coast = coast ? 1u : 0u;
}

int
dp_carrier_nda_set_order (dp_carrier_nda_state_t *state, int order, double bn)
{
  if ((order != 2 && order != 3)
      || !dp_loop_filter_params_ok (bn, state->zeta, 1.0)
      || (order == 3 && !dp_state_filter_params_ok (bn, 1.0)))
    return DP_ERR_INVALID;
  /* Domains checked: nothing below can refuse. */
  if (order == 3 && state->order == 2)
    {
      dp_state_filter_init (&state->sf, bn, 1.0);
      dp_state_filter_seed (&state->sf, state->lf.integ, 0.0);
      if (state->held)
        state->sf.held_integ = state->held_integ;
      state->lf.integ = state->held_integ = 0.0;
      state->order                        = 3;
      if (state->coast && !state->held)
        own_mark (state); /* a coast in force goes on from here */
    }
  else if (order == 2 && state->order == 3)
    {
      if (state->held == HELD_OWN)
        clear_mark (state); /* order 2 coasts from where it is */
      state->lf.integ   = state->sf.integ;
      state->held_integ = state->held ? state->sf.held_integ : 0.0;
      memset (&state->sf, 0, sizeof state->sf);
      state->back_n = 0u;
    }
  state->order = order;
  return config_loop (state, bn, state->zeta);
}

int
dp_carrier_nda_get_order (const dp_carrier_nda_state_t *state)
{
  return state->order;
}

int
dp_carrier_nda_set_norm_rate (dp_carrier_nda_state_t *state, double val)
{
  if (state->order != 3)
    return DP_ERR_INVALID;
  dp_state_filter_seed (&state->sf, state->sf.integ,
                        val * state->t_upd * state->t_upd);
  return DP_OK;
}

double
dp_carrier_nda_get_norm_rate (const dp_carrier_nda_state_t *state)
{
  return state->sf.rate / (state->t_upd * state->t_upd); /* 0 at order 2 */
}

double
dp_carrier_nda_start_share (double bn, double rate, double freq)
{
  return fabs (rate) / (DP_CARRIER_NDA_START_RATE * bn * bn)
         + fabs (freq) / (DP_CARRIER_NDA_START_FREQ * bn);
}

/* The rate at which the discriminator's mean output is all it can give, `1/m`
   radians times its slope. The stored ki takes radians and gives cycles an
   update. */
static double
rate_ceiling (const dp_carrier_nda_state_t *s, double slope)
{
  return slope * s->lf.ki / (double)s->m / (s->t_upd * s->t_upd);
}

double
dp_carrier_nda_max_norm_rate (const dp_carrier_nda_state_t *state,
                              double                        slope)
{
  if (state->order == 3)
    return INFINITY;
  return DP_CARRIER_NDA_HOLD_SHARE * rate_ceiling (state, slope);
}

double
dp_carrier_nda_rest_phase (const dp_carrier_nda_state_t *state, double rate,
                           double slope)
{
  if (state->order == 3)
    return 0.0;
  /* asin's NaN past 1 is the answer there. */
  return asin (fabs (rate) / rate_ceiling (state, slope)) / (double)state->m;
}

int
dp_carrier_nda_set_rate_average (dp_carrier_nda_state_t *state, double t_avg)
{
  if (state->order != 3)
    return DP_ERR_INVALID;
  return dp_state_filter_set_rate_average (&state->sf, t_avg);
}

void
dp_carrier_nda_wipeoff_block (dp_carrier_nda_state_t *state,
                              const float _Complex *x, size_t n,
                              float _Complex *out)
{
  (void)dp_lo_mix_down (&state->nco, x, n, state->ctl_cyc, out, n);
}

dp_lockdet_rule_t
dp_carrier_nda_get_lock_rule (const dp_carrier_nda_state_t *state)
{
  return dp_lockdet_rule (&state->lockdet);
}

double
dp_carrier_nda_get_nco_phase_ahead (const dp_carrier_nda_state_t *state,
                                    size_t                        ahead)
{
  /* Unsigned wrap is the NCO's modulus; the increment is the one
     dp_lo_step_ctrl() adds each sample until the next steer. */
  const uint32_t inc
      = state->nco.phase_inc + dp_nco_norm_freq_to_inc (state->ctl_cyc);
  return dp_nco_word_to_norm (state->nco.phase + (uint32_t)ahead * inc);
}
