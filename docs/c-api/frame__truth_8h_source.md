

# File frame\_truth.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**frame\_reader**](dir_fe4901fd11a25fc927b4a9303b8401c3.md) **>** [**frame\_truth.h**](frame__truth_8h.md)

[Go to the documentation of this file](frame__truth_8h.md)


```C++

#ifndef DP_FRAME_TRUTH_H
#define DP_FRAME_TRUTH_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define DP_FRAME_TRUTH_PFA 1e-6

typedef struct
{
  uint64_t at;       
  size_t   data_bits; 
  int      inverted; 
  int      verdict;  
} dp_frame_truth_start_t;

typedef struct
{
  void *ctx; 
  size_t (*total) (void *ctx, size_t data_bits);
  size_t (*data_in) (void *ctx, size_t total);
  int (*read) (void *ctx, const dp_frame_truth_start_t *s, size_t data_bits,
               uint8_t *out);
  size_t ahead;   
  size_t marker;  
  size_t longest; 
} dp_frame_truth_geometry_t;

typedef struct
{
  uint64_t sent;       
  uint64_t at;         
  uint64_t data_bits;  
  uint64_t wrong_bits; 
  uint8_t  good;       
  uint8_t  bad;        
  uint8_t  wrong;      
  uint8_t  missed;     
} dp_frame_truth_row_t;

typedef struct
{
  size_t good;     
  size_t bad;      
  size_t wrong;    
  size_t missed;   
  size_t unplaced; 
  size_t gaps;     
  size_t waiting;  
} dp_frame_truth_counts_t;

typedef struct dp_frame_truth dp_frame_truth_t;

dp_frame_truth_t *dp_frame_truth_create (const dp_frame_truth_geometry_t *g);

void dp_frame_truth_destroy (dp_frame_truth_t *t);

const char *dp_frame_truth_add (dp_frame_truth_t *t, const uint8_t *data,
                                size_t n);

const char *dp_frame_truth_set_pn (dp_frame_truth_t *t, uint32_t length,
                                   uint64_t poly);

void dp_frame_truth_start (dp_frame_truth_t             *t,
                           const dp_frame_truth_start_t *s,
                           const uint64_t *later, size_t n);

void dp_frame_truth_break (dp_frame_truth_t *t);

void dp_frame_truth_clear_rows (dp_frame_truth_t *t);

const dp_frame_truth_row_t *dp_frame_truth_rows (const dp_frame_truth_t *t,
                                                 size_t                 *n);

dp_frame_truth_counts_t dp_frame_truth_counts (const dp_frame_truth_t *t);

void dp_frame_truth_bits (const dp_frame_truth_t *t, uint64_t *wrong,
                          uint64_t *bits);

#ifdef __cplusplus
}
#endif

#endif /* DP_FRAME_TRUTH_H */
```


