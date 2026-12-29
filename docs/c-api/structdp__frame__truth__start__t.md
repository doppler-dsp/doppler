

# Struct dp\_frame\_truth\_start\_t



[**ClassList**](annotated.md) **>** [**dp\_frame\_truth\_start\_t**](structdp__frame__truth__start__t.md)



_A marker that was found, and what its owner made of it._ 

* `#include <frame_truth.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  uint64\_t | [**at**](#variable-at)  <br> |
|  size\_t | [**data\_bits**](#variable-data_bits)  <br> |
|  int | [**inverted**](#variable-inverted)  <br> |
|  int | [**verdict**](#variable-verdict)  <br> |












































## Public Attributes Documentation




### variable at 

```C++
uint64_t dp_frame_truth_start_t::at;
```



the marker's first bit 
 


        

<hr>



### variable data\_bits 

```C++
size_t dp_frame_truth_start_t::data_bits;
```



what its own length field says; 0: no frame has that length 
 


        

<hr>



### variable inverted 

```C++
int dp_frame_truth_start_t::inverted;
```



the stream was complemented there 
 


        

<hr>



### variable verdict 

```C++
int dp_frame_truth_start_t::verdict;
```



1: its check passed; 0: failed, or it is no legal frame; -1: it has no check 
 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/frame_reader/frame_truth.h`

