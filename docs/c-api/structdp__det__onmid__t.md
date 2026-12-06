

# Struct dp\_det\_onmid\_t



[**ClassList**](annotated.md) **>** [**dp\_det\_onmid\_t**](structdp__det__onmid__t.md)



_Block lock sizing for one operating point (see_ [_**dp\_det\_size\_onmid()**_](detection__core_8h.md#function-dp_det_size_onmid) _)._

* `#include <detection_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  size\_t | [**avgs**](#variable-avgs)  <br> |
|  uint32\_t | [**n\_down**](#variable-n_down)  <br> |
|  uint32\_t | [**n\_up**](#variable-n_up)  <br> |
|  double | [**threshold**](#variable-threshold)  <br> |












































## Public Attributes Documentation




### variable avgs 

```C++
size_t dp_det_onmid_t::avgs;
```



looks (symbols) per block 
 


        

<hr>



### variable n\_down 

```C++
uint32_t dp_det_onmid_t::n_down;
```



consecutive blocks under threshold to drop 
 


        

<hr>



### variable n\_up 

```C++
uint32_t dp_det_onmid_t::n_up;
```



consecutive blocks over threshold to declare 
 


        

<hr>



### variable threshold 

```C++
double dp_det_onmid_t::threshold;
```



block-mean threshold 
 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/detection/detection_core.h`

