

# File ber\_core.h

[**File List**](files.md) **>** [**ber**](dir_742028dd4040117c60c3f886fa044d64.md) **>** [**ber\_core.h**](ber__core_8h.md)

[Go to the documentation of this file](ber__core_8h.md)


```C++

#ifndef DP_BER_CORE_H
#define DP_BER_CORE_H

#include "doppler/dp_state.h"
#include "doppler/dp_complex.h"
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

#define DP_BER_TARGET_SER 1e-3

#define DP_BER_TARGET_ERRORS 200u

#define DP_BER_CONF 0.99

#define DP_BER_LAG_SPAN 200

#define DP_BER_SYNC_SYMS 256u

#define DP_BER_SYNC_PFA 1e-6

#define DP_BER_MAX_LAGS 2048

  /* ── records ──────────────────────────────────────────────────────────── */

  typedef struct
  {
    double p_hat;   
    double lo;      
    double hi;      
    double rel;     
    double conf;    
    size_t errors;  
    size_t symbols; 
  } dp_rate_interval_t;

  /* SSOT: enum=ber_align_refusal */
  enum
  {
    DP_BER_REFUSAL_UNTRIED      = 0, 
    DP_BER_REFUSAL_NONE         = 1, 
    DP_BER_REFUSAL_TOO_SHORT    = 2, 
    DP_BER_REFUSAL_NOT_DETECTED = 3, 
    DP_BER_REFUSAL_AT_EDGE      = 4, 
    DP_BER_REFUSAL_AMBIGUOUS    = 5, 
    DP_BER_REFUSAL_NO_MARKER    = 6, 
    DP_BER_REFUSAL_WRONG_TRUTH  = 7, 
  };

  typedef struct
  {
    int    lag;         
    double phase;       
    double stat;        
    double threshold;   
    double margin_db;   
    double runner_db;   
    size_t occurrences; 
    size_t slips;       
    int    saturated;   
    int    ok;          
    int    refusal;     
  } dp_ber_align_t;

  typedef struct
  {
    double loss_db; 
    double lo;      
    double hi;      
  } dp_ber_loss_t;

  typedef struct
  {
    int64_t at;           
    size_t  which;        
    size_t  changes;      
    int64_t first_change; 
  } dp_ber_lock_window_t;

  /* ── free functions: theory and windows ───────────────────────────────── */

  double dp_ber_qfunc (double x);

  double dp_ber_theory_ser (int m, double esn0);

  double dp_ber_theory_ber (int m, double esn0);

  double dp_ber_esn0_db_for_ser (int m, double ser);

  double dp_ber_loss_db (int m, double esn0_db, double ser);

  double dp_ber_evm_scatter_floor_db (int m);

  double dp_ber_evm_ideal_db (double esn0_db);

  size_t dp_ber_settle_syms (double bn_timing, double bn_carrier);

  int64_t dp_ber_lock_symbol (const uint8_t *flags, size_t flags_len,
                              size_t sustain, double min_frac);

  int64_t dp_ber_lock_all (const uint8_t *const *flags, size_t n_flags,
                           size_t n, size_t sustain, double min_frac,
                           size_t limit, size_t *which);

  dp_ber_lock_window_t dp_ber_lock_window (const uint8_t *flags,
                                           size_t flags_len, size_t n_flags,
                                           size_t limit, size_t sustain,
                                           double min_frac);

  size_t dp_ber_lock_transitions (const uint8_t *flags,
                                  const uint8_t *count_at, size_t flags_len,
                                  size_t from, int64_t *first);

  double dp_ber_evm_db (const float _Complex *rx, size_t rx_len, size_t lo,
                     size_t hi, int m);

  size_t dp_ber_settle_from (size_t budget, int64_t timing_lock,
                             int64_t carrier_lock);

  dp_rate_interval_t dp_ber_confidence (size_t errors, size_t symbols, double conf);

#ifdef __cplusplus
}
#endif

#endif /* BER_CORE_H */
```


