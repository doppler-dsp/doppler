

# File async\_dsss\_receiver\_core.h

[**File List**](files.md) **>** [**async\_dsss\_receiver**](dir_565c73e0c8995e904663dd9fb6485ceb.md) **>** [**async\_dsss\_receiver\_core.h**](async__dsss__receiver__core_8h.md)

[Go to the documentation of this file](async__dsss__receiver__core_8h.md)


```C++

#ifndef DP_ASYNC_DSSS_RECEIVER_CORE_H
#define DP_ASYNC_DSSS_RECEIVER_CORE_H

#include "doppler/RateConverter/RateConverter_core.h"
#include "doppler/correlator/correlator_core.h"
#include "doppler/carrier_acq/carrier_acq_core.h"
#include "doppler/cic/cic_core.h"
#include "doppler/carrier_nda/carrier_nda_core.h"
#include "doppler/ppe/ppe_core.h"
#include "doppler/lo/lo_core.h"
#include "doppler/dll/dll_core.h"
#include "doppler/dp_state.h"
#include "doppler/hbdecim/hbdecim_core.h"
#include "doppler/lockdet/lockdet_core.h"
#include "doppler/mpsk_receiver/mpsk_receiver_core.h"
#include "doppler/resamp/resamp_core.h"
#include "doppler/resample/resample_core.h"
#include "doppler/dp_complex.h"
#include <stdbool.h>
#include <stddef.h>
#include "doppler/psd/psd_core.h"
#include "doppler/detection/detection_core.h"
#include "doppler/spectral/spectral_core.h"
#include "doppler/fft/fft_core.h"
#include "doppler/acc_trace/acc_trace_core.h"
#include "doppler/doppler_channel/doppler_channel_core.h"
#include "doppler/dp_tlm/dp_tlm_core.h"
#include "doppler/loop_filter/loop_filter_core.h"
#include "doppler/state_filter/state_filter_core.h"
#include "doppler/ccsds/ccsds_415.h"
#include "doppler/correlation/correlation_core.h"
#include "doppler/lock_combine/lock_combine_core.h" /* jm:depends_on lock_combine */
#include "doppler/frame_reader/frame_reader_core.h" /* jm:depends_on frame_reader */
#include "doppler/frame_meter/frame_meter_core.h" /* jm:depends_on frame_meter */
#include "doppler/wfm/wfm_frame.h" /* jm:header doppler/wfm/wfm_frame.h */
#include "doppler/ccsds/ccsds_415_frame.h" /* jm:header doppler/ccsds/ccsds_415_frame.h */

#ifdef __cplusplus
extern "C"
{
#endif

#define DP_ASYNC_DSSS_RX_BN_CARRIER 0.04
#define DP_ASYNC_DSSS_RX_CAR_RATE_AVG_S 0.3
#define DP_ASYNC_DSSS_RX_CARRIER_LOOP_SNR_DB 20.0
#define DP_ASYNC_DSSS_RX_CAR_DEN_ALPHA (1.0 / 256.0)
#define DP_ASYNC_DSSS_RX_CAR_SLOPE 0.8
#define DP_ASYNC_DSSS_RX_FLAG_RATE_SHARE 0.625
#define DP_ASYNC_DSSS_RX_SEARCH_RATE_SHARE 0.5
#define DP_ASYNC_DSSS_RX_CAR_LOCK_PFA 1e-3
#define DP_ASYNC_DSSS_RX_CAR_LOCK_PD 0.99
#define DP_ASYNC_DSSS_RX_CODE_LOCK_PFA 1e-3
#define DP_ASYNC_DSSS_RX_CODE_LOCK_MISS 0.02
#define DP_ASYNC_DSSS_RX_CAR_LOCK_MISS 0.06
#define DP_ASYNC_DSSS_RX_SYNC_LOCK_MISS 0.05
#define DP_ASYNC_DSSS_RX_CAR_LOOP_DELAY(segments)                             \
  (2.0 - 1.0 / (double)(segments))
#define DP_ASYNC_DSSS_RX_CARRIER_PULLIN_HZ(bn, chip_rate, code_len)           \
  ((bn) * (chip_rate) / (2.0 * (double)(code_len)))
#define DP_ASYNC_DSSS_RX_NO_REFINE_MIN_BINS(bn)                               \
  ((size_t)ceil (1.0 / (bn) - 1e-9))

  double dp_async_dsss_receiver_carrier_bn (double cn0_dbhz, double chip_rate,
                                            size_t code_len);

  double dp_async_dsss_receiver_max_doppler_rate (double cn0_dbhz,
                                                  double chip_rate,
                                                  size_t code_len, bool fine);

  double dp_async_dsss_receiver_carrier_phase_var (double cn0_dbhz,
                                                   double chip_rate,
                                                   size_t code_len,
                                                   size_t segments, int order);

  uint32_t dp_async_dsss_receiver_carrier_lock_n_noncoh (double cn0_dbhz,
                                                         double chip_rate,
                                                         size_t code_len,
                                                         size_t segments,
                                                         int order);

#define DP_ASYNC_DSSS_RX_FINE_MAX_POINTS 200000000u

  typedef struct
  {
    int    k;        
    double g;        
    double gamma_sq; 
    size_t blocks;   
    size_t n_s;      
    double rho;      
    double p_w;      
    double p_miss;   
    double thr_db;   
    double sd_hz;    
    double chirp_loss_db; 
    double max_rate; 
    size_t n_rate;   
    double start_share; 
    int too_costly;  
  } dp_async_dsss_receiver_fine_t;

  int dp_async_dsss_receiver_fine_design (
      double cn0_dbhz, double chip_rate, size_t code_len, double p_flip,
      double symbol_rate, int m, size_t refine_segments, double e_hz,
      double rate_hz_s, double eps_chip, double block_s, double pfa,
      double p_ho, size_t max_blocks, dp_async_dsss_receiver_fine_t *out);
#define DP_ASYNC_DSSS_RX_DLL_BN 0.002
#define DP_ASYNC_DSSS_RX_DLL_SPACING 0.5
  /* The damping of both Dlls this receiver builds, the tracker and the
   * refine collector, and the collector's early-late spacing, chips. Named
   * once because create() checks the very arguments each build site passes
   * (dp_dll_params_ok(), doppler#2103). */
#define DP_ASYNC_DSSS_RX_DLL_ZETA 0.707
#define DP_ASYNC_DSSS_RX_REFINE_DLL_SPACING 0.5
  /* The demodulator, MpskReceiver, as the track chain builds it: its
   * carrier loop off (bn 0: the pre-despread loop is the one carrier
   * tracker), its loops' damping, its timing loop's bn (see the build site
   * in async_dsss_receiver_core.c), its lock threshold, and MpskReceiver's
   * default RRC arguments, which the integrate-and-dump pulse does not
   * read. Named once so a harness that builds the same demodulator alone
   * (native/validation/async_dsss_receiver_loss.c) cannot drift from it. */
#define DP_ASYNC_DSSS_RX_DEMOD_RRC_BETA 0.35
#define DP_ASYNC_DSSS_RX_DEMOD_RRC_SPAN 8
#define DP_ASYNC_DSSS_RX_DEMOD_ZETA 0.707
#define DP_ASYNC_DSSS_RX_DEMOD_BN_TIMING 0.005
#define DP_ASYNC_DSSS_RX_DEMOD_LOCK_THRESH 0.3

#define DP_ASYNC_DSSS_RX_REF_SPAN 126u
#define DP_ASYNC_DSSS_RX_REF_PE 0.019
#define DP_ASYNC_DSSS_RX_REF_TARGET 5e-4
#define DP_ASYNC_DSSS_RX_REF_SIGN_FRAC 0.5

#define DP_ASYNC_DSSS_RX_REFINE_MIN_BLOCKS 7u

#define DP_ASYNC_DSSS_RX_SEARCH_THREADS 4

#define DP_ASYNC_DSSS_RX_MAX_PEAKS 16u

#define DP_ASYNC_DSSS_RX_MAX_EXCLUSIONS 64u

/* The symbol lock: the ratio of sums of I^2 - Q^2 over I^2 + Q^2 on disjoint
 * blocks of emitted symbols, cos(2*phi) weighted by power (locked -> near
 * +1, noise -> 0). It is the demodulator's carrier lock, one test read under
 * two names. create() sizes the block and its counts from these: the shortest
 * block whose misses, two in a row, keep false drops to the budget
 * (docs/design/async-dsss-receiver.md, "The symbol lock"). */
#define DP_ASYNC_DSSS_RX_SYM_LOCK_PFA 3e-2
#define DP_ASYNC_DSSS_RX_DEMOD_LOSS_DB 0.6
#define DP_ASYNC_DSSS_RX_SYM_LOCK_RUNS 2.0
#define DP_ASYNC_DSSS_RX_LOCK_UP 0.5
#define DP_ASYNC_DSSS_RX_LOCK_DROP 1e-3
#define DP_ASYNC_DSSS_RX_LOCK_DECLARE 1e-2
#define DP_ASYNC_DSSS_RX_LOCK_SPAN_S 600.0
#define DP_ASYNC_DSSS_RX_LOCK_TESTS 4.0

#define DP_ASYNC_DSSS_RX_HO_NONE 0
#define DP_ASYNC_DSSS_RX_HO_SEED 1
#define DP_ASYNC_DSSS_RX_HO_DATA 2
#define DP_ASYNC_DSSS_RX_HO_FINE 3
#define DP_ASYNC_DSSS_RX_FINE_P_HO 0.99

/* SSOT: enum=async_dsss_rx_state */
typedef enum
{
  DP_ASYNC_DSSS_RX_SEARCHING = 0, 
  DP_ASYNC_DSSS_RX_REFINING = 1, 
  DP_ASYNC_DSSS_RX_TRACKING = 2, 
  DP_ASYNC_DSSS_RX_IDLE     = 3, 
  DP_ASYNC_DSSS_RX_LOST = 4,     
} dp_async_dsss_rx_state_t;

typedef struct
{
  dp_correlator_state_t *acq; 
  /* Refine stage: an LO at the hit's Doppler and a collection Dll feeding
   * CarrierAcquisition via a RateConverter. Rebuilt on every real
   * acquisition hit and on reset(); otherwise untouched. */
  dp_lo_state_t refine_lo;             
  dp_dll_state_t *refine_dll;          
  dp_RateConverter_state_t *refine_rc; 
  dp_carrier_acq_state_t *ca;          
  size_t refine_segments;              
  uint64_t refine_samples_fed;         
  uint64_t refine_periods;             
  uint64_t refine_dwell_periods;       
  /* Scratch, not state -- sized once per refine-chain (re)build (no
   * allocation in the steps() hot path): refine_dll's own emitted
   * partials, then refine_rc's resampled output (none with fine_on). */
  float _Complex *refine_dll_out_buf; 
  size_t refine_dll_out_cap;          
  uint64_t *refine_place;     
  float _Complex *refine_rc_out_buf;  
  size_t refine_rc_out_cap;           
  /* Track stage. The pre-despread carrier loop is carrier_nda at M = 2,
   * updated once a code period (its update period is the period's
   * samples) on the Dll's despread window sum, with the unit
   * denominator fed the Dll's window noise and the ratio-of-sums block
   * lock (see adr_seed_track_chain() and adr_track_period()). */
  dp_carrier_nda_state_t car;    
  dp_dll_state_t           *dll; 
  dp_RateConverter_state_t *rc;  
  dp_mpsk_receiver_state_t *rx;  
  /* Scratch, not state -- sized at every track-chain (re)build and never
   * in the steps() hot path (#1192, docs/design/async-dsss-receiver.md
   * §11.5): the live
   * Dll's partials for ONE code period, then rc's resampled output for
   * it. The chain runs a period at a time, so both are fixed by tsamps
   * and rc->rate; they only ever grow. */
  float _Complex *track_dll_out_buf; 
  size_t track_dll_out_cap;          
  float _Complex *track_rc_out_buf;  
  size_t track_rc_out_cap;           
  /* Shared carrier-wipe scratch/carry -- refine and track stages never
   * run concurrently and both wipe in whole `tsamps`-sample periods, so
   * one buffer set serves either. */
  size_t          tsamps; 
  float _Complex *car_wiped_buf; 
  float _Complex *car_carry_buf; 
  size_t car_carry_len;          
  /* Symbols a call produced past its out, delivered first by the next
   * call (#2469). The store has a fixed capacity so the blob keeps one
   * size per object, padded like the carry. */
  float _Complex *hold_buf;  
  size_t          hold_len;  
  size_t          hold_cap;  
  float _Complex *steps_buf; 
  size_t steps_cap;          
  size_t consumed;           
  /* Own copy of the spreading code (same rationale as DsssReceiver's
   * own copy -- neither dp_correlator_create_continuous() nor
   * dp_dll_create()'s borrow-vs-copy semantics are part of their public
   * contract). */
  uint8_t *code;     
  size_t   code_len; 
  /* Config, the same for every seed. */
  double spc;         
  int m;              
  int differential;   
  size_t segments;    
  size_t sps;         
  int    n;           
  double chip_rate;   
  double symbol_rate; 
  double bn_carrier;  
  double car_gamma;   
  int      car_order; 
  uint32_t car_blk;   
  uint32_t car_up;    
  uint32_t car_down;  
  double   cn0_dbhz;  
  double pfa;         
  double pd;          
  /* Refine-stage tuning, fixed at construction (see each on
   * dp_async_dsss_receiver_create(), which says which act only with the
   * fine estimate off). */
  double refine_max_error_db;       
  size_t refine_samples_per_symbol; 
  double refine_design_margin_db;   
  size_t refine_n_fft;              
  size_t refine_zero_pad;           
  bool refine_sequential;           
  size_t refine_max_n_blocks;       
  size_t refine_min_blocks;         
  double carrier_freq_hz; 
  int    state; 
  double fade_hold_s;         
  uint64_t fade_hold_samples; 
  double   sample_rate;       
  bool     reacquire;            
  bool refine;                   
  uint64_t state_samples;        
  double code_only_s;            
  double   doppler_rate; 
  uint64_t samples_in;   
  bool align_pending;    
  /* The search's own rate. The engine runs at the rate where one code
   * period is dp_correlator_period_samples(code_len) samples (a power of two:
   * its transforms are that long); refine and tracking run at the
   * caller's. `srch_rs` resamples the input to it while searching and
   * is NULL when the caller already feeds that rate. Search sample j
   * since the resampler last restarted carries input index
   * `srch_origin + j / srch_ratio - dp_resamp_get_execute_delay()` (resamp's
   * own contract), which is how a hit's position is mapped back. */
  dp_resamp_state_t *srch_rs; 
  double          srch_ratio; 
  float _Complex *srch_buf;   
  size_t   srch_cap;          
  uint64_t *srch_place;       
  size_t   srch_place_cap;    
  uint64_t srch_origin;       
  uint64_t srch_n;            
  /* The hand-off maps a hit to input index t, which the resampler's lag
   * puts a few samples BEHIND the call that reports it. The last
   * srch_hist_cap input samples are kept while searching, so the live
   * chain starts at ceil(t) exactly whatever the chunking (#2042's
   * invariance). Empty at the search rate. */
  float _Complex *srch_hist;     
  size_t          srch_hist_cap; 
  size_t srch_hist_len;          
  size_t srch_warm;              
  size_t rank;   
  size_t n_excl; 
  double excl[DP_ASYNC_DSSS_RX_MAX_EXCLUSIONS]; 
  uint64_t excl_at; 
  bool pooled;      
  size_t pick_want; 
  size_t n_picks;   
  double pick_phase[DP_ASYNC_DSSS_RX_MAX_PEAKS];     
  double   pick_doppler[DP_ASYNC_DSSS_RX_MAX_PEAKS]; 
  double   pick_cn0[DP_ASYNC_DSSS_RX_MAX_PEAKS];     
  uint64_t pick_at[DP_ASYNC_DSSS_RX_MAX_PEAKS];      
  uint64_t refused_hits;           
  int ho_src;                      
  uint64_t both_down_samples;      
  int had_lock;                    
  double seed_chip_phase;     
  double seed_doppler_hz_est; 
  double doppler_hz_est;      
  double cn0_dbhz_est;        
  /* The symbol lock's size (the DP_ASYNC_DSSS_RX_SYM_LOCK_PFA note), which
   * every demodulator built takes. */
  uint32_t sym_blk;  
  uint32_t sym_up;   
  uint32_t sym_down; 
  /* Telemetry: the attach REQUEST, kept because a new grid
   * (configure_chain_raw()) replaces the loops -- those are attached
   * from here (dp_async_dsss_receiver_set_telemetry). Borrowed, and never
   * in a blob: a handle to the outside world is not state. */
  dp_tlm_t *tlm;                         
  char      tlm_prefix[DP_TLM_NAME_MAX]; 
  uint32_t  tlm_decim;                   
  int32_t   tlm_sym_lock;   
  int32_t   tlm_sym_locked; 
  int32_t   tlm_sym_num;    
  int32_t   tlm_sym_den;    
  int32_t   tlm_state;      
  int32_t   tlm_handover;   
  int32_t   tlm_refused;    
  int32_t   tlm_fine_hz;    
  int32_t   tlm_fine_snr;   
  int32_t   tlm_fine_n;     
  int32_t   tlm_fine_i;     
  int32_t   tlm_fine_q;     
  int32_t   tlm_fine_fill;  
  int32_t   tlm_fine_thr;   
  int32_t   tlm_acq_fill;   
  /* The fine hand-over (dp_async_dsss_receiver_fine_design()). Config,
     set and restored by create(): fine_on, fine, fine_cap, fine_ppe.
     Running, in the blob: fine_n and fine_buf. */
  int                           fine_on;  
  dp_async_dsss_receiver_fine_t fine;     
  dp_ppe_state_t               *fine_ppe; 
  float _Complex               *fine_buf; 
  size_t                        fine_cap; 
  size_t                        fine_n;   
  double  fine_hz;        
  double  fine_snr_db;    
  int32_t tlm_phase_car;  
  int32_t tlm_phase_code; 
  int32_t tlm_cn0;        
  int32_t tlm_ho_src;     
  int32_t tlm_had_lock;   
  int32_t tlm_coast;      
  int32_t tlm_hold;       
  int32_t tlm_release;    
  /* The live chain starts a whole number of periods from the hand-off, and
   * CarrierAcquisition's refine decides up to its chain's lag past that, so
   * the start can lie in input an earlier call already passed (#2974). The
   * last refine_hist_cap refine samples are kept, a ring, so the start is
   * reached at any chunking. The cap is the most the refine decides past
   * its estimate, from the configuration at create: how far the refine
   * RateConverter's output count can trail its input
   * (dp_RateConverter_get_count_lag(), in partials of code_len * spc /
   * refine_segments samples each; 0 with fine_on, which has no
   * RateConverter), plus one partial of Dll framing, one
   * code period of the estimate's round-up and one tsamps block of the
   * refine's own. Running state: it travels in the blob (v17). Held for
   * the receiver's lifetime, up to ~38 KiB (Gold-1023 at 2 samples a
   * chip). Last in the struct, so every field the search and tracking
   * touch keeps the offset it had before the ring. */
  float _Complex *refine_hist;      
  size_t          refine_hist_cap;  
  size_t          refine_hist_len;  
  size_t          refine_hist_head; 
  struct dp__adr_strobes *strobes;
  struct dp__adr_frames *frames;
  /* The epoch count, "<prefix>.epoch.n" (doppler#4079).
   * Telemetry scratch, never in a blob: it runs only while attached. */
  int32_t tlm_epoch_n; 
  int64_t ep_n;        
  int64_t ep_last;     
  double  ep_t;        
  int ep_free;         
  dp_tlm_event_t tlm_call; 
  dp_tlm_event_t tlm_period;   
  dp_tlm_event_t tlm_epoch;    
  dp_tlm_event_t tlm_sum;      
  dp_tlm_event_t tlm_estimate; 
  dp_tlm_event_t tlm_status;   
  uint64_t tlm_due;            
  int      tlm_state_was;      
  int32_t tlm_pol_known; 
  dp_tlm_event_t tlm_desp; 
  int32_t tlm_desp_i;    
  int32_t tlm_desp_q;    
  dp_tlm_event_t tlm_decided; 
  uint64_t cn0_seen;     
  int64_t *refine_at;  
  int64_t tlm_off;     
  int64_t *track_at;   
  uint64_t *track_place; 
  uint64_t call_in0;   
  /* The code-only reference (configure_reference(), v25). Applied to the
   * wrapper's output, so held and tracked symbols are both covered. Last
   * in the struct, so every field above keeps its offset. */
  size_t ref_win;           
  size_t ref_span;          
  size_t ref_k;             
  float _Complex *ref_buf;  
  size_t          ref_len;  
  size_t          ref_head; 
  int             ref_pol;  
  int    ref_known;         
  size_t ref_trans;         
  /* What a seed restores, sized once. */
  size_t refine_det_blocks; 
  /* The live Dll's code-lock rule as sized for the grid, which every
   * seed restores. Derived with the grid, so not in the blob. */
  dp_lockdet_rule_t code_rule;       
  size_t            code_n_looks;    
  double            code_lock_alpha; 
} dp_async_dsss_receiver_state_t;

  dp_async_dsss_receiver_state_t *dp_async_dsss_receiver_create_why (
      const uint8_t *code, size_t code_len, double chip_rate,
      double symbol_rate, double sample_rate, int m, double cn0_dbhz,
      double pfa,
      double pd, double doppler_uncertainty, size_t segments, size_t sps,
      int differential, double refine_max_error_db,
      size_t refine_samples_per_symbol, double refine_design_margin_db,
      size_t refine_n_fft, size_t refine_zero_pad, bool refine_sequential,
      size_t refine_max_n_blocks, double carrier_freq_hz,
      double fade_hold_s, bool reacquire, const dp_wfm_frame_desc_t *frame,
      double doppler_rate, bool refine, int max_errors, size_t target_errors,
      double conf, const char **why);

  dp_async_dsss_receiver_state_t *dp_async_dsss_receiver_create (
      const uint8_t *code, size_t code_len, double chip_rate,
      double symbol_rate, double sample_rate, int m, double cn0_dbhz,
      double pfa,
      double pd, double doppler_uncertainty, size_t segments, size_t sps,
      int differential, double refine_max_error_db,
      size_t refine_samples_per_symbol, double refine_design_margin_db,
      size_t refine_n_fft, size_t refine_zero_pad, bool refine_sequential,
      size_t refine_max_n_blocks, double carrier_freq_hz,
      double fade_hold_s, bool reacquire, const dp_wfm_frame_desc_t *frame,
      double doppler_rate, bool refine, int max_errors, size_t target_errors,
      double conf);

  dp_async_dsss_receiver_state_t *dp_async_dsss_receiver_create_ccsds415 (
      const uint8_t *code, size_t code_len, double carrier_freq_hz,
      double sample_rate, double symbol_rate, bool precompensated,
      const char **why);

  int dp_async_dsss_receiver_set_fade_hold_s (dp_async_dsss_receiver_state_t *state,
                                              double fade_hold_s);

  double dp_async_dsss_receiver_get_fade_hold_s (
      const dp_async_dsss_receiver_state_t *state);

  int dp_async_dsss_receiver_get_max_errors (
      const dp_async_dsss_receiver_state_t *state);

  size_t dp_async_dsss_receiver_get_target_errors (
      const dp_async_dsss_receiver_state_t *state);

  double dp_async_dsss_receiver_get_conf (
      const dp_async_dsss_receiver_state_t *state);

  void dp_async_dsss_receiver_destroy (dp_async_dsss_receiver_state_t *state);

  void dp_async_dsss_receiver_reset (dp_async_dsss_receiver_state_t *state);

  int dp_async_dsss_receiver_set_telemetry (
      dp_async_dsss_receiver_state_t *state, dp_tlm_t *tlm, const char *prefix,
      uint32_t decim);

  size_t dp_async_dsss_receiver_steps_max_out (
      dp_async_dsss_receiver_state_t *state, size_t x_len);

  size_t dp_async_dsss_receiver_get_consumed (
      const dp_async_dsss_receiver_state_t *state);

  size_t dp_async_dsss_receiver_get_window_len (
      const dp_async_dsss_receiver_state_t *state);

  int dp_async_dsss_receiver_get_polarity_known (
      const dp_async_dsss_receiver_state_t *state);

  int dp_async_dsss_receiver_get_polarity (
      const dp_async_dsss_receiver_state_t *state);

  size_t dp_async_dsss_receiver_steps (dp_async_dsss_receiver_state_t *state,
                                    const float _Complex *x, size_t x_len,
                                    float _Complex *out, size_t max_out);

  size_t dp_async_dsss_receiver_frames_max_out (
      const dp_async_dsss_receiver_state_t *state);

  size_t dp_async_dsss_receiver_frames (
      const dp_async_dsss_receiver_state_t *state, size_t n,
      dp_frame_reader_row_t *out, size_t max_out);

  size_t dp_async_dsss_receiver_frame_data_max_out (
      const dp_async_dsss_receiver_state_t *state);

  size_t dp_async_dsss_receiver_frame_data (
      const dp_async_dsss_receiver_state_t *state, size_t i, uint8_t *out,
      size_t max_out, const char **why);

  size_t dp_async_dsss_receiver_frame_bits_max_out (
      const dp_async_dsss_receiver_state_t *state);

  size_t dp_async_dsss_receiver_frame_bits (
      const dp_async_dsss_receiver_state_t *state, size_t i, uint8_t *out,
      size_t max_out, const char **why);

  const dp_wfm_frame_desc_t *dp_async_dsss_receiver_frame_desc (
      const dp_async_dsss_receiver_state_t *state);

  dp_rate_interval_t dp_async_dsss_receiver_fer (
      const dp_async_dsss_receiver_state_t *state);

  void dp_async_dsss_receiver_end (dp_async_dsss_receiver_state_t *state);

  size_t dp_async_dsss_receiver_get_good_frames (
      const dp_async_dsss_receiver_state_t *state);

  size_t dp_async_dsss_receiver_get_bad_frames (
      const dp_async_dsss_receiver_state_t *state);

  int dp_async_dsss_receiver_get_enough (
      const dp_async_dsss_receiver_state_t *state);

  int dp_async_dsss_receiver_seed (dp_async_dsss_receiver_state_t *state,
                                double chip_phase, double doppler_hz_est,
                                double cn0_dbhz_est);

  int dp_async_dsss_receiver_seed_ok (const dp_async_dsss_receiver_state_t *state,
                                      double chip_phase,
                                      double doppler_hz_est);

  typedef struct
  {
    int state; 
    double doppler_hz; 
    double chip_phase; 
    double code_rate;  
    double cn0_dbhz_est; 
    int    code_locked;  
    int    locked;       
    int    symbol_locked; 
    int    carrier_locked; 
    int    demod_carrier_locked; 
    int    sync_locked;  
    double lock_metric;  
    double lock_threshold; 
    double car_last_error; 
    double mpsk_last_error; 
    uint64_t state_samples; 
    uint64_t both_down_samples; 
    uint64_t refused_hits;      
    uint64_t carrier_lock_n_noncoh; 
    int polarity_known; 
  } dp_async_dsss_receiver_status_t;

  dp_async_dsss_receiver_status_t dp_async_dsss_receiver_status (
      const dp_async_dsss_receiver_state_t *state);

  int dp_async_dsss_receiver_get_lost (const dp_async_dsss_receiver_state_t *state);

  int dp_async_dsss_receiver_configure_search_raw (
      dp_async_dsss_receiver_state_t *state, size_t doppler_bins,
      size_t n_noncoh);

  int dp_async_dsss_receiver_set_refine_min_blocks (
      dp_async_dsss_receiver_state_t *state, size_t n_blocks);

  int dp_async_dsss_receiver_set_threads (
      dp_async_dsss_receiver_state_t *state, int n);

  int dp_async_dsss_receiver_set_rank (dp_async_dsss_receiver_state_t *state,
                                       size_t rank);

  size_t dp_async_dsss_receiver_get_rank (
      const dp_async_dsss_receiver_state_t *state);

  int dp_async_dsss_receiver_set_exclusions (
      dp_async_dsss_receiver_state_t *state, const double *phases,
      size_t phases_len);

  size_t dp_async_dsss_receiver_get_n_exclusions (
      const dp_async_dsss_receiver_state_t *state);

  int dp_async_dsss_receiver_get_threads (
      const dp_async_dsss_receiver_state_t *state);

  size_t dp_async_dsss_receiver_get_coherent_bins (
      const dp_async_dsss_receiver_state_t *state);

  size_t dp_async_dsss_receiver_get_carrier_lock_n_noncoh (
      const dp_async_dsss_receiver_state_t *state);

  void dp_async_dsss_receiver_configure_lock_raw (
      dp_async_dsss_receiver_state_t *state, double up_thresh,
      double down_thresh, size_t n_looks, double alpha, uint32_t n_up,
      uint32_t n_down);

  int dp_async_dsss_receiver_configure_reference (
      dp_async_dsss_receiver_state_t *state, size_t window_len);

  int dp_async_dsss_receiver_configure_chain_raw (
      dp_async_dsss_receiver_state_t *state, size_t segments, size_t sps,
      int n);

  int    dp_async_dsss_receiver_get_tracking (
      const dp_async_dsss_receiver_state_t *state);
  int    dp_async_dsss_receiver_get_refining (
      const dp_async_dsss_receiver_state_t *state);
  double dp_async_dsss_receiver_get_doppler_hz (
      const dp_async_dsss_receiver_state_t *state);
  double dp_async_dsss_receiver_get_cn0_dbhz_est (
      const dp_async_dsss_receiver_state_t *state);
  double dp_async_dsss_receiver_get_cn0_dbhz_now (
      const dp_async_dsss_receiver_state_t *state);
  size_t dp_async_dsss_receiver_get_segments (
      const dp_async_dsss_receiver_state_t *state);
  size_t dp_async_dsss_receiver_get_sps (const dp_async_dsss_receiver_state_t *state);
  int    dp_async_dsss_receiver_get_n (const dp_async_dsss_receiver_state_t *state);
  double dp_async_dsss_receiver_get_chip_phase (
      const dp_async_dsss_receiver_state_t *state);
  double dp_async_dsss_receiver_get_code_rate (
      const dp_async_dsss_receiver_state_t *state);
  double dp_async_dsss_receiver_get_lock (
      const dp_async_dsss_receiver_state_t *state);
  int dp_async_dsss_receiver_get_locked (
      const dp_async_dsss_receiver_state_t *state);
  int dp_async_dsss_receiver_get_symbol_locked (
      const dp_async_dsss_receiver_state_t *state);
  int dp_async_dsss_receiver_get_code_locked (
      const dp_async_dsss_receiver_state_t *state);
  double dp_async_dsss_receiver_get_settle_time (
      const dp_async_dsss_receiver_state_t *state);
  double dp_async_dsss_receiver_get_car_last_error (
      const dp_async_dsss_receiver_state_t *state);
  double dp_async_dsss_receiver_get_car_nco_freq (
      const dp_async_dsss_receiver_state_t *state);
  double dp_async_dsss_receiver_get_mpsk_last_error (
      const dp_async_dsss_receiver_state_t *state);
  double dp_async_dsss_receiver_get_lock_metric (
      const dp_async_dsss_receiver_state_t *state);
  double dp_async_dsss_receiver_get_lock_threshold (
      const dp_async_dsss_receiver_state_t *state);

  dp_lockdet_rule_t dp_async_dsss_receiver_get_sym_lock_rule (
      const dp_async_dsss_receiver_state_t *state);
  dp_lockdet_rule_t dp_async_dsss_receiver_get_car_lock_rule (
      const dp_async_dsss_receiver_state_t *state);
  dp_lockdet_rule_t dp_async_dsss_receiver_get_code_lock_rule (
      const dp_async_dsss_receiver_state_t *state);
  dp_lockdet_rule_t dp_async_dsss_receiver_get_demod_lock_rule (
      const dp_async_dsss_receiver_state_t *state);
  dp_lockdet_rule_t dp_async_dsss_receiver_get_demod_sync_lock_rule (
      const dp_async_dsss_receiver_state_t *state);

  int dp_async_dsss_receiver_get_handover_source (
      const dp_async_dsss_receiver_state_t *state);

  /* ── Serializable state (standard bytes interface; see dp_state.h) ──────
   * Composition: acq + refine_lo + refine_dll + (refine_rc + ca, with the
   * fine estimate off) + car + dll + rc + rx, a shape fixed at
   * create; segments/sps/n/
   * refine_segments are the layout key. */

  typedef struct
  {
    uint8_t  state;        
    uint8_t  had_lock;     
    uint8_t  _pad[6]; 
    double   seed_chip_phase;     
    double   seed_doppler_hz_est; 
    double   doppler_hz_est;      
    double   cn0_dbhz_est;        
    uint64_t segments;        
    uint64_t sps;             
    uint64_t n;               
    uint64_t refine_segments; 
    uint64_t refine_samples_fed; 
    uint64_t car_carry_len;   
    uint64_t state_samples;   
    uint64_t both_down_samples; 
    uint64_t refused_hits; 
    uint64_t refine_min_blocks; 
    uint64_t samples_in;    
    uint64_t align_pending; 
    uint64_t rank;          
    uint64_t n_excl;        
    double   excl[DP_ASYNC_DSSS_RX_MAX_EXCLUSIONS]; 
    uint64_t srch_origin;   
    uint64_t srch_n;        
    uint64_t srch_hist_len; 
    uint64_t pooled;        
    uint64_t pick_want;     
    uint64_t n_picks;       
    double   pick_phase[DP_ASYNC_DSSS_RX_MAX_PEAKS]; 
    double   pick_doppler[DP_ASYNC_DSSS_RX_MAX_PEAKS]; 
    double   pick_cn0[DP_ASYNC_DSSS_RX_MAX_PEAKS];     
    uint64_t refine_hist_cap; 
    uint64_t refine_hist_len; 
    uint64_t excl_at; 
    uint64_t pick_at[DP_ASYNC_DSSS_RX_MAX_PEAKS]; 
    uint64_t ho_src; 
    uint64_t fine_n; 
    uint64_t hold_cap; 
    uint64_t hold_len; 
    uint64_t ref_win;   
    uint64_t ref_len;   
    uint64_t ref_head;  
    int64_t  ref_pol;   
    uint64_t ref_known; 
    uint64_t refine_periods; 
    uint64_t refine_dwell_periods; 
    uint64_t place_n; 
    uint64_t place_rc_out; 
    double   place_wrap_t; 
    double fade_hold_s; 
  } dp_async_dsss_receiver_extra_t;

#define DP_ASYNC_DSSS_RECEIVER_STATE_MAGIC DP_FOURCC ('A', 'D', 'R', 'X')
#define DP_ASYNC_DSSS_RECEIVER_STATE_VERSION 40u /* v40: the frame reader (#4214); v39: where each symbol sits on the input clock (#4214); v38: the held symbols have their sign already (#982); v37: the demodulator's carrier loop is off (#982), so an older blob, whose demodulator brings its loop back, is refused; v36: the carrier's hold point is the carrier's own (#4098); v35: the timing rate's hold is the timing loop's own (#4098); v34: v31's count is gone (#4090); v33: the timing rate's hold, and the symbol lock's sums are the demodulator's (#4040); v32: LockDet's stated rates (#4046); v31: the code periods run since the hand-over or the last hold (#4055); v28: the refine's carrier wipe-off is an LO ('LO' child for refine_lo), its Costas loop gone, and with the fine estimate its clock is packed and refine_rc and ca are not children (#4006); v27: the demodulator's timing loop reads one rail (#3132), so an older loop's state is refused here, before any child; v26: the demodulator's timing loop is DTTL, its detector packed as a reject key; v25: the code-only reference's window, ring, phase and polarity (configure_reference); v24: the held symbols' store (#2469); v23: the fine hand-over's buffer and count (ho_src 3); v22: the pre-despread carrier loop is carrier_nda ('CNDA' children for car and car_held); v21: the squared-stream refine estimator reverted, its fields gone (79fa50cfe); v20: no threads, the search's own blob carries set_threads()'s request (#3055); v19: the squared-stream refine estimator (§4.7); v18: the exclusions' and picks' samples; v17: the refine hand-over's ring (#2974); v16: the search child is the correlator's search flavor ('CORL', #2752 3.4b); v15: pooled, search-only picks; v14: the search resampler and its origin; v13: rank, exclusions; v12: samples_in, the dwell alignment, threads; v11: no cell mode; v10: the dll children grew (output level, #2495); v9: refine_min_blocks; v8: refused_hits; v7: no hand-off flavor; v6: the cell pull-in */

  size_t dp_async_dsss_receiver_state_bytes (
      const dp_async_dsss_receiver_state_t *state);
  void   dp_async_dsss_receiver_get_state (
      const dp_async_dsss_receiver_state_t *state, void *blob);
  int dp_async_dsss_receiver_set_state (dp_async_dsss_receiver_state_t *state,
                                     const void *blob);

#ifdef __cplusplus
}
#endif

#endif /* ASYNC_DSSS_RECEIVER_CORE_H */
```


