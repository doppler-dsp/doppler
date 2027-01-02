#include "doppler/dll/dll_core.h"
#include "doppler/clib_common.h"
#include "doppler/dll/dll_private.h"
#include "doppler/dp_one_body_private.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Default always-on lock config, applied at create/init so the detector works
 * out of the box: pfa = 1e-3 over N = 20 non-coherent looks, EMA bandwidth
 * auto-derived (see dp_dll_configure_lock).  Computed through the same
 * detection-module path a caller-supplied config takes, so the C and Python
 * defaults are identical by construction (this used to be a baked-constant
 * approximation the Python binding silently overrode). */
#define DLL_LOCK_DEFAULT_PFA 1e-3
#define DLL_LOCK_DEFAULT_N 20
/* Drop-side verify count. Sizing the drop run probabilistically needs the
 * per-decision detection probability, which needs an SNR the DLL doesn't
 * know — so the default is a modest fixed time hysteresis: two straight
 * sub-threshold decisions (false-drop rate (1-pd_dec)^2 per window). The
 * C-only dp_dll_configure_lock_raw() exposes it for callers that do know. */
#define DLL_LOCK_DEFAULT_N_DOWN 2u
/* Symbol-period aid: the coherent look is capped at this many EPOCHS of
   partials (a long symbol must not ask for coherence across more carrier
   than the wipe-off holds), and each hypothesis's window power is an EMA
   over this many symbols. */
#define DLL_AID_MAX_EPOCHS 4u
#define DLL_AID_EMA_SYMBOLS 32.0

/* xorshift32 — a tiny, deterministic PRNG for the lock-detector noise tap's
 * random offset.  Reproducible from a fixed seed so tests/benches are stable.
 */
static uint32_t
xorshift32 (uint32_t *s)
{
  uint32_t x = *s;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  return (*s = x);
}

/* The taps' offsets as phase words (dp_dll_state_t::tap_grid and its
 * siblings): the quarter-chip grid origin, the early/late spacing and this
 * look's noise offset, each a fraction of one period in 32 bits, from sf,
 * spacing and off_chips. The ONE place they are derived, called by
 * draw_offset(), which every path through configure_geometry() (the one
 * writer of sf and spacing) reaches by seed(), and by set_state -- so the
 * per-sample taps add words and never divide (doppler#2397).
 * Each goes through dp_nco_norm_phase_to_word(), the one double-to-word
 * conversion, which folds the period's fraction into [0, 1) first. The
 * inputs are finite here: create's predicate and set_state's checks refuse
 * a non-finite spacing or offset before this runs. */
static void
dll_taps_refresh (dp_dll_state_t *s)
{
  const double sfd = (double)s->sf;
  s->tap_grid      = dp_nco_norm_phase_to_word (0.25 / sfd);
  s->tap_spacing   = dp_nco_norm_phase_to_word (s->spacing / sfd);
  s->tap_off       = dp_nco_norm_phase_to_word (s->off_chips / sfd);
}

/* Draw the next epoch's offset (noise) tap code phase: a random whole-chip
 * offset in [guard, sf - guard) so it clears the prompt/early/late main lobe
 * (the offset correlation is then signal-free for a low-sidelobe code). */
static void
draw_offset (dp_dll_state_t *s)
{
  size_t guard = (size_t)(s->noise_guard + 0.999); /* ceil */
  if (2 * guard >= s->sf)
    s->off_chips = 0.0; /* code too short to offset; degenerate */
  else
    s->off_chips
        = (double)(guard + xorshift32 (&s->rng) % (s->sf - 2 * guard));
  dll_taps_refresh (s);
}

/* Clear the lock detector's running state (statistic, reference, verify
 * counters); its configuration is untouched. */
static void
lock_clear (dp_dll_state_t *s)
{
  s->noise_ema       = 0.0;
  s->lock_sum        = 0.0;
  s->lock_count      = 0;
  s->lock_n          = 0;
  s->lock_nz         = 0;
  s->lock_stat       = 0.0;
  s->look_prompt_amp = 0.0;
  s->look_offset_pwr = 0.0;
  dp_lockdet_reset (&s->lock);
}

/* Re-seed the loop to its create-time code phase + nominal rate, and clear the
 * correlator accumulators. The loop filter integrator is reset by the caller
 * (dp_dll_init / dp_dll_reset) before this runs. */
static void
seed (dp_dll_state_t *s)
{
  s->code_nco.phase = dp_nco_norm_phase_to_word (s->seed_chip / (double)s->sf);
  s->code_nco.phase_inc
      = dp_nco_norm_freq_to_inc (1.0 / ((double)s->sf * (double)s->sps));
  s->code_nco.norm_freq = 1.0 / ((double)s->sf * (double)s->sps);
  s->code_nco.nmax      = 0;
  s->inc_resid          = 0.0; /* nothing dropped by a conversion yet */
  s->chip_pos           = s->seed_chip;
  s->code_rate          = 1.0;
  s->acc_e              = 0.0f;
  s->acc_p              = 0.0f;
  s->acc_l              = 0.0f;
  s->acc_o              = 0.0f;
  s->last_error         = 0.0;
  s->disc_pwr[0] = s->disc_pwr[1] = s->disc_pwr[2] = 0.0;
  s->seg_idx                                       = 0;
  s->wrap_pending                                  = 0;
  s->wrap_await                                    = 0;
  s->have_prev_epoch                               = 0;
  s->out_level                                     = 0.0;
  s->out_level_n                                   = 0;
  s->win_p                                         = 0.0f;
  s->call_ph0 = s->call_ph1 = s->call_n = 0.0;
  /* A hold is the old signal's: the loop runs again, with no point to hold
     at, and the error a holder has not taken goes with it. */
  s->coast    = 0;
  s->held_inc = 0;
  memset (&s->held_lf, 0, sizeof s->held_lf);
  s->err_sum = 0.0;
  s->err_n   = 0;
  /* The period in progress and the one before it. have_prev_epoch keeps the
     loop from reading them, but they are in the blob. */
  if (s->chunk_p)
    {
      const size_t nb = s->segments * sizeof (*s->chunk_p);
      memset (s->chunk_p, 0, nb);
      memset (s->chunk_e, 0, nb);
      memset (s->chunk_l, 0, nb);
      memset (s->last_backward_p, 0, nb);
      memset (s->last_e, 0, nb);
      memset (s->last_l, 0, nb);
    }
  s->rng = 0x2545F491u ^ (uint32_t)s->sf; /* deterministic seed */
  draw_offset (s);
  /* Clear the lock detector's running state; keep its config (threshold/
     n_looks/alpha) so reset() re-seeds the loop without re-tuning the
     detector. */
  lock_clear (s);
  /* The symbol-period aid keeps its config (period/window) but forgets what
     it has seen: rings, per-hypothesis power, the chosen phase. */
  s->aid_count    = 0;
  s->aid_last_end = 0;
  s->aid_best     = 0;
  if (s->aid_ring_p)
    {
      memset (s->aid_ring_p, 0, s->aid_ring * sizeof (*s->aid_ring_p));
      memset (s->aid_ring_o, 0, s->aid_ring * sizeof (*s->aid_ring_o));
      memset (s->aid_ring_e, 0, s->aid_ring * sizeof (*s->aid_ring_e));
      memset (s->aid_ring_l, 0, s->aid_ring * sizeof (*s->aid_ring_l));
      memset (s->aid_power, 0, s->aid_nhyp * sizeof (*s->aid_power));
    }
}

/* One non-coherent look: fold the offset (noise) sample into the noise
 * reference and the prompt power into the running N-look sum; at the N-th look
 * form R = sqrt(2 * sum|P|^2 / E|O|^2) and latch the lock decision.
 *
 * The reference uses a cumulative-mean bootstrap: while fewer than 1/alpha
 * looks have been seen it is the running average (effective weight 1/k), then
 * it relaxes to the fixed-alpha EMA.  This converges as fast as possible and
 * is unbiased from the first look — without it the EMA stays seed-dominated
 * for ~1/alpha looks (~hundreds of epochs) and the noise floor (hence Pfa) is
 * wrong during that warm-up. */
static void
lock_look (dp_dll_state_t *s, float _Complex prompt, float _Complex offset)
{
  double po = (double)crealf (offset) * (double)crealf (offset)
              + (double)cimagf (offset) * (double)cimagf (offset);
  s->lock_nz++;
  double a = 1.0 / (double)s->lock_nz; /* cumulative mean while k < 1/alpha */
  if (a < s->lock_alpha)
    a = s->lock_alpha; /* then the steady-state EMA */
  s->noise_ema += a * (po - s->noise_ema);
  double pp = (double)crealf (prompt) * (double)crealf (prompt)
              + (double)cimagf (prompt) * (double)cimagf (prompt);
  s->lock_sum += pp;
  /* The look's two terms, for the statistic's decomposition (#3134). */
  s->look_prompt_amp = sqrt (pp);
  s->look_offset_pwr = po;
  if (++s->lock_count >= s->n_looks)
    {
      double denom = s->noise_ema > DP_DLL_EPS ? s->noise_ema : DP_DLL_EPS;
      s->lock_stat = sqrt (2.0 * s->lock_sum / denom);
      (void)dp_lockdet_step (&s->lock, s->lock_stat);
      s->lock_sum   = 0.0;
      s->lock_count = 0;
      s->lock_n++;
    }
}

/* The discriminator, its filter and the NCO steer are dp_dll_steer() in the
 * header, the one steer both correlation paths call (doppler#1280): the
 * symbol-aided window below and the partial-correlation kernel hand it
 * their powers, dp_dll_update() hands it the full-epoch accumulators'. What
 * used to be a private copy here is gone. */

/* Does hypothesis h's window start at partial `start`? h places its n-th
 * boundary at floor(h + n*P + 0.5), so the n whose boundary could be
 * `start` is round((start - h) / P) -- solved and checked exactly, never
 * searched. */
static inline int
aid_window_starts (const dp_dll_state_t *s, size_t h, uint64_t start)
{
  const double P  = s->sym_period;
  double       nd = floor (((double)start - (double)h) / P + 0.5);
  if (nd < 0.0)
    return 0;
  return (uint64_t)floor ((double)h + nd * P + 0.5) == start;
}

/* What the kernel leaves of each code period and of each steer of the aid:
   two events, so rows of their own. */
typedef struct
{
  size_t        n;               /* periods in it                          */
  size_t        n_steer;         /* and steers                             */
  size_t        at[DP_TLM_ROWS]; /* the sample of the block each closed on */
  size_t        at_steer[DP_TLM_ROWS];
  double        v[DP_TLM_ROWS][DP_DLL_TLM_COLS];
  double        steer[DP_TLM_ROWS][5]; /* .e, .prop, .integ, .ctrl, .aid */
  size_t        x_len;                 /* inputs of the block            */
  dp_tlm_want_t want, want_steer;      /* which of them get a row        */
} dll_rows_t;

/* dp_tlm_want()'s: the one flag. */
JM_FORCEINLINE static unsigned
dll_flags (const dp_dll_state_t *s)
{
  return s->lock.locked != 0;
}

/* The steers in `r`, as records; and none are left in it. `at`: the next
   input. */
static void
dll_tlm_steers (const dp_dll_state_t *s, dll_rows_t *r, size_t at)
{
  const size_t n = r->n_steer;
  r->n_steer     = 0;
  if (!s->tlm.steer_ctx)
    return;
  const int32_t id[5] = { s->tlm.id_s_e, s->tlm.id_s_prop, s->tlm.id_s_integ,
                          s->tlm.id_s_ctrl, s->tlm.id_s_aid };
  for (size_t i = 0; i < n; i++)
    {
      double *v = r->steer[i];
      v[1]      = s->lf.kp * v[0];
      v[3]      = s->inv_upd * (s->ctrl_i * v[2] + s->ctrl_p * v[1]);
    }
  dp_tlm_events (s->tlm.steer_ctx, &s->tlm.steer, id, 5, r->at_steer,
                 r->steer[0], n);
  dp_tlm_left (s->tlm.steer_ctx, &s->tlm.steer, &r->want_steer);
  r->want_steer = dp_tlm_want (s->tlm.steer_ctx, &s->tlm.steer, at, r->x_len,
                               NULL, 0, 0);
}

