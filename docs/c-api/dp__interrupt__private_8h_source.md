

# File dp\_interrupt\_private.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**dp\_interrupt\_private.h**](dp__interrupt__private_8h.md)

[Go to the documentation of this file](dp__interrupt__private_8h.md)


```C++

#ifndef DP_INTERRUPT_PRIVATE_H
#define DP_INTERRUPT_PRIVATE_H

#include "doppler/dp_interrupt_guard/dp_interrupt_guard_procglobal.h"

#include <stdatomic.h>

#ifdef __cplusplus
extern "C"
{
#endif

  typedef enum
  {
    DP_INTERRUPT_WAITING,  
    DP_INTERRUPT_SPINNING, 
    DP_INTERRUPT_SIGNALLED, 
    DP_INTERRUPT_RAISED,    
    DP_INTERRUPT_UNWINDING 
  } dp_interrupt_ask_t;

  typedef int (*dp_interrupt_host_fn) (dp_interrupt_ask_t ask);

  typedef struct
  {
    atomic_int flag;       
    unsigned   latency_ms; 
    dp_interrupt_host_fn host;
  } dp_interrupt_shared_t;

  void dp_interrupt_set_host (dp_interrupt_host_fn fn);

  int dp_interrupt_raised (void);

  static inline int
  dp_interrupt_unwinding (void)
  {
    const dp_interrupt_shared_t *state
        = (const dp_interrupt_shared_t *)dp_interrupt_guard_state_ptr ();
    return state->host ? state->host (DP_INTERRUPT_UNWINDING) : 0;
  }

#ifndef _WIN32
  void dp_interrupt_ends_calls (void);
#endif

#ifdef __cplusplus
}
#endif

#endif /* DP_INTERRUPT_PRIVATE_H */
```


