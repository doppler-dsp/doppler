

# File lock\_combine\_core.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**lock\_combine**](dir_00955f980660f6ddfa5a8ef24837864d.md) **>** [**lock\_combine\_core.h**](lock__combine__core_8h.md)

[Go to the documentation of this file](lock__combine__core_8h.md)


```C++

#ifndef DP_LOCK_COMBINE_CORE_H
#define DP_LOCK_COMBINE_CORE_H

#include "doppler/lockdet/lockdet_core.h"
#include <stddef.h>
#include <stdint.h>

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

#ifdef __cplusplus
}
#endif

#endif /* DP_LOCK_COMBINE_CORE_H */
```


