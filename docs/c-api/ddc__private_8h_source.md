

# File ddc\_private.h

[**File List**](files.md) **>** [**ddc**](dir_4a67ebc391a3fd8e8259ec0993c7169b.md) **>** [**ddc\_private.h**](ddc__private_8h.md)

[Go to the documentation of this file](ddc__private_8h.md)


```C++

#ifndef DP_DDC_PRIVATE_H
#define DP_DDC_PRIVATE_H

#include "doppler/ddc/ddc_core.h"

#include <stddef.h>

#ifdef __cplusplus
extern "C"
{
#endif

size_t dp__ddc_execute_ctrl_push_pos (dp_ddc_state_t *s, float _Complex x,
                                      double rate_ctrl, double freq_ctrl,
                                      float _Complex *out, double *pos,
                                      size_t max_out);

size_t dp__ddc_push_until (dp_ddc_state_t *s, const float _Complex *x,
                           size_t *n, size_t k, double rate_ctrl,
                           double freq_ctrl, float _Complex *mix,
                           float _Complex *out, size_t max_out);

#ifdef __cplusplus
}
#endif

#endif /* DP_DDC_PRIVATE_H */
```


