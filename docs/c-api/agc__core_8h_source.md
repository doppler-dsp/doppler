

# File agc\_core.h

[**File List**](files.md) **>** [**agc**](dir_da2fce83534b434d126c978bac57abe5.md) **>** [**agc\_core.h**](agc__core_8h.md)

[Go to the documentation of this file](agc__core_8h.md)


```C++

#ifndef DP_AGC_CORE_H
#define DP_AGC_CORE_H

#include "doppler/clib_common.h"
#include "doppler/jm_perf.h"
#include "doppler/dp_state.h"
#include "doppler/dp_tlm/dp_tlm_core.h"
#include "doppler/util/util_core.h"
#include <math.h>

#ifdef __cplusplus
extern "C"
{
#endif

#define DP_AGC_POWER_FLOOR 1e-30

#define DP_AGC_POWER_CEIL 2.3158417847463238e77

#define DP_AGC_DECIM_DEFAULT 8

#define DP_AGC_CLIP_DB_DEFAULT 120.0

  JM_FORCEINLINE double
  dp_agc_exp10_ (double v)
  {
    /* Bound BEFORE floor(): (int64_t) of a huge double is itself undefined,
       so the saturation cannot wait until the cast. */
    double z = dp_saturate (v * 3.321928094887362, /* z = v * log2(10) */
                         -1023.0, 1023.0, -1023.0);
    double zi = floor (z);
    double u = (z - zi) * 0.6931471805599453; /* frac(z) * ln2, [0, ln2) */
    /* 2^frac = e^u via 4th-order Taylor: 1 + u + u^2/2 + u^3/6 + u^4/24. */
    double f = 1.0
               + u
                     * (1.0
                        + u
                              * (0.5
                                 + u
                                       * (0.16666666666666666
                                          + u * 0.041666666666666664)));
    /* 2^floor(z): assemble the exponent field directly. */
    uint64_t bits = (uint64_t)((int64_t)zi + 1023) << 52;
    double pow2i;
    memcpy (&pow2i, &bits, sizeof pow2i);
    return pow2i * f;
  }

  JM_FORCEINLINE double
  dp_agc_log10_ (double p)
  {
    /* NaN to the CEILING: for a measured LEVEL, unknown must read loud, so
       the loop it feeds turns the gain down.  Same rule as DP_AGC_POWER_CEIL,
       stated the other way round from dp_agc_exp10_'s because this is a level
       and that is a gain. */
    p = dp_saturate (p, DP_AGC_POWER_FLOOR, DP_AGC_POWER_CEIL,
                     DP_AGC_POWER_CEIL);
    uint64_t bits;
    memcpy (&bits, &p, sizeof bits);
    int e = (int)((bits >> 52) & 0x7FF) - 1023; /* p = m * 2^e       */
    bits = (bits & 0x000FFFFFFFFFFFFFULL) | 0x3FF0000000000000ULL;
    double m;
    memcpy (&m, &bits, sizeof m); /* m in [1, 2)       */
    /* log2(m) = (2/ln2) * (t + t^3/3 + ...), t = (m-1)/(m+1) in [0,1/3]. */
    double t = (m - 1.0) / (m + 1.0);
    double log2m = 2.885390081777927 * t * (1.0 + t * t * 0.3333333333333333);
    return ((double)e + log2m) * 0.30102999566398120; /* * log10(2)      */
  }

#ifndef __cplusplus
  /* C only, with dp_agc_step(): both bodies use the C99 complex library,
     which C++ does not have (dp_complex.h, "From C++"). A C++ caller
     uses dp_agc_steps(). */
  JM_FORCEINLINE double
  dp_agc_power_ (float _Complex y)
  {
    double yr = (double)crealf (y), yi = (double)cimagf (y);
    return yr * yr + yi * yi;
  }
#endif /* !__cplusplus */

  typedef struct
  {
    dp_tlm_t *ctx;      
    int32_t   id_gain;  
    int32_t   id_level; 
  } dp_agc_tlm_t;

  typedef struct
  {
    double ref_db;  
    double loop_bw; 
    double alpha;   
    size_t decim;   
    double clip_db; 
    size_t gain_update_period;
    double gain_db; 
    double p_avg;
    double g_last;  
    size_t gain_phase; 
    float  clip_lin;   
    dp_agc_tlm_t tlm; 
  } dp_agc_state_t;

dp_agc_state_t *dp_agc_create(double ref_db, double loop_bw, double alpha);

void dp_agc_destroy(dp_agc_state_t *state);

void dp_agc_reset(dp_agc_state_t *state);

#ifndef __cplusplus
  JM_FORCEINLINE JM_HOT float _Complex
  dp_agc_step (dp_agc_state_t *state, float _Complex x)
  {
    /* Stage 1: linear-in-dB gain, held across the update period.  At the
     * start of each period (gain_phase == 0) refresh the linear gain from
     * the loop's command — the only exp10 on the gain path.  For the
     * default gain_update_period == 1 this runs every sample, so g_last is
     * always 10^(gain_db/20) and the path is the exact per-sample loop; for
     * P > 1 the gain is a zero-order hold and the exp10 is amortised over P.
     * g_last (= the gain actually applied this period) also seeds a
     * following dp_agc_steps() ramp and backs applied_gain_db. */
    size_t period = state->gain_update_period ? state->gain_update_period : 1;
    if (state->gain_phase == 0)
      state->g_last = dp_agc_exp10_ (state->gain_db * 0.05);
    float _Complex y = x * (float)state->g_last;

    /* Stage 2: power detector — runs every sample (cheap, no transcendental).
     * Instantaneous output power folded into the EMA p_avg += alpha*(p-p_avg)
     * exactly as the per-sample loop, so the detector trajectory is unchanged
     * by the period; only the loop-filter command below is decimated. */
    double p     = dp_agc_power_ (y);
    state->p_avg = dp_ema_step (
        state->p_avg,
        dp_saturate (p, 0.0, DP_AGC_POWER_CEIL, DP_AGC_POWER_CEIL),
        state->alpha);

    /* Stage 3: 1st-order loop filter — once per period.  Integrate the dB
     * error with step size period*4*loop_bw, so the integrator advances at
     * the same per-sample-equivalent rate it would running every sample (the
     * exp10/log10 — the floor keeps log10 finite during silence — and the
     * clip-level exp10 are amortised across the period). */
    if (++state->gain_phase >= period)
      {
        double meas_db
            = 10.0 * dp_agc_log10_ (state->p_avg + DP_AGC_POWER_FLOOR);
        state->gain_db
            += (double)period * 4.0 * state->loop_bw
               * (state->ref_db - meas_db);
        state->clip_lin = (float)dp_agc_exp10_ (state->clip_db * 0.05);
        state->gain_phase = 0;
        /* Telemetry tap — per gain-update event (already amortised by the
         * period), one branch when detached.  `meas_db` is the level the
         * detector believes it has BEFORE this update's correction, so the
         * pair reads as (command, what it was answering). */
        DP_TLM (state->tlm.ctx, state->tlm.id_gain, state->gain_db);
        DP_TLM (state->tlm.ctx, state->tlm.id_level, meas_db);
      }

    /* Output clip — square clip (I and Q independent) to the cached level,
     * via the shared util primitive.  Applied to the returned sample only;
     * the detector above used the unclipped y, so the loop is unaffected. */
    return dp_square_clip (y, state->clip_lin);
  }
  /* dp_agc_step() above is C only: see dp_agc_power_(). A plain comment, and
     here rather than above it, because its Doxygen is also the Python
     docstring. */
#endif /* !__cplusplus */

  void dp_agc_steps (dp_agc_state_t *state, const float _Complex *input,
                  float _Complex *output, size_t n);

double dp_agc_get_applied_gain_db(const dp_agc_state_t *state);

  size_t dp_agc_settling_samples (double loop_bw, double alpha,
                               double gain_err_db, double tol_db);

int dp_agc_set_telemetry(dp_agc_state_t *state, dp_tlm_t * tlm, const char * prefix, uint32_t decim);

  /* ── Serializable state (standard bytes interface; see dp_state.h) ──────────
   * Whole-struct POD snapshot (pointer-free); the loop integrator, detector EMA, and ramp memory resume exactly into an
   * identically-built instance.  The telemetry attachment is zeroed in
   * blobs and preserved across restore (DP_DEFINE_POD_STATE_TLM). */
#define DP_AGC_STATE_MAGIC DP_FOURCC ('A', 'G', 'C', ' ')
#define DP_AGC_STATE_VERSION 3u /* v3: telemetry attachment (zeroed in blob) */
  size_t dp_agc_state_bytes (const dp_agc_state_t *state);
  void    dp_agc_get_state (const dp_agc_state_t *state, void *blob);
  int     dp_agc_set_state (dp_agc_state_t *state, const void *blob);

size_t dp_settling_samples(double loop_bw, double alpha, double gain_err_db, double tol_db);
#ifdef __cplusplus
}
#endif

#endif /* AGC_CORE_H */
```


