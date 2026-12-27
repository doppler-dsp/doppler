

# Struct dp\_tlm\_event\_t



[**ClassList**](annotated.md) **>** [**dp\_tlm\_event\_t**](structdp__tlm__event__t.md)



_One of an object's events: the enable its probes are on._ [More...](#detailed-description)

* `#include <dp_tlm_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  int32\_t | [**enable**](#variable-enable)  <br> |
|  [**int32\_t**](structdp__tlm__event__t.md#variable-enable) | [**own**](#variable-own)  <br> |












































## Detailed Description


A member of the object's attachment, so it is zeroed in state blobs with it; all zeros is detached.


There is one clock, the input of the OUTERMOST object, the one the caller attached. That object counts the samples it takes and writes the events. A part of another object on its enable counts nothing: what it reports is at the sample its owner's event was on.


A context has one index, so it serves objects on one input. One that is fed another's output, at another rate, needs a context of its own. 


    
## Public Attributes Documentation




### variable enable 

```C++
int32_t dp_tlm_event_t::enable;
```



Enable the event's probes are on. 
 


        

<hr>



### variable own 

```C++
int32_t dp_tlm_event_t::own;
```



Non-zero: the caller's object, which counts. 
 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/dp_tlm/dp_tlm_core.h`

