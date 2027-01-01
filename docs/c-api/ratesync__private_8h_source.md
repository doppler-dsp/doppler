

# File ratesync\_private.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**ratesync**](dir_6debd7d9ad90888bb5b8a40a122d95e8.md) **>** [**ratesync\_private.h**](ratesync__private_8h.md)

[Go to the documentation of this file](ratesync__private_8h.md)


```C++

#ifndef DP_RATESYNC_PRIVATE_H
#define DP_RATESYNC_PRIVATE_H

#include "doppler/ratesync/ratesync_core.h"

#ifdef __cplusplus
extern "C"
{
#endif

/* The measured numbers of dp_ratesync_settle_rule(), each the worst
   over 4 to 10 dB and timing bandwidths of 0.0025 to 0.01 (doppler#4040).
   `validate_mpsk_receiver_dttl --settle N` prints them and its --check holds
   them. `bn` is the timing loop's bandwidth, the errors are in symbols. */
#define DP_RATESYNC_SETTLE_JITTER 0.29
#define DP_RATESYNC_SETTLE_SHIFT 0.32
#define DP_RATESYNC_SETTLE_OPEN 0.73
#define DP_RATESYNC_SETTLE_SCATTER 0.036

static inline double
dp_ratesync_loop_next_read (const dp_ratesync_loop_t *l, double decim,
                            uint64_t term_in, double delay)
{
  return decim * ((double)term_in + dp_resamp_get_ctrl_lead (l->term))
         - delay;
}

static inline size_t
dp_ratesync_loop_outputs_to_strobe (const dp_ratesync_loop_t *l)
{
  if (l->seed_left)
    return 1u;
  const size_t at = (size_t)(l->out_count % l->m);
  return (size_t)l->prime_left + (at ? l->m - at : 0u) + 1u;
}

int dp_ratesync_loop_seed_eye (dp_ratesync_loop_t *l, double decim,
                               double t_next, double eye, double rate,
                               int set_rate);

int dp_ratesync_acquire_block (dp_timing_est_state_t *est, size_t symbols,
                               double quality, int *run, uint64_t *origin,
                               uint64_t index, float _Complex x,
                               double *eye);

/* The instant, on the input's timeline, that the terminal stage's next
   output reads. The inputs the stage has been handed and its accumulator's
   lead say where on its own timeline, the decimation ahead of it scales
   that to inputs, and the cascade's group delay is what an output lags the
   input by: dp_ratesync_loop_next_read() on RateSync's fields, the one
   statement every owner of the loop seeds by. The cascade must be bound
   (s->loop.term). */
static inline double
dp_ratesync_next_read (const dp_ratesync_state_t *s)
{
  return dp_ratesync_loop_next_read (&s->loop, s->decim, s->term_in,
                                     s->delay);
}

#ifdef __cplusplus
}
#endif

#endif /* DP_RATESYNC_PRIVATE_H */
```


