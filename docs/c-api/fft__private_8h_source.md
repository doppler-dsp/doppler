

# File fft\_private.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**fft**](dir_1dec96a47631eec21a10469aab3e9a96.md) **>** [**fft\_private.h**](fft__private_8h.md)

[Go to the documentation of this file](fft__private_8h.md)


```C++

#ifndef DP_FFT_PRIVATE_H
#define DP_FFT_PRIVATE_H

#include "doppler/fft/fft_core.h"
#include "doppler/pocketfft/pocketfft_private.h"

#define DP_FFT_MANY_GATHER 16

#if defined(__aarch64__) || defined(_M_ARM64)
#define DP_FFT_MANY_GATHER64_BYTES (64 * 1024)
#else
#define DP_FFT_MANY_GATHER64_BYTES SIZE_MAX
#endif

static inline size_t
dp__fft_many_pairs_cf64 (size_t n, ptrdiff_t is, ptrdiff_t os,
                         size_t many_gather, size_t limit)
{
  size_t columns = many_gather / 2;
  if (is == 1 && os == 1)
    return 1;
  if (many_gather == DP_FFT_MANY_GATHER
      && columns > limit / (n * sizeof (double _Complex)))
    columns /= 2;
  return columns >= 8 ? 4 : columns >= 4 ? 2 : 1;
}

#if defined(__x86_64__) || defined(_M_X64)
#define DP_FFT_MANY_ALONE 3
#else
#define DP_FFT_MANY_ALONE 0
#endif

#define DP_FFT_MANY_LANES 4

static inline int
dp_fft_many_has_lanes (const dp_fft_state_t *state)
{
  return dp_pocketfft_has_lanes (state->plan_f32);
}

#endif /* DP_FFT_PRIVATE_H */
```