/* Symbol-timing-aided look (dp_dll_set_symbol_period()): one partial arrives;
 * the rings keep the last `aid_ring` prompt, offset (noise), early and late
 * partials, and every boundary-phase hypothesis whose window ends on this
 * partial sums its `aid_len` prompts coherently and feeds the window's
 * power to its EMA. When the BEST hypothesis's window ends here, that
 * window is both the look the lock detector sees and the discriminator's
 * window: the loop steers once per symbol on the coherent E/P/L sums over
 * it -- longer than the per-epoch look-back's window, and never across a
 * data transition. Two passes: the EMAs and the argmax over every
 * hypothesis first, then one look and one steer for the winner, so a
 * change of winner on this very partial fires one update, not two (two
 * hypotheses end a window on the same partial whenever P is not an
 * integer). `at` is the input sample of the call the partial closed on. */
static void
aid_look (dp_dll_state_t *s, float _Complex part, float _Complex noise,
          float _Complex early, float _Complex late, size_t at, dll_rows_t *r)
{
  const size_t   mask     = s->aid_ring - 1;
  const uint64_t i        = s->aid_count++;
  s->aid_ring_p[i & mask] = part;
  s->aid_ring_o[i & mask] = noise;
  s->aid_ring_e[i & mask] = early;
  s->aid_ring_l[i & mask] = late;
  if (i + 1 < s->aid_len)
    return;
  const uint64_t start = i + 1 - s->aid_len;
  for (size_t h = 0; h < s->aid_nhyp; h++)
    {
      if (!aid_window_starts (s, h, start))
        continue;
      float _Complex sp = 0.0f;
      for (uint64_t k = start; k <= i; k++)
        sp += s->aid_ring_p[k & mask];
      double pw = (double)crealf (sp) * (double)crealf (sp)
                  + (double)cimagf (sp) * (double)cimagf (sp);
      s->aid_power[h] += s->aid_alpha * (pw - s->aid_power[h]);
      if (s->aid_power[h] > s->aid_power[s->aid_best])
        s->aid_best = h;
    }
  if (!aid_window_starts (s, s->aid_best, start))
    return;
  /* One look per window of noise: on a signal the best hypothesis holds
     and its windows are a symbol apart, but on noise it flips between
     neighbours whose windows share all but one partial, and a decision's
     n_looks then read the same noise n times -- a chi-square of two
     degrees of freedom scaled by n against a threshold sized for 2n, an
     exceedance rate 17x the configured pfa at 45 dB-Hz and a false lock
     every second or two (#1264). A window that overlaps the last look's is
     not a look. */
  if (s->aid_last_end && start < s->aid_last_end)
    return;
  s->aid_last_end   = i + 1;
  float _Complex sp = 0.0f, so = 0.0f, se = 0.0f, sl = 0.0f;
  for (uint64_t k = start; k <= i; k++)
    {
      sp += s->aid_ring_p[k & mask];
      so += s->aid_ring_o[k & mask];
      se += s->aid_ring_e[k & mask];
      sl += s->aid_ring_l[k & mask];
    }
  lock_look (s, sp, so);
  float me = cabsf (se), ml = cabsf (sl), mp = cabsf (sp);
  dp_dll_steer (s, (double)me * me, (double)ml * ml, (double)mp * mp);
  if (!dp_tlm_wanted (&r->want_steer, at, 0))
    return;
  double *v                 = r->steer[r->n_steer];
  v[0]                      = s->last_error;
  v[2]                      = s->lf.integ;
  v[4]                      = s->rate_aid;
  r->at_steer[r->n_steer++] = at;
  if (r->n_steer == r->want_steer.rows)
    dll_tlm_steers (s, r, at + 1);
}

/* Composition faces of the lock detector (dll_core.h): thin extern
 * wrappers over the statics above so a composing channel (the DSSS
 * despreader) runs the same always-on detector. The block kernel below
 * does NOT call these: an extern call site inside its sample loop — even
 * one taken only at epoch rate — forces the compiler to assume the
 * register-cached correlator/code-phase state is clobbered and spill it
 * per iteration (measured ~5% on steps(); same mechanism as the ~20%
 * telemetry-flush lesson). The kernel uses the statics directly. */
void
dp_dll_lock_look (dp_dll_state_t *s, double norm)
{
  lock_look (s, s->acc_p / (float)norm, s->acc_o / (float)norm);
  s->acc_o = 0.0f;
}

void
dp_dll_lock_epoch (dp_dll_state_t *s)
{
  draw_offset (s);
}

/* Set the partial-correlation count and its derived geometry (>= 1). */
static void
set_segments (dp_dll_state_t *s, size_t segments)
{
  s->segments  = segments ? segments : 1;
  s->seg_chips = (double)s->sf / (double)s->segments;
  s->seg_norm  = (double)s->sf * s->sps / (double)s->segments;
  /* The steer's gain table (dp_dll_steer): how the loop filter's output
     reaches the code NCO. The filter's contract (loop_filter_core.h) is a
     unit-gain actuator, so one unit of its output moves the code phase by one
     chip per update, for the integrator as for the proportional term. The
     coherent full-epoch loop (`segments == 1`) updates once per period, so a
     phase_inc change of `delta` cycles per sample held for `tsamps` samples
     moves the phase by `delta * tsamps * sf` chips: both terms take
     `inv_tsamps_sf` (= 1 / (tsamps * sf)) for that, and code_rate, the ratio
     to the nominal rate, is 1 + integ / sf. The partial-correlation loop
     applies the filter's whole output as chips over sps (inv_tsamps^2 per
     unit) and reports 1 + output * inv_tsamps. These are kept as data behind
     the one steer. */
  if (s->segments > 1)
    {
      s->ctrl_i = s->ctrl_p = s->inv_tsamps2;
      s->rate_i = s->rate_p = s->inv_tsamps;
    }
  else
    {
      s->ctrl_i = s->inv_tsamps_sf;
      s->ctrl_p = s->inv_tsamps_sf;
      s->rate_i = 1.0 / (double)s->sf;
      s->rate_p = 0.0;
    }
}

/* The update interval domain: a filter's t must be 1 (the create default and
 * the zero symbol period), or lie in the aided range. A symbol holds 2 to
 * 2^20 partials, and t is the update period in symbols, so t = partials /
 * segments lies in [2 / segments, 2^20 / segments]. */
static int
dll_t_ok (double t, size_t segments)
{
  /* The update interval a filter may hold: 1 (the create and the zero
     default), or inside the aided range, [2, 2^20] partials over the segments.
     A NaN, a subnormal or an overflowing interval is none of these. */
  return t == 1.0
         || (t >= 2.0 / (double)segments
             && t <= DP_DLL_AID_MAX_PERIOD / (double)segments);
}

/* The one bandwidth domain every Dll path uses (doppler#2103): bn and zeta
 * valid at t = 1, the interval create and a zero symbol period return the
 * filter to, AND at the interval `t` the loop runs at. configure, set_bn,
 * set_symbol_period and set_state all call this, so a bn accepted at an
 * interval is accepted by set_state at that interval: a live object's own
 * blob resumes. */
static int
dll_bn_zeta_ok (double bn, double zeta, double t)
{
  return dp_loop_filter_params_ok (bn, zeta, 1.0)
         && dp_loop_filter_params_ok (bn, zeta, t);
}

static void
configure_geometry (dp_dll_state_t *s, size_t code_len, double sps,
                    double init_chip, double bn, double zeta, double spacing)
{
  s->sf = code_len ? code_len : 1;
  /* Any samples a chip of at least one: the partials close on the code
     NCO's phase, never on a sample count, so a period need not be a whole
     number of samples. Both doors refuse outside dp_dll_params_ok() before
     reaching here, so this takes the value as given. */
  s->sps     = sps;
  s->inv_sps = 1.0 / s->sps;
  /* sf/sps are create-time invariants (no setter changes them after
     this), so their reciprocals are computed exactly once, here --
     never re-derived (let alone divided) in the tracking loop's
     per-epoch execution code (dp_dll_update(), dll_run()'s
     segments>1 branch). */
  double tsamps    = (double)s->sf * s->sps;
  s->inv_tsamps    = 1.0 / tsamps;
  s->inv_tsamps2   = s->inv_tsamps * s->inv_tsamps;
  s->inv_tsamps_sf = s->inv_tsamps / (double)s->sf;
  s->spacing       = spacing;
  s->seed_chip     = init_chip;
  s->bn            = bn;
  s->zeta          = zeta;
  /* The offset (noise) tap must clear the prompt/early/late lobe: early and
     late sit `spacing` chips out, so guard a couple chips beyond that. */
  s->noise_guard = spacing + 2.0;
  dp_loop_filter_init (&s->lf, bn, zeta, 1.0); /* updates once per period */
  s->inv_upd = 1.0;
  set_segments (
      s, 1); /* default: coherent full-epoch (dp_dll_create overrides) */
  (void)dp_dll_configure_lock (s, DLL_LOCK_DEFAULT_PFA, DLL_LOCK_DEFAULT_N,
                               0.0 /* auto EMA bandwidth */);
}

int
dp_dll_init (dp_dll_state_t *s, const uint8_t *code, size_t code_len,
             double sps, double init_chip, double bn, double zeta,
             double spacing)
{
  if (!dp_dll_params_ok (code_len, sps, init_chip, bn, zeta, spacing, 1))
    return DP_ERR_INVALID;
  configure_geometry (s, code_len, sps, init_chip, bn, zeta, spacing);
  /* In-place init of a caller-owned (possibly stack) state:
     dp_loop_filter_init preserves the integrator (it doubles as a
     reconfigure), so zero it here — seed() sets code_rate = 1.0 and assumes
     integ == 0. dp_dll_create() gets this free via calloc; an embedded/stack
     dp_dll_state_t would otherwise start with a garbage code rate. */
  dp_loop_filter_reset (&s->lf);
  /* rate_aid is carrier-aiding config (0 = off), set only by
     dp_dll_set_rate_aid(); seed()/reset() deliberately preserve it (like the
     lock-detector config), so it is NOT zeroed there. dp_dll_create() gets it
     zeroed free via calloc, but this in-place init of a caller-owned
     (possibly stack) struct MUST zero it explicitly -- otherwise it starts as
     stack garbage and feeds phase_inc =
     dp_nco_norm_freq_to_inc(inv_tsamps*(1+garbage)
     + ctrl) every epoch. Benign when the stack happens to hold 0 (Linux); a
     garbage/NaN value on another host (macOS/arm64) makes the argument
     degenerate and (uint32_t)-casts to 0, freezing the code NCO -- the loop
     stops wrapping and never converges (validate_dll_jitter #82). */
  s->rate_aid = 0.0;
  s->coast    = 0;
  s->held_inc = 0;
  /* The held snapshot is zeroed whole: a stack embed would otherwise carry
     garbage into the blob, and nothing reads it until a hold writes it. */
  memset (&s->held_lf, 0, sizeof s->held_lf);
  s->code      = code; /* borrowed */
  s->owns_code = 0;
  s->rtab      = NULL; /* no allocation here: the taps read the code */
  /* dp_dll_init always runs with segments == 1 (configure_geometry's
   * set_segments default; there is no by-value counterpart to
   * dp_dll_create()'s segments parameter), so the segments>1 chunk/lookback
   * buffers are never allocated for this instance — explicitly NULL them (not
   * calloc'd, unlike dp_dll_create) so a stack-embedded caller struct doesn't
   * carry garbage pointers. */
  s->chunk_p = s->chunk_e = s->chunk_l = s->sums = NULL;
  s->last_backward_p = s->last_e = s->last_l = NULL;
  /* Likewise the symbol-period aid: off, no rings, for a caller-owned
   * struct that was never calloc'd. */
  s->aid_ring_p = s->aid_ring_o = NULL;
  s->aid_ring_e = s->aid_ring_l = NULL;
  s->aid_power                  = NULL;
  s->sym_period                 = 0.0;
  s->aid_len = s->aid_nhyp = s->aid_ring = 0;
  /* In-place (stack-embedded) init: start detached — dp_dll_create's calloc
   * gets this for free, a caller-owned struct would otherwise carry a
   * garbage telemetry pointer into the emit gates. */
  memset (&s->tlm, 0, sizeof s->tlm);
  seed (s);
  return DP_OK;
}

