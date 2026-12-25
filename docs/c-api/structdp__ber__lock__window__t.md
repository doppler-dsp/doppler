

# Struct dp\_ber\_lock\_window\_t



[**ClassList**](annotated.md) **>** [**dp\_ber\_lock\_window\_t**](structdp__ber__lock__window__t.md)



_When a link locked, and whether it then stayed locked._ 

* `#include <ber_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  int64\_t | [**at**](#variable-at)  <br> |
|  size\_t | [**changes**](#variable-changes)  <br> |
|  int64\_t | [**first\_change**](#variable-first_change)  <br> |
|  size\_t | [**which**](#variable-which)  <br> |












































## Public Attributes Documentation




### variable at 

```C++
int64_t dp_ber_lock_window_t::at;
```



Index every flag is sustained from, or -1. 


        

<hr>



### variable changes 

```C++
size_t dp_ber_lock_window_t::changes;
```



Changes of any flag after `at`. 
 


        

<hr>



### variable first\_change 

```C++
int64_t dp_ber_lock_window_t::first_change;
```



Index of the first of them, or -1. 
 


        

<hr>



### variable which 

```C++
size_t dp_ber_lock_window_t::which;
```



The flag that decided `at`. 
 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/ber/ber_core.h`

