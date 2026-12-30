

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

#if defined(__clang__)
#define DP_SCALAR_LOOP                                                        \
  _Pragma ("clang loop vectorize(disable) interleave(disable)")
#else
#define DP_SCALAR_LOOP
#endif

#if (defined(__GNUC__) || defined(__clang__))                                 \
    && (defined(__aarch64__)                                                  \
        || (defined(__x86_64__) && (defined(__AVX__) || defined(__FMA__))))
typedef float dp_sum_cf32_t __attribute__ ((vector_size (8)));

static inline dp_sum_cf32_t
dp_sum_cf32 (float _Complex v)
{
  return (dp_sum_cf32_t){ crealf (v), cimagf (v) };
}

static inline dp_sum_cf32_t
dp_sum_cf32_add (dp_sum_cf32_t s, float _Complex x)
{
  s += (dp_sum_cf32_t){ crealf (x), cimagf (x) };
#if defined(__aarch64__)
  __asm__ ("" : "+w"(s));
#else /* as a double: clang takes no 8-byte vector in an SSE register here */
  double both;
  memcpy (&both, &s, sizeof both);
  __asm__ ("" : "+x"(both));
  memcpy (&s, &both, sizeof s);
#endif
  return s;
}

static inline float _Complex
dp_sum_cf32_value (dp_sum_cf32_t s)
{
  return CMPLXF (s[0], s[1]);
}
#else /* two registers, or through memory: the same order, slower */
typedef float _Complex dp_sum_cf32_t;

static inline dp_sum_cf32_t
dp_sum_cf32 (float _Complex v)
{
  return v;
}

static inline dp_sum_cf32_t
dp_sum_cf32_add (dp_sum_cf32_t s, float _Complex x)
{
  s += x;
  float re = crealf (s), im = cimagf (s);
#if (defined(__GNUC__) || defined(__clang__)) && defined(__x86_64__)
  __asm__ ("" : "+x"(re), "+x"(im));
#else
  volatile float vre = re, vim = im;
  re = vre;
  im = vim;
#endif
  return CMPLXF (re, im);
}

static inline float _Complex
dp_sum_cf32_value (dp_sum_cf32_t s)
{
  return s;
}
#endif

#endif /* DP_ONE_BODY_PRIVATE_H */
```


