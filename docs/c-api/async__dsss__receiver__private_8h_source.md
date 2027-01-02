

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

dp_async_dsss_receiver_state_t *dp__async_dsss_receiver_create_cold (
    const uint8_t *code, size_t code_len, double chip_rate, double symbol_rate,
    double sample_rate, int m, double cn0_dbhz, double pfa, double pd,
    double doppler_uncertainty, size_t segments, size_t sps, int differential,
    double refine_max_error_db, size_t refine_samples_per_symbol,
    double refine_design_margin_db, size_t refine_n_fft,
    size_t refine_zero_pad, bool refine_sequential, size_t refine_max_n_blocks,
    double carrier_freq_hz, double fade_hold_s, bool reacquire,
    const dp_wfm_frame_desc_t *frame, double doppler_rate, bool refine,
    int max_errors, size_t target_errors, double conf, const char **why);

int dp__async_dsss_receiver_set_frame (dp_async_dsss_receiver_state_t *state,
                                       const dp_wfm_frame_desc_t      *frame,
                                       int max_errors, size_t target_errors,
                                       double conf, const char **why);

void dp__async_dsss_receiver_gather_frames (
    dp_async_dsss_receiver_state_t *state);

const dp_frame_reader_state_t *
dp__async_dsss_receiver_reader (const dp_async_dsss_receiver_state_t *state);

void dp__async_dsss_receiver_release (dp_async_dsss_receiver_state_t *state);

void dp__async_dsss_receiver_end_after (dp_async_dsss_receiver_state_t *state,
                                        const float _Complex *x, size_t x_len);

int dp_async_dsss_receiver_set_pooled (dp_async_dsss_receiver_state_t *state,
                                       bool on);

int dp_async_dsss_receiver_set_search_only (
    dp_async_dsss_receiver_state_t *state, size_t n_picks);

int dp__async_dsss_receiver_dwell_ends_in (
    const dp_async_dsss_receiver_state_t *state, size_t x_len);

bool dp__async_dsss_receiver_is_sidelobe (
    const dp_async_dsss_receiver_state_t *state,
    const dp_correlator_hit_t *cand, const dp_correlator_hit_t *const *em,
    const double *stat, size_t n, double gate);

size_t dp_async_dsss_receiver_take_picks (
    dp_async_dsss_receiver_state_t *state, double *chip_phase,
    double *doppler_hz, double *cn0_dbhz, size_t max);

int dp__async_dsss_receiver_refine_decided (
    const dp_async_dsss_receiver_state_t *state);

const double *dp__async_dsss_receiver_get_strobes (
    const dp_async_dsss_receiver_state_t *state, size_t *n);

size_t dp__async_dsss_receiver_events_max (
    const dp_async_dsss_receiver_state_t *state, size_t x_len, size_t calls);

#ifdef __cplusplus
}
#endif

#endif /* DP_ASYNC_DSSS_RECEIVER_PRIVATE_H */
```


