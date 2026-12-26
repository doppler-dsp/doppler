

# Struct dp\_ppe\_share\_t



[**ClassList**](annotated.md) **>** [**dp\_ppe\_share\_t**](structdp__ppe__share__t.md)



[More...](#detailed-description)

* `#include <ppe_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  [**dp\_fft\_state\_t**](fft__core_8h.md#typedef-dp_fft_state_t) \* | [**fft**](#variable-fft)  <br> |
|  uint64\_t | [**points**](#variable-points)  <br> |
|  float \_Complex \* | [**rows**](#variable-rows)  <br> |
|  float \_Complex \* | [**spec**](#variable-spec)  <br> |












































## Detailed Description


One worker's scratch for the screen; internal. 


    
## Public Attributes Documentation




### variable fft 

```C++
dp_fft_state_t* dp_ppe_share_t::fft;
```



plan of scr\_nfft points. 
 


        

<hr>



### variable points 

```C++
uint64_t dp_ppe_share_t::points;
```



transform points it made in this search. 
 


        

<hr>



### variable rows 

```C++
float _Complex* dp_ppe_share_t::rows;
```



a batch of dechirped segments. 
 


        

<hr>



### variable spec 

```C++
float _Complex* dp_ppe_share_t::spec;
```



their transforms. 
 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/ppe/ppe_core.h`

