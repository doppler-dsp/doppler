#include "doppler/symsync/symsync_core.h"
#include "doppler/detection/detection_core.h"

#include "doppler/wfm/wfm_dsp.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Timing-lock statistic and sizing.
 *
 * History: two earlier designs (an EMA'd eye-concentration ratio, then
 * that ratio's EMA fed through a 1/(1+x) reciprocal) were built and
 * calibrated this same session and both looked wrong under Monte Carlo --
 * but the miscalibration turned out to be in the *test harness* (a
 * signal-generator truncation artifact that silenced the last ~30
 * symbols of every "clean" trial), not the statistics themselves. Once
 * that bug was found, a doppler user supplied the design actually
 * shipped here -- a formula they already use operationally -- which is
 * algebraically the same eye-concentration family (see below) but
 * block-averaged and sized from a closed-form (pfa, pd) derivation
 * instead of Monte-Carlo-tuned constants.
 *
 * lock_signal = 2*(|on-time|^2 - |mid|^2) / (|on-time|^2 + |mid|^2)
 *
 * -- a Gardner-style eye-opening ratio: at correct timing the on-time
 * sample sits at the eye's peak and the mid-symbol (transition-gate)
 * sample sits closer to a zero crossing, so lock_signal is positive and
 * grows with rolloff/Es-N0; under noise or wrong timing it hovers near
 * zero (confirmed against the real object for both raised-cosine and
 * rectangular pulses -- no sign flip once the test harness bug was
 * fixed, unlike what an earlier, buggy measurement this session
 * suggested).
 *
 * Sizing (dp_symsync_configure_lock): a per-look mean is estimated from the
 * pulse rolloff and the minimum operating Es/N0,
 *
 *   mean = (0.6*rolloff+0.26)*(1 - exp(-0.275*10^(esno_min_db/10)))
 *
 * and the classic Gaussian test-statistic sizing gives the non-coherent
 * block size (avgs) and declare threshold. **That sizing is not this
 * file's** -- it is dp_det_dwell_gauss() / dp_det_threshold_gauss(), shared
 * with dll's code lock and the MPSK receiver's carrier lock:
 *
 *   avgs      = var*((Q^-1(pfa)-Q^-1(pd))/mean)^2
 *   threshold = Q^-1(pfa)*mean/(Q^-1(pfa)-Q^-1(pd))
 *
 * Only `mean` above is symsync's, because only symsync knows what its
 * lock statistic reads on a pulse of this rolloff at this Es/N0.
 *
 * The source formulas were supplied by a doppler user and written here
 * literally, in an erfcinv-direct convention with a leading 2.0:
 *
 *   avgs = 2*var*((erfcinv(2*pfa)-erfcinv(2*pd))/mean)^2
 *
 * That 2.0 was documented here for a long time as a "derivation-specific
 * factor" that must not be folded into the variance, and it is simpler
 * than that: since Q^-1(p) = sqrt(2)*erfcinv(2p), the sqrt(2) cancels in
 * the threshold and its square -- the 2 -- absorbs into the dwell. The
 * two forms are the SAME formula, and what the user supplied is the
 * textbook Gaussian sizing. Verified to 1e-12 before the move and pinned
 * by test_detection_core.c; the derived values here are unchanged, which
 * test_symsync_core.c pins at avgs=133 / threshold=0.311.
 *
 * One correction still stands from before: the source formula's avgs used
 * a bare "8" in var's place, an uncalibrated placeholder rather than a
 * derived constant -- see SYMSYNC_LOCK_STAT_VARIANCE below.
 *
 * threshold is scale-independent (var cancels out of the ratio), so it
 * was unaffected by that correction; only avgs -- and the resulting
 * declare latency -- changed.
 *
 * Empirically validated against the real object at the defaults below
 * (rolloff=0.35, esno_min=10dB, pfa=1e-3, pd=0.9 -> avgs=133,
 * threshold=0.311):
 *   - Pfa: 429 exceedances over 500,000 independent noise-only
 *     avgs-blocks (8.58e-4, right at the nominal pfa=1e-3 target with
 *     safe margin).
 *   - Pd: 2000/2000 exceedances over 2,000 independent RC-shaped-BPSK
 *     avgs-blocks at exactly the esno_min=10dB design point (nominal
 *     pd=0.9, met with large margin).
 * Both land correctly sized rather than accidentally oversized: see
 * SYMSYNC_LOCK_STAT_VARIANCE's comment for the factor-of-2 derivation
 * and the empirical elimination of a naive-but-wrong alternative.
 *
 * No down_thresh is implied by the source formula, so up = down =
 * threshold (no level hysteresis by default -- splitting them needs an
 * SNR-dependent detection probability the derivation doesn't supply). The
 * verify counts are derived from the same (pfa, pd) the threshold is sized
 * at and one per-decision false-transition budget, DP_SYMSYNC_LOCK_BUDGET =
 * 1e-6, the library's convention for a detector's own default (the Dll's
 * declare budget at its default pfa, the async receiver's code-lock drop):
 * n_up = dp_det_verify_count(pfa, budget), n_down =
 * dp_det_verify_count(1 - pd, budget); 2 and 6 at the defaults. The raw
 * escape hatch, dp_symsync_configure_lock_raw, exposes every knob for a
 * caller that sizes its own.
 *
 * SYMSYNC_LOCK_STAT_VARIANCE: the real per-look variance of
 * lock_signal under noise-only input, measured directly (5,000,000
 * samples, mean ~0 confirming the symmetry argument above, variance
 * ~1.343) rather than assumed. It is passed to dp_det_dwell_gauss() as
 * exactly that -- a variance, in its own units, with no correction
 * factor riding on it.
 *
 * That is the resolution of a real earlier confusion, worth keeping
 * because the empirical evidence for it is still valid and still cited
 * above. Under the old erfcinv-direct form the measured variance alone
 * (scale=1.343, no factor of 2) overshot the pfa target by ~13x
 * (empirical 1.31e-2 against a nominal 1e-3) when tried against
 * native/validation/symsync_lock.c -- undersized avgs, not enough
 * averaging to suppress noise variance at that threshold -- while
 * 2*1.343 landed on target. The conclusion drawn at the time was that
 * the 2 was a mysterious derivation-specific factor that had to be kept
 * textually separate from the variance so the two could not be
 * collapsed into one opaque number.
 *
 * The measurement was right and the diagnosis was wrong: the missing 2
 * was the erfcinv-vs-Q^-1 convention, nothing more. In Q^-1 form the
 * bare measured variance is correct and the factor is simply absent, so
 * there is no longer a units mismatch to guard against -- which is why
 * this constant is now passed straight through. */
#define SYMSYNC_LOCK_STAT_VARIANCE 1.343
#define SYMSYNC_LOCK_DEFAULT_ROLLOFF 0.35
#define SYMSYNC_LOCK_DEFAULT_ESNO_MIN_DB 10.0
#define SYMSYNC_LOCK_DEFAULT_PFA 1e-3
#define SYMSYNC_LOCK_DEFAULT_PD 0.9

/* Nominal NCO increment: the accumulator advances by 1/sps of full scale per
 * input sample, wrapping once per symbol.  The on-time strobe is the wrap and
 * the mid-symbol strobe is the half-scale crossing, giving the Gardner
 * detector its two interpolants per symbol from one accumulator. */
static uint32_t
nominal_inc (size_t sps)
{
  double s = (double)(sps ? sps : 1);
  return (uint32_t)(4294967296.0 / s);
}

static void
seed (dp_symsync_state_t *s)
{
  s->timing.phase     = 0;
  s->timing.phase_inc = s->base_inc;
  s->have_ontime      = 0;
  s->prev_ontime      = 0.0f;
  s->mid              = 0.0f;
  s->last_error       = 0.0;
  s->rate_est         = (double)s->sps;
  s->pwr_avg          = 1.0;
  s->lock_sum         = 0.0;
  s->lock_count       = 0;
  s->lock_stat        = 0.0;
  dp_lockdet_reset (&s->lock); /* drop the lock; keep the configured rule */
  dp_farrow_reset (&s->farrow);
}

/* The matched pair's composite pulse, peak-normalised: what the receiver
   actually sees for one symbol. rrc*rrc is a raised cosine and rect*rect is a
   triangle, both closed form, so this costs no table and no convolution. */
static double
symsync_composite (int pulse, double t, double beta)
{
  if (pulse == DP_SYMSYNC_PULSE_IANDD)
    return fabs (t) < 1.0 ? 1.0 - fabs (t) : 0.0;
  return dp_wfm_rc_h (t, beta);
}

/* Mean detector output at timing offset `tau`, for i.i.d. symbols of unit
   amplitude. See the header for the two derivations. */
static double
symsync_s_curve (int ted, int pulse, double beta, size_t span, double tau)
{
  if (ted == DP_SYMSYNC_TED_DTTL)
    return symsync_composite (pulse, tau - 0.5, beta)
           - symsync_composite (pulse, tau + 0.5, beta);

  double s     = 0.0;
  long   k_max = (long)span + 2;
  for (long k = -k_max; k <= k_max; k++)
    s += symsync_composite (pulse, tau - 0.5 - (double)k, beta)
         * (symsync_composite (pulse, tau - (double)k, beta)
            - symsync_composite (pulse, tau - 1.0 - (double)k, beta));
  return s;
}

double
dp_symsync_ted_slope (int ted, int pulse, double beta, size_t span)
{
  /* Symmetric difference about the lock point. The step is small enough to
     be the linear region of every pulse here and large enough that the
     closed forms' own rounding does not show. */
  const double d = 1e-4;
  double       s = (symsync_s_curve (ted, pulse, beta, span, d)
                    - symsync_s_curve (ted, pulse, beta, span, -d))
                   / (2.0 * d);
  return fabs (s);
}

void
dp_symsync_init (dp_symsync_state_t *s, size_t sps, double bn, double zeta,
                 int order, int ted)
{
  /* Zero first so an in-place (stack-embedded) init byte-matches the
   * calloc + init done by dp_symsync_create: seed() sets only the timing NCO's
   * phase/phase_inc, leaving the NCO's norm_freq/nmax to this memset. */
  memset (s, 0, sizeof (*s));
  s->sps      = sps ? sps : 1;
  s->bn       = bn;
  s->zeta     = zeta;
  s->base_inc = nominal_inc (s->sps);
  s->ted      = ted;
  dp_farrow_init (&s->farrow, order);
  dp_loop_filter_init (&s->lf, bn, zeta, 1.0); /* one update per symbol */
  (void)dp_symsync_configure_lock (
      s, SYMSYNC_LOCK_DEFAULT_ROLLOFF, SYMSYNC_LOCK_DEFAULT_ESNO_MIN_DB,
      SYMSYNC_LOCK_DEFAULT_PFA, SYMSYNC_LOCK_DEFAULT_PD);
  seed (s);
}

dp_symsync_state_t *
dp_symsync_create (size_t sps, double bn, double zeta, int order, int ted)
{
  /* The loop filter's own domain, refused before allocating: a NaN or an
     overflowing bandwidth gave gains that never recover (doppler#2112). */
  if (!dp_loop_filter_params_ok (bn, zeta, 1.0))
    return NULL;
  if (order < DP_FARROW_LINEAR || order > DP_FARROW_CUBIC)
    return NULL; /* as dp_farrow_create: refused, not read as cubic */
  dp_symsync_state_t *obj = calloc (1, sizeof (*obj));
  if (!obj)
    return NULL;
  dp_symsync_init (obj, sps, bn, zeta, order, ted);
  return obj;
}

void
dp_symsync_destroy (dp_symsync_state_t *state)
{
  free (state);
}

/* The symbols are numbered from here on, the input as from its start. */
static void
symsync_tlm_restart (dp_symsync_state_t *s)
{
  dp_tlm_event_restart (s->tlm.ctx, &s->tlm.symbol);
}

void
dp_symsync_reset (dp_symsync_state_t *state)
{
  dp_loop_filter_reset (&state->lf);
  seed (state);
  symsync_tlm_restart (state);
}

int
dp_symsync_set_telemetry (dp_symsync_state_t *state, dp_tlm_t *tlm,
                          const char *prefix, uint32_t decim)
{
  return dp_symsync_set_telemetry_on (state, tlm, prefix, decim, DP_TLM_OWN);
}

int
dp_symsync_set_telemetry_on (dp_symsync_state_t *state, dp_tlm_t *tlm,
                             const char *prefix, uint32_t decim, int enable)
{
  if (!tlm) /* detach: probe sites revert to the single-branch cost */
    {
      state->tlm.ctx = NULL;
      return DP_OK;
    }
  const char              *p      = prefix ? prefix : "sync";
  static const char *const sfx[5] = { "e", "freq", "rate", "lock", "locked" };
  char                     name[5][DP_TLM_NAME_MAX];
  for (size_t i = 0; i < 5; i++) /* all names before any registration */
    if (dp_tlm_name_join (name[i], p, sfx[i]) != DP_OK)
      return DP_ERR_INVALID; /* overlong prefix: nothing registered */
  dp_tlm_event_t ev;
  const int      en = dp_tlm_event_attach (&ev, tlm, enable, p, "symbol");
  if (en < 0)
    return DP_ERR_INVALID; /* no room for the enable, or not one of tlm's */
  int32_t id[5];
  for (size_t i = 0; i < 5; i++)
    if ((id[i] = i == 4 /* locked */
                     ? dp_tlm_probe_state (tlm, name[i], en)
                     : dp_tlm_probe_on (tlm, name[i], decim, en))
        < 0)
      return DP_ERR_INVALID; /* table full: attach fails whole */
  state->tlm.id_e      = id[0];
  state->tlm.id_freq   = id[1];
  state->tlm.id_rate   = id[2];
  state->tlm.id_lock   = id[3];
  state->tlm.id_locked = id[4];
  state->tlm.symbol    = ev;
  state->tlm.ctx       = tlm; /* set last: emit sites gate on ctx */
  return DP_OK;
}

/* Serializable state — pointer-free composition (nco + farrow + loop_filter
 * embedded by value, all POD) + scalar timing state: a whole-struct snapshot,
 * with the telemetry attachment zeroed in blobs and kept live across restore
 * (see DP_DEFINE_POD_STATE_TLM_RESTART in dp_state.h). A snapshot
 * symsync_state_ok() rejects is refused untouched. */
static int
symsync_state_ok (const dp_symsync_state_t *s)
{
  /* The embedded Farrow and detector are checked by their own predicates
     (#2142). `avgs` must be at least 1: init always runs configure_lock_raw,
     which sets it to 1 or more, so 0 is reachable only as the all-zero
     state of an embedding that has not run its init. That state is unusable:
     lock_sum / avgs is inf, which passes dp_saturate and declares lock on
     noise. So this refuses it, and an embedder must run dp_symsync_init
     before it snapshots. See docs/design/state-serialization.md,
     "Checked POD". For the same reason the loop filter takes the bare
     predicate: nothing embeds a symsync, so a zeroed, frozen filter is a
     forgery here, not an unseeded embedding. */
  return s->avgs >= 1 && dp_loop_filter_state_ok (&s->lf)
         && dp_farrow_state_ok (&s->farrow) && dp_lockdet_state_ok (&s->lock);
}

DP_DEFINE_POD_STATE_TLM_RESTART (dp_symsync, dp_symsync_state_t,
                                 DP_SYMSYNC_STATE_MAGIC,
                                 DP_SYMSYNC_STATE_VERSION, tlm,
                                 symsync_state_ok, symsync_tlm_restart)

int
dp_symsync_configure (dp_symsync_state_t *state, double bn, double zeta)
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

size_t
dp_symsync_steps_max_out (dp_symsync_state_t *state)
{
  (void)state;
  return 0; /* one symbol per sps >= 1 inputs, so symbols <= inputs */
}

/* What the kernel leaves of each symbol, in the order of symsync_tlm()'s ids.
 */
typedef struct
{
  size_t at[DP_TLM_ROWS]; /* the sample of the block it came out on */
  double v[DP_TLM_ROWS][5];
} symsync_rows_t;

JM_FORCEINLINE static void
symsync_row (const dp_symsync_state_t *s, symsync_rows_t *r, size_t i,
             size_t at)
{
  r->at[i]   = at;
  r->v[i][0] = s->last_error;
  r->v[i][1] = s->timing.phase_inc;
  r->v[i][2] = s->rate_est;
  r->v[i][3] = s->lock_stat;
  r->v[i][4] = s->lock.locked;
}

/* dp_tlm_want()'s: the one flag. */
JM_FORCEINLINE static unsigned
symsync_flags (const dp_symsync_state_t *s)
{
  return s->lock.locked != 0;
}

/* The rows of a stretch, as records. The loop control is what it steered the
   NCO's increment by, over the nominal one. */
static void
symsync_tlm (const dp_symsync_state_t *s, symsync_rows_t *r, size_t n)
{
  if (!s->tlm.ctx || !n)
    return;
  const int32_t id[5] = { s->tlm.id_e, s->tlm.id_freq, s->tlm.id_rate,
                          s->tlm.id_lock, s->tlm.id_locked };
  const double  base  = s->base_inc;
  for (size_t i = 0; i < n; i++)
    r->v[i][1] = (r->v[i][1] - base) / base;
  dp_tlm_events (s->tlm.ctx, &s->tlm.symbol, id, 5, r->at, r->v[0], n);
}

void
dp_symsync_tlm_flush (const dp_symsync_state_t *s)
{
  symsync_rows_t r;
  symsync_row (s, &r, 0, 0);
  symsync_tlm (s, &r, 1);
}

void
dp_symsync_tlm_step (dp_symsync_state_t *s, int symbol)
{
  dp_tlm_event_take (s->tlm.ctx, &s->tlm.symbol, 1);
  if (symbol)
    dp_symsync_tlm_flush (s);
}

/* The samples from x[*at] on, until the block ends or the rows are full;
   returns the rows. No probe in it and nothing that asks for one: with
   telemetry attached or not, the same machine code runs, and no call in the
   loop makes the compiler spill the NCO and Farrow state it keeps in
   registers. The TED selection is hoisted out of the loop: a literal ted lets
   the force-inlined step fold the detector branch. The runtime `s->ted`
   branch inside the loop kept both detectors live across the per-sample path
   and measured ~30% slower at 64k blocks. */
JM_FORCEINLINE static size_t
symsync_run (dp_symsync_state_t *state, const float _Complex *x, size_t x_len,
             size_t *at, float _Complex *out, size_t max_out, size_t *n_out,
             symsync_rows_t *rows, dp_tlm_want_t *want, int ted)
{
  size_t n       = *at;
  size_t emitted = *n_out;
  size_t r       = 0;
  float _Complex y;
  while (n < x_len)
    if (dp_symsync_step_ted (state, x[n++], &y, ted))
      {
        if (emitted < max_out)
          out[emitted++] = y;
        if (!dp_tlm_wanted (want, n - 1, symsync_flags (state)))
          continue;
        symsync_row (state, rows, r, n - 1);
        if (++r == want->rows)
          break;
      }
  *at    = n;
  *n_out = emitted;
  return r;
}

size_t
dp_symsync_steps (dp_symsync_state_t *state, const float _Complex *x,
                  size_t x_len, float _Complex *out, size_t max_out)
{
  symsync_rows_t rows;
  size_t         at = 0, emitted = 0;
  dp_tlm_event_take (state->tlm.ctx, &state->tlm.symbol, x_len);
  while (at < x_len)
    {
      dp_tlm_want_t want
          = dp_tlm_want (state->tlm.ctx, &state->tlm.symbol, at, x_len,
                         &state->tlm.id_locked, 1, symsync_flags (state));
      const size_t r
          = state->ted == DP_SYMSYNC_TED_DTTL
                ? symsync_run (state, x, x_len, &at, out, max_out, &emitted,
                               &rows, &want, DP_SYMSYNC_TED_DTTL)
                : symsync_run (state, x, x_len, &at, out, max_out, &emitted,
                               &rows, &want, DP_SYMSYNC_TED_GARDNER);
      symsync_tlm (state, &rows, r);
      dp_tlm_left (state->tlm.ctx, &state->tlm.symbol, &want);
    }
  return emitted;
}

double
dp_symsync_get_bn (const dp_symsync_state_t *state)
{
  return state->bn;
}

int
dp_symsync_set_bn (dp_symsync_state_t *state, double val)
{
  return dp_symsync_configure (state, val, state->zeta);
}

double
dp_symsync_get_timing_error (const dp_symsync_state_t *state)
{
  return state->last_error;
}

double
dp_symsync_get_rate (const dp_symsync_state_t *state)
{
  /* effective samples/symbol the loop is tracking (EMA of the instantaneous
   * strobe rate) */
  return state->rate_est;
}

double
dp_symsync_get_lock_stat (const dp_symsync_state_t *state)
{
  return state->lock_stat;
}

int
dp_symsync_get_locked (const dp_symsync_state_t *state)
{
  return state->lock.locked;
}

int
dp_symsync_configure_lock (dp_symsync_state_t *state, double rolloff,
                           double esno_min_db, double pfa, double pd)
{
  if (!(pfa > 0.0 && pfa < 1.0))
    return DP_ERR_INVALID;
  if (!(pd > 0.0 && pd < 1.0 && pd > pfa))
    return DP_ERR_INVALID;
  double mean = (0.6 * rolloff + 0.26)
                * (1.0 - exp (-0.275 * pow (10.0, esno_min_db / 10.0)));
  /* The sizing itself is detection's (det_dwell_gauss / det_threshold_gauss);
     only `mean` above is symsync's, because only symsync knows what its lock
     statistic reads on a pulse of this rolloff at this Es/N0.
     The numbers are unchanged by the move, and provably so: this file used to
     carry the erfcinv-direct form with a leading 2.0, which is the SAME
     formula in a different convention -- the sqrt(2) cancels in the threshold
     and the 2 absorbs it in the dwell. det_q_inv() is Q^-1 =
     sqrt(2)*erfcinv(2p), so both constants disappear together.
     test_detection_core.c pins that equivalence, and test_symsync_core.c pins
     the two derived values here. */
  int avgs_n = dp_det_dwell_gauss (mean, SYMSYNC_LOCK_STAT_VARIANCE, pd, pfa);
  if (avgs_n < 1)
    return DP_ERR_INVALID;
  size_t avgs      = (size_t)avgs_n;
  double threshold = dp_det_threshold_gauss (mean, pd, pfa);
  /* Time hysteresis from the same rates and one per-decision budget. */
  const uint32_t n_up
      = (uint32_t)dp_det_verify_count (pfa, DP_SYMSYNC_LOCK_BUDGET);
  const uint32_t n_down
      = (uint32_t)dp_det_verify_count (1.0 - pd, DP_SYMSYNC_LOCK_BUDGET);
  dp_symsync_configure_lock_raw (state, avgs, threshold, threshold, n_up,
                                 n_down);
  /* The rates it was just sized for, one check a block of avgs symbols. */
  return dp_lockdet_set_rates (&state->lock, (double)avgs * (double)state->sps,
                               1.0 - pd, pfa);
}

void
dp_symsync_configure_lock_raw (dp_symsync_state_t *state, size_t avgs,
                               double up_thresh, double down_thresh,
                               uint32_t n_up, uint32_t n_down)
{
  state->avgs       = avgs ? avgs : 1;
  state->lock_sum   = 0.0;
  state->lock_count = 0;
  dp_lockdet_configure (&state->lock, up_thresh, down_thresh, n_up, n_down);
}
