

# File RateConverter\_private.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**RateConverter**](dir_f243cfbf2f82d96e6953dd99cc2498dd.md) **>** [**RateConverter\_private.h**](RateConverter__private_8h.md)

[Go to the documentation of this file](RateConverter__private_8h.md)


```C++

#ifndef DP_RATE_CONVERTER_PRIVATE_H
#define DP_RATE_CONVERTER_PRIVATE_H

#include "doppler/RateConverter/RateConverter_core.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

static inline void
dp__RateConverter_set_consumed (dp_RateConverter_state_t *s, size_t consumed)
{
  s->consumed = consumed;
}

double dp_RateConverter_get_lone_eye (const dp_RateConverter_state_t *s);

int dp_RateConverter_output_model (const dp_RateConverter_state_t *s,
                                   size_t n_out, const double *at,
                                   const int *deriv, double phase, int n0,
                                   size_t n_sym, double *resp, double *cov,
                                   uint32_t *arm, double *es);

typedef struct
{
  double *g;    
  size_t  len;  
  int64_t a; 
  int64_t b; 
} dp_rc_pre_t;

typedef struct
{
  const dp_RateConverter_state_t *rc; 
  uint64_t gen; 
  dp_rc_pre_t p;   
  const dp_resamp_state_t *rs; 
  const double         *c;  
  double cg;       
  double S;        
  double bank_sps; 
  double margin;   
  int    nn; 
  double *r; 
  double  v0;     
  double  dv;     
  double  center; 
  double  beta;   
  double  span;   
  size_t  nr;         
  double  held;       
  double *rb; 
  size_t  nrb; 
} dp_rc_reader_t;

int dp_rc_reader_open (const dp_RateConverter_state_t *s, int with_noise,
                       dp_rc_reader_t *r);

void dp_rc_reader_close (dp_rc_reader_t *r);

int dp_rc_reader_output_model (const dp_rc_reader_t *r, size_t n_out,
                               const double *at, const int *deriv,
                               double phase, int n0, size_t n_sym,
                               double *resp, double *cov, uint32_t *arm,
                               double *es);

size_t dp__RateConverter_execute_ctrl_push_pos (dp_RateConverter_state_t *s,
                                                float _Complex x, double ctrl,
                                                float _Complex *out,
                                                double *pos, size_t max_out);

int dp__RateConverter_run_ahead (dp_RateConverter_state_t *s,
                                 const float _Complex **x, size_t *n);

size_t dp__RateConverter_last_push (dp_RateConverter_state_t *s,
                                    float _Complex v, double ctrl,
                                    float _Complex *out, size_t max_out);

size_t dp__RateConverter_inputs_until (const dp_RateConverter_state_t *s,
                                       size_t k, double ctrl);

size_t dp__RateConverter_push_block (dp_RateConverter_state_t *s,
                                     const float _Complex *x, size_t n,
                                     double ctrl, float _Complex *out,
                                     size_t max_out);

double dp__RateConverter_pre_decim (const dp_RateConverter_state_t *s);

static inline double
dp__RateConverter_pos_to_input (double pos, double decim, double gd)
{
  return decim * pos + 1.0 - gd;
}

#ifdef __cplusplus
}
#endif

#endif /* DP_RATE_CONVERTER_PRIVATE_H */
```


