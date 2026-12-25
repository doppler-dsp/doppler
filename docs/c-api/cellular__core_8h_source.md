

# File cellular\_core.h

[**File List**](files.md) **>** [**cellular**](dir_feb6daa47ccb71b2314a3b4965a71c8d.md) **>** [**cellular\_core.h**](cellular__core_8h.md)

[Go to the documentation of this file](cellular__core_8h.md)


```C++

#ifndef DP_CELLULAR_CORE_H
#define DP_CELLULAR_CORE_H

#include "doppler/clib_common.h"
#include "doppler/jm_perf.h"
#include "doppler/ofdm/ofdm_core.h"
#include "doppler/gold/gold_core.h"
#include "doppler/fft/fft_core.h"
#include "doppler/pn/pn_core.h"
#ifdef __cplusplus
extern "C" {
#endif

#define DP_CELLULAR_LTE 0
#define DP_CELLULAR_NR 1

#define DP_CELLULAR_QPSK 0
#define DP_CELLULAR_QAM16 1
#define DP_CELLULAR_QAM64 2
#define DP_CELLULAR_QAM256 3

#define DP_CELLULAR_N_SYM 140u

#define DP_CELLULAR_RE_DATA 0u
#define DP_CELLULAR_RE_STANDIN 1u
#define DP_CELLULAR_RE_FIXED 2u

typedef struct {
    int      standard;        
    uint32_t n_rb;            
    uint32_t cell_id;         
    int      constellation;   
    uint32_t n_fft;           
    uint32_t control_symbols; 
    uint32_t window;          
    uint32_t bits;            
    uint32_t n_occ;           
    uint8_t *kind;            
    size_t   n_points;        
    float _Complex *pts;      
    dp_ofdm_state_t *ofdm;    
    size_t data_bits;         
    size_t frame_len;         
    double fs;                
} dp_cellular_state_t;

dp_cellular_state_t *dp_cellular_create(int standard, uint32_t n_rb, uint32_t cell_id, int constellation, uint32_t n_fft, uint32_t control_symbols, uint32_t window, const char **why);

uint32_t dp_cellular_n_rb_for_bandwidth(int standard, double bandwidth);

uint32_t dp_cellular_n_fft_default(int standard, uint32_t n_rb);

uint32_t dp_cellular_control_symbols_default(int standard);

void dp_cellular_destroy(dp_cellular_state_t *state);

void dp_cellular_reset(dp_cellular_state_t *state);

size_t dp_cellular_points_max_out(dp_cellular_state_t *state, size_t n_in);

int64_t dp_cellular_points(dp_cellular_state_t *state, const uint8_t *in, size_t n_in, float _Complex *out, size_t max_out, const char **why);

size_t dp_cellular_frame_max_out(dp_cellular_state_t *state, size_t n_in);

int64_t dp_cellular_frame(dp_cellular_state_t *state, const uint8_t *in, size_t n_in, float _Complex *out, size_t max_out, const char **why);

int64_t dp_cellular_frame_tail(dp_cellular_state_t *state, const uint8_t *in,
                               size_t n_in, float _Complex *out,
                               size_t max_out, const char **why);

size_t dp_cellular_rs_sequence(uint32_t c_init, float _Complex *out, size_t n);

#define DP_CELLULAR_GOLD_NC 1600u

dp_gold_state_t *dp_cellular_gold_create(uint32_t c_init);
#ifdef __cplusplus
}
#endif

#endif /* DP_CELLULAR_CORE_H */
```