/* Allocate the segments>1 chunk/lookback buffers (eight arrays, length
 * segments); on any failure, free whatever succeeded and return 0. Only
 * ever called from dp_dll_create() -- dp_dll_init()'s embedded/borrowed path
 * is always segments==1 (see dp_dll_init()'s own comment), so this never needs
 * a matching deinit for that lifecycle. `sums` is pure epoch-local scratch
 * (rebuilt from chunk_p every epoch boundary; see dll_run()'s
 * segments>1 branch) but is persisted here rather than allocated per-epoch,
 * matching this codebase's "no allocation in the hot loop" rule. */
static int
alloc_segment_buffers (dp_dll_state_t *s, size_t segments)
{
  s->chunk_p         = calloc (segments, sizeof (*s->chunk_p));
  s->chunk_e         = calloc (segments, sizeof (*s->chunk_e));
  s->chunk_l         = calloc (segments, sizeof (*s->chunk_l));
  s->sums            = calloc (segments, sizeof (*s->sums));
  s->last_backward_p = calloc (segments, sizeof (*s->last_backward_p));
  s->last_e          = calloc (segments, sizeof (*s->last_e));
  s->last_l          = calloc (segments, sizeof (*s->last_l));
  s->chunk_at        = dp_xcalloc (segments, sizeof (*s->chunk_at));
  return s->chunk_p && s->chunk_e && s->chunk_l && s->sums
         && s->last_backward_p && s->last_e && s->last_l;
}

static void
free_aid_buffers (dp_dll_state_t *s)
{
  free (s->aid_ring_p);
  free (s->aid_ring_o);
  free (s->aid_ring_e);
  free (s->aid_ring_l);
  free (s->aid_power);
  s->aid_ring_p = s->aid_ring_o = NULL;
  s->aid_ring_e = s->aid_ring_l = NULL;
  s->aid_power                  = NULL;
  s->aid_ring = s->aid_nhyp = s->aid_len = 0;
  s->sym_period                          = 0.0;
}

static void
free_segment_buffers (dp_dll_state_t *s)
{
  free (s->chunk_p);
  free (s->chunk_e);
  free (s->chunk_l);
  free (s->sums);
  free (s->last_backward_p);
  free (s->last_e);
  free (s->last_l);
  free (s->chunk_at);
  s->chunk_p = s->chunk_e = s->chunk_l = s->sums = NULL;
  s->last_backward_p = s->last_e = s->last_l = NULL;
  s->chunk_at                                = NULL;
}

/* Chip sign at grid point i of the replica, i from -1 to 2 sf + 2: the grid
 * is periodic, 2 sf points a period, two to a chip. */
static float
dll_grid_sign (const uint8_t *code, size_t sf, ptrdiff_t i)
{
  const ptrdiff_t g = (ptrdiff_t)(2u * sf);
  return dp_dll_chip_sign (code[(size_t)((i + g) % g) >> 1]);
}

/* The replica's grid values as a table (dp_dll_state_t::rtab): entry i + 1 is
 * grid point i, for i from -1 to 2 sf + 2, so the taps read a point's
 * neighbors, and four points at once, with no wrap test. Built once, where
 * the code and sf are set: dp_dll_create() is the only writer of either that
 * allocates (configure_geometry() sets sf only from create and init, and
 * init borrows the code and builds nothing). */
static float *
build_rtab (const uint8_t *code, size_t sf)
{
  size_t n;
  float *t = dp_size_mul (sf, 2, &n) && dp_size_add (n, 4, &n)
                 ? dp_mallocn (n, sizeof *t)
                 : NULL;
  if (t)
    for (size_t e = 0; e < n; e++)
      t[e] = dll_grid_sign (code, sf, (ptrdiff_t)e - 1);
  return t;
}

dp_dll_state_t *
dp_dll_create (const uint8_t *code, size_t code_len, double sps,
               double init_chip, double bn, double zeta, double spacing,
               size_t segments)
{
  /* Every argument checked before anything is allocated (doppler#2103). */
  if (!code
      || !dp_dll_params_ok (code_len, sps, init_chip, bn, zeta, spacing,
                            segments))
    return NULL;
  dp_dll_state_t *obj = calloc (1, sizeof (*obj));
  if (!obj)
    return NULL;
  uint8_t *copy = malloc (code_len);
  if (!copy)
    {
      free (obj);
      return NULL;
    }
  memcpy (copy, code, code_len);
  configure_geometry (obj, code_len, sps, init_chip, bn, zeta, spacing);
  set_segments (obj, segments);
  if (obj->segments > 1 && !alloc_segment_buffers (obj, obj->segments))
    {
      free_segment_buffers (obj);
      free (copy);
      free (obj);
      return NULL;
    }
  obj->code      = copy;
  obj->owns_code = 1;
  /* A table that could not be allocated is no table: the taps read the
     code, to the same values (dp_dll_init()'s case). */
  obj->rtab = build_rtab (copy, obj->sf);
  seed (obj);
  return obj;
}

void
dp_dll_destroy (dp_dll_state_t *state)
{
  if (!state)
    return;
  if (state->owns_code)
    free ((void *)state->code);
  free (state->rtab);
  free_segment_buffers (state);
  free_aid_buffers (state);
  free (state);
}

/* The events are numbered from here on, the input as from its start. */
static void
dll_tlm_restart (dp_dll_state_t *s)
{
  dp_tlm_event_restart (s->tlm.ctx, &s->tlm.epoch);
  dp_tlm_event_restart (s->tlm.steer_ctx, &s->tlm.steer);
}

void
dp_dll_reset (dp_dll_state_t *state)
{
  dp_loop_filter_reset (&state->lf);
  seed (state);
  dll_tlm_restart (state);
}

size_t
dp_dll_lookback_segments (size_t tsamps, double max_error_db)
{
  if (tsamps == 0)
    return 1;
  /* One partial's share of the period: what the look-back may lose. A
     tolerance of 0 or less (or NaN) allows no loss, so the split is the
     finest there is, one sample each. */
  const double share = 1.0 - pow (10.0, -max_error_db / 10.0);
  if (!(share * (double)tsamps > 1.0))
    return tsamps;
  /* The slack keeps a share that is 1/n up to rounding at n. */
  const double n = ceil (1.0 / share - 1e-9);
  return n < (double)tsamps ? (size_t)n : tsamps;
}

int
dp_dll_set_telemetry (dp_dll_state_t *state, dp_tlm_t *tlm, const char *prefix,
                      uint32_t decim)
{
  return dp_dll_set_telemetry_on (state, tlm, prefix, decim, DP_TLM_OWN);
}

int
dp_dll_set_telemetry_on (dp_dll_state_t *state, dp_tlm_t *tlm,
                         const char *prefix, uint32_t decim, int enable)
{
  if (!tlm) /* detach: probe sites revert to the single-branch cost */
    {
      state->tlm.ctx = NULL;
      return DP_OK;
    }
  const char              *p = prefix ? prefix : "code";
  static const char *const sfx[9]
      = { "e",          "rate",       "lock",  "locked", "nco",
          "prompt_amp", "offset_pwr", "early", "late" };
  char name[9][DP_TLM_NAME_MAX];
  for (size_t i = 0; i < 9; i++) /* all names before any registration */
    if (dp_tlm_name_join (name[i], p, sfx[i]) != DP_OK)
      return DP_ERR_INVALID; /* overlong prefix: nothing registered */
  dp_tlm_event_t ev;
  const int      en = dp_tlm_event_attach (&ev, tlm, enable, p, "epoch");
  if (en < 0)
    return DP_ERR_INVALID; /* no room for the enable, or not one of tlm's */
  int id_e      = dp_tlm_probe_on (tlm, name[0], decim, en);
  int id_rate   = dp_tlm_probe_on (tlm, name[1], decim, en);
  int id_lock   = dp_tlm_probe_on (tlm, name[2], decim, en);
  int id_locked = dp_tlm_probe_state (tlm, name[3], en);
  int id_nco    = dp_tlm_probe_on (tlm, name[4], decim, en);
  int id_pamp   = dp_tlm_probe_on (tlm, name[5], decim, en);
  int id_opwr   = dp_tlm_probe_on (tlm, name[6], decim, en);
  int id_early  = dp_tlm_probe_on (tlm, name[7], decim, en);
  int id_late   = dp_tlm_probe_on (tlm, name[8], decim, en);
  if (id_e < 0 || id_rate < 0 || id_lock < 0 || id_locked < 0 || id_nco < 0
      || id_pamp < 0 || id_opwr < 0 || id_early < 0 || id_late < 0)
    return DP_ERR_INVALID; /* table full: attach fails whole */
  state->tlm.id_pamp   = id_pamp;
  state->tlm.id_opwr   = id_opwr;
  state->tlm.id_early  = id_early;
  state->tlm.id_late   = id_late;
  state->tlm.id_nco    = id_nco;
  state->tlm.id_e      = id_e;
  state->tlm.id_rate   = id_rate;
  state->tlm.id_lock   = id_lock;
  state->tlm.id_locked = id_locked;
  state->tlm.epoch     = ev;
  state->tlm.ctx       = tlm; /* set last: emit sites gate on ctx */
  return DP_OK;
}

int
dp_dll_set_steer_telemetry (dp_dll_state_t *state, dp_tlm_t *tlm,
                            const char *prefix, uint32_t decim)
{
  return dp_dll_set_steer_telemetry_on (state, tlm, prefix, decim, DP_TLM_OWN);
}

int
dp_dll_set_steer_telemetry_on (dp_dll_state_t *state, dp_tlm_t *tlm,
                               const char *prefix, uint32_t decim, int enable)
{
  state->tlm.steer_ctx = NULL;
  if (!tlm)
    return DP_OK;
  const char              *p      = prefix ? prefix : "code.steer";
  static const char *const sfx[5] = { "e", "prop", "integ", "ctrl", "aid" };
  char                     name[5][DP_TLM_NAME_MAX];
  for (size_t i = 0; i < 5; i++) /* all names before any registration */
    if (dp_tlm_name_join (name[i], p, sfx[i]) != DP_OK)
      return DP_ERR_INVALID;
  dp_tlm_event_t ev;
  const int      en = dp_tlm_event_attach (&ev, tlm, enable, p, "steer");
  if (en < 0)
    return DP_ERR_INVALID;
  int id[5];
  for (size_t i = 0; i < 5; i++)
    if ((id[i] = dp_tlm_probe_on (tlm, name[i], decim, en)) < 0)
      return DP_ERR_INVALID; /* table full: the set stays detached */
  state->tlm.id_s_e     = id[0];
  state->tlm.id_s_prop  = id[1];
  state->tlm.id_s_integ = id[2];
  state->tlm.id_s_ctrl  = id[3];
  state->tlm.id_s_aid   = id[4];
  state->tlm.steer      = ev;
  state->tlm.steer_ctx  = tlm; /* set last: the emit site gates on it */
  return DP_OK;
}

void
dp_dll_tlm_cols (const dp_dll_state_t *s, int32_t *id, double *v,
                 size_t stride, size_t n)
{
  const int32_t own[DP_DLL_TLM_COLS] = { s->tlm.id_e,    s->tlm.id_rate,
                                         s->tlm.id_lock, s->tlm.id_locked,
                                         s->tlm.id_nco,  s->tlm.id_pamp,
                                         s->tlm.id_opwr, s->tlm.id_early,
                                         s->tlm.id_late, -1 };
  memcpy (id, own, sizeof own);
  /* What the NCO is commanded: phase_inc is code periods per sample as a
     phase word, so over inv_tsamps it is periods per nominal period. */
  for (; n--; v += stride)
    {
      v[4] = dp_nco_word_to_norm ((uint32_t)v[4]) / s->inv_tsamps;
      v[7] = sqrt (v[7] / (v[9] + DP_DLL_EPS));
      v[8] = sqrt (v[8] / (v[9] + DP_DLL_EPS));
    }
}

static void
dll_tlm_epochs (const dp_dll_state_t *s, dll_rows_t *r)
{
  int32_t id[DP_DLL_TLM_COLS];
  if (s->tlm.ctx && r->n)
    {
      const int due
          = dp_tlm_rows_due (s->tlm.ctx, &s->tlm.epoch, r->at[r->n - 1]);
      dp_dll_tlm_cols (s, id, r->v[0], DP_DLL_TLM_COLS, due ? r->n : 0);
      dp_tlm_events (s->tlm.ctx, &s->tlm.epoch, id, DP_DLL_TLM_COLS, r->at,
                     r->v[0], r->n);
    }
  r->n = 0;
}

