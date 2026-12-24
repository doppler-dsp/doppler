

# Struct dp\_lock\_flag\_t



[**ClassList**](annotated.md) **>** [**dp\_lock\_flag\_t**](structdp__lock__flag__t.md)



_One flag, and what turns its samples into seconds._ 

* `#include <lock_combine_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  [**dp\_lockdet\_state\_t**](structdp__lockdet__state__t.md) \* | [**det**](#variable-det)  <br> |
|  double | [**rate**](#variable-rate)  <br> |












































## Public Attributes Documentation




### variable det 

```C++
dp_lockdet_state_t* dp_lock_flag_t::det;
```



The detector; borrowed, never freed. 
 


        

<hr>



### variable rate 

```C++
double dp_lock_flag_t::rate;
```



Samples a second into it: the unit its `interval` counts in. 1 when that is already seconds. 
 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/lock_combine/lock_combine_core.h`

