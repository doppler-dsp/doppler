/*
 * ratesync_core.c — symbol-timing recovery closed around a matched-filter
 * rate cascade.
 *
 * The object owns one `RateConverter` whose terminal stage carries the pulse;
 * everything here is lifecycle, configuration and serialization. The per-input
 * work is the force-inlined dp_ratesync_step_ted() in the header, and the
 * design arguments (why the TED normaliser is the energy SUM, why the loop
 * stays open until the cascade is primed, why the T/2 parity does not matter)
 * live there too.
 */
#include "doppler/ratesync/ratesync_core.h"
#include "doppler/RateConverter/RateConverter_private.h"
#include "doppler/ratesync/ratesync_private.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Lock-detector defaults.
 *
 * lock_signal here is the SAME statistic symsync block-averages --
 * 2*(|on|^2 - |mid|^2)/(|on|^2 + |mid|^2), formed from an on-time strobe and a
 * transition-gate strobe half a symbol earlier -- so symsync's sizing carries
 * over: avgs = 133 and a threshold of 0.311, its (pfa = 1e-3, pd = 0.9)
 * sizing per decision at rolloff 0.35 / esno_min 10 dB.
 *
 * The verify counts are derived from one per-decision false-transition
 * budget, DP_RATESYNC_LOCK_BUDGET (the library's convention: an absolute
 * probability per decision, the value the Dll's declare and the async
 * receiver's code-lock drop use), through dp_det_verify_count():
 *   n_up   = verify_count(pfa,    budget) = verify_count(1e-3, 1e-6) = 2;
 *   n_down = verify_count(1 - pd, budget) = verify_count(0.1,  1e-6) = 6.
 * They are literals here so RateSync links nothing for them;
 * test_ratesync_core.c recomputes both and fails on any drift. The rates
 * are the sizing point's: whether the counts meet the budget at another
 * Es/N0 is the caller's to measure, and a caller that knows its budget sets
 * its own through dp_ratesync_configure_lock_raw().
 *
 * The (pfa, pd) SIZING entry point (dp_symsync_configure_lock) is deliberately
 * NOT mirrored: its constants were calibrated against symsync's own geometry
 * by Monte Carlo, and re-exposing the formula for a different front end
 * without repeating that validation would be asserting a calibration nobody
 * measured. */
#define RATESYNC_LOCK_DEFAULT_AVGS 133u
#define RATESYNC_LOCK_DEFAULT_THRESH 0.311
#define RATESYNC_LOCK_DEFAULT_N_UP 2u
#define RATESYNC_LOCK_DEFAULT_N_DOWN 6u

/* ------------------------------------------------------------------
 * The timing loop on its own — no cascade, no filter.
 * ------------------------------------------------------------------ */

/* Start the count of dp_ratesync_loop_settle() again. */
static void
settle_restart (dp_ratesync_loop_t *l)
{
  l->settle_run  = 0;
  l->settle_sign = 0;
  l->settled     = 0;
}

void
dp_ratesync_loop_init (dp_ratesync_loop_t *l, double sps, size_t m, double bn,
                       double zeta, int ted)
{
  l->sps        = sps;
  l->m          = m;
  l->bn         = bn;
  l->zeta       = zeta;
  l->ted        = ted;
  l->term_rate  = 0.0;
  l->prime_taps = 0;
  l->term       = NULL;
  /* Unity until a cascade is bound: with no pulse there is no computable
     detector slope, and the loop then behaves as an un-normalised one. Set
     here rather than in reset() because it is CONFIGURATION — reset re-seeds
     the running state and keeps the geometry, exactly as term_rate and
     prime_taps do. Putting it in reset() clobbered it on every reset, which
     test_reset caught as a run/re-run mismatch. */
  l->ted_scale     = 1.0;
  l->acquires      = 0;
  l->settle_on     = 0;
  l->settle_window = 0;
  l->settle_rate   = 0.0;
  l->settle_need   = 0;
  /* Loop update period is one symbol: the TED fires once per on-time strobe,
     and bn is normalised to the symbol rate. */
  dp_loop_filter_init (&l->lf, bn, zeta, 1.0);
  /* The in-phase detector's lock is another statistic: transitions only. */
  const int    trans = ted == DP_RATESYNC_TED_DTTL_INPHASE;
  const double level
      = trans ? DP_RATESYNC_LOCK_TRANS_THRESH : RATESYNC_LOCK_DEFAULT_THRESH;
  l->avgs = trans ? DP_RATESYNC_LOCK_TRANS_AVGS : RATESYNC_LOCK_DEFAULT_AVGS;
  dp_lockdet_init (&l->lock, level, level, RATESYNC_LOCK_DEFAULT_N_UP,
                   RATESYNC_LOCK_DEFAULT_N_DOWN);
  l->tlm.ctx = NULL;
  dp_ratesync_loop_reset (l);
}

int
dp_ratesync_settle_rule (double bn, double zeta, size_t window,
                         double *max_rate, uint32_t *transitions)
{
  if (!(bn > 0.0 && isfinite (bn)) || !(zeta > 0.0 && isfinite (zeta)))
    return DP_ERR_INVALID;
  /* The four measured numbers are DP_RATESYNC_SETTLE_* (private header),
     which says what prints them. 3.72 is the one-sided normal quantile of
     1e-4: one window in 10,000 slips at the rate returned. */
  const double room = 0.5
                      - 3.72
                            * sqrt (DP_RATESYNC_SETTLE_JITTER * bn
                                    + DP_RATESYNC_SETTLE_SCATTER
                                          * DP_RATESYNC_SETTLE_SCATTER);
  if (!(room > 0.0))
    return DP_ERR_INVALID;
  const double r
      = room
        / ((double)window
           + (DP_RATESYNC_SETTLE_OPEN + DP_RATESYNC_SETTLE_SHIFT) / bn);
  const double wn = 2.0 * bn / (zeta + 1.0 / (4.0 * zeta));
  /* From half a symbol off to the error a rate of r has made by itself;
     half the symbols of random data carry a transition. */
  const double k
      = 0.5 * log (0.5 * bn / (DP_RATESYNC_SETTLE_OPEN * r)) / (zeta * wn);
  *max_rate    = r;
  *transitions = k > 1.0 ? (uint32_t)ceil (k) : 1u;
  return DP_OK;
}

int
dp_ratesync_loop_configure_settle (dp_ratesync_loop_t *l, int on,
                                   size_t window)
{
  double   rate = 0.0;
  uint32_t need = 0;
  if (on
      && dp_ratesync_settle_rule (l->bn, l->zeta, window, &rate, &need)
             != DP_OK)
    return DP_ERR_INVALID;
  /* The stream runs on through a resize, so its last symbol still counts. */
  const int sign   = on && l->settle_on ? l->settle_sign : 0;
  l->settle_on     = on != 0;
  l->settle_window = on ? window : 0;
  l->settle_rate   = rate;
  l->settle_need   = need;
  settle_restart (l);
  l->settle_sign = sign;
  return DP_OK;
}

double
dp_ratesync_loop_settle_time (const dp_ratesync_loop_t *l)
{
  return dp_loop_filter_settle_time (l->bn, l->zeta,
                                     DP_LOOP_FILTER_SETTLE_EPS);
}

void
dp_ratesync_loop_set_cascade (dp_ratesync_loop_t *l, double term_rate,
                              size_t prime_taps)
{
  l->term_rate  = term_rate;
  l->prime_taps = prime_taps;
  l->prime_left = prime_taps + 1u;
  /* Geometry given by hand: there is no stage to read `mu` from, and keeping
     a pointer bound by an earlier cascade would report another object's
     phase. The probe reports 0 instead. */
  l->term = NULL;
}

/* Describe the cascade's terminal stage to the loop: the rate `ctrl` is
   referenced to, and the tap count that sets the prime length. Read once at
   create so the hot path never walks the cascade. */
void
dp_ratesync_loop_bind_cascade (dp_ratesync_loop_t             *l,
                               const dp_RateConverter_state_t *rc)
{
  size_t                   ntaps     = 0;
  double                   term_rate = 0.0;
  const dp_resamp_state_t *term      = NULL;
  int                      last      = rc->n_stages - 1;
  if (last >= 0 && rc->stage_types[last] == DP_RC_STAGE_RESAMP)
    {
      term      = (const dp_resamp_state_t *)rc->stage_ptrs[last];
      ntaps     = dp_resamp_get_num_taps (term);
      term_rate = dp_resamp_get_rate (term);
    }
  /* The steered-rate bound's premise (doppler#3408): the nominal terminal
     rate is under the converter's bound, so only a loop transient meets the
     clamp. RateSync and MpskReceiver set the bound (dp_ratesync_rate_bound)
     just before binding, and both refuse an interpolating geometry, so this
     holds for everything they accept; one that broke it would track AT the
     bound in the steady state. A converter nobody bounds (+INFINITY)
     passes. */
  assert (term_rate < rc->ctrl_rate_max
          && "the nominal terminal rate is under the converter's steered-"
             "rate bound, so only a transient meets the clamp");
  dp_ratesync_loop_set_cascade (l, term_rate, ntaps);

  /* The detector's own contribution, from the pulse the cascade already
     holds — the same walk, so no caller learns a new call and MpskReceiver
     gets it by construction. A plain cascade has no matched pulse and so no
     computable slope; leave the scale at unity and let the loop behave as it
     always did there. */
  if (rc->pulse != DP_RC_PULSE_NONE)
    {
      /* The in-phase DTTL's slope is the DTTL's (dp_dttl_inphase_ted()). */
      const int ted = l->ted == DP_RATESYNC_TED_DTTL_INPHASE
                          ? DP_RATESYNC_TED_DTTL
                          : l->ted;
      double    k = dp_symsync_ted_slope (ted, rc->pulse, rc->beta, rc->span);
      if (k > 0.0)
        l->ted_scale = 1.0 / k;
    }

  /* AFTER set_cascade, which clears it: keep the stage itself for the `mu`
     probe. The loop steers this accumulator, so its phase is the loop's own
     output, but the cascade does not report it any other way. */
  l->term = term;
}

void
dp_ratesync_loop_reset (dp_ratesync_loop_t *l)
{
  dp_loop_filter_reset (&l->lf);
  l->ctrl       = 0.0;
  l->last_error = 0.0;
  l->rate_est   = l->sps;
  l->have_prev  = 0;
  l->out_count  = 0;
  l->ring_n     = 0;
  l->prev_on    = 0.0f;
  memset (l->ring, 0, sizeof (l->ring));
  l->lock_sum   = 0.0;
  l->lock_count = 0;
  l->lock_stat  = 0.0;
  dp_lockdet_reset (&l->lock);
  l->state     = l->acquires ? DP_RATESYNC_ACQUIRING : DP_RATESYNC_TRACKING;
  l->present   = 0;
  l->had_lock  = 0;
  l->miss_run  = 0;
  l->seed_left = 0;
  settle_restart (l);
  /* Terminal-stage OUTPUTS to discard while the cascade's delay lines fill.
     Counting outputs rather than strobes is what makes this rate-independent:
     the bank spans num_taps of its own input samples, and since the terminal
     stage never interpolates here (rate = m/sps <= 1) it cannot emit more
     than num_taps outputs while those inputs arrive. Discarding num_taps
     outputs therefore always covers the fill, whatever m and sps are.
     Steering during the fill is meaningless — the eye statistic swings over
     its whole +-2 range there — and costs an acquisition. */
  l->prime_left = l->prime_taps + 1u;
}

/* Leave tracking. Acquiring starts the rate from zero; a coast holds it.
   Either way the loop is open from here: no filter update, the control the
   integrator alone gives, and a lock detector that starts over when a seed
   closes the loop again. */
static void
loop_leave (dp_ratesync_loop_t *l, int state)
{
  l->state      = state;
  l->had_lock   = 0;
  l->miss_run   = 0;
  l->seed_left  = 0;
  l->lock_sum   = 0.0;
  l->lock_count = 0;
  l->last_error = 0.0;
  dp_lockdet_reset (&l->lock);
  if (state == DP_RATESYNC_ACQUIRING)
    {
      dp_loop_filter_reset (&l->lf);
      l->rate_est = l->sps;
    }
  l->ctrl = l->lf.integ * l->term_rate;
}

void
dp_ratesync_loop_set_acquisition (dp_ratesync_loop_t *l, int on)
{
  l->acquires = on ? 1 : 0;
  if (!on)
    {
      l->state     = DP_RATESYNC_TRACKING;
      l->seed_left = 0;
    }
  else if (l->state == DP_RATESYNC_TRACKING && !l->lock.locked)
    loop_leave (l, DP_RATESYNC_ACQUIRING);
}

void
dp_ratesync_loop_set_presence (dp_ratesync_loop_t *l, int present)
{
  l->present = present;
  if (!l->present && l->state == DP_RATESYNC_COASTING)
    loop_leave (l, DP_RATESYNC_ACQUIRING);
}

void
dp_ratesync_loop_decide (dp_ratesync_loop_t *l, int was, int now)
{
  if (now)
    {
      l->had_lock = 1;
      l->miss_run = 0;
      return;
    }
  if (was)
    {
      /* A declared lock dropped: with the signal known to be there the
         clock is worth keeping, without it there is nothing to keep. */
      loop_leave (l,
                  l->present ? DP_RATESYNC_COASTING : DP_RATESYNC_ACQUIRING);
      return;
    }
  /* Not declared yet. The lock detector counts misses only once it has
     declared, so the run of decisions that were not hits is kept here. */
  if (l->lock_stat > l->lock.up_thresh)
    l->miss_run = 0;
  else if (++l->miss_run >= l->lock.n_down)
    loop_leave (l, DP_RATESYNC_ACQUIRING);
}

int
dp_ratesync_loop_seed (dp_ratesync_loop_t *l, double ahead, double rate,
                       int set_rate)
{
  if (!isfinite (ahead) || ahead < 0.0 || (set_rate && !(fabs (rate) < 0.5)))
    return DP_ERR_INVALID;
  const double m     = (double)l->m;
  const double whole = floor (ahead);
  const double r     = ahead - whole;
  if (set_rate)
    l->lf.integ = rate;
  const double held = l->lf.integ * l->term_rate;
  /* Each of the next m intervals longer by r / m of itself: the symbol is
     r outputs longer and the outputs after it are on the instant. */
  l->ctrl      = (l->term_rate + held) * m / (m + r) - l->term_rate;
  l->seed_left = 2u * l->m;
  /* The next output is `whole` outputs short of an on-time one, and the
     strobe count starts only after the outputs the fill still drops. */
  const size_t k = (size_t)fmod (whole, m);
  l->out_count   = (l->prime_left % l->m + l->m - k) % l->m;
  l->state       = DP_RATESYNC_TRACKING;
  l->had_lock    = 0;
  l->miss_run    = 0;
  l->lock_sum    = 0.0;
  l->lock_count  = 0;
  l->last_error  = 0.0;
  dp_lockdet_reset (&l->lock);
  return DP_OK;
}

int
dp_ratesync_loop_configure (dp_ratesync_loop_t *l, double bn, double zeta)
{
  /* The loop filter's own domain (it also refuses an infinite bn or zeta,
     which the private check here let through; doppler#2103), refused with
     a status so a caller -- and the Python setter -- can tell (#2646). */
  double   rate;
  uint32_t need;
  if (!dp_loop_filter_params_ok (bn, zeta, 1.0)
      || (l->settle_on
          && dp_ratesync_settle_rule (bn, zeta, l->settle_window, &rate, &need)
                 != DP_OK))
    return DP_ERR_INVALID;
  l->bn   = bn;
  l->zeta = zeta;
  if (l->settle_on)
    (void)dp_ratesync_loop_configure_settle (l, 1, l->settle_window);
  /* dp_loop_filter_init does not touch integ, so a retune preserves the lock.
   */
  dp_loop_filter_init (&l->lf, bn, zeta, 1.0);
  return DP_OK;
}

void
dp_ratesync_loop_configure_lock_raw (dp_ratesync_loop_t *l, size_t avgs,
                                     double up_thresh, double down_thresh,
                                     uint32_t n_up, uint32_t n_down)
{
  l->avgs = avgs < 1u ? 1u : avgs;
  dp_lockdet_init (&l->lock, up_thresh, down_thresh, n_up, n_down);
  /* Drop the in-flight block and the decision: the next call must be made
     from looks gathered entirely under the new geometry. */
  l->lock_sum   = 0.0;
  l->lock_count = 0;
  l->lock_stat  = 0.0;
  dp_lockdet_reset (&l->lock);
}

void
dp_ratesync_loop_tlm_cols (const dp_ratesync_loop_t *l, int32_t *id, double *v,
                           size_t stride, size_t n)
{
  const int32_t own[DP_RATESYNC_TLM_COLS]
      = { l->tlm.id_e,      l->tlm.id_ctrl, l->tlm.id_rate, l->tlm.id_lock,
          l->tlm.id_locked, l->tlm.id_mu,   l->tlm.id_prop, l->tlm.id_integ };
  memcpy (id, own, sizeof own);
  for (; n--; v += stride)
    {
      v[5] = dp_nco_word_to_norm ((uint32_t)v[5]);
      v[6] = l->lf.kp * v[0];
    }
}

/* What the kernel leaves of each symbol. */
typedef struct
{
  size_t at[DP_TLM_ROWS]; /* the sample of the block it came out on */
  double v[DP_TLM_ROWS][DP_RATESYNC_TLM_COLS];
} ratesync_rows_t;

static void
ratesync_tlm (const dp_ratesync_loop_t *l, ratesync_rows_t *r, size_t n)
{
  int32_t id[DP_RATESYNC_TLM_COLS];
  if (!l->tlm.ctx || !n)
    return;
  const int due = dp_tlm_rows_due (l->tlm.ctx, &l->tlm.symbol, r->at[n - 1]);
  dp_ratesync_loop_tlm_cols (l, id, r->v[0], DP_RATESYNC_TLM_COLS,
                             due ? n : 0);
  dp_tlm_events (l->tlm.ctx, &l->tlm.symbol, id, DP_RATESYNC_TLM_COLS, r->at,
                 r->v[0], n);
}

void
dp_ratesync_loop_tlm_flush (const dp_ratesync_loop_t *l)
{
  ratesync_rows_t r;
  r.at[0] = 0;
  dp_ratesync_loop_tlm_row (l, r.v[0]);
  ratesync_tlm (l, &r, 1);
}

void
dp_ratesync_tlm_step (dp_ratesync_state_t *s, int symbol)
{
  dp_tlm_event_take (s->loop.tlm.ctx, &s->loop.tlm.symbol, 1);
  if (symbol)
    dp_ratesync_loop_tlm_flush (&s->loop);
}

int
dp_ratesync_loop_set_telemetry (dp_ratesync_loop_t *l, dp_tlm_t *tlm,
                                const char *prefix, uint32_t decim)
{
  return dp_ratesync_loop_set_telemetry_on (l, tlm, prefix, decim, DP_TLM_OWN);
}

int
dp_ratesync_loop_set_telemetry_on (dp_ratesync_loop_t *l, dp_tlm_t *tlm,
                                   const char *prefix, uint32_t decim,
                                   int enable)
{
  if (!tlm) /* detach: probe sites revert to the single-branch cost */
    {
      l->tlm.ctx = NULL;
      return DP_OK;
    }
  const char              *p = prefix ? prefix : "sync";
  static const char *const sfx[DP_RATESYNC_TLM_COLS]
      = { "e", "ctrl", "rate", "lock", "locked", "mu", "prop", "integ" };
  char name[DP_RATESYNC_TLM_COLS][DP_TLM_NAME_MAX];
  /* all names before any registration */
  for (size_t i = 0; i < DP_RATESYNC_TLM_COLS; i++)
    if (dp_tlm_name_join (name[i], p, sfx[i]) != DP_OK)
      return DP_ERR_INVALID; /* overlong prefix: nothing registered */
  dp_tlm_event_t ev;
  const int      en = dp_tlm_event_attach (&ev, tlm, enable, p, "symbol");
  if (en < 0)
    return DP_ERR_INVALID; /* no room for the enable, or not one of tlm's */
  int id[DP_RATESYNC_TLM_COLS];
  for (size_t i = 0; i < DP_RATESYNC_TLM_COLS; i++)
    if ((id[i] = i == 4 /* locked */
                     ? dp_tlm_probe_state (tlm, name[i], en)
                     : dp_tlm_probe_on (tlm, name[i], decim, en))
        < 0)
      return DP_ERR_INVALID; /* table full: attach fails whole */
  l->tlm.id_e      = id[0];
  l->tlm.id_ctrl   = id[1];
  l->tlm.id_rate   = id[2];
  l->tlm.id_lock   = id[3];
  l->tlm.id_locked = id[4];
  l->tlm.id_mu     = id[5];
  l->tlm.id_prop   = id[6];
  l->tlm.id_integ  = id[7];
  l->tlm.symbol    = ev;
  l->tlm.ctx       = tlm; /* set last: emit sites gate on ctx */
  return DP_OK;
}

/* ── Serializable state — the loop's running scalars, then its child ────────
 *
 * The strobe ring and its counters are running state too — a resumed instance
 * that forgot which output was on-time would restart the parity search, and
 * the prime countdown must not re-arm on a stream that is already flowing. */

/* Scalars packed between the envelope and the child. */
#define DP_RS_DOUBLES                                                         \
  5 /* ctrl, last_error, rate_est, lock_sum, lock_stat                        \
     */
#define DP_RS_U64S                                                            \
  16 /* ted, have_prev, prime_left, out_count, ring_n, state, present,        \
        had_lock, miss_run, seed_left, avgs, settle_on, settle_window,        \
        settle_run, settle_sign, settled */

size_t
dp_ratesync_loop_state_bytes (const dp_ratesync_loop_t *l)
{
  return sizeof (dp_state_hdr_t) + DP_RS_DOUBLES * sizeof (double)
         + DP_RS_U64S * sizeof (uint64_t) + sizeof (uint64_t) /* lock_count */
         + (DP_RATESYNC_MAX_M / 2 + 1 + 1)
               * sizeof (float _Complex) /* ring+prev */
         + dp_lockdet_state_bytes (&l->lock)
         + dp_loop_filter_state_bytes (&l->lf);
}

void
dp_ratesync_loop_get_state (const dp_ratesync_loop_t *l, void *blob)
{
  const size_t total = dp_ratesync_loop_state_bytes (l);
  dp_writer_t  w     = dp_writer_init (blob, total);
  dp_w_hdr (&w, DP_RATESYNC_LOOP_STATE_MAGIC, DP_RATESYNC_LOOP_STATE_VERSION,
            total);
  /* The detector is a reject key: construct-time config that changes what
     every other field means (an error from the other detector, a loop
     state settled under it), so it is packed to be checked, not restored. */
  dp_w_u64 (&w, (uint64_t)l->ted);
  dp_w_f64 (&w, l->ctrl);
  dp_w_f64 (&w, l->last_error);
  dp_w_f64 (&w, l->rate_est);
  dp_w_f64 (&w, l->lock_sum);
  dp_w_f64 (&w, l->lock_stat);
  dp_w_u64 (&w, (uint64_t)(l->have_prev ? 1u : 0u));
  dp_w_u64 (&w, (uint64_t)l->prime_left);
  dp_w_u64 (&w, (uint64_t)l->out_count);
  dp_w_u64 (&w, (uint64_t)l->ring_n);
  dp_w_u64 (&w, (uint64_t)l->state);
  dp_w_u64 (&w, (uint64_t)(int64_t)l->present);
  dp_w_u64 (&w, (uint64_t)(l->had_lock ? 1u : 0u));
  dp_w_u64 (&w, (uint64_t)l->miss_run);
  dp_w_u64 (&w, (uint64_t)l->seed_left);
  dp_w_u64 (&w, (uint64_t)l->avgs);
  dp_w_u64 (&w, (uint64_t)l->lock_count);
  dp_w_u64 (&w, (uint64_t)l->settle_on);
  dp_w_u64 (&w, (uint64_t)l->settle_window);
  dp_w_u64 (&w, (uint64_t)l->settle_run);
  dp_w_u64 (&w, (uint64_t)(int64_t)l->settle_sign);
  dp_w_u64 (&w, (uint64_t)l->settled);
  dp_w_bytes (&w, l->ring, sizeof (l->ring));
  dp_w_bytes (&w, &l->prev_on, sizeof (l->prev_on));
  DP_W_CHILD (&w, dp_lockdet, &l->lock);
  dp_loop_filter_get_state (&l->lf, (char *)blob + w.off);
}

int
dp_ratesync_loop_set_state (dp_ratesync_loop_t *l, const void *blob)
{
  const size_t total = dp_ratesync_loop_state_bytes (l);
  int rc = dp_state_validate (blob, total, DP_RATESYNC_LOOP_STATE_MAGIC,
                              DP_RATESYNC_LOOP_STATE_VERSION);
  if (rc != DP_OK)
    return rc;

  /* DECODE the loop's own fields into a copy, restore the CHILD, then
     COMMIT: the fields are written only once the loop filter has accepted
     its sub-blob, so a refusal changes nothing (doppler#2104). They used to
     be written first, and a refused child left them holding the blob's
     values. The copy keeps every field the blob does not carry (the
     configuration), and the loop filter's own slot is restored in place. */
  dp_ratesync_loop_t n = *l;
  dp_reader_t        r = dp_reader_init (blob, total);
  r.off                = sizeof (dp_state_hdr_t);
  if (dp_r_u64 (&r) != (uint64_t)l->ted)
    return DP_ERR_INVALID; /* a blob from the other detector's loop */
  n.ctrl            = dp_r_f64 (&r);
  n.last_error      = dp_r_f64 (&r);
  n.rate_est        = dp_r_f64 (&r);
  n.lock_sum        = dp_r_f64 (&r);
  n.lock_stat       = dp_r_f64 (&r);
  n.have_prev       = (dp_r_u64 (&r) & 1u) ? 1 : 0;
  n.prime_left      = (size_t)dp_r_u64 (&r);
  n.out_count       = (size_t)dp_r_u64 (&r);
  n.ring_n          = (size_t)dp_r_u64 (&r);
  const uint64_t st = dp_r_u64 (&r);
  n.present         = (int)(int64_t)dp_r_u64 (&r);
  n.had_lock        = (dp_r_u64 (&r) & 1u) ? 1 : 0;
  n.miss_run        = (uint32_t)dp_r_u64 (&r);
  const uint64_t sl = dp_r_u64 (&r);
  /* A state this loop does not reach: one the enum does not have, a state
     other than tracking on a loop whose owner does not acquire, or more of
     a seed left than a seed starts with. */
  if (st > (uint64_t)DP_RATESYNC_COASTING
      || (!l->acquires && st != (uint64_t)DP_RATESYNC_TRACKING)
      || sl > 2u * (uint64_t)l->m)
    return DP_ERR_INVALID;
  n.state      = (int)st;
  n.seed_left  = (size_t)sl;
  n.avgs       = (size_t)dp_r_u64 (&r);
  n.lock_count = (size_t)dp_r_u64 (&r);
  if (n.avgs < 1u) /* what configure_lock_raw() never leaves */
    return DP_ERR_INVALID;
  /* The settle test: its window sizes it by the rule its mutator runs, and
     the count is one that rule reaches. */
  const uint64_t s_on   = dp_r_u64 (&r);
  const uint64_t s_win  = dp_r_u64 (&r);
  const uint64_t s_run  = dp_r_u64 (&r);
  const int64_t  s_sign = (int64_t)dp_r_u64 (&r);
  const uint64_t s_up   = dp_r_u64 (&r);
  if (s_on > 1u || (!s_on && s_win)
      || dp_ratesync_loop_configure_settle (&n, (int)s_on, (size_t)s_win)
             != DP_OK
      || s_run > n.settle_need || s_sign < -1 || s_sign > 1 || s_up > 1u
      || (!s_on && (s_sign || s_up)))
    return DP_ERR_INVALID;
  n.settle_run  = (uint32_t)s_run;
  n.settle_sign = (int)s_sign;
  n.settled     = (int)s_up;
  dp_r_bytes (&r, n.ring, sizeof (n.ring));
  dp_r_bytes (&r, &n.prev_on, sizeof (n.prev_on));
  DP_R_CHILD (&r, dp_lockdet, &n.lock);
  rc = dp_loop_filter_set_state (&l->lf, (const char *)blob + r.off);
  if (rc != DP_OK)
    return rc;
  n.lf = l->lf;
  *l   = n;
  return DP_OK;
}

/* ------------------------------------------------------------------
 * RateSync — the cascade, plus the loop above
 * ------------------------------------------------------------------ */

int
dp_ratesync_m_ok (size_t m)
{
  return m >= 2u && m <= (size_t)DP_RATESYNC_MAX_M && (m & 1u) == 0u;
}

dp_ratesync_state_t *
dp_ratesync_create (double sps, int pulse, double beta, size_t span, size_t m,
                    size_t num_phases, double bn, double zeta, int ted)
{
  /* Written as !(x >= y) so a NaN parameter is rejected, not accepted. */
  if (!(beta >= 0.0) || !(beta <= 1.0) || span < 1 || !dp_ratesync_m_ok (m)
      || num_phases < 2u || (num_phases & (num_phases - 1u)) != 0u
      || !dp_loop_filter_params_ok (bn, zeta, 1.0)
      || (pulse != DP_RATESYNC_PULSE_IANDD && pulse != DP_RATESYNC_PULSE_RRC)
      || (ted != DP_RATESYNC_TED_GARDNER && ted != DP_RATESYNC_TED_DTTL
          && ted != DP_RATESYNC_TED_DTTL_INPHASE))
    return NULL;
  /* rate = m/sps must not exceed 1: the terminal stage is a decimator here,
     and asking it to interpolate would let one input emit several strobes,
     which the single-symbol step() contract cannot express. */
  if (!(sps >= (double)m))
    return NULL;

  dp_ratesync_state_t *s = calloc (1, sizeof (*s));
  if (!s)
    return NULL;

  s->pulse      = pulse;
  s->beta       = beta;
  s->span       = span;
  s->num_phases = num_phases;

  /* compensate = 1 unconditionally: on this path the CIC droop compensator
     folds into the terminal bank (six taps per arm, no extra stage, no extra
     pass) and is worth ~28 dB of EVM whenever the plan contains a CIC. There
     is no configuration under which paying for it is wrong. */
  s->mf = dp_RateConverter_create_matched ((double)m / sps, 1, pulse, beta,
                                           span, (double)m, num_phases);
  if (!s->mf)
    {
      free (s);
      return NULL;
    }
  /* One strobe per input (doppler#3289): the steered rate is held at
     dp_ratesync_rate_bound(m), the derivation there. The nominal rate is under
     it (measured: at most 0.71 of it, every even m, sps from m to 512 on a
     fine grid, doppler#3408), so only a transient meets it;
     dp_ratesync_loop_bind_cascade() asserts that. */
  s->mf->ctrl_rate_max = dp_ratesync_rate_bound (m);

  dp_ratesync_loop_init (&s->loop, sps, m, bn, zeta, ted);
  dp_ratesync_loop_bind_cascade (&s->loop, s->mf);

  /* What a seed needs to place an output on the input's timeline. */
  s->delay = dp_RateConverter_get_group_delay (s->mf);
  s->decim = s->loop.term_rate * sps / (double)m;
  /* The estimator, with a matched filter of its own. Built here and not by
     dp_ratesync_configure_acquisition() so the blob's size is the
     constructor's alone. Under four samples a symbol it cannot be built
     (NULL), and the object then has no built-in acquisition:
     dp_ratesync_configure_acquisition() refuses. */
  s->est = dp_timing_est_create_matched (sps, pulse, beta, span);
  return s;
}

void
dp_ratesync_destroy (dp_ratesync_state_t *state)
{
  if (!state)
    return;
  dp_RateConverter_destroy (state->mf);
  dp_timing_est_destroy (state->est);
  free (state);
}

void
dp_ratesync_reset (dp_ratesync_state_t *state)
{
  dp_RateConverter_reset (state->mf);
  dp_ratesync_loop_reset (&state->loop);
  dp_tlm_event_restart (state->loop.tlm.ctx, &state->loop.tlm.symbol);
  if (state->est)
    dp_timing_est_reset (state->est);
  state->in_count   = 0;
  state->term_in    = 0;
  state->acq_origin = 0;
  state->acq_run    = 0;
}

/* The seed, for the caller's call and the built-in acquisition's. */
int
dp_ratesync_loop_seed_eye (dp_ratesync_loop_t *l, double decim, double t_next,
                           double eye, double rate, int set_rate)
{
  if (!isfinite (eye) || !l->term || (set_rate && !(fabs (rate) < 0.5)))
    return DP_ERR_INVALID;
  /* One output period at the rate the loop will hold, in inputs. */
  const double integ = set_rate ? rate : l->lf.integ;
  const double per   = decim / (l->term_rate * (1.0 + integ));
  const double sym   = per * (double)l->m;
  const double d     = dp_fmod_pos (eye - t_next, sym);
  return dp_ratesync_loop_seed (l, d / per, rate, set_rate);
}

static int
rs_seed (dp_ratesync_state_t *s, double eye, double rate, int set_rate)
{
  /* t_next is read only once the arguments pass, as before: a loop with
     no cascade has no stage to read the lead from */
  if (!isfinite (eye) || !s->loop.term)
    return DP_ERR_INVALID;
  int rc = dp_ratesync_loop_seed_eye (
      &s->loop, s->decim, dp_ratesync_next_read (s), eye, rate, set_rate);
  if (rc == DP_OK)
    s->acq_run = 0;
  return rc;
}

int
dp_ratesync_seed (dp_ratesync_state_t *state, double eye, double rate)
{
  return rs_seed (state, eye, rate, 1);
}

int
dp_ratesync_acquire_block (dp_timing_est_state_t *est, size_t symbols,
                           double quality, int *run, uint64_t *origin,
                           uint64_t index, float _Complex x, double *eye)
{
  if (!*run)
    {
      dp_timing_est_reset (est);
      *origin = index; /* this input is the block's first */
      *run    = 1;
    }
  dp_timing_est_push (est, &x, 1);
  if (est->blk_n < (uint64_t)symbols * (uint64_t)DP_TIMING_EST_MATCHED_SPS)
    return 0;
  dp_timing_estimate_t e = dp_timing_est_finish (est);
  if (!(e.quality >= quality))
    return 0;
  *eye = (double)*origin + e.eye;
  return 1;
}

void
dp_ratesync_acquire_push (dp_ratesync_state_t *state, float _Complex x)
{
  double eye;
  if (dp_ratesync_acquire_block (
          state->est, state->acq_symbols, state->acq_quality, &state->acq_run,
          &state->acq_origin, state->in_count - 1u, x, &eye))
    (void)rs_seed (state, eye, 0.0, 0);
}

int
dp_ratesync_configure_acquisition (dp_ratesync_state_t *state, size_t symbols,
                                   double quality)
{
  if (symbols == 0)
    {
      state->acq_symbols = 0;
      state->acq_run     = 0;
      dp_ratesync_loop_set_acquisition (&state->loop, 0);
      return DP_OK;
    }
  if (!state->est || !(quality > 0.0) || !(quality < 1.0))
    return DP_ERR_INVALID;
  state->acq_symbols = symbols;
  state->acq_quality = quality;
  dp_ratesync_loop_set_acquisition (&state->loop, 1);
  return DP_OK;
}

int
dp_ratesync_get_presence (const dp_ratesync_state_t *state)
{
  return state->loop.present;
}

void
dp_ratesync_set_presence (dp_ratesync_state_t *state, int val)
{
  dp_ratesync_loop_set_presence (&state->loop, val);
}

int
dp_ratesync_get_valid (const dp_ratesync_state_t *state)
{
  return dp_ratesync_loop_valid (&state->loop);
}

int
dp_ratesync_get_lifecycle (const dp_ratesync_state_t *state)
{
  return state->loop.state;
}

size_t
dp_ratesync_steps_max_out (dp_ratesync_state_t *state)
{
  (void)state;
  return 0; /* sps >= m >= 2, so symbols <= inputs; the caller's length wins */
}

/* Inputs the cascade's stages ahead of the last take at a time. */
#define RS_BLOCK 1024u

/* How far a call of steps() has got. */
typedef struct
{
  size_t at;      /* inputs taken        */
  size_t emitted; /* and symbols written */
  /* The block of inputs the stages ahead of the last have had: up to x[end],
     and what they left of it. Each input's turn comes when the loop gets to
     it, so the block is no step of the loop's. `left` is NULL where there is
     no block and an input goes through the whole cascade by itself. */
  size_t                end;
  const float _Complex *left;
  size_t                n_left, taken; /* samples in it, and used so far */
  size_t                next;          /* the input that made the next   */
  size_t                decim;         /* inputs a sample                */
} ratesync_run_t;

/* The next block. The loop's control reaches the last stage alone, so the
   stages ahead of it need not wait for it. Inputs after the one that fills
   `out` are not taken, in the stages ahead either: a sample makes one symbol
   at most, and the block leaves one sample fewer than the room. */
static void
ratesync_ahead (dp_ratesync_state_t *s, const float _Complex *x, size_t x_len,
                size_t room, ratesync_run_t *run)
{
  const size_t D = run->decim, i = run->at;
  size_t       n = x_len - i < RS_BLOCK ? x_len - i : RS_BLOCK;
  if ((room - 1u) < n / D)
    n = (room - 1u) * D;
  run->left = NULL;
  run->end  = x_len;
  if (D < 2u || n < 2u * D || s->term_in != s->in_count / D)
    return;
  const float _Complex *left   = x + i;
  size_t                n_left = n;
  if (!dp__RateConverter_run_ahead (s->mf, &left, &n_left))
    return;
  run->left   = left;
  run->n_left = n_left;
  run->end    = i + n;
  run->taken  = 0;
  run->next   = i + (D - 1u - (size_t)(s->in_count % D));
}

/* The cascade on the inputs of a block up to the next one that left a sample,
   and on that one; the last stage's outputs, in ys. Between two of them the
   loop stands still, and only an acquisition looks at the input. The last
   input is the caller's to show it, after the outputs. */
JM_FORCEINLINE static size_t
ratesync_take (dp_ratesync_state_t *s, const float _Complex *x,
               ratesync_run_t *run, size_t *i, float _Complex *ys)
{
  const int    is_left = run->taken < run->n_left && run->next < run->end;
  const size_t stop    = is_left ? run->next : run->end - 1u;
  for (; JM_UNLIKELY (s->loop.state != DP_RATESYNC_TRACKING) && *i < stop;
       (*i)++)
    {
      s->in_count++;
      dp_ratesync_acquire_push (s, x[*i]);
    }
  s->in_count += stop - *i + 1u;
  *i = stop + 1u;
  if (!is_left)
    return 0;
  run->next += run->decim;
  s->term_in++;
  return dp__RateConverter_last_push (s->mf, run->left[run->taken++],
                                      s->loop.ctrl, ys, DP_RATESYNC_FOLD_MAX);
}

/* The cascade on one input. */
JM_FORCEINLINE static size_t
ratesync_take_one (dp_ratesync_state_t *s, float _Complex x,
                   float _Complex      *ys)
{
  int          n_pre = 0;
  const size_t n     = dp_RateConverter_execute_ctrl_push_tap (
      s->mf, x, s->loop.ctrl, ys, DP_RATESYNC_FOLD_MAX, NULL, &n_pre);
  s->in_count++;
  s->term_in += (uint64_t)n_pre;
  return n;
}

/* The inputs from x[run->at] on, until the block ends, `out` is full or the
   rows are; returns the rows. No probe in it and nothing that asks for one:
   with telemetry attached or not, the same machine code runs. */
JM_FORCEINLINE static size_t
ratesync_run (dp_ratesync_state_t *state, const float _Complex *x,
              size_t x_len, float _Complex *out, size_t max_out,
              ratesync_run_t *run, ratesync_rows_t *rows, dp_tlm_want_t *want,
              int ted)
{
  size_t i = run->at, n = run->emitted, r = 0;
  while (i < x_len && n < max_out)
    {
      if (i == run->end)
        {
          run->at = i;
          ratesync_ahead (state, x, x_len, max_out - n, run);
        }
      /* What follows is dp_ratesync_step_ted()'s, for both ways at one place:
         two copies of the loop's sums may round differently. */
      float _Complex ys[DP_RATESYNC_FOLD_MAX];
      const size_t k       = run->left ? ratesync_take (state, x, run, &i, ys)
                                       : ratesync_take_one (state, x[i++], ys);
      int          emitted = 0;
      for (size_t o = 0; o < k; o++)
        emitted |= dp_ratesync_loop_take_output (&state->loop, ys[o], &out[n],
                                                 ted);
      if (JM_UNLIKELY (state->loop.state != DP_RATESYNC_TRACKING))
        dp_ratesync_acquire_push (state, x[i - 1u]);
      if (!emitted)
        continue;
      n++;
      if (!dp_tlm_wanted (want, i - 1, state->loop.lock.locked != 0))
        continue;
      rows->at[r] = i - 1;
      dp_ratesync_loop_tlm_row (&state->loop, rows->v[r]);
      if (++r == want->rows)
        break;
    }
  run->at      = i;
  run->emitted = n;
  return r;
}

size_t
dp_ratesync_steps (dp_ratesync_state_t *state, const float _Complex *x,
                   size_t x_len, float _Complex *out, size_t max_out)
{
  ratesync_run_t run
      = { .decim = (size_t)dp__RateConverter_pre_decim (state->mf) };
  ratesync_rows_t rows;
  /* The whole block, though a full `out` ends the call early. */
  dp_tlm_event_take (state->loop.tlm.ctx, &state->loop.tlm.symbol, x_len);
  while (run.at < x_len && run.emitted < max_out)
    {
      size_t        r;
      dp_tlm_want_t want = dp_tlm_want (
          state->loop.tlm.ctx, &state->loop.tlm.symbol, run.at, x_len,
          &state->loop.tlm.id_locked, 1, state->loop.lock.locked != 0);
      /* A literal detector, so its branch folds away, as in
         dp_symsync_steps(). */
      const int ted = state->loop.ted;
      if (ted == DP_RATESYNC_TED_DTTL)
        r = ratesync_run (state, x, x_len, out, max_out, &run, &rows, &want,
                          DP_RATESYNC_TED_DTTL);
      else if (ted == DP_RATESYNC_TED_DTTL_INPHASE)
        r = ratesync_run (state, x, x_len, out, max_out, &run, &rows, &want,
                          DP_RATESYNC_TED_DTTL_INPHASE);
      else
        r = ratesync_run (state, x, x_len, out, max_out, &run, &rows, &want,
                          DP_RATESYNC_TED_GARDNER);
      ratesync_tlm (&state->loop, &rows, r);
      dp_tlm_left (state->loop.tlm.ctx, &state->loop.tlm.symbol, &want);
    }
  return run.emitted;
}

int
dp_ratesync_configure (dp_ratesync_state_t *state, double bn, double zeta)
{
  return dp_ratesync_loop_configure (&state->loop, bn, zeta);
}

double
dp_ratesync_get_bn (const dp_ratesync_state_t *state)
{
  return state->loop.bn;
}

double
dp_ratesync_get_settle_time (const dp_ratesync_state_t *state)
{
  double t = dp_ratesync_loop_settle_time (&state->loop);
  /* One attempt ahead of the loop: the estimator's lead-in on its own
     clock, the block, and the two symbols a seed keeps the loop open. */
  if (state->acq_symbols)
    t += (double)state->est->lead / DP_TIMING_EST_MATCHED_SPS
         + (double)state->acq_symbols + 2.0;
  return t;
}

int
dp_ratesync_set_bn (dp_ratesync_state_t *state, double val)
{
  return dp_ratesync_configure (state, val, state->loop.zeta);
}

double
dp_ratesync_get_timing_error (const dp_ratesync_state_t *state)
{
  return state->loop.last_error;
}

double
dp_ratesync_get_rate (const dp_ratesync_state_t *state)
{
  return state->loop.rate_est;
}

double
dp_ratesync_get_ctrl (const dp_ratesync_state_t *state)
{
  return state->loop.ctrl;
}

double
dp_ratesync_loop_lock_interval (const dp_ratesync_loop_t *l)
{
  return (l->ted == DP_RATESYNC_TED_DTTL_INPHASE ? 2.0 : 1.0)
         * (double)l->avgs;
}

double
dp_ratesync_get_lock_interval (const dp_ratesync_state_t *state)
{
  return dp_ratesync_loop_lock_interval (&state->loop) * state->loop.sps;
}

double
dp_ratesync_get_lock_stat (const dp_ratesync_state_t *state)
{
  return state->loop.lock_stat;
}

int
dp_ratesync_get_locked (const dp_ratesync_state_t *state)
{
  return state->loop.lock.locked;
}

int
dp_ratesync_get_clipped (const dp_ratesync_state_t *state)
{
  return dp_RateConverter_get_clipped (state->mf);
}

void
dp_ratesync_configure_lock_raw (dp_ratesync_state_t *state, size_t avgs,
                                double up_thresh, double down_thresh,
                                uint32_t n_up, uint32_t n_down)
{
  dp_ratesync_loop_configure_lock_raw (&state->loop, avgs, up_thresh,
                                       down_thresh, n_up, n_down);
}

int
dp_ratesync_set_telemetry (dp_ratesync_state_t *state, dp_tlm_t *tlm,
                           const char *prefix, uint32_t decim)
{
  return dp_ratesync_loop_set_telemetry (&state->loop, tlm, prefix, decim);
}

/* ── Serializable state — two children, no scalars of our own ───────────────
 *
 * Everything this object carries across inputs now lives in the timing loop,
 * so the blob is the envelope followed by the cascade's and the loop's
 * self-validating sub-blobs. Both children validate their own envelope, so a
 * mismatched cascade or loop is rejected rather than reinterpreted. */

/* The object's own fields, between the envelope and the children. */
#define DP_RATESYNC_OWN                                                       \
  (5 * sizeof (uint64_t) /* in_count, term_in, acq_origin, acq_symbols,       \
                            acq_run */                                        \
   + sizeof (double))    /* acq_quality */

size_t
dp_ratesync_state_bytes (const dp_ratesync_state_t *state)
{
  return sizeof (dp_state_hdr_t) + DP_RATESYNC_OWN
         + dp_RateConverter_state_bytes (state->mf)
         + dp_ratesync_loop_state_bytes (&state->loop)
         + (state->est ? dp_timing_est_state_bytes (state->est) : 0u);
}

void
dp_ratesync_get_state (const dp_ratesync_state_t *state, void *blob)
{
  const size_t total = dp_ratesync_state_bytes (state);
  dp_writer_t  w     = dp_writer_init (blob, total);
  dp_w_hdr (&w, DP_RATESYNC_STATE_MAGIC, DP_RATESYNC_STATE_VERSION, total);
  dp_w_u64 (&w, state->in_count);
  dp_w_u64 (&w, state->term_in);
  dp_w_u64 (&w, state->acq_origin);
  dp_w_u64 (&w, (uint64_t)state->acq_symbols);
  dp_w_u64 (&w, (uint64_t)(state->acq_run ? 1u : 0u));
  dp_w_f64 (&w, state->acq_quality);
  char *p = (char *)blob + w.off;
  dp_RateConverter_get_state (state->mf, p);
  p += dp_RateConverter_state_bytes (state->mf);
  dp_ratesync_loop_get_state (&state->loop, p);
  p += dp_ratesync_loop_state_bytes (&state->loop);
  if (state->est)
    dp_timing_est_get_state (state->est, p);
}

int
dp_ratesync_set_state (dp_ratesync_state_t *state, const void *blob)
{
  const size_t total = dp_ratesync_state_bytes (state);
  int          rc    = dp_state_validate (blob, total, DP_RATESYNC_STATE_MAGIC,
                                          DP_RATESYNC_STATE_VERSION);
  if (rc != DP_OK)
    return rc;

  dp_reader_t r             = dp_reader_init (blob, total);
  r.off                     = sizeof (dp_state_hdr_t);
  const uint64_t in_count   = dp_r_u64 (&r);
  const uint64_t term_in    = dp_r_u64 (&r);
  const uint64_t acq_origin = dp_r_u64 (&r);
  const uint64_t acq_syms   = dp_r_u64 (&r);
  const uint64_t acq_run    = dp_r_u64 (&r);
  const double   acq_q      = dp_r_f64 (&r);
  /* dp_ratesync_configure_acquisition()'s own domain, and counts a stream
     reaches: the terminal stage is never handed more than the object took,
     and an acquisition starts at an input already taken. */
  if (acq_run > 1u || term_in > in_count || acq_origin > in_count
      || (acq_syms && (!state->est || !(acq_q > 0.0) || !(acq_q < 1.0)))
      || (acq_run && !acq_syms))
    return DP_ERR_INVALID;

  /* The loop validates its state against whether its owner acquires, so
     that is set first and put back on a refusal. */
  const int was = state->loop.acquires;
  /* Three children, each of which commits as it accepts. What the first
     two held is kept until the last has accepted, so a refusal anywhere
     puts them back and the object is unchanged. */
  const size_t rc_n = dp_RateConverter_state_bytes (state->mf);
  const size_t lp_n = dp_ratesync_loop_state_bytes (&state->loop);
  char        *held = dp_xmallocn (rc_n + lp_n, 1);
  dp_RateConverter_get_state (state->mf, held);
  dp_ratesync_loop_get_state (&state->loop, held + rc_n);

  state->loop.acquires = acq_syms ? 1 : 0;
  const char *p        = (const char *)blob + r.off;
  rc                   = dp_RateConverter_set_state (state->mf, p);
  if (rc == DP_OK)
    rc = dp_ratesync_loop_set_state (&state->loop, p + rc_n);
  if (rc == DP_OK && state->est)
    rc = dp_timing_est_set_state (state->est, p + rc_n + lp_n);
  if (rc != DP_OK)
    {
      state->loop.acquires = was;
      (void)dp_RateConverter_set_state (state->mf, held);
      (void)dp_ratesync_loop_set_state (&state->loop, held + rc_n);
      free (held);
      return rc;
    }
  free (held);
  state->in_count    = in_count;
  state->term_in     = term_in;
  state->acq_origin  = acq_origin;
  state->acq_symbols = (size_t)acq_syms;
  state->acq_run     = (int)acq_run;
  state->acq_quality = acq_q;
  dp_tlm_event_restart (state->loop.tlm.ctx, &state->loop.tlm.symbol);
  return DP_OK;
}