void
dp_dll_tlm_flush (const dp_dll_state_t *s)
{
  dll_rows_t r;
  r.n     = 1;
  r.at[0] = 0;
  dp_dll_tlm_row (s, r.v[0]);
  dll_tlm_epochs (s, &r);
}

/* Serializable state — whole-struct snapshot (loop_filter child and the
 * embedded code_nco are both POD, so their bytes are their state) plus,
 * when segments > 1, the six heap-owned chunk/lookback buffers packed
 * field-wise (same pattern as dp_despreader_state_t's `flip_hist`) since
 * they're pointers, not part of the struct's own bytes. The borrowed
 * `code` pointer + its ownership are this instance's (config), restored
 * by create() and preserved here. */
static size_t
aid_bytes (const dp_dll_state_t *s)
{
  return s->sym_period > 0.0 ? 4 * s->aid_ring * sizeof (*s->aid_ring_p)
                                   + s->aid_nhyp * sizeof (*s->aid_power)
                             : 0;
}

size_t
dp_dll_state_bytes (const dp_dll_state_t *s)
{
  size_t extra
      = s->segments > 1
            ? s->segments * (6 * sizeof (*s->chunk_p) + sizeof (*s->chunk_at))
            : 0;
  return sizeof (dp_state_hdr_t) + sizeof (dp_dll_state_t) + extra
         + aid_bytes (s);
}

void
dp_dll_get_state (const dp_dll_state_t *s, void *blob)
{
  DP_GET_OPEN (DP_DLL_STATE_MAGIC, DP_DLL_STATE_VERSION,
               dp_dll_state_bytes (s));
  /* Snapshot the struct but NULL the borrowed `code` pointer + its ownership,
   * and the eight segments>1 buffer pointers (seven packed separately below;
   * `sums` is pure epoch-local scratch, never meaningful across calls, so
   * it is NULLed here and simply not packed at all -- serializing a raw
   * address would make the blob differ across otherwise-identical
   * instances): those are this instance's config (restored by create), and
   * the telemetry attachment is zeroed for the same reason (blobs stay
   * deterministic and attachment-independent; telemetry is observation,
   * not DSP state). set_state preserves the live values regardless. */
  dp_dll_state_t tmp = *s;
  tmp.code           = NULL;
  tmp.owns_code      = 0;
  tmp.rtab           = NULL;
  tmp.chunk_p = tmp.chunk_e = tmp.chunk_l = tmp.sums = NULL;
  tmp.last_backward_p = tmp.last_e = tmp.last_l = NULL;
  tmp.chunk_at                                  = NULL;
  tmp.aid_ring_p = tmp.aid_ring_o = NULL;
  tmp.aid_ring_e = tmp.aid_ring_l = NULL;
  tmp.aid_power                   = NULL;
  memset (&tmp.tlm, 0, sizeof tmp.tlm);
  tmp.win_p    = 0.0f; /* scratch: dp_dll_get_window_sum() */
  tmp.call_ph0 = tmp.call_ph1 = tmp.call_n = 0.0; /* and get_code_wraps() */
  dp_w_bytes (&_w, &tmp, sizeof tmp);
  if (s->segments > 1)
    {
      size_t n = s->segments;
      dp_w_bytes (&_w, s->chunk_p, n * sizeof (*s->chunk_p));
      dp_w_bytes (&_w, s->chunk_e, n * sizeof (*s->chunk_e));
      dp_w_bytes (&_w, s->chunk_l, n * sizeof (*s->chunk_l));
      dp_w_bytes (&_w, s->last_backward_p, n * sizeof (*s->last_backward_p));
      dp_w_bytes (&_w, s->last_e, n * sizeof (*s->last_e));
      dp_w_bytes (&_w, s->last_l, n * sizeof (*s->last_l));
      /* What is behind seg_idx is of an epoch already out. */
      for (size_t j = 0; j < n; j++)
        {
          const int64_t at = j < s->seg_idx ? s->chunk_at[j] : 0;
          dp_w_bytes (&_w, &at, sizeof at);
        }
    }
  if (s->sym_period > 0.0)
    {
      dp_w_bytes (&_w, s->aid_ring_p, s->aid_ring * sizeof (*s->aid_ring_p));
      dp_w_bytes (&_w, s->aid_ring_o, s->aid_ring * sizeof (*s->aid_ring_o));
      dp_w_bytes (&_w, s->aid_ring_e, s->aid_ring * sizeof (*s->aid_ring_e));
      dp_w_bytes (&_w, s->aid_ring_l, s->aid_ring * sizeof (*s->aid_ring_l));
      dp_w_bytes (&_w, s->aid_power, s->aid_nhyp * sizeof (*s->aid_power));
    }
}

int
dp_dll_set_state (dp_dll_state_t *s, const void *blob)
{
  DP_SET_OPEN (DP_DLL_STATE_MAGIC, DP_DLL_STATE_VERSION,
               dp_dll_state_bytes (s));
  /* DECODE into a temporary, CHECK it whole, then COMMIT: nothing of `s`,
     pointer or value, is written before the last check that can refuse
     (doppler#2092). It used to read the struct straight into `s` and check
     after, so a refused blob left the instance holding the blob's NULLs in
     place of its code and buffers -- the next push dereferenced them and
     its own buffers leaked. */
  dp_dll_state_t t;
  dp_r_bytes (&_r, &t, sizeof t);

  /* Config that sizes or indexes THIS instance's buffers is a reject key:
     the code length (it indexes `code`), samples per chip, the segment count
     (it sizes the chunk and look-back buffers), and the symbol aid's
     geometry -- its rings and hypotheses are sized by this instance's
     period. The size check DP_SET_OPEN made is no guard for any of these:
     it compares the header with THIS instance's size and never reads the
     blob's fields, so a blob with one field forged passes it. */
  if (t.sf != s->sf || t.sps != s->sps || t.segments != s->segments)
    return DP_ERR_INVALID;
  if ((t.sym_period > 0.0) != (s->sym_period > 0.0)
      || (t.sym_period > 0.0
          && (t.aid_ring != s->aid_ring || t.aid_nhyp != s->aid_nhyp)))
    return DP_ERR_INVALID;

  /* Running fields that index or are cast to an index, held to what a live
     instance can carry -- get_state never writes anything outside these:
     the chunk being filled is one of the segments; the noise look's offset
     is a code phase, finite and inside the code (dll_taps_refresh turns
     it into a phase word, and a non-finite value has none);
     the noise guard is a finite, non-negative distance in chips;
     and an aided instance's period is finite and positive, its window
     shorter than its ring, its best hypothesis one of its hypotheses (it
     indexes aid_power), and its last look's end no later than the partials
     it has counted. */
  if (t.seg_idx >= t.segments)
    return DP_ERR_INVALID;
  if (!(t.off_chips >= 0.0 && t.off_chips < (double)t.sf))
    return DP_ERR_INVALID;
  if (!(t.noise_guard >= 0.0)) /* NaN fails the comparison */
    return DP_ERR_INVALID;
  /* The carried remainder is what one conversion drops: under one phase-word
     step, 2^-32 cycles per sample (it is added to the next steer's frequency,
     so a forged value is a forged rate). */
  if (!(t.inc_resid >= 0.0 && t.inc_resid <= dp_nco_word_to_norm (1u)))
    return DP_ERR_INVALID;
  /* The output level divides every partial: finite and non-negative (zero
     is a level not yet seen, which the emit takes as 1), its count at most
     the mean's length. */
  if (!(t.out_level >= 0.0 && isfinite (t.out_level))
      || t.out_level_n > DP_DLL_OUT_LEVEL_PERIODS)
    return DP_ERR_INVALID;
  /* The period must be one set_symbol_period would take (the predicate, not
     just finiteness): a subnormal period made inv_upd inf, then NaN, and the
     NCO conversion undefined. */
  if (s->sym_period > 0.0
      && (!dp_dll_symbol_period_ok (t.segments, t.sym_period)
          || t.aid_len >= t.aid_ring || t.aid_best >= t.aid_nhyp
          || t.aid_last_end > t.aid_count))
    return DP_ERR_INVALID;
  /* The retained config a live instance can only hold after create (or a
     retune) accepted it: the spacing places the early and late taps, and
     dll_taps_refresh turns it into a phase word, and a NaN has none
     (it indexed the code out of bounds when a tap was a chip count,
     doppler#2103, through set_state). The same
     predicate create uses, on the blob's own values. chip_pos stands in for
     create's init_chip: it is the running phase, and the predicate refuses
     it when non-finite. */
  if (!dp_dll_params_ok (t.sf, t.sps, t.chip_pos, t.bn, t.zeta, t.spacing,
                         t.segments))
    return DP_ERR_INVALID;
  /* The filters are restored VERBATIM, gains included, so resume is bit-exact
     by construction, and each is validated against its OWN bandwidth, zeta and
     interval (dp_loop_filter_state_ok): never the Dll's update interval, since
     a coasting filter legitimately sits at 1 while the aid runs. The Dll's
     bandwidth must be one a live Dll could hold at its live interval
     (dll_bn_zeta_ok), and the update rate must be the live interval's
     reciprocal. */
  const int held = t.held_inc != 0;
  if (!dll_bn_zeta_ok (t.bn, t.zeta, t.lf.t) || !dll_t_ok (t.lf.t, t.segments)
      || (t.sym_period <= 0.0 && t.lf.t != 1.0)
      || !dp_loop_filter_state_ok (&t.lf)
      || (held
          && (!dll_t_ok (t.held_lf.t, t.segments)
              || !dp_loop_filter_state_ok (&t.held_lf)))
      || !(fabs (t.inv_upd
                     * (t.sym_period > 0.0 ? t.sym_period / (double)t.segments
                                           : 1.0)
                 - 1.0)
           <= 1e-9))
    return DP_ERR_INVALID;

  /* The packed buffers, located before anything is written: with the keys
     above they are exactly what this instance holds, and a reader that ran
     past the blob refuses here rather than after a partial commit. */
  const size_t n_seg = s->segments > 1 ? s->segments : 0;
  const size_t n_aid = s->sym_period > 0.0 ? s->aid_ring : 0;
  const size_t n_hyp = s->sym_period > 0.0 ? s->aid_nhyp : 0;
  const void  *seg_p = dp_r_reserve (&_r, n_seg * sizeof (*s->chunk_p));
  const void  *seg_e = dp_r_reserve (&_r, n_seg * sizeof (*s->chunk_e));
  const void  *seg_l = dp_r_reserve (&_r, n_seg * sizeof (*s->chunk_l));
  const void *lst_p = dp_r_reserve (&_r, n_seg * sizeof (*s->last_backward_p));
  const void *lst_e = dp_r_reserve (&_r, n_seg * sizeof (*s->last_e));
  const void *lst_l = dp_r_reserve (&_r, n_seg * sizeof (*s->last_l));
  const void *seg_a = dp_r_reserve (&_r, n_seg * sizeof (*s->chunk_at));
  const void *aid_p = dp_r_reserve (&_r, n_aid * sizeof (*s->aid_ring_p));
  const void *aid_o = dp_r_reserve (&_r, n_aid * sizeof (*s->aid_ring_o));
  const void *aid_e = dp_r_reserve (&_r, n_aid * sizeof (*s->aid_ring_e));
  const void *aid_l = dp_r_reserve (&_r, n_aid * sizeof (*s->aid_ring_l));
  const void *aid_w = dp_r_reserve (&_r, n_hyp * sizeof (*s->aid_power));
  if (_r.err)
    return DP_ERR_INVALID;
  /* The partials closed one after another, before the next sample. */
  for (size_t j = 0; j < n_seg; j++)
    {
      int64_t at[2] = { INT64_MIN, 0 };
      memcpy (j ? &at[0] : &at[1],
              (const char *)seg_a + (j ? j - 1 : 0) * sizeof at[0],
              (j ? 2 : 1) * sizeof at[0]);
      if (j < t.seg_idx ? at[1] >= 0 || at[1] < at[0] : at[1] != 0)
        return DP_ERR_INVALID;
    }

  /* COMMIT. The blob carries NULLs where this instance's code, buffers and
     telemetry attachment are; those stay this instance's (sized by ITS
     create(), never by a blob). `sums` is preserved the same way, though
     never packed: it is epoch-local scratch, rebuilt from chunk_p at the
     next epoch boundary. */
  t.code            = s->code;
  t.owns_code       = s->owns_code;
  t.rtab            = s->rtab;
  t.tlm             = s->tlm;
  t.chunk_p         = s->chunk_p;
  t.chunk_e         = s->chunk_e;
  t.chunk_l         = s->chunk_l;
  t.sums            = s->sums;
  t.last_backward_p = s->last_backward_p;
  t.last_e          = s->last_e;
  t.last_l          = s->last_l;
  t.chunk_at        = s->chunk_at;
  t.aid_ring_p      = s->aid_ring_p;
  t.aid_ring_o      = s->aid_ring_o;
  t.aid_ring_e      = s->aid_ring_e;
  t.aid_ring_l      = s->aid_ring_l;
  t.aid_power       = s->aid_power;
  /* The derived values are this instance's, not the blob's. The reciprocals
     and gain tables are functions of sf, sps and segments, which the checks
     above hold equal to this instance's, so the live ones are right by
     construction; a blob's copy was restored verbatim and could carry a NaN
     into the next update (rate_* and ctrl_* had no check at all). */
  t.inv_sps       = s->inv_sps;
  t.inv_tsamps    = s->inv_tsamps;
  t.inv_tsamps2   = s->inv_tsamps2;
  t.inv_tsamps_sf = s->inv_tsamps_sf;
  t.seg_chips     = s->seg_chips;
  t.seg_norm      = s->seg_norm;
  t.ctrl_i        = s->ctrl_i;
  t.ctrl_p        = s->ctrl_p;
  t.rate_i        = s->rate_i;
  t.rate_p        = s->rate_p;
  /* The filters' gains, integrators and interval are the blob's, verbatim
     (validated above): a recompute on restore could not be bit-exact across
     compilers or against a coast, so none is done. */
  *s = t;
  /* The taps' phase words are derived, like the reciprocals above: from
     this blob's spacing and offset, both checked above, never the blob's
     own words. */
  dll_taps_refresh (s);
  if (n_seg)
    {
      memcpy (s->chunk_p, seg_p, n_seg * sizeof (*s->chunk_p));
      memcpy (s->chunk_e, seg_e, n_seg * sizeof (*s->chunk_e));
      memcpy (s->chunk_l, seg_l, n_seg * sizeof (*s->chunk_l));
      memcpy (s->last_backward_p, lst_p, n_seg * sizeof (*s->last_backward_p));
      memcpy (s->last_e, lst_e, n_seg * sizeof (*s->last_e));
      memcpy (s->last_l, lst_l, n_seg * sizeof (*s->last_l));
      memcpy (s->chunk_at, seg_a, n_seg * sizeof (*s->chunk_at));
    }
  if (n_aid)
    {
      memcpy (s->aid_ring_p, aid_p, n_aid * sizeof (*s->aid_ring_p));
      memcpy (s->aid_ring_o, aid_o, n_aid * sizeof (*s->aid_ring_o));
      memcpy (s->aid_ring_e, aid_e, n_aid * sizeof (*s->aid_ring_e));
      memcpy (s->aid_ring_l, aid_l, n_aid * sizeof (*s->aid_ring_l));
      memcpy (s->aid_power, aid_w, n_hyp * sizeof (*s->aid_power));
    }
  dll_tlm_restart (s);
  return DP_OK;
}

