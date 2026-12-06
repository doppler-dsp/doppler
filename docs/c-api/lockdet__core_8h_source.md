

# File lockdet\_core.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**lockdet**](dir_0a3dcc380b80b2c01366f0cb5ed7ee07.md) **>** [**lockdet\_core.h**](lockdet__core_8h.md)

[Go to the documentation of this file](lockdet__core_8h.md)


```C++

#ifndef DP_LOCKDET_CORE_H
#define DP_LOCKDET_CORE_H

#include "doppler/clib_common.h"
#include "doppler/dp_state.h"
#include "doppler/jm_perf.h"
#include "doppler/util/util_core.h" /* dp_saturate() — the NaN policy, shared */
#include <math.h>
#ifdef __cplusplus
extern "C"
{
#endif

  typedef struct
  {
    double up_thresh;   
    double down_thresh; 
    uint32_t n_up;      
    uint32_t n_down;    
    uint32_t cnt;       
    int locked;         
    /* The hold (off when hold_n == 0; see dp_lockdet_configure_hold()).
     * A block of hold_n looks counts the decision flips inside it; at the
     * block's end a live lock is dropped if the flips reached hold_k. The
     * previous decision is not stored: it is `locked` as it stood before
     * the look being stepped. */
    uint32_t hold_n;     
    uint32_t hold_k;     
    uint32_t hold_i;     
    uint32_t hold_flips; 
  } dp_lockdet_state_t;

  JM_FORCEINLINE int
  dp_lockdet_state_ok (const dp_lockdet_state_t *s)
  {
    if (s->locked != 0 && s->locked != 1)
      return 0;
    if (s->hold_n == 0)
      return s->hold_i == 0 && s->hold_flips == 0;
    /* A block closes at hold_n looks, so a live block is short of it, and
     * its flips are between its own looks: at most hold_i - 1 of them. */
    if (s->hold_i >= s->hold_n)
      return 0;
    return s->hold_flips <= (s->hold_i ? s->hold_i - 1 : 0);
  }

  typedef struct
  {
    double   up_thresh;   
    double   down_thresh; 
    uint32_t n_up;        
    uint32_t n_down;      
  } dp_lockdet_rule_t;

  JM_FORCEINLINE dp_lockdet_rule_t
  dp_lockdet_rule (const dp_lockdet_state_t *s)
  {
    dp_lockdet_rule_t r;
    r.up_thresh   = s->up_thresh;
    r.down_thresh = s->down_thresh;
    r.n_up        = s->n_up;
    r.n_down      = s->n_down;
    return r;
  }

  void dp_lockdet_init(dp_lockdet_state_t *state, double up_thresh,
                    double down_thresh, uint32_t n_up, uint32_t n_down);

  dp_lockdet_state_t *dp_lockdet_create(double up_thresh, double down_thresh,
                                  uint32_t n_up, uint32_t n_down);

  void dp_lockdet_destroy(dp_lockdet_state_t *state);

  void dp_lockdet_configure(dp_lockdet_state_t *state, double up_thresh,
                         double down_thresh, uint32_t n_up, uint32_t n_down);

  void dp_lockdet_configure_hold(dp_lockdet_state_t *state, uint32_t hold_n,
                                 uint32_t hold_k);

  void dp_lockdet_reset(dp_lockdet_state_t *state);

  /* ── Serializable state (standard bytes interface; see dp_state.h) ────────
   * Whole-struct POD snapshot (pointer-free); the decision flag and the
   * in-flight verify run resume exactly.
   */
#define LOCKDET_STATE_MAGIC DP_FOURCC('L', 'K', 'D', 'T')
#define LOCKDET_STATE_VERSION 2u

  size_t dp_lockdet_state_bytes(const dp_lockdet_state_t *state);
  void dp_lockdet_get_state(const dp_lockdet_state_t *state, void *blob);
  int dp_lockdet_set_state(dp_lockdet_state_t *state, const void *blob);

  JM_FORCEINLINE JM_HOT int
  dp_lockdet_step (dp_lockdet_state_t *state, double x)
  {
    /* The decision the caller last saw, which a flip is read against. */
    const int prev = state->locked;

    /* An unknown lock is not a lock. Send a non-finite look to the floor
       through the SHARED primitive rather than encoding the policy here:
       saturate()'s own documentation names a lock statistic as the caller
       that wants NaN at the floor, and until now no lock detector called
       it, so that paragraph described a caller who did not exist.
       Doing the substitution once, up front, is also what keeps the two
       comparisons below plain. NaN fails every comparison, so a detector
       that handles it inline has to encode the policy in the SPELLING of a
       predicate (`!(x >= t)` rather than `x < t`) — which is subtle enough
       that the drop side was written the other way and held the lock lit
       forever on a dead metric.
       The bounds are infinite because the substitution is the only job:
       every finite look, and both infinities, pass through untouched. */
    x = dp_saturate (x, -INFINITY, INFINITY, -INFINITY);

    if (!state->locked)
      {
        if (x > state->up_thresh)
          {
            if (++state->cnt >= state->n_up)
              {
                state->locked = 1;
                state->cnt    = 0;
              }
          }
        else
          state->cnt = 0;
      }
    else
      {
        if (x < state->down_thresh)
          {
            if (++state->cnt >= state->n_down)
              {
                state->locked = 0;
                state->cnt    = 0;
              }
          }
        else
          state->cnt = 0;
      }

    /* The hold, off unless a block length was set. A look after the first
       of its block that changes the decision is a flip; the block closes at
       hold_n looks, and a lock still held then with enough flips is
       dropped. */
    if (state->hold_n)
      {
        if (state->hold_i && state->locked != prev)
          state->hold_flips++;
        if (++state->hold_i >= state->hold_n)
          {
            if (state->locked && state->hold_flips >= state->hold_k)
              {
                state->locked = 0;
                state->cnt    = 0;
              }
            state->hold_i     = 0;
            state->hold_flips = 0;
          }
      }
    return state->locked;
  }

  void dp_lockdet_steps (dp_lockdet_state_t *state, const double *x, int *out,
                      size_t n);

#ifdef __cplusplus
}
#endif

#endif /* LOCKDET_CORE_H */
```


