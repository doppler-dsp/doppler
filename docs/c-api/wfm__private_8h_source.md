

# File wfm\_private.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**wfm**](dir_d559aca39cc004340b6be1a6e35e20bd.md) **>** [**wfm\_private.h**](wfm__private_8h.md)

[Go to the documentation of this file](wfm__private_8h.md)


```C++

#ifndef DP_WFM_PRIVATE_H
#define DP_WFM_PRIVATE_H

#include <stddef.h>

#include "doppler/arith/arith_core.h"

#if defined(__GNUC__) || defined(__clang__)
#define DP_WFM_NOINLINE __attribute__((noinline))
#elif defined(_MSC_VER)
#define DP_WFM_NOINLINE __declspec(noinline)
#else
#define DP_WFM_NOINLINE
#endif

static DP_WFM_NOINLINE void
dp_wfm_add_scaled (float _Complex *restrict out, const float _Complex *restrict in,
                size_t n, float gain)
{
  for (size_t i = 0; i < n; i++)
    out[i] += gain * in[i];
}

static inline void
dp_wfm_mix_carrier (float _Complex *restrict out,
                 const float _Complex *restrict carrier, size_t n)
{
  dp_cmul_cf32 (out, n, carrier, n, out);
}

#endif /* DP_WFM_PRIVATE_H */
```


