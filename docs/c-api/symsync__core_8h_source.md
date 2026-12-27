

# File symsync\_core.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**symsync**](dir_f3bf1d4e9482041dff7e7824fe611ddf.md) **>** [**symsync\_core.h**](symsync__core_8h.md)

[Go to the documentation of this file](symsync__core_8h.md)


```C++

#ifndef DP_SYMSYNC_CORE_H
#define DP_SYMSYNC_CORE_H

#include "doppler/clib_common.h"
#include "doppler/dp_state.h"
#include "doppler/farrow/farrow_core.h"
#include "doppler/jm_perf.h"
#include "doppler/lockdet/lockdet_core.h"
#include "doppler/loop_filter/loop_filter_core.h"
#include "doppler/nco/nco_core.h"
#include "doppler/dp_tlm/dp_tlm_core.h"
#include "doppler/telemetry/telemetry_core.h"
#include "doppler/detection/detection_core.h"
#ifdef __cplusplus
extern "C"
{
#endif

  enum
  {
    DP_SYMSYNC_TED_GARDNER = 0, 
    DP_SYMSYNC_TED_DTTL    = 1  
  };

#define DP_SYMSYNC_LOCK_EPS 1e-12

#define DP_SYMSYNC_LOCK_BUDGET 1e-6

  typedef struct
  {
    dp_tlm_t *ctx;       
    int32_t   id_e;      
    int32_t   id_freq;   
    int32_t   id_rate;   
    int32_t   id_lock;   
    int32_t   id_locked; 
    dp_tlm_event_t symbol; 
  } dp_symsync_tlm_t;

  typedef struct
  {
    dp_nco_state_t         timing; 
    dp_farrow_state_t      farrow; 
    dp_loop_filter_state_t lf;     
    size_t              sps;    
    uint32_t      base_inc;     
    int           ted; 
    int           have_ontime;  
    float _Complex prev_ontime;  
    float _Complex mid;          
    double        bn;           
    double        zeta;         
    double        last_error;   
    double        rate_est;     
    double        pwr_avg;      
    /* ── lock detector (always on): tumbling-window block average ────── */
    double lock_sum;      
    size_t lock_count;    
    size_t avgs;          
    double lock_stat;     
    dp_lockdet_state_t lock; 
    dp_symsync_tlm_t   tlm;  
  } dp_symsync_state_t;

#ifndef __cplusplus
  /* C only: the body uses the C99 complex library, which C++ does not have
     (dp_complex.h, "From C++"). A C++ caller uses dp_symsync_steps(). */
  JM_FORCEINLINE double
  dp_gardner_ted (float _Complex mid, float _Complex diff)
  {
    return (double)(crealf (mid) * crealf (diff)
                    + cimagf (mid) * cimagf (diff));
  }
#endif /* !__cplusplus */

  enum
  {
    DP_SYMSYNC_PULSE_IANDD = 0, 
    DP_SYMSYNC_PULSE_RRC   = 1  
  };

  double dp_symsync_ted_slope (int ted, int pulse, double beta, size_t span);

#ifndef __cplusplus
  /* C only: the body uses the C99 complex library, which C++ does not have
     (dp_complex.h, "From C++"). A C++ caller uses dp_symsync_steps(). */
  JM_FORCEINLINE double
  dp_dttl_ted (float _Complex mid, float _Complex y, float _Complex prev)
  {
    double si = (crealf (y) >= 0.0f ? 1.0 : -1.0)
                - (crealf (prev) >= 0.0f ? 1.0 : -1.0);
    double sq = (cimagf (y) >= 0.0f ? 1.0 : -1.0)
                - (cimagf (prev) >= 0.0f ? 1.0 : -1.0);
    return (double)crealf (mid) * si + (double)cimagf (mid) * sq;
  }
#endif /* !__cplusplus */

#ifndef __cplusplus
  /* C only: the body uses the C99 complex library, which C++ does not have
     (dp_complex.h, "From C++"). A C++ caller uses dp_symsync_steps(). */
  JM_FORCEINLINE JM_HOT int
  dp_symsync_step_ted (dp_symsync_state_t *s, float _Complex x, float _Complex *y_out,
                    int ted)
  {
    const uint32_t HALF = 0x80000000u;
    dp_farrow_push (&s->farrow, x);
    uint32_t old    = s->timing.phase;
    uint64_t sum    = (uint64_t)old + s->timing.phase_inc;
    s->timing.phase = (uint32_t)sum;

    int wrapped = sum >> 32 != 0;
    int mid_evt = !wrapped && old < HALF && (uint32_t)sum >= HALF;
    if (!wrapped && !mid_evt)
      return 0;

    double inc = (double)s->timing.phase_inc;
    if (mid_evt)
      {
        float mu = (float)(1.0 - ((double)((uint32_t)sum - HALF)) / inc);
        s->mid   = dp_farrow_eval (&s->farrow, mu);
        return 0;
      }
    float         mu   = (float)(1.0 - (double)s->timing.phase / inc);
    float _Complex y    = dp_farrow_eval (&s->farrow, mu);
    int           emit = 0;
    if (s->have_ontime)
      {
        double num;
        if (ted == DP_SYMSYNC_TED_DTTL)
          num = dp_dttl_ted (s->mid, y, s->prev_ontime);
        else
          {
            float _Complex diff = y - s->prev_ontime;
            num                = dp_gardner_ted (s->mid, diff);
          }
        double inst_pwr
            = (double)(crealf (y) * crealf (y) + cimagf (y) * cimagf (y));
        s->pwr_avg += 0.01 * (inst_pwr - s->pwr_avg);
        double e       = num / (s->pwr_avg + 1e-6);
        s->last_error  = e;
        double control = dp_loop_filter_step (&s->lf, e);
        s->timing.phase_inc
            = (uint32_t)((double)s->base_inc * (1.0 + control));
        double inst = (double)s->sps / (1.0 + control);
        double lo_r = 0.5 * (double)s->sps, hi_r = 1.5 * (double)s->sps;
        if (inst < lo_r)
          inst = lo_r;
        else if (inst > hi_r)
          inst = hi_r;
        s->rate_est += 0.02 * (inst - s->rate_est);
        /* Lock statistic: lock_signal = 2*(|on-time|^2-|mid|^2)
         * /(|on-time|^2+|mid|^2), a Gardner-style eye-opening ratio (the
         * on-time sample vs. the mid-symbol/transition-gate sample already
         * used by the TED, reusing inst_pwr from above). Non-coherently
         * block-averaged over `avgs` looks before the decision, mirroring
         * dp_dll_state_t's lock_sum/lock_count/n_looks tumbling window (a
         * sliding window would break the verify-count independence
         * assumption the same way it would for the DLL -- see
         * dp_dll_configure_lock's derivation). See dp_symsync_configure_lock()
         * for how avgs/threshold are sized from (rolloff, esno_min, pfa,
         * pd). */
        float _Complex md = s->mid;
        double        mid_pwr
            = (double)(crealf (md) * crealf (md) + cimagf (md) * cimagf (md));
        double lock_signal = 2.0 * (inst_pwr - mid_pwr)
                             / (inst_pwr + mid_pwr + DP_SYMSYNC_LOCK_EPS);
        s->lock_sum += lock_signal;
        if (++s->lock_count >= s->avgs)
          {
            s->lock_stat = s->lock_sum / (double)s->avgs;
            (void)dp_lockdet_step (&s->lock, s->lock_stat);
            s->lock_sum   = 0.0;
            s->lock_count = 0;
          }
        *y_out = y;
        emit   = 1;
      }
    else
      s->have_ontime = 1;
    s->prev_ontime = y;
    return emit;
  }
#endif /* !__cplusplus */

  void dp_symsync_tlm_flush (const dp_symsync_state_t *s);

  void dp_symsync_tlm_step (dp_symsync_state_t *s, int symbol);

#ifndef __cplusplus
  /* C only: the body uses the C99 complex library, which C++ does not have
     (dp_complex.h, "From C++"). A C++ caller uses dp_symsync_steps(). */
  JM_FORCEINLINE JM_HOT int
  dp_symsync_step (dp_symsync_state_t *s, float _Complex x,
                   float _Complex     *y_out)
  {
    /* Two literal returns, so that a compiler sees that y_out is written
       whenever this returns 1, past the call between. */
    if (dp_symsync_step_ted (s, x, y_out, s->ted))
      {
        if (s->tlm.ctx)
          dp_symsync_tlm_step (s, 1);
        return 1;
      }
    if (s->tlm.ctx)
      dp_symsync_tlm_step (s, 0);
    return 0;
  }
#endif /* !__cplusplus */

  void dp_symsync_init (dp_symsync_state_t *s, size_t sps, double bn, double zeta,
                     int order, int ted);

  dp_symsync_state_t *dp_symsync_create (size_t sps, double bn, double zeta,
                                   int order, int ted);

  void dp_symsync_destroy (dp_symsync_state_t *state);

  void dp_symsync_reset (dp_symsync_state_t *state);

  size_t dp_symsync_steps_max_out (dp_symsync_state_t *state);

  size_t dp_symsync_steps (dp_symsync_state_t *state, const float _Complex *x,
                        size_t x_len, float _Complex *out, size_t max_out);

  int    dp_symsync_configure (dp_symsync_state_t *state, double bn, double zeta);
  double dp_symsync_get_bn (const dp_symsync_state_t *state);
  int    dp_symsync_set_bn (dp_symsync_state_t *state, double val);
  double dp_symsync_get_timing_error (const dp_symsync_state_t *state);
  double dp_symsync_get_rate (const dp_symsync_state_t *state);

  double dp_symsync_get_lock_stat (const dp_symsync_state_t *state);

  int dp_symsync_get_locked (const dp_symsync_state_t *state);

  int dp_symsync_configure_lock (dp_symsync_state_t *state, double rolloff,
                              double esno_min_db, double pfa, double pd);

  void dp_symsync_configure_lock_raw (dp_symsync_state_t *state, size_t avgs,
                                   double up_thresh, double down_thresh,
                                   uint32_t n_up, uint32_t n_down);

  int dp_symsync_set_telemetry (dp_symsync_state_t *state, dp_tlm_t *tlm,
                             const char *prefix, uint32_t decim);

  int dp_symsync_set_telemetry_on (dp_symsync_state_t *state, dp_tlm_t *tlm,
                                   const char *prefix, uint32_t decim,
                                   int enable);
/* ── Serializable state (standard bytes interface; see dp_state.h) ──────────
 * pointer-free composition: nco + farrow + loop_filter embedded by value
 * (all POD) + scalar timing state — a whole-struct snapshot. */
#define DP_SYMSYNC_STATE_MAGIC DP_FOURCC ('S', 'Y', 'N', 'C')
#define DP_SYMSYNC_STATE_VERSION                                              \
  7u /* v7: the telemetry attachment's event, zero in the blob (#4164);       \
      * v6: LockDet's stated rates (#4046); v5: block-averaged lock_signal    \
      * statistic (avgs/lock_sum/lock_count)                                  \
      */
  size_t dp_symsync_state_bytes (const dp_symsync_state_t *state);
  void   dp_symsync_get_state (const dp_symsync_state_t *state, void *blob);
  int    dp_symsync_set_state (dp_symsync_state_t *state, const void *blob);

#ifdef __cplusplus
}
#endif

#endif /* SYMSYNC_CORE_H */
```


