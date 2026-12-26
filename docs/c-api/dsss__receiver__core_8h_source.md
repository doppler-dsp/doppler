

# File dsss\_receiver\_core.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**dsss\_receiver**](dir_6f60e61f873068f58aa42ec05bfb1a20.md) **>** [**dsss\_receiver\_core.h**](dsss__receiver__core_8h.md)

[Go to the documentation of this file](dsss__receiver__core_8h.md)


```C++

#ifndef DP_DSSS_RECEIVER_CORE_H
#define DP_DSSS_RECEIVER_CORE_H

#include "doppler/RateConverter/RateConverter_core.h"
#include "doppler/correlator/correlator_core.h"
#include "doppler/cic/cic_core.h"
#include "doppler/dll/dll_core.h"
#include "doppler/dp_state.h"
#include "doppler/hbdecim/hbdecim_core.h"
#include "doppler/mpsk_receiver/mpsk_receiver_core.h"
#include "doppler/resamp/resamp_core.h"
#include "doppler/resample/resample_core.h"
#include "doppler/dp_complex.h"
#include <stddef.h>
#include "doppler/costas/costas_core.h"

#ifdef __cplusplus
extern "C"
{
#endif

  typedef struct
  {
    dp_correlator_state_t           *acq; 
    dp_dll_state_t           *dll; 
    dp_RateConverter_state_t *rc;  
    dp_mpsk_receiver_state_t *rx;  
    dp_costas_state_t car;
    size_t         tsamps; 
    float _Complex *car_wiped_buf;
    float _Complex *car_carry_buf;
    size_t         car_carry_len; 
    float _Complex *trk_dll_buf;
    size_t         trk_dll_cap; 
    float _Complex *trk_rc_buf;
    size_t         trk_rc_cap; 
    /* Symbols a call produced past its out, delivered first by the next
     * call (#2469). A fixed capacity, so the blob keeps one size per
     * object, padded like the carry. */
    float _Complex *hold_buf; 
    size_t          hold_len; 
    size_t          hold_cap; 
    float _Complex *steps_buf; 
    size_t          steps_cap; 
    size_t          consumed;  
    uint8_t *code;
    size_t   code_len; 
    /* Config carried across a dll/rc/rx rebuild (create-time or
     * configure_chain_raw()) — everything dp_mpsk_receiver_create() and
     * dp_dll_create() need that isn't re-derived from the acquisition hit. */
    size_t spc;          
    int    m;            
    int    differential; 
    size_t segments; 
    size_t sps;      
    int    n;        
    double chip_rate;   
    double symbol_rate; 
    int      tracking; 
    double   doppler_hz_est; 
    double   cn0_dbhz_est;   
  } dp_dsss_receiver_state_t;

  /* the specification-derived defaults for the pre-despread carrier loop (bn<=0.01 (docs/design/async-dsss-receiver.md)
   * rule + this session's own validated test_costas_core.c/floor-sweep
   * bn_fll=0.03 calibration point) -- hardcoded, not public constructor
   * params, matching how Dll's own bn=0.002/zeta/spacing are already
   * hardcoded (this object's "just works" philosophy: only the signal's
   * physical parameters are required). */
#define DP_DSSS_RX_BN_CARRIER 0.01
#define DP_DSSS_RX_BN_FLL 0.03
#define DP_DSSS_RX_DEMOD_BN_CARRIER 0.01
#define DP_DSSS_RX_DEMOD_BN_TIMING 0.005
#define DP_DSSS_RX_DEMOD_ZETA 0.707

  dp_dsss_receiver_state_t *
  dp_dsss_receiver_create_why (const uint8_t *code, size_t code_len, double chip_rate,
                        double symbol_rate, double sample_rate, int m,
                        double cn0_dbhz,
                        double pfa, double pd, double doppler_uncertainty,
                        size_t segments, size_t sps, int differential, const char **why);

  dp_dsss_receiver_state_t *
  dp_dsss_receiver_create (const uint8_t *code, size_t code_len, double chip_rate,
                        double symbol_rate, double sample_rate, int m,
                        double cn0_dbhz,
                        double pfa, double pd, double doppler_uncertainty,
                        size_t segments, size_t sps, int differential);

  void dp_dsss_receiver_destroy (dp_dsss_receiver_state_t *state);

  void dp_dsss_receiver_reset (dp_dsss_receiver_state_t *state);

  size_t dp_dsss_receiver_steps_max_out (dp_dsss_receiver_state_t *state,
                                         size_t                    x_len);

  size_t dp_dsss_receiver_get_consumed (const dp_dsss_receiver_state_t *state);

  size_t dp_dsss_receiver_steps (dp_dsss_receiver_state_t *state,
                              const float _Complex *x, size_t x_len,
                              float _Complex *out, size_t max_out);

  int dp_dsss_receiver_configure_search_raw (dp_dsss_receiver_state_t *state,
                                          size_t                 doppler_bins,
                                          size_t                 n_noncoh);

  void dp_dsss_receiver_configure_lock_raw (dp_dsss_receiver_state_t *state,
                                         double up_thresh, double down_thresh,
                                         size_t n_looks, double alpha,
                                         uint32_t n_up, uint32_t n_down);

  int dp_dsss_receiver_configure_chain_raw (dp_dsss_receiver_state_t *state,
                                         size_t segments, size_t sps, int n);

  int    dp_dsss_receiver_get_tracking (const dp_dsss_receiver_state_t *state);
  double dp_dsss_receiver_get_doppler_hz (const dp_dsss_receiver_state_t *state);
  double dp_dsss_receiver_get_cn0_dbhz_est (const dp_dsss_receiver_state_t *state);
  size_t dp_dsss_receiver_get_segments (const dp_dsss_receiver_state_t *state);
  size_t dp_dsss_receiver_get_sps (const dp_dsss_receiver_state_t *state);
  int    dp_dsss_receiver_get_n (const dp_dsss_receiver_state_t *state);
  double dp_dsss_receiver_get_chip_phase (const dp_dsss_receiver_state_t *state);
  double dp_dsss_receiver_get_code_rate (const dp_dsss_receiver_state_t *state);
  double dp_dsss_receiver_get_lock (const dp_dsss_receiver_state_t *state);
  double dp_dsss_receiver_get_norm_freq (const dp_dsss_receiver_state_t *state);
  double
  dp_dsss_receiver_get_settle_time (const dp_dsss_receiver_state_t *state);

  /* ── Serializable state (standard bytes interface; see dp_state.h) ──────
   * Composition: acq + car + dll + rc + rx, always all five (a fixed
   * shape -- see the state struct's own doc comment for why `tracking`
   * doesn't gate child presence here). `segments`/`sps`/`n` are the
   * layout key: set_state rejects a blob whose grid disagrees with the
   * live engine's, the same way dp_ddc_extra_t's `rate` is checked before
   * touching any child. `car_carry_len` counts the live samples of the
   * carrier carry, 0..tsamps-1 (steps processes a full period at once, so
   * set_state refuses tsamps) -- losing it on resume would desync the
   * carrier loop's period alignment. The carry region itself is packed
   * LAST, at its fixed tsamps size: the live samples, then zeros. */

  typedef struct
  {
    uint8_t  tracking;       
    uint8_t  _pad[7];        
    double   doppler_hz_est; 
    double   cn0_dbhz_est;   
    uint64_t segments;       
    uint64_t sps;            
    uint64_t n;              
    uint64_t m;              
    uint64_t car_carry_len;  
    uint64_t hold_cap; 
    uint64_t hold_len; 
  } dp_dsss_receiver_extra_t;

#define DP_DSSS_RECEIVER_STATE_MAGIC DP_FOURCC ('D', 'S', 'R', 'X')
#define DP_DSSS_RECEIVER_STATE_VERSION 8u /* v8: m, a reject key (#4159); v7: LockDet's stated rates (#4046); v6: the held symbols' store (#2469); v5: the dll child grew (DLL v16 to
                                           v18: the window sum, the rate
                                           table, the last look's terms); v4:
                                           the search child is the
                                           correlator's search flavor
                                           ('CORL', #2752 3.4b); v3: the dll
                                           child grew (output
                                           level, #2495); v2: pre-despread
                                           dp_costas_state_t car + carry
                                           buffer added */

  size_t dp_dsss_receiver_state_bytes (const dp_dsss_receiver_state_t *state);
  void   dp_dsss_receiver_get_state (const dp_dsss_receiver_state_t *state,
                                  void                        *blob);
  int dp_dsss_receiver_set_state (dp_dsss_receiver_state_t *state, const void *blob);

#ifdef __cplusplus
}
#endif

#endif /* DSSS_RECEIVER_CORE_H */
```


