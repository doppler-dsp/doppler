

# Struct det\_peak\_pick\_t



[**ClassList**](annotated.md) **>** [**det\_peak\_pick\_t**](structdet__peak__pick__t.md)



[More...](#detailed-description)

* `#include <correlator_private.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  size\_t | [**cell**](#variable-cell)  <br> |
|  float | [**value**](#variable-value)  <br> |












































## Detailed Description


A pick in progress over a surface's blocks. Start it at (the index that says "none", -INFINITY). 


    
## Public Attributes Documentation




### variable cell 

```C++
size_t det_peak_pick_t::cell;
```



The first largest candidate seen so far. 


        

<hr>



### variable value 

```C++
float det_peak_pick_t::value;
```



Its value; -INFINITY before the first. 
 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/correlator/correlator_private.h`

