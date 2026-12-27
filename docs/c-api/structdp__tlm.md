

# Struct dp\_tlm



[**ClassList**](annotated.md) **>** [**dp\_tlm**](structdp__tlm.md)



_Telemetry context: probe registry + SPSC record ring._ [More...](#detailed-description)

* `#include <dp_tlm_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  [**dp\_tlm\_capture\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_capture_t) \* | [**capture**](#variable-capture)  <br> |
|  int(\* | [**capture\_drain**](#variable-capture_drain)  <br> |
|  [**dp\_tlm\_count\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_count_t) \* | [**counts**](#variable-counts)  <br> |
|  [**dp\_tlm\_enable\_t**](structdp__tlm__enable__t.md) | [**enables**](#variable-enables)  <br> |
|  size\_t | [**held**](#variable-held)  <br> |
|  uint32\_t | [**n\_enables**](#variable-n_enables)  <br> |
|  uint32\_t | [**n\_probes**](#variable-n_probes)  <br> |
|  [**dp\_tlm\_probe\_t**](structdp__tlm__probe__t.md) | [**probes**](#variable-probes)  <br> |
|  dp\_tlmr\_t \* | [**ring**](#variable-ring)  <br> |
|  uint64\_t | [**stamps**](#variable-stamps)  <br> |
|  uint64\_t | [**unplaced**](#variable-unplaced)  <br> |












































## Detailed Description


Public (not opaque) because the emit path is inline; treat the fields as read-only outside dp\_tlm\_core.c and dp\_tlm\_emit.


`capture` is deliberately LAST: the emit hot path touches `ring`, `probes` and `enables`, and appending here leaves their cache layout untouched. 


    
## Public Attributes Documentation




### variable capture 

```C++
dp_tlm_capture_t* dp_tlm::capture;
```



Open capture that dp\_tlm\_set\_now() drains through; NULL when none. 


        

<hr>



### variable capture\_drain 

```C++
int(* dp_tlm::capture_drain) (dp_tlm_capture_t *);
```



Boundary drain, registered by [**dp\_tlm\_capture\_open()**](dp__tlm__capture__core_8h.md#function-dp_tlm_capture_open).


A function POINTER rather than a direct call, so this translation unit never references a capture symbol: the inline dp\_tlm\_set\_now() below is pulled into every TU that includes this header, and calling [**dp\_tlm\_capture\_block()**](dp__tlm__capture__core_8h.md#function-dp_tlm_capture_block) by name would make the capture a link-time dependency of everything  an inversion, since the capture depends on the ring and not the other way round. NULL when no capture is open. 


        

<hr>



### variable counts 

```C++
dp_tlm_count_t* dp_tlm::counts;
```



What [**dp\_tlm\_count()**](structdp__tlm__count.md) made; owned. 
 


        

<hr>



### variable enables 

```C++
dp_tlm_enable_t dp_tlm::enables[DP_TLM_MAX_ENABLES];
```



Enables, by id. 


        

<hr>



### variable held 

```C++
size_t dp_tlm::held;
```



Most samples an attached object holds. 
 


        

<hr>



### variable n\_enables 

```C++
uint32_t dp_tlm::n_enables;
```



Enables; id 0 is always the block's. 


        

<hr>



### variable n\_probes 

```C++
uint32_t dp_tlm::n_probes;
```



Registered probes; ids 0..n\_probes-1. 


        

<hr>



### variable probes 

```C++
dp_tlm_probe_t dp_tlm::probes[DP_TLM_MAX_PROBES];
```



Probe registry, indexed by probe id. 


        

<hr>



### variable ring 

```C++
dp_tlmr_t* dp_tlm::ring;
```



Lock-free SPSC record ring. 
 


        

<hr>



### variable stamps 

```C++
uint64_t dp_tlm::stamps;
```



dp\_tlm\_set\_now() calls so far. 
 


        

<hr>



### variable unplaced 

```C++
uint64_t dp_tlm::unplaced;
```



Left out by [**dp\_tlm\_read\_placed()**](dp__tlm__core_8h.md#function-dp_tlm_read_placed). 
 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/dp_tlm/dp_tlm_core.h`

