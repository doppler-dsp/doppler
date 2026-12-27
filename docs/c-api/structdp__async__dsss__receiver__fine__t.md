

# Struct dp\_async\_dsss\_receiver\_fine\_t



[**ClassList**](annotated.md) **>** [**dp\_async\_dsss\_receiver\_fine\_t**](structdp__async__dsss__receiver__fine__t.md)



[More...](#detailed-description)

* `#include <async_dsss_receiver_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  size\_t | [**blocks**](#variable-blocks)  <br> |
|  double | [**chirp\_loss\_db**](#variable-chirp_loss_db)  <br> |
|  double | [**g**](#variable-g)  <br> |
|  double | [**gamma\_sq**](#variable-gamma_sq)  <br> |
|  int | [**k**](#variable-k)  <br> |
|  double | [**max\_rate**](#variable-max_rate)  <br> |
|  size\_t | [**n\_rate**](#variable-n_rate)  <br> |
|  size\_t | [**n\_s**](#variable-n_s)  <br> |
|  double | [**p\_miss**](#variable-p_miss)  <br> |
|  double | [**p\_w**](#variable-p_w)  <br> |
|  double | [**rho**](#variable-rho)  <br> |
|  double | [**sd\_hz**](#variable-sd_hz)  <br> |
|  double | [**start\_share**](#variable-start_share)  <br> |
|  double | [**thr\_db**](#variable-thr_db)  <br> |
|  int | [**too\_costly**](#variable-too_costly)  <br> |












































## Detailed Description


The fine hand-over's design: the refine's squared pair sums, located by PolynomialPhaseEstimator, and the dwell that hands over inside the carrier loop's edge with probability `p_ho`. Every field is derived by [**dp\_async\_dsss\_receiver\_fine\_design()**](async__dsss__receiver__core_8h.md#function-dp_async_dsss_receiver_fine_design) (docs/design/async-dsss-receiver.md, "The hand-over: the M-th power of the refine's partial dumps"). 


    
## Public Attributes Documentation




### variable blocks 

```C++
size_t dp_async_dsss_receiver_fine_t::blocks;
```



the dwell, refine blocks. 
 


        

<hr>



### variable chirp\_loss\_db 

```C++
double dp_async_dsss_receiver_fine_t::chirp_loss_db;
```



the tone's loss at max\_rate 0 over the rate-free dwell, at the design rate, dB. 
 


        

<hr>



### variable g 

```C++
double dp_async_dsss_receiver_fine_t::g;
```



one sum's SNR, linear, with every loss. 
 


        

<hr>



### variable gamma\_sq 

```C++
double dp_async_dsss_receiver_fine_t::gamma_sq;
```



one squared sum's SNR, linear. 
 


        

<hr>



### variable k 

```C++
int dp_async_dsss_receiver_fine_t::k;
```



sums a code period: the smallest divisor of refine\_segments whose range K/(2MT) covers e. 


        

<hr>



### variable max\_rate 

```C++
double dp_async_dsss_receiver_fine_t::max_rate;
```



the estimator's rate half-span, cycles a sum squared: 0 when the chirp loss leaves the dwell inside p\_ho, else M rate (T/K)^2. 
 


        

<hr>



### variable n\_rate 

```C++
size_t dp_async_dsss_receiver_fine_t::n_rate;
```



the estimator's rate rows (1 when off). 
 


        

<hr>



### variable n\_s 

```C++
size_t dp_async_dsss_receiver_fine_t::n_s;
```



sums in the dwell. 
 


        

<hr>



### variable p\_miss 

```C++
double dp_async_dsss_receiver_fine_t::p_miss;
```



the check refuses the right one. 
 


        

<hr>



### variable p\_w 

```C++
double dp_async_dsss_receiver_fine_t::p_w;
```



a wrong peak: noise reads higher elsewhere. 
 


        

<hr>



### variable rho 

```C++
double dp_async_dsss_receiver_fine_t::rho;
```



the estimate's output SNR, linear: n\_s gamma\_sq. 


        

<hr>



### variable sd\_hz 

```C++
double dp_async_dsss_receiver_fine_t::sd_hz;
```



the estimate's sd, Hz, once divided by M. 
 


        

<hr>



### variable start\_share 

```C++
double dp_async_dsss_receiver_fine_t::start_share;
```



what starting the carrier loop without the rate uses of what it can start from, at most 1 ([**dp\_carrier\_nda\_start\_share()**](carrier__nda__core_8h.md#function-dp_carrier_nda_start_share)): the design rate, and the drift over half the dwell with 3 sd\_hz. 0 with the rate axis on, which gives the loop its rate. 
 


        

<hr>



### variable thr\_db 

```C++
double dp_async_dsss_receiver_fine_t::thr_db;
```



the check on snr\_db: what noise alone passes at pfa, [**dp\_ppe\_noise\_design()**](ppe__core_8h.md#function-dp_ppe_noise_design). 
 


        

<hr>



### variable too\_costly 

```C++
int dp_async_dsss_receiver_fine_t::too_costly;
```



1 when the design was refused because its estimate would cover more than [**DP\_ASYNC\_DSSS\_RX\_FINE\_MAX\_POINTS**](async__dsss__receiver__core_8h.md#define-dp_async_dsss_rx_fine_max_points), else 0. 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/async_dsss_receiver/async_dsss_receiver_core.h`

