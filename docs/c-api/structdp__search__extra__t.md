

# Struct dp\_search\_extra\_t



[**ClassList**](annotated.md) **>** [**dp\_search\_extra\_t**](structdp__search__extra__t.md)



_Per-object extra header for an engine's cross-call state._ [More...](#detailed-description)

* `#include <correlator_private.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  uint32\_t | [**\_pad**](#variable-_pad)  <br> |
|  uint32\_t | [**blk\_epoch**](#variable-blk_epoch)  <br> |
|  double | [**carrier\_freq\_hz**](#variable-carrier_freq_hz)  <br> |
|  uint16\_t | [**has\_nc**](#variable-has_nc)  <br> |
|  uint16\_t | [**keep\_surface**](#variable-keep_surface)  <br> |
|  uint32\_t | [**max\_peaks**](#variable-max_peaks)  <br> |
|  uint64\_t | [**n**](#variable-n)  <br> |
|  uint32\_t | [**n\_noncoh**](#variable-n_noncoh)  <br> |
|  uint32\_t | [**n\_twins**](#variable-n_twins)  <br> |
|  uint32\_t | [**nc\_count**](#variable-nc_count)  <br> |
|  uint32\_t | [**rate\_hyps**](#variable-rate_hyps)  <br> |
|  uint64\_t | [**samples\_consumed**](#variable-samples_consumed)  <br> |
|  int32\_t | [**threads\_req**](#variable-threads_req)  <br> |
|  uint32\_t | [**zone\_all\_doppler**](#variable-zone_all_doppler)  <br> |
|  double | [**zone\_half\_chips**](#variable-zone_half_chips)  <br> |












































## Detailed Description


The state blob is the _only_ thing a fresh engine needs to continue a stream from `(descriptor, state, input)` — it makes the engine a pure transducer for the elastic fan-out (thread / process / pod). Standard bytes interface (see [**dp\_state.h**](dp__state_8h.md)); layout, contiguous and flat:


`[  dp_state_hdr_t ] [ uint64_t flavor ] [ dp_search_extra_t ]` `[ the framer's snapshot ]` (the carry, fewer than frame\_n samples; its own self-validating child blob) `[ float nc_surface[n] ]` (only when n\_noncoh &gt; 1) `[ uint32_t twins[2 * max_peaks] ]` (held row, col pairs)


Build the byte buffer with [**dp\_correlator\_state\_bytes()**](correlator__core_8h.md#function-dp_correlator_state_bytes); set\_state validates the envelope (magic/version/size) plus n / n\_noncoh below, rejecting a mismatch rather than reinterpreting it. 


    
## Public Attributes Documentation




### variable \_pad 

```C++
uint32_t dp_search_extra_t::_pad;
```



Zero: the struct's tail, written. 
 


        

<hr>



### variable blk\_epoch 

```C++
uint32_t dp_search_extra_t::blk_epoch;
```



v3: epochs gathered in the block being built 


        

<hr>



### variable carrier\_freq\_hz 

```C++
double dp_search_extra_t::carrier_freq_hz;
```



v8: the carrier (a mutator's value, #2022): the block's raw epochs are ramped at its end by the map, so a restore takes the carrier through [**dp\_correlator\_set\_carrier\_freq\_hz()**](correlator__core_8h.md#function-dp_correlator_set_carrier_freq_hz)'s rebuild. 
 


        

<hr>



### variable has\_nc 

```C++
uint16_t dp_search_extra_t::has_nc;
```



1 if `nc_surface[n]` follows the samples. 
 


        

<hr>



### variable keep\_surface 

```C++
uint16_t dp_search_extra_t::keep_surface;
```



The keep\_surface mutator, 0 or 1 (#2022; version 2). 
 


        

<hr>



### variable max\_peaks 

```C++
uint32_t dp_search_extra_t::max_peaks;
```



List capacity; must equal the engine's. 
 


        

<hr>



### variable n 

```C++
uint64_t dp_search_extra_t::n;
```



Frame size; must equal engine's n. 
 


        

<hr>



### variable n\_noncoh 

```C++
uint32_t dp_search_extra_t::n_noncoh;
```



Non-coherent looks (consistency). 
 


        

<hr>



### variable n\_twins 

```C++
uint32_t dp_search_extra_t::n_twins;
```



Last dwell's picks that follow. 
 


        

<hr>



### variable nc\_count 

```C++
uint32_t dp_search_extra_t::nc_count;
```



Looks accumulated in the current dump. 
 


        

<hr>



### variable rate\_hyps 

```C++
uint32_t dp_search_extra_t::rate_hyps;
```



v6: rate hypotheses searched; must equal the engine's  it sizes the search and changes what a surface means. 
 


        

<hr>



### variable samples\_consumed 

```C++
uint64_t dp_search_extra_t::samples_consumed;
```



Stream offset framed so far. 
 


        

<hr>



### variable threads\_req 

```C++
int32_t dp_search_extra_t::threads_req;
```



DP\_CORRELATOR\_STATE\_VERSION 4: [**dp\_correlator\_set\_threads()**](correlator__core_8h.md#function-dp_correlator_set_threads)'s n, the REQUEST (a mutator, #2022), restored through the setter, so the target's grid and cores cap it as they would at the call. 
 


        

<hr>



### variable zone\_all\_doppler 

```C++
uint32_t dp_search_extra_t::zone_all_doppler;
```



DP\_CORRELATOR\_STATE\_VERSION 3: [**dp\_correlator\_set\_peak\_zone()**](correlator__core_8h.md#function-dp_correlator_set_peak_zone)'s all\_doppler (a mutator, #2022). 
 


        

<hr>



### variable zone\_half\_chips 

```C++
double dp_search_extra_t::zone_half_chips;
```



DP\_CORRELATOR\_STATE\_VERSION 3: [**dp\_correlator\_set\_peak\_zone()**](correlator__core_8h.md#function-dp_correlator_set_peak_zone)'s half\_chips (a mutator, #2022). 
 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/correlator/correlator_private.h`

