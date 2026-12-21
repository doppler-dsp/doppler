

# File fft\_private.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**fft**](dir_1dec96a47631eec21a10469aab3e9a96.md) **>** [**fft\_private.h**](fft__private_8h.md)

[Go to the documentation of this file](fft__private_8h.md)


```C++

#ifndef DP_FFT_PRIVATE_H
#define DP_FFT_PRIVATE_H

#include "doppler/fft/fft_core.h"
#include "doppler/pocketfft/pocketfft_private.h"

#define DP_FFT_MANY_GATHER 16

#if defined(__x86_64__) || defined(_M_X64)
#define DP_FFT_MANY_ALONE 3
#else
#define DP_FFT_MANY_ALONE 0
#endif

#define DP_FFT_MANY_LANES 4

/* One at a time must stop below a full group of lanes: a group of four
   runs in lanes and gives other last bits than each sequence alone
   (many_alone forced to 8, CF32 n = 90 changed bytes at counts 4 to 8). */
_Static_assert (DP_FFT_MANY_ALONE < DP_FFT_MANY_LANES,
                "one at a time stops below a full group of lanes");

static inline int
dp_fft_many_has_lanes (const dp_fft_state_t *state)
{
  return dp_pocketfft_has_lanes (state->plan_f32);
}

#endif /* DP_FFT_PRIVATE_H */
```