int
dp_dll_params_ok (size_t code_len, double sps, double init_chip, double bn,
                  double zeta, double spacing, size_t segments)
{
  /* sps >= 1: one sample a chip at least -- under it the code NCO steps
     more than a chip a sample and aliases; NaN and inf fail it too. */
  return code_len >= 1 && sps >= 1.0 && isfinite (sps) && segments >= 1
         && isfinite (init_chip) && dp_loop_filter_params_ok (bn, zeta, 1.0)
         && spacing > 0.0
         && spacing < 0.5 * (double)code_len; /* NaN fails the comparisons */
}

int
dp_dll_symbol_period_ok (size_t segments, double partials_per_symbol)
{
  return segments > 1 && partials_per_symbol >= 2.0 /* NaN fails this */
         && partials_per_symbol <= DP_DLL_AID_MAX_PERIOD;
}

int
dp_dll_configure (dp_dll_state_t *state, double bn, double zeta)
{
  /* The loop filter refuses outside its own domain before writing
     anything, so the Dll's copies are written only after it took them: a
     NaN gave gains that never recover (doppler#2103). */
  if (!dll_bn_zeta_ok (bn, zeta, state->lf.t)
      || dp_loop_filter_configure (&state->lf, bn, zeta, state->lf.t) != DP_OK)
    return DP_ERR_INVALID;
  state->bn   = bn;
  state->zeta = zeta;
  return DP_OK;
}

/* The most partials one call on x_len samples can emit (see the header for
 * the derivation and what holds it): segments x min(x_len, floor(2 x_len / P)
 * + 1), P = sf x sps. A period closes on a forward wrap of the code NCO; the
 * +1 is a call that starts just before one, and the 2 is a declared headroom
 * on the code rate. The product is checked: a bound that wrapped would be a
 * small capacity, the failure this exists to prevent. */
size_t
dp_dll_steps_max_out (dp_dll_state_t *state, size_t x_len)
{
  const double p      = (double)state->sf * state->sps;
  double       closes = floor (2.0 * (double)x_len / p) + 1.0;
  if (closes > (double)x_len)
    closes = (double)x_len; /* one wrap a sample at most; 0 for no samples */
  const size_t per = state->segments > 1 ? state->segments : 1;
  size_t       bound;
  if (!dp_size_mul ((size_t)closes, per, &bound))
    return SIZE_MAX;
  return bound;
}

/* The block kernel with the telemetry decision as a compile-time literal:
 * a literal tlm_on lets each forced-inline instantiation constant-fold the
 * flush branch away, so the detached loops carry NO call site (an extern
 * call inside the loop — even never-taken — forces the compiler to assume
 * every state field is clobbered per iteration, spilling the register-
 * cached correlator/code-phase hot state; measured ~20% slower detached
 * on the symsync loops). Same mechanism as dp_symsync_step_ted's literal
 * TED. */
/* ── The correlate ───────────────────────────────────────────────────────
 * dll_taps() is the one correlate dp_dll_steps() has: early, prompt, late
 * and noise tap over k samples whose code phase advances by the NCO's
 * increment. Most samples close nothing (no partial ends on them and the
 * code does not wrap), and a run of those is one call (dll_block()); a
 * sample that does close something is a call of one (dll_step_one()). One
 * kernel and one running sum per tap, added to in stream order, so where a
 * stream is split changes no bit of the output.
 *
 * The four taps are the four lanes of one vector: each reads the two grid
 * points around its phase and interpolates, and the vector is multiplied by
 * the sample's real part and by its imaginary part. The phase words are the
 * ones dp_dll_accumulate() and dp_dll_lock_accumulate() use, all integer. */

/* Four floats, one a tap: late, prompt, early, noise. */
typedef float dll_lanes_t __attribute__ ((vector_size (16)));

/* Whether the early and late taps sit one grid step (half a chip) either
 * side of the prompt: the spacing's phase word is the one half a chip has,
 * 2^32 / (2 sf) truncated. Read from the word the taps use, on every call,
 * so there is no choice to store, restore or let go stale.
 *
 * At this spacing dp_dll_steps() can read early and late up to one phase word
 * away from where dp_dll_accumulate() and dp_dll_lock_accumulate(), the
 * Despreader's correlate, read them: the two agree to the bound at
 * dll_taps_run(), not bit for bit. */
static JM_FORCEINLINE int
dll_half_chip (const dp_dll_state_t *s)
{
  const uint64_t grid_n = 2u * (uint64_t)s->sf;
  const uint64_t span   = (uint64_t)s->tap_spacing * grid_n;
  const uint64_t one    = (uint64_t)1 << 32;
  return span <= one && one - span < grid_n;
}

/* The kernel. `t` (the table or NULL) and `half_chip` are literals at each
 * call in dll_taps(), so each form is compiled without the others' tests.
 *
 * half_chip: early and late are the prompt's neighbors on the grid, at the
 * prompt's own interpolation weight, so three taps are one read of the
 * table. The spacing word is truncated, so this places them up to one phase
 * word (2 sf / 2^32 of a grid step) from where the word would: at most
 * sf / 2^30 in the replica, 1e-6 at 1,023 chips. */
static JM_FORCEINLINE void
dll_taps_run (dp_dll_state_t *s, const float _Complex *x, size_t k,
              const float *t, int half_chip)
{
  const uint32_t grid_n = (uint32_t)(2u * s->sf);
  const uint32_t inc = s->code_nco.phase_inc, sp = s->tap_spacing;
  const uint32_t off = s->tap_off;
  uint32_t       w   = dp_dll_tap_base (s);
  dll_lanes_t re = { crealf (s->acc_l), crealf (s->acc_p), crealf (s->acc_e),
                     crealf (s->acc_o) };
  dll_lanes_t im = { cimagf (s->acc_l), cimagf (s->acc_p), cimagf (s->acc_e),
                     cimagf (s->acc_o) };
#define DLL_GRID(i)                                                           \
  (t ? t[(i) + 1] : dll_grid_sign (s->code, s->sf, (ptrdiff_t)(i)))
  for (size_t j = 0; j < k; j++, w += inc)
    {
      dll_lanes_t     v0, v1, mu;
      uint32_t        fp, fo;
      const ptrdiff_t p  = dp_nco_word_to_grid (w, grid_n, &fp);
      const ptrdiff_t o  = dp_nco_word_to_grid (w + off, grid_n, &fo);
      const float     mp = dp_nco_frac_to_weight (fp);
      const float     mo = dp_nco_frac_to_weight (fo);
      if (half_chip)
        {
          if (t)
            {
              memcpy (&v0, t + p, sizeof v0); /* points p-1, p, p+1 */
              memcpy (&v1, t + p + 1, sizeof v1);
              v0[3] = t[o + 1];
              v1[3] = t[o + 2];
            }
          else
            {
              v0 = (dll_lanes_t){ DLL_GRID (p - 1), DLL_GRID (p),
                                  DLL_GRID (p + 1), DLL_GRID (o) };
              v1 = (dll_lanes_t){ DLL_GRID (p), DLL_GRID (p + 1),
                                  DLL_GRID (p + 2), DLL_GRID (o + 1) };
            }
          mu = (dll_lanes_t){ mp, mp, mp, mo };
        }
      else
        {
          uint32_t        fl, fe;
          const ptrdiff_t l = dp_nco_word_to_grid (w - sp, grid_n, &fl);
          const ptrdiff_t e = dp_nco_word_to_grid (w + sp, grid_n, &fe);
          v0 = (dll_lanes_t){ DLL_GRID (l), DLL_GRID (p), DLL_GRID (e),
                              DLL_GRID (o) };
          v1 = (dll_lanes_t){ DLL_GRID (l + 1), DLL_GRID (p + 1),
                              DLL_GRID (e + 1), DLL_GRID (o + 1) };
          mu = (dll_lanes_t){ dp_nco_frac_to_weight (fl), mp,
                              dp_nco_frac_to_weight (fe), mo };
        }
      const dll_lanes_t r = v0 + mu * (v1 - v0);
      re += r * crealf (x[j]);
      im += r * cimagf (x[j]);
    }
#undef DLL_GRID
  s->acc_l = CMPLXF (re[0], im[0]);
  s->acc_p = CMPLXF (re[1], im[1]);
  s->acc_e = CMPLXF (re[2], im[2]);
  s->acc_o = CMPLXF (re[3], im[3]);
}

/* Correlate k samples from the NCO's phase; the caller advances it. */
static JM_HOT void
dll_taps (dp_dll_state_t *s, const float _Complex *x, size_t k)
{
  const int half_chip = dll_half_chip (s);
  if (s->rtab && half_chip)
    dll_taps_run (s, x, k, s->rtab, 1);
  else if (s->rtab)
    dll_taps_run (s, x, k, s->rtab, 0);
  else if (half_chip)
    dll_taps_run (s, x, k, NULL, 1);
  else
    dll_taps_run (s, x, k, NULL, 0);
}

