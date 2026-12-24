

# File lock\_combine\_core.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**lock\_combine**](dir_00955f980660f6ddfa5a8ef24837864d.md) **>** [**lock\_combine\_core.h**](lock__combine__core_8h.md)

[Go to the documentation of this file](lock__combine__core_8h.md)


```C++

#ifndef DP_LOCK_COMBINE_CORE_H
#define DP_LOCK_COMBINE_CORE_H

#include "doppler/lockdet/lockdet_core.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "doppler/detection/detection_core.h" /* jm:depends_on detection */

#ifdef __cplusplus
extern "C"
{
#endif

#define DP_LOCK_COMBINE_MAX 64u

#define DP_LOCK_COMBINE_SPAN 600.0
#define DP_LOCK_COMBINE_DROP 1e-3
#define DP_LOCK_COMBINE_DECLARE 1e-2

  typedef struct
  {
    dp_lockdet_state_t *det; 
    double rate; 
  } dp_lock_flag_t;

  typedef struct
  {
    double span;    
    double drop;    
    double declare; 
  } dp_lock_budget_t;

  typedef struct
  {
    int    status; 
    size_t bad; 
    double drop_chance;    
    double drop_gap;       
    double declare_chance; 
    double declare_gap;    
    double loss_time;      
    double declare_time;   
  } dp_lock_report_t;

  dp_lock_report_t dp_lock_combine_size (const dp_lock_flag_t *flags, size_t n,
                                         const dp_lock_budget_t *budget);

  dp_lock_report_t dp_lock_combine_report (const dp_lock_flag_t *flags,
                                           size_t n, double span);

  int dp_lock_combine (const dp_lock_flag_t *flags, size_t n, uint64_t *down);

#define DP_LOCK_COMBINE_WATCH_MAX 8u

  typedef struct
  {
    dp_lock_flag_t flags[DP_LOCK_COMBINE_WATCH_MAX]; 
    size_t         n;        
    double         span;     
    char           why[160]; 
  } dp_lock_combine_state_t;

  dp_lock_combine_state_t *dp_lock_combine_create (void);

  void dp_lock_combine_destroy (dp_lock_combine_state_t *state);

  int dp_lock_combine_watch (dp_lock_combine_state_t *state,
                             dp_lockdet_state_t *a, dp_lockdet_state_t *b,
                             dp_lockdet_state_t *c, dp_lockdet_state_t *d,
                             dp_lockdet_state_t *e, dp_lockdet_state_t *f,
                             dp_lockdet_state_t *g, dp_lockdet_state_t *h,
                             const char **why);

  int dp_lock_combine_watch_rates (dp_lock_combine_state_t *state, size_t flag,
                                   double interval, double p_miss,
                                   double p_false, const char **why);

  int dp_lock_combine_watch_size (dp_lock_combine_state_t *state,
                                  const double *rates, size_t n_rates,
                                  double span, double drop, double declare,
                                  const char **why);

  dp_lock_report_t
  dp_lock_combine_watch_report (const dp_lock_combine_state_t *state);

  bool dp_lock_combine_get_locked (const dp_lock_combine_state_t *state);

  uint64_t dp_lock_combine_get_down (const dp_lock_combine_state_t *state);

#ifdef __cplusplus
}
#endif

#endif /* DP_LOCK_COMBINE_CORE_H */
```


