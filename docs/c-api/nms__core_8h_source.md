

# File nms\_core.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**nms**](dir_0845f50d1459c2dbcb572f415921742a.md) **>** [**nms\_core.h**](nms__core_8h.md)

[Go to the documentation of this file](nms__core_8h.md)


```C++

#ifndef DP_NMS_CORE_H
#define DP_NMS_CORE_H

#include <stddef.h>
#include <stdint.h>

#include "doppler/dp_state.h"

#ifdef __cplusplus
extern "C" {
#endif

#define NMS_STATE_MAGIC DP_FOURCC ('N', 'M', 'S', '_')
#define NMS_STATE_VERSION 1u

typedef struct dp_nms_state dp_nms_state_t;

dp_nms_state_t *dp_nms_create (size_t half_width, float floor);

void dp_nms_destroy (dp_nms_state_t *s);

void dp_nms_reset (dp_nms_state_t *s);

size_t dp_nms_update (dp_nms_state_t *s, const float *x, size_t n,
                          uint64_t *out_idx, float *out_val, size_t max_out);

size_t dp_nms_flush (dp_nms_state_t *s, uint64_t *out_idx,
                         float *out_val, size_t max_out);

void dp_nms_set_floor (dp_nms_state_t *s, float floor);

float dp_nms_get_floor (const dp_nms_state_t *s);

size_t dp_nms_get_half_width (const dp_nms_state_t *s);

size_t dp_nms_update_max_out (const dp_nms_state_t *s, size_t n_in);

size_t dp_nms_flush_max_out (const dp_nms_state_t *s);

size_t dp_nms_state_bytes (const dp_nms_state_t *s);

void dp_nms_get_state (const dp_nms_state_t *s, void *blob);

int dp_nms_set_state (dp_nms_state_t *s, const void *blob);
#ifdef __cplusplus
}
#endif

#endif /* DP_NMS_CORE_H */
```


