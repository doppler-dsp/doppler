

# File wfm\_frame.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**wfm**](dir_d559aca39cc004340b6be1a6e35e20bd.md) **>** [**wfm\_frame.h**](wfm__frame_8h.md)

[Go to the documentation of this file](wfm__frame_8h.md)


```C++

#ifndef DP_WFM_FRAME_H
#define DP_WFM_FRAME_H

#include <stddef.h>
#include <stdint.h>

#include "doppler/pn/pn_core.h"

#ifdef __cplusplus
extern "C"
{
#endif

#define DP_WFM_FRAME_CRC_BITS 16u

  typedef enum
  {
    DP_WFM_SEQ_LITERAL = 0, 
    DP_WFM_SEQ_PN = 1, 
    DP_WFM_SEQ_GOLD = 2, 
    DP_WFM_SEQ_DOTTED
    = 3,                
    DP_WFM_SEQ_DATA = 4 
  } dp_wfm_seq_kind_t;

  typedef struct
  {
    dp_wfm_seq_kind_t kind;
    size_t         len; 
    const uint8_t *bits; 
    /* PN: dp_pn_create (poly, seed, reg_bits, lfsr) */
    uint64_t poly; 
    uint64_t seed;     
    uint32_t reg_bits; 
    int      lfsr; 
    /* GOLD: dp_gold_create (taps_a, seed_a, taps_b, seed_b, reg_bits) */
    uint64_t taps_a, seed_a, taps_b, seed_b;
  } dp_wfm_seq_t;

#define DP_WFM_FRAME_NAME_MAX 16
#define DP_WFM_FRAME_MAX_FIELDS 16
#define DP_WFM_FRAME_MAX_STAGES 8

#define DP_WFM_FIELD_MAX_BITS 261120

  typedef struct
  {
    size_t first; 
    size_t n;     
  } dp_wfm_frame_span_t;

  typedef struct
  {
    char name[DP_WFM_FRAME_NAME_MAX];

    dp_wfm_seq_t seq;  
    size_t    reps; 
    size_t    bits; 
    unsigned derived_by;

    unsigned count_first;
    unsigned count_fields; 
    unsigned count_unit;   
    int      count_offset; 
    unsigned marker;
    unsigned fixed;
  } dp_wfm_field_t;

  typedef enum
  {
    DP_WFM_STAGE_CRC16     = 0, 
    DP_WFM_STAGE_RS        = 1, 
    DP_WFM_STAGE_RANDOMISE = 2, 
    DP_WFM_STAGE_CONV      = 3, 
    DP_WFM_STAGE_INTERLEAVE = 4,
    DP_WFM_STAGE_BCH = 5,

    DP_WFM_STAGE_USER = 0x1000u
  } dp_wfm_stage_kind_t;

  typedef struct
  {
    uint32_t kind;
    unsigned first_field; 
    unsigned         n_fields;    
    unsigned         depth;       
    unsigned unit_bits;

    unsigned emit_num, emit_den;
  } dp_wfm_stage_t;

  typedef struct
  {
    dp_wfm_field_t field[DP_WFM_FRAME_MAX_FIELDS];
    unsigned    n_fields;
    dp_wfm_stage_t stage[DP_WFM_FRAME_MAX_STAGES];
    unsigned    n_stages;
  } dp_wfm_frame_desc_t;

  typedef struct
  {
    size_t   field_off[DP_WFM_FRAME_MAX_FIELDS];  
    size_t   field_bits[DP_WFM_FRAME_MAX_FIELDS]; 
    unsigned n_fields;

    dp_wfm_frame_span_t stage[DP_WFM_FRAME_MAX_STAGES]; 
    unsigned   n_stages;

    size_t frame_bits; 
    size_t out_bits;   
  } dp_wfm_frame_desc_layout_t;

  typedef struct
  {
    unsigned units;     
    unsigned ok;        
    unsigned corrected; 
    unsigned leading;
    unsigned symbols;   
    int      checked;   
  } dp_wfm_frame_stage_rx_t;

  typedef struct
  {
    dp_wfm_frame_stage_rx_t stage[DP_WFM_FRAME_MAX_STAGES];
    unsigned             n_stages;
    unsigned             checked; 
  } dp_wfm_frame_rx_t;

  typedef struct
  {
    uint32_t kind;

    int (*in_unit) (const dp_wfm_stage_t *st, uint8_t *bits, size_t n,
                    void *user);

    size_t (*emit) (const dp_wfm_stage_t *st, const uint8_t *in, size_t n,
                    uint8_t *out, size_t max_out, void *user);

    int (*undo) (const dp_wfm_stage_t *st, uint8_t *bits, size_t n,
                 dp_wfm_frame_stage_rx_t *rx, void *user);
  } dp_wfm_stage_op_t;

  typedef struct
  {
    const dp_wfm_stage_op_t *op;   
    unsigned              n_op; 
    void                 *user; 
  } dp_wfm_frame_ops_t;

  int dp_wfm_frame_field_index (const dp_wfm_frame_desc_t *d,
                                const char                *name);

  int dp_wfm_frame_add_field (dp_wfm_frame_desc_t *d, const char *name,
                           const dp_wfm_seq_t *seq, size_t reps);

  int dp_wfm_frame_add_derived (dp_wfm_frame_desc_t *d, const char *name,
                             size_t bits);

  int dp_wfm_frame_add_stage (dp_wfm_frame_desc_t *d, uint32_t kind,
                           const char *first, const char *last);

  int dp_wfm_frame_add_stage_at (dp_wfm_frame_desc_t *d, uint32_t kind,
                                 unsigned first, unsigned n_fields);

  int dp_wfm_frame_set_count (dp_wfm_frame_desc_t *d, const char *name,
                              const char *first, const char *last,
                              unsigned unit_bits, int offset);

  int dp_wfm_frame_set_marker (dp_wfm_frame_desc_t *d, const char *name);

  int dp_wfm_frame_set_fixed (dp_wfm_frame_desc_t *d, const char *name);

  int dp_wfm_frame_desc_resize (dp_wfm_frame_desc_t *d, uint64_t count,
                                const char **why);

  size_t dp_wfm_frame_desc_max_bits (const dp_wfm_frame_desc_t *d);

  size_t dp_wfm_frame_desc_min_bits (const dp_wfm_frame_desc_t *d);

  int dp_wfm_frame_desc_data_field (const dp_wfm_frame_desc_t *d,
                                    size_t *bits);

  size_t dp_wfm_frame_desc_gap (const dp_wfm_frame_desc_t *d);

  int dp_wfm_frame_desc_marker (const dp_wfm_frame_desc_t *d, uint8_t *marker,
                                size_t max, size_t *len, size_t *off,
                                size_t *gap, const char **why);

  size_t dp_wfm_seq_bits (const dp_wfm_seq_t *s, uint8_t *out, size_t max_out);

  dp_pn_state_t *dp_wfm_seq_pn_create (const dp_wfm_seq_t *s);

  size_t dp_wfm_field_render (const dp_wfm_field_t *f, uint8_t *out,
                              size_t max_out);

  int dp_wfm_field_parse (const char *spec, dp_wfm_field_t *field,
                          uint8_t **owned, const char **why);

  int dp_wfm_parse_u64 (const char *p, size_t n, uint64_t *v);

  size_t dp_wfm_field_format (const dp_wfm_field_t *field, char *buf,
                              size_t cap);

  size_t dp_wfm_field_bits (const char *spec, uint8_t *out, size_t max_out,
                            const char **why);

  size_t dp_wfm_frame_assemble (const dp_wfm_frame_desc_t *d,
                             const dp_wfm_frame_ops_t *ops, uint8_t *out,
                             size_t max_out);

  size_t dp_wfm_frame_assemble_data (const dp_wfm_frame_desc_t *d,
                                     const dp_wfm_frame_ops_t *ops,
                                     const uint8_t *data, uint8_t *out,
                                     size_t max_out);

  int dp_wfm_frame_desc_layout (const dp_wfm_frame_desc_t  *d,
                             dp_wfm_frame_desc_layout_t *out);

  int dp_wfm_frame_fixed (dp_wfm_frame_desc_t *d, const dp_wfm_seq_t *preamble,
                          size_t reps, const dp_wfm_seq_t *sync,
                          const dp_wfm_seq_t *payload, int crc);

  size_t dp_wfm_dsss_desc_nchips (const dp_wfm_frame_desc_t *d, size_t acq_len,
                               size_t acq_reps, size_t data_len);

  size_t dp_wfm_dsss_desc_chips (const dp_wfm_frame_desc_t *d,
                              const dp_wfm_frame_ops_t *ops,
                              const uint8_t *acq_code, size_t acq_len,
                              size_t acq_reps, const uint8_t *data_code,
                              size_t data_len, uint8_t *out, size_t max_out);

  size_t dp_wfm_dsss_desc_chips_data (
      const dp_wfm_frame_desc_t *d, const dp_wfm_frame_ops_t *ops,
      const uint8_t *data, const uint8_t *acq_code, size_t acq_len,
      size_t acq_reps, const uint8_t *data_code, size_t data_len, uint8_t *out,
      size_t max_out);

  int dp_wfm_frame_check (const dp_wfm_frame_desc_t *d, const dp_wfm_frame_ops_t *ops,
                       uint8_t *bits, dp_wfm_frame_rx_t *rx);

  dp_wfm_frame_stage_rx_t dp_wfm_frame_rx_total (const dp_wfm_frame_rx_t *rx);

  int dp_wfm_frame_desc_crc_ok (const dp_wfm_frame_desc_t *d,
                             const uint8_t          *rx_bits);

  int dp_wfm_frame_desc_field (const dp_wfm_frame_desc_t *d,
                               const uint8_t *rx_bits, size_t rx_len,
                               const char *name, uint64_t *value,
                               const char **why);

  size_t dp_wfm_frame_desc_field_bits (const dp_wfm_frame_desc_t *d,
                                       const uint8_t *rx_bits, size_t rx_len,
                                       const char *name, uint8_t *out,
                                       size_t max, const char **why);

  int dp_wfm_frame_desc_rx (const dp_wfm_frame_desc_t *d, uint8_t *sync,
                            size_t sync_max, size_t *sync_len,
                            size_t *frame_syms, const char **why);


#ifdef __cplusplus
}
#endif

#endif /* DP_WFM_FRAME_H */
```


