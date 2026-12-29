

# File frame\_core.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**frame**](dir_f1fb4d4532bf7057e52e2ed064f78108.md) **>** [**frame\_core.h**](frame__core_8h.md)

[Go to the documentation of this file](frame__core_8h.md)


```C++

#ifndef DP_FRAME_CORE_H
#define DP_FRAME_CORE_H

#include "doppler/ccsds/ccsds_415_frame.h"
#include "doppler/clib_common.h"
#include "doppler/jm_perf.h"
#include "doppler/pn/pn_core.h"
#include "doppler/gold/gold_core.h"
#include "doppler/wfm/wfm_frame.h" /* the descriptor and its layout — the one SSOT */
#include "doppler/conv/conv_core.h"
#include "doppler/rs/rs_core.h"
#include "doppler/cvt/cvt_core.h"
#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    dp_wfm_frame_desc_t d;
    dp_wfm_frame_desc_layout_t dl;
    int rx_checked;
    int rx_units;
    int rx_ok;
    int rx_symbols;
    uint8_t *own[DP_WFM_FRAME_MAX_FIELDS];
    uint8_t *one;
    int built;
/*<<property_struct_fields>>*/
  size_t nbits;
} dp_frame_state_t;

dp_frame_state_t *dp_frame_create(const uint8_t *preamble, size_t preamble_len, const uint8_t *sync, size_t sync_len, const uint8_t *payload, size_t payload_len, int crc);

dp_frame_state_t *dp_frame_create_ccsds415(size_t data_octets, int scid, int vcid, int seq, size_t gap_sym, const char **why);

void dp_frame_destroy(dp_frame_state_t *state);

size_t dp_frame_bits_max_out(dp_frame_state_t *state, size_t n);

size_t dp_frame_bits(dp_frame_state_t *state, size_t n, uint8_t *out, size_t max_out);

size_t dp_frame_desc_bits(dp_frame_state_t *state, size_t n, uint8_t *out, size_t max_out, const char **why);

size_t dp_frame_bits_data_max_out(dp_frame_state_t *state, size_t data_len);

size_t dp_frame_bits_data(dp_frame_state_t *state, const uint8_t *data, size_t data_len, uint8_t *out, size_t max_out, const char **why);

int dp_frame_crc_ok(dp_frame_state_t *state, const uint8_t *rx_bits, size_t rx_bits_len);

dp_frame_state_t *dp_frame_create_desc(const uint8_t *preamble, size_t preamble_len, const uint8_t *sync, size_t sync_len, const uint8_t *payload, size_t payload_len, int crc);

int dp_frame_add_field(dp_frame_state_t *state, const char *name, const uint8_t *bits, size_t bits_len);

int dp_frame_add_stage(dp_frame_state_t *state, int kind, uint32_t first_field,
                    uint32_t n_fields, uint32_t depth, uint32_t emit_num,
                    uint32_t emit_den, uint32_t unit_bits);

int dp_frame_build(dp_frame_state_t *state);

int dp_frame_field_index(dp_frame_state_t *state, const char *name);

int dp_frame_name_field(dp_frame_state_t *state, uint32_t index, const char *name);

int dp_frame_add_derived(dp_frame_state_t *state, const char *name, size_t bits);

int dp_frame_set_count(dp_frame_state_t *state, const char *name,
                       const char *first, const char *last,
                       uint32_t unit_bits, int offset);

int dp_frame_set_marker(dp_frame_state_t *state, const char *name);

int dp_frame_set_fixed(dp_frame_state_t *state, const char *name);

int dp_frame_add_data(dp_frame_state_t *state, const char *name, size_t len);

int dp_frame_add_stage_over(dp_frame_state_t *state, int kind, const char *first,
                         const char *last, uint32_t depth,
                         uint32_t unit_bits, uint32_t emit_num,
                         uint32_t emit_den);


typedef struct {
    int      passed;    
    uint32_t stages;    
    uint32_t checked;   
    uint32_t units;     
    uint32_t ok;        
    uint32_t corrected; 
    uint32_t symbols;   
} dp_frame_check_t;

dp_frame_check_t dp_frame_check(dp_frame_state_t *state, const uint8_t *rx_bits, size_t rx_bits_len);

size_t dp_frame_deframe(dp_frame_state_t *state, const uint8_t *rx_bits, size_t rx_bits_len, uint8_t *out, size_t max_out);

size_t dp_frame_deframe_max_out(dp_frame_state_t *state, size_t rx_bits_len);


size_t dp_frame_n_fields(dp_frame_state_t *state);

size_t dp_frame_n_stages(dp_frame_state_t *state);

size_t dp_frame_field_off(dp_frame_state_t *state, size_t i);

size_t dp_frame_field_bits(dp_frame_state_t *state, size_t i);

size_t dp_frame_stage_first(dp_frame_state_t *state, size_t i);

size_t dp_frame_stage_bits(dp_frame_state_t *state, size_t i);

int64_t dp_frame_read_field(dp_frame_state_t *state, const uint8_t *rx_bits, size_t rx_bits_len, const char * name, const char **why);
size_t dp_frame_read_field_bits_max_out(dp_frame_state_t *state, size_t rx_bits_len);
size_t dp_frame_read_field_bits(dp_frame_state_t *state, const uint8_t *rx_bits, size_t rx_bits_len, const char * name, uint8_t *out, size_t max_out, const char **why);
#ifdef __cplusplus
}
#endif

#endif /* FRAME_CORE_H */
```


