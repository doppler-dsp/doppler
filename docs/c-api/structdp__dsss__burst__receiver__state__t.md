

# Struct dp\_dsss\_burst\_receiver\_state\_t



[**ClassList**](annotated.md) **>** [**dp\_dsss\_burst\_receiver\_state\_t**](structdp__dsss__burst__receiver__state__t.md)



_DsssBurstReceiver state._ [More...](#detailed-description)

* `#include <dsss_burst_receiver_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  uint8\_t \* | [**acq\_code**](#variable-acq_code)  <br> |
|  size\_t | [**acq\_code\_len**](#variable-acq_code_len)  <br> |
|  size\_t | [**burst\_len**](#variable-burst_len)  <br> |
|  [**dp\_burst\_capture\_state\_t**](structdp__burst__capture__state__t.md) \* | [**cap**](#variable-cap)  <br> |
|  double | [**chip\_rate**](#variable-chip_rate)  <br> |
|  double | [**cn0\_dbhz\_est**](#variable-cn0_dbhz_est)  <br> |
|  size\_t | [**code\_period**](#variable-code_period)  <br> |
|  uint8\_t \* | [**data\_code**](#variable-data_code)  <br> |
|  size\_t | [**data\_code\_len**](#variable-data_code_len)  <br> |
|  [**dp\_burst\_demod\_state\_t**](structdp__burst__demod__state__t.md) \* | [**demod**](#variable-demod)  <br> |
|  double | [**demod\_cn0\_dbhz**](#variable-demod_cn0_dbhz)  <br> |
|  double | [**demod\_timing\_chips**](#variable-demod_timing_chips)  <br> |
|  double | [**doppler\_hz\_est**](#variable-doppler_hz_est)  <br> |
|  double | [**doppler\_res\_hz**](#variable-doppler_res_hz)  <br> |
|  double | [**est\_freq\_hz**](#variable-est_freq_hz)  <br> |
|  double | [**est\_rate\_hz**](#variable-est_rate_hz)  <br> |
|  [**dp\_dsss\_br\_event\_t**](structdp__dsss__br__event__t.md) \* | [**ev**](#variable-ev)  <br> |
|  size\_t | [**ev\_cap**](#variable-ev_cap)  <br> |
|  size\_t | [**ev\_len**](#variable-ev_len)  <br> |
|  [**dp\_wfm\_frame\_desc\_t**](structdp__wfm__frame__desc__t.md) \* | [**frame**](#variable-frame)  <br> |
|  size\_t | [**frame\_syms**](#variable-frame_syms)  <br> |
|  int | [**frame\_valid**](#variable-frame_valid)  <br> |
|  float \* | [**llr**](#variable-llr)  <br> |
|  size\_t | [**llr\_cap**](#variable-llr_cap)  <br> |
|  size\_t | [**llr\_len**](#variable-llr_len)  <br> |
|  uint64\_t | [**n\_bursts**](#variable-n_bursts)  <br> |
|  uint64\_t | [**preamble\_start**](#variable-preamble_start)  <br> |
|  size\_t | [**reps**](#variable-reps)  <br> |
|  size\_t | [**shortest\_len**](#variable-shortest_len)  <br> |
|  size\_t | [**spc**](#variable-spc)  <br> |
|  size\_t | [**window\_len**](#variable-window_len)  <br> |












































## Detailed Description


Allocate with [**dp\_dsss\_burst\_receiver\_create\_desc()**](dsss__burst__receiver__core_8h.md#function-dp_dsss_burst_receiver_create_desc). 


    
## Public Attributes Documentation




### variable acq\_code 

```C++
uint8_t* dp_dsss_burst_receiver_state_t::acq_code;
```



Preamble code, owned copy. 
 


        

<hr>



### variable acq\_code\_len 

```C++
size_t dp_dsss_burst_receiver_state_t::acq_code_len;
```



Preamble code length, chips. 
 


        

<hr>



### variable burst\_len 

```C++
size_t dp_dsss_burst_receiver_state_t::burst_len;
```



Preamble + spread frame, in samples, with no Doppler on the chip clock. 
 


        

<hr>



### variable cap 

```C++
dp_burst_capture_state_t* dp_dsss_burst_receiver_state_t::cap;
```



Search, refine, retain, emit. Owns the acquisition engine, the history ring and the claim rule  everything about FINDING a burst. This object owns what to DO with one. 
 


        

<hr>



### variable chip\_rate 

```C++
double dp_dsss_burst_receiver_state_t::chip_rate;
```



Chip rate, Hz. 
 


        

<hr>



### variable cn0\_dbhz\_est 

```C++
double dp_dsss_burst_receiver_state_t::cn0_dbhz_est;
```



C/N0 estimate, dB-Hz (saturating). 
 


        

<hr>



### variable code\_period 

```C++
size_t dp_dsss_burst_receiver_state_t::code_period;
```



One preamble repetition, in SAMPLES. The modulus acq's code\_phase is a residue of, so every epoch ambiguity in this object is stated against it. 
 


        

<hr>



### variable data\_code 

```C++
uint8_t* dp_dsss_burst_receiver_state_t::data_code;
```



Payload spreading code, owned copy. 
 


        

<hr>



### variable data\_code\_len 

```C++
size_t dp_dsss_burst_receiver_state_t::data_code_len;
```



Data code length, chips. 
 


        

<hr>



### variable demod 

```C++
dp_burst_demod_state_t* dp_dsss_burst_receiver_state_t::demod;
```



Demod stage, re-seeded per burst. 
 


        

<hr>



### variable demod\_cn0\_dbhz 

```C++
double dp_dsss_burst_receiver_state_t::demod_cn0_dbhz;
```



Demod's own C/N0, dB-Hz, referred to the CHANNEL and corrected for the sub-chip start error `demod_timing_chips` reports. Named for its STAGE rather than `est_`-prefixed like its siblings, because `cn0_dbhz_est` above is acquisition's and two fields differing only by word order is a reader's trap. The two are not the same measurement: acquisition's is backed out of the hit and saturates, this one is measured on the decoded symbols. Replaces `est_snr_db`, which was never an SNR (doppler#1304). 
 


        

<hr>



### variable demod\_timing\_chips 

```C++
double dp_dsss_burst_receiver_state_t::demod_timing_chips;
```



Burst-start error the demod measured, in chips, signed. Whole samples were removed before despreading; the fraction that remains is taken out of `demod_cn0_dbhz`. 
 


        

<hr>



### variable doppler\_hz\_est 

```C++
double dp_dsss_burst_receiver_state_t::doppler_hz_est;
```



Signed coarse Doppler, Hz. 
 


        

<hr>



### variable doppler\_res\_hz 

```C++
double dp_dsss_burst_receiver_state_t::doppler_res_hz;
```



Width of that estimate. 
 


        

<hr>



### variable est\_freq\_hz 

```C++
double dp_dsss_burst_receiver_state_t::est_freq_hz;
```



Demod's own residual estimate, Hz. 
 


        

<hr>



### variable est\_rate\_hz 

```C++
double dp_dsss_burst_receiver_state_t::est_rate_hz;
```



Demod's own chirp-rate estimate. 
 


        

<hr>



### variable ev 

```C++
dp_dsss_br_event_t* dp_dsss_burst_receiver_state_t::ev;
```



One record per burst returned. 
 


        

<hr>



### variable ev\_cap 

```C++
size_t dp_dsss_burst_receiver_state_t::ev_cap;
```



Allocated records. 
 


        

<hr>



### variable ev\_len 

```C++
size_t dp_dsss_burst_receiver_state_t::ev_len;
```



Records the last push() wrote. 
 


        

<hr>



### variable frame 

```C++
dp_wfm_frame_desc_t* dp_dsss_burst_receiver_state_t::frame;
```



The frame description this receiver was built from, an owned copy whose sequences are NOT kept (the verdict reads only the layout). 


        

<hr>



### variable frame\_syms 

```C++
size_t dp_dsss_burst_receiver_state_t::frame_syms;
```



Symbols the frame occupies, sync word included  the description's layout length, so bits per burst out of push() and the row stride of llrs(). What they MEAN is the frame description's business (doppler#1022). 
 


        

<hr>



### variable frame\_valid 

```C++
int dp_dsss_burst_receiver_state_t::frame_valid;
```



The last window's frame passed its check: [**dp\_wfm\_frame\_check()**](wfm__frame_8h.md#function-dp_wfm_frame_check) is 1, with every stage undone on a copy of the bits. The verdict the capture cannot reach: a window that failed is given back with [**dp\_burst\_capture\_release()**](burst__capture__core_8h.md#function-dp_burst_capture_release), so a decoy cannot own the span of a real burst behind it (doppler#1181, doppler#1004). A frame with no check is never valid: its bits are still returned, and every window is released (doppler#1769; decisions D3 and D4 of docs/design/rx-frame-description.md). 
 


        

<hr>



### variable llr 

```C++
float* dp_dsss_burst_receiver_state_t::llr;
```



The soft bits of every burst the last push returned, concatenated: burst i starts at i\*frame\_syms. Scratch, like `ev`  it describes one call and is never serialized. 
 


        

<hr>



### variable llr\_cap 

```C++
size_t dp_dsss_burst_receiver_state_t::llr_cap;
```



Allocated floats. 
 


        

<hr>



### variable llr\_len 

```C++
size_t dp_dsss_burst_receiver_state_t::llr_len;
```



Floats written by the last push. 
 


        

<hr>



### variable n\_bursts 

```C++
uint64_t dp_dsss_burst_receiver_state_t::n_bursts;
```



Bursts DEMODULATED, lifetime. Distinct from the capture's own count, which is windows EMITTED: they differ by any window the demodulator refused, and that difference is the thing worth seeing. 
 


        

<hr>



### variable preamble\_start 

```C++
uint64_t dp_dsss_burst_receiver_state_t::preamble_start;
```



Stream-absolute preamble start. 
 


        

<hr>



### variable reps 

```C++
size_t dp_dsss_burst_receiver_state_t::reps;
```



Preamble code repetitions. 
 


        

<hr>



### variable shortest\_len 

```C++
size_t dp_dsss_burst_receiver_state_t::shortest_len;
```



The shortest burst it can find, samples; what min\_gap is stated against. 
 


        

<hr>



### variable spc 

```C++
size_t dp_dsss_burst_receiver_state_t::spc;
```



Samples per chip. 
 


        

<hr>



### variable window\_len 

```C++
size_t dp_dsss_burst_receiver_state_t::window_len;
```



Samples captured for a burst: the longest one the Doppler search can find. burst\_len when no carrier\_hz says how the clock moves. 
 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/dsss_burst_receiver/dsss_burst_receiver_core.h`

