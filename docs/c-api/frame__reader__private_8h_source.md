

# File frame\_reader\_private.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**frame\_reader**](dir_fe4901fd11a25fc927b4a9303b8401c3.md) **>** [**frame\_reader\_private.h**](frame__reader__private_8h.md)

[Go to the documentation of this file](frame__reader__private_8h.md)


```C++

#ifndef DP_FRAME_READER_PRIVATE_H
#define DP_FRAME_READER_PRIVATE_H

#include "doppler/frame_reader/frame_reader_core.h"

#ifdef __cplusplus
extern "C"
{
#endif

size_t dp__frame_reader_push_on (dp_frame_reader_state_t *state,
                                 const uint8_t *bits, size_t n);

void dp__frame_reader_drop_rows (dp_frame_reader_state_t *state);

void dp__frame_reader_lost (dp_frame_reader_state_t *state);

#define DP__FRAME_READER_BAD 16u

typedef struct
{
  uint64_t number; 
  uint64_t at;     
  const uint8_t *bits; 
  size_t n_bits;       
  size_t lead;         
  int    check;        
} dp__frame_told_t;

uint64_t dp__frame_reader_told_last (const dp_frame_reader_state_t *state);

uint64_t dp__frame_reader_told_starts (const dp_frame_reader_state_t *state);

int dp__frame_reader_told (const dp_frame_reader_state_t *state, size_t i,
                           dp__frame_told_t *out);

#ifdef __cplusplus
}
#endif

#endif /* DP_FRAME_READER_PRIVATE_H */
```


