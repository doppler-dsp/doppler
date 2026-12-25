

# Struct dp\_det\_peak\_t



[**ClassList**](annotated.md) **>** [**dp\_det\_peak\_t**](structdp__det__peak__t.md)



_One listed peak of a surface: a cell and its value, in the surface's own units (a magnitude on a coherent surface, a power on a non-coherent one). What dp\_det\_peak\_list() (_ [_**correlator\_private.h**_](correlator__private_8h.md) _) returns, and what the acquisition engine keeps per dwell._

* `#include <correlator_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  size\_t | [**col**](#variable-col)  <br> |
|  size\_t | [**row**](#variable-row)  <br> |
|  float | [**value**](#variable-value)  <br> |












































## Public Attributes Documentation




### variable col 

```C++
size_t dp_det_peak_t::col;
```



surface column 
 


        

<hr>



### variable row 

```C++
size_t dp_det_peak_t::row;
```



surface row 
 


        

<hr>



### variable value 

```C++
float dp_det_peak_t::value;
```



the cell's value 
 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/correlator/correlator_core.h`

