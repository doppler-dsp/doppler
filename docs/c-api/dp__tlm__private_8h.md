

# File dp\_tlm\_private.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**dp\_tlm**](dir_6b0129a28aff69bb09c5c8857f722994.md) **>** [**dp\_tlm\_private.h**](dp__tlm__private_8h.md)

[Go to the source code of this file](dp__tlm__private_8h_source.md)

_One context written by several threads: a lane for each, brought together by the thread that owns the context's ring._ [More...](#detailed-description)

* `#include "doppler/dp_tlm/dp_tlm_core.h"`
* `#include <stddef.h>`
* `#include <stdint.h>`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_tlm\_lane**](structdp__tlm__lane.md) <br> |






















## Public Functions

| Type | Name |
| ---: | :--- |
|  void | [**dp\_\_tlm\_bring**](#function-dp__tlm_bring) ([**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* t, [**dp\_tlm\_lane\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_lane_t) \* lane, size\_t to) <br>_Move a lane's records up to_ `to` _into the context's own ring, as if their object had written them there now._ |
|  void | [**dp\_\_tlm\_empty**](#function-dp__tlm_empty) ([**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* t, [**dp\_tlm\_lane\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_lane_t) \* lane) <br>[_**dp\_\_tlm\_bring()**_](dp__tlm__private_8h.md#function-dp__tlm_bring) _the rest, count what the lane had no room for among the context's drops, and empty it._ |




























## Detailed Description


Not part of the public API. A context's ring has one producer. What else an object writes while it runs is its own: its enables and its probes. So objects that run side by side need only keep their records apart: each object's probes point to a lane of its own ([**dp\_tlm\_probe\_t::lane**](structdp__tlm__probe__t.md#variable-lane)) while the threads run, and after the join one thread moves the records on, in the order it chooses. AsyncDsssPool is the user. 


    
## Public Functions Documentation




### function dp\_\_tlm\_bring 

_Move a lane's records up to_ `to` _into the context's own ring, as if their object had written them there now._
```C++
void dp__tlm_bring (
    dp_tlm_t * t,
    dp_tlm_lane_t * lane,
    size_t to
) 
```



With too little room in the ring the same records are dropped and counted: an event stays whole, and a probe on change whose last record was dropped owes it, so that its next event writes what it then is.




**Parameters:**


* `t` The context; the caller is its producer. 
* `lane` The lane; its thread has stopped. 
* `to` As far as this: at most `lane->n`. 




        

<hr>



### function dp\_\_tlm\_empty 

[_**dp\_\_tlm\_bring()**_](dp__tlm__private_8h.md#function-dp__tlm_bring) _the rest, count what the lane had no room for among the context's drops, and empty it._
```C++
void dp__tlm_empty (
    dp_tlm_t * t,
    dp_tlm_lane_t * lane
) 
```





**Parameters:**


* `t` The context; the caller is its producer. 
* `lane` The lane; its thread has stopped. 




        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/dp_tlm/dp_tlm_private.h`

