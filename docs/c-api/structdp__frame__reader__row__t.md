

# Struct dp\_frame\_reader\_row\_t



[**ClassList**](annotated.md) **>** [**dp\_frame\_reader\_row\_t**](structdp__frame__reader__row__t.md)



_One frame given out by_ [_**dp\_frame\_reader\_push()**_](frame__reader__core_8h.md#function-dp_frame_reader_push) _._

* `#include <frame_reader_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  uint64\_t | [**at**](#variable-at)  <br> |
|  uint32\_t | [**checked**](#variable-checked)  <br> |
|  uint32\_t | [**corrected**](#variable-corrected)  <br> |
|  uint64\_t | [**data\_bits**](#variable-data_bits)  <br> |
|  uint8\_t | [**inverted**](#variable-inverted)  <br> |
|  uint64\_t | [**n\_bits**](#variable-n_bits)  <br> |
|  uint32\_t | [**ok**](#variable-ok)  <br> |
|  uint8\_t | [**passed**](#variable-passed)  <br> |
|  uint32\_t | [**symbols**](#variable-symbols)  <br> |
|  uint32\_t | [**units**](#variable-units)  <br> |












































## Public Attributes Documentation




### variable at 

```C++
uint64_t dp_frame_reader_row_t::at;
```



the marker's first bit, counted from creation or reset() 
 


        

<hr>



### variable checked 

```C++
uint32_t dp_frame_reader_row_t::checked;
```



stages undone, as FrameCheck has it 
 


        

<hr>



### variable corrected 

```C++
uint32_t dp_frame_reader_row_t::corrected;
```



codewords that needed and received repair 
 


        

<hr>



### variable data\_bits 

```C++
uint64_t dp_frame_reader_row_t::data_bits;
```



bits in its data field, 0 without one 
 


        

<hr>



### variable inverted 

```C++
uint8_t dp_frame_reader_row_t::inverted;
```



the stream was complemented there 
 


        

<hr>



### variable n\_bits 

```C++
uint64_t dp_frame_reader_row_t::n_bits;
```



bits in the frame as described, the fields ahead of the marker included 
 


        

<hr>



### variable ok 

```C++
uint32_t dp_frame_reader_row_t::ok;
```



checks that came out good 
 


        

<hr>



### variable passed 

```C++
uint8_t dp_frame_reader_row_t::passed;
```



1 when its check passed; 0 when it has none 
 


        

<hr>



### variable symbols 

```C++
uint32_t dp_frame_reader_row_t::symbols;
```



symbol errors repaired: margin being spent 
 


        

<hr>



### variable units 

```C++
uint32_t dp_frame_reader_row_t::units;
```



checks made: one a CRC, one an outer codeword; 0 when nothing in the frame can be checked 
 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/frame_reader/frame_reader_core.h`

