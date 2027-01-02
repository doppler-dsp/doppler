

# Struct dp\_tlm\_want\_t



[**ClassList**](annotated.md) **>** [**dp\_tlm\_want\_t**](structdp__tlm__want__t.md)



_From which input of a block on an event is wanted: what a kernel asks before a stretch, to leave rows unmade._ [More...](#detailed-description)

* `#include <dp_tlm_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  unsigned | [**flags**](#variable-flags)  <br> |
|  size\_t | [**from**](#variable-from)  <br> |
|  size\_t | [**last**](#variable-last)  <br> |
|  size\_t | [**left**](#variable-left)  <br> |
|  size\_t | [**rows**](#variable-rows)  <br> |












































## Detailed Description


[**dp\_tlm\_want()**](dp__tlm__core_8h.md#function-dp_tlm_want) fills it and [**dp\_tlm\_wanted()**](dp__tlm__core_8h.md#function-dp_tlm_wanted) reads it, once an event; what was left out is counted by [**dp\_tlm\_left()**](dp__tlm__core_8h.md#function-dp_tlm_left) after the stretch. 


    
## Public Attributes Documentation




### variable flags 

```C++
unsigned dp_tlm_want_t::flags;
```



The flags as last reported, bit i being probe i's. 
 


        

<hr>



### variable from 

```C++
size_t dp_tlm_want_t::from;
```



The first input of the block whose event is wanted. 


        

<hr>



### variable last 

```C++
size_t dp_tlm_want_t::last;
```



The input of the last of them. 
 


        

<hr>



### variable left 

```C++
size_t dp_tlm_want_t::left;
```



Events left out. 
 


        

<hr>



### variable rows 

```C++
size_t dp_tlm_want_t::rows;
```



Rows to hand over at once. 1 where one settles what is wanted next: then ask again. 
 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/dp_tlm/dp_tlm_core.h`

