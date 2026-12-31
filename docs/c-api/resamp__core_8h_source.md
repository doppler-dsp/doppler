

# File resamp\_core.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**resamp**](dir_9d8524a806701f72e323943267d27190.md) **>** [**resamp\_core.h**](resamp__core_8h.md)

[Go to the documentation of this file](resamp__core_8h.md)


```C++

#ifndef DP_RESAMP_CORE_H
#define DP_RESAMP_CORE_H

#include "doppler/clib_common.h"
#include "doppler/dp_state.h"

#ifdef __cplusplus
extern "C"
{
#endif

  typedef struct
  {
    double rate; 
    size_t num_phases; 
    size_t num_taps; 
    unsigned log2_phases; 
    int upsample; 
    const float *bank; 
    float *dbank; 
    /* execute state */
    uint32_t phase; 
    uint32_t phase_inc; 
    /* interpolator / execute_ctrl: dual-buffer delay line */
    float _Complex *delay_buf; 
    size_t delay_cap; 
    size_t delay_mask; 
    size_t delay_head; 
    /* decimator transposed-form state (execute, rate < 1) */
    float _Complex *decim_iad; 
    float _Complex *decim_tfd; 
    /* execute_ctrl state: the INTERPOLATOR's accumulator.  ctrl_phase is
       the position within the current input interval -- a uint32 fraction
       of one interval, which is exactly what a polyphase arm indexes.
       ctrl_debt is the whole intervals still owed before the next output
       may fire; it is non-zero only when the steered rate drops below
       unity, where one output spans more than one input. */
    uint32_t ctrl_phase; 
    /* Inputs the accumulator has REQUESTED and not yet been given.  No
       sample enters the delay line without one of these: the push form
       holds the offered sample until a tick asks for it, exactly as the
       block form only ever loads inside its load branch. */
    uint32_t ctrl_debt; 
    /* Inputs given WITHOUT a request, because max_out ended the call before
       a tick could ask.  The caller's sample has to go somewhere -- the API
       has no way to decline it -- so it is loaded and remembered here, and
       the next request is satisfied from it instead of from a new sample. */
    uint32_t ctrl_ahead; 
    size_t consumed; 
    float *bank_own; 
  } dp_resamp_state_t;

  /* ------------------------------------------------------------------
   * Lifecycle
   * ------------------------------------------------------------------ */

  dp_resamp_state_t *dp_resamp_create (double rate);

  dp_resamp_state_t *dp_resamp_create_custom (size_t       num_phases,
                                              size_t       num_taps,
                                              const float *bank, double rate);

  int dp_resamp_rate_ok (double rate);

  void dp_resamp_destroy (dp_resamp_state_t *state);

  void dp_resamp_reset (dp_resamp_state_t *state);

  /* Serializable state (standard bytes interface; see dp_state.h): after the
   * envelope, the polyphase phase, the fractional ctrl accumulator, the
   * delay-line write head, and the three delay buffers (delay_buf, decim_iad,
   * decim_tfd).  Rate, bank, phase increment and sizes are config.
   *
   * VERSION 2: the ctrl accumulator is a uint32 phase word plus a uint32
   * load debt, not a float64 in [0, 1) -- a different width and encoding,
   * so a v1 blob is rejected by the envelope rather than misread. */
  /* Floor on the composite rate `rate + ctrl`.  Not a policy about what the
   * bank filters well -- it is what keeps the reciprocal in
   * dp_resamp_execute_ctrl_push() defined.  Small enough that no real steer
   * reaches it. */
#define DP_RESAMP_CTRL_RATE_MIN 1e-6

#define DP_RESAMP_MAX_PHASES ((uint64_t)1 << 32)

#define DP_RESAMP_STATE_MAGIC DP_FOURCC ('R', 'S', 'M', 'P')
#define DP_RESAMP_STATE_VERSION 2u

  size_t dp_resamp_state_bytes (const dp_resamp_state_t *state);
  void dp_resamp_get_state (const dp_resamp_state_t *state, void *blob);
  int dp_resamp_set_state (dp_resamp_state_t *state, const void *blob);

  /* ------------------------------------------------------------------
   * Execute
   * ------------------------------------------------------------------ */

  size_t dp_resamp_execute (dp_resamp_state_t *state, const float _Complex *in,
                         size_t num_in, float _Complex *out, size_t max_out);

  size_t dp_resamp_execute_max_out (const dp_resamp_state_t *state,
                                 size_t num_in);

  size_t dp_resamp_execute_ctrl_max_out (const dp_resamp_state_t *state,
                                      size_t num_in, const double *ctrl);

  size_t dp_resamp_execute_ctrl_push_max_out (const dp_resamp_state_t *state,
                                           size_t num_in, double ctrl);

  size_t dp_resamp_execute_ctrl (dp_resamp_state_t *state, const float _Complex *in,
                              const double *ctrl, size_t num_in,
                              float _Complex *out, size_t max_out);

  size_t dp_resamp_execute_ctrl_pos (dp_resamp_state_t *state,
                                     const float _Complex *in,
                                     const double *ctrl, size_t num_in,
                                     float _Complex *out, double *pos,
                                     size_t max_out);

  size_t dp_resamp_consumed (const dp_resamp_state_t *state);

  /* ------------------------------------------------------------------
   * Streaming interpolation (fixed integer rate, output-count driven)
   * ------------------------------------------------------------------ */

  size_t dp_resamp_interp_inputs_needed (const dp_resamp_state_t *state,
                                      size_t max_out);

  size_t dp_resamp_interp_fill (dp_resamp_state_t *state, const float _Complex *in,
                             float _Complex *out, size_t max_out);

  /* ------------------------------------------------------------------
   * Streaming control port (closed-loop timing / arbitrary rate)
   * ------------------------------------------------------------------ */

  size_t dp_resamp_execute_ctrl_push (dp_resamp_state_t *state,
                                      float _Complex x, double ctrl,
                                      float _Complex *out, size_t max_out);

  size_t dp_resamp_execute_ctrl_push_pos (dp_resamp_state_t *state,
                                          float _Complex x, double ctrl,
                                          float _Complex *out, double *pos,
                                          size_t max_out);

  /* ------------------------------------------------------------------
   * The paired output: a second bank read at the same arm
   * ------------------------------------------------------------------ */

  int dp_resamp_set_dbank (dp_resamp_state_t *state, const float *dbank);

  int dp_resamp_has_dbank (const dp_resamp_state_t *state);

  size_t dp_resamp_execute_ctrl_push_pair (dp_resamp_state_t *state,
                                           float _Complex x, double ctrl,
                                           float _Complex *out,
                                           float _Complex *dout,
                                           uint32_t *arm, size_t max_out);

  size_t dp_resamp_execute_ctrl_pair (dp_resamp_state_t *state,
                                      const float _Complex *in,
                                      const double *ctrl, size_t num_in,
                                      float _Complex *out,
                                      float _Complex *dout, uint32_t *arm,
                                      size_t max_out);

  /* ------------------------------------------------------------------
   * Properties
   * ------------------------------------------------------------------ */

  double dp_resamp_get_rate (const dp_resamp_state_t *state);

  double dp_resamp_get_actual_rate (const dp_resamp_state_t *state);

  int dp_resamp_set_rate (dp_resamp_state_t *state, double rate);

  size_t dp_resamp_get_num_phases (const dp_resamp_state_t *state);
  size_t dp_resamp_get_num_taps (const dp_resamp_state_t *state);

  double dp_resamp_get_delay (const dp_resamp_state_t *state);

  double dp_resamp_get_execute_delay (const dp_resamp_state_t *state);

  double dp_resamp_get_ctrl_acc (const dp_resamp_state_t *state);

  double dp_resamp_get_ctrl_lead (const dp_resamp_state_t *state);

  double dp_resamp_dc_gain (const dp_resamp_state_t *state);

#ifdef __cplusplus
}
#endif

#endif /* DP_RESAMP_CORE_H */
```


