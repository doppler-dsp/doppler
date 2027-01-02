

# Struct dp\_tlm\_probe\_t



[**ClassList**](annotated.md) **>** [**dp\_tlm\_probe\_t**](structdp__tlm__probe__t.md)



_Per-probe registry entry: name, enable, thinning and accounting._ [More...](#detailed-description)

* `#include <dp_tlm_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  [**uint64\_t**](structdp__tlm__probe__t.md#variable-enable) | [**at**](#variable-at)  <br> |
|  [**uint32\_t**](structdp__tlm__probe__t.md#variable-enable) | [**decim**](#variable-decim)  <br> |
|  [**uint64\_t**](structdp__tlm__probe__t.md#variable-enable) | [**emitted**](#variable-emitted)  <br> |
|  uint16\_t | [**enable**](#variable-enable)  <br> |
|  [**uint32\_t**](structdp__tlm__probe__t.md#variable-enable) | [**every**](#variable-every)  <br> |
|  [**uint8\_t**](structdp__tlm__probe__t.md#variable-enable) | [**kind**](#variable-kind)  <br> |
|  [**dp\_tlm\_lane\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_lane_t) \* | [**lane**](#variable-lane)  <br> |
|  [**char**](structdp__tlm__probe__t.md#variable-enable) | [**name**](#variable-name)  <br> |
|  [**uint32\_t**](structdp__tlm__probe__t.md#variable-enable) | [**phase**](#variable-phase)  <br> |
|  [**uint8\_t**](structdp__tlm__probe__t.md#variable-enable) | [**routed**](#variable-routed)  <br> |
|  [**uint64\_t**](structdp__tlm__probe__t.md#variable-enable) | [**want**](#variable-want)  <br> |
|  [**dp\_tlm\_window\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_window_t) \* | [**window**](#variable-window)  <br> |












































## Detailed Description


`phase` is producer-owned (hot path); `emitted` counts records actually written (post-decimation, post-drop), so a consumer can reconcile losses against the ring's dropped counter. 


    
## Public Attributes Documentation




### variable at 

```C++
uint64_t dp_tlm_probe_t::at;
```



On next: the sample of the latest event. 
 


        

<hr>



### variable decim 

```C++
uint32_t dp_tlm_probe_t::decim;
```



Emit every decim-th event, &gt;= 1. 


        

<hr>



### variable emitted 

```C++
uint64_t dp_tlm_probe_t::emitted;
```



Records written into the ring. 
 


        

<hr>



### variable enable 

```C++
uint16_t dp_tlm_probe_t::enable;
```



Enable it reports on. 
 


        

<hr>



### variable every 

```C++
uint32_t dp_tlm_probe_t::every;
```



What `phase` counts to: `decim`, or 1 if `routed`. 
 


        

<hr>



### variable kind 

```C++
uint8_t dp_tlm_probe_t::kind;
```



0: a value; or one of the two below. 
 


        

<hr>



### variable lane 

```C++
dp_tlm_lane_t* dp_tlm_probe_t::lane;
```



NULL: its records go into the ring. 
 


        

<hr>



### variable name 

```C++
char dp_tlm_probe_t::name[DP_TLM_NAME_MAX];
```



e.g. "agc.gain\_db". 
 


        

<hr>



### variable phase 

```C++
uint32_t dp_tlm_probe_t::phase;
```



Producer-owned report counter. 
 


        

<hr>



### variable routed 

```C++
uint8_t dp_tlm_probe_t::routed;
```



Not a plain probe of the block: on an enable of its own, or on a cadence. 
 


        

<hr>



### variable want 

```C++
uint64_t dp_tlm_probe_t::want;
```



And the first sample that it wants a value at; 0: at any. 
 


        

<hr>



### variable window 

```C++
dp_tlm_window_t* dp_tlm_probe_t::window;
```



Its sampler's; NULL: by `decim`. 
 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/dp_tlm/dp_tlm_core.h`

