

# File wfm\_data.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**wfm**](dir_d559aca39cc004340b6be1a6e35e20bd.md) **>** [**wfm\_data.h**](wfm__data_8h.md)

[Go to the documentation of this file](wfm__data_8h.md)


```C++

#ifndef DP_WFM_DATA_H
#define DP_WFM_DATA_H

#include <stddef.h>
#include <stdint.h>

#include "doppler/dp_state.h"      /* DP_FOURCC, the state envelope */
#include "doppler/wfm/wfm_frame.h" /* dp_wfm_seq_t */

#ifdef __cplusplus
extern "C"
{
#endif

  typedef enum
  {
    DP_WFM_DATA_FRAME = 0, 
    DP_WFM_DATA_NOT_YET = 1, 
    DP_WFM_DATA_END = 2, 
    DP_WFM_DATA_ERROR
    = 3,                 
    DP_WFM_DATA_IDLE = 4 
  } dp_wfm_data_status_t;

  typedef enum
  {
    DP_WFM_DATA_UNPACED = 0, 
    DP_WFM_DATA_PACED   = 1  
  } dp_wfm_data_pacing_t;

  typedef struct dp_wfm_data_src dp_wfm_data_src_t;

  typedef struct
  {
    uint64_t frames;      
    uint64_t idle_frames; 
    uint64_t pad_bits;    
    uint64_t bits;        
    uint64_t total_bits;  
    uint64_t hash;        
    int      hashed;      
    int      stream;      
  } dp_wfm_data_stats_t;

  dp_wfm_data_src_t *dp_wfm_data_create (const char *data, const char *path,
                                      size_t len, const char *fill,
                                      const char **why);

  dp_wfm_data_src_t *dp_wfm_data_create_fd (int fd, size_t len,
                                         const char *fill, const char **why);

  uint64_t dp_wfm_data_length_bits (const char *data, const char *path);

  dp_wfm_data_src_t *dp_wfm_data_create_seq (const dp_wfm_seq_t *data,
                                          const char *path, size_t len,
                                          const dp_wfm_seq_t *fill,
                                          const char **why);

  void dp_wfm_data_destroy (dp_wfm_data_src_t *s);

  void dp_wfm_data_set_stop_fn (dp_wfm_data_src_t *s, int (*fn) (void));

  dp_wfm_data_status_t dp_wfm_data_next (dp_wfm_data_src_t *s, size_t reps,
                                      uint8_t *out, size_t max_out,
                                      int timeout_ms);

  dp_wfm_data_status_t dp_wfm_data_idle (dp_wfm_data_src_t *s, size_t reps,
                                      uint8_t *out, size_t max_out);

  dp_wfm_data_status_t dp_wfm_data_frame (dp_wfm_data_src_t   *s,
                                          dp_wfm_data_pacing_t pacing,
                                          size_t reps, uint8_t *out,
                                          size_t max_out);

  void dp_wfm_data_stats (const dp_wfm_data_src_t *s,
                          dp_wfm_data_stats_t     *out);

  int dp_wfm_data_file_identity (const char *path, uint64_t *bits,
                                 uint64_t *h);

#define DP_WFM_DATA_STATE_MAGIC DP_FOURCC ('W', 'F', 'D', 'S')
#define DP_WFM_DATA_STATE_VERSION 1u

  const char *dp_wfm_data_state_refusal (const dp_wfm_data_src_t *s);

  size_t dp_wfm_data_state_bytes (const dp_wfm_data_src_t *s);

  void dp_wfm_data_get_state (const dp_wfm_data_src_t *s, void *blob);

  int dp_wfm_data_set_state (dp_wfm_data_src_t *s, const void *blob);

#ifdef __cplusplus
}
#endif

#endif /* DP_WFM_DATA_H */
```


