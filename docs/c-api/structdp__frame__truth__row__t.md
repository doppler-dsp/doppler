

# Struct dp\_frame\_truth\_row\_t



[**ClassList**](annotated.md) **>** [**dp\_frame\_truth\_row\_t**](structdp__frame__truth__row__t.md)



_One sent frame, decided._ 

* `#include <frame_truth.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  uint64\_t | [**at**](#variable-at)  <br> |
|  uint8\_t | [**bad**](#variable-bad)  <br> |
|  uint64\_t | [**data\_bits**](#variable-data_bits)  <br> |
|  uint8\_t | [**good**](#variable-good)  <br> |
|  uint8\_t | [**missed**](#variable-missed)  <br> |
|  uint64\_t | [**sent**](#variable-sent)  <br> |
|  uint8\_t | [**wrong**](#variable-wrong)  <br> |
|  uint64\_t | [**wrong\_bits**](#variable-wrong_bits)  <br> |












































## Public Attributes Documentation




### variable at 

```C++
uint64_t dp_frame_truth_row_t::at;
```



its marker's place in the stream, 0 if missed 


        

<hr>



### variable bad 

```C++
uint8_t dp_frame_truth_row_t::bad;
```



1: it was found, and its check failed 
 


        

<hr>



### variable data\_bits 

```C++
uint64_t dp_frame_truth_row_t::data_bits;
```



its data, bits 
 


        

<hr>



### variable good 

```C++
uint8_t dp_frame_truth_row_t::good;
```



1: it arrived, with the right data 
 


        

<hr>



### variable missed 

```C++
uint8_t dp_frame_truth_row_t::missed;
```



1: no start was found for it 
 


        

<hr>



### variable sent 

```C++
uint64_t dp_frame_truth_row_t::sent;
```



its number, from 0. With a PN sequence, from the first frame that was placed 
 


        

<hr>



### variable wrong 

```C++
uint8_t dp_frame_truth_row_t::wrong;
```



1: its check passed, data or length is wrong 
 


        

<hr>



### variable wrong\_bits 

```C++
uint64_t dp_frame_truth_row_t::wrong_bits;
```



of those, how many came out wrong; 0 if missed 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/frame_reader/frame_truth.h`

