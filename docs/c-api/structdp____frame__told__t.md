

# Struct dp\_\_frame\_told\_t



[**ClassList**](annotated.md) **>** [**dp\_\_frame\_told\_t**](structdp____frame__told__t.md)



[More...](#detailed-description)

* `#include <frame_reader_private.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  uint64\_t | [**at**](#variable-at)  <br> |
|  const uint8\_t \* | [**bits**](#variable-bits)  <br> |
|  int | [**check**](#variable-check)  <br> |
|  size\_t | [**lead**](#variable-lead)  <br> |
|  size\_t | [**n\_bits**](#variable-n_bits)  <br> |
|  uint64\_t | [**number**](#variable-number)  <br> |












































## Detailed Description


One frame of the last push, as a live view lists it. 


    
## Public Attributes Documentation




### variable at 

```C++
uint64_t dp__frame_told_t::at;
```



the marker's first bit, as in [**dp\_frame\_reader\_row\_t**](structdp__frame__reader__row__t.md) 


        

<hr>



### variable bits 

```C++
const uint8_t* dp__frame_told_t::bits;
```



the frame in the description's layout, a bit each; NULL for a failed one with 16 newer ones 


        

<hr>



### variable check 

```C++
int dp__frame_told_t::check;
```



1 passed, 0 failed, -1 it has none 


        

<hr>



### variable lead 

```C++
size_t dp__frame_told_t::lead;
```



of them ahead of the marker 


        

<hr>



### variable n\_bits 

```C++
size_t dp__frame_told_t::n_bits;
```



how many. Fewer than the frame has when the signal was lost in it 


        

<hr>



### variable number 

```C++
uint64_t dp__frame_told_t::number;
```



counted from creation, reset() or set\_state(), in the order they were decided, from 1 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/frame_reader/frame_reader_private.h`

