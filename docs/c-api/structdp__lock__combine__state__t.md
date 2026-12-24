

# Struct dp\_lock\_combine\_state\_t



[**ClassList**](annotated.md) **>** [**dp\_lock\_combine\_state\_t**](structdp__lock__combine__state__t.md)



_The flags one answer is made of._ [More...](#detailed-description)

* `#include <lock_combine_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  [**dp\_lock\_flag\_t**](structdp__lock__flag__t.md) | [**flags**](#variable-flags)  <br> |
|  size\_t | [**n**](#variable-n)  <br> |
|  double | [**span**](#variable-span)  <br> |
|  char | [**why**](#variable-why)  <br> |












































## Detailed Description


It borrows the detectors: each must outlive it, or be replaced by another [**dp\_lock\_combine\_watch()**](lock__combine__core_8h.md#function-dp_lock_combine_watch). It has no running state, so there is nothing to serialize. 


    
## Public Attributes Documentation




### variable flags 

```C++
dp_lock_flag_t dp_lock_combine_state_t::flags[DP_LOCK_COMBINE_WATCH_MAX];
```



Rate 0: not sized. 


        

<hr>



### variable n 

```C++
size_t dp_lock_combine_state_t::n;
```



How many are watched. 
 


        

<hr>



### variable span 

```C++
double dp_lock_combine_state_t::span;
```



Seconds the last sizing was for. 
 


        

<hr>



### variable why 

```C++
char dp_lock_combine_state_t::why[160];
```



The last refusal, in words. 
 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/lock_combine/lock_combine_core.h`

