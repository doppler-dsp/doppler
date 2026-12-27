

# File ratesync\_core.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**ratesync**](dir_6debd7d9ad90888bb5b8a40a122d95e8.md) **>** [**ratesync\_core.h**](ratesync__core_8h.md)

[Go to the documentation of this file](ratesync__core_8h.md)


```C++

#ifndef DP_RATESYNC_CORE_H
#define DP_RATESYNC_CORE_H

#include "doppler/RateConverter/RateConverter_core.h"
#include "doppler/cic/cic_core.h"
#include "doppler/clib_common.h"
#include "doppler/dp_state.h"
#include "doppler/fir/fir_core.h"
#include "doppler/hbdecim/hbdecim_core.h"
#include "doppler/jm_perf.h"
#include "doppler/lockdet/lockdet_core.h"
#include "doppler/loop_filter/loop_filter_core.h"
#include "doppler/resamp/resamp_core.h"
#include "doppler/resample/resample_core.h"
#include "doppler/timing_est/timing_est_core.h"
#include "doppler/symsync/symsync_core.h" /* dp_gardner_ted / dp_dttl_ted — one TED, reused */
#include "doppler/dp_tlm/dp_tlm_core.h"
#include "doppler/telemetry/telemetry_core.h"
#include "doppler/pn/pn_core.h"
#include "doppler/nco/nco_core.h"

#ifdef __cplusplus
extern "C"
{
#endif

  enum
  {
    DP_RATESYNC_TED_GARDNER = 0, 
    DP_RATESYNC_TED_DTTL    = 1, 
    DP_RATESYNC_TED_DTTL_INPHASE
    = 2 
  };

  enum
  {
    DP_RATESYNC_PULSE_IANDD = DP_RC_PULSE_IANDD, 
    DP_RATESYNC_PULSE_RRC   = DP_RC_PULSE_RRC 
  };

#define DP_RATESYNC_MAX_M 8

#define DP_RATESYNC_LOCK_EPS 1e-12

#define DP_RATESYNC_LOCK_PFA 1e-3
#define DP_RATESYNC_LOCK_PD 0.9
#define DP_RATESYNC_LOCK_BUDGET 1e-6
#define DP_RATESYNC_LOCK_TRANS_AVGS 66u
#define DP_RATESYNC_LOCK_TRANS_THRESH 0.88

  typedef struct
  {
    dp_tlm_t *ctx;       
    int32_t   id_e;      
    int32_t   id_ctrl;   
    int32_t   id_rate;   
    int32_t   id_lock;   
    int32_t   id_locked; 
    int32_t   id_mu;     
    int32_t   id_prop;   
    int32_t   id_integ;  
    dp_tlm_event_t symbol; 
  } dp_ratesync_tlm_t;

  /* SSOT: enum=ratesync_lifecycle */
  typedef enum
  {
    DP_RATESYNC_ACQUIRING = 0, 
    DP_RATESYNC_TRACKING  = 1, 
    DP_RATESYNC_COASTING  = 2, 
  } dp_ratesync_lifecycle_t;

  typedef struct
  {
    dp_loop_filter_state_t lf; 
    /* ── config (restored by the owner's create(), never packed) ────── */
    double sps;        
    size_t m;          
    double term_rate;  
    size_t prime_taps; 
    const dp_resamp_state_t *term;
    double bn;         
    double zeta;       
    int    ted;        
    double ted_scale;
    int    acquires;   
    /* ── running state ──────────────────────────────────────────────── */
    int      state; 
    int      present;   
    int      had_lock;  
    uint32_t miss_run;  
    size_t   seed_left; 
    double ctrl;       
    double last_error; 
    double rate_est;   
    int    have_prev;  
    size_t prime_left; 
    size_t out_count;  
    float _Complex ring[DP_RATESYNC_MAX_M / 2 + 1];
    size_t        ring_n; 
    float _Complex prev_on; 
    /* ── lock detector (always on): tumbling-window block average ───── */
    double lock_sum;      
    size_t lock_count;    
    size_t avgs;          
    double lock_stat;     
    dp_lockdet_state_t lock; 
    /* ── has the rate settled (off unless configured) ───────────────── */
    int      settle_on;     
    size_t   settle_window; 
    double   settle_rate;   
    uint32_t settle_need;   
    uint32_t settle_run;    
    int      settle_sign;   
    int      settled;       
    dp_ratesync_tlm_t tlm; 
  } dp_ratesync_loop_t;

  typedef struct
  {
    dp_RateConverter_state_t *mf;   
    dp_ratesync_loop_t        loop; 
    /* ── config (restored by create(), never packed in a state blob) ── */
    int    pulse;      
    double beta;       
    size_t span;       
    size_t num_phases; 
    double delay;      
    double decim;      
    dp_timing_est_state_t *est; 
    /* ── acquisition (dp_ratesync_configure_acquisition(); in the blob) */
    size_t acq_symbols; 
    double acq_quality; 
    /* ── running state ──────────────────────────────────────────────── */
    uint64_t in_count;   
    uint64_t term_in;    
    uint64_t acq_origin; 
    int      acq_run;    
  } dp_ratesync_state_t;

  /* ------------------------------------------------------------------
   * The timing loop on its own (shared with the receivers)
   * ------------------------------------------------------------------ */

  void dp_ratesync_loop_init (dp_ratesync_loop_t *l, double sps, size_t m, double bn,
                           double zeta, int ted);

  void dp_ratesync_loop_set_cascade (dp_ratesync_loop_t *l, double term_rate,
                                  size_t prime_taps);

  void dp_ratesync_loop_bind_cascade (dp_ratesync_loop_t             *l,
                                   const dp_RateConverter_state_t *rc);

  void dp_ratesync_loop_reset (dp_ratesync_loop_t *l);

  void dp_ratesync_loop_set_acquisition (dp_ratesync_loop_t *l, int on);

  void dp_ratesync_loop_set_presence (dp_ratesync_loop_t *l, int present);

  int dp_ratesync_loop_seed (dp_ratesync_loop_t *l, double ahead, double rate,
                          int set_rate);


  void dp_ratesync_loop_decide (dp_ratesync_loop_t *l, int was, int now);

  static inline int
  dp_ratesync_loop_valid (const dp_ratesync_loop_t *l)
  {
    return l->state == DP_RATESYNC_TRACKING && !l->seed_left && l->lock.locked;
  }

  double dp_ratesync_loop_settle_time (const dp_ratesync_loop_t *l);

  int dp_ratesync_settle_rule (double bn, double zeta, size_t window,
                               double *max_rate, uint32_t *transitions);

  int dp_ratesync_loop_configure_settle (dp_ratesync_loop_t *l, int on,
                                         size_t window);

#ifndef __cplusplus
  JM_FORCEINLINE int
  dp_ratesync_loop_settle (dp_ratesync_loop_t *l, const float _Complex *y,
                           size_t n, int coasting)
  {
    if (!l->settle_on)
      return 0;
    const int ok = fabs (l->lf.integ) <= l->settle_rate;
    const int on = l->lock.locked && !coasting;
    if (!on)
      l->settle_run = 0, l->settled = 0;
    else if (!ok)
      l->settle_run = 0;
    for (size_t i = 0; i < n; i++)
      {
        const int sign = crealf (y[i]) < 0.0f ? -1 : 1;
        if (on && ok && l->settle_sign && sign != l->settle_sign
            && l->settle_run < l->settle_need)
          l->settle_run++;
        l->settle_sign = sign;
      }
    if (l->settle_run >= l->settle_need)
      l->settled = 1;
    return l->settled;
  }
#endif /* !__cplusplus */

  int dp_ratesync_loop_configure (dp_ratesync_loop_t *l, double bn,
                                  double zeta);

  void dp_ratesync_loop_configure_lock_raw (dp_ratesync_loop_t *l, size_t avgs,
                                         double up_thresh, double down_thresh,
                                         uint32_t n_up, uint32_t n_down);

  double dp_ratesync_loop_lock_interval (const dp_ratesync_loop_t *l);

  int dp_ratesync_loop_set_telemetry (dp_ratesync_loop_t *l, dp_tlm_t *tlm,
                                   const char *prefix, uint32_t decim);

  int dp_ratesync_loop_set_telemetry_on (dp_ratesync_loop_t *l, dp_tlm_t *tlm,
                                         const char *prefix, uint32_t decim,
                                         int enable);

#define DP_RATESYNC_TLM_COLS 8

  JM_FORCEINLINE void
  dp_ratesync_loop_tlm_row (const dp_ratesync_loop_t *l, double *v)
  {
    v[0] = l->last_error;
    v[1] = l->ctrl;
    v[2] = l->rate_est;
    v[3] = l->lock_stat;
    v[4] = l->lock.locked;
    /* The sampling phase this steering produced; 0 when the geometry was
       bound by hand and there is no stage to read. This word, converted
       after the kernel, stands for dp_resamp_get_ctrl_acc(), which would be a
       call for every symbol, watched or not. */
    v[5] = l->term ? l->term->ctrl_phase : 0u;
    v[6] = 0.0; /* .prop is made after the kernel */
    v[7] = l->lf.integ;
  }

  void dp_ratesync_loop_tlm_cols (const dp_ratesync_loop_t *l, int32_t *id,
                                  double *v, size_t stride, size_t n);

  void dp_ratesync_loop_tlm_flush (const dp_ratesync_loop_t *l);

/* ── Serializable state — the loop alone (nested by every owner) ───────────
 * Envelope, this loop's running scalars, then the loop filter's own
 * self-validating sub-blob. Config (sps/m/term_rate/prime_taps/bn/zeta) is
 * restored by the owner's create() and never packed. The detector (ted) is
 * packed as a reject key: a blob from a loop on the other detector is
 * refused, because every running field was settled under that detector. */
#define DP_RATESYNC_LOOP_STATE_MAGIC DP_FOURCC ('R', 'S', 'L', 'P')
#define DP_RATESYNC_LOOP_STATE_VERSION 6u /* v6: the settle test and its window, count and answer (#4098); v5: the lock's whole LockDet and its block length, so configure_lock_raw() survives (#2083, #4046); v4: the detector (ted), packed
                                        * as a reject key; v3: the
                                        * lifecycle (state,
                                        * presence, had_lock, miss_run,
                                        * seed_left); v2: the TED
                                        * normaliser is a construct-time
                                        * constant, so pwr_avg/pwr_seeded
                                        * are gone */

  size_t dp_ratesync_loop_state_bytes (const dp_ratesync_loop_t *l);
  void dp_ratesync_loop_get_state (const dp_ratesync_loop_t *l, void *blob);
  int dp_ratesync_loop_set_state (dp_ratesync_loop_t *l, const void *blob);

  /* ------------------------------------------------------------------
   * Lifecycle
   * ------------------------------------------------------------------ */

  int dp_ratesync_m_ok (size_t m);

  dp_ratesync_state_t *dp_ratesync_create (double sps, int pulse, double beta,
                                     size_t span, size_t m, size_t num_phases,
                                     double bn, double zeta, int ted);

  void dp_ratesync_destroy (dp_ratesync_state_t *state);

  void dp_ratesync_reset (dp_ratesync_state_t *state);

  void dp_ratesync_acquire_push (dp_ratesync_state_t *state, float _Complex x);

  /* ------------------------------------------------------------------
   * Execute
   * ------------------------------------------------------------------ */

#define DP_RATESYNC_FOLD_MAX 4u

  static inline double
  dp_ratesync_rate_bound (size_t m)
  {
    size_t b = m < DP_RATESYNC_FOLD_MAX ? m : DP_RATESYNC_FOLD_MAX;
    while (b & (b - 1))
      b &= b - 1; /* down to its highest power of two */
    return (double)b;
  }

#ifndef __cplusplus
  JM_FORCEINLINE double
  dp_dttl_inphase_ted (float _Complex mid, float _Complex y,
                       float _Complex prev)
  {
    double si = (crealf (y) >= 0.0f ? 1.0 : -1.0)
                - (crealf (prev) >= 0.0f ? 1.0 : -1.0);
    return (double)crealf (mid) * si;
  }
#endif

#ifndef __cplusplus
  /* C only: the body uses the C99 complex library, which C++ does not have
     (dp_complex.h, "From C++"). A C++ caller uses dp_ratesync_steps(). */
  JM_FORCEINLINE JM_HOT int
  dp_ratesync_loop_take_output (dp_ratesync_loop_t *s, float _Complex y,
                             float _Complex *y_out, int ted)
  {
    /* Newest-first ring: ring[0] is this output, ring[m/2] the gate. */
    const size_t half = s->m >> 1;
    for (size_t i = s->ring_n < half ? s->ring_n : half; i > 0; i--)
      s->ring[i] = s->ring[i - 1];
    s->ring[0] = y;
    if (s->ring_n <= half)
      s->ring_n++;

    /* A seed in progress. Its control is on the accumulator while the
       first m outputs after it are emitted (each sets the interval to the
       next), then the held rate returns; the loop stays open for m more,
       until the gate a strobe reads is past the stretch. Counted on every
       output, the ones the fill drops included: the terminal stage emitted
       them under the same control. */
    if (JM_UNLIKELY (s->seed_left) && --s->seed_left == s->m)
      s->ctrl = s->lf.integ * s->term_rate;

    if (s->prime_left)
      {
        /* The cascade is still filling: these outputs are the delay lines,
           not the signal. Drop them without advancing the strobe phase, so
           the first real strobe starts a clean count. */
        s->prime_left--;
        return 0;
      }

    size_t phase = s->out_count++ % s->m;
    if (phase != 0 || s->ring_n <= half)
      return 0; /* not a strobe, or the gate is not yet in the ring */

    const float _Complex on  = y;
    const float _Complex mid = s->ring[half];
    if (JM_UNLIKELY (s->state != DP_RATESYNC_TRACKING || s->seed_left))
      {
        /* Open: the symbol clock runs on at the rate the loop holds and
           the symbol is emitted, one a symbol period in every state. */
        s->have_prev = 1;
        s->prev_on   = on;
        *y_out       = on;
        return 1;
      }
    if (!s->have_prev)
      {
        s->have_prev = 1;
        s->prev_on   = on;
        return 0;
      }

    double num;
    if (ted == DP_RATESYNC_TED_DTTL)
      num = dp_dttl_ted (mid, on, s->prev_on);
    else if (ted == DP_RATESYNC_TED_DTTL_INPHASE)
      num = dp_dttl_inphase_ted (mid, on, s->prev_on);
    else
      num = dp_gardner_ted (mid, on - s->prev_on);

    double on_pwr
        = (double)(crealf (on) * crealf (on) + cimagf (on) * cimagf (on));
    double mid_pwr
        = (double)(crealf (mid) * crealf (mid) + cimagf (mid) * cimagf (mid));
    /* `ref` is the lock statistic's normaliser, and ONLY that — it is an
       instantaneous ratio, so it needs no averaging and cannot go stale. */
    double ref = on_pwr + mid_pwr;

    /* The detector's own slope, divided out by a construct-time reciprocal.
       Amplitude does not appear: it enters the raw error as A^2 (Gardner) or
       A^1 (DTTL), and a unity-gain matched cascade delivers the amplitude it
       was sent, so levelling the signal is an AGC's job upstream — not a
       running estimate inside the detector. Transition density does not
       appear either; it is data, and whatever slope it yields is the honest
       slope.
         What this replaces was a 1%-per-symbol average of |on|^2+|mid|^2.
       Two things were wrong with it. It is an A^2 quantity, so it was right
       for Gardner's amplitude law and left DTTL's gain proportional to 1/A —
       a 4x swing over a 4x level change, in the detector BPSK selects. And
       being an average, it lagged: seeded on the first post-prime strobe,
       which lands in the cascade's amplitude ramp, it ran the loop at up to
       thousands of times its designed gain for exactly the interval that
       decides acquisition. Measured, that wound the integrator past pull-in
       and cost 7000-25000 symbols to recover across a 0.3-symbol-wide band
       of initial offsets; with the lag gone that band acquires like every
       other offset, inside the first few lock decisions (the validation
       report's §2.4 measures the declare at each offset). */
    double e      = num * s->ted_scale;
    s->last_error = e;

    /* dp_loop_filter_step returns a correction in symbols per symbol; `ctrl` is
       a rate deviation the TERMINAL stage adds to its accumulator once per
       one of ITS OWN inputs — not once per cascade input. Those differ by the
       whole integer decimation in front, so scaling by the cascade rate m/sps
       under-drives the loop by exactly that factor (32x at sps=64 behind a
       CIC(32), which is why it could barely track).
         Over one symbol the terminal stage sees N = m/rate_term inputs, so
       the accumulator gains N*ctrl output periods = N*ctrl/m symbols; setting
       that equal to the requested correction gives ctrl = correction *
       rate_term, with no reference to sps or the decimation at all.
       e > 0 means the strobe is LATE and a positive ctrl advances it — the
       classic Gardner polarity. */
    s->ctrl = dp_loop_filter_step (&s->lf, e) * s->term_rate;

    /* Tracked samples/symbol from the loop INTEGRATOR, not the instantaneous
       control. The integrator is the rate memory (loop_filter_core.h: "kp*e
       is the instantaneous phase nudge"); feeding the noisy total through the
       convex 1/(1+integ) instead biases the estimate high by Jensen. Exact
       here: a loop tracking true sps settles at integ = sps/true - 1, so
       sps/(1 + integ) == true. */
    double inst = s->sps / (1.0 + s->lf.integ);
    double lo_r = 0.5 * s->sps, hi_r = 1.5 * s->sps;
    if (!(inst > lo_r))
      inst = lo_r;
    else if (inst > hi_r)
      inst = hi_r;
    s->rate_est = inst;

    /* Lock statistic: the Gardner eye-opening ratio
       2*(|on|^2 - |mid|^2)/(|on|^2 + |mid|^2) — an open eye means the on-time
       strobe carries the energy and the transition gate sits near zero.
       Block-averaged over `avgs` looks before the decision (a tumbling
       window, so verify counts stay independent), mirroring symsync/dll. */
    double lock_signal
        = 2.0 * (on_pwr - mid_pwr) / (ref + DP_RATESYNC_LOCK_EPS);
    int    looks       = 1;
    if (ted == DP_RATESYNC_TED_DTTL_INPHASE)
      {
        const double a = (double)crealf (on), b = (double)crealf (mid);
        looks       = (a < 0.0) != (crealf (s->prev_on) < 0.0f);
        lock_signal = 2.0 * (a * a - b * b)
                      / (a * a + b * b + DP_RATESYNC_LOCK_EPS);
      }
    if (looks)
      {
        s->lock_sum += lock_signal;
        s->lock_count++;
      }
    if (s->lock_count >= s->avgs)
      {
        s->lock_stat  = s->lock_sum / (double)s->avgs;
        const int was = s->lock.locked;
        const int now = dp_lockdet_step (&s->lock, s->lock_stat);
        s->lock_sum   = 0.0;
        s->lock_count = 0;
        if (JM_UNLIKELY (s->acquires))
          dp_ratesync_loop_decide (s, was, now);
      }

    s->prev_on = on;
    *y_out     = on;
    return 1;
  }
#endif /* !__cplusplus */

#ifndef __cplusplus
  /* C only: calls dp_ratesync_loop_take_output(), which is C only
     (dp_complex.h, "From C++"). A C++ caller uses dp_ratesync_steps(). */
  JM_FORCEINLINE JM_HOT int
  dp_ratesync_step_ted (dp_ratesync_state_t *s, float _Complex x,
                     float _Complex *y_out, int ted)
  {
    /* One input can complete MORE THAN ONE output period. It happens
       whenever the terminal stage's own rate is at or near 1.0 (a cascade
       like HB + Resampler(1.0), which is what an integer sps plans) and the
       control has pushed the accumulator over: that input emits two. Asking
       for only one silently DROPS the second, which permanently shifts the
       strobe parity and leaves the loop sliding — measured as `rate_est`
       walking monotonically away while the eye never opens. The
       single-symbol return of this function is correct because one input
       holds at most one on-time strobe: a strobe is every m-th output, so
       two need m + 1 outputs from one input, and one input yields at most
       ceil(rate + ctrl). The cascade's nominal rate is m/sps <= 1, but the
       control is unclamped, so create() bounds the steered rate on the
       converter at dp_ratesync_rate_bound(m) (ctrl_rate_max, doppler#3289):
       an acquisition transient steered past it is held there. */
    float _Complex ys[DP_RATESYNC_FOLD_MAX];
    int            n_pre = 0;
    size_t         n     = dp_RateConverter_execute_ctrl_push_tap (
        s->mf, x, s->loop.ctrl, ys, sizeof (ys) / sizeof (ys[0]), NULL,
        &n_pre);
    /* Where the stream is, for a seed: the inputs taken and the ones the
       terminal stage has been handed (dp_ratesync_seed()). */
    s->in_count++;
    s->term_in += (uint64_t)n_pre;
    int emitted = 0;
    for (size_t oi = 0; oi < n; oi++)
      emitted |= dp_ratesync_loop_take_output (&s->loop, ys[oi], y_out, ted);
    if (JM_UNLIKELY (s->loop.state != DP_RATESYNC_TRACKING))
      dp_ratesync_acquire_push (s, x);
    return emitted;
  }
#endif /* !__cplusplus */

  void dp_ratesync_tlm_step (dp_ratesync_state_t *s, int symbol);

#ifndef __cplusplus
  /* C only: calls dp_ratesync_loop_take_output(), which is C only
     (dp_complex.h, "From C++"). A C++ caller uses dp_ratesync_steps(). */
  JM_FORCEINLINE JM_HOT int
  dp_ratesync_step (dp_ratesync_state_t *s, float _Complex x, float _Complex *y_out)
  {
    /* Two literal returns, so that a compiler sees that y_out is written
       whenever this returns 1, past the call between. */
    if (dp_ratesync_step_ted (s, x, y_out, s->loop.ted))
      {
        if (JM_UNLIKELY (s->loop.tlm.ctx != NULL))
          dp_ratesync_tlm_step (s, 1);
        return 1;
      }
    if (JM_UNLIKELY (s->loop.tlm.ctx != NULL))
      dp_ratesync_tlm_step (s, 0);
    return 0;
  }
#endif /* !__cplusplus */

  size_t dp_ratesync_steps_max_out (dp_ratesync_state_t *state);

  size_t dp_ratesync_steps (dp_ratesync_state_t *state, const float _Complex *x,
                         size_t x_len, float _Complex *out, size_t max_out);

  /* ------------------------------------------------------------------
   * Properties / configuration
   * ------------------------------------------------------------------ */

  int    dp_ratesync_configure (dp_ratesync_state_t *state, double bn, double zeta);
  double dp_ratesync_get_bn (const dp_ratesync_state_t *state);
  double dp_ratesync_get_settle_time (const dp_ratesync_state_t *state);
  int    dp_ratesync_set_bn (dp_ratesync_state_t *state, double val);

  double dp_ratesync_get_timing_error (const dp_ratesync_state_t *state);

  double dp_ratesync_get_rate (const dp_ratesync_state_t *state);

  double dp_ratesync_get_ctrl (const dp_ratesync_state_t *state);

  double dp_ratesync_get_lock_stat (const dp_ratesync_state_t *state);

  double dp_ratesync_get_lock_interval (const dp_ratesync_state_t *state);

  int dp_ratesync_get_locked (const dp_ratesync_state_t *state);

  int dp_ratesync_get_valid (const dp_ratesync_state_t *state);

  int dp_ratesync_get_lifecycle (const dp_ratesync_state_t *state);

  int dp_ratesync_configure_acquisition (dp_ratesync_state_t *state,
                                      size_t symbols, double quality);

  int dp_ratesync_seed (dp_ratesync_state_t *state, double eye, double rate);

  int dp_ratesync_get_presence (const dp_ratesync_state_t *state);

  void dp_ratesync_set_presence (dp_ratesync_state_t *state, int val);

  int dp_ratesync_get_clipped (const dp_ratesync_state_t *state);

  void dp_ratesync_configure_lock_raw (dp_ratesync_state_t *state, size_t avgs,
                                    double up_thresh, double down_thresh,
                                    uint32_t n_up, uint32_t n_down);

  int dp_ratesync_set_telemetry (dp_ratesync_state_t *state, dp_tlm_t *tlm,
                              const char *prefix, uint32_t decim);

/* ── Serializable state (standard bytes interface; see dp_state.h) ─────────
 * A composition of exactly two children now that the timing loop is its own
 * struct: `[hdr][RateConverter][ratesync_loop]`, each self-validating. All of
 * this object's own running state moved into the loop's blob, so it packs no
 * scalars of its own; config (sps/pulse/beta/span/m/num_phases/bn/zeta/ted) is
 * restored by create() and never packed. */
#define DP_RATESYNC_STATE_MAGIC DP_FOURCC ('R', 'A', 'T', 'S')
#define DP_RATESYNC_STATE_VERSION 6u /* v6: the loop's child carries the settle test (#4098); v5: the loop's child packs its lock's configuration (#2083, #4046); v4: the loop's child packs its detector as a reject key; v3: the acquisition (its two settings, the stream counts, the estimator's child blob); v2: running state moved into the loop */

  size_t dp_ratesync_state_bytes (const dp_ratesync_state_t *state);
  void dp_ratesync_get_state (const dp_ratesync_state_t *state, void *blob);
  int dp_ratesync_set_state (dp_ratesync_state_t *state, const void *blob);

#ifdef __cplusplus
}
#endif

#endif /* RATESYNC_CORE_H */
```


