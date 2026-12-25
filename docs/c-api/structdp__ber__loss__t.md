

# Struct dp\_ber\_loss\_t



[**ClassList**](annotated.md) **>** [**dp\_ber\_loss\_t**](structdp__ber__loss__t.md)



_Es/N0 lost against the coherent bound, with its interval._ 

* `#include <ber_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  double | [**hi**](#variable-hi)  <br> |
|  double | [**lo**](#variable-lo)  <br> |
|  double | [**loss\_db**](#variable-loss_db)  <br> |












































## Public Attributes Documentation




### variable hi 

```C++
double dp_ber_loss_t::hi;
```



At the rate's upper limit: the most lost. 
 


        

<hr>



### variable lo 

```C++
double dp_ber_loss_t::lo;
```



At the rate's lower limit; NAN with no errors. 
 


        

<hr>



### variable loss\_db 

```C++
double dp_ber_loss_t::loss_db;
```



At the point estimate; NAN with no errors. 
 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/ber/ber_core.h`

