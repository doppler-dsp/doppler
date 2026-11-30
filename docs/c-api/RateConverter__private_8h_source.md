

# File RateConverter\_private.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**RateConverter**](dir_f243cfbf2f82d96e6953dd99cc2498dd.md) **>** [**RateConverter\_private.h**](RateConverter__private_8h.md)

[Go to the documentation of this file](RateConverter__private_8h.md)


```C++

#ifndef RATE_CONVERTER_PRIVATE_H
#define RATE_CONVERTER_PRIVATE_H

#include "doppler/RateConverter/RateConverter_core.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

double dp_RateConverter_get_lone_eye (const dp_RateConverter_state_t *s);

int dp_RateConverter_output_model (const dp_RateConverter_state_t *s,
                                   size_t n_out, const double *at,
                                   const int *deriv, double phase, int n0,
                                   size_t n_sym, double *resp, double *cov,
                                   uint32_t *arm, double *es);

#ifdef __cplusplus
}
#endif

#endif /* RATE_CONVERTER_PRIVATE_H */
```


