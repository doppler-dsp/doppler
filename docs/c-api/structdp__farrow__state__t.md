

# Struct dp\_farrow\_state\_t



[**ClassList**](annotated.md) **>** [**dp\_farrow\_state\_t**](structdp__farrow__state__t.md)



_Farrow interpolator state (4-tap delay line + order)._ [More...](#detailed-description)

* `#include <farrow_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  float \_Complex | [**d**](#variable-d)  <br> |
|  int | [**order**](#variable-order)  <br> |












































## Detailed Description


Public so a timing loop can embed it by value; treat the delay line as internal (drive it through dp\_farrow\_push / dp\_farrow\_eval). 


    
## Public Attributes Documentation




### variable d 

```C++
float _Complex dp_farrow_state_t::d[4];
```



delay line, `d[3]` newest. 
 


        

<hr>



### variable order 

```C++
int dp_farrow_state_t::order;
```



DP\_FARROW\_LINEAR / \_PARABOLIC / \_CUBIC. 
 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/farrow/farrow_core.h`

