

# Struct dp\_ber\_meter\_report\_t



[**ClassList**](annotated.md) **>** [**dp\_ber\_meter\_report\_t**](structdp__ber__meter__report__t.md)



_An error rate with what is needed to believe it._ 

* `#include <ber_meter_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  double | [**ber**](#variable-ber)  <br> |
|  double | [**ber\_hi**](#variable-ber_hi)  <br> |
|  double | [**ber\_lo**](#variable-ber_lo)  <br> |
|  size\_t | [**bit\_errors**](#variable-bit_errors)  <br> |
|  size\_t | [**bits**](#variable-bits)  <br> |
|  size\_t | [**errors**](#variable-errors)  <br> |
|  double | [**esn0\_db**](#variable-esn0_db)  <br> |
|  double | [**evm\_db**](#variable-evm_db)  <br> |
|  size\_t | [**hi**](#variable-hi)  <br> |
|  size\_t | [**least**](#variable-least)  <br> |
|  size\_t | [**lo**](#variable-lo)  <br> |
|  double | [**loss\_db**](#variable-loss_db)  <br> |
|  double | [**loss\_hi**](#variable-loss_hi)  <br> |
|  double | [**loss\_lo**](#variable-loss_lo)  <br> |
|  size\_t | [**measured**](#variable-measured)  <br> |
|  int | [**ok**](#variable-ok)  <br> |
|  size\_t | [**refused**](#variable-refused)  <br> |
|  double | [**ser**](#variable-ser)  <br> |
|  double | [**ser\_hi**](#variable-ser_hi)  <br> |
|  double | [**ser\_lo**](#variable-ser_lo)  <br> |
|  double | [**snr\_db**](#variable-snr_db)  <br> |
|  size\_t | [**start**](#variable-start)  <br> |
|  size\_t | [**symbols**](#variable-symbols)  <br> |
|  double | [**theory\_ber**](#variable-theory_ber)  <br> |
|  double | [**theory\_ser**](#variable-theory_ser)  <br> |
|  int | [**verdict**](#variable-verdict)  <br> |












































## Public Attributes Documentation




### variable ber 

```C++
double dp_ber_meter_report_t::ber;
```



Bit error rate, on Gray labels. 
 


        

<hr>



### variable ber\_hi 

```C++
double dp_ber_meter_report_t::ber_hi;
```



Its upper confidence limit. 
 


        

<hr>



### variable ber\_lo 

```C++
double dp_ber_meter_report_t::ber_lo;
```



Its lower confidence limit. 
 


        

<hr>



### variable bit\_errors 

```C++
size_t dp_ber_meter_report_t::bit_errors;
```



Bit errors. 
 


        

<hr>



### variable bits 

```C++
size_t dp_ber_meter_report_t::bits;
```



Bits scored. 
 


        

<hr>



### variable errors 

```C++
size_t dp_ber_meter_report_t::errors;
```



Symbol errors. 
 


        

<hr>



### variable esn0\_db 

```C++
double dp_ber_meter_report_t::esn0_db;
```



The Es/N0 stated, NaN if none. 
 


        

<hr>



### variable evm\_db 

```C++
double dp_ber_meter_report_t::evm_db;
```



EVM, the mean over bursts; NaN if none. 
 


        

<hr>



### variable hi 

```C++
size_t dp_ber_meter_report_t::hi;
```



One past the last, at most the truth's end. 
 


        

<hr>



### variable least 

```C++
size_t dp_ber_meter_report_t::least;
```



The fewest symbols that burst needed. 
 


        

<hr>



### variable lo 

```C++
size_t dp_ber_meter_report_t::lo;
```



First symbol scored in the last burst. 
 


        

<hr>



### variable loss\_db 

```C++
double dp_ber_meter_report_t::loss_db;
```



dB lost against theory: [**dp\_ber\_meter\_loss()**](ber__meter__core_8h.md#function-dp_ber_meter_loss). 


        

<hr>



### variable loss\_hi 

```C++
double dp_ber_meter_report_t::loss_hi;
```



Its upper limit. 
 


        

<hr>



### variable loss\_lo 

```C++
double dp_ber_meter_report_t::loss_lo;
```



Its lower limit. 
 


        

<hr>



### variable measured 

```C++
size_t dp_ber_meter_report_t::measured;
```



Bursts scored. 
 


        

<hr>



### variable ok 

```C++
int dp_ber_meter_report_t::ok;
```



1 when the verdict is DP\_BER\_VERDICT\_OK. 
 


        

<hr>



### variable refused 

```C++
size_t dp_ber_meter_report_t::refused;
```



Bursts refused, which the rates leave out. 
 


        

<hr>



### variable ser 

```C++
double dp_ber_meter_report_t::ser;
```



Symbol error rate. 
 


        

<hr>



### variable ser\_hi 

```C++
double dp_ber_meter_report_t::ser_hi;
```



Its upper confidence limit. 
 


        

<hr>



### variable ser\_lo 

```C++
double dp_ber_meter_report_t::ser_lo;
```



Its lower confidence limit. 
 


        

<hr>



### variable snr\_db 

```C++
double dp_ber_meter_report_t::snr_db;
```



Blind Es/N0, likewise. 
 


        

<hr>



### variable start 

```C++
size_t dp_ber_meter_report_t::start;
```



The start asked for in the last burst. 
 


        

<hr>



### variable symbols 

```C++
size_t dp_ber_meter_report_t::symbols;
```



Symbols scored. 
 


        

<hr>



### variable theory\_ber 

```C++
double dp_ber_meter_report_t::theory_ber;
```



Its Gray-coded bit rate. 
 


        

<hr>



### variable theory\_ser 

```C++
double dp_ber_meter_report_t::theory_ser;
```



The coherent bound there, NaN if none. 
 


        

<hr>



### variable verdict 

```C++
int dp_ber_meter_report_t::verdict;
```



A DP\_BER\_VERDICT\_\* value. 
 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/ber_meter/ber_meter_core.h`

