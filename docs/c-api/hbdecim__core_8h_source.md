

# File hbdecim\_core.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**hbdecim**](dir_29792a392a590bbead7fbef545faea73.md) **>** [**hbdecim\_core.h**](hbdecim__core_8h.md)

[Go to the documentation of this file](hbdecim__core_8h.md)


```C++

#ifndef DP_HBDECIM_CORE_H
#define DP_HBDECIM_CORE_H

#include "doppler/clib_common.h"
#include "doppler/dp_state.h"

#ifdef __cplusplus
extern "C"
{
#endif

  typedef struct
  {
    size_t num_taps; 
    size_t centre;   
    int fir_on_even; 
    float *h;        
    /* Even delay line: stores x[2m], x[2m-2], ...
     * Dual-write ring: 2 × even_cap elements.                       */
    float _Complex *even_buf; 
    size_t even_cap;  
    size_t even_mask; 
    size_t even_head; 
    /* Odd delay line: stores x[2m+1], x[2m-1], ...
     * Shares even_cap and even_mask with even_buf.                  */
    float _Complex *odd_buf; 
    size_t odd_head; 
    int has_pending;        
    float _Complex pending; 
    size_t consumed; 
  } dp_hbdecim_state_t;

  dp_hbdecim_state_t *dp_hbdecim_create (size_t num_taps, const float *h);

  void dp_hbdecim_destroy (dp_hbdecim_state_t *r);

  void dp_hbdecim_reset (dp_hbdecim_state_t *r);

  /* Serializable state (reusable elastic-resume convention): the even/odd
   * dual-write delay rings, their heads, and the pending even sample.  Coeffs
   * and sizes are config (rebuilt from num_taps on the resumed instance). */

  /* Standard bytes interface; see dp_state.h. */
#define DP_HBDECIM_STATE_MAGIC DP_FOURCC ('H', 'B', 'D', 'C')
#define DP_HBDECIM_STATE_VERSION 1u

  size_t dp_hbdecim_state_bytes (const dp_hbdecim_state_t *r);
  void dp_hbdecim_get_state (const dp_hbdecim_state_t *r, void *blob);
  int dp_hbdecim_set_state (dp_hbdecim_state_t *r, const void *blob);

  size_t dp_hbdecim_execute (dp_hbdecim_state_t *r, const float _Complex *in,
                          size_t num_in, float _Complex *out, size_t max_out);

  size_t dp_hbdecim_consumed (const dp_hbdecim_state_t *r);

  double dp_hbdecim_get_rate (const dp_hbdecim_state_t *r);

  size_t dp_hbdecim_get_num_taps (const dp_hbdecim_state_t *r);

  double dp_hbdecim_dc_gain (const dp_hbdecim_state_t *r);

  double dp_hbdecim_get_group_delay (const dp_hbdecim_state_t *r);

#ifdef __cplusplus
}
#endif

#endif /* DP_HBDECIM_CORE_H */
```


