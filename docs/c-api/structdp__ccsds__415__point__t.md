

# Struct dp\_ccsds\_415\_point\_t



[**ClassList**](annotated.md) **>** [**dp\_ccsds\_415\_point\_t**](structdp__ccsds__415__point__t.md)



_The specification point at one carrier and capture rate: what a program needs to build a signal at the point, or to size an object for it. What_ [_**dp\_ccsds\_415\_point()**_](ccsds__415_8h.md#function-dp_ccsds_415_point) _returns._[More...](#detailed-description)

* `#include <ccsds_415.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  double | [**carrier\_freq\_hz**](#variable-carrier_freq_hz)  <br> |
|  double | [**carrier\_hi\_hz**](#variable-carrier_hi_hz)  <br> |
|  double | [**carrier\_lo\_hz**](#variable-carrier_lo_hz)  <br> |
|  double | [**chip\_rate**](#variable-chip_rate)  <br> |
|  double | [**cn0\_dbhz**](#variable-cn0_dbhz)  <br> |
|  size\_t | [**code\_len**](#variable-code_len)  <br> |
|  double | [**code\_only\_s**](#variable-code_only_s)  <br> |
|  size\_t | [**code\_only\_sym**](#variable-code_only_sym)  <br> |
|  double | [**doppler\_rate**](#variable-doppler_rate)  <br> |
|  double | [**doppler\_uncertainty**](#variable-doppler_uncertainty)  <br> |
|  double | [**floor\_esn0\_db**](#variable-floor_esn0_db)  <br> |
|  size\_t | [**frame\_sym**](#variable-frame_sym)  <br> |
|  double | [**sample\_rate**](#variable-sample_rate)  <br> |
|  double | [**samples\_per\_chip**](#variable-samples_per_chip)  <br> |
|  double | [**symbol\_rate**](#variable-symbol_rate)  <br> |












































## Detailed Description


A field that is also an argument of [**dp\_async\_dsss\_receiver\_create()**](async__dsss__receiver__core_8h.md#function-dp_async_dsss_receiver_create) has that argument's name. 


    
## Public Attributes Documentation




### variable carrier\_freq\_hz 

```C++
double dp_ccsds_415_point_t::carrier_freq_hz;
```



The caller's carrier, F\_fwd, Hz. 


        

<hr>



### variable carrier\_hi\_hz 

```C++
double dp_ccsds_415_point_t::carrier_hi_hz;
```



The band's high end, Hz: DP\_CCSDS\_415\_FC\_HI. 


        

<hr>



### variable carrier\_lo\_hz 

```C++
double dp_ccsds_415_point_t::carrier_lo_hz;
```



The band's low end, Hz: DP\_CCSDS\_415\_FC\_LO. 


        

<hr>



### variable chip\_rate 

```C++
double dp_ccsds_415_point_t::chip_rate;
```



Chips a second at that carrier: [**dp\_ccsds\_415\_chip\_rate()**](ccsds__415_8h.md#function-dp_ccsds_415_chip_rate). 


        

<hr>



### variable cn0\_dbhz 

```C++
double dp_ccsds_415_point_t::cn0_dbhz;
```



The C/N0 the receiver is sized at, dB-Hz: [**dp\_ccsds\_415\_cn0()**](ccsds__415_8h.md#function-dp_ccsds_415_cn0) of floor\_esn0\_db, at symbol\_rate. 


        

<hr>



### variable code\_len 

```C++
size_t dp_ccsds_415_point_t::code_len;
```



Chips a code period: DP\_CCSDS\_415\_SF. 


        

<hr>



### variable code\_only\_s 

```C++
double dp_ccsds_415_point_t::code_only_s;
```



How long a frame's code-only opening lasts, s: code\_only\_sym / symbol\_rate. 


        

<hr>



### variable code\_only\_sym 

```C++
size_t dp_ccsds_415_point_t::code_only_sym;
```



Of a frame's symbols, the ones of code alone that open it: DP\_CCSDS\_415\_CODE\_ONLY\_SYM. 


        

<hr>



### variable doppler\_rate 

```C++
double dp_ccsds_415_point_t::doppler_rate;
```



The fastest the residual Doppler moves, Hz/s: DP\_CCSDS\_415\_R\_ENV\_HZ\_S. 


        

<hr>



### variable doppler\_uncertainty 

```C++
double dp_ccsds_415_point_t::doppler_uncertainty;
```



The Doppler uncertainty about best lock, one side, Hz: DP\_CCSDS\_415\_SPAN\_HZ. 


        

<hr>



### variable floor\_esn0\_db 

```C++
double dp_ccsds_415_point_t::floor_esn0_db;
```



The sensitivity floor, Es/N0 dB: DP\_CCSDS\_415\_FLOOR\_ESN0\_DB. 


        

<hr>



### variable frame\_sym 

```C++
size_t dp_ccsds_415_point_t::frame_sym;
```



Symbols a frame: DP\_CCSDS\_415\_FRAME\_SYM. 


        

<hr>



### variable sample\_rate 

```C++
double dp_ccsds_415_point_t::sample_rate;
```



The caller's capture rate, samples/s. 


        

<hr>



### variable samples\_per\_chip 

```C++
double dp_ccsds_415_point_t::samples_per_chip;
```



sample\_rate / chip\_rate; not a whole number in general. 


        

<hr>



### variable symbol\_rate 

```C++
double dp_ccsds_415_point_t::symbol_rate;
```



Data symbols a second: DP\_CCSDS\_415\_SYM\_TEST. 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/ccsds/ccsds_415.h`

