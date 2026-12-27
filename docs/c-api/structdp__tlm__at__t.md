

# Struct dp\_tlm\_at\_t



[**ClassList**](annotated.md) **>** [**dp\_tlm\_at\_t**](structdp__tlm__at__t.md)



_A place on a stream of samples: a whole sample and a fraction._ [More...](#detailed-description)

* `#include <dp_tlm_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  uint32\_t | [**frac**](#variable-frac)  <br> |
|  int64\_t | [**n**](#variable-n)  <br> |
|  uint32\_t | [**unplaced**](#variable-unplaced)  <br> |












































## Detailed Description


The two are kept apart, never as one double, so a place late in a run is as exact as an early one. The fraction is for the way only: a place between two samples of a slow stream can be hundreds of input samples from either. A record holds the whole input sample the place ends up in.


`n` is signed, because a place on the way can lie before a stream's first sample. Only the finished place has to be one a record can hold. 


    
## Public Attributes Documentation




### variable frac 

```C++
uint32_t dp_tlm_at_t::frac;
```



The fraction above it, 1/2^32 of a sample. 
 


        

<hr>



### variable n 

```C++
int64_t dp_tlm_at_t::n;
```



Whole sample, rounded down. 
 


        

<hr>



### variable unplaced 

```C++
uint32_t dp_tlm_at_t::unplaced;
```



Non-zero: not known where, `n` and `frac` say nothing. 
 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/dp_tlm/dp_tlm_core.h`

