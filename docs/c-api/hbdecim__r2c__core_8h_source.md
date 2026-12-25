

# File hbdecim\_r2c\_core.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**hbdecim**](dir_29792a392a590bbead7fbef545faea73.md) **>** [**hbdecim\_r2c\_core.h**](hbdecim__r2c__core_8h.md)

[Go to the documentation of this file](hbdecim__r2c__core_8h.md)


```C++

#ifndef DP_HBDECIM_R2C_CORE_H
#define DP_HBDECIM_R2C_CORE_H

#include "doppler/clib_common.h"
#include "doppler/dp_state.h"

#ifdef __cplusplus
extern "C"
{
#endif

  typedef struct dp_hbdecim_r2c_state dp_hbdecim_r2c_state_t;

  dp_hbdecim_r2c_state_t *dp_hbdecim_r2c_create (size_t       num_taps,
                                                 const float *h);

  void dp_hbdecim_r2c_destroy (dp_hbdecim_r2c_state_t *r);

  void dp_hbdecim_r2c_reset (dp_hbdecim_r2c_state_t *r);

  double dp_hbdecim_r2c_get_rate (const dp_hbdecim_r2c_state_t *r);

  size_t dp_hbdecim_r2c_get_num_taps (const dp_hbdecim_r2c_state_t *r);

  double dp_hbdecim_r2c_get_group_delay (const dp_hbdecim_r2c_state_t *r);

  size_t dp_hbdecim_r2c_execute (dp_hbdecim_r2c_state_t *r, const float *in,
                              size_t num_in, float _Complex *out,
                              size_t max_out);

  size_t dp_hbdecim_r2c_consumed (const dp_hbdecim_r2c_state_t *r);

  /* ── Serializable state (reusable elastic-resume convention) ──────────────
   * Mutable per-stream state only — the even/odd delay rings, their write
   * heads, the pending even sample, and the output parity.  Coefficients and
   * sizes are config (rebuilt from num_taps on the resumed instance).  Size is
   * derived from even_cap, so a same-num_taps instance round-trips exactly. */

  /* Standard bytes interface; see dp_state.h. */
#define DP_HBDECIM_R2C_STATE_MAGIC DP_FOURCC ('H', 'B', 'R', '2')
#define DP_HBDECIM_R2C_STATE_VERSION 1u

  size_t dp_hbdecim_r2c_state_bytes (const dp_hbdecim_r2c_state_t *r);
  void dp_hbdecim_r2c_get_state (const dp_hbdecim_r2c_state_t *r, void *blob);
  int dp_hbdecim_r2c_set_state (dp_hbdecim_r2c_state_t *r, const void *blob);

#ifdef __cplusplus
}
#endif

#endif /* DP_HBDECIM_R2C_CORE_H */
```


