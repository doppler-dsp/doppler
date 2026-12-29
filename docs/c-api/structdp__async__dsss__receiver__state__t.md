

# Struct dp\_async\_dsss\_receiver\_state\_t



[**ClassList**](annotated.md) **>** [**dp\_async\_dsss\_receiver\_state\_t**](structdp__async__dsss__receiver__state__t.md)



_Composed receiver state._ [More...](#detailed-description)

* `#include <async_dsss_receiver_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  [**dp\_correlator\_state\_t**](structdp__correlator__state__t.md) \* | [**acq**](#variable-acq)  <br> |
|  bool | [**align\_pending**](#variable-align_pending)  <br> |
|  double | [**bn\_carrier**](#variable-bn_carrier)  <br> |
|  uint64\_t | [**both\_down\_samples**](#variable-both_down_samples)  <br> |
|  [**dp\_carrier\_acq\_state\_t**](structdp__carrier__acq__state__t.md) \* | [**ca**](#variable-ca)  <br> |
|  uint64\_t | [**call\_in0**](#variable-call_in0)  <br> |
|  [**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md) | [**car**](#variable-car)  <br> |
|  uint32\_t | [**car\_blk**](#variable-car_blk)  <br> |
|  float \_Complex \* | [**car\_carry\_buf**](#variable-car_carry_buf)  <br> |
|  size\_t | [**car\_carry\_len**](#variable-car_carry_len)  <br> |
|  uint32\_t | [**car\_down**](#variable-car_down)  <br> |
|  double | [**car\_gamma**](#variable-car_gamma)  <br> |
|  int | [**car\_order**](#variable-car_order)  <br> |
|  uint32\_t | [**car\_up**](#variable-car_up)  <br> |
|  float \_Complex \* | [**car\_wiped\_buf**](#variable-car_wiped_buf)  <br> |
|  double | [**carrier\_freq\_hz**](#variable-carrier_freq_hz)  <br> |
|  double | [**chip\_rate**](#variable-chip_rate)  <br> |
|  double | [**cn0\_dbhz**](#variable-cn0_dbhz)  <br> |
|  double | [**cn0\_dbhz\_est**](#variable-cn0_dbhz_est)  <br> |
|  uint64\_t | [**cn0\_seen**](#variable-cn0_seen)  <br> |
|  uint8\_t \* | [**code**](#variable-code)  <br> |
|  size\_t | [**code\_len**](#variable-code_len)  <br> |
|  double | [**code\_lock\_alpha**](#variable-code_lock_alpha)  <br> |
|  size\_t | [**code\_n\_looks**](#variable-code_n_looks)  <br> |
|  double | [**code\_only\_s**](#variable-code_only_s)  <br> |
|  [**dp\_lockdet\_rule\_t**](structdp__lockdet__rule__t.md) | [**code\_rule**](#variable-code_rule)  <br> |
|  size\_t | [**consumed**](#variable-consumed)  <br> |
|  int | [**differential**](#variable-differential)  <br> |
|  [**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* | [**dll**](#variable-dll)  <br> |
|  double | [**doppler\_hz\_est**](#variable-doppler_hz_est)  <br> |
|  double | [**doppler\_rate**](#variable-doppler_rate)  <br> |
|  int | [**ep\_free**](#variable-ep_free)  <br> |
|  int64\_t | [**ep\_last**](#variable-ep_last)  <br> |
|  int64\_t | [**ep\_n**](#variable-ep_n)  <br> |
|  double | [**ep\_t**](#variable-ep_t)  <br> |
|  double | [**excl**](#variable-excl)  <br> |
|  uint64\_t | [**excl\_at**](#variable-excl_at)  <br> |
|  double | [**fade\_hold\_s**](#variable-fade_hold_s)  <br> |
|  uint64\_t | [**fade\_hold\_samples**](#variable-fade_hold_samples)  <br> |
|  [**dp\_async\_dsss\_receiver\_fine\_t**](structdp__async__dsss__receiver__fine__t.md) | [**fine**](#variable-fine)  <br> |
|  float \_Complex \* | [**fine\_buf**](#variable-fine_buf)  <br> |
|  size\_t | [**fine\_cap**](#variable-fine_cap)  <br> |
|  double | [**fine\_hz**](#variable-fine_hz)  <br> |
|  size\_t | [**fine\_n**](#variable-fine_n)  <br> |
|  int | [**fine\_on**](#variable-fine_on)  <br> |
|  [**dp\_ppe\_state\_t**](structdp__ppe__state__t.md) \* | [**fine\_ppe**](#variable-fine_ppe)  <br> |
|  double | [**fine\_snr\_db**](#variable-fine_snr_db)  <br> |
|  struct dp\_\_adr\_frames \* | [**frames**](#variable-frames)  <br> |
|  int | [**had\_lock**](#variable-had_lock)  <br> |
|  int | [**ho\_src**](#variable-ho_src)  <br> |
|  float \_Complex \* | [**hold\_buf**](#variable-hold_buf)  <br> |
|  size\_t | [**hold\_cap**](#variable-hold_cap)  <br> |
|  size\_t | [**hold\_len**](#variable-hold_len)  <br> |
|  int | [**m**](#variable-m)  <br> |
|  int | [**n**](#variable-n)  <br> |
|  size\_t | [**n\_excl**](#variable-n_excl)  <br> |
|  size\_t | [**n\_picks**](#variable-n_picks)  <br> |
|  double | [**pd**](#variable-pd)  <br> |
|  double | [**pfa**](#variable-pfa)  <br> |
|  uint64\_t | [**pick\_at**](#variable-pick_at)  <br> |
|  double | [**pick\_cn0**](#variable-pick_cn0)  <br> |
|  double | [**pick\_doppler**](#variable-pick_doppler)  <br> |
|  double | [**pick\_phase**](#variable-pick_phase)  <br> |
|  size\_t | [**pick\_want**](#variable-pick_want)  <br> |
|  bool | [**pooled**](#variable-pooled)  <br> |
|  size\_t | [**rank**](#variable-rank)  <br> |
|  [**dp\_RateConverter\_state\_t**](structdp__RateConverter__state__t.md) \* | [**rc**](#variable-rc)  <br> |
|  bool | [**reacquire**](#variable-reacquire)  <br> |
|  float \_Complex \* | [**ref\_buf**](#variable-ref_buf)  <br> |
|  size\_t | [**ref\_head**](#variable-ref_head)  <br> |
|  size\_t | [**ref\_k**](#variable-ref_k)  <br> |
|  int | [**ref\_known**](#variable-ref_known)  <br> |
|  size\_t | [**ref\_len**](#variable-ref_len)  <br> |
|  int | [**ref\_pol**](#variable-ref_pol)  <br> |
|  size\_t | [**ref\_span**](#variable-ref_span)  <br> |
|  size\_t | [**ref\_trans**](#variable-ref_trans)  <br> |
|  size\_t | [**ref\_win**](#variable-ref_win)  <br> |
|  bool | [**refine**](#variable-refine)  <br> |
|  int64\_t \* | [**refine\_at**](#variable-refine_at)  <br> |
|  double | [**refine\_design\_margin\_db**](#variable-refine_design_margin_db)  <br> |
|  size\_t | [**refine\_det\_blocks**](#variable-refine_det_blocks)  <br> |
|  [**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* | [**refine\_dll**](#variable-refine_dll)  <br> |
|  float \_Complex \* | [**refine\_dll\_out\_buf**](#variable-refine_dll_out_buf)  <br> |
|  size\_t | [**refine\_dll\_out\_cap**](#variable-refine_dll_out_cap)  <br> |
|  uint64\_t | [**refine\_dwell\_periods**](#variable-refine_dwell_periods)  <br> |
|  float \_Complex \* | [**refine\_hist**](#variable-refine_hist)  <br> |
|  size\_t | [**refine\_hist\_cap**](#variable-refine_hist_cap)  <br> |
|  size\_t | [**refine\_hist\_head**](#variable-refine_hist_head)  <br> |
|  size\_t | [**refine\_hist\_len**](#variable-refine_hist_len)  <br> |
|  [**dp\_lo\_state\_t**](structdp__lo__state__t.md) | [**refine\_lo**](#variable-refine_lo)  <br> |
|  double | [**refine\_max\_error\_db**](#variable-refine_max_error_db)  <br> |
|  size\_t | [**refine\_max\_n\_blocks**](#variable-refine_max_n_blocks)  <br> |
|  size\_t | [**refine\_min\_blocks**](#variable-refine_min_blocks)  <br> |
|  size\_t | [**refine\_n\_fft**](#variable-refine_n_fft)  <br> |
|  uint64\_t | [**refine\_periods**](#variable-refine_periods)  <br> |
|  uint64\_t \* | [**refine\_place**](#variable-refine_place)  <br> |
|  [**dp\_RateConverter\_state\_t**](structdp__RateConverter__state__t.md) \* | [**refine\_rc**](#variable-refine_rc)  <br> |
|  float \_Complex \* | [**refine\_rc\_out\_buf**](#variable-refine_rc_out_buf)  <br> |
|  size\_t | [**refine\_rc\_out\_cap**](#variable-refine_rc_out_cap)  <br> |
|  uint64\_t | [**refine\_samples\_fed**](#variable-refine_samples_fed)  <br> |
|  size\_t | [**refine\_samples\_per\_symbol**](#variable-refine_samples_per_symbol)  <br> |
|  size\_t | [**refine\_segments**](#variable-refine_segments)  <br> |
|  bool | [**refine\_sequential**](#variable-refine_sequential)  <br> |
|  size\_t | [**refine\_zero\_pad**](#variable-refine_zero_pad)  <br> |
|  uint64\_t | [**refused\_hits**](#variable-refused_hits)  <br> |
|  [**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) \* | [**rx**](#variable-rx)  <br> |
|  double | [**sample\_rate**](#variable-sample_rate)  <br> |
|  uint64\_t | [**samples\_in**](#variable-samples_in)  <br> |
|  double | [**seed\_chip\_phase**](#variable-seed_chip_phase)  <br> |
|  double | [**seed\_doppler\_hz\_est**](#variable-seed_doppler_hz_est)  <br> |
|  size\_t | [**segments**](#variable-segments)  <br> |
|  double | [**spc**](#variable-spc)  <br> |
|  size\_t | [**sps**](#variable-sps)  <br> |
|  float \_Complex \* | [**srch\_buf**](#variable-srch_buf)  <br> |
|  size\_t | [**srch\_cap**](#variable-srch_cap)  <br> |
|  float \_Complex \* | [**srch\_hist**](#variable-srch_hist)  <br> |
|  size\_t | [**srch\_hist\_cap**](#variable-srch_hist_cap)  <br> |
|  size\_t | [**srch\_hist\_len**](#variable-srch_hist_len)  <br> |
|  uint64\_t | [**srch\_n**](#variable-srch_n)  <br> |
|  uint64\_t | [**srch\_origin**](#variable-srch_origin)  <br> |
|  uint64\_t \* | [**srch\_place**](#variable-srch_place)  <br> |
|  size\_t | [**srch\_place\_cap**](#variable-srch_place_cap)  <br> |
|  double | [**srch\_ratio**](#variable-srch_ratio)  <br> |
|  [**dp\_resamp\_state\_t**](structdp__resamp__state__t.md) \* | [**srch\_rs**](#variable-srch_rs)  <br> |
|  size\_t | [**srch\_warm**](#variable-srch_warm)  <br> |
|  int | [**state**](#variable-state)  <br> |
|  uint64\_t | [**state\_samples**](#variable-state_samples)  <br> |
|  float \_Complex \* | [**steps\_buf**](#variable-steps_buf)  <br> |
|  size\_t | [**steps\_cap**](#variable-steps_cap)  <br> |
|  struct dp\_\_adr\_strobes \* | [**strobes**](#variable-strobes)  <br> |
|  uint32\_t | [**sym\_blk**](#variable-sym_blk)  <br> |
|  uint32\_t | [**sym\_down**](#variable-sym_down)  <br> |
|  uint32\_t | [**sym\_up**](#variable-sym_up)  <br> |
|  double | [**symbol\_rate**](#variable-symbol_rate)  <br> |
|  [**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* | [**tlm**](#variable-tlm)  <br> |
|  int32\_t | [**tlm\_acq\_fill**](#variable-tlm_acq_fill)  <br> |
|  [**dp\_tlm\_event\_t**](structdp__tlm__event__t.md) | [**tlm\_call**](#variable-tlm_call)  <br> |
|  int32\_t | [**tlm\_cn0**](#variable-tlm_cn0)  <br> |
|  int32\_t | [**tlm\_coast**](#variable-tlm_coast)  <br> |
|  [**dp\_tlm\_event\_t**](structdp__tlm__event__t.md) | [**tlm\_decided**](#variable-tlm_decided)  <br> |
|  uint32\_t | [**tlm\_decim**](#variable-tlm_decim)  <br> |
|  [**dp\_tlm\_event\_t**](structdp__tlm__event__t.md) | [**tlm\_desp**](#variable-tlm_desp)  <br> |
|  int32\_t | [**tlm\_desp\_i**](#variable-tlm_desp_i)  <br> |
|  int32\_t | [**tlm\_desp\_q**](#variable-tlm_desp_q)  <br> |
|  uint64\_t | [**tlm\_due**](#variable-tlm_due)  <br> |
|  [**dp\_tlm\_event\_t**](structdp__tlm__event__t.md) | [**tlm\_epoch**](#variable-tlm_epoch)  <br> |
|  int32\_t | [**tlm\_epoch\_n**](#variable-tlm_epoch_n)  <br> |
|  [**dp\_tlm\_event\_t**](structdp__tlm__event__t.md) | [**tlm\_estimate**](#variable-tlm_estimate)  <br> |
|  int32\_t | [**tlm\_fine\_fill**](#variable-tlm_fine_fill)  <br> |
|  int32\_t | [**tlm\_fine\_hz**](#variable-tlm_fine_hz)  <br> |
|  int32\_t | [**tlm\_fine\_i**](#variable-tlm_fine_i)  <br> |
|  int32\_t | [**tlm\_fine\_n**](#variable-tlm_fine_n)  <br> |
|  int32\_t | [**tlm\_fine\_q**](#variable-tlm_fine_q)  <br> |
|  int32\_t | [**tlm\_fine\_snr**](#variable-tlm_fine_snr)  <br> |
|  int32\_t | [**tlm\_fine\_thr**](#variable-tlm_fine_thr)  <br> |
|  int32\_t | [**tlm\_had\_lock**](#variable-tlm_had_lock)  <br> |
|  int32\_t | [**tlm\_handover**](#variable-tlm_handover)  <br> |
|  int32\_t | [**tlm\_ho\_src**](#variable-tlm_ho_src)  <br> |
|  int32\_t | [**tlm\_hold**](#variable-tlm_hold)  <br> |
|  int64\_t | [**tlm\_off**](#variable-tlm_off)  <br> |
|  [**dp\_tlm\_event\_t**](structdp__tlm__event__t.md) | [**tlm\_period**](#variable-tlm_period)  <br> |
|  int32\_t | [**tlm\_phase\_car**](#variable-tlm_phase_car)  <br> |
|  int32\_t | [**tlm\_phase\_code**](#variable-tlm_phase_code)  <br> |
|  int32\_t | [**tlm\_pol\_known**](#variable-tlm_pol_known)  <br> |
|  char | [**tlm\_prefix**](#variable-tlm_prefix)  <br> |
|  int32\_t | [**tlm\_refused**](#variable-tlm_refused)  <br> |
|  int32\_t | [**tlm\_release**](#variable-tlm_release)  <br> |
|  int32\_t | [**tlm\_state**](#variable-tlm_state)  <br> |
|  int | [**tlm\_state\_was**](#variable-tlm_state_was)  <br> |
|  [**dp\_tlm\_event\_t**](structdp__tlm__event__t.md) | [**tlm\_status**](#variable-tlm_status)  <br> |
|  [**dp\_tlm\_event\_t**](structdp__tlm__event__t.md) | [**tlm\_sum**](#variable-tlm_sum)  <br> |
|  int32\_t | [**tlm\_sym\_den**](#variable-tlm_sym_den)  <br> |
|  int32\_t | [**tlm\_sym\_lock**](#variable-tlm_sym_lock)  <br> |
|  int32\_t | [**tlm\_sym\_locked**](#variable-tlm_sym_locked)  <br> |
|  int32\_t | [**tlm\_sym\_num**](#variable-tlm_sym_num)  <br> |
|  int64\_t \* | [**track\_at**](#variable-track_at)  <br> |
|  float \_Complex \* | [**track\_dll\_out\_buf**](#variable-track_dll_out_buf)  <br> |
|  size\_t | [**track\_dll\_out\_cap**](#variable-track_dll_out_cap)  <br> |
|  uint64\_t \* | [**track\_place**](#variable-track_place)  <br> |
|  float \_Complex \* | [**track\_rc\_out\_buf**](#variable-track_rc_out_buf)  <br> |
|  size\_t | [**track\_rc\_out\_cap**](#variable-track_rc_out_cap)  <br> |
|  size\_t | [**tsamps**](#variable-tsamps)  <br> |












































## Detailed Description


Every child is allocated at create() with a placeholder seed (phase 0, no Doppler) and restarted in place by every seed, hand-over and reset(): a fixed shape, independent of `state`. Only a new grid (configure\_chain\_raw()) replaces the live chain's. Treat all fields as internal (use the getters). 


    
## Public Attributes Documentation




### variable acq 

```C++
dp_correlator_state_t* dp_async_dsss_receiver_state_t::acq;
```



The embedded search. 


        

<hr>



### variable align\_pending 

```C++
bool dp_async_dsss_receiver_state_t::align_pending;
```



Running: the searcher was reset and discards search samples to the next multiple of `coherent_bins * code_bins` before its next dwell starts. 
 


        

<hr>



### variable bn\_carrier 

```C++
double dp_async_dsss_receiver_state_t::bn_carrier;
```



Config: the pre-despread carrier loop's bandwidth, [**dp\_async\_dsss\_receiver\_carrier\_bn()**](async__dsss__receiver__core_8h.md#function-dp_async_dsss_receiver_carrier_bn) at cn0\_dbhz, set by create() and restored by it (not in the blob: cn0\_dbhz has no mutator). 


        

<hr>



### variable both\_down\_samples 

```C++
uint64_t dp_async_dsss_receiver_state_t::both_down_samples;
```



Running: consecutive samples fed while tracking with BOTH lock flags down  the release clock; lost keeps it counting. With reacquire it counts the symbol lock flag alone. 
 


        

<hr>



### variable ca 

```C++
dp_carrier_acq_state_t* dp_async_dsss_receiver_state_t::ca;
```



Owned CarrierAcquisition instance; NULL with fine\_on. 
 


        

<hr>



### variable call\_in0 

```C++
uint64_t dp_async_dsss_receiver_state_t::call_in0;
```



The steps() call's first sample, absolute: the record's stamp, by the convention every once-a-call probe here keeps. 
 


        

<hr>



### variable car 

```C++
dp_carrier_nda_state_t dp_async_dsss_receiver_state_t::car;
```



Track stage: pre-despread carrier loop, by value. 
 


        

<hr>



### variable car\_blk 

```C++
uint32_t dp_async_dsss_receiver_state_t::car_blk;
```



Config: the carrier block lock's length, updates, det\_ratio\_lock\_len() at car\_gamma and the loop's jitter (0: no block reaches Pd, the EMA decides). Set and restored by create(). 


        

<hr>



### variable car\_carry\_buf 

```C++
float _Complex* dp_async_dsss_receiver_state_t::car_carry_buf;
```



Owned carry of input not yet a whole period, tsamps capacity. 


        

<hr>



### variable car\_carry\_len 

```C++
size_t dp_async_dsss_receiver_state_t::car_carry_len;
```



Running: live samples in the carry, 0..tsamps-1. 
 


        

<hr>



### variable car\_down 

```C++
uint32_t dp_async_dsss_receiver_state_t::car_down;
```



Config: its blocks in a row to drop. 
 


        

<hr>



### variable car\_gamma 

```C++
double dp_async_dsss_receiver_state_t::car_gamma;
```



Config: the carrier loop's update SNR at cn0\_dbhz, linear (C/N0 over a code period): the unit denominator's clamp and the block lock's sizing read it. Set and restored by create(). 


        

<hr>



### variable car\_order 

```C++
int dp_async_dsss_receiver_state_t::car_order;
```



Config: the carrier loop's order: 3 where doppler\_rate is above 0 and the fine hand-over is on, 2 otherwise and in a pool. Set by create(); a blob of the other order is refused. 


        

<hr>



### variable car\_up 

```C++
uint32_t dp_async_dsss_receiver_state_t::car_up;
```



Config: its blocks in a row to declare. 
 


        

<hr>



### variable car\_wiped\_buf 

```C++
float _Complex* dp_async_dsss_receiver_state_t::car_wiped_buf;
```



Owned scratch: one carrier-wiped period, tsamps samples. 
 


        

<hr>



### variable carrier\_freq\_hz 

```C++
double dp_async_dsss_receiver_state_t::carrier_freq_hz;
```



nominal RF carrier, Hz; &gt; 0 enables the carrier-&gt;code rate aiding, 0 = off (config, not running state  restored by create). 


        

<hr>



### variable chip\_rate 

```C++
double dp_async_dsss_receiver_state_t::chip_rate;
```



Chip rate, Hz (config). 
 


        

<hr>



### variable cn0\_dbhz 

```C++
double dp_async_dsss_receiver_state_t::cn0_dbhz;
```



Design C/N0  feeds both Acquisition's own sizing and (derated) CarrierAcquisition's design\_snr on every refine-chain (re)build. 


        

<hr>



### variable cn0\_dbhz\_est 

```C++
double dp_async_dsss_receiver_state_t::cn0_dbhz_est;
```



The seed's C/N0 estimate (its own hit's, or an outside seed's); nothing refreshes it. 
 


        

<hr>



### variable cn0\_seen 

```C++
uint64_t dp_async_dsss_receiver_state_t::cn0_seen;
```



The decisions reported. 
 


        

<hr>



### variable code 

```C++
uint8_t* dp_async_dsss_receiver_state_t::code;
```



Owned copy of the spreading code, 0/1 chips. 


        

<hr>



### variable code\_len 

```C++
size_t dp_async_dsss_receiver_state_t::code_len;
```



Chips in `code`. 
 


        

<hr>



### variable code\_lock\_alpha 

```C++
double dp_async_dsss_receiver_state_t::code_lock_alpha;
```



Its noise reference's EMA. 
 


        

<hr>



### variable code\_n\_looks 

```C++
size_t dp_async_dsss_receiver_state_t::code_n_looks;
```



Its looks a decision. 
 


        

<hr>



### variable code\_only\_s 

```C++
double dp_async_dsss_receiver_state_t::code_only_s;
```



Config: the code-only window, seconds (create()'s; restored by create). 
 


        

<hr>



### variable code\_rule 

```C++
dp_lockdet_rule_t dp_async_dsss_receiver_state_t::code_rule;
```



Its levels and counts. 
 


        

<hr>



### variable consumed 

```C++
size_t dp_async_dsss_receiver_state_t::consumed;
```



Inputs the last steps() took: its x\_len, or 0 when it held its input back. Per-call, not in the blob. 


        

<hr>



### variable differential 

```C++
int dp_async_dsss_receiver_state_t::differential;
```



MpskReceiver's differential demap flag (config). 
 


        

<hr>



### variable dll 

```C++
dp_dll_state_t* dp_async_dsss_receiver_state_t::dll;
```



Owned live tracking Dll. 
 


        

<hr>



### variable doppler\_hz\_est 

```C++
double dp_async_dsss_receiver_state_t::doppler_hz_est;
```



The seed's Doppler while refining; the refine's value once tracking. A refused hand-over zeroes both, as reset() does. 
 


        

<hr>



### variable doppler\_rate 

```C++
double dp_async_dsss_receiver_state_t::doppler_rate;
```



Config: the searcher's rate bound, Hz/s. 


        

<hr>



### variable ep\_free 

```C++
int dp_async_dsss_receiver_state_t::ep_free;
```



1: no despreader runs and the count is on the nominal period; 2: one has started and closed nothing yet; 0: on its closes. 
 


        

<hr>



### variable ep\_last 

```C++
int64_t dp_async_dsss_receiver_state_t::ep_last;
```



The last number reported, placed or not. 
 


        

<hr>



### variable ep\_n 

```C++
int64_t dp_async_dsss_receiver_state_t::ep_n;
```



The last placed epoch's number. 
 


        

<hr>



### variable ep\_t 

```C++
double dp_async_dsss_receiver_state_t::ep_t;
```



Where that placed epoch closed, an input-sample time. 
 


        

<hr>



### variable excl 

```C++
double dp_async_dsss_receiver_state_t::excl[DP_ASYNC_DSSS_RX_MAX_EXCLUSIONS];
```



those phases, chips, in [0, code\_len), the status() convention. 
 


        

<hr>



### variable excl\_at 

```C++
uint64_t dp_async_dsss_receiver_state_t::excl_at;
```



samples\_in when they were set: the sample they name, which a dwell decided later carries them from. 
 


        

<hr>



### variable fade\_hold\_s 

```C++
double dp_async_dsss_receiver_state_t::fade_hold_s;
```



Config: both flags down for longer than this is "gone"; 0 = never. 
 


        

<hr>



### variable fade\_hold\_samples 

```C++
uint64_t dp_async_dsss_receiver_state_t::fade_hold_samples;
```



fade\_hold\_s at the input rate. 


        

<hr>



### variable fine 

```C++
dp_async_dsss_receiver_fine_t dp_async_dsss_receiver_state_t::fine;
```



the design at create. 
 


        

<hr>



### variable fine\_buf 

```C++
float _Complex* dp_async_dsss_receiver_state_t::fine_buf;
```



Owned: the squared sums. 
 


        

<hr>



### variable fine\_cap 

```C++
size_t dp_async_dsss_receiver_state_t::fine_cap;
```



sums the dwell can produce. 
 


        

<hr>



### variable fine\_hz 

```C++
double dp_async_dsss_receiver_state_t::fine_hz;
```



the last fine estimate, Hz (NAN: none). 
 


        

<hr>



### variable fine\_n 

```C++
size_t dp_async_dsss_receiver_state_t::fine_n;
```



sums so far this refine. 
 


        

<hr>



### variable fine\_on 

```C++
int dp_async_dsss_receiver_state_t::fine_on;
```



0 where the design refuses. 
 


        

<hr>



### variable fine\_ppe 

```C++
dp_ppe_state_t* dp_async_dsss_receiver_state_t::fine_ppe;
```



Owned, sized fine\_cap. 
 


        

<hr>



### variable fine\_snr\_db 

```C++
double dp_async_dsss_receiver_state_t::fine_snr_db;
```



its snr\_db. 
 


        

<hr>



### variable frames 

```C++
struct dp__adr_frames* dp_async_dsss_receiver_state_t::frames;
```



Owned: the frame reader and its newest symbol's place; NULL: none. 


        

<hr>



### variable had\_lock 

```C++
int dp_async_dsss_receiver_state_t::had_lock;
```



Running: both lock flags have been up since the hand-over. After that both down holds both loops (dp\_dll\_set\_coast, dp\_carrier\_nda\_set\_coast) so a departed emitter's receiver cannot free-run onto a neighbour's code (#1271). 
 


        

<hr>



### variable ho\_src 

```C++
int dp_async_dsss_receiver_state_t::ho_src;
```



DP\_ASYNC\_DSSS\_RX\_HO\_\*: which estimate the live chain was built from, NONE again at every seed. In the blob, so a resumed receiver reports the hand-over it made. 
 


        

<hr>



### variable hold\_buf 

```C++
float _Complex* dp_async_dsss_receiver_state_t::hold_buf;
```



Owned: hold\_cap held symbols. 
 


        

<hr>



### variable hold\_cap 

```C++
size_t dp_async_dsss_receiver_state_t::hold_cap;
```



Config: the most one call of a code period's samples can produce, [**dp\_async\_dsss\_receiver\_steps\_max\_out()**](async__dsss__receiver__core_8h.md#function-dp_async_dsss_receiver_steps_max_out) at x\_len tsamps with nothing held, derived at create. 


        

<hr>



### variable hold\_len 

```C++
size_t dp_async_dsss_receiver_state_t::hold_len;
```



Running: symbols held, &lt;= hold\_cap. 
 


        

<hr>



### variable m 

```C++
int dp_async_dsss_receiver_state_t::m;
```



PSK order, 2 (config). 
 


        

<hr>



### variable n 

```C++
int dp_async_dsss_receiver_state_t::n;
```



MpskReceiver's terminal outputs per symbol (`m_out`: even, 2..8). 
 


        

<hr>



### variable n\_excl 

```C++
size_t dp_async_dsss_receiver_state_t::n_excl;
```



set\_exclusions(): code phases held. 
 


        

<hr>



### variable n\_picks 

```C++
size_t dp_async_dsss_receiver_state_t::n_picks;
```



Picks waiting for take\_picks(). 
 


        

<hr>



### variable pd 

```C++
double dp_async_dsss_receiver_state_t::pd;
```



Also CarrierAcquisition's own pd. 
 


        

<hr>



### variable pfa 

```C++
double dp_async_dsss_receiver_state_t::pfa;
```



Also CarrierAcquisition's own pfa. 
 


        

<hr>



### variable pick\_at 

```C++
uint64_t dp_async_dsss_receiver_state_t::pick_at[DP_ASYNC_DSSS_RX_MAX_PEAKS];
```



its phase's sample, samples\_in at the end of that call: take\_picks() carries the phase from there. 


        

<hr>



### variable pick\_cn0 

```C++
double dp_async_dsss_receiver_state_t::pick_cn0[DP_ASYNC_DSSS_RX_MAX_PEAKS];
```



its C/N0, dB-Hz. 


        

<hr>



### variable pick\_doppler 

```C++
double dp_async_dsss_receiver_state_t::pick_doppler[DP_ASYNC_DSSS_RX_MAX_PEAKS];
```



its Doppler, Hz. 


        

<hr>



### variable pick\_phase 

```C++
double dp_async_dsss_receiver_state_t::pick_phase[DP_ASYNC_DSSS_RX_MAX_PEAKS];
```



each pick's code phase, chips, at the sample after the call that found it  seed()'s convention for a receiver fed the same samples. 
 


        

<hr>



### variable pick\_want 

```C++
size_t dp_async_dsss_receiver_state_t::pick_want;
```



set\_search\_only(): picks a dwell reports instead of seeding itself; 0 = a normal receiver. 
 


        

<hr>



### variable pooled 

```C++
bool dp_async_dsss_receiver_state_t::pooled;
```



set\_pooled(): not holding means idle, not searching (§6 of the design page). 
 


        

<hr>



### variable rank 

```C++
size_t dp_async_dsss_receiver_state_t::rank;
```



set\_rank(): which surviving peak of a dwell the search takes, 0 = the strongest. 
 


        

<hr>



### variable rc 

```C++
dp_RateConverter_state_t* dp_async_dsss_receiver_state_t::rc;
```



Owned resampler to the demodulator's sps\*symbol\_rate. 
 


        

<hr>



### variable reacquire 

```C++
bool dp_async_dsss_receiver_state_t::reacquire;
```



Config: release on symbol lock alone and reset to searching, never lost (see [**dp\_async\_dsss\_receiver\_create()**](async__dsss__receiver__core_8h.md#function-dp_async_dsss_receiver_create)). 


        

<hr>



### variable ref\_buf 

```C++
float _Complex* dp_async_dsss_receiver_state_t::ref_buf;
```



Owned ring of ref\_span raw outputs. 
 


        

<hr>



### variable ref\_head 

```C++
size_t dp_async_dsss_receiver_state_t::ref_head;
```



Running: next write. 
 


        

<hr>



### variable ref\_k 

```C++
size_t dp_async_dsss_receiver_state_t::ref_k;
```



Config: transition threshold at ref\_span. 
 


        

<hr>



### variable ref\_known 

```C++
int dp_async_dsss_receiver_state_t::ref_known;
```



Running: 1 when a window has been found since the symbol flag last rose. 
 


        

<hr>



### variable ref\_len 

```C++
size_t dp_async_dsss_receiver_state_t::ref_len;
```



Running: ring entries filled. 
 


        

<hr>



### variable ref\_pol 

```C++
int dp_async_dsss_receiver_state_t::ref_pol;
```



Running: +1, or -1 when the window summed negative (the flip applied). 
 


        

<hr>



### variable ref\_span 

```C++
size_t dp_async_dsss_receiver_state_t::ref_span;
```



Config: min(window\_len, REF\_SPAN), the decisions scanned. 
 


        

<hr>



### variable ref\_trans 

```C++
size_t dp_async_dsss_receiver_state_t::ref_trans;
```



Running: adjacent decision pairs that differ among the live entries. Derived from the ring on set\_state(). 
 


        

<hr>



### variable ref\_win 

```C++
size_t dp_async_dsss_receiver_state_t::ref_win;
```



Config: window\_len, 0 = off (a reject key in the blob). 
 


        

<hr>



### variable refine 

```C++
bool dp_async_dsss_receiver_state_t::refine;
```



Config: a seed refines its Doppler before tracking; false hands the seed straight to tracking (see [**dp\_async\_dsss\_receiver\_create()**](async__dsss__receiver__core_8h.md#function-dp_async_dsss_receiver_create)). 


        

<hr>



### variable refine\_at 

```C++
int64_t* dp_async_dsss_receiver_state_t::refine_at;
```



Owned: track\_at's, for the refine's Dll. 
 


        

<hr>



### variable refine\_design\_margin\_db 

```C++
double dp_async_dsss_receiver_state_t::refine_design_margin_db;
```



Derating of cn0\_dbhz into CarrierAcquisition's design\_snr, dB. 
 


        

<hr>



### variable refine\_det\_blocks 

```C++
size_t dp_async_dsss_receiver_state_t::refine_det_blocks;
```



Config: the dwell CarrierAcquisition's detection sizing asks for, blocks, before the floor and the cap. Set by create(); 0 with fine\_on, which has no such sizing. 
 


        

<hr>



### variable refine\_dll 

```C++
dp_dll_state_t* dp_async_dsss_receiver_state_t::refine_dll;
```



Owned refine-stage collection Dll. 
 


        

<hr>



### variable refine\_dll\_out\_buf 

```C++
float _Complex* dp_async_dsss_receiver_state_t::refine_dll_out_buf;
```



Owned scratch: refine\_dll's partials. 
 


        

<hr>



### variable refine\_dll\_out\_cap 

```C++
size_t dp_async_dsss_receiver_state_t::refine_dll_out_cap;
```



Capacity of refine\_dll\_out\_buf, samples. 


        

<hr>



### variable refine\_dwell\_periods 

```C++
uint64_t dp_async_dsss_receiver_state_t::refine_dwell_periods;
```



With fine\_on, the refine's dwell in whole code periods: it decides at refine\_periods equal to this. Set by each seed, from the fine design's blocks and the floor then in effect; 0 with fine\_on false. In the state blob (v28). 


        

<hr>



### variable refine\_hist 

```C++
float _Complex* dp_async_dsss_receiver_state_t::refine_hist;
```



Owned ring, refine\_hist\_cap. 


        

<hr>



### variable refine\_hist\_cap 

```C++
size_t dp_async_dsss_receiver_state_t::refine_hist_cap;
```



Config: derived at create. 
 


        

<hr>



### variable refine\_hist\_head 

```C++
size_t dp_async_dsss_receiver_state_t::refine_hist_head;
```



Running: the next write. 
 


        

<hr>



### variable refine\_hist\_len 

```C++
size_t dp_async_dsss_receiver_state_t::refine_hist_len;
```



Running: samples held. 
 


        

<hr>



### variable refine\_lo 

```C++
dp_lo_state_t dp_async_dsss_receiver_state_t::refine_lo;
```



The refine's LO, set to the hit's Doppler: no loop steers it. 
 


        

<hr>



### variable refine\_max\_error\_db 

```C++
double dp_async_dsss_receiver_state_t::refine_max_error_db;
```



Max async-lookback correlation loss sizing refine\_segments, dB. 
 


        

<hr>



### variable refine\_max\_n\_blocks 

```C++
size_t dp_async_dsss_receiver_state_t::refine_max_n_blocks;
```



Cap on the refine dwell, blocks. 
 


        

<hr>



### variable refine\_min\_blocks 

```C++
size_t dp_async_dsss_receiver_state_t::refine_min_blocks;
```



Floor on the refine's dwell, in blocks (default 7). The refine's detection sizing needs fewer blocks the higher the C/N0, but the estimate the carrier chain must pull in from does not sharpen with it (#1265). Set with set\_refine\_min\_blocks(), which carries the measurement. 


        

<hr>



### variable refine\_n\_fft 

```C++
size_t dp_async_dsss_receiver_state_t::refine_n_fft;
```



CarrierAcquisition's block size. 
 


        

<hr>



### variable refine\_periods 

```C++
uint64_t dp_async_dsss_receiver_state_t::refine_periods;
```



Code periods the refine stage has processed since the seed. It stops at the period the refine decides in, so it is the same whatever the block size (#2395). With fine\_on it is the refine's clock. In the state blob (v28). 


        

<hr>



### variable refine\_place 

```C++
uint64_t* dp_async_dsss_receiver_state_t::refine_place;
```



Owned scratch: the input sample each of refine\_rc\_out\_buf's is on. 
 


        

<hr>



### variable refine\_rc 

```C++
dp_RateConverter_state_t* dp_async_dsss_receiver_state_t::refine_rc;
```



Owned resampler to CarrierAcquisition's rate; NULL with fine\_on. 


        

<hr>



### variable refine\_rc\_out\_buf 

```C++
float _Complex* dp_async_dsss_receiver_state_t::refine_rc_out_buf;
```



Owned scratch: refine\_rc's resampled output. 
 


        

<hr>



### variable refine\_rc\_out\_cap 

```C++
size_t dp_async_dsss_receiver_state_t::refine_rc_out_cap;
```



Capacity of refine\_rc\_out\_buf, samples. 


        

<hr>



### variable refine\_samples\_fed 

```C++
uint64_t dp_async_dsss_receiver_state_t::refine_samples_fed;
```



Raw samples fed into the refine pipeline since it was last (re)built. At the hand-over, fed minus the live chain's start is the tail that goes straight on to it: this call's, and the ring's newest samples when the start is behind it. The clock dilation is taken over the live chain's start, the estimate from the refine's blocks, not over this. 


        

<hr>



### variable refine\_samples\_per\_symbol 

```C++
size_t dp_async_dsss_receiver_state_t::refine_samples_per_symbol;
```



CarrierAcquisition's rate, in samples per symbol. 
 


        

<hr>



### variable refine\_segments 

```C++
size_t dp_async_dsss_receiver_state_t::refine_segments;
```



[**dp\_dll\_lookback\_segments()**](dll__core_8h.md#function-dp_dll_lookback_segments) result, computed once at create: config for refine\_dll's layout, needed again by set\_state's check. 


        

<hr>



### variable refine\_sequential 

```C++
bool dp_async_dsss_receiver_state_t::refine_sequential;
```



CarrierAcquisition's sequential mode. 
 


        

<hr>



### variable refine\_zero\_pad 

```C++
size_t dp_async_dsss_receiver_state_t::refine_zero_pad;
```



CarrierAcquisition's zero pad. 
 


        

<hr>



### variable refused\_hits 

```C++
uint64_t dp_async_dsss_receiver_state_t::refused_hits;
```



Hits refused as seeds, and seeds the refine declined, since create or reset. In the blob with state\_samples, so a resumed receiver's status matches an unbroken run's. 
 


        

<hr>



### variable rx 

```C++
dp_mpsk_receiver_state_t* dp_async_dsss_receiver_state_t::rx;
```



Owned post-despread demodulator (its carrier loop is off). 
 


        

<hr>



### variable sample\_rate 

```C++
double dp_async_dsss_receiver_state_t::sample_rate;
```



Config: the input rate, Hz. 
 


        

<hr>



### variable samples\_in 

```C++
uint64_t dp_async_dsss_receiver_state_t::samples_in;
```



Running: input samples fed since create. Never reset: every receiver in a pool is fed every sample from create, so this IS the shared sample count the searchers' dwells align to. 
 


        

<hr>



### variable seed\_chip\_phase 

```C++
double dp_async_dsss_receiver_state_t::seed_chip_phase;
```



The seed's chip phase; the live chain starts from it advanced by the clock dilation over the refine, not from wherever the refine-stage Dll drifted. 
 


        

<hr>



### variable seed\_doppler\_hz\_est 

```C++
double dp_async_dsss_receiver_state_t::seed_doppler_hz_est;
```



Original (unrefined) handoff Doppler estimate. 
 


        

<hr>



### variable segments 

```C++
size_t dp_async_dsss_receiver_state_t::segments;
```



The live-tracking Dll's partial correlations per code period (refine\_segments is the refine collector's). 


        

<hr>



### variable spc 

```C++
double dp_async_dsss_receiver_state_t::spc;
```



Samples per chip, sample\_rate / chip\_rate: at least one, not necessarily whole (config). 
 


        

<hr>



### variable sps 

```C++
size_t dp_async_dsss_receiver_state_t::sps;
```



MpskReceiver's samples per symbol. 
 


        

<hr>



### variable srch\_buf 

```C++
float _Complex* dp_async_dsss_receiver_state_t::srch_buf;
```



Owned scratch: one call's input, resampled. 
 


        

<hr>



### variable srch\_cap 

```C++
size_t dp_async_dsss_receiver_state_t::srch_cap;
```



Capacity of srch\_buf, samples. 
 


        

<hr>



### variable srch\_hist 

```C++
float _Complex* dp_async_dsss_receiver_state_t::srch_hist;
```



Owned: the last input samples. 
 


        

<hr>



### variable srch\_hist\_cap 

```C++
size_t dp_async_dsss_receiver_state_t::srch_hist_cap;
```



ceil(resampler delay) + 3; 0 at the search rate. 
 


        

<hr>



### variable srch\_hist\_len 

```C++
size_t dp_async_dsss_receiver_state_t::srch_hist_len;
```



Running: live samples held. 
 


        

<hr>



### variable srch\_n 

```C++
uint64_t dp_async_dsss_receiver_state_t::srch_n;
```



Running: search samples produced since srch\_origin. 
 


        

<hr>



### variable srch\_origin 

```C++
uint64_t dp_async_dsss_receiver_state_t::srch_origin;
```



Running: input index (of samples\_in) the resampler last restarted at. 
 


        

<hr>



### variable srch\_place 

```C++
uint64_t* dp_async_dsss_receiver_state_t::srch_place;
```



Owned scratch: the input sample each of the search's is on, for its records; grown while attached. 
 


        

<hr>



### variable srch\_place\_cap 

```C++
size_t dp_async_dsss_receiver_state_t::srch_place_cap;
```



Capacity of srch\_place. 
 


        

<hr>



### variable srch\_ratio 

```C++
double dp_async_dsss_receiver_state_t::srch_ratio;
```



Search rate over input rate, as srch\_rs runs it ([**dp\_resamp\_get\_actual\_rate()**](resamp__core_8h.md#function-dp_resamp_get_actual_rate)). 
 


        

<hr>



### variable srch\_rs 

```C++
dp_resamp_state_t* dp_async_dsss_receiver_state_t::srch_rs;
```



Owned search-path resampler, or NULL at the search rate already. 
 


        

<hr>



### variable srch\_warm 

```C++
size_t dp_async_dsss_receiver_state_t::srch_warm;
```



Search samples a restarted resampler fills with its filter's start-up: no dwell starts before them. 0 at the search rate. 
 


        

<hr>



### variable state 

```C++
int dp_async_dsss_receiver_state_t::state;
```



One of the DP\_ASYNC\_DSSS\_RX\_SEARCHING .. \_LOST values. 
 


        

<hr>



### variable state\_samples 

```C++
uint64_t dp_async_dsss_receiver_state_t::state_samples;
```



Running: samples fed since the current state was entered. 
 


        

<hr>



### variable steps\_buf 

```C++
float _Complex* dp_async_dsss_receiver_state_t::steps_buf;
```



Owned scratch one call's symbols are produced into, grown on demand to the call's bound plus one. 


        

<hr>



### variable steps\_cap 

```C++
size_t dp_async_dsss_receiver_state_t::steps_cap;
```



Capacity of steps\_buf, symbols. 
 


        

<hr>



### variable strobes 

```C++
struct dp__adr_strobes* dp_async_dsss_receiver_state_t::strobes;
```



Owned: where each symbol sits on the input clock ([**async\_dsss\_receiver\_private.h**](async__dsss__receiver__private_8h.md)). 


        

<hr>



### variable sym\_blk 

```C++
uint32_t dp_async_dsss_receiver_state_t::sym_blk;
```



Config: symbols a block. 
 


        

<hr>



### variable sym\_down 

```C++
uint32_t dp_async_dsss_receiver_state_t::sym_down;
```



Config: blocks in a row to drop. 
 


        

<hr>



### variable sym\_up 

```C++
uint32_t dp_async_dsss_receiver_state_t::sym_up;
```



Config: blocks in a row to declare. 
 


        

<hr>



### variable symbol\_rate 

```C++
double dp_async_dsss_receiver_state_t::symbol_rate;
```



Data-symbol rate, Hz (config). 
 


        

<hr>



### variable tlm 

```C++
dp_tlm_t* dp_async_dsss_receiver_state_t::tlm;
```



NULL = detached. 
 


        

<hr>



### variable tlm\_acq\_fill 

```C++
int32_t dp_async_dsss_receiver_state_t::tlm_acq_fill;
```



"&lt;prefix&gt;.acq.fill" id. 
 


        

<hr>



### variable tlm\_call 

```C++
dp_tlm_event_t dp_async_dsss_receiver_state_t::tlm_call;
```



A call: what counts the input. 
 


        

<hr>



### variable tlm\_cn0 

```C++
int32_t dp_async_dsss_receiver_state_t::tlm_cn0;
```



"&lt;prefix&gt;.cn0" id, -1 detached. 
 


        

<hr>



### variable tlm\_coast 

```C++
int32_t dp_async_dsss_receiver_state_t::tlm_coast;
```



"&lt;prefix&gt;.coast" id, -1 detached. 
 


        

<hr>



### variable tlm\_decided 

```C++
dp_tlm_event_t dp_async_dsss_receiver_state_t::tlm_decided;
```



The code lock has decided. 
 


        

<hr>



### variable tlm\_decim 

```C++
uint32_t dp_async_dsss_receiver_state_t::tlm_decim;
```



The attach's decimation. 
 


        

<hr>



### variable tlm\_desp 

```C++
dp_tlm_event_t dp_async_dsss_receiver_state_t::tlm_desp;
```



A sum of the period's despread signal. 


        

<hr>



### variable tlm\_desp\_i 

```C++
int32_t dp_async_dsss_receiver_state_t::tlm_desp_i;
```



"&lt;prefix&gt;.despread.i" id, -1 detached. 
 


        

<hr>



### variable tlm\_desp\_q 

```C++
int32_t dp_async_dsss_receiver_state_t::tlm_desp_q;
```



"&lt;prefix&gt;.despread.q" id, -1 detached. 
 


        

<hr>



### variable tlm\_due 

```C++
uint64_t dp_async_dsss_receiver_state_t::tlm_due;
```



The next period's first sample. 
 


        

<hr>



### variable tlm\_epoch 

```C++
dp_tlm_event_t dp_async_dsss_receiver_state_t::tlm_epoch;
```



An epoch closes. 
 


        

<hr>



### variable tlm\_epoch\_n 

```C++
int32_t dp_async_dsss_receiver_state_t::tlm_epoch_n;
```



"&lt;prefix&gt;.epoch.n" id, -1 detached. 
 


        

<hr>



### variable tlm\_estimate 

```C++
dp_tlm_event_t dp_async_dsss_receiver_state_t::tlm_estimate;
```



It has made its estimate. 
 


        

<hr>



### variable tlm\_fine\_fill 

```C++
int32_t dp_async_dsss_receiver_state_t::tlm_fine_fill;
```



"&lt;prefix&gt;.ref\_fine.fill" id. 
 


        

<hr>



### variable tlm\_fine\_hz 

```C++
int32_t dp_async_dsss_receiver_state_t::tlm_fine_hz;
```



"&lt;prefix&gt;.ref\_fine.hz" id. 
 


        

<hr>



### variable tlm\_fine\_i 

```C++
int32_t dp_async_dsss_receiver_state_t::tlm_fine_i;
```



"&lt;prefix&gt;.ref\_fine.i" id. 
 


        

<hr>



### variable tlm\_fine\_n 

```C++
int32_t dp_async_dsss_receiver_state_t::tlm_fine_n;
```



"&lt;prefix&gt;.ref\_fine.n" id. 
 


        

<hr>



### variable tlm\_fine\_q 

```C++
int32_t dp_async_dsss_receiver_state_t::tlm_fine_q;
```



"&lt;prefix&gt;.ref\_fine.q" id. 
 


        

<hr>



### variable tlm\_fine\_snr 

```C++
int32_t dp_async_dsss_receiver_state_t::tlm_fine_snr;
```



"&lt;prefix&gt;.ref\_fine.snr\_db" id. 
 


        

<hr>



### variable tlm\_fine\_thr 

```C++
int32_t dp_async_dsss_receiver_state_t::tlm_fine_thr;
```



"&lt;prefix&gt;.ref\_fine.thr\_db" id. 
 


        

<hr>



### variable tlm\_had\_lock 

```C++
int32_t dp_async_dsss_receiver_state_t::tlm_had_lock;
```



"&lt;prefix&gt;.had\_lock" id, -1 detached. 
 


        

<hr>



### variable tlm\_handover 

```C++
int32_t dp_async_dsss_receiver_state_t::tlm_handover;
```



"&lt;prefix&gt;.handover\_hz" id, -1 detached. 


        

<hr>



### variable tlm\_ho\_src 

```C++
int32_t dp_async_dsss_receiver_state_t::tlm_ho_src;
```



"&lt;prefix&gt;.ho\_src" id, -1 detached. 
 


        

<hr>



### variable tlm\_hold 

```C++
int32_t dp_async_dsss_receiver_state_t::tlm_hold;
```



"&lt;prefix&gt;.hold" id, -1 detached. 
 


        

<hr>



### variable tlm\_off 

```C++
int64_t dp_async_dsss_receiver_state_t::tlm_off;
```



The context's index less the receiver's own count of input samples, for this call. 
 


        

<hr>



### variable tlm\_period 

```C++
dp_tlm_event_t dp_async_dsss_receiver_state_t::tlm_period;
```



A tracked period begins. 
 


        

<hr>



### variable tlm\_phase\_car 

```C++
int32_t dp_async_dsss_receiver_state_t::tlm_phase_car;
```



"&lt;prefix&gt;.phase.car" id, -1 detached. 
 


        

<hr>



### variable tlm\_phase\_code 

```C++
int32_t dp_async_dsss_receiver_state_t::tlm_phase_code;
```



"&lt;prefix&gt;.phase.code" id, -1 detached. 


        

<hr>



### variable tlm\_pol\_known 

```C++
int32_t dp_async_dsss_receiver_state_t::tlm_pol_known;
```



"&lt;prefix&gt;.polarity\_known" id, -1 detached. 


        

<hr>



### variable tlm\_prefix 

```C++
char dp_async_dsss_receiver_state_t::tlm_prefix[DP_TLM_NAME_MAX];
```



The attach's prefix. 
 


        

<hr>



### variable tlm\_refused 

```C++
int32_t dp_async_dsss_receiver_state_t::tlm_refused;
```



"&lt;prefix&gt;.refused" id, -1 detached. 
 


        

<hr>



### variable tlm\_release 

```C++
int32_t dp_async_dsss_receiver_state_t::tlm_release;
```



"&lt;prefix&gt;.release" id, -1 detached. 
 


        

<hr>



### variable tlm\_state 

```C++
int32_t dp_async_dsss_receiver_state_t::tlm_state;
```



"&lt;prefix&gt;.state" id, -1 detached. 
 


        

<hr>



### variable tlm\_state\_was 

```C++
int dp_async_dsss_receiver_state_t::tlm_state_was;
```



The state last reported. 
 


        

<hr>



### variable tlm\_status 

```C++
dp_tlm_event_t dp_async_dsss_receiver_state_t::tlm_status;
```



A nominal code period begins, or the state changes. 
 


        

<hr>



### variable tlm\_sum 

```C++
dp_tlm_event_t dp_async_dsss_receiver_state_t::tlm_sum;
```



The refine has one more sum. 
 


        

<hr>



### variable tlm\_sym\_den 

```C++
int32_t dp_async_dsss_receiver_state_t::tlm_sym_den;
```



"&lt;prefix&gt;.sym.den" id, -1 detached. 
 


        

<hr>



### variable tlm\_sym\_lock 

```C++
int32_t dp_async_dsss_receiver_state_t::tlm_sym_lock;
```



"&lt;prefix&gt;.sym.lock" id, -1 detached. 
 


        

<hr>



### variable tlm\_sym\_locked 

```C++
int32_t dp_async_dsss_receiver_state_t::tlm_sym_locked;
```



"&lt;prefix&gt;.sym.locked" id, -1 detached. 


        

<hr>



### variable tlm\_sym\_num 

```C++
int32_t dp_async_dsss_receiver_state_t::tlm_sym_num;
```



"&lt;prefix&gt;.sym.num" id, -1 detached. 
 


        

<hr>



### variable track\_at 

```C++
int64_t* dp_async_dsss_receiver_state_t::track_at;
```



Owned: the input sample each of the live Dll's outputs closed on, from the period's first; track\_dll\_out\_cap of them. 
 


        

<hr>



### variable track\_dll\_out\_buf 

```C++
float _Complex* dp_async_dsss_receiver_state_t::track_dll_out_buf;
```



Owned scratch: the live Dll's partials for one period. 
 


        

<hr>



### variable track\_dll\_out\_cap 

```C++
size_t dp_async_dsss_receiver_state_t::track_dll_out_cap;
```



Capacity of track\_dll\_out\_buf, samples. 


        

<hr>



### variable track\_place 

```C++
uint64_t* dp_async_dsss_receiver_state_t::track_place;
```



Owned: the context's index of the partial that brought each of rc's outputs; track\_rc\_out\_cap of them. 
 


        

<hr>



### variable track\_rc\_out\_buf 

```C++
float _Complex* dp_async_dsss_receiver_state_t::track_rc_out_buf;
```



Owned scratch: rc's output for one period. 
 


        

<hr>



### variable track\_rc\_out\_cap 

```C++
size_t dp_async_dsss_receiver_state_t::track_rc_out_cap;
```



Capacity of track\_rc\_out\_buf, samples. 
 


        

<hr>



### variable tsamps 

```C++
size_t dp_async_dsss_receiver_state_t::tsamps;
```



code\_len\*spc  one code period, samples. 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/async_dsss_receiver/async_dsss_receiver_core.h`

