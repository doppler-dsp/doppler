

# File RateConverter\_core.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**RateConverter**](dir_f243cfbf2f82d96e6953dd99cc2498dd.md) **>** [**RateConverter\_core.h**](RateConverter__core_8h.md)

[Go to the documentation of this file](RateConverter__core_8h.md)


```C++

#ifndef RATE_CONVERTER_CORE_H
#define RATE_CONVERTER_CORE_H

#include "doppler/clib_common.h"
#include "doppler/dp_state.h"

#include "doppler/dp_complex.h"
#include <stdbool.h>
#include <stddef.h>
#include "doppler/resamp/resamp_core.h"
#include "doppler/fir/fir_core.h"
#include "doppler/agc/agc_core.h"
#include "doppler/dp_tlm/dp_tlm_core.h"

#ifdef __cplusplus
extern "C"
{
#endif

#define RC_MAX_STAGES 3

typedef enum
{
  RC_STAGE_HB     = 0, 
  RC_STAGE_CIC    = 1, 
  RC_STAGE_RESAMP = 2, 
} rc_stage_t;

/* SSOT: enum=rc_pulse */
typedef enum
{
  RC_PULSE_IANDD = 0, 
  RC_PULSE_RRC   = 1, 
  RC_PULSE_NONE  = 2, 
} rc_pulse_t;

typedef struct
{
  double         rate;                        
  double ctrl_rate_max; 
  int            compensate;                  
  int            n_stages;                    
  rc_stage_t     stage_types[RC_MAX_STAGES];  
  void          *stage_ptrs[RC_MAX_STAGES];   
  float _Complex *bufs[2];
  size_t          buf_cap; 
  /* Matched-filter configuration (RC_PULSE_NONE = plain Kaiser terminal
     bank, i.e. everything dp_RateConverter_create() builds).  Kept so
     dp_RateConverter_set_rate() can re-plan without losing the pulse. */
  int    pulse;      
  double beta;       
  size_t span;       
  double pulse_sps;  
  size_t num_phases; 
  bool narrow_pulse;
  /* The word every CIC stage the plan builds is given
     (dp_RateConverter_set_cic_precision(),
     dp_RateConverter_set_cic_headroom_bits()): kept here so a re-plan
     builds its CIC the same way, and so a plan with no CIC still answers. */
  uint32_t cic_precision;     
  uint32_t cic_headroom_bits; 
  /* ── Pre-terminal AGC (NULL = off, which is the default and what every
     constructor builds).  See dp_RateConverter_enable_agc(). ─────────────── */
  dp_agc_state_t *agc;          
  double       bank_sps;     
  double       bank_e0;      
  double       agc_ref_db;   
  double       bank_delay;   
  /* The tables beside a matched bank of an optimum kind (docs/design/
     ratesync-timing.md, 9.1), num_phases rows each; NULL on the sampled
     arms (RC_ARM_SAMPLED) and with no pulse. Config, derived at build
     from the plan's response and never in a blob. */
  float  *ml_dh; 
  double *ml_c;  
  int arm_scale; 
  double       agc_bn_sym;   
  double       agc_alpha;    
  struct
  {
    dp_tlm_t *ctx;                   
    char      prefix[DP_TLM_NAME_MAX]; 
    uint32_t  decim;                 
  } agc_tlm_req; 
} dp_RateConverter_state_t;

dp_RateConverter_state_t *dp_RateConverter_create (double rate, int compensate);

dp_RateConverter_state_t *
dp_RateConverter_create_matched (double rate, int compensate, int pulse,
                              double beta, size_t span, double pulse_sps,
                              size_t num_phases);

#define RC_ARM_SAMPLED 0
#define RC_ARM_SYMBOL 1
#define RC_ARM_UNIT_NOISE 2
dp_RateConverter_state_t *dp_RateConverter_create_matched_scaled (
    double rate, int compensate, int pulse, double beta, size_t span,
    double pulse_sps, size_t num_phases, int arms);


bool dp_RateConverter_get_clipped (const dp_RateConverter_state_t *s);

int dp_RateConverter_set_cic_precision (dp_RateConverter_state_t *s,
                                     uint32_t                  precision);

uint32_t dp_RateConverter_get_cic_precision (const dp_RateConverter_state_t *s);

int dp_RateConverter_set_cic_headroom_bits (dp_RateConverter_state_t *s,
                                         uint32_t                  bits);

uint32_t
dp_RateConverter_get_cic_headroom_bits (const dp_RateConverter_state_t *s);

double dp_RateConverter_get_full_scale (const dp_RateConverter_state_t *s);

double dp_RateConverter_get_step (const dp_RateConverter_state_t *s);

bool dp_RateConverter_get_narrow_pulse (const dp_RateConverter_state_t *s);

size_t dp_RateConverter_num_stages (const dp_RateConverter_state_t *s);

double dp_RateConverter_gain (const dp_RateConverter_state_t *s);
double dp_RateConverter_get_count_lag (const dp_RateConverter_state_t *s);

double dp_RateConverter_get_group_delay (const dp_RateConverter_state_t *s);

double dp_RateConverter_get_memory (const dp_RateConverter_state_t *s);

size_t dp_RateConverter_response_len (const dp_RateConverter_state_t *s);

int dp_RateConverter_response (const dp_RateConverter_state_t *s, uint64_t k0,
                            size_t n, double *h, int64_t *newest);
const char *dp_RateConverter_stages_value (const dp_RateConverter_state_t *s,
                                        size_t i);

size_t dp_RateConverter_num_bank_shape (const dp_RateConverter_state_t *s);
size_t dp_RateConverter_bank_shape_value (const dp_RateConverter_state_t *s,
                                       size_t i);

int dp_RateConverter_enable_agc (dp_RateConverter_state_t *s, double bn_sym,
                              double alpha);

double dp_RateConverter_agc_ref_db (const dp_RateConverter_state_t *s);

double dp_RateConverter_agc_gain_db (const dp_RateConverter_state_t *s);

int dp_RateConverter_set_telemetry (dp_RateConverter_state_t *s, dp_tlm_t *tlm,
                                 const char *prefix, uint32_t decim);

void dp_RateConverter_destroy (dp_RateConverter_state_t *s);

void dp_RateConverter_reset (dp_RateConverter_state_t *s);

/* Serializable state (standard bytes interface; see dp_state.h): the standard
 * envelope followed by the concatenated mutable state of the active cascade
 * stages (HB / CIC[+comp FIR] / Resampler), in cascade order — each a
 * self-contained sub-blob with its own leaf envelope.  The stage plan is config
 * (rebuilt from rate), so a same-rate RateConverter round-trips exactly.
 * v2: an enabled pre-terminal AGC appends its seed scalars and its own
 * sub-blob after the stages. A converter with the AGC off writes exactly the
 * bytes v1 did — but the version still moves, because nothing in the blob
 * distinguishes an AGC-off v2 from a v1, and the size check alone cannot.
 * v3: the rate rides between the envelope and the stages as a reject key.
 * The rate sizes the stage chain, but two rates can give chains of the same
 * size (1/64 and 1/128 differ only in the CIC's R), and a CIC sub-blob
 * restores the R it carries, so without the key a cross-rate blob ran the
 * source's chain behind the target's reported rate (doppler#2642). */
#define RC_STATE_MAGIC DP_FOURCC ('R', 'C', 'V', 'T')
#define RC_STATE_VERSION 4u

size_t dp_RateConverter_state_bytes (const dp_RateConverter_state_t *s);
void dp_RateConverter_get_state (const dp_RateConverter_state_t *s, void *blob);
int dp_RateConverter_set_state (dp_RateConverter_state_t *s, const void *blob);

size_t dp_RateConverter_execute (dp_RateConverter_state_t *s,
                              const float _Complex *in, size_t n_in,
                              float _Complex *out, size_t max_out);

size_t dp_RateConverter_execute_max_out (dp_RateConverter_state_t *s);

size_t dp_RateConverter_execute_ctrl_max_out (dp_RateConverter_state_t *s);
size_t dp_RateConverter_execute_ctrl_push_max_out (dp_RateConverter_state_t *s);

size_t dp_RateConverter_execute_ctrl (dp_RateConverter_state_t *s,
                                   const float _Complex *x, size_t n_in,
                                   double ctrl, float _Complex *out,
                                   size_t max_out);

size_t dp_RateConverter_execute_ctrl_push (dp_RateConverter_state_t *s,
                                        float _Complex x, double ctrl,
                                        float _Complex *out, size_t max_out);

size_t dp_RateConverter_execute_ctrl_push_tap (dp_RateConverter_state_t *s,
                                            float _Complex x, double ctrl,
                                            float _Complex *out,
                                            size_t max_out,
                                            float _Complex *pre_out,
                                            int *n_pre);

size_t dp_RateConverter_execute_ctrl_push_pair (
    dp_RateConverter_state_t *s, float _Complex x, double ctrl,
    float _Complex *out, float _Complex *dout, uint32_t *arm, double *cu,
    size_t max_out, float _Complex *pre_out, int *n_pre);

int dp_RateConverter_has_derivative (const dp_RateConverter_state_t *s);

double dp_RateConverter_get_data_eye (const dp_RateConverter_state_t *s);

double dp_RateConverter_get_lone_eye (const dp_RateConverter_state_t *s);

int dp_RateConverter_output_model (const dp_RateConverter_state_t *s,
                                   size_t n_out, const double *at,
                                   const int *deriv, double phase, int n0,
                                   size_t n_sym, double *resp, double *cov,
                                   uint32_t *arm, double *es);

double dp_RateConverter_eye_sinr (const dp_RateConverter_state_t *s,
                                  int order, double esn0_db, double delta,
                                  double phase);

double dp_RateConverter_get_bank_sps (const dp_RateConverter_state_t *s);

double dp_RateConverter_get_rate (const dp_RateConverter_state_t *s);

void dp_RateConverter_set_rate (dp_RateConverter_state_t *s, double rate);

int dp_RateConverter_stage_label (dp_RateConverter_state_t *s, int i,
                               char *buf, size_t len);

size_t dp_RateConverter_convert (double rate, int compensate,
                              const float _Complex *in, size_t n_in,
                              float _Complex *out, size_t max_out);

#ifdef __cplusplus
}
#endif

#endif /* RATE_CONVERTER_CORE_H */
```


