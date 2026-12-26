

# File ppe\_core.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**ppe**](dir_2835f10376dc04900139beed5b4d2457.md) **>** [**ppe\_core.h**](ppe__core_8h.md)

[Go to the documentation of this file](ppe__core_8h.md)


```C++

#ifndef DP_PPE_CORE_H
#define DP_PPE_CORE_H

#include "doppler/clib_common.h"
#include "doppler/dp_parallel.h"
#include "doppler/jm_perf.h"
#include "doppler/fft/fft_core.h"
#include "doppler/spectral/spectral_core.h"
#include "doppler/dp_complex.h"
#include "doppler/detection/detection_core.h" /* jm:depends_on detection */
#ifdef __cplusplus
extern "C"
{
#endif

  typedef struct
  {
    double freq_norm; 
    double rate_norm; 
    double snr_db;    
  } dp_ppe_result_t;

  typedef struct
  {
    double p_wrong;       
    double p_miss;        
    double freq_sd;       
    double threshold_db;  
    double chirp_loss_db; 
    double rho;           
  } dp_ppe_performance_t;

  typedef struct
  {
    dp_fft_state_t *fft;  
    float _Complex *rows; 
    float _Complex *spec; 
    uint64_t points;      
  } dp_ppe_share_t;

  typedef struct
  {
    size_t max_len;  
    size_t nfft;     
    double max_rate; 
    size_t n_rate;   
    double drate;    
    dp_fft_state_t   *fft;    
    float _Complex *buf;    
    float _Complex *spec;   
    float         *mag;    
    float         *win;    
    double        *rowpk;  
    double        *rowfrq; 
    /* The screen: every rate at a shorter transform, to find the few worth a
       full row. Unused, and NULL, where there are too few rates for it. */
    size_t          scr_nfft; 
    float _Complex *scr_step; 
    double         *scr_pk;   
    dp_ppe_share_t *shares;   
    int             threads;  
    dp_pool_t      *pool;     
    uint64_t        points;   
  } dp_ppe_state_t;

  int dp_ppe_grid (size_t max_len, double max_rate, size_t *nfft,
                   size_t *n_rate);

  double dp_ppe_cost (size_t max_len, double max_rate);

  double dp_ppe_noise_cells (size_t n, double max_rate, double t);

  double dp_ppe_noise_design (size_t n, double max_rate, double pfa,
                              double *t);

  dp_ppe_performance_t
  dp_ppe_performance_design (size_t n, double snr, double rate,
                             double max_rate, double pfa, size_t n_short);

  int dp_ppe_meets (size_t n, double snr, double rate, double max_rate,
                    double pfa, size_t n_short, double p_right);

  dp_ppe_state_t *dp_ppe_create (size_t max_len, double max_rate);

  void dp_ppe_destroy (dp_ppe_state_t *state);

  void dp_ppe_reset (dp_ppe_state_t *state);

  dp_ppe_result_t dp_ppe_estimate (dp_ppe_state_t       *state,
                                   const float _Complex *x, size_t n_in);

  int dp_ppe_set_threads (dp_ppe_state_t *state, int n);

  int dp_ppe_get_threads (const dp_ppe_state_t *state);

  size_t dp_ppe_spectrum_max_out (dp_ppe_state_t *state);

  size_t dp_ppe_spectrum (dp_ppe_state_t *state, const float _Complex *x,
                          size_t x_len, double rate_norm, float *out,
                          size_t max_out);

  double dp_ppe_noise_threshold_db (const dp_ppe_state_t *state, size_t n,
                                    double pfa);

  dp_ppe_performance_t dp_ppe_performance (const dp_ppe_state_t *state,
                                           size_t n, double snr_db,
                                           double rate_norm, double pfa);

#ifdef __cplusplus
}
#endif

#endif /* PPE_CORE_H */
```


