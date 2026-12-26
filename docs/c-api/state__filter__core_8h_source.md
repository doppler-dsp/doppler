

# File state\_filter\_core.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**state\_filter**](dir_f99952e39f9637fbb70decda0be42187.md) **>** [**state\_filter\_core.h**](state__filter__core_8h.md)

[Go to the documentation of this file](state__filter__core_8h.md)


```C++

#ifndef DP_STATE_FILTER_CORE_H
#define DP_STATE_FILTER_CORE_H

#include "doppler/clib_common.h"
#include "doppler/dp_state.h"
#include <stdbool.h>
#include "doppler/jm_perf.h"
#ifdef __cplusplus
extern "C"
{
#endif

#define DP_STATE_FILTER_SHAPE_A 2.0
#define DP_STATE_FILTER_SHAPE_B 2.0

#define DP_STATE_FILTER_K_MIN 0.5
#define DP_STATE_FILTER_K_MAX 2.0
#define DP_STATE_FILTER_DELAY_MAX 2.0
#define DP_STATE_FILTER_BNT_MAX 0.12

#define DP_STATE_FILTER_BNT_MIN 1e-30

#define DP_STATE_FILTER_DELAY_LIMIT 4.0

#define DP_STATE_FILTER_SETTLE_MAX 1e6

typedef struct
{
  double kp;    
  double ki;    
  double kr;    
  double integ; 
  double rate;  
  double bn;    
  double t;     
  double rate_avg;   
  double g_avg;      
  double t_avg;      
  double held_integ; 
  double held_rate;  
  double w_avg;      
  double held_w;     
} dp_state_filter_state_t;

int dp_state_filter_params_ok (double bn, double t);

void dp_state_filter_init (dp_state_filter_state_t *state, double bn,
                           double t);

int dp_state_filter_state_ok (const dp_state_filter_state_t *s);

dp_state_filter_state_t *dp_state_filter_create (double bn, double t);

const char *dp_state_filter_params_why (double bn, double t);

dp_state_filter_state_t *dp_state_filter_create_why (double bn, double t,
                                                     const char **why);

void dp_state_filter_destroy (dp_state_filter_state_t *state);

int dp_state_filter_configure (dp_state_filter_state_t *state, double bn,
                               double t);

void dp_state_filter_reset (dp_state_filter_state_t *state);

void dp_state_filter_seed (dp_state_filter_state_t *state, double integ,
                           double rate);

int dp_state_filter_set_rate_average (dp_state_filter_state_t *state,
                                      double t_avg);

void dp_state_filter_mark (dp_state_filter_state_t *state);

double dp_state_filter_coast (dp_state_filter_state_t *state);

void dp_state_filter_to_mark (dp_state_filter_state_t *state);

double dp_state_filter_coast_noise (const dp_state_filter_state_t *state,
                                    double s, size_t n, double s_d, size_t d);

double dp_state_filter_coast_lag (const dp_state_filter_state_t *state,
                                  double j, size_t n);

int dp_state_filter_loop_stable (int order, double kp, double ki, double kr,
                                 double delay, double gain);

double dp_state_filter_loop_bandwidth (int order, double kp, double ki,
                                       double kr, double delay, double gain);

typedef struct
{
  double gain_low;  
  double gain_high; 
  double phase_deg; 
  double delay;     
} dp_state_filter_margins_t;

dp_state_filter_margins_t dp_state_filter_loop_margins (int order, double kp,
                                                        double ki, double kr,
                                                        double delay);

double dp_state_filter_steady_error (int order, double ki, double kr,
                                     int input_order, double x);

double dp_state_filter_loop_settle_time (int order, double kp, double ki,
                                         double kr, double delay, double eps);

double dp_state_filter_settle_time (const dp_state_filter_state_t *state,
                                    double delay, double eps);

bool dp_state_filter_stable (const dp_state_filter_state_t *state,
                             double delay, double gain);

dp_state_filter_margins_t
dp_state_filter_margins (const dp_state_filter_state_t *state, double delay);

double dp_state_filter_bandwidth (const dp_state_filter_state_t *state,
                                  double delay, double gain);

/* ── Serializable state (standard bytes interface; see dp_state.h) ────────
 * The envelope, a flavor u32, a pad u32, then the struct's fourteen doubles in
 * its order: kp ki kr integ rate bn t rate_avg g_avg t_avg held_integ
 * held_rate w_avg held_w. The pad word is written 0 and a blob with any other
 * value is refused, so it stays free to carry something later. The flavor word
 * is a reject key: 0 is the fixed-gain filter, and a blob of any other
 * flavor is refused, so a second flavor can add its own payload under the
 * same version.
 */
#define DP_STATE_FILTER_STATE_MAGIC DP_FOURCC ('S', 'F', 'L', 'T')
#define DP_STATE_FILTER_STATE_VERSION 3u /* v3: the average's start */

size_t dp_state_filter_state_bytes (const dp_state_filter_state_t *state);
void dp_state_filter_get_state (const dp_state_filter_state_t *state,
                                void *blob);
int dp_state_filter_set_state (dp_state_filter_state_t *state,
                               const void *blob);

JM_FORCEINLINE JM_HOT double
dp_state_filter_step (dp_state_filter_state_t *state, double x)
{
  state->rate += state->kr * x;
  state->integ += state->rate + state->ki * x;
  state->rate_avg += state->w_avg * (state->rate - state->rate_avg);
  /* 1/n to 1/(n + 1). With no average both weights are 1 and this is one
     compare. */
  if (state->w_avg > state->g_avg)
    {
      const double w = state->w_avg / (1.0 + state->w_avg);
      state->w_avg   = w > state->g_avg ? w : state->g_avg;
    }
  state->held_integ += state->held_rate;
  return state->integ + state->kp * x;
}

JM_FORCEINLINE JM_HOT double
dp_state_filter_step_held (dp_state_filter_state_t *state, double x)
{
  state->integ += state->rate + state->ki * x;
  state->held_integ += state->held_rate;
  return state->integ + state->kp * x;
}

void dp_state_filter_steps (dp_state_filter_state_t *state, const double *x,
                            double *out, size_t n);

#ifdef __cplusplus
}
#endif

#endif /* DP_STATE_FILTER_CORE_H */
```


