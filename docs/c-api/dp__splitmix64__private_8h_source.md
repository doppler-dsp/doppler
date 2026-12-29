

# File dp\_splitmix64\_private.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**dp\_splitmix64\_private.h**](dp__splitmix64__private_8h.md)

[Go to the documentation of this file](dp__splitmix64__private_8h.md)


```C++

#ifndef DP_SPLITMIX64_PRIVATE_H
#define DP_SPLITMIX64_PRIVATE_H

#include <stdint.h>

static inline uint64_t
dp_splitmix64 (uint64_t *state)
{
  uint64_t z = (*state += UINT64_C (0x9e3779b97f4a7c15));
  z          = (z ^ (z >> 30)) * UINT64_C (0xbf58476d1ce4e5b9);
  z          = (z ^ (z >> 27)) * UINT64_C (0x94d049bb133111eb);
  return z ^ (z >> 31);
}

#endif /* DP_SPLITMIX64_PRIVATE_H */
```


