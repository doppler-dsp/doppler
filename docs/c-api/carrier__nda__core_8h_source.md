

# File carrier\_nda\_core.h

[**File List**](files.md) **>** [**carrier\_nda**](dir_6eb92e8a380cf8a945db661ecf671c65.md) **>** [**carrier\_nda\_core.h**](carrier__nda__core_8h.md)

[Go to the documentation of this file](carrier__nda__core_8h.md)


```C++

#ifndef DP_CARRIER_NDA_CORE_H
#define DP_CARRIER_NDA_CORE_H

#include "doppler/boxcar/boxcar_core.h"
#include "doppler/clib_common.h"
#include "doppler/dp_state.h"
#include "doppler/jm_perf.h"
#include "doppler/lo/lo_core.h"
#include "doppler/lockdet/lockdet_core.h"
#include "doppler/loop_filter/loop_filter_core.h"
#include "doppler/state_filter/state_filter_core.h"
#include "doppler/dp_tlm/dp_tlm_core.h"
#include <math.h>
#include "doppler/telemetry/telemetry_core.h"
#include "doppler/detection/detection_core.h"
#ifdef __cplusplus
extern "C"
{
#endif

#define DP_CARRIER_NDA_EPS 1e-12
#define DP_CARRIER_NDA_INV_2PI 0.15915494309189535 /* 1 / (2*pi) */
/* ── The lock statistic, and where its threshold comes from ──────────────
 *
 * `lock_signal = Re((z/|z|)^M)` -- the M-th power of a LIMITED sample. Both
 * outputs are limited now (the phase error kept the raw |z|^M weighting until
 * the detector was made to normalise by its own amplitude law), but the two
 * paths wanted it for different reasons: the phase error to keep the loop
 * gain out of the input's hands, the lock signal to be a detector you can put
 * a number on:
 *
 *   - **Bounded.** Each look is Re(e^{j M theta}) in [-1, 1], so the EMA is too.
 *     The raw form is unbounded and, at M = 8, |z|^8 on Gaussian noise gives it
 *     an sd of 137 per look against a value of 1.0 at lock.
 *   - **M-independent.** Under H0 (no carrier) theta is uniform, so
 *     Var[Re(e^{j M theta})] = 1/2 for EVERY M. One threshold is one Pfa at
 *     every constellation order -- which is the property that makes a single
 *     `lock_thresh` mean one thing, and which the unlimited statistic does not
 *     have at any scaling.
 *   - **Detectable.** Measured d' = (mu_H1 - mu_H0)/sd_H0 post-EMA, raw vs
 *     limited, at Es/N0 = 10 / 20 dB: BPSK 5.70/6.21 -> 7.95/8.75,
 *     QPSK 1.50/1.78 -> 5.81/8.47, 8PSK 0.02/0.04 -> 1.76/7.52. The limiter
 *     costs H1 (it discards the |z|^M boost at low SNR) and wins anyway,
 *     everywhere, because it cuts H0's variance by far more than it cuts H1.
 *     With the raw form only BPSK ever clears a 1e-3 Pfa, so no Pfa-derived
 *     threshold existed for M >= 4 at all.
 *
 * The chain, all three numbers derived rather than picked:
 *
 *   alpha  = det_ema_alpha(0.0, 15.9 dB) = 0.05  -> N_eff = (2-a)/a = 39 looks
 *   sd_H0  = sqrt(1/2 * alpha/(2-alpha))  = 0.1132   (analytic; measured 0.1132)
 *   thresh = eta * sd_H0, eta from the Pfa budget
 *
 * The shipped up-threshold of 0.5 is eta = 4.416, i.e. a per-look Pfa of
 * 5e-6 -- so the long-standing default turns out to BE the Pfa-derived value
 * once the statistic is M-independent. It was only ever meaningful at BPSK
 * before: the same 0.5 was eta = 0.9 at QPSK and eta = 0.02 at 8PSK. That
 * threshold lives in carrier_nda_core.c as CARRIER_NDA_LOCK_DEFAULT_UP and is
 * not visible from here, so read it back off a constructed instance rather
 * than assuming this paragraph -- which is what test_carrier_nda_core.c
 * section 15 does when it pins the chain.
 *
 * ── The verify count is NOT sized by that Pfa, and must not be ───────────
 *
 * Everything above sizes a PER-LOOK threshold, and compounding it over n_up
 * consecutive looks assumes those looks are independent. They are not. The
 * EMA above has N_eff = 39, so its output stays correlated for roughly that
 * many samples, and this detector steps once per sample -- a verify count
 * shorter than N_eff is counting one look several times. Measured directly
 * against a noise-only input: n_up = 8, the value the composing receiver uses
 * on this same statistic, false-locked 4 trials in 30; n_up = 64 was the
 * smallest count clean over 300. The shipped default is 64, and 64 > N_eff is
 * the reason it holds rather than a coincidence -- carrier_nda_core.c carries
 * the full trial table. Anyone retuning DP_CARRIER_NDA_LOCK_ALPHA moves N_eff
 * and therefore the floor under n_up. See `docs/design/lock-detect.md` section
 * 3, which owns this failure mode across every detector in the tree.
 */
#define DP_CARRIER_NDA_LOCK_ALPHA 0.05
#define DP_CARRIER_NDA_LOCK_NORM_SD 0.11322770341445956

#define DP_CARRIER_NDA_DISC_SLOPE 2.0

JM_FORCEINLINE double
dp_carrier_nda_loop_error (double pe)
{
  return pe / DP_CARRIER_NDA_DISC_SLOPE;
}

#define DP_CARRIER_NDA_DEN_LIMITER 0
#define DP_CARRIER_NDA_DEN_AVERAGED 1
#define DP_CARRIER_NDA_DEN_UNIT 2
#define DP_CARRIER_NDA_DEN_STEP 13.815510557964274
#define DP_CARRIER_NDA_BACK_BN 5.0
#define DP_CARRIER_NDA_BLOCK_MAX_LEN 10000000u

  typedef struct
  {
    dp_tlm_t *ctx;       
    int32_t   id_lock;   
    int32_t   id_e;      
    int32_t   id_freq;   
    int32_t   id_locked; 
    int32_t   id_nco;    
    int32_t   id_rate;   
    int32_t   id_rate_held; 
    dp_tlm_event_t update; 
  } dp_carrier_nda_tlm_t;

  typedef struct
  {
    dp_lo_state_t          nco; 
    dp_loop_filter_state_t lf;  
    size_t              sps; 
    int                 m;   
    int                 n;   
    size_t arm_len;          
    double seed_norm_freq;   
    double bn;               
    double zeta;             
    dp_boxcar_state_t arm;      
    double         lock;     
    double         last_error; 
    double          ctl_cyc; 
    dp_lockdet_state_t lockdet; 
    /* The composer's options (all off by default; see "Options for a
       composer" at the top). */
    double t_upd;     
    double den_alpha; 
    double den_gamma; 
    double pow_avg;   
    double pow_n;     
    int32_t  den;     
    uint32_t blk_len; 
    uint32_t blk_n;   
    uint32_t held_blk_n; 
    uint32_t held;    
    uint32_t coast;   
    double   blk_thr; 
    double   blk_pfa; 
    double   blk_num; 
    double   blk_den; 
    /* The hold point: what an update writes, as dp_carrier_nda_hold_here()
       found it. Zero until then. */
    double held_integ;   
    double held_pow_avg; 
    double held_pow_n;   
    double held_blk_num; 
    double held_blk_den; 
    double held_lock;    
    double held_error;   
    dp_carrier_nda_tlm_t
        tlm; 
    /* The third order, at the end so that the second-order loop's layout does
       not move. */
    dp_state_filter_state_t sf; 
    int32_t  order;  
    uint32_t back_n; 
  } dp_carrier_nda_state_t;


#ifndef __cplusplus
  JM_FORCEINLINE int
  dp_carrier_nda_block_step (float _Complex z, uint32_t len, uint32_t *n,
                          double *num, double *den, double *ratio)
  {
    const double i = (double)crealf (z), q = (double)cimagf (z);
    *num += i * i - q * q;
    *den += i * i + q * q;
    if (++*n < len)
      return 0;
    *ratio = *den > 0.0 ? *num / *den : 0.0;
    *n     = 0;
    *num = *den = 0.0;
    return 1;
  }
#endif /* !__cplusplus */

#ifndef __cplusplus
  /* C only: the body uses the C99 complex library, which C++ does not have
     (dp_complex.h, "From C++"). A C++ caller uses dp_carrier_nda_steps(). */
  JM_FORCEINLINE void
  dp_carrier_nda_disc (float _Complex z, int m, double *pe, double *lock)
  {
    /* BOTH outputs normalise by the detector's OWN amplitude law, |z|^M.
     *
     * A discriminator's raw output is the phase error multiplied by things it
     * did not choose, and amplitude is the largest of them: Im(z^M) scales as
     * A^M, so a 2x level error is 4x loop gain at BPSK and 256x at 8PSK. Only
     * the detector can divide that out, and it can do it exactly -- |z|^M is a
     * power of p for every M supported here, so it costs one divide and no
     * sqrt. This is the same rule the timing detector follows (a TED
     * normalises by its own slope, dp_symsync_ted_slope()), applied to its
     * sibling.
     *
     * At |z| = 1 this is identical to the un-normalised form, so the S-curve
     * slope -- and with it the meaning of bn -- is unchanged from when an
     * upstream AGC was manufacturing that condition. What changes is that it
     * no longer HAS to be manufactured: an AGC ahead of this detector existed
     * only to make |z| = 1 true, and a receiver now needs exactly one AGC,
     * for its own signal path, not one per detector.
     *
     * DIVIDE ONCE, AT THE FIRST SQUARING -- not once per M at the end. The
     * pair (Re(z^2), Im(z^2))/p IS the unit vector (z/|z|)^2, and every later
     * squaring of a unit vector is a unit vector, so after that one divide
     * nothing in this function ever exceeds 1 in magnitude. Dividing at the
     * end instead means forming |z|^M explicitly, and BOTH ends of that
     * overflow the float range the AGC used to keep us away from: measured on
     * the |z|^8 form, M = 8 returned exactly 0 below |z| = 0.032 (the eps
     * guard, applied to |z|^8, trips at 1e-12^(1/8)) and NaN at |z| = 1e5
     * (|z|^8 = 1e40 > FLT_MAX, then inf/inf) -- and a NaN here poisons the
     * loop filter and the NCO permanently. With the divide hoisted, the guard
     * is on p alone and means the same thing at every M, and the outputs are
     * scale-invariant from 1e-5 to 1e15 (max 6.5e-7 relative, at M = 8 and
     * the top of that range). At |z| = 1 the
     * two forms agree to 1.8e-7 over a full phase sweep, so the S-curve slope
     * -- and with it the meaning of bn -- is unchanged either way.
     *
     * The cascade runs in float: the unit-magnitude intermediates are all
     * O(1) and float's ~1e-7 relative error is far below what the loop
     * tolerates. Keeping it in float avoids the float->double conversions on
     * this loop-carried critical path; only the two outputs (which feed the
     * double loop filter) promote. */
    float i = crealf (z);    /* raw I, any scale */
    float q = cimagf (z);    /* raw Q            */
    float p = i * i + q * q; /* |z|^2            */
    /* Written !(p > eps) so a NaN input yields zero rather than a NaN error
       fed to the loop filter. */
    if (!(p > DP_CARRIER_NDA_EPS))
      {
        *pe = *lock = 0.0;
        return;
      }
    float rp = 1.0f / p;
    float bl = (i * i - q * q) * rp; /* Re((z/|z|)^2) */
    float be = (2.0f * i * q) * rp;  /* Im((z/|z|)^2) */
    if (m == 2)
      {
        *pe   = be; /* Im((z/|z|)^2) */
        *lock = bl; /* Re((z/|z|)^2) */
        return;
      }
    float ql = bl * bl - be * be; /* Re((z/|z|)^4)     */
    float qe = be * bl;           /* Im((z/|z|)^4) / 2 */
    if (m == 4)
      {
        *pe   = qe;
        *lock = ql;
        return;
      }
    /* Im((z/|z|)^8) / 4. */
    float pe8 = qe * ql;
    /* Re(u^8) = Re(u^4)^2 - Im(u^4)^2, and `qe` is HALF of Im(u^4) -- that
     * half being the deliberate {1, 1/2, 1/4} phase-error scaling which
     * equalises the S-curve slope across M. So reconstructing Re(u^8) from it
     * needs the 2 squared back: ql*ql - (2*qe)^2. Without the 4 the statistic
     * is Re(u^4)^2 - Im(u^4)^2/4, which is NOT Re(u^8) and, unlike it, is not
     * zero-mean on noise -- E[Re(u^4)^2] = E[Im(u^4)^2] for circular noise, so
     * the shortfall leaves a positive residual of (3/4)E[Im(u^4)^2]. Measured
     * on unit-power complex Gaussian noise, 4e5 samples: mean +8.94 without
     * the 4, -0.11 with it (and bit-identical to Re(z^8) computed directly).
     * The value AT LOCK is +1.0000 either way, which is why this hid: it
     * corrupted only the noise-only tail, i.e. exactly the false-alarm
     * behaviour a lock detector is thresholded on. */
    *pe   = pe8;                      /* Im((z/|z|)^8) / 4 */
    *lock = ql * ql - 4.0f * qe * qe; /* Re((z/|z|)^8)     */
  }
#endif /* !__cplusplus */

  void dp_carrier_nda_init (dp_carrier_nda_state_t *s, double bn, double zeta,
                         double init_norm_freq, size_t sps, int n, int m);

#ifndef __cplusplus
  /* C only: the body uses the C99 complex library, which C++ does not have
     (dp_complex.h, "From C++"). A C++ caller uses dp_carrier_nda_steps(). */
  JM_FORCEINLINE JM_HOT float _Complex
  dp_carrier_nda_wipeoff (dp_carrier_nda_state_t *s, float _Complex x)
  {
    /* De-rotate through the NCO's control port: the LO advances by its centre
     * frequency (phase_inc) plus the loop's last control (ctl_cyc, set by
     * dp_carrier_nda_steer). The LO owns the phase accumulation and scaling.
     * */
    return x * conjf (dp_lo_step_ctrl (&s->nco, s->ctl_cyc));
  }
#endif /* !__cplusplus */

#ifndef __cplusplus
  /* C only: the body uses the C99 complex library, which C++ does not have
     (dp_complex.h, "From C++"). A C++ caller uses dp_carrier_nda_steps(). */
  JM_FORCEINLINE JM_HOT int
  dp_carrier_nda_arm_step (dp_carrier_nda_state_t *s, float _Complex d, double *pe,
                        double *lock)
  {
    /* Slide the boxcar moving average by one sample (unit gain — pure I/Q
     * average) and discriminate it directly. There is no AGC on this path and
     * none is wanted: dp_carrier_nda_disc normalises by its own amplitude law,
     * so the loop gain is already amplitude-invariant and a second level loop
     * in series would only add its own transient to correct. */
    dp_carrier_nda_disc (dp_boxcar_step (&s->arm, d), s->m, pe, lock);
    return 1;
  }
#endif /* !__cplusplus */

  /* Documented at its own place below; dp_carrier_nda_update() calls it. */
  void dp_carrier_nda_hold (dp_carrier_nda_state_t *state);

  JM_FORCEINLINE JM_HOT void
  dp_carrier_nda_steer_at (dp_carrier_nda_state_t *s, double pe, int order)
  {
    s->last_error = pe;
    if (order == 3)
      {
        const double e
            = dp_carrier_nda_loop_error (pe) * DP_CARRIER_NDA_INV_2PI;
        if (s->back_n
            && (s->lockdet.locked
                || (double)(s->back_n - 1u) * s->bn >= DP_CARRIER_NDA_BACK_BN))
          s->back_n = 0u;
        if (s->back_n)
          {
            s->back_n++;
            s->ctl_cyc = dp_state_filter_step_held (&s->sf, e) / s->t_upd;
          }
        else
          s->ctl_cyc = dp_state_filter_step (&s->sf, e) / s->t_upd;
        return;
      }
    /* The PI loop filter output (integ + kp*pe) is the NCO frequency command.
     * config_loop folds the rad->cycle constant (1/2*pi) into kp/ki, so the
     * output is already in cycles/sample — store it directly as the control
     * the next wipeoff feeds to the LO's control port (no per-sample
     * conversion). The LO does the cycles->phase scaling and phase
     * accumulation, so the loop never touches the integer phase. The loop
     * filter is init'd with t = 1 (the MA arm updates every sample), so bn is
     * cycles/sample and n-invariant — n only sets the window length. lf.integ
     * is thus the carrier frequency correction in cycles/sample (read back by
     * dp_carrier_nda_get_norm_freq). */
    s->ctl_cyc = dp_loop_filter_step (&s->lf, dp_carrier_nda_loop_error (pe))
                 / s->t_upd;
  }

  JM_FORCEINLINE JM_HOT void
  dp_carrier_nda_steer (dp_carrier_nda_state_t *s, double pe)
  {
    dp_carrier_nda_steer_at (s, pe, s->order);
  }

#ifndef __cplusplus
  JM_FORCEINLINE JM_HOT void
  dp_carrier_nda_update_at (dp_carrier_nda_state_t *s, float _Complex z,
                            double noise_pw, int order)
  {
    if (s->coast)
      {
        if (order == 3)
          dp_carrier_nda_hold (s);
        return;
      }
    double pe, lk;
    dp_carrier_nda_disc (z, s->m, &pe, &lk);
    if (s->den != DP_CARRIER_NDA_DEN_LIMITER)
      {
        /* M = 2 only (set_denominator refuses the rest): Im(z^2) = 2IQ over
           the average power, or over the average less the noise, clamped
           between the design point's signal share and the average itself.
           Formed in double: the products are of the caller's scale. */
        const double i = (double)crealf (z), q = (double)cimagf (z);
        const double p = i * i + q * q;
        s->pow_n += 1.0;
        const double w = 1.0 / s->pow_n > s->den_alpha ? 1.0 / s->pow_n
                                                       : s->den_alpha;
        s->pow_avg += w * (p - s->pow_avg);
        double a2 = s->pow_avg;
        if (s->den == DP_CARRIER_NDA_DEN_UNIT)
          {
            const double lo = s->pow_avg * s->den_gamma / (s->den_gamma + 1.0);
            a2              = s->pow_avg - noise_pw;
            a2              = a2 < lo ? lo : a2 > s->pow_avg ? s->pow_avg : a2;
          }
        /* Never under the update's own power over DP_CARRIER_NDA_DEN_STEP, so
           |pe| <= |z|^2 / a2 <= DP_CARRIER_NDA_DEN_STEP whatever the average
           lags. */
        if (a2 < p / DP_CARRIER_NDA_DEN_STEP)
          a2 = p / DP_CARRIER_NDA_DEN_STEP;
        pe = a2 > 0.0 ? 2.0 * i * q / a2 : 0.0;
      }
    if (s->blk_len)
      {
        if (dp_carrier_nda_block_step (z, s->blk_len, &s->blk_n, &s->blk_num,
                                    &s->blk_den, &s->lock))
          (void)dp_lockdet_step (&s->lockdet, s->lock);
      }
    else
      {
        s->lock += DP_CARRIER_NDA_LOCK_ALPHA * (lk - s->lock);
        (void)dp_lockdet_step (&s->lockdet, s->lock);
      }
    dp_carrier_nda_steer_at (s, pe, order);
  }
#endif /* !__cplusplus */

#ifndef __cplusplus
  JM_FORCEINLINE JM_HOT void
  dp_carrier_nda_update (dp_carrier_nda_state_t *s, float _Complex z,
                      double noise_pw)
  {
    dp_carrier_nda_update_at (s, z, noise_pw, s->order);
  }
#endif /* !__cplusplus */

  dp_carrier_nda_state_t *dp_carrier_nda_create (double bn, double zeta,
                                           double init_norm_freq, size_t sps,
                                           int n, int m);

  void dp_carrier_nda_destroy (dp_carrier_nda_state_t *state);

  void dp_carrier_nda_reset (dp_carrier_nda_state_t *state);

#define DP_CARRIER_NDA_TLM_COLS 7

  JM_FORCEINLINE void
  dp_carrier_nda_tlm_row (const dp_carrier_nda_state_t *s, double *v)
  {
    v[0] = s->lock;
    v[1] = s->last_error;
    v[2] = s->order == 3 ? s->sf.integ : s->lf.integ;
    v[3] = s->lockdet.locked;
    v[4] = s->ctl_cyc;
    v[5] = s->sf.rate;
    v[6] = s->sf.rate_avg;
  }

  void dp_carrier_nda_tlm_cols (const dp_carrier_nda_state_t *s, int32_t *id,
                                double *v, size_t stride, size_t n);

  void dp_carrier_nda_tlm_flush (const dp_carrier_nda_state_t *s);

  int dp_carrier_nda_set_telemetry (dp_carrier_nda_state_t *state, dp_tlm_t *tlm,
                                 const char *prefix, uint32_t decim);

  int dp_carrier_nda_set_telemetry_on (dp_carrier_nda_state_t *state,
                                       dp_tlm_t *tlm, const char *prefix,
                                       uint32_t decim, int enable);

  void dp_carrier_nda_configure_lock (dp_carrier_nda_state_t *state,
                                   double up_thresh, double down_thresh,
                                   uint32_t n_up, uint32_t n_down);

  int dp_carrier_nda_get_locked (const dp_carrier_nda_state_t *state);

  int dp_carrier_nda_set_update_period (dp_carrier_nda_state_t *state,
                                        double                  t_upd);

  int dp_carrier_nda_set_denominator (dp_carrier_nda_state_t *state,
                                      double alpha, double gamma_d);

  int dp_carrier_nda_set_block_lock (dp_carrier_nda_state_t *state,
                                     uint32_t len, double pfa, uint32_t n_up,
                                     uint32_t n_down);

  double dp_carrier_nda_get_block_thresh (const dp_carrier_nda_state_t *state);

  double dp_carrier_nda_get_lock_interval (const dp_carrier_nda_state_t *state);

  double dp_carrier_nda_settle_time (const dp_carrier_nda_state_t *state,
                                     double delay);

  double dp_carrier_nda_get_settle_time (const dp_carrier_nda_state_t *state);

  dp_lockdet_rule_t
  dp_carrier_nda_get_lock_rule (const dp_carrier_nda_state_t *state);

  void dp_carrier_nda_hold (dp_carrier_nda_state_t *state);

  void dp_carrier_nda_hold_here (dp_carrier_nda_state_t *state);

  void dp_carrier_nda_set_coast (dp_carrier_nda_state_t *state, int coast);

  int dp_carrier_nda_set_order (dp_carrier_nda_state_t *state, int order,
                                double bn);

  int dp_carrier_nda_get_order (const dp_carrier_nda_state_t *state);

  int dp_carrier_nda_set_norm_rate (dp_carrier_nda_state_t *state, double val);

  double dp_carrier_nda_get_norm_rate (const dp_carrier_nda_state_t *state);

#define DP_CARRIER_NDA_START_RATE 0.1
#define DP_CARRIER_NDA_START_FREQ 0.38

  double dp_carrier_nda_start_share (double bn, double rate, double freq);

#define DP_CARRIER_NDA_HOLD_SHARE 0.5

  double dp_carrier_nda_max_norm_rate (const dp_carrier_nda_state_t *state,
                                       double slope);

  double dp_carrier_nda_rest_phase (const dp_carrier_nda_state_t *state,
                                    double rate, double slope);

  int dp_carrier_nda_set_rate_average (dp_carrier_nda_state_t *state,
                                       double                  t_avg);

  void dp_carrier_nda_wipeoff_block (dp_carrier_nda_state_t *state,
                                     const float _Complex *x, size_t n,
                                     float _Complex *out);

  double dp_carrier_nda_get_nco_phase_ahead (const dp_carrier_nda_state_t *state,
                                             size_t ahead);

/* ── Serializable state (standard bytes interface; see dp_state.h) ──────────
 * Pointer-free POD struct, so a whole-struct snapshot resumes the loop
 * exactly.
 */
#define DP_CARRIER_NDA_STATE_MAGIC DP_FOURCC ('C', 'N', 'D', 'A')
#define DP_CARRIER_NDA_STATE_VERSION                                          \
  10u /* v10: the telemetry attachment's event, zero in the blob (#4164); v9: the third order (#4145); v8: the hold point (#4098); v7: LockDet's stated rates (#4046); v6: the update period, the        \
        denominator, the block lock and their running sums; v5: the arm AGC                                                \
        is gone -- dp_carrier_nda_disc                                        \
        \ normalises by its own |z|^M (gh-657) */

  size_t dp_carrier_nda_state_bytes (const dp_carrier_nda_state_t *state);
  void dp_carrier_nda_get_state (const dp_carrier_nda_state_t *state, void *blob);
  int dp_carrier_nda_set_state (dp_carrier_nda_state_t *state, const void *blob);

  size_t dp_carrier_nda_steps_max_out (dp_carrier_nda_state_t *state);

  size_t dp_carrier_nda_steps (dp_carrier_nda_state_t *state, const float _Complex *x,
                            size_t x_len, float _Complex *out, size_t max_out);
  double dp_carrier_nda_get_norm_freq (const dp_carrier_nda_state_t *state);
  double dp_carrier_nda_get_nco_freq (const dp_carrier_nda_state_t *state);
  void   dp_carrier_nda_set_norm_freq (dp_carrier_nda_state_t *state, double val);
  double dp_carrier_nda_get_lock (const dp_carrier_nda_state_t *state);
  double dp_carrier_nda_get_last_error (const dp_carrier_nda_state_t *state);
  double dp_carrier_nda_get_bn (const dp_carrier_nda_state_t *state);
  int    dp_carrier_nda_set_bn (dp_carrier_nda_state_t *state, double val);
  int    dp_carrier_nda_get_m (const dp_carrier_nda_state_t *state);
  int    dp_carrier_nda_get_n (const dp_carrier_nda_state_t *state);
  size_t dp_carrier_nda_get_sps (const dp_carrier_nda_state_t *state);
#ifdef __cplusplus
}
#endif

#endif /* CARRIER_NDA_CORE_H */
```


