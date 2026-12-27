

# Struct dp\_tlm\_enable\_t



[**ClassList**](annotated.md) **>** [**dp\_tlm\_enable\_t**](structdp__tlm__enable__t.md)



_One enable: what it is, how it is placed, and its latest event._ [More...](#detailed-description)

* `#include <dp_tlm_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  struct [**dp\_tlm\_enable\_t**](structdp__tlm__enable__t.md) | [**carry**](#variable-carry)  <br> |
|  double | [**delay**](#variable-delay)  <br> |
|  uint64\_t | [**events**](#variable-events)  <br> |
|  [**dp\_tlm\_carry\_fn**](dp__tlm__core_8h.md#typedef-dp_tlm_carry_fn) | [**fn**](#variable-fn)  <br> |
|  uint64\_t | [**n**](#variable-n)  <br> |
|  uint32\_t | [**n\_carry**](#variable-n_carry)  <br> |
|  char | [**name**](#variable-name)  <br> |
|  uint64\_t | [**number**](#variable-number)  <br> |
|  const void \* | [**owner**](#variable-owner)  <br> |












































## Detailed Description


`events`, `number` and `n` are producer-owned (hot path). 


    
## Public Attributes Documentation




### variable carry 

```C++
struct dp_tlm_enable_t dp_tlm_enable_t::carry[DP_TLM_MAX_CARRIES];
```



Applied in this order. 
 


        

<hr>



### variable delay 

```C++
double dp_tlm_enable_t::delay;
```



Pipeline delay, input samples. 
 


        

<hr>



### variable events 

```C++
uint64_t dp_tlm_enable_t::events;
```



Events latched since the last restart. 
 


        

<hr>



### variable fn 

```C++
dp_tlm_carry_fn dp_tlm_enable_t::fn;
```



The function. 
 


        

<hr>



### variable n 

```C++
uint64_t dp_tlm_enable_t::n;
```



The latest event's sample, as a record holds it. 


        

<hr>



### variable n\_carry 

```C++
uint32_t dp_tlm_enable_t::n_carry;
```



Carries registered. 
 


        

<hr>



### variable name 

```C++
char dp_tlm_enable_t::name[DP_TLM_NAME_MAX];
```



e.g. "rx.epoch". 
 


        

<hr>



### variable number 

```C++
uint64_t dp_tlm_enable_t::number;
```



The latest event's number; the first is 0. 
 


        

<hr>



### variable owner 

```C++
const void* dp_tlm_enable_t::owner;
```



Passed back to it; borrowed. 
 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/dp_tlm/dp_tlm_core.h`

