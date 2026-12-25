

# File hbdecim\_q15\_core.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**hbdecim\_q15**](dir_0dbd0f8cb615d6b620ef5cfddeb71b4a.md) **>** [**hbdecim\_q15\_core.h**](hbdecim__q15__core_8h.md)

[Go to the documentation of this file](hbdecim__q15__core_8h.md)


```C++

#ifndef DP_HBDECIM_Q15_CORE_H
#define DP_HBDECIM_Q15_CORE_H

#include <stddef.h>
#include <stdint.h>
#include "doppler/dp_state.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    size_t   num_taps;    
    size_t   K;           
    size_t   K_pad;       
    size_t   centre;      
    int      fir_on_even; 
    /* Q15 FIR branch coefficients, zero-padded to K_pad entries.
     * Scaled by 0.5 at create() to match the halfband polyphase identity.
     * Allocated with 32-byte alignment for AVX2 aligned loads.            */
    int16_t *coeffs;      
    /* Dual-write delay rings: even- and odd-indexed input samples split
     * into separate I and Q arrays for contiguous SIMD access.            */
    int16_t *even_I;      
    int16_t *even_Q;      
    int16_t *odd_I;       
    int16_t *odd_Q;       
    size_t   cap;         
    size_t   mask;        
    size_t   even_head;   
    size_t   odd_head;    
    int      has_pending; 
    int16_t  pending_I;   
    int16_t  pending_Q;   
    size_t   consumed;    
} dp_hbdecim_q15_state_t;

dp_hbdecim_q15_state_t *dp_hbdecim_q15_create(size_t num_taps, const float *h);

void dp_hbdecim_q15_destroy(dp_hbdecim_q15_state_t *r);

void dp_hbdecim_q15_reset(dp_hbdecim_q15_state_t *r);

size_t dp_hbdecim_q15_execute(dp_hbdecim_q15_state_t *r,
                           const int16_t *in, size_t n_in,
                           int16_t *out, size_t max_out);

size_t dp_hbdecim_q15_consumed(const dp_hbdecim_q15_state_t *r);

size_t dp_hbdecim_q15_execute_max_out(dp_hbdecim_q15_state_t *r);

double dp_hbdecim_q15_get_rate(const dp_hbdecim_q15_state_t *r);

size_t dp_hbdecim_q15_get_num_taps(const dp_hbdecim_q15_state_t *r);

/* ── Serializable state (standard bytes interface; see dp_state.h) ──────────
 * Field-wise: pack four dual-write rings + heads + pending; coeffs restored by create. */
#define DP_HBDECIM_Q15_STATE_MAGIC DP_FOURCC ('H','B','1','5')
#define DP_HBDECIM_Q15_STATE_VERSION 1u
size_t dp_hbdecim_q15_state_bytes (const dp_hbdecim_q15_state_t *state);
void dp_hbdecim_q15_get_state (const dp_hbdecim_q15_state_t *state, void *blob);
int dp_hbdecim_q15_set_state (dp_hbdecim_q15_state_t *state, const void *blob);

#ifdef __cplusplus
}
#endif

#endif /* HBDECIM_Q15_CORE_H */
```


