

# File mpsk\_receiver\_private.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**mpsk\_receiver**](dir_7dd9db0064eee02f2344cc7ae60c611e.md) **>** [**mpsk\_receiver\_private.h**](mpsk__receiver__private_8h.md)

[Go to the documentation of this file](mpsk__receiver__private_8h.md)


```C++

#ifndef DP_MPSK_RECEIVER_PRIVATE_H
#define DP_MPSK_RECEIVER_PRIVATE_H

#include "doppler/mpsk_receiver/mpsk_receiver_core.h"

#include <stddef.h>

#ifdef __cplusplus
extern "C"
{
#endif

size_t dp__mpsk_receiver_steps_at (dp_mpsk_receiver_state_t *state,
                                   const float _Complex *x, size_t x_len,
                                   float _Complex *out, double *at,
                                   size_t max_out);

dp_mpsk_receiver_state_t *dp__mpsk_receiver_create_ted (
    int m, double sps, size_t m_out, int pulse, double rrc_beta,
    int rrc_span, double bn_carrier, double zeta, double bn_timing,
    double lock_thresh, double init_norm_freq, int differential,
    size_t num_phases, int agc, double bn_agc_ratio, int ted);

int dp__mpsk_receiver_set_block_lock (dp_mpsk_receiver_state_t *state,
                                      uint32_t len, double pfa, uint32_t n_up,
                                      uint32_t n_down);

#ifdef __cplusplus
}
#endif

#endif /* DP_MPSK_RECEIVER_PRIVATE_H */
```


