

# File dll\_core.h

[**File List**](files.md) **>** [**dll**](dir_c5ff741ba8e1e68126223ee4df379547.md) **>** [**dll\_core.h**](dll__core_8h.md)

[Go to the documentation of this file](dll__core_8h.md)


```C++

#ifndef DP_DLL_CORE_H
#define DP_DLL_CORE_H

#include "doppler/clib_common.h"
#include "doppler/dp_state.h"
#include "doppler/jm_perf.h"
#include "doppler/lockdet/lockdet_core.h"
#include "doppler/loop_filter/loop_filter_core.h"
#include "doppler/nco/nco_core.h"
#include "doppler/dp_tlm/dp_tlm_core.h"
#include "doppler/dp_complex.h"
#include <math.h>
#include "doppler/detection/detection_core.h"
#include "doppler/telemetry/telemetry_core.h"
#ifdef __cplusplus
extern "C" {
#endif

#define DP_DLL_EPS 1e-12

#define DP_DLL_OUT_LEVEL_PERIODS 32u

#define DP_DLL_DISC_CLAMP 1.0

typedef struct {
    dp_tlm_t *ctx;     
    int32_t id_e;      
    int32_t id_rate;   
    int32_t id_lock;   
    int32_t id_locked; 
    int32_t id_nco;    
    int32_t id_pamp;   
    int32_t id_early;  
    int32_t id_late;   
    int32_t id_opwr;   
    /* The per-steer set (dp_dll_set_steer_telemetry()), its own context:
       emitted at each steer of the symbol-period aid, beside the epoch
       set above. NULL = detached. */
    dp_tlm_t *steer_ctx; 
    int32_t id_s_e;      
    int32_t id_s_prop;   
    int32_t id_s_integ;  
    int32_t id_s_ctrl;   
    int32_t id_s_aid;    
    dp_tlm_event_t epoch; 
    dp_tlm_event_t steer; 
} dp_dll_tlm_t;

typedef struct {
    dp_loop_filter_state_t lf;  
    dp_nco_state_t code_nco;    
    const uint8_t *code;     
    size_t sf;               
    double sps;              
    double inv_sps;          
    double inv_tsamps;       
    double inv_tsamps2;      
    double inv_tsamps_sf;    
    double inv_upd;          
    double spacing;          
    double chip_pos;         
    double code_rate;        
    double rate_aid;         
    int coast;               
    uint32_t held_inc;       
    dp_loop_filter_state_t held_lf; 
    /* The steer's gain table: how the loop filter's integrator and
       proportional term reach phase_inc (cycles per sample) and code_rate
       (a ratio), set once by segments in set_segments(). ONE steer,
       dp_dll_steer(), applies it on both paths; the two tables record the
       gains each path ships with (the coherent full-epoch loop applies
       both terms as chips per epoch, the partial-correlation loop treats
       the filter's output as chips over sps) -- the segmented table is not
       reconciled yet (doppler#3234). */
    double ctrl_i;           
    double ctrl_p;           
    double rate_i;           
    double rate_p;           
    double   err_sum;        
    uint64_t err_n;          
    double inc_resid;        
    double seed_chip;       
    double bn;               
    double zeta;             
    float _Complex acc_e;     
    float _Complex acc_p;     
    float _Complex acc_l;     
    double last_error;       
    size_t segments;         
    double seg_chips;        
    double seg_norm;         
    size_t seg_idx;          
    int wrap_pending;        
    int wrap_await;          
    /* ── segments>1 chunked output + one-epoch-deep lookback (heap-owned,
     *    length `segments`; NULL when segments==1 -- dp_dll_init()'s embedded/
     *    borrowed path is always segments==1, so this never needs a
     *    deinit contract there, same lifecycle class as `code`/owns_code).
     *    This is the direct C port of the coupled-despreader
     *    prototype's `find_max_power()`/`get_window()` (also
     *    `docs/design/async-dsss-receiver.md` §3.6's own reference
     *    pseudocode) -- see dll_run()'s segments>1 branch, which
     *    builds the SAME named artifacts (`sums`, `backward_sums`,
     *    `correlations`) in the same order so it can be checked directly
     *    against that Python function line for line. */
    float _Complex *chunk_p;         
    float _Complex *chunk_e;         
    float _Complex *chunk_l;         
    float _Complex *sums;            
    float _Complex *last_backward_p; 
    float _Complex *last_e;          
    float _Complex *last_l;          
    int64_t *chunk_at;       
    int have_prev_epoch;     
    uint32_t out_level_n;    
    double   out_level;      
    float _Complex win_p;    
    double   call_ph0;       
    double   call_ph1;       
    double   call_n;         
    /* ── lock detector (always on): offset-tap CFAR noise ref + N-look test  */
    float _Complex acc_o;     
    double off_chips;        
    /* The taps' offsets as PHASE WORDS (fractions of one period in 32 bits,
       the code NCO's unit), DERIVED from sf, spacing and off_chips by
       dll_taps_refresh(), from draw_offset() (which init, create and reset
       reach by seed(), after configure_geometry() sets sf and spacing) and
       from set_state -- so the per-sample taps add words and never divide
       (dp_dll_tap_base(), doppler#2397). */
    uint32_t tap_grid;       
    uint32_t tap_spacing;    
    uint32_t tap_off;        
    double noise_guard;      
    uint32_t rng;            
    double noise_ema;        
    double lock_alpha;       
    double lock_sum;         
    size_t lock_count;       
    size_t n_looks;          
    uint64_t lock_n;         
    double lock_stat;        
    size_t lock_nz;          
    double look_prompt_amp;  
    double look_offset_pwr;  
    double disc_pwr[3];      
    dp_lockdet_state_t lock;    
    /* ── symbol-timing aid (segments>1 only; period 0 = off).
     *    The same max-power search the per-epoch look-back runs, lifted to
     *    the SYMBOL scale: with the data-symbol period known in partials,
     *    `aid_nhyp = ceil(period)` boundary-phase hypotheses each own a
     *    coherent window of `aid_len` partials per symbol; the hypothesis
     *    whose windows carry the most power (an EMA over symbols) is the
     *    symbol timing, and ITS windows are both the lock detector's looks
     *    and the code discriminator's windows -- coherent over most of a
     *    symbol instead of a quarter-epoch partial, and the loop steers
     *    once per symbol on them (the filter re-timed to that interval,
     *    `inv_upd`). See dp_dll_set_symbol_period(). Rings are heap-owned,
     *    sized at set time, packed field-wise in the state blob like the
     *    chunk buffers. */
    double  sym_period;      
    size_t  aid_len;         
    size_t  aid_nhyp;        
    size_t  aid_ring;        
    size_t  aid_best;        
    uint64_t aid_count;      
    uint64_t aid_last_end;   
    double  aid_alpha;       
    float _Complex *aid_ring_p; 
    float _Complex *aid_ring_o; 
    float _Complex *aid_ring_e; 
    float _Complex *aid_ring_l; 
    double        *aid_power;  
    int owns_code;           
    float *rtab;
    dp_dll_tlm_t tlm; 
} dp_dll_state_t;

JM_FORCEINLINE float
dp_dll_chip_sign(uint8_t c)
{
    return (c & 1u) ? -1.0f : 1.0f;
}

JM_FORCEINLINE float
dp_dll_replica_word(const dp_dll_state_t *s, uint32_t w)
{
    uint32_t     frac;
    const size_t i  = dp_nco_word_to_grid(w, (uint32_t)(2u * s->sf), &frac);
    size_t       c1 = (i + 1) >> 1; /* the next point's chip */
    if (c1 == s->sf)
        c1 = 0;
    const float mu = dp_nco_frac_to_weight(frac);
    const float v0 = dp_dll_chip_sign(s->code[i >> 1]);
    const float v1 = dp_dll_chip_sign(s->code[c1]);
    return v0 + mu * (v1 - v0);
}

/* Cycles -> u32 phase delta: dp_nco_norm_freq_to_inc() (native/inc/doppler/nco/nco_core.h)
 * is the ONE shared primitive for this conversion -- do not grow a
 * private copy here (a prior copy of this exact formula existed under
 * the name dll_cycles_to_phase_delta() and has been consolidated away;
 * see dp_nco_norm_freq_to_inc()'s own doc comment for why duplicates of this
 * conversion keep drifting). */

int dp_dll_init(dp_dll_state_t *s, const uint8_t *code, size_t code_len, double sps,
              double init_chip, double bn, double zeta, double spacing);

JM_FORCEINLINE uint32_t
dp_dll_tap_base(const dp_dll_state_t *s)
{
    return dp_nco_dwell_center(&s->code_nco) - s->tap_grid;
}

JM_FORCEINLINE JM_HOT int
dp_dll_accumulate(dp_dll_state_t *s, float _Complex d)
{
    const uint32_t p = dp_dll_tap_base(s);
    s->acc_p += d * dp_dll_replica_word(s, p);
    s->acc_e += d * dp_dll_replica_word(s, p + s->tap_spacing);
    s->acc_l += d * dp_dll_replica_word(s, p - s->tap_spacing);
    /* dp_nco_step_u32_ovf() (native/inc/doppler/nco/nco_core.h) is the ONE
       shared primitive for "advance one sample, report whether it wrapped" --
       this used to be a private inline reimplementation of exactly that. */
    double sfd = (double)s->sf;
    uint8_t carry;
    (void)dp_nco_step_u32_ovf(&s->code_nco, &carry);
    s->chip_pos = ((double)s->code_nco.phase / 4294967296.0) * sfd;
    return carry;
}

JM_FORCEINLINE JM_HOT void
dp_dll_lock_accumulate(dp_dll_state_t *s, float _Complex d)
{
    s->acc_o += d * dp_dll_replica_word(s, dp_dll_tap_base(s) + s->tap_off);
}

void dp_dll_lock_look(dp_dll_state_t *s, double norm);

void dp_dll_lock_epoch(dp_dll_state_t *s);

JM_FORCEINLINE JM_HOT void
dp_dll_apply_inc(dp_dll_state_t *s, double command)
{
    const double   f   = command + s->inc_resid;
    const uint32_t inc = dp_nco_norm_freq_to_inc(f);
    s->code_nco.phase_inc = inc;
    s->inc_resid          = (f - floor(f)) - dp_nco_word_to_norm(inc);
}

JM_FORCEINLINE JM_HOT double
dp_dll_held_command(const dp_dll_state_t *s)
{
    const dp_loop_filter_state_t *lf = s->held_inc ? &s->held_lf : &s->lf;
    return s->inv_tsamps * (1.0 + s->rate_aid)
           + s->inv_upd * s->ctrl_i * lf->integ;
}

JM_FORCEINLINE JM_HOT void
dp_dll_steer(dp_dll_state_t *s, double ep, double lp, double pp)
{
    double e = 0.5 * (ep - lp) / (pp + DP_DLL_EPS);
    if (e > DP_DLL_DISC_CLAMP)
        e = DP_DLL_DISC_CLAMP;
    else if (e < -DP_DLL_DISC_CLAMP)
        e = -DP_DLL_DISC_CLAMP;
    s->last_error = e;
    s->disc_pwr[0] = ep;
    s->disc_pwr[1] = lp;
    s->disc_pwr[2] = pp;
    s->err_sum += e;
    s->err_n++;
    if (s->coast)
    {
        /* held: the discriminator read (last_error, the probe, the sum) but
           not filtered -- a holder coasting on another clock reads where the
           signal sits against the held phase, which is what it corrects on.
           The held rate is converted here, once a period, through the same
           carry as a live steer, so a coasting loop follows its held rate to
           within one phase-word step of accumulated phase however long the
           hold. */
        dp_dll_apply_inc(s, dp_dll_held_command(s));
        return;
    }
    (void)dp_loop_filter_step(&s->lf, e);
    double integ = s->lf.integ;
    double pe    = s->lf.kp * e;
    double u     = s->inv_upd;
    double ctrl  = u * (s->ctrl_i * integ + s->ctrl_p * pe);
    s->code_rate = 1.0 + u * (s->rate_i * integ + s->rate_p * pe);
    /* The increment is a 32-bit word and the conversion truncates, so a
       command under one step (2^-32 cycles per sample) is dropped whole at
       every steer: the loop reads as frozen exactly where its command is
       smallest, at a long code or many samples per chip (the command goes as
       1/(sf sps)^2 at one segment's partials, 1/(sf^2 sps) at one). What
       the conversion drops is carried into the next steer instead (see
       dp_dll_apply_inc()), so the mean increment is the commanded one to within
       a step over the number of steers. */
    dp_dll_apply_inc(s, s->inv_tsamps * (1.0 + s->rate_aid) + ctrl);
}

#ifndef __cplusplus
JM_FORCEINLINE JM_HOT void
dp_dll_update(dp_dll_state_t *s)
{
    float me = cabsf(s->acc_e), ml = cabsf(s->acc_l), mp = cabsf(s->acc_p);
    dp_dll_steer(s, (double)me * me, (double)ml * ml, (double)mp * mp);
}
#endif /* !__cplusplus */

dp_dll_state_t *dp_dll_create(const uint8_t *code, size_t code_len, double sps, double init_chip, double bn, double zeta, double spacing, size_t segments);

int dp_dll_params_ok(size_t code_len, double sps, double init_chip, double bn, double zeta, double spacing, size_t segments);

#define DP_DLL_AID_MAX_PERIOD 1048576.0

int dp_dll_symbol_period_ok(size_t segments, double partials_per_symbol);

size_t dp_dll_lookback_segments(size_t tsamps, double max_error_db);

void dp_dll_destroy(dp_dll_state_t *state);

void dp_dll_reset(dp_dll_state_t *state);

size_t dp_dll_steps_max_out(dp_dll_state_t *state, size_t x_len);

size_t dp_dll_steps(dp_dll_state_t *state, const float _Complex *x, size_t x_len, float _Complex *out, size_t max_out);

int dp_dll_configure(dp_dll_state_t *state, double bn, double zeta);
double dp_dll_get_bn(const dp_dll_state_t *state);
int dp_dll_set_bn(dp_dll_state_t *state, double val);

void dp_dll_set_rate_aid(dp_dll_state_t *state, double rate_aid);

void dp_dll_set_coast(dp_dll_state_t *state, int coast);

void dp_dll_hold_here(dp_dll_state_t *state);

int dp_dll_set_symbol_period(dp_dll_state_t *state, double partials_per_symbol);

size_t dp_dll_get_symbol_window(const dp_dll_state_t *state);

int dp_dll_set_lock_verify(dp_dll_state_t *state, uint32_t n_up, uint32_t n_down);
double dp_dll_get_code_phase(const dp_dll_state_t *state);

size_t dp_dll_get_code_wraps(const dp_dll_state_t *state, double *at,
                             size_t max_at);

double dp_dll_get_code_phase_ahead(const dp_dll_state_t *state,
                                   size_t ahead);

void dp_dll_set_code_phase(dp_dll_state_t *state, double chips);
double dp_dll_get_code_rate(const dp_dll_state_t *state);

size_t dp_dll_take_error(dp_dll_state_t *state, double *sum);

double dp_dll_take_error_mean(dp_dll_state_t *state);
double dp_dll_get_last_error(const dp_dll_state_t *state);
size_t dp_dll_get_segments(const dp_dll_state_t *state);

int dp_dll_configure_lock(dp_dll_state_t *state, double pfa, size_t n_looks, double ref_snr_db);

void dp_dll_configure_lock_raw(dp_dll_state_t *state, double up_thresh,
                            double down_thresh, size_t n_looks, double alpha,
                            uint32_t n_up, uint32_t n_down);

float _Complex dp_dll_get_window_sum(const dp_dll_state_t *state);

int dp_dll_set_steer_telemetry(dp_dll_state_t *state, dp_tlm_t *tlm,
                               const char *prefix, uint32_t decim);

int dp_dll_set_steer_telemetry_on(dp_dll_state_t *state, dp_tlm_t *tlm,
                                  const char *prefix, uint32_t decim,
                                  int enable);

int dp_dll_get_locked(const dp_dll_state_t *state);

dp_lockdet_rule_t dp_dll_get_lock_rule(const dp_dll_state_t *state);

double dp_dll_get_lock_interval(const dp_dll_state_t *state);

double dp_dll_get_lock_stat(const dp_dll_state_t *state);

double dp_dll_get_noise_est(const dp_dll_state_t *state);

double dp_dll_get_window_noise(const dp_dll_state_t *state);

double dp_dll_get_sample_snr(const dp_dll_state_t *state);

uint64_t dp_dll_get_lock_decisions(const dp_dll_state_t *state);

#define DP_DLL_TLM_COLS 10

JM_FORCEINLINE void
dp_dll_tlm_row(const dp_dll_state_t *s, double *v)
{
    v[0] = s->last_error;
    v[1] = s->code_rate;
    v[2] = s->lock_stat;
    v[3] = s->lock.locked;
    v[4] = s->code_nco.phase_inc;
    v[5] = s->look_prompt_amp;
    v[6] = s->look_offset_pwr;
    v[7] = s->disc_pwr[0];
    v[8] = s->disc_pwr[1];
    v[9] = s->disc_pwr[2];
}

void dp_dll_tlm_cols(const dp_dll_state_t *s, int32_t *id, double *v,
                     size_t stride, size_t n);

void dp_dll_tlm_flush(const dp_dll_state_t *s);

int dp_dll_set_telemetry(dp_dll_state_t *state, dp_tlm_t * tlm, const char * prefix, uint32_t decim);

int dp_dll_set_telemetry_on(dp_dll_state_t *state, dp_tlm_t *tlm,
                            const char *prefix, uint32_t decim, int enable);

/* ── Serializable state (standard bytes interface; see dp_state.h) ──────────
 * composition+field-wise: loop_filter child (POD-embedded) + embedded NCO
 * (POD) + running correlators/loop/lock state; borrowed `code` pointer
 * restored by create; the segments>1 chunk/lookback buffers (heap-owned,
 * pointers, NOT part of the whole-struct snapshot) are packed/restored
 * field-wise when segments > 1. */
#define DP_DLL_STATE_MAGIC DP_FOURCC ('D','L','L',' ')
#define DP_DLL_STATE_VERSION 25u /* v25: the last steer's powers, disc_pwr (#4164); v24: chunk_at, where the running period's partials closed (#4164); v23: the telemetry attachment's events, zero in the blob (#4164); v22: call_ph0/call_ph1/call_n, scratch, zero in the blob (#4098); v21: LockDet's stated rates (#4046); v20: the last look's |P| and |O|^2, look_prompt_amp/look_offset_pwr (#3134); v19: rtab, a heap pointer, zero in the blob; v18: win_p, scratch, zero in the blob; v17: the conversion's carried remainder, inc_resid, so a command under one phase-word step still moves the increment (#3249); v16: the one-segment gain table is unit gain, so an older blob would resume the loop sf times too wide (#3234); v15: the output level, out_level/out_level_n (#2495); v14: the taps' phase words (#2397); v13: wrap_pending/wrap_await (#1287); v12: the gain table and err_sum/err_n (#1280); v11: coast (#1271); v10: aid_last_end (#1264); v9: the aid's early/late rings + inv_upd
                                (the loop steers once per symbol on the
                                aided window).
                                v8: symbol-period aid fields + rings;
                                v7: `rate_aid` carrier-aiding field added
                                (whole-struct snapshot, so the blob grew).
                                v6: `sums` scratch field added to the
                                struct (pure epoch-local scratch, not
                                serialized -- grows sizeof(dp_dll_state_t)
                                regardless, so the version marks the
                                layout change) (v5: precomputed
                                inv_tsamps/inv_tsamps2/inv_tsamps_sf
                                fields added to the struct; v4: fixed-
                                point code_nco + segments>1 chunked
                                lookback buffers; see dll_core.c) */
size_t dp_dll_state_bytes (const dp_dll_state_t *state);
void dp_dll_get_state (const dp_dll_state_t *state, void *blob);
int dp_dll_set_state (dp_dll_state_t *state, const void *blob);

#ifdef __cplusplus
}
#endif

#endif /* DLL_CORE_H */
```


