

# Struct dp\_async\_dsss\_receiver\_status\_t



[**ClassList**](annotated.md) **>** [**dp\_async\_dsss\_receiver\_status\_t**](structdp__async__dsss__receiver__status__t.md)



_One consistent picture of what the receiver is doing, by value._ [More...](#detailed-description)

* `#include <async_dsss_receiver_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  uint64\_t | [**both\_down\_samples**](#variable-both_down_samples)  <br> |
|  double | [**car\_last\_error**](#variable-car_last_error)  <br> |
|  uint64\_t | [**carrier\_lock\_n\_noncoh**](#variable-carrier_lock_n_noncoh)  <br> |
|  int | [**carrier\_locked**](#variable-carrier_locked)  <br> |
|  double | [**chip\_phase**](#variable-chip_phase)  <br> |
|  double | [**cn0\_dbhz\_est**](#variable-cn0_dbhz_est)  <br> |
|  int | [**code\_locked**](#variable-code_locked)  <br> |
|  double | [**code\_rate**](#variable-code_rate)  <br> |
|  int | [**demod\_carrier\_locked**](#variable-demod_carrier_locked)  <br> |
|  double | [**doppler\_hz**](#variable-doppler_hz)  <br> |
|  double | [**lock\_metric**](#variable-lock_metric)  <br> |
|  double | [**lock\_threshold**](#variable-lock_threshold)  <br> |
|  int | [**locked**](#variable-locked)  <br> |
|  double | [**mpsk\_last\_error**](#variable-mpsk_last_error)  <br> |
|  int | [**polarity\_known**](#variable-polarity_known)  <br> |
|  uint64\_t | [**refused\_hits**](#variable-refused_hits)  <br> |
|  int | [**state**](#variable-state)  <br> |
|  uint64\_t | [**state\_samples**](#variable-state_samples)  <br> |
|  int | [**symbol\_locked**](#variable-symbol_locked)  <br> |
|  int | [**sync\_locked**](#variable-sync_locked)  <br> |












































## Detailed Description


The status record of docs/design/async-dsss-receiver.md §11.3: a holder  the controller of docs/design/async-dsss-receiver.md §8  reads it on demand, because the exclusions it hands the other receivers are keyed on this receiver's CURRENT code phase, not on its seed, and gets every field from one call between `steps()` calls, rather than assembling a picture from the one-at-a-time getters. It is a read of live state, not `get_state()`: the bytes triplet resumes the receiver elsewhere, this describes it here. Its `doppler_hz` is the live carrier (the carrier loop's), where get\_doppler\_hz() reports the estimate the chain was built from. No timestamp: the counters are in input samples, and the holder, which owns the sample clock, stamps them (docs/design/async-dsss-receiver.md §11.3). 


    
## Public Attributes Documentation




### variable both\_down\_samples 

```C++
uint64_t dp_async_dsss_receiver_status_t::both_down_samples;
```



Input samples both flags have been down without a break (the release clock); in lost it keeps counting  samples since the flags dropped. With reacquire, the symbol lock flag's clock alone. 
 


        

<hr>



### variable car\_last\_error 

```C++
double dp_async_dsss_receiver_status_t::car_last_error;
```



Pre-despread loop's residual, rad (slope 1). 


        

<hr>



### variable carrier\_lock\_n\_noncoh 

```C++
uint64_t dp_async_dsss_receiver_status_t::carrier_lock_n_noncoh;
```



The carrier lock's non-coherent count, the updates one decision sums ([**dp\_async\_dsss\_receiver\_get\_carrier\_lock\_n\_noncoh()**](async__dsss__receiver__core_8h.md#function-dp_async_dsss_receiver_get_carrier_lock_n_noncoh)): fixed at create. 
 


        

<hr>



### variable carrier\_locked 

```C++
int dp_async_dsss_receiver_status_t::carrier_locked;
```



The pre-despread carrier loop's lock detector (the NDA tracker), [**dp\_carrier\_nda\_get\_locked()**](carrier__nda__core_8h.md#function-dp_carrier_nda_get_locked). 0 in a coast, where it gets no new look. 
 


        

<hr>



### variable chip\_phase 

```C++
double dp_async_dsss_receiver_status_t::chip_phase;
```



Code phase, chips, at the sample after the last one fed: the live Dll's, carried over the partial period the chain holds; while refining, the seed's advanced by the clock dilation since (what the hand-over starts from), so a refining receiver's signal can be excluded too. 
 


        

<hr>



### variable cn0\_dbhz\_est 

```C++
double dp_async_dsss_receiver_status_t::cn0_dbhz_est;
```



C/N0 estimate, dB-Hz (the seed's). 
 


        

<hr>



### variable code\_locked 

```C++
int dp_async_dsss_receiver_status_t::code_locked;
```



Presence flag: the Dll's lock detector. 
 


        

<hr>



### variable code\_rate 

```C++
double dp_async_dsss_receiver_status_t::code_rate;
```



The Dll's code rate, chips per nominal chip (~1.0 at lock), without the carrier aid; a coasting Dll's is its held rate. 
 


        

<hr>



### variable demod\_carrier\_locked 

```C++
int dp_async_dsss_receiver_status_t::demod_carrier_locked;
```



The demodulator's carrier lock detector: the symbol lock by another name, its own carrier loop being off, [**dp\_mpsk\_receiver\_get\_locked()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_get_locked); 0 with no demodulator built. 
 


        

<hr>



### variable doppler\_hz 

```C++
double dp_async_dsss_receiver_status_t::doppler_hz;
```



Where the emitter is NOW: the carrier loop's estimate, Hz (the seed while refining, 0 while searching, frozen where it was when lost). Only as good as `locked`: with the carrier unlocked, the loop free-runs and this wanders. 


        

<hr>



### variable lock\_metric 

```C++
double dp_async_dsss_receiver_status_t::lock_metric;
```



cos(2\*phi) over the symbols, drives `symbol_locked`. 


        

<hr>



### variable lock\_threshold 

```C++
double dp_async_dsss_receiver_status_t::lock_threshold;
```



`symbol_locked` declares strictly above this. 


        

<hr>



### variable locked 

```C++
int dp_async_dsss_receiver_status_t::locked;
```



A guide to how reliable the delivered symbols are. It has latency: those after it rises are deemed reliable, some before it may be as well, and some just before it falls may not be. Tracking, with `code_locked`, `carrier_locked`, `demod_carrier_locked`, `symbol_locked` and `sync_locked` all up. It says so of a signal at or above `cn0_dbhz`; a weaker one can decode with this at 0. With a frame that opens with a gap, take the bits once `polarity_known` is up as well, or take frames(), which needs neither. 
 


        

<hr>



### variable mpsk\_last\_error 

```C++
double dp_async_dsss_receiver_status_t::mpsk_last_error;
```



Post-despread carrier residual, rad. 
 


        

<hr>



### variable polarity\_known 

```C++
int dp_async_dsss_receiver_status_t::polarity_known;
```



The symbols' sign is known, so they are not inverted: [**dp\_async\_dsss\_receiver\_get\_polarity\_known()**](async__dsss__receiver__core_8h.md#function-dp_async_dsss_receiver_get_polarity_known). `locked` does not wait for it. Always 0 with the reference off ([**dp\_async\_dsss\_receiver\_configure\_reference()**](async__dsss__receiver__core_8h.md#function-dp_async_dsss_receiver_configure_reference)). 


        

<hr>



### variable refused\_hits 

```C++
uint64_t dp_async_dsss_receiver_status_t::refused_hits;
```



Hits refused as seeds by the seed domain (a Doppler at or past fs/2), and seeds the refine declined because neither estimator found a signal, since create or reset. The search went on over each one's tail. 
 


        

<hr>



### variable state 

```C++
int dp_async_dsss_receiver_status_t::state;
```



DP\_ASYNC\_DSSS\_RX\_SEARCHING .. \_LOST  where it is. 
 


        

<hr>



### variable state\_samples 

```C++
uint64_t dp_async_dsss_receiver_status_t::state_samples;
```



Input samples since `state` was entered. 
 


        

<hr>



### variable symbol\_locked 

```C++
int dp_async_dsss_receiver_status_t::symbol_locked;
```



The symbol detector alone, on `lock_metric`: what the release and the coast act on, with `code_locked`. 
 


        

<hr>



### variable sync\_locked 

```C++
int dp_async_dsss_receiver_status_t::sync_locked;
```



The demodulator's timing (sync) lock detector, [**dp\_mpsk\_receiver\_get\_sync\_locked()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_get_sync_locked), once the loop's rate has settled too ([**dp\_ratesync\_settle\_rule()**](ratesync__core_8h.md#function-dp_ratesync_settle_rule)). Only a symbol that differs from the one before shows the rate, so on a signal that repeats one symbol from the start this stays 0, and `locked` with it. 0 with no demodulator built. With `symbol_locked`, `code_locked`, `carrier_locked` and `demod_carrier_locked`, the five flags the error-rate window opens on, each read as up only while `state` is tracking: the flags of a receiver searching or refining are not its link's ([**dp\_ber\_lock\_all()**](ber__core_8h.md#function-dp_ber_lock_all); async-dsss-receiver.md, "The error-rate
window"). It is the slowest of the five: at the 415.1 point and 4 dB it comes up 408 ms after the hand-over (the median; the longest of 80 draws took 892 ms). When the signal goes it falls with the coast, about 45 ms on, though its detector alone would take about 260 ms: in a coast the loop runs on noise, and the rate has to settle again on the signal that returns. Read `locked` or `symbol_locked` for a loss: about 30 ms, at worst 47 and 59 ms of 160 measured. 
 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/async_dsss_receiver/async_dsss_receiver_core.h`

