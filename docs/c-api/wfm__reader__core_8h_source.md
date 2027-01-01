

# File wfm\_reader\_core.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**wfm\_reader**](dir_f352698a51aeb04a6ff33c180c5d8d41.md) **>** [**wfm\_reader\_core.h**](wfm__reader__core_8h.md)

[Go to the documentation of this file](wfm__reader__core_8h.md)


```C++

#ifndef DP_WFM_READER_H
#define DP_WFM_READER_H

#include "doppler/dp_complex.h"
#include <stddef.h>
#include <stdint.h>

#include "doppler/wfm/wfm_keywords.h" /* dp_wfm_keyword_t */
#include "doppler/wfm_writer/wfm_writer_core.h"   /* dp_wfm_filetype_t */
#include "doppler/wfm/wfm_stream.h" /* DP_STREAM_BLOCK */
#include "doppler/dp_interrupt_guard/dp_interrupt_guard_core.h"

#ifdef __cplusplus
extern "C"
{
#endif

  typedef struct dp_wfm_reader_state dp_wfm_reader_state_t;


  typedef enum
  {
    DP_WFM_MODE_COMPLEX = 0, 
    DP_WFM_MODE_SCALAR = 1   
  } dp_wfm_mode_t;

  typedef enum
  {
    DP_WFM_FC_NONE = 0,      
    DP_WFM_FC_FREQ,          
    DP_WFM_FC_RF_FREQ,       
    DP_WFM_FC_CENTER_FREQ,   
    DP_WFM_FC_F_C,           
    DP_WFM_FC_SIGMF          
  } dp_wfm_fc_source_t;

  typedef enum
  {
    DP_WFM_FS_NONE = 0,    
    DP_WFM_FS_BLUE_XDELTA, 
    DP_WFM_FS_SIGMF        
  } dp_wfm_fs_source_t;

  typedef enum
  {
    DP_WFM_T0_NONE = 0,      
    DP_WFM_T0_BLUE_TIMECODE, 
    DP_WFM_T0_SIGMF          
    /* The SigMF spelling is an ISO 8601 string, parsed by
       dp_isotime_parse(). A stamp carrying no zone is REFUSED there rather
       than read as UTC, so such a capture still reports DP_WFM_T0_NONE: being
       wrong by hours looks authoritative in a way that reporting nothing
       does not. */
  } dp_wfm_t0_source_t;

  typedef enum
  {
    DP_WFM_FOLLOW_NONE = 0, 
    DP_WFM_FOLLOW_EOF,     
    DP_WFM_FOLLOW_TIMEOUT, 
    DP_WFM_FOLLOW_INTERRUPTED, 
    DP_WFM_FOLLOW_ERROR, 
    DP_WFM_FOLLOW_MALFORMED 
  } dp_wfm_follow_end_t;

  /* SSOT: enum=reader_stype */
  typedef enum
  {
    DP_WFM_READER_STYPE_AUTO = -1,
    DP_WFM_READER_STYPE_CF32 = 0,  
    DP_WFM_READER_STYPE_CF64,      
    DP_WFM_READER_STYPE_CI32,      
    DP_WFM_READER_STYPE_CI16,      
    DP_WFM_READER_STYPE_CI8,       
    DP_WFM_READER_STYPE_F32,       
    DP_WFM_READER_STYPE_F64,       
    DP_WFM_READER_STYPE_I32,       
    DP_WFM_READER_STYPE_I16,       
    DP_WFM_READER_STYPE_I8         
  } dp_wfm_reader_stype_t;

  typedef struct
  {
    int    file_type;   
    int    sample_type;
    int    mode;        
    int    endian;      
    double fs;          
    double fc;          
    size_t num_samples; 
    int    fc_source;   
    size_t trailing_bytes; 
    int    fs_source;   
    double t0_unix_sec; 
    int    t0_source;   
  } dp_wfm_reader_info_t;

dp_wfm_reader_state_t *dp_wfm_reader_create(const char *path, int sample_type, int endian);

dp_wfm_reader_state_t *dp_wfm_reader_create_why(const char *path, int sample_type, int endian, const char **why);

dp_wfm_reader_state_t *dp_wfm_reader_create_interruptible(const char *path, int sample_type, int endian);


  void dp_wfm_reader_info (const dp_wfm_reader_state_t *r, dp_wfm_reader_info_t *info);

size_t dp_wfm_reader_read_checked(dp_wfm_reader_state_t *state, size_t n,
                          float _Complex *out, size_t max_out, int *status,
                          const char **why);

size_t dp_wfm_reader_read(dp_wfm_reader_state_t *state, size_t n,
                       float _Complex *out, size_t max_out);

size_t dp_wfm_reader_read_max_out(dp_wfm_reader_state_t *state, size_t n);

size_t dp_wfm_reader_read_checked_max_out(dp_wfm_reader_state_t *state, size_t n);

size_t dp_wfm_reader_num_keywords(const dp_wfm_reader_state_t *state);

char *dp_wfm_reader_get_annotations(const dp_wfm_reader_state_t *state);

  const dp_wfm_keyword_t *dp_wfm_reader_keyword (const dp_wfm_reader_state_t *r, size_t i);

const char *dp_wfm_reader_keyword_tag(const dp_wfm_reader_state_t *state, size_t i);

  size_t dp_wfm_reader_num_header_fields(const dp_wfm_reader_state_t *state);

  const dp_wfm_keyword_t *dp_wfm_reader_header_field(const dp_wfm_reader_state_t *state,
                                               size_t i);

  const char *dp_wfm_reader_header_tag(const dp_wfm_reader_state_t *state, size_t i);

  const dp_wfm_keyword_t *
  dp_wfm_reader_find_header_field(const dp_wfm_reader_state_t *state,
                               const char *name);

  const dp_wfm_keyword_t *dp_wfm_reader_find_keyword (const dp_wfm_reader_state_t *r,
                                                const char        *tag);

int dp_wfm_reader_reset(dp_wfm_reader_state_t *state);

int dp_wfm_reader_seek(dp_wfm_reader_state_t *state, int64_t index);

int dp_wfm_reader_seek_time(dp_wfm_reader_state_t *state, double seconds);

  void dp_wfm_reader_set_stop_fn (dp_wfm_reader_state_t *state, int (*fn) (void));


void dp_wfm_reader_destroy(dp_wfm_reader_state_t *state);

int dp_wfm_reader_get_fc_source(const dp_wfm_reader_state_t *state);

int dp_wfm_reader_get_fs_source(const dp_wfm_reader_state_t *state);

double dp_wfm_reader_get_t0(const dp_wfm_reader_state_t *state);

int dp_wfm_reader_get_t0_source(const dp_wfm_reader_state_t *state);

size_t dp_wfm_reader_get_trailing_bytes(const dp_wfm_reader_state_t *state);

size_t dp_wfm_reader_get_position(const dp_wfm_reader_state_t *state);

int dp_wfm_reader_get_file_type(const dp_wfm_reader_state_t *state);
int dp_wfm_reader_get_sample_type(const dp_wfm_reader_state_t *state);
int dp_wfm_reader_get_mode(const dp_wfm_reader_state_t *state);
int dp_wfm_reader_get_endian(const dp_wfm_reader_state_t *state);
double dp_wfm_reader_get_fs(const dp_wfm_reader_state_t *state);
double dp_wfm_reader_get_fc(const dp_wfm_reader_state_t *state);
int dp_wfm_reader_get_num_samples(const dp_wfm_reader_state_t *state, size_t *out);
size_t dp_wfm_reader_read_follow_max_out(dp_wfm_reader_state_t *state, size_t n);
size_t dp_wfm_reader_read_follow_checked_max_out(dp_wfm_reader_state_t *state, size_t n);
size_t dp_wfm_reader_read_follow_checked(dp_wfm_reader_state_t *state, size_t n, float _Complex *out, size_t max_out, int *status, const char **why);

size_t dp_wfm_reader_read_follow(dp_wfm_reader_state_t *state, size_t n, float _Complex *out, size_t max_out);
uint32_t dp_wfm_reader_get_follow_timeout_ms(const dp_wfm_reader_state_t *state);
void dp_wfm_reader_set_follow_timeout_ms(dp_wfm_reader_state_t *state, uint32_t val);
int dp_wfm_reader_get_ending(const dp_wfm_reader_state_t *state);
#ifdef __cplusplus
}
#endif

#endif /* DP_WFM_READER_H */
```


