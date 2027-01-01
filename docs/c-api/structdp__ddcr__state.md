

# Struct dp\_ddcr\_state



[**ClassList**](annotated.md) **>** [**dp\_ddcr\_state**](structdp__ddcr__state.md)



_DdcR state — the real-to-complex front end, an LO and a cascade._ [More...](#detailed-description)

* `#include <ddcr_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  size\_t | [**consumed**](#variable-consumed)  <br> |
|  [**dp\_lo\_state\_t**](structdp__lo__state__t.md) \* | [**lo**](#variable-lo)  <br> |
|  bool | [**narrow\_pulse**](#variable-narrow_pulse)  <br> |
|  [**dp\_hbdecim\_r2c\_state\_t**](hbdecim__r2c__core_8h.md#typedef-dp_hbdecim_r2c_state_t) \* | [**r2c**](#variable-r2c)  <br> |
|  double | [**rate**](#variable-rate)  <br> |
|  [**dp\_RateConverter\_state\_t**](structdp__RateConverter__state__t.md) \* | [**rc**](#variable-rc)  <br> |
|  float \_Complex \* | [**scratch**](#variable-scratch)  <br> |
|  size\_t | [**scratch\_cap**](#variable-scratch_cap)  <br> |












































## Detailed Description


Do not initialise directly; use [**dp\_ddcr\_create()**](ddcr__core_8h.md#function-dp_ddcr_create) or [**dp\_ddcr\_create\_matched()**](ddcr__core_8h.md#function-dp_ddcr_create_matched). 


    
## Public Attributes Documentation




### variable consumed 

```C++
size_t dp_ddcr_state::consumed;
```



The last call's length, 1 for a push: what [**dp\_ddcr\_consumed()**](ddcr__core_8h.md#function-dp_ddcr_consumed) answers unless the cascade lost some of it. Not in the blob: it describes a call, not the signal. 


        

<hr>



### variable lo 

```C++
dp_lo_state_t* dp_ddcr_state::lo;
```



fine tune, at the intermediate rate 
 


        

<hr>



### variable narrow\_pulse 

```C++
bool dp_ddcr_state::narrow_pulse;
```



As [**dp\_ddc\_state\_t::narrow\_pulse**](structdp__ddc__state.md#variable-narrow_pulse) — a rectangular pulse too narrow to be worth much, surfaced by the binding as a construction UserWarning. 


        

<hr>



### variable r2c 

```C++
dp_hbdecim_r2c_state_t* dp_ddcr_state::r2c;
```



2:1 real-&gt;complex, fs/4 shift baked in 


        

<hr>



### variable rate 

```C++
double dp_ddcr_state::rate;
```



total fs\_out / fs\_in 
 


        

<hr>



### variable rc 

```C++
dp_RateConverter_state_t* dp_ddcr_state::rc;
```



the cascade, running at 2\*rate 
 


        

<hr>



### variable scratch 

```C++
float _Complex* dp_ddcr_state::scratch;
```



Scratch, not state: the halfband output and the mixed block, grown on demand to the largest block seen and kept, so a warm execute() allocates nothing (doppler#2650). Freed in [**dp\_ddcr\_destroy()**](ddcr__core_8h.md#function-dp_ddcr_destroy). 


        

<hr>



### variable scratch\_cap 

```C++
size_t dp_ddcr_state::scratch_cap;
```



Capacity of `scratch`, samples. 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/ddcr/ddcr_core.h`

