

# Struct dp\_wfm\_draw\_t



[**ClassList**](annotated.md) **>** [**dp\_wfm\_draw\_t**](structdp__wfm__draw__t.md)



_One rendered source instance: its timing AND the values it was actually rendered with._ [More...](#detailed-description)

* `#include <wfm_compose.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  size\_t | [**delay**](#variable-delay)  <br> |
|  double | [**doppler**](#variable-doppler)  <br> |
|  double | [**doppler\_rate**](#variable-doppler_rate)  <br> |
|  double | [**f\_end**](#variable-f_end)  <br> |
|  double | [**freq**](#variable-freq)  <br> |
|  size\_t | [**instance**](#variable-instance)  <br> |
|  double | [**level**](#variable-level)  <br> |
|  size\_t | [**off**](#variable-off)  <br> |
|  size\_t | [**on**](#variable-on)  <br> |
|  size\_t | [**seg**](#variable-seg)  <br> |
|  double | [**snr**](#variable-snr)  <br> |
|  size\_t | [**src**](#variable-src)  <br> |
|  size\_t | [**start**](#variable-start)  <br> |












































## Detailed Description


A `dp_wfm_span_t` answers _when_; this answers _when and what_, for one source of one instance. The distinction is not academic. The SigMF sidecar used to build each annotation from two provenances  timing replayed through [**dp\_wfm\_compose\_spans()**](wfm__compose_8h.md#function-dp_wfm_compose_spans), frequency and SNR read straight off the source struct, which for a ranged field still holds `lo`  so every annotation of a `--freq 11200:12800 --snr 8:14` scene claimed 11200 Hz and 8 dB beside a sample-accurate start. Measured against the capture itself: up to 1224 Hz and 6.0 dB out (doppler#1086). A 6 dB error is a different operating point, and nothing in the file revealed it.


An un-ranged field reports its scalar, so a consumer never branches on the `ranged` bitmask.


The spec keeps storing `(lo, hi)`: replay is guaranteed by re-deriving the draw hash, not by recording the draw. "What does this spec permit" and "what did this run do" are different questions and one field cannot answer both  which is why this is a separate call rather than a resolved spec. 


    
## Public Attributes Documentation




### variable delay 

```C++
size_t dp_wfm_draw_t::delay;
```



leading gap length (samples) 
 


        

<hr>



### variable doppler 

```C++
double dp_wfm_draw_t::doppler;
```



DRAWN clock Doppler, ppm 
 


        

<hr>



### variable doppler\_rate 

```C++
double dp_wfm_draw_t::doppler_rate;
```



DRAWN Doppler rate, ppm/s 
 


        

<hr>



### variable f\_end 

```C++
double dp_wfm_draw_t::f_end;
```



DRAWN sweep-end offset, Hz (chirp) 
 


        

<hr>



### variable freq 

```C++
double dp_wfm_draw_t::freq;
```



DRAWN carrier / sweep-start offset, Hz 
 


        

<hr>



### variable instance 

```C++
size_t dp_wfm_draw_t::instance;
```



repeats instance, 0-based 
 


        

<hr>



### variable level 

```C++
double dp_wfm_draw_t::level;
```



DRAWN level, dB 
 


        

<hr>



### variable off 

```C++
size_t dp_wfm_draw_t::off;
```



trailing gap length (samples) 
 


        

<hr>



### variable on 

```C++
size_t dp_wfm_draw_t::on;
```



on-time length (samples) 
 


        

<hr>



### variable seg 

```C++
size_t dp_wfm_draw_t::seg;
```



segment index in the spec 
 


        

<hr>



### variable snr 

```C++
double dp_wfm_draw_t::snr;
```



DRAWN SNR, dB, in the source's own snr\_mode 
 


        

<hr>



### variable src 

```C++
size_t dp_wfm_draw_t::src;
```



source index within the segment 
 


        

<hr>



### variable start 

```C++
size_t dp_wfm_draw_t::start;
```



absolute sample index where the instance begins 
 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/wfm/wfm_compose.h`

