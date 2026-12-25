

# File f32\_to\_i16u32\_core.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**f32\_to\_i16u32**](dir_8ed3b501fdbf556e99afaad1b0fb95c8.md) **>** [**f32\_to\_i16u32\_core.h**](f32__to__i16u32__core_8h.md)

[Go to the documentation of this file](f32__to__i16u32__core_8h.md)


```C++

#ifndef DP_F32_TO_I16U32_CORE_H
#define DP_F32_TO_I16U32_CORE_H

#include "doppler/clib_common.h"
#include "doppler/dp_state.h"
#include "doppler/jm_perf.h"
#include <math.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    float   scale;   
    uint8_t clipped; 
} dp_f32_to_i16u32_state_t;

dp_f32_to_i16u32_state_t *dp_f32_to_i16u32_create(float scale);

void dp_f32_to_i16u32_destroy(dp_f32_to_i16u32_state_t *state);

void dp_f32_to_i16u32_reset(dp_f32_to_i16u32_state_t *state);

JM_FORCEINLINE JM_HOT uint32_t
dp_f32_to_i16u32_step(dp_f32_to_i16u32_state_t *state, float x)
{
    float s = state->scale * x;
    /* Detect saturation before clamping; set sticky flag. */
    /* Written as "not inside" so a NaN, which fails every comparison,
     * latches the flag too (fmaxf then maps it to the lower bound). */
    state->clipped |= (uint8_t)!(s <= 32767.0f && s >= -32768.0f);
    s = fmaxf(s, -32768.0f);
    s = fminf(s,  32767.0f);
    int16_t v = (int16_t)lroundf(s);
    return (uint32_t)(uint16_t)v;
}

void dp_f32_to_i16u32_steps(
    dp_f32_to_i16u32_state_t *state,
    const float    *input,
    uint32_t          *output,
    size_t               n);





/* ── Serializable state (standard bytes interface; see dp_state.h) ──────────
 * Whole-struct POD snapshot (pointer-free); the sticky clip flag resumes exactly into an
 * identically-built instance. */
#define DP_F32_TO_I16U32_STATE_MAGIC DP_FOURCC ('F','U','3','2')
#define DP_F32_TO_I16U32_STATE_VERSION 1u
size_t dp_f32_to_i16u32_state_bytes (const dp_f32_to_i16u32_state_t *state);
void dp_f32_to_i16u32_get_state (const dp_f32_to_i16u32_state_t *state, void *blob);
int dp_f32_to_i16u32_set_state (dp_f32_to_i16u32_state_t *state, const void *blob);

#ifdef __cplusplus
}
#endif

#endif /* F32_TO_I16U32_CORE_H */
```