/* One sample that may close something: correlate it, advance the code phase,
   and return 1 if the code wrapped (dp_dll_accumulate()'s return). */
static JM_FORCEINLINE int
dll_step_one (dp_dll_state_t *s, float _Complex d)
{
  uint8_t carry;
  dll_taps (s, &d, 1);
  (void)dp_nco_step_u32_ovf (&s->code_nco, &carry);
  s->chip_pos = dp_nco_word_to_norm (s->code_nco.phase) * (double)s->sf;
  return carry;
}

/* How many of the next `left` samples close nothing: each one's post-advance
   phase word stays below `limit`, the wrap or, before an epoch's last
   partial, four words under the word that partial closes at (the margin
   keeps dll_run()'s double compare, chip_pos against the partial's
   chip, false for every sample taken). Nothing while a put is pending
   either way (wrap_await, wrap_pending): dll_run() handles those one
   sample at a time. */
static JM_FORCEINLINE size_t
dll_block_len (const dp_dll_state_t *s, size_t left)
{
  if (s->wrap_await || s->wrap_pending || s->seg_idx >= s->segments)
    return 0;
  uint64_t limit = (uint64_t)1 << 32;
  if (s->seg_idx + 1 < s->segments)
    {
      /* The partial's close as a word: rounded to within one, which the
         margin covers. Before the last partial it is inside the period. */
      const uint64_t t = dp_nco_norm_phase_to_word (
          (double)(s->seg_idx + 1) * s->seg_chips / (double)s->sf);
      limit = t > 4u ? t - 4u : 0u;
    }
  const uint64_t inc = s->code_nco.phase_inc, ph = s->code_nco.phase;
  /* A phase that does not advance has no block length to divide for. */
  if (inc == 0 || limit <= ph + inc)
    return 0;
  const uint64_t k = (limit - 1 - ph) / inc;
  return k < left ? (size_t)k : left;
}

/* Take a block at x[*n] if there is one of two samples or more; advance *n
   to its last sample and return 1, or return 0 for dll_step_one(). */
static JM_FORCEINLINE int
dll_block (dp_dll_state_t *s, const float _Complex *x, size_t x_len, size_t *n)
{
  const size_t k = dll_block_len (s, x_len - *n);
  if (k < 2)
    return 0;
  dll_taps (s, x + *n, k);
  s->code_nco.phase += (uint32_t)k * s->code_nco.phase_inc;
  /* From the last sample's post-advance phase: the only one anything
     reads. */
  s->chip_pos = dp_nco_word_to_norm (s->code_nco.phase) * (double)s->sf;
  *n += k - 1;
  return 1;
}

/* Debug builds hold dp_dll_steps_max_out() to its own derivation (#3282).
 * The bound covers a loop whose code rate stays within its headroom, at most
 * twice nominal; past that the header accepts a drop as the price of a rate
 * the bound does not assume. So an emission refused while the caller's
 * capacity is at least the bound AND the rate has stayed within the headroom
 * all call can only mean the bound is wrong: that aborts. The rate is read
 * at entry and after each steer, the only places it changes within a call:
 * the increment's one writer is dp_dll_apply_inc(), called only by
 * dp_dll_steer(), and this kernel reaches dp_dll_steer() three ways --
 * dp_dll_update() at one segment, the look-back's steer at several, and
 * aid_look()'s window steer once a symbol period is set. A steer site that
 * skipped the re-read would keep a rate the aid had pushed past the headroom
 * reading as inside it, and abort on a drop the header accepts (#3385's
 * coverage run, an aided Dll at rate aid 4). Release builds compile all of it
 * away. */
#ifndef NDEBUG
static int
dll_rate_in_headroom (const dp_dll_state_t *s)
{
  return dp_nco_word_to_norm (s->code_nco.phase_inc) <= 2.0 * s->inv_tsamps;
}
#define DLL_BOUND_ENTER(state, x_len, run)                                    \
  const size_t dbg_bound = dp_dll_steps_max_out ((state), (x_len));           \
  int          dbg_in    = (run)->in_headroom && dll_rate_in_headroom (state)
#define DLL_BOUND_LEAVE(run) ((run)->in_headroom = dbg_in)
#define DLL_BOUND_STEERED(state) (dbg_in &= dll_rate_in_headroom (state))
#define DLL_BOUND_REFUSED(max_out)                                            \
  assert (!(dbg_in && (max_out) >= dbg_bound)                                 \
          && "dp_dll_steps: an emission was refused within the headroom "     \
             "dp_dll_steps_max_out() covers: the bound is wrong")
#else
#define DLL_BOUND_ENTER(state, x_len, run) ((void)0)
#define DLL_BOUND_LEAVE(run) ((void)0)
#define DLL_BOUND_STEERED(state) ((void)0)
#define DLL_BOUND_REFUSED(max_out) ((void)0)
#endif

/* How far a call of steps() has got. */
typedef struct
{
  size_t   at;          /* samples taken                                     */
  size_t   emitted;     /* and outputs written                               */
  int      in_headroom; /* a debug build's: the rate, all through the call   */
  int64_t *closed;      /* where each output closed, or NULL                 */
} dll_run_t;

/* The samples from x[run->at] on, until the block ends or the periods' rows
   are full. No probe in it and nothing that asks for one: with telemetry
   attached or not, the same machine code runs. */
