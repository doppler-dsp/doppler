

# File f32\_to\_uq15\_core.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**f32\_to\_uq15**](dir_8d86eabfdce5eb918e7f78782ceed683.md) **>** [**f32\_to\_uq15\_core.h**](f32__to__uq15__core_8h.md)

[Go to the documentation of this file](f32__to__uq15__core_8h.md)


```C++

#ifndef DP_F32_TO_UQ15_CORE_H
#define DP_F32_TO_UQ15_CORE_H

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
} dp_f32_to_uq15_state_t;

dp_f32_to_uq15_state_t *dp_f32_to_uq15_create(float scale);

void dp_f32_to_uq15_destroy(dp_f32_to_uq15_state_t *state);

void dp_f32_to_uq15_reset(dp_f32_to_uq15_state_t *state);

JM_FORCEINLINE JM_HOT uint16_t
dp_f32_to_uq15_step(dp_f32_to_uq15_state_t *state, float x)
{
    float s = state->scale * x;
    /* Detect saturation before clamping; set sticky flag. */
    /* Written as "not inside" so a NaN, which fails every comparison,
     * latches the flag too (fmaxf then maps it to the lower bound). */
    state->clipped |= (uint8_t)!(s <= 32767.0f && s >= -32768.0f);
    s = fmaxf(s, -32768.0f);
    s = fminf(s,  32767.0f);
    int16_t v = (int16_t)lroundf(s);
    /* Shift Q15 to offset-binary: 0 → 32768, -32768 → 0, 32767 → 65535 */
    return (uint16_t)((int32_t)v + 32768);
}

void dp_f32_to_uq15_steps(
    dp_f32_to_uq15_state_t *state,
    const float    *input,
    uint16_t          *output,
    size_t               n);

/* ── Serializable state (standard bytes interface; see dp_state.h) ──────────
 * Whole-struct POD snapshot (pointer-free); the sticky clip flag resumes exactly into an
 * identically-built instance. */
#define DP_F32_TO_UQ15_STATE_MAGIC DP_FOURCC ('F','U','1','5')
#define DP_F32_TO_UQ15_STATE_VERSION 1u
size_t dp_f32_to_uq15_state_bytes (const dp_f32_to_uq15_state_t *state);
void dp_f32_to_uq15_get_state (const dp_f32_to_uq15_state_t *state, void *blob);
int dp_f32_to_uq15_set_state (dp_f32_to_uq15_state_t *state, const void *blob);

#ifdef __cplusplus
}
#endif

#endif /* F32_TO_UQ15_CORE_H */
```


