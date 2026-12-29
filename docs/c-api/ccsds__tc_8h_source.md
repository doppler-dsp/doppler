

# File ccsds\_tc.h

[**File List**](files.md) **>** [**ccsds\_tc**](dir_4972b4834bf20d5993f2297de0d4ecdb.md) **>** [**ccsds\_tc.h**](ccsds__tc_8h.md)

[Go to the documentation of this file](ccsds__tc_8h.md)


```C++

#ifndef DP_CCSDS_TC_H
#define DP_CCSDS_TC_H

#include "doppler/bch/bch_core.h"
#include "doppler/ccsds_tm/ccsds_tm.h"
#include "doppler/wfm/wfm_frame.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

#define DP_CCSDS_TC_START_SEQ 0xEB90u

#define DP_CCSDS_TC_START_BITS 16u

#define DP_CCSDS_TC_TAIL_SEQ UINT64_C (0xC5C5C5C5C5C5C579)

#define DP_CCSDS_TC_TAIL_BITS 64u

  extern const dp_bch_code_t dp_CCSDS_TC_BCH;

  extern const dp_ccsds_tm_rand_t dp_CCSDS_TC_RAND;

#define DP_CCSDS_TC_RAND_DEPTH 3u

#define DP_CCSDS_TC_FRAME_MAX 1024u

  int dp_ccsds_tc_frame_describe (size_t frame_len, const uint8_t *frame_bits,
                                  dp_wfm_frame_desc_t *out);

  void dp_ccsds_tc_frame_ops (dp_wfm_frame_ops_t *out, int correct);

#ifdef __cplusplus
}
#endif

#endif /* DP_CCSDS_TC_H */
```