DP_ONE_BODY static void
dll_run (dp_dll_state_t *state, const float _Complex *x, size_t x_len,
         float _Complex *out, size_t max_out, dll_run_t *run, dll_rows_t *rows)
{
  size_t emitted = run->emitted;
  DLL_BOUND_ENTER (state, x_len, run);
  /* segments == 1: coherent full-epoch integrate-and-dump (one prompt/period).
   */
  if (state->segments <= 1)
    {
      double tsamps = (double)state->sf * state->sps;
      for (size_t n = run->at; n < x_len; n++)
        {
          if (dll_block (state, x, x_len, &n))
            continue;
          int wrapped = dll_step_one (state, x[n]);
          if (state->wrap_await)
            {
              /* A put moved the phase back across the wrap: until the NCO
                 wraps again these samples are the tail of the epoch already
                 closed, so they close nothing and are discarded there. */
              if (wrapped)
                {
                  state->wrap_await = 0;
                  state->acc_e      = 0.0f;
                  state->acc_p      = 0.0f;
                  state->acc_l      = 0.0f;
                  state->acc_o      = 0.0f;
                }
              continue;
            }
          if (state->wrap_pending)
            {
              /* A put moved the phase forward across the wrap: the epoch in
                 progress closes now, not a period late. */
              state->wrap_pending = 0;
              wrapped             = 1;
            }
          if (!wrapped)
            continue;
          float _Complex prompt = state->acc_p / (float)tsamps;
          float _Complex noise  = state->acc_o / (float)tsamps;
          /* One segment: the whole period is the only window, so the
             look-back's winner is this epoch's own raw prompt sum. */
          state->win_p = state->acc_p;
          dp_dll_update (state);
          DLL_BOUND_STEERED (state);
          lock_look (state, prompt, noise);
          if (emitted < max_out)
            {
              if (run->closed)
                run->closed[emitted] = (int64_t)n;
              out[emitted++] = prompt;
            }
          else
            DLL_BOUND_REFUSED (max_out);
          state->acc_e = 0.0f;
          state->acc_p = 0.0f;
          state->acc_l = 0.0f;
          state->acc_o = 0.0f;
          draw_offset (state); /* fresh noise phase for the next epoch */
          if (!dp_tlm_wanted (&rows->want, n, dll_flags (state)))
            continue;
          rows->at[rows->n] = n;
          dp_dll_tlm_row (state, rows->v[rows->n]);
          if (++rows->n == rows->want.rows)
            {
              run->at      = n + 1;
              run->emitted = emitted;
              DLL_BOUND_LEAVE (run);
              return;
            }
        }
      run->at      = x_len;
      run->emitted = emitted;
      DLL_BOUND_LEAVE (run);
      return;
    }
  /* segments > 1: chunked output + a one-epoch-deep lookback for a clean
     power reference -- a direct C port of the coupled-despreader
     prototype's `find_max_power()`/`get_window()` (also
     `docs/design/async-dsss-receiver.md` §3.6's own reference
     pseudocode), traceable against that Python source step for step (see
     the epoch-boundary block below). The OUTPUT is always this epoch's
     own natural, unshifted per-chunk prompt sums (an oversampled stream
     at `segments` samples/epoch, Python's `integrate_and_dump`) -- this
     is the actual despread symbol stream a composing receiver hands to
     its demodulator, NOT internal scratch, so it is never sign-adjusted
     here (see the emit-block comment below). The lookback only supplies
     a clean power reference -- for the discriminator's denominator, and,
     averaged slowly over many periods, the output's level (see the emit
     block) -- by comparing the natural window against candidates built
     from the previous epoch's tail, never an
     open-ended buffer, exactly one epoch deep. A plain argmax over every
     candidate, same as the reference -- no margin/hysteresis (a
     DLL_LOOKBACK_MARGIN threshold lived here previously; it was an
     undocumented deviation from the validated design, present in neither
     despreader_coupled.py/
     despreader_interp.py's own find_max_power nor the design doc's own
     pseudocode, and empirically made no difference to this scenario's own
     behavior -- removed). */
  size_t w      = state->segments;
  double tsamps = (double)state->sf * state->sps;
  for (size_t n = run->at; n < x_len; n++)
    {
      if (dll_block (state, x, x_len, &n))
        continue;
      int wrapped = dll_step_one (state, x[n]);
      if (state->wrap_await)
        {
          /* Back across the wrap (see the segments == 1 path): nothing is
             ready until the NCO wraps again, and the tail integrated until
             then belongs to the epoch already closed -- discarded, and the
             epoch restarts at its first partial. */
          if (wrapped)
            {
              state->wrap_await = 0;
              state->seg_idx    = 0;
              state->acc_e      = 0.0f;
              state->acc_p      = 0.0f;
              state->acc_l      = 0.0f;
              state->acc_o      = 0.0f;
            }
          continue;
        }
      for (;;)
        {
          if (state->seg_idx >= w)
            break;
          int last_chunk = (state->seg_idx + 1 == w);
          /* Forward across the wrap: every partial the epoch still owes
             closes now (wrap_pending clears where the epoch does). */
          int ready = state->wrap_pending ? 1
                      : last_chunk
                          ? wrapped
                          : (state->chip_pos >= (double)(state->seg_idx + 1)
                                                    * state->seg_chips);
          if (!ready)
            break;
          /* Per-chunk lock-detector look: unrelated to the lookback (the
             noise tap's own statistics aren't biased by a data transition),
             so this stays exactly as it was pre-redesign -- immediate,
             seg_norm-normalized. */
          float _Complex part  = state->acc_p / (float)state->seg_norm;
          float _Complex noise = state->acc_o / (float)state->seg_norm;
          if (state->sym_period > 0.0)
            {
              /* the symbol aid steers here, once per symbol window */
              aid_look (state, part, noise,
                        state->acc_e / (float)state->seg_norm,
                        state->acc_l / (float)state->seg_norm, n, rows);
              DLL_BOUND_STEERED (state);
            }
          else
            lock_look (state, part, noise);
          state->chunk_p[state->seg_idx]  = state->acc_p;
          state->chunk_e[state->seg_idx]  = state->acc_e;
          state->chunk_l[state->seg_idx]  = state->acc_l;
          state->chunk_at[state->seg_idx] = (int64_t)n;
          state->acc_e                    = 0.0f;
          state->acc_p                    = 0.0f;
          state->acc_l                    = 0.0f;
          state->acc_o                    = 0.0f;
          state->seg_idx++;
          if (state->seg_idx == w)
            {
              /* Epoch boundary -- find_max_power(), step by step:

                 Step 1 (Python: `partial_sums = x.reshape(windows,
                 step_size).sum(axis=1)`): chunk_p[] IS partial_sums,
                 already built one chunk per loop iteration above.

                 Step 2 (Python: `sums = partial_sums.cumsum()`): a plain
                 forward running sum of this epoch's own chunks. */
              state->sums[0] = state->chunk_p[0];
              for (size_t k = 1; k < w; k++)
                state->sums[k] = state->sums[k - 1] + state->chunk_p[k];

              /* Step 3 (Python: `correlations`): one candidate per
                 lookback shift. Candidate k=w-1 is the natural (unshifted)
                 window -- the WHOLE epoch, `sums[w-1]` (Python's own
                 `correlations[-1] = abs(sums[-1])`) -- taken as the
                 default below. Every other candidate k=0..w-2 borrows the
                 previous epoch's LAST (w-1-k) chunks (from
                 last_backward_p, saved at the end of the PREVIOUS
                 epoch's own Step 5 below -- last_backward_p[j] holds the
                 sum of that epoch's last (j+1) chunks) in place of this
                 epoch's own last (w-1-k) chunks: `sums[k] +
                 last_backward_p[w-2-k]`, exactly Python's `sums[:-1] +
                 last_backward_sums[::-1][1:]` re-indexed for a forward
                 loop instead of a reversed numpy slice. No previous
                 epoch yet: skip the loop entirely and keep the natural
                 window (Python's own `else: correlations[:-1] =
                 abs(sums[:-1])` branch is subsumed -- every un-compared
                 candidate is simply never preferred over the initial
                 default).

                 Step 4 (Python: `max_window = correlations.argmax()`):
                 plain argmax over ALL w candidates below -- no margin or
                 hysteresis, matching the reference exactly. */
              double best_abs         = cabsf (state->sums[w - 1]) / tsamps;
              size_t best_widx        = 0; /* 0 = natural (unshifted) window */
              float _Complex best_sum = state->sums[w - 1];
              if (state->have_prev_epoch)
                for (size_t k = 0; k + 1 < w; k++)
                  {
                    float _Complex combined
                        = state->sums[k] + state->last_backward_p[w - 2 - k];
                    double p = cabsf (combined) / tsamps;
                    if (p > best_abs)
                      {
                        best_abs = p;
                        best_sum = combined;
                        /* chunks borrowed from the previous epoch's tail;
                           Python's own window_index/step_size. */
                        best_widx = w - 1 - k;
                      }
                  }
              state->win_p = best_sum;
              /* Step 5 (Python: `get_window(early, last_early,
                 window_index)`/`get_window(late, ...)`, then
                 `early_power`/`late_power`): reconstruct E/L over the
                 winning window -- last_e/last_l's tail (best_widx chunks,
                 the borrowed previous-epoch tail) + this epoch's own
                 chunk_e/chunk_l head (w-best_widx chunks) -- trivial when
                 best_widx == 0 (the natural window) -- and steer the loop
                 on it. With the symbol-period aid on, the loop steers from
                 aid_look() instead, once per symbol on the best
                 hypothesis's window, and the look-back then supplies only
                 the output's level below. */
              if (state->sym_period <= 0.0)
                {
                  float _Complex acc_e_tot = 0.0f, acc_l_tot = 0.0f;
                  if (best_widx > 0)
                    for (size_t k = w - best_widx; k < w; k++)
                      {
                        acc_e_tot += state->last_e[k];
                        acc_l_tot += state->last_l[k];
                      }
                  for (size_t k = 0; k < w - best_widx; k++)
                    {
                      acc_e_tot += state->chunk_e[k];
                      acc_l_tot += state->chunk_l[k];
                    }
                  float me = cabsf (acc_e_tot), ml = cabsf (acc_l_tot);
                  /* pp must be on the SAME raw (un-normalised) scale as
                     ep/lp, which come straight from acc_e_tot/acc_l_tot --
                     best_abs was divided by tsamps for the search
                     comparison, so undo that here rather than mixing a
                     tsamps-scaled pp against a
                     raw ep/lp (that mismatch, off by roughly tsamps^2,
                     pinned the discriminator at DP_DLL_DISC_CLAMP on
                     essentially every epoch). */
                  double best_mag = best_abs * tsamps;
                  dp_dll_steer (state, (double)me * me, (double)ml * ml,
                                best_mag * best_mag);
                  DLL_BOUND_STEERED (state);
                }

              /* Output: this epoch's own natural chunk sums, each over the
                 samples a chunk spans (seg_norm) and over the SLOWLY
                 tracked level of the look-back magnitude found above -- its
                 plain mean over the first DP_DLL_OUT_LEVEL_PERIODS periods,
                 then an EMA of that length (the header derives the
                 number). The level keeps the output near unit amplitude at
                 any input gain, which every timing detector downstream
                 assumes. Never the period's OWN magnitude: that divisor is
                 signal PLUS NOISE, so it rescaled every period by its own
                 noise, compressed the in-phase error against the
                 quadrature and coupled the symbols that share a period; at
                 the specification's Es/N0 5 dB it read a decision SNR 1.4 dB
                 above the despread's while costing 0.2 dB of error rate
                 (doppler#2495). Never the lookback-shifted reconstruction
                 either, and never sign-adjusted. `out[]` is not internal
                 scratch: it is the
                 actual despread symbol stream a composing receiver hands
                 straight to its RateConverter/demodulator. Forcing one
                 sign onto a whole epoch would be wrong whenever the
                 natural window genuinely straddles a data-bit transition
                 (the very case a nonzero `best_widx` detects) -- the two
                 halves of that epoch then carry two REAL, different data
                 bits, and one epoch-wide sign would silently corrupt one
                 of them. A carrier-tracking consumer that wants a
                 data-wiped reference derives its own (see
                 dsss_receiver_core.c's `dsss_rx_carrier_update_from_partials`)
                 rather than this primitive baking one into its output. */
              /* With no previous epoch to borrow from, best_abs is the plain
                 sum, which a data transition inside the period can cancel:
                 divided by it, the period left hundreds of times too large
                 (doppler#4044). A transition is found inside the period
                 instead: the first k partials against the rest, at every k.
                 For the level alone; the loop steers on the plain sum. */
              double level = best_abs;
              if (!state->have_prev_epoch)
                for (size_t k = 0; k + 1 < w; k++)
                  {
                    const double p
                        = cabsf (2.0f * state->sums[k] - state->sums[w - 1])
                          / tsamps;
                    if (p > level)
                      level = p;
                  }
              if (state->out_level_n < DP_DLL_OUT_LEVEL_PERIODS)
                state->out_level_n++;
              state->out_level
                  += (level - state->out_level) / (double)state->out_level_n;
              const double lvl
                  = state->out_level > 0.0 ? state->out_level : 1.0;
              for (size_t k = 0; k < w; k++)
                {
                  if (emitted < max_out)
                    {
                      if (run->closed)
                        run->closed[emitted] = state->chunk_at[k];
                      out[emitted++]
                          = state->chunk_p[k] / (float)(state->seg_norm * lvl);
                    }
                  else
                    DLL_BOUND_REFUSED (max_out);
                }

              /* Step 6 (Python: `backward_sums = partial_sums[::-1]
                 .cumsum()`, returned for the NEXT call's own
                 `last_backward_sums` argument): this epoch's reversed
                 running sum + raw chunk sums become the lookback
                 reference for the NEXT epoch (computed only after all
                 reads of the OLD last_backward_p/last_e/last_l above). */
              float _Complex bsum = 0.0f;
              for (size_t j = 0; j < w; j++)
                {
                  bsum += state->chunk_p[w - 1 - j];
                  state->last_backward_p[j] = bsum;
                }
              memcpy (state->last_e, state->chunk_e,
                      w * sizeof (*state->last_e));
              memcpy (state->last_l, state->chunk_l,
                      w * sizeof (*state->last_l));
              state->have_prev_epoch = 1;

              state->seg_idx      = 0;
              state->wrap_pending = 0;
              draw_offset (state); /* fresh noise phase for the next epoch */
              if (dp_tlm_wanted (&rows->want, n, dll_flags (state)))
                {
                  rows->at[rows->n] = n;
                  dp_dll_tlm_row (state, rows->v[rows->n++]);
                }
            }
        }
      if (rows->n == rows->want.rows)
        {
          run->at      = n + 1;
          run->emitted = emitted;
          DLL_BOUND_LEAVE (run);
          return;
        }
    }
  run->at      = x_len;
  run->emitted = emitted;
  DLL_BOUND_LEAVE (run);
}

size_t
dp_dll_steps (dp_dll_state_t *state, const float _Complex *x, size_t x_len,
              float _Complex *out, size_t max_out)
{
  return dp__dll_steps_at (state, x, x_len, out, NULL, max_out);
}

size_t
dp__dll_steps_at (dp_dll_state_t *state, const float _Complex *x, size_t x_len,
                  float _Complex *out, int64_t *at, size_t max_out)
{
  dll_run_t  run = { 0, 0, 1, at };
  dll_rows_t rows;
  rows.n = rows.n_steer = 0;
  rows.x_len            = x_len;
  state->call_ph0       = state->chip_pos;
  dp_tlm_event_take (state->tlm.ctx, &state->tlm.epoch, x_len);
  dp_tlm_event_take (state->tlm.steer_ctx, &state->tlm.steer, x_len);
  rows.want_steer = dp_tlm_want (state->tlm.steer_ctx, &state->tlm.steer, 0,
                                 x_len, NULL, 0, 0);
  while (run.at < x_len)
    {
      rows.want
          = dp_tlm_want (state->tlm.ctx, &state->tlm.epoch, run.at, x_len,
                         &state->tlm.id_locked, 1, dll_flags (state));
      dll_run (state, x, x_len, out, max_out, &run, &rows);
      dll_tlm_epochs (state, &rows);
      dp_tlm_left (state->tlm.ctx, &state->tlm.epoch, &rows.want);
    }
  dll_tlm_steers (state, &rows, x_len);
  if (state->segments > 1)
    for (size_t j = 0; j < state->seg_idx; j++)
      state->chunk_at[j] -= (int64_t)x_len;
  state->call_ph1 = state->chip_pos;
  state->call_n   = (double)x_len;
  return run.emitted;
}

size_t
dp_dll_get_code_wraps (const dp_dll_state_t *state, double *at, size_t max_at)
{
  const double L = (double)state->sf, n = state->call_n;
  const double ph0 = state->call_ph0;
  /* The advance, unwrapped: of those the two phases allow, the one nearest
     the code's own rate. */
  const double d   = dp_fmod_pos (state->call_ph1 - ph0, L);
  const double adv = d + L * floor ((n / state->sps - d) / L + 0.5);
  size_t       k   = 0;
  for (double c = L; c <= ph0 + adv && k < max_at; c += L)
    if (c > ph0)
      at[k++] = n * (c - ph0) / adv;
  return k;
}

double
dp_dll_get_bn (const dp_dll_state_t *state)
{
  return state->bn;
}

int
dp_dll_set_bn (dp_dll_state_t *state, double val)
{
  return dp_dll_configure (state, val, state->zeta);
}

void
dp_dll_hold_here (dp_dll_state_t *state)
{
  state->held_inc = state->code_nco.phase_inc;
  state->held_lf  = state->lf;
}

/* The rate a held loop reports: the same integrator through the steer's
   rate table, without the proportional term dp_dll_held_command() leaves out,
   so code_rate (dp_dll_get_code_rate(), the "<prefix>.rate" probe and
   every status record that carries it) is the rate the held NCO runs at,
   less the aid. The increment itself is dp_dll_held_command(), converted by
   dp_dll_steer()'s held branch. */
static double
held_code_rate (const dp_dll_state_t *s)
{
  return 1.0 + s->inv_upd * s->rate_i * s->lf.integ;
}

void
dp_dll_set_coast (dp_dll_state_t *state, int coast)
{
  coast = coast ? 1 : 0;
  if (coast && !state->coast && state->held_inc)
    {
      /* Entering the hold: back to the last locked steer's filter, not
         the few noise-driven updates since, and the rate it sustains --
         the integrator's, the loop's frequency memory. A steer's full
         output also carries the proportional term, a phase correction
         meant for one interval; held as a rate it walks the phase off
         at chips per second (measured: +14 chips/s from one such steer).
         The held increment is converted at the next steer (a period
         boundary, where the carried remainder is exact), not here. */
      state->lf = state->held_lf;
      /* And it reports that rate. Without this code_rate kept the last
         steer's, from the noise-driven updates the restore just undid,
         for as long as the loop coasted. */
      state->code_rate = held_code_rate (state);
    }
  state->coast = coast;
}

