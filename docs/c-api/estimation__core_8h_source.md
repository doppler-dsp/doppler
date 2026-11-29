

# File estimation\_core.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**estimation**](dir_0cc60ff8540ae0115cf3c129e27cae4e.md) **>** [**estimation\_core.h**](estimation__core_8h.md)

[Go to the documentation of this file](estimation__core_8h.md)


```C++

#ifndef DP_ESTIMATION_CORE_H
#define DP_ESTIMATION_CORE_H

#include "doppler/clib_common.h"

#ifdef __cplusplus
extern "C" {
#endif

double dp_timing_mcrb (int pulse, double beta, double sps, double esn0_db,
                       double symbols);

#ifdef __cplusplus
}
#endif

#endif /* DP_ESTIMATION_CORE_H */
```


