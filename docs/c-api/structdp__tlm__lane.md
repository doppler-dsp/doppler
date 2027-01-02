

# Struct dp\_tlm\_lane



[**ClassList**](annotated.md) **>** [**dp\_tlm\_lane**](structdp__tlm__lane.md)



[More...](#detailed-description)

* `#include <dp_tlm_private.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  size\_t | [**cap**](#variable-cap)  <br> |
|  size\_t | [**from**](#variable-from)  <br> |
|  size\_t | [**lost**](#variable-lost)  <br> |
|  size\_t | [**n**](#variable-n)  <br> |
|  [**dp\_tlm\_rec\_t**](structdp__tlm__rec__t.md) \* | [**r**](#variable-r)  <br> |












































## Detailed Description


Records of one thread, in the order it wrote them. 


    
## Public Attributes Documentation




### variable cap 

```C++
size_t dp_tlm_lane::cap;
```



Room, in records. 
 


        

<hr>



### variable from 

```C++
size_t dp_tlm_lane::from;
```



The first not brought over yet. 
 


        

<hr>



### variable lost 

```C++
size_t dp_tlm_lane::lost;
```



Found no room: `cap` was too small. 
 


        

<hr>



### variable n 

```C++
size_t dp_tlm_lane::n;
```



Written. 
 


        

<hr>



### variable r 

```C++
dp_tlm_rec_t* dp_tlm_lane::r;
```



Owned by whoever made the lane: `cap` records. 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/dp_tlm/dp_tlm_private.h`

