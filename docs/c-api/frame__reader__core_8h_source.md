

# File frame\_reader\_core.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**frame\_reader**](dir_fe4901fd11a25fc927b4a9303b8401c3.md) **>** [**frame\_reader\_core.h**](frame__reader__core_8h.md)

[Go to the documentation of this file](frame__reader__core_8h.md)


```C++

#ifndef DP_FRAME_READER_CORE_H
#define DP_FRAME_READER_CORE_H

#include "doppler/ber/ber_core.h"
#include "doppler/clib_common.h"
#include "doppler/dp_state.h"
#include "doppler/frame_meter/frame_meter_core.h"
#include "doppler/frame_reader/frame_truth.h"
#include "doppler/wfm/wfm_frame.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define DP_FRAME_READER_STATE_MAGIC DP_FOURCC ('F', 'R', 'R', 'D')
#define DP_FRAME_READER_STATE_VERSION 2u
#define DP_FRAME_READER_BER_PIECE 64u
#define DP_FRAME_READER_BER_PFA 1e-6

typedef struct
{
  uint64_t at;        
  uint64_t n_bits;    
  uint64_t data_bits; 
  uint32_t checked;   
  uint32_t units;     
  uint32_t ok;        
  uint32_t corrected; 
  uint32_t symbols;   
  uint8_t  inverted;  
  uint8_t  passed;    
} dp_frame_reader_row_t;

struct dp_frame_reader_start;

typedef struct
{
  dp_wfm_frame_desc_t d;    
  dp_wfm_frame_ops_t  ops;  
  uint8_t            *marker;   
  size_t              n_marker; 
  int                 max_errors; 
  int                 count;    
  int                 data;     
  size_t              lead;     
  size_t              shortest; 
  size_t              longest;  
  uint8_t            *given;    
  size_t              n_given;  
  int piece_errors[DP_FRAME_READER_BER_PIECE]; 
  size_t              given_off[DP_WFM_FRAME_MAX_FIELDS]; 
  dp_frame_meter_state_t *meter; 
  uint64_t since; 
  uint64_t                ber_errors; 
  uint64_t                ber_bits;   
  uint8_t                *store; 
  size_t                  held;  
  uint64_t                at;    
  uint64_t good_end; 
  uint64_t bad_end;  
  struct dp_frame_reader_start *start;     
  size_t                        n_start;   
  size_t                        cap_start; 
  uint8_t                      *work;      
  dp_frame_truth_t *truth; 
  int known_missing; 
  dp_frame_reader_row_t        *row;       
  size_t                        n_row;     
  size_t                        cap_row;   
  size_t *where; 
  size_t  cap_where; 
  uint8_t                      *out;       
  size_t                        n_out;     
  size_t                        cap_out;   
} dp_frame_reader_state_t;

dp_frame_reader_state_t *
dp_frame_reader_create (const dp_wfm_frame_desc_t *frame, int max_errors,
                        size_t target_errors, double conf, const char **why);

void dp_frame_reader_destroy (dp_frame_reader_state_t *state);

void dp_frame_reader_reset (dp_frame_reader_state_t *state);

size_t dp_frame_reader_push (dp_frame_reader_state_t *state,
                             const uint8_t *bits, size_t n);

void dp_frame_reader_end (dp_frame_reader_state_t *state);

size_t dp_frame_reader_frames_max_out (const dp_frame_reader_state_t *state);

size_t dp_frame_reader_frames (const dp_frame_reader_state_t *state, size_t n,
                               dp_frame_reader_row_t *out, size_t max_out);

size_t dp_frame_reader_frame_bits_max_out (const dp_frame_reader_state_t *state);

size_t dp_frame_reader_frame_bits (const dp_frame_reader_state_t *state,
                                   size_t i,
                                   uint8_t *out, size_t max_out,
                                   const char **why);

size_t dp_frame_reader_frame_data_max_out (const dp_frame_reader_state_t *state);

size_t dp_frame_reader_frame_data (const dp_frame_reader_state_t *state,
                                   size_t i,
                                   uint8_t *out, size_t max_out,
                                   const char **why);

dp_rate_interval_t dp_frame_reader_fer (const dp_frame_reader_state_t *state);

dp_rate_interval_t dp_frame_reader_ber (const dp_frame_reader_state_t *state);

int dp_frame_reader_add_truth (dp_frame_reader_state_t *state,
                               const uint8_t *data, size_t n,
                               const char **why);

int dp_frame_reader_set_truth_pn (dp_frame_reader_state_t *state,
                                  uint32_t length, uint64_t poly,
                                  const char **why);

size_t dp_frame_reader_compared_max_out (const dp_frame_reader_state_t *state);

size_t dp_frame_reader_compared (const dp_frame_reader_state_t *state,
                                 size_t n, dp_frame_truth_row_t *out,
                                 size_t max_out);

dp_frame_truth_counts_t
dp_frame_reader_truth_counts (const dp_frame_reader_state_t *state);

dp_rate_interval_t
dp_frame_reader_true_ber (const dp_frame_reader_state_t *state);

dp_rate_interval_t
dp_frame_reader_true_fer (const dp_frame_reader_state_t *state);

size_t dp_frame_reader_get_good_frames (const dp_frame_reader_state_t *state);
size_t dp_frame_reader_get_bad_frames (const dp_frame_reader_state_t *state);
int dp_frame_reader_get_enough (const dp_frame_reader_state_t *state);
int dp_frame_reader_get_max_errors (const dp_frame_reader_state_t *state);

size_t dp_frame_reader_state_bytes (const dp_frame_reader_state_t *state);
void dp_frame_reader_get_state (const dp_frame_reader_state_t *state,
                                void *blob);
int dp_frame_reader_set_state (dp_frame_reader_state_t *state,
                               const void *blob);

#ifdef __cplusplus
}
#endif

#endif /* DP_FRAME_READER_CORE_H */
```


