

# File ddcr\_private.h

[**File List**](files.md) **>** [**ddcr**](dir_18bb1adfae8df578c1da0090bbf10ccf.md) **>** [**ddcr\_private.h**](ddcr__private_8h.md)

[Go to the documentation of this file](ddcr__private_8h.md)


```C++

#ifndef DP_DDCR_PRIVATE_H
#define DP_DDCR_PRIVATE_H

#include "doppler/ddcr/ddcr_core.h"

#include <stddef.h>

#ifdef __cplusplus
extern "C"
{
#endif

size_t dp__ddcr_push_until (dp_ddcr_state_t *s, const float *x, size_t *n,
                            size_t k, double rate_ctrl, double freq_ctrl,
                            float _Complex *mix, float _Complex *out,
                            size_t max_out);

#ifdef __cplusplus
}
#endif

#endif /* DP_DDCR_PRIVATE_H */
```


