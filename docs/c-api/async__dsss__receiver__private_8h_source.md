

# File async\_dsss\_receiver\_private.h

[**File List**](files.md) **>** [**async\_dsss\_receiver**](dir_565c73e0c8995e904663dd9fb6485ceb.md) **>** [**async\_dsss\_receiver\_private.h**](async__dsss__receiver__private_8h.md)

[Go to the documentation of this file](async__dsss__receiver__private_8h.md)


```C++

#ifndef DP_ASYNC_DSSS_RECEIVER_PRIVATE_H
#define DP_ASYNC_DSSS_RECEIVER_PRIVATE_H

#include "doppler/async_dsss_receiver/async_dsss_receiver_core.h"
#include "doppler/correlator/correlator_core.h"

#include <math.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* The measured numbers of dp_async_dsss_receiver_settle_rule(), each the worst
   over 4 to 10 dB and timing bandwidths of 0.0025 to 0.01 (doppler#4040).
   `validate_mpsk_receiver_dttl --settle N` prints them and its --check holds
   them. `bn` is the timing loop's bandwidth, the errors are in symbols. */
#define DP_ADR_SETTLE_JITTER 0.29
#define DP_ADR_SETTLE_SHIFT 0.32
#define DP_ADR_SETTLE_OPEN 0.73
#define DP_ADR_SETTLE_SCATTER 0.036

dp_async_dsss_receiver_state_t *dp__async_dsss_receiver_create_cold (
    const uint8_t *code, size_t code_len, double chip_rate, double symbol_rate,
    double sample_rate, int m, double cn0_dbhz, double pfa, double pd,
    double doppler_uncertainty, size_t segments, size_t sps, int differential,
    double refine_max_error_db, size_t refine_samples_per_symbol,
    double refine_design_margin_db, size_t refine_n_fft,
    size_t refine_zero_pad, bool refine_sequential, size_t refine_max_n_blocks,
    double carrier_freq_hz, double lost_confirm_s, bool reacquire,
    double code_only_s, double doppler_rate, bool refine);

int dp_async_dsss_receiver_set_pooled (dp_async_dsss_receiver_state_t *state,
                                       bool on);

int dp_async_dsss_receiver_set_search_only (
    dp_async_dsss_receiver_state_t *state, size_t n_picks);

size_t dp_async_dsss_receiver_take_picks (
    dp_async_dsss_receiver_state_t *state, double *chip_phase,
    double *doppler_hz, double *cn0_dbhz, size_t max);

int dp__async_dsss_receiver_refine_decided (
    const dp_async_dsss_receiver_state_t *state);

static inline void
dp__async_dsss_receiver_sym_t_off (dp_async_dsss_receiver_state_t *s, int off)
{
  s->sym_t_off = off != 0;
}

#ifdef __cplusplus
}
#endif

#endif /* DP_ASYNC_DSSS_RECEIVER_PRIVATE_H */
```


