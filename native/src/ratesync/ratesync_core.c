/*
 * ratesync_core.c — symbol-timing recovery closed around a matched-filter
 * rate cascade.
 *
 * The object owns one `RateConverter` whose terminal stage carries the pulse;
 * everything here is lifecycle, configuration and serialization. The per-input
 * work is the force-inlined ratesync_step_ted() in the header, and the design
 * arguments (why the TED normaliser is the energy SUM, why the loop stays open
 * until the cascade is primed, why the T/2 parity does not matter) live there
 * too.
 */
#include "doppler/ratesync/ratesync_core.h"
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
 * budget, RATESYNC_LOCK_BUDGET (the library's convention: an absolute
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

void
dp_ratesync_loop_init (ratesync_loop_t *l, double sps, size_t m, double bn,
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
  l->ted_scale = 1.0;
  l->acquires  = 0;
  /* Loop update period is one symbol: the TED fires once per on-time strobe,
     and bn is normalised to the symbol rate. */
  dp_loop_filter_init (&l->lf, bn, zeta, 1.0);
  l->avgs = RATESYNC_LOCK_DEFAULT_AVGS;
  dp_lockdet_init (&l->lock, RATESYNC_LOCK_DEFAULT_THRESH,
                   RATESYNC_LOCK_DEFAULT_THRESH, RATESYNC_LOCK_DEFAULT_N_UP,
                   RATESYNC_LOCK_DEFAULT_N_DOWN);
  l->tlm.ctx        = NULL;
  l->tlm.filter_ctx = NULL;
  dp_ratesync_loop_reset (l);
}

double
dp_ratesync_loop_settle_time (const ratesync_loop_t *l)
{
  return dp_loop_filter_settle_time (l->bn, l->zeta,
                                     DP_LOOP_FILTER_SETTLE_EPS);
}

void
dp_ratesync_loop_set_cascade (ratesync_loop_t *l, double term_rate,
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
dp_ratesync_loop_bind_cascade (ratesync_loop_t                *l,
                               const dp_RateConverter_state_t *rc)
{
  size_t                ntaps     = 0;
  double                term_rate = 0.0;
  const resamp_state_t *term      = NULL;
  int                   last      = rc->n_stages - 1;
  if (last >= 0 && rc->stage_types[last] == RC_STAGE_RESAMP)
    {
      term      = (const resamp_state_t *)rc->stage_ptrs[last];
      ntaps     = dp_resamp_get_num_taps (term);
      term_rate = dp_resamp_get_rate (term);
    }
  /* The steered-rate bound's premise (doppler#3408): the nominal terminal
     rate is under the converter's bound, so only a loop transient meets the
     clamp. RateSync and MpskReceiver set the bound (ratesync_rate_bound)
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
  if (rc->pulse != RC_PULSE_NONE)
    {
      double k = dp_symsync_ted_slope (l->ted, rc->pulse, rc->beta, rc->span);
      if (k > 0.0)
        l->ted_scale = 1.0 / k;
    }

  /* AFTER set_cascade, which clears it: keep the stage itself for the `mu`
     probe. The loop steers this accumulator, so its phase is the loop's own
     output, but the cascade does not report it any other way. */
  l->term = term;
}

void
dp_ratesync_loop_reset (ratesync_loop_t *l)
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
  l->dec_prev   = -1;
  l->dec_trans  = 0;
  l->dec_n      = 0;
  dp_lockdet_reset (&l->lock);
  l->state     = l->acquires ? RATESYNC_ACQUIRING : RATESYNC_TRACKING;
  l->present   = 0;
  l->had_lock  = 0;
  l->miss_run  = 0;
  l->seed_left = 0;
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
loop_leave (ratesync_loop_t *l, int state)
{
  l->state      = state;
  l->had_lock   = 0;
  l->miss_run   = 0;
  l->seed_left  = 0;
  l->lock_sum   = 0.0;
  l->lock_count = 0;
  l->dec_prev   = -1;
  l->dec_trans  = 0;
  l->dec_n      = 0;
  l->last_error = 0.0;
  dp_lockdet_reset (&l->lock);
  if (state == RATESYNC_ACQUIRING)
    {
      dp_loop_filter_reset (&l->lf);
      l->rate_est = l->sps;
    }
  l->ctrl = l->lf.integ * l->term_rate;
}

void
dp_ratesync_loop_set_acquisition (ratesync_loop_t *l, int on)
{
  l->acquires = on ? 1 : 0;
  if (!on)
    {
      l->state     = RATESYNC_TRACKING;
      l->seed_left = 0;
    }
  else if (l->state == RATESYNC_TRACKING && !l->lock.locked)
    loop_leave (l, RATESYNC_ACQUIRING);
}

void
dp_ratesync_loop_set_presence (ratesync_loop_t *l, int present)
{
  l->present = present;
  if (!l->present && l->state == RATESYNC_COASTING)
    loop_leave (l, RATESYNC_ACQUIRING);
}

void
dp_ratesync_loop_decide (ratesync_loop_t *l, int was, int now, int frozen)
{
  /* A frozen look neither declares nor drops (D9 section 12 row 4), so it
     leaves the miss run and the loop alone, whatever the lock says. */
  if (frozen)
    return;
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
      loop_leave (l, l->present ? RATESYNC_COASTING : RATESYNC_ACQUIRING);
      return;
    }
  /* Not declared yet. The lock detector counts misses only once it has
     declared, so the run of decisions that were not hits is kept here. */
  if (l->lock_stat > l->lock.up_thresh)
    l->miss_run = 0;
  else if (++l->miss_run >= l->lock.n_down)
    loop_leave (l, RATESYNC_ACQUIRING);
}

int
dp_ratesync_loop_seed (ratesync_loop_t *l, double ahead, double rate,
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
  l->state       = RATESYNC_TRACKING;
  l->had_lock    = 0;
  l->miss_run    = 0;
  l->lock_sum    = 0.0;
  l->lock_count  = 0;
  l->dec_prev    = -1;
  l->dec_trans   = 0;
  l->dec_n       = 0;
  l->last_error  = 0.0;
  dp_lockdet_reset (&l->lock);
  return DP_OK;
}

int
dp_ratesync_loop_configure (ratesync_loop_t *l, double bn, double zeta)
{
  /* The loop filter's own domain (it also refuses an infinite bn or zeta,
     which the private check here let through; doppler#2103), refused with
     a status so a caller -- and the Python setter -- can tell (#2646). */
  if (!dp_loop_filter_params_ok (bn, zeta, 1.0))
    return DP_ERR_INVALID;
  l->bn   = bn;
  l->zeta = zeta;
  /* dp_loop_filter_init does not touch integ, so a retune preserves the lock.
   */
  dp_loop_filter_init (&l->lf, bn, zeta, 1.0);
  return DP_OK;
}

void
dp_ratesync_loop_configure_lock_raw (ratesync_loop_t *l, size_t avgs,
                                     double up_thresh, double down_thresh,
                                     uint32_t n_up, uint32_t n_down)
{
  l->avgs = avgs < 1u ? 1u : avgs;
  /* init() switches the hold off; the threshold is a setting of its own
     (dp_ratesync_configure_hold), so a re-geometry keeps it. */
  const uint32_t hold_k = (uint32_t)l->lock.hold_k;
  dp_lockdet_init (&l->lock, up_thresh, down_thresh, n_up, n_down);
  dp_lockdet_configure_hold (&l->lock, hold_k);
  /* Drop the in-flight block, its window and the decision: the next call
     must be made from looks gathered entirely under the new geometry. */
  l->lock_sum   = 0.0;
  l->lock_count = 0;
  l->lock_stat  = 0.0;
  l->dec_prev   = -1;
  l->dec_trans  = 0;
  l->dec_n      = 0;
  dp_lockdet_reset (&l->lock);
}

int
dp_ratesync_loop_lock_step (ratesync_loop_t *l, int *frozen)
{
  /* The window is full when it holds exactly one block of decisions: then
     its transitions are the block's count, one symbol behind the metric. A
     window that is not full (the owner never noted, or noted too few or too
     many) has no count, so the look takes the plain step (D9 §12 row 4: the
     hold reads "unknown" as not freezing). With the hold off, step_held is
     the plain step, so the close is one path whatever the mode. */
  const int full = (l->dec_n == l->avgs);
  /* The same test dp_lockdet_step_held() makes, asked once here so the
     caller learns it: a frozen look is not a miss, and decide() must know. */
  const int hold
      = full && l->lock.hold_k && (uint64_t)l->dec_trans < l->lock.hold_k;
  const int now = full ? dp_lockdet_step_held (&l->lock, l->lock_stat,
                                               (uint32_t)l->dec_trans)
                       : dp_lockdet_step (&l->lock, l->lock_stat);
  if (frozen)
    *frozen = hold;
  l->lock_sum   = 0.0;
  l->lock_count = 0;
  l->dec_prev   = -1;
  l->dec_trans  = 0;
  l->dec_n      = 0;
  return now;
}

int
dp_ratesync_loop_note_decision (ratesync_loop_t *l, int d)
{
  /* A value that is not a decision is refused. Folding it into 1 would make
     two different calls leave one state, and the gate that asks whether the
     value travels could not tell them apart. */
  if (d != 0 && d != 1)
    return DP_ERR_INVALID;
  /* A transition is between two decisions of the same window; the first
     decision of a window has no predecessor in it. */
  if (l->dec_prev >= 0 && d != l->dec_prev)
    l->dec_trans++;
  l->dec_prev = d;
  l->dec_n++;
  return DP_OK;
}

void
dp_ratesync_loop_configure_hold (ratesync_loop_t *l, uint32_t hold_k)
{
  dp_lockdet_configure_hold (&l->lock, hold_k);
}

void
dp_ratesync_loop_tlm_flush (const ratesync_loop_t *l)
{
  dp_tlm_emit (l->tlm.ctx, l->tlm.id_e, l->last_error);
  dp_tlm_emit (l->tlm.ctx, l->tlm.id_ctrl, l->ctrl);
  dp_tlm_emit (l->tlm.ctx, l->tlm.id_rate, l->rate_est);
  dp_tlm_emit (l->tlm.ctx, l->tlm.id_lock, l->lock_stat);
  dp_tlm_emit (l->tlm.ctx, l->tlm.id_locked, (double)l->lock.locked);
  /* The sampling phase this steering produced. 0 when the geometry was bound
     by hand and there is no stage to read (see ratesync_loop_t::term). */
  dp_tlm_emit (l->tlm.ctx, l->tlm.id_mu,
               l->term ? dp_resamp_get_ctrl_acc (l->term) : 0.0);
  if (l->tlm.filter_ctx) /* dp_ratesync_loop_set_filter_telemetry() */
    {
      dp_tlm_emit (l->tlm.filter_ctx, l->tlm.id_prop,
                   l->lf.kp * l->last_error);
      dp_tlm_emit (l->tlm.filter_ctx, l->tlm.id_integ, l->lf.integ);
    }
}

int
dp_ratesync_loop_set_filter_telemetry (ratesync_loop_t *l, dp_tlm_t *tlm,
                                       const char *prefix, uint32_t decim)
{
  l->tlm.filter_ctx = NULL;
  if (!tlm)
    return DP_OK;
  const char *p = prefix ? prefix : "sync";
  char        prop[DP_TLM_NAME_MAX], integ[DP_TLM_NAME_MAX];
  if (dp_tlm_name_join (prop, p, "prop") != DP_OK
      || dp_tlm_name_join (integ, p, "integ") != DP_OK)
    return DP_ERR_INVALID;
  const int id_prop  = dp_tlm_probe (tlm, prop, decim);
  const int id_integ = dp_tlm_probe (tlm, integ, decim);
  if (id_prop < 0 || id_integ < 0)
    return DP_ERR_INVALID;
  l->tlm.id_prop    = id_prop;
  l->tlm.id_integ   = id_integ;
  l->tlm.filter_ctx = tlm; /* set last: the emit site gates on it */
  return DP_OK;
}

int
dp_ratesync_loop_set_telemetry (ratesync_loop_t *l, dp_tlm_t *tlm,
                                const char *prefix, uint32_t decim)
{
  if (!tlm) /* detach: probe sites revert to the single-branch cost */
    {
      l->tlm.ctx = NULL;
      return DP_OK;
    }
  const char              *p = prefix ? prefix : "sync";
  static const char *const sfx[6]
      = { "e", "ctrl", "rate", "lock", "locked", "mu" };
  char name[6][DP_TLM_NAME_MAX];
  for (size_t i = 0; i < 6; i++) /* all names before any registration */
    if (dp_tlm_name_join (name[i], p, sfx[i]) != DP_OK)
      return DP_ERR_INVALID; /* overlong prefix: nothing registered */
  int id_e      = dp_tlm_probe (tlm, name[0], decim);
  int id_ctrl   = dp_tlm_probe (tlm, name[1], decim);
  int id_rate   = dp_tlm_probe (tlm, name[2], decim);
  int id_lock   = dp_tlm_probe (tlm, name[3], decim);
  int id_locked = dp_tlm_probe (tlm, name[4], decim);
  int id_mu     = dp_tlm_probe (tlm, name[5], decim);
  if (id_e < 0 || id_ctrl < 0 || id_rate < 0 || id_lock < 0 || id_locked < 0
      || id_mu < 0)
    return DP_ERR_INVALID; /* table full: attach fails whole */
  l->tlm.id_e      = id_e;
  l->tlm.id_ctrl   = id_ctrl;
  l->tlm.id_rate   = id_rate;
  l->tlm.id_lock   = id_lock;
  l->tlm.id_locked = id_locked;
  l->tlm.id_mu     = id_mu;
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
  9 /* have_prev, prime_left, out_count, ring_n, state, present, had_lock,    \
       miss_run, seed_left */

size_t
dp_ratesync_loop_state_bytes (const ratesync_loop_t *l)
{
  return sizeof (dp_state_hdr_t) + DP_RS_DOUBLES * sizeof (double)
         + DP_RS_U64S * sizeof (uint64_t) + sizeof (uint64_t) /* lock_count */
         + (RATESYNC_MAX_M / 2 + 1 + 1)
               * sizeof (float _Complex) /* ring+prev */
         + sizeof (uint32_t) * 2         /* lockdet cnt, locked */
         + 4 * sizeof (uint64_t)         /* window: dec_prev, dec_trans,
                                            dec_n; the hold threshold */
         + dp_loop_filter_state_bytes (&l->lf);
}

void
dp_ratesync_loop_get_state (const ratesync_loop_t *l, void *blob)
{
  const size_t total = dp_ratesync_loop_state_bytes (l);
  dp_writer_t  w     = dp_writer_init (blob, total);
  dp_w_hdr (&w, RATESYNC_LOOP_STATE_MAGIC, RATESYNC_LOOP_STATE_VERSION, total);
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
  dp_w_u64 (&w, (uint64_t)l->lock_count);
  dp_w_bytes (&w, l->ring, sizeof (l->ring));
  dp_w_bytes (&w, &l->prev_on, sizeof (l->prev_on));
  dp_w_u32 (&w, l->lock.cnt);
  dp_w_u32 (&w, (uint32_t)l->lock.locked);
  dp_w_u64 (&w, (uint64_t)(int64_t)l->dec_prev);
  dp_w_u64 (&w, (uint64_t)l->dec_trans);
  dp_w_u64 (&w, (uint64_t)l->dec_n);
  dp_w_u64 (&w, (uint64_t)l->lock.hold_k);
  dp_loop_filter_get_state (&l->lf, (char *)blob + w.off);
}

int
dp_ratesync_loop_set_state (ratesync_loop_t *l, const void *blob)
{
  const size_t total = dp_ratesync_loop_state_bytes (l);
  int          rc = dp_state_validate (blob, total, RATESYNC_LOOP_STATE_MAGIC,
                                       RATESYNC_LOOP_STATE_VERSION);
  if (rc != DP_OK)
    return rc;

  /* DECODE the loop's own fields into a copy, restore the CHILD, then
     COMMIT: the fields are written only once the loop filter has accepted
     its sub-blob, so a refusal changes nothing (doppler#2104). They used to
     be written first, and a refused child left them holding the blob's
     values. The copy keeps every field the blob does not carry (the
     configuration), and the loop filter's own slot is restored in place. */
  ratesync_loop_t n = *l;
  dp_reader_t     r = dp_reader_init (blob, total);
  r.off             = sizeof (dp_state_hdr_t);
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
  if (st > (uint64_t)RATESYNC_COASTING
      || (!l->acquires && st != (uint64_t)RATESYNC_TRACKING)
      || sl > 2u * (uint64_t)l->m)
    return DP_ERR_INVALID;
  n.state      = (int)st;
  n.seed_left  = (size_t)sl;
  n.lock_count = (size_t)dp_r_u64 (&r);
  dp_r_bytes (&r, n.ring, sizeof (n.ring));
  dp_r_bytes (&r, &n.prev_on, sizeof (n.prev_on));
  n.lock.cnt           = dp_r_u32 (&r);
  n.lock.locked        = (int)dp_r_u32 (&r);
  const int64_t  dprev = (int64_t)dp_r_u64 (&r);
  const uint64_t dtr   = dp_r_u64 (&r);
  const uint64_t dn    = dp_r_u64 (&r);
  n.lock.hold_k        = dp_r_u64 (&r);
  /* The window is empty (no sign, no transitions) or holds decisions (a
     sign, and at most dn - 1 transitions among them). A blob that says
     otherwise is refused before the child is touched. */
  if (dn == 0 ? (dprev != -1 || dtr != 0)
              : (dprev < 0 || dprev > 1 || dtr > dn - 1u))
    return DP_ERR_INVALID;
  if (!dp_lockdet_state_ok (&n.lock))
    return DP_ERR_INVALID;
  n.dec_prev  = (int)dprev;
  n.dec_trans = (size_t)dtr;
  n.dec_n     = (size_t)dn;
  rc          = dp_loop_filter_set_state (&l->lf, (const char *)blob + r.off);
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
  return m >= 2u && m <= (size_t)RATESYNC_MAX_M && (m & 1u) == 0u;
}

dp_ratesync_state_t *
dp_ratesync_create (double sps, int pulse, double beta, size_t span, size_t m,
                    size_t num_phases, double bn, double zeta, int ted)
{
  /* Written as !(x >= y) so a NaN parameter is rejected, not accepted. */
  if (!(beta >= 0.0) || !(beta <= 1.0) || span < 1 || !dp_ratesync_m_ok (m)
      || num_phases < 2u || (num_phases & (num_phases - 1u)) != 0u
      || !dp_loop_filter_params_ok (bn, zeta, 1.0)
      || (pulse != RATESYNC_PULSE_IANDD && pulse != RATESYNC_PULSE_RRC)
      || (ted != RATESYNC_TED_GARDNER && ted != RATESYNC_TED_DTTL))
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
     ratesync_rate_bound(m), the derivation there. The nominal rate is under
     it (measured: at most 0.71 of it, every even m, sps from m to 512 on a
     fine grid, doppler#3408), so only a transient meets it;
     dp_ratesync_loop_bind_cascade() asserts that. */
  s->mf->ctrl_rate_max = ratesync_rate_bound (m);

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
  if (state->est)
    dp_timing_est_reset (state->est);
  state->in_count   = 0;
  state->term_in    = 0;
  state->acq_origin = 0;
  state->acq_run    = 0;
}

/* The seed, for the caller's call and the built-in acquisition's. */
int
dp_ratesync_loop_seed_eye (ratesync_loop_t *l, double decim, double t_next,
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
  if (est->blk_n < (uint64_t)symbols * (uint64_t)TIMING_EST_MATCHED_SPS)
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

size_t
dp_ratesync_steps (dp_ratesync_state_t *state, const float _Complex *x,
                   size_t x_len, float _Complex *out, size_t max_out)
{
  size_t n = 0;
  /* Specialise on the configured detector so the branch folds away, exactly
     as dp_symsync_steps does. */
  if (state->loop.ted == RATESYNC_TED_DTTL)
    {
      for (size_t i = 0; i < x_len && n < max_out; i++)
        if (ratesync_step_ted (state, x[i], &out[n], RATESYNC_TED_DTTL))
          {
            n++;
            if (state->loop.tlm.ctx)
              dp_ratesync_loop_tlm_flush (&state->loop);
          }
    }
  else
    {
      for (size_t i = 0; i < x_len && n < max_out; i++)
        if (ratesync_step_ted (state, x[i], &out[n], RATESYNC_TED_GARDNER))
          {
            n++;
            if (state->loop.tlm.ctx)
              dp_ratesync_loop_tlm_flush (&state->loop);
          }
    }
  return n;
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
    t += (double)state->est->lead / TIMING_EST_MATCHED_SPS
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
dp_ratesync_note_decision (dp_ratesync_state_t *state, int d)
{
  return dp_ratesync_loop_note_decision (&state->loop, d);
}

void
dp_ratesync_configure_hold (dp_ratesync_state_t *state, uint32_t hold_k)
{
  dp_ratesync_loop_configure_hold (&state->loop, hold_k);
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
  dp_w_hdr (&w, RATESYNC_STATE_MAGIC, RATESYNC_STATE_VERSION, total);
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
  int          rc    = dp_state_validate (blob, total, RATESYNC_STATE_MAGIC,
                                          RATESYNC_STATE_VERSION);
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
  return DP_OK;
}
