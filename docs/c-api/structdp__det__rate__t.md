

# Struct dp\_det\_rate\_t



[**ClassList**](annotated.md) **>** [**dp\_det\_rate\_t**](structdp__det__rate__t.md)



_A rate from a fixed number of trials, with its interval._ 

* `#include <detection_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  double | [**conf**](#variable-conf)  <br> |
|  double | [**hi**](#variable-hi)  <br> |
|  double | [**lo**](#variable-lo)  <br> |
|  double | [**p\_hat**](#variable-p_hat)  <br> |
|  double | [**successes**](#variable-successes)  <br> |
|  double | [**trials**](#variable-trials)  <br> |












































## Public Attributes Documentation




### variable conf 

```C++
double dp_det_rate_t::conf;
```



two-sided confidence used 
 


        

<hr>



### variable hi 

```C++
double dp_det_rate_t::hi;
```



upper limit, never above 1 
 


        

<hr>



### variable lo 

```C++
double dp_det_rate_t::lo;
```



lower limit, never below 0 
 


        

<hr>



### variable p\_hat 

```C++
double dp_det_rate_t::p_hat;
```



successes / trials; NAN with no trials 


        

<hr>



### variable successes 

```C++
double dp_det_rate_t::successes;
```



as given 
 


        

<hr>



### variable trials 

```C++
double dp_det_rate_t::trials;
```



as given 
 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/detection/detection_core.h`

