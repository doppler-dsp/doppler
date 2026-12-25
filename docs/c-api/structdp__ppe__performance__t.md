

# Struct dp\_ppe\_performance\_t



[**ClassList**](annotated.md) **>** [**dp\_ppe\_performance\_t**](structdp__ppe__performance__t.md)



_What one estimate can be expected to do, before it is made._ [More...](#detailed-description)

* `#include <ppe_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  double | [**chirp\_loss\_db**](#variable-chirp_loss_db)  <br> |
|  double | [**freq\_sd**](#variable-freq_sd)  <br> |
|  double | [**p\_miss**](#variable-p_miss)  <br> |
|  double | [**p\_wrong**](#variable-p_wrong)  <br> |
|  double | [**rho**](#variable-rho)  <br> |
|  double | [**threshold\_db**](#variable-threshold_db)  <br> |












































## Detailed Description


Every field is NaN when the question was refused. 


    
## Public Attributes Documentation




### variable chirp\_loss\_db 

```C++
double dp_ppe_performance_t::chirp_loss_db;
```



what a chirp the search does not cover takes off the peak, dB; 0 with a rate search. 
 


        

<hr>



### variable freq\_sd 

```C++
double dp_ppe_performance_t::freq_sd;
```



standard deviation of `freq_norm` when the peak is right, cycles/sample, for a steady tone and no rate search. Too small with either: see [**dp\_ppe\_performance()**](ppe__core_8h.md#function-dp_ppe_performance). 
 


        

<hr>



### variable p\_miss 

```C++
double dp_ppe_performance_t::p_miss;
```



the most often the right peak's `snr_db` is under the threshold, a probability; for 16 samples or more. 
 


        

<hr>



### variable p\_wrong 

```C++
double dp_ppe_performance_t::p_wrong;
```



the most often noise reads higher somewhere else, so that the frequency returned is wrong: a probability, at most 1. 
 


        

<hr>



### variable rho 

```C++
double dp_ppe_performance_t::rho;
```



the whole segment's SNR, linear: its length times one sample's, less the chirp loss. 
 


        

<hr>



### variable threshold\_db 

```C++
double dp_ppe_performance_t::threshold_db;
```



the `snr_db` noise alone passes with the probability asked for. 
 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/ppe/ppe_core.h`

