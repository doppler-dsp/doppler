

# File u8\_to\_f32\_core.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**u8\_to\_f32**](dir_b468cb3e760d860bad02e34079834f5d.md) **>** [**u8\_to\_f32\_core.h**](u8__to__f32__core_8h.md)

[Go to the documentation of this file](u8__to__f32__core_8h.md)


```C++

#ifndef DP_U8_TO_F32_CORE_H
#define DP_U8_TO_F32_CORE_H

#include "doppler/clib_common.h"
#include "doppler/jm_perf.h"
#ifdef __cplusplus
extern "C" {
#endif

typedef enum
{
  DP_U8_TO_F32_SHIFT    = 0, 
  DP_U8_TO_F32_MIDPOINT = 1  
} dp_u8_to_f32_mode_t;

typedef struct {
    int   mode;   
    float iscale; 
} dp_u8_to_f32_state_t;

dp_u8_to_f32_state_t *dp_u8_to_f32_create(int mode);

void dp_u8_to_f32_destroy(dp_u8_to_f32_state_t *state);

void dp_u8_to_f32_reset(dp_u8_to_f32_state_t *state);

JM_FORCEINLINE float
dp_u8_to_f32_shift(uint8_t x)
{
    /* 2^-7, spelled as an exact quotient rather than `0x1p-7f`: a
     * hexadecimal float literal is C99 and C++17, and this header is
     * included from C++11 (`make cxx-headers-check`). The quotient of two
     * powers of two is folded to the same constant, bit for bit. */
    return (float)((int32_t)x - 128) * (1.0f / 128.0f);
}

JM_FORCEINLINE float
dp_u8_to_f32_midpoint(const dp_u8_to_f32_state_t *state, uint8_t x)
{
    return ((float)x - 127.5f) * state->iscale;
}

JM_FORCEINLINE JM_HOT float
dp_u8_to_f32_step(const dp_u8_to_f32_state_t *state, uint8_t x)
{
  return state->mode == DP_U8_TO_F32_MIDPOINT
             ? dp_u8_to_f32_midpoint (state, x)
             : dp_u8_to_f32_shift (x);
}

void dp_u8_to_f32_steps(
    dp_u8_to_f32_state_t *state,
    const uint8_t    *input,
    float          *output,
    size_t               n);





#ifdef __cplusplus
}
#endif

#endif /* U8_TO_F32_CORE_H */
```


