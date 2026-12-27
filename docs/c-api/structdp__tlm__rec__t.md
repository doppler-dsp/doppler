

# Struct dp\_tlm\_rec\_t



[**ClassList**](annotated.md) **>** [**dp\_tlm\_rec\_t**](structdp__tlm__rec__t.md)



_One telemetry sample: a probe's scalar value at an input sample._ [More...](#detailed-description)

* `#include <dp_tlm_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  uint16\_t | [**flags**](#variable-flags)  <br> |
|  uint64\_t | [**n**](#variable-n)  <br> |
|  uint16\_t | [**probe**](#variable-probe)  <br> |
|  float | [**value**](#variable-value)  <br> |












































## Detailed Description


16 bytes, 8-aligned — one ring slot. `value` is float: ~7 significant digits is ample for diagnostics (timing error, dB gains, lock metrics). The time is a whole input sample: the one being taken at the event. 


    
## Public Attributes Documentation




### variable flags 

```C++
uint16_t dp_tlm_rec_t::flags;
```



Reserved; always 0. 
 


        

<hr>



### variable n 

```C++
uint64_t dp_tlm_rec_t::n;
```



The event's input sample, or [**DP\_TLM\_UNPLACED**](dp__tlm__core_8h.md#define-dp_tlm_unplaced) if it could not be placed. 
 


        

<hr>



### variable probe 

```C++
uint16_t dp_tlm_rec_t::probe;
```



Probe id (index into the context's table). 
 


        

<hr>



### variable value 

```C++
float dp_tlm_rec_t::value;
```



The scalar, narrowed to float. 
 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/dp_tlm/dp_tlm_core.h`

