

# File ccsds\_tm\_rs.h

[**File List**](files.md) **>** [**ccsds\_tm**](dir_755172a25247ef56b5f4144aad408377.md) **>** [**ccsds\_tm\_rs.h**](ccsds__tm__rs_8h.md)

[Go to the documentation of this file](ccsds__tm__rs_8h.md)


```C++

#ifndef DP_CCSDS_TM_RS_H
#define DP_CCSDS_TM_RS_H

#include "doppler/rs/rs_core.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

#define DP_CCSDS_TM_RS_N 255
#define DP_CCSDS_TM_RS_K 223
#define DP_CCSDS_TM_RS_E 16
#define DP_CCSDS_TM_RS_2E 32
#define DP_CCSDS_TM_RS_MAX_DEPTH 8

  extern const dp_rs_code_t dp_CCSDS_TM_RS;

  uint8_t dp_ccsds_tm_rs_conv_to_dual (uint8_t u);

  uint8_t dp_ccsds_tm_rs_dual_to_conv (uint8_t z);

  const uint8_t *dp_ccsds_tm_rs_generator (void);

  int dp_ccsds_tm_rs_codeword_ok (const uint8_t *codeword);

  int dp_ccsds_tm_rs_decode (uint8_t *codeword);

  typedef struct
  {
    unsigned codewords;     
    unsigned corrected;     
    unsigned uncorrectable; 
    unsigned symbols;       
  } dp_ccsds_tm_rs_block_rx_t;

  size_t dp_ccsds_tm_rs_decode_block (uint8_t *block, unsigned depth,
                              dp_ccsds_tm_rs_block_rx_t *rx);

  size_t dp_ccsds_tm_rs_encode_block (const uint8_t *info, unsigned depth,
                              uint8_t *out);

  void dp_ccsds_tm_rs_encode (const uint8_t *info, uint8_t *parity);

#ifdef __cplusplus
}
#endif

#endif /* DP_CCSDS_TM_RS_H */
```


