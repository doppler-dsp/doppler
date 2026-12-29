

# Struct dp\_frame\_truth\_geometry\_t



[**ClassList**](annotated.md) **>** [**dp\_frame\_truth\_geometry\_t**](structdp__frame__truth__geometry__t.md)



_What the part asks of its owner._ 

* `#include <frame_truth.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  size\_t | [**ahead**](#variable-ahead)  <br> |
|  void \* | [**ctx**](#variable-ctx)  <br> |
|  size\_t(\* | [**data\_in**](#variable-data_in)  <br> |
|  size\_t | [**longest**](#variable-longest)  <br> |
|  size\_t | [**marker**](#variable-marker)  <br> |
|  int(\* | [**read**](#variable-read)  <br> |
|  size\_t(\* | [**total**](#variable-total)  <br> |












































## Public Attributes Documentation




### variable ahead 

```C++
size_t dp_frame_truth_geometry_t::ahead;
```



of `total`, the bits between two frames 
 


        

<hr>



### variable ctx 

```C++
void* dp_frame_truth_geometry_t::ctx;
```



handed back to each function 


        

<hr>



### variable data\_in 

```C++
size_t(* dp_frame_truth_geometry_t::data_in) (void *ctx, size_t total);
```



The data of a frame of `total` bits; 0: no frame has it. 


        

<hr>



### variable longest 

```C++
size_t dp_frame_truth_geometry_t::longest;
```



the most data bits a frame can have 
 


        

<hr>



### variable marker 

```C++
size_t dp_frame_truth_geometry_t::marker;
```



bits of the marker 
 


        

<hr>



### variable read 

```C++
int(* dp_frame_truth_geometry_t::read) (void *ctx, const dp_frame_truth_start_t *s, size_t data_bits, uint8_t *out);
```



The start's data, decoded as a frame with `data_bits` of it, whatever its length field says. 0 when its bits are not all in. 


        

<hr>



### variable total 

```C++
size_t(* dp_frame_truth_geometry_t::total) (void *ctx, size_t data_bits);
```



Bits from one marker to the next, for this much data; 0: no frame has it. 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/frame_reader/frame_truth.h`

