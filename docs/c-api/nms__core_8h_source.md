

# File nms\_core.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**nms**](dir_0845f50d1459c2dbcb572f415921742a.md) **>** [**nms\_core.h**](nms__core_8h.md)

[Go to the documentation of this file](nms__core_8h.md)


```C++

#ifndef DP_NMS_CORE_H
#define DP_NMS_CORE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct dp_det_nms_state dp_det_nms_state_t;

dp_det_nms_state_t *dp_det_nms_create (size_t half_width, float floor);

void dp_det_nms_destroy (dp_det_nms_state_t *s);

void dp_det_nms_reset (dp_det_nms_state_t *s);

size_t dp_det_nms_update (dp_det_nms_state_t *s, const float *x, size_t n,
                          uint64_t *out_idx, float *out_val, size_t max_out);

size_t dp_det_nms_flush (dp_det_nms_state_t *s, uint64_t *out_idx,
                         float *out_val, size_t max_out);

void dp_det_nms_set_floor (dp_det_nms_state_t *s, float floor);

float dp_det_nms_floor (const dp_det_nms_state_t *s);

size_t dp_det_nms_half_width (const dp_det_nms_state_t *s);

size_t dp_det_nms_update_bound (size_t n, size_t half_width);

size_t dp_det_nms_flush_bound (size_t half_width);

#ifdef __cplusplus
}
#endif

#endif /* DP_NMS_CORE_H */
```


