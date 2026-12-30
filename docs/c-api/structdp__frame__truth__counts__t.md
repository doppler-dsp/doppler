

# Struct dp\_frame\_truth\_counts\_t



[**ClassList**](annotated.md) **>** [**dp\_frame\_truth\_counts\_t**](structdp__frame__truth__counts__t.md)



_How the frames came out, and what could not be told._ 

* `#include <frame_truth.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  size\_t | [**bad**](#variable-bad)  <br> |
|  size\_t | [**gaps**](#variable-gaps)  <br> |
|  size\_t | [**good**](#variable-good)  <br> |
|  size\_t | [**missed**](#variable-missed)  <br> |
|  size\_t | [**unplaced**](#variable-unplaced)  <br> |
|  size\_t | [**waiting**](#variable-waiting)  <br> |
|  size\_t | [**wrong**](#variable-wrong)  <br> |












































## Public Attributes Documentation




### variable bad 

```C++
size_t dp_frame_truth_counts_t::bad;
```



found, and its check failed 
 


        

<hr>



### variable gaps 

```C++
size_t dp_frame_truth_counts_t::gaps;
```



times the number of missed frames could not be told 
 


        

<hr>



### variable good 

```C++
size_t dp_frame_truth_counts_t::good;
```



arrived, with the right data 
 


        

<hr>



### variable missed 

```C++
size_t dp_frame_truth_counts_t::missed;
```



sent, and never found 
 


        

<hr>



### variable unplaced 

```C++
size_t dp_frame_truth_counts_t::unplaced;
```



passed its check, and fits nothing that was sent 
 


        

<hr>



### variable waiting 

```C++
size_t dp_frame_truth_counts_t::waiting;
```



in the list, and not decided yet 
 


        

<hr>



### variable wrong 

```C++
size_t dp_frame_truth_counts_t::wrong;
```



its check passed, and data or length is wrong 
 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/frame_reader/frame_truth.h`

