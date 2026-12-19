

# File fft\_private.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**fft**](dir_1dec96a47631eec21a10469aab3e9a96.md) **>** [**fft\_private.h**](fft__private_8h.md)

[Go to the documentation of this file](fft__private_8h.md)


```C++

#ifndef DP_FFT_PRIVATE_H
#define DP_FFT_PRIVATE_H

#include "doppler/fft/fft_core.h"
#include "doppler/pocketfft/pocketfft_private.h"

#define DP_FFT_MANY_GATHER 16

#define DP_FFT_MANY_LANES 4

static inline int
dp_fft_many_has_lanes (const dp_fft_state_t *state)
{
  return dp_pocketfft_has_lanes (state->plan_f32);
}

#define DP_FFT_MANY_SPLIT_WORK ((size_t)1 << 18)

static inline size_t
dp_fft_many_min_groups (size_t n, size_t split_work)
{
  size_t lg = 1;
  while (lg < 63 && ((size_t)1 << lg) < n)
    lg++;
  const size_t per_group = DP_FFT_MANY_LANES * n * lg;
  const size_t groups
      = split_work / per_group + (split_work % per_group != 0);
  return groups ? groups : 1;
}

#endif /* DP_FFT_PRIVATE_H */
```


