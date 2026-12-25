

# File ccsds\_tm\_frame.h

[**File List**](files.md) **>** [**ccsds\_tm**](dir_755172a25247ef56b5f4144aad408377.md) **>** [**ccsds\_tm\_frame.h**](ccsds__tm__frame_8h.md)

[Go to the documentation of this file](ccsds__tm__frame_8h.md)


```C++

#ifndef DP_CCSDS_TM_FRAME_H
#define DP_CCSDS_TM_FRAME_H

#include "doppler/ccsds_tm/ccsds_tm.h"
#include "doppler/ccsds_tm/ccsds_tm_rs.h"
#include "doppler/wfm/wfm_frame.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

  typedef struct
  {
    unsigned rs_depth;      
    int      randomise;     
    int      attach_asm;    
    int      convolutional; 
  } dp_ccsds_tm_frame_cfg_t;

  typedef struct
  {
    size_t first; 
    size_t n;     
  } dp_ccsds_tm_frame_span_t;

  typedef struct
  {
    size_t block_bits; 
    size_t cadu_bits;  
    size_t out_bits; 
    dp_ccsds_tm_frame_span_t marker;     
    dp_ccsds_tm_frame_span_t outer;
    dp_ccsds_tm_frame_span_t randomised;
    dp_ccsds_tm_frame_span_t inner;
  } dp_ccsds_tm_frame_layout_t;

  size_t dp_ccsds_tm_frame_layout (const dp_ccsds_tm_frame_cfg_t *cfg,
                               size_t              frame_len,
                           dp_ccsds_tm_frame_layout_t *out);

  size_t dp_ccsds_tm_frame_encode (const dp_ccsds_tm_frame_cfg_t *cfg,
                               dp_conv_enc_t               *conv,
                           const uint8_t *frame, size_t frame_len,
                           uint8_t *out, size_t max_out);

  typedef struct
  {
    size_t   frame_len;    
    unsigned rs_codewords; 
    unsigned rs_ok;        
    unsigned rs_corrected; 
    unsigned rs_symbols;   
  } dp_ccsds_tm_frame_rx_t;

  size_t dp_ccsds_tm_frame_decode (const dp_ccsds_tm_frame_cfg_t *cfg,
                               const uint8_t            *cadu,
                           size_t n_cadu, uint8_t *frame, size_t max_frame,
                           dp_ccsds_tm_frame_rx_t *rx);

  int dp_ccsds_tm_frame_describe (const dp_ccsds_tm_frame_cfg_t *cfg,
                               size_t frame_len, const uint8_t *frame_bits,
                               dp_wfm_frame_desc_t *out);

  void dp_ccsds_tm_frame_ops (dp_wfm_frame_ops_t *out, dp_conv_enc_t *conv);

#ifdef __cplusplus
}
#endif

#endif /* DP_CCSDS_TM_FRAME_H */
```


