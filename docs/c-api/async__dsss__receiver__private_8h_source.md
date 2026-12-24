

# File async\_dsss\_receiver\_private.h

[**File List**](files.md) **>** [**async\_dsss\_receiver**](dir_565c73e0c8995e904663dd9fb6485ceb.md) **>** [**async\_dsss\_receiver\_private.h**](async__dsss__receiver__private_8h.md)

[Go to the documentation of this file](async__dsss__receiver__private_8h.md)


```C++

#ifndef ASYNC_DSSS_RECEIVER_PRIVATE_H
#define ASYNC_DSSS_RECEIVER_PRIVATE_H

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
#define ADR_SETTLE_JITTER 0.29
#define ADR_SETTLE_SHIFT 0.32
#define ADR_SETTLE_OPEN 0.73
#define ADR_SETTLE_SCATTER 0.036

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

#endif /* ASYNC_DSSS_RECEIVER_PRIVATE_H */
```


