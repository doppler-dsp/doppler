

# File resamp\_private.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**resamp**](dir_9d8524a806701f72e323943267d27190.md) **>** [**resamp\_private.h**](resamp__private_8h.md)

[Go to the documentation of this file](resamp__private_8h.md)


```C++

#ifndef DP_RESAMP_PRIVATE_H
#define DP_RESAMP_PRIVATE_H

#include "doppler/resamp/resamp_core.h"

#include <stdint.h>

#define DP__RESAMP_PUSHED SIZE_MAX

static inline int
dp__resamp_owes (const dp_resamp_state_t *s)
{
  return s->ctrl_ahead > s->ctrl_debt;
}

size_t dp__resamp_pushes_until (const dp_resamp_state_t *s, size_t k,
                                double ctrl);

#endif /* DP_RESAMP_PRIVATE_H */
```