void
dp_dll_set_rate_aid (dp_dll_state_t *state, double rate_aid)
{
  /* Just stores the bias; the next dp_dll_update()/dp_dll_steps() period
     boundary folds it into phase_inc (inv_tsamps*(1+rate_aid) + ctrl).
     Deliberately does NOT touch phase_inc here, so this is safe to call every
     period for continuous aiding without clobbering the loop's own steering --
     a fresh DLL simply drifts for at most one (sub-chip) period before the
     first update applies the aid. code_rate (the loop's own ratio observable)
     is left untouched. A HELD loop's steer converts its held rate, aid
     included, at every period boundary, so a holder refreshing the Doppler
     it holds sees the code rate follow at the next one -- and refreshing it
     many times within a period changes nothing a conversion carries. */
  state->rate_aid = rate_aid;
}

size_t
dp_dll_take_error (dp_dll_state_t *state, double *sum)
{
  const size_t n = (size_t)state->err_n;
  *sum           = state->err_sum;
  state->err_sum = 0.0;
  state->err_n   = 0;
  return n;
}

double
dp_dll_take_error_mean (dp_dll_state_t *state)
{
  double       sum;
  const size_t n = dp_dll_take_error (state, &sum);
  return n ? sum / (double)n : NAN;
}

void
dp_dll_set_code_phase (dp_dll_state_t *state, double chips)
{
  const double sfd    = (double)state->sf;
  const double folded = dp_fmod_pos (chips, sfd);
  /* The move the short way round, and whether it crossed the period wrap.
     The epoch in progress is keyed to the wrap -- the last partial (or, at
     segments == 1, the whole epoch) closes when the NCO wraps -- so a put
     across it has to say which way it went, or the kernel reads the new
     phase against the old epoch: back across, every partial of the next
     period reads ready at once and dumps a sliver; forward across, the wrap
     the epoch waits for never comes and it swallows a second period
     (#1287). A later put back across cancels the earlier one. */
  const double move
      = dp_fmod_pos (folded - state->chip_pos + 0.5 * sfd, sfd) - 0.5 * sfd;
  const double landed = state->chip_pos + move;
  if (landed >= sfd)
    {
      if (state->wrap_await)
        state->wrap_await = 0;
      else
        state->wrap_pending = 1;
    }
  else if (landed < 0.0)
    {
      if (state->wrap_pending)
        state->wrap_pending = 0;
      else
        state->wrap_await = 1;
    }
  state->code_nco.phase = dp_nco_norm_phase_to_word (folded / sfd);
  state->chip_pos       = folded;
}

/* Re-time the loop filter to `t` epochs per update without a transient:
 * its integrator is a phase correction PER UPDATE, so it scales with the
 * interval, and code_rate -- the per-epoch rate it implies -- is unchanged
 * by the switch. dp_loop_filter_configure keeps integ and recomputes the
 * gains from bn*t (loop_filter_core.h: keep bn*t <= 0.0112). */
static int
set_update_period (dp_dll_state_t *s, double t)
{
  /* Configure first, and scale the integrator only when the filter took the
     new interval. A refused t must change nothing: scaling first left integ
     multiplied while the gains kept the old interval (doppler#2103). */
  const double old_t = s->lf.t;
  if (dp_loop_filter_configure (&s->lf, s->bn, s->zeta, t) != DP_OK)
    return DP_ERR_INVALID;
  s->lf.integ *= t / old_t;
  s->inv_upd = 1.0 / t;
  return DP_OK;
}

int
dp_dll_set_symbol_period (dp_dll_state_t *state, double partials_per_symbol)
{
  /* Exactly zero means "no symbol timing", so the filter goes back to t = 1.
     A negative period is invalid input: it goes to the predicate below, which
     refuses it, not to this branch. The loop's interval is checked before any
     buffer is freed or sized: a refused period must leave the aid, the lock
     and the filter as they were. */
  if (partials_per_symbol == 0.0)
    {
      if (!dll_bn_zeta_ok (state->bn, state->zeta, 1.0))
        return DP_ERR_INVALID;
      free_aid_buffers (state);
      lock_clear (state);
      return set_update_period (state, 1.0);
    }
  if (!dp_dll_symbol_period_ok (state->segments, partials_per_symbol))
    return DP_ERR_INVALID;
  if (!dll_bn_zeta_ok (state->bn, state->zeta,
                       partials_per_symbol / (double)state->segments))
    return DP_ERR_INVALID;
  size_t L   = (size_t)floor (partials_per_symbol) - 1;
  size_t cap = DLL_AID_MAX_EPOCHS * state->segments;
  if (L > cap)
    L = cap;
  size_t Q    = (size_t)ceil (partials_per_symbol);
  size_t need = 2 * (L + Q) + 2;
  size_t ring = 1;
  while (ring < need)
    ring <<= 1;
  free_aid_buffers (state);
  /* Fixed sizes from already-validated arguments: abort-on-OOM helpers,
     so there is no unwind path nothing can reach. */
  state->aid_ring_p   = dp_xcalloc (ring, sizeof (*state->aid_ring_p));
  state->aid_ring_o   = dp_xcalloc (ring, sizeof (*state->aid_ring_o));
  state->aid_ring_e   = dp_xcalloc (ring, sizeof (*state->aid_ring_e));
  state->aid_ring_l   = dp_xcalloc (ring, sizeof (*state->aid_ring_l));
  state->aid_power    = dp_xcalloc (Q, sizeof (*state->aid_power));
  state->sym_period   = partials_per_symbol;
  state->aid_len      = L;
  state->aid_nhyp     = Q;
  state->aid_ring     = ring;
  state->aid_best     = 0;
  state->aid_count    = 0;
  state->aid_last_end = 0;
  state->aid_alpha    = 1.0 / DLL_AID_EMA_SYMBOLS;
  /* The looks change scale (L partials summed), so the detector's running
     reference and statistic restart; its configuration stays. */
  lock_clear (state);
  /* The loop now updates once per symbol -- P partials, P/segments epochs
     -- so the filter is re-timed to that interval and bn keeps its
     per-epoch meaning. */
  /* Cannot refuse here: the same predicate was checked above, before the
     buffers were touched. */
  return set_update_period (state,
                            partials_per_symbol / (double)state->segments);
}

size_t
dp_dll_get_symbol_window (const dp_dll_state_t *state)
{
  return state->sym_period > 0.0 ? state->aid_len : 0;
}

int
dp_dll_set_lock_verify (dp_dll_state_t *state, uint32_t n_up, uint32_t n_down)
{
  if (n_up == 0 || n_down == 0)
    return DP_ERR_INVALID;
  /* The counts alone, not through dp_lockdet_init(): the thresholds stand,
     and with them any rates stated for the detector. */
  dp_lockdet_set_counts (&state->lock, n_up, n_down);
  dp_lockdet_reset (&state->lock);
  return DP_OK;
}

double
dp_dll_get_code_phase (const dp_dll_state_t *state)
{
  return state->chip_pos;
}

double
dp_dll_get_code_rate (const dp_dll_state_t *state)
{
  return state->code_rate;
}

double
dp_dll_get_last_error (const dp_dll_state_t *state)
{
  return state->last_error;
}

size_t
dp_dll_get_segments (const dp_dll_state_t *state)
{
  return state->segments;
}

int
dp_dll_configure_lock (dp_dll_state_t *state, double pfa, size_t n_looks,
                       double ref_snr_db)
{
  if (!(pfa > 0.0 && pfa < 1.0))
    return DP_ERR_INVALID;
  size_t n = n_looks ? n_looks : 1;
  /* Noise-reference EMA bandwidth from the estimator-SNR contract: the
   * signal-free |O|^2 samples are exponential — a DC level (the noise
   * power) in fluctuation of equal power, i.e. 0 dB estimator SNR per
   * sample — and det_ema_alpha sizes the EMA for the requested output
   * SNR. The auto derivation (ref_snr_db <= 0) holds the reference's
   * relative std to an eighth of the statistic's intrinsic H0 spread
   * (1/sqrt(N)), floored at ~33 dB: SNR_out = max(64*N, 2048) - 1,
   * which lands the classic 1/alpha = max(32*N, 1024) sizing as a
   * consequence rather than a constant. */
  double snr_out_db
      = ref_snr_db > 0.0
            ? ref_snr_db
            : 10.0 * log10 (fmax (64.0 * (double)n, 2048.0) - 1.0);
  double alpha = dp_det_ema_alpha (0.0, snr_out_db);
  /* Declare-side time hysteresis, sized from the same pfa: the false-declare
   * budget is held three decades under the per-decision pfa, so the verify
   * count is det_verify_count(pfa, pfa*1e-3) — consecutive decisions
   * compound as ~pfa^n_up (2 for the default pfa = 1e-3); the `~` is the
   * conservative side, so this over-provisions n_up rather than under
   * (det_verify_count). No level
   * hysteresis by default (up = down = eta): splitting the thresholds
   * needs the detection probability, which needs an SNR the DLL doesn't
   * know; the raw face exposes both thresholds for callers that do. */
  double   eta  = dp_det_threshold_noncoherent (pfa, (int)n);
  uint32_t n_up = (uint32_t)dp_det_verify_count (pfa, pfa * 1e-3);
  dp_dll_configure_lock_raw (state, eta, eta, n, alpha, n_up,
                             DLL_LOCK_DEFAULT_N_DOWN);
  return DP_OK;
}

void
dp_dll_configure_lock_raw (dp_dll_state_t *state, double up_thresh,
                           double down_thresh, size_t n_looks, double alpha,
                           uint32_t n_up, uint32_t n_down)
{
  dp_lockdet_init (&state->lock, up_thresh, down_thresh, n_up, n_down);
  state->n_looks    = n_looks ? n_looks : 1;
  state->lock_alpha = alpha;
  /* Re-tuning clears the in-flight statistic and drops the lock so the next
     decision uses only looks gathered under the new config. */
  state->lock_sum        = 0.0;
  state->lock_count      = 0;
  state->lock_n          = 0;
  state->lock_nz         = 0;
  state->noise_ema       = 0.0;
  state->lock_stat       = 0.0;
  state->look_prompt_amp = 0.0;
  state->look_offset_pwr = 0.0;
  dp_lockdet_reset (&state->lock);
}

float _Complex dp_dll_get_window_sum (const dp_dll_state_t *state)
{
  return state->win_p;
}

int
dp_dll_get_locked (const dp_dll_state_t *state)
{
  return state->lock.locked;
}

dp_lockdet_rule_t
dp_dll_get_lock_rule (const dp_dll_state_t *state)
{
  return dp_lockdet_rule (&state->lock);
}

double
dp_dll_get_code_phase_ahead (const dp_dll_state_t *state, size_t ahead)
{
  const uint32_t ph
      = state->code_nco.phase + (uint32_t)ahead * state->code_nco.phase_inc;
  return dp_nco_word_to_norm (ph) * (double)state->sf;
}

double
dp_dll_get_lock_stat (const dp_dll_state_t *state)
{
  return state->lock_stat;
}

double
dp_dll_get_lock_interval (const dp_dll_state_t *state)
{
  const double period = (double)state->sf * state->sps;
  const double looks  = (double)state->n_looks;
  if (state->segments <= 1)
    return looks * period;
  return looks * (state->sym_period > 0.0 ? state->sym_period : 1.0) * period
         / (double)state->segments;
}

double
dp_dll_get_noise_est (const dp_dll_state_t *state)
{
  return state->noise_ema;
}

double
dp_dll_get_window_noise (const dp_dll_state_t *state)
{
  /* The look's partials: aid_len under the symbol-period aid (segmented
     only; one segment looks once an epoch), else one. */
  const double looks = state->segments > 1 && state->sym_period > 0.0
                           ? (double)state->aid_len
                           : 1.0;
  return state->noise_ema * (double)state->sf * state->sps * state->seg_norm
         / looks;
}

uint64_t
dp_dll_get_lock_decisions (const dp_dll_state_t *state)
{
  return state->lock_n;
}

double
dp_dll_get_sample_snr (const dp_dll_state_t *state)
{
  if (state->lock_stat == 0.0)
    return 0.0;
  const double parts = state->segments > 1 && state->sym_period > 0.0
                           ? (double)state->aid_len
                           : 1.0;
  const double look
      = state->lock_stat * state->lock_stat / (2.0 * (double)state->n_looks)
        - 1.0;
  /* 49/64 of the signal over 5/6 of the noise, dp_dll_replica_word()'s. */
  const double kept = 147.0 / 160.0;
  return look / kept * (double)state->segments
         / (parts * (double)state->sf * state->sps);
}
