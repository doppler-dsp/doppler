

# Struct dp\_dsss\_br\_event\_t



[**ClassList**](annotated.md) **>** [**dp\_dsss\_br\_event\_t**](structdp__dsss__br__event__t.md)



_One completed burst's event, as_ `events()` _hands it back._[More...](#detailed-description)

* `#include <dsss_burst_receiver_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  uint32\_t | [**checked**](#variable-checked)  <br> |
|  double | [**cn0\_dbhz\_est**](#variable-cn0_dbhz_est)  <br> |
|  uint32\_t | [**corrected**](#variable-corrected)  <br> |
|  double | [**demod\_cn0\_dbhz**](#variable-demod_cn0_dbhz)  <br> |
|  double | [**demod\_timing\_chips**](#variable-demod_timing_chips)  <br> |
|  double | [**doppler\_hz\_est**](#variable-doppler_hz_est)  <br> |
|  double | [**doppler\_res\_hz**](#variable-doppler_res_hz)  <br> |
|  double | [**est\_freq\_hz**](#variable-est_freq_hz)  <br> |
|  double | [**est\_rate\_hz**](#variable-est_rate_hz)  <br> |
|  uint8\_t | [**frame\_valid**](#variable-frame_valid)  <br> |
|  uint32\_t | [**ok**](#variable-ok)  <br> |
|  uint64\_t | [**preamble\_start**](#variable-preamble_start)  <br> |
|  uint32\_t | [**symbols**](#variable-symbols)  <br> |
|  uint32\_t | [**units**](#variable-units)  <br> |












































## Detailed Description


push() returns the PAYLOADS of every burst it completed, concatenated; this is the parallel record for row `i` of that return. It exists because a single push() can complete many bursts, and each one needs its own event  a single set of scalar read-backs would describe only the last (docs/design/dsss-burst-receiver.md section 4: the record must be sufficient on its own, for EVERY burst, not just the most recent). 


    
## Public Attributes Documentation




### variable checked 

```C++
uint32_t dp_dsss_br_event_t::checked;
```



stages undone, as FrameCheck has it 
 


        

<hr>



### variable cn0\_dbhz\_est 

```C++
double dp_dsss_br_event_t::cn0_dbhz_est;
```



C/N0 estimate from the hit, dB-Hz. 
 


        

<hr>



### variable corrected 

```C++
uint32_t dp_dsss_br_event_t::corrected;
```



codewords that needed and received repair 
 


        

<hr>



### variable demod\_cn0\_dbhz 

```C++
double dp_dsss_br_event_t::demod_cn0_dbhz;
```



Demod's C/N0, dB-Hz, channel-referred. 
 


        

<hr>



### variable demod\_timing\_chips 

```C++
double dp_dsss_br_event_t::demod_timing_chips;
```



Start error the demod measured, chips. 
 


        

<hr>



### variable doppler\_hz\_est 

```C++
double dp_dsss_br_event_t::doppler_hz_est;
```



Signed coarse Doppler, Hz. 
 


        

<hr>



### variable doppler\_res\_hz 

```C++
double dp_dsss_br_event_t::doppler_res_hz;
```



Acquisition's native bin width, Hz. 
 


        

<hr>



### variable est\_freq\_hz 

```C++
double dp_dsss_br_event_t::est_freq_hz;
```



Demod's residual-frequency estimate. 
 


        

<hr>



### variable est\_rate\_hz 

```C++
double dp_dsss_br_event_t::est_rate_hz;
```



Demod's chirp-rate estimate. 
 


        

<hr>



### variable frame\_valid 

```C++
uint8_t dp_dsss_br_event_t::frame_valid;
```



1 when every check in the frame came out good, a repaired codeword included. 0 when one did not, or the frame has none. 
 


        

<hr>



### variable ok 

```C++
uint32_t dp_dsss_br_event_t::ok;
```



checks that came out good 
 


        

<hr>



### variable preamble\_start 

```C++
uint64_t dp_dsss_br_event_t::preamble_start;
```



Refined stream position of the preamble. 
 


        

<hr>



### variable symbols 

```C++
uint32_t dp_dsss_br_event_t::symbols;
```



symbol errors repaired: margin being spent 
 


        

<hr>



### variable units 

```C++
uint32_t dp_dsss_br_event_t::units;
```



checks made: one a CRC, one a codeword; 0 when nothing in the frame can be checked 
 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/dsss_burst_receiver/dsss_burst_receiver_core.h`

