

# File dp\_one\_body\_private.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**dp\_one\_body\_private.h**](dp__one__body__private_8h.md)

[Go to the documentation of this file](dp__one__body__private_8h.md)


```C++

#ifndef DP_ONE_BODY_PRIVATE_H
#define DP_ONE_BODY_PRIVATE_H

#include "doppler/clib_common.h"

#if defined(_MSC_VER)
#define DP_ONE_BODY __declspec (noinline)
#elif defined(__GNUC__) && !defined(__clang__)
#define DP_ONE_BODY __attribute__ ((noinline, noclone))
#else
#define DP_ONE_BODY __attribute__ ((noinline))
#endif

static inline float _Complex
dp_in_order_cf32 (float _Complex v)
{
  float re = crealf (v), im = cimagf (v);
#if (defined(__GNUC__) || defined(__clang__)) && defined(__x86_64__)
  __asm__ ("" : "+x"(re), "+x"(im));
#elif (defined(__GNUC__) || defined(__clang__)) && defined(__aarch64__)
  __asm__ ("" : "+w"(re), "+w"(im));
#else /* through memory: the same result, slower */
  volatile float vre = re, vim = im;
  re = vre;
  im = vim;
#endif
  return CMPLXF (re, im);
}

#endif /* DP_ONE_BODY_PRIVATE_H */
```


