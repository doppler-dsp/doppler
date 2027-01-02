

# File dp\_tlm\_private.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**dp\_tlm**](dir_6b0129a28aff69bb09c5c8857f722994.md) **>** [**dp\_tlm\_private.h**](dp__tlm__private_8h.md)

[Go to the documentation of this file](dp__tlm__private_8h.md)


```C++

#ifndef DP_TLM_PRIVATE_H
#define DP_TLM_PRIVATE_H

#include "doppler/dp_tlm/dp_tlm_core.h"
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

struct dp_tlm_lane
{
  dp_tlm_rec_t *r;    
  size_t        cap;  
  size_t        n;    
  size_t        from; 
  size_t        lost; 
};

void dp__tlm_bring (dp_tlm_t *t, dp_tlm_lane_t *lane, size_t to);

void dp__tlm_empty (dp_tlm_t *t, dp_tlm_lane_t *lane);

#ifdef __cplusplus
}
#endif

#endif /* DP_TLM_PRIVATE_H */
```


