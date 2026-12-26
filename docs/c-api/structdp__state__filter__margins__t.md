

# Struct dp\_state\_filter\_margins\_t



[**ClassList**](annotated.md) **>** [**dp\_state\_filter\_margins\_t**](structdp__state__filter__margins__t.md)



_How far a loop is from losing stability, from_ [_**dp\_state\_filter\_loop\_margins()**_](state__filter__core_8h.md#function-dp_state_filter_loop_margins) _._

* `#include <state_filter_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  double | [**delay**](#variable-delay)  <br> |
|  double | [**gain\_high**](#variable-gain_high)  <br> |
|  double | [**gain\_low**](#variable-gain_low)  <br> |
|  double | [**phase\_deg**](#variable-phase_deg)  <br> |












































## Public Attributes Documentation




### variable delay 

```C++
double dp_state_filter_margins_t::delay;
```



Delay margin, updates: the transport delay, on top of the one asked about, that does the same. 
 


        

<hr>



### variable gain\_high 

```C++
double dp_state_filter_margins_t::gain_high;
```



The loop gain, times nominal, at or above which it is not stable. 
 


        

<hr>



### variable gain\_low 

```C++
double dp_state_filter_margins_t::gain_low;
```



The loop gain, times nominal, at or below which the loop is not stable; 0 if it has no lower edge. 
 


        

<hr>



### variable phase\_deg 

```C++
double dp_state_filter_margins_t::phase_deg;
```



Phase margin, degrees: the least phase that, taken off where the open loop's gain is 1, puts a pole on the unit circle. Infinite if it is nowhere 1. 
 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/state_filter/state_filter_core.h`

