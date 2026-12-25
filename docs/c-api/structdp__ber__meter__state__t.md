

# Struct dp\_ber\_meter\_state\_t



[**ClassList**](annotated.md) **>** [**dp\_ber\_meter\_state\_t**](structdp__ber__meter__state__t.md)



_BerMeter state._ [More...](#detailed-description)

* `#include <ber_meter_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  int | [**armed**](#variable-armed)  <br> |
|  size\_t | [**bit\_errors**](#variable-bit_errors)  <br> |
|  size\_t | [**bits**](#variable-bits)  <br> |
|  int | [**bps**](#variable-bps)  <br> |
|  size\_t | [**bursts**](#variable-bursts)  <br> |
|  size\_t | [**checked**](#variable-checked)  <br> |
|  double | [**conf**](#variable-conf)  <br> |
|  size\_t | [**errors**](#variable-errors)  <br> |
|  double | [**evm\_sum**](#variable-evm_sum)  <br> |
|  uint64\_t | [**from\_crc**](#variable-from_crc)  <br> |
|  size\_t | [**from\_len**](#variable-from_len)  <br> |
|  [**dp\_ber\_align\_t**](structdp__ber__align__t.md) | [**last**](#variable-last)  <br> |
|  size\_t | [**least**](#variable-least)  <br> |
|  int | [**m**](#variable-m)  <br> |
|  size\_t | [**mk\_n**](#variable-mk_n)  <br> |
|  size\_t | [**mk\_period**](#variable-mk_period)  <br> |
|  size\_t | [**mk\_t0**](#variable-mk_t0)  <br> |
|  size\_t | [**refused**](#variable-refused)  <br> |
|  size\_t | [**skipped**](#variable-skipped)  <br> |
|  double | [**snr\_sum**](#variable-snr_sum)  <br> |
|  size\_t | [**start**](#variable-start)  <br> |
|  size\_t | [**symbols**](#variable-symbols)  <br> |
|  size\_t | [**target\_errors**](#variable-target_errors)  <br> |
|  uint8\_t \* | [**truth**](#variable-truth)  <br> |
|  uint64\_t | [**truth\_crc**](#variable-truth_crc)  <br> |
|  size\_t | [**truth\_len**](#variable-truth_len)  <br> |
|  int | [**verdict**](#variable-verdict)  <br> |
|  size\_t | [**win\_hi**](#variable-win_hi)  <br> |
|  size\_t | [**win\_lo**](#variable-win_lo)  <br> |












































## Detailed Description


`m` / `target_errors` / `conf` and the truth sequence are CONFIGURATION, restored by create() and set\_truth(); everything else is packed into a state blob. That keeps a blob small and independent of however many symbols the reference happens to be. 


    
## Public Attributes Documentation




### variable armed 

```C++
int dp_ber_meter_state_t::armed;
```



1 once an alignment score() may use is installed: the last align() succeeded, or set\_align() was called. 


        

<hr>



### variable bit\_errors 

```C++
size_t dp_ber_meter_state_t::bit_errors;
```



Gray-coded bit errors counted. 
 


        

<hr>



### variable bits 

```C++
size_t dp_ber_meter_state_t::bits;
```



Bits scored. 
 


        

<hr>



### variable bps 

```C++
int dp_ber_meter_state_t::bps;
```



Bits per symbol = log2(m). 
 


        

<hr>



### variable bursts 

```C++
size_t dp_ber_meter_state_t::bursts;
```



score() calls that scored anything. 
 


        

<hr>



### variable checked 

```C++
size_t dp_ber_meter_state_t::checked;
```



Windows in the two sums: 20 symbols or more. 
 


        

<hr>



### variable conf 

```C++
double dp_ber_meter_state_t::conf;
```



Two-sided confidence level. 
 


        

<hr>



### variable errors 

```C++
size_t dp_ber_meter_state_t::errors;
```



Symbol errors counted. 
 


        

<hr>



### variable evm\_sum 

```C++
double dp_ber_meter_state_t::evm_sum;
```



EVM of each, dB. 
 


        

<hr>



### variable from\_crc 

```C++
uint64_t dp_ber_meter_state_t::from_crc;
```



And that truth's CRC-32. 
 


        

<hr>



### variable from\_len 

```C++
size_t dp_ber_meter_state_t::from_len;
```



Length of the truth it came from. 
 


        

<hr>



### variable last 

```C++
dp_ber_align_t dp_ber_meter_state_t::last;
```



Result of the last [**dp\_ber\_meter\_align()**](ber__meter__core_8h.md#function-dp_ber_meter_align). 
 


        

<hr>



### variable least 

```C++
size_t dp_ber_meter_state_t::least;
```



Symbols the last measure() needed. 
 


        

<hr>



### variable m 

```C++
int dp_ber_meter_state_t::m;
```



Constellation order (2, 4, 8). 
 


        

<hr>



### variable mk\_n 

```C++
size_t dp_ber_meter_state_t::mk_n;
```



Marker length used. 
 


        

<hr>



### variable mk\_period 

```C++
size_t dp_ber_meter_state_t::mk_period;
```



Marker period used. 
 


        

<hr>



### variable mk\_t0 

```C++
size_t dp_ber_meter_state_t::mk_t0;
```



Marker start used by that align. 
 


        

<hr>



### variable refused 

```C++
size_t dp_ber_meter_state_t::refused;
```



measure() calls that scored nothing. 
 


        

<hr>



### variable skipped 

```C++
size_t dp_ber_meter_state_t::skipped;
```



Skipped: marker-covered or out of range. 
 


        

<hr>



### variable snr\_sum 

```C++
double dp_ber_meter_state_t::snr_sum;
```



Blind Es/N0 of each, dB. 
 


        

<hr>



### variable start 

```C++
size_t dp_ber_meter_state_t::start;
```



Where it was told to start. 
 


        

<hr>



### variable symbols 

```C++
size_t dp_ber_meter_state_t::symbols;
```



Symbols scored. 
 


        

<hr>



### variable target\_errors 

```C++
size_t dp_ber_meter_state_t::target_errors;
```



Inverse-binomial stop condition. 
 


        

<hr>



### variable truth 

```C++
uint8_t* dp_ber_meter_state_t::truth;
```



Transmitted symbol indices (owned copy). 
 


        

<hr>



### variable truth\_crc 

```C++
uint64_t dp_ber_meter_state_t::truth_crc;
```



Its CRC-32. 
 


        

<hr>



### variable truth\_len 

```C++
size_t dp_ber_meter_state_t::truth_len;
```



How many. 
 


        

<hr>



### variable verdict 

```C++
int dp_ber_meter_state_t::verdict;
```



The last report's, a DP\_BER\_VERDICT\_\* value. 
 


        

<hr>



### variable win\_hi 

```C++
size_t dp_ber_meter_state_t::win_hi;
```



One past its last. 
 


        

<hr>



### variable win\_lo 

```C++
size_t dp_ber_meter_state_t::win_lo;
```



The last score()'s window, where the truth covers it: its first symbol. 
 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/ber_meter/ber_meter_core.h`

