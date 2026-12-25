

# Struct dp\_burst\_capture\_pending\_t



[**ClassList**](annotated.md) **>** [**dp\_burst\_capture\_pending\_t**](structdp__burst__capture__pending__t.md)



_One detection between acquisition and emission._ [More...](#detailed-description)

* `#include <burst_capture_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  uint64\_t | [**anchor**](#variable-anchor)  <br> |
|  double | [**cn0\_dbhz**](#variable-cn0_dbhz)  <br> |
|  double | [**doppler\_hz**](#variable-doppler_hz)  <br> |
|  double | [**doppler\_rate\_hz\_s**](#variable-doppler_rate_hz_s)  <br> |
|  uint32\_t | [**n\_phase**](#variable-n_phase)  <br> |
|  double | [**peak\_mag**](#variable-peak_mag)  <br> |
|  uint32\_t | [**phase**](#variable-phase)  <br> |
|  int | [**refined**](#variable-refined)  <br> |
|  int | [**shadowed**](#variable-shadowed)  <br> |
|  uint64\_t | [**start**](#variable-start)  <br> |












































## Detailed Description


A hit cannot always be refined the moment it arrives  the refine window reaches BACKWARDS and forwards, so some of it may not have been pushed yet  and a detection dropped because its window was incomplete is a lost burst. So a hit is queued here with the event fields acquisition supplied, refined when its window is reachable, and emitted when the burst has fully arrived. 


    
## Public Attributes Documentation




### variable anchor 

```C++
uint64_t dp_burst_capture_pending_t::anchor;
```



Coarse code epoch from the hit (stream-absolute). 


        

<hr>



### variable cn0\_dbhz 

```C++
double dp_burst_capture_pending_t::cn0_dbhz;
```



C/N0 estimate from the hit, dB-Hz. 
 


        

<hr>



### variable doppler\_hz 

```C++
double dp_burst_capture_pending_t::doppler_hz;
```



Signed coarse Doppler, Hz. 
 


        

<hr>



### variable doppler\_rate\_hz\_s 

```C++
double dp_burst_capture_pending_t::doppler_rate_hz_s;
```



Refine's winning rate hypothesis, Hz/s; valid once `refined` (doppler#2219). 
 


        

<hr>



### variable n\_phase 

```C++
uint32_t dp_burst_capture_pending_t::n_phase;
```



Entries used in `phase`. 
 


        

<hr>



### variable peak\_mag 

```C++
double dp_burst_capture_pending_t::peak_mag;
```



The hit's RAW CFAR peak. Two detections naming the same preamble keep the stronger, so a weak hit that merely arrived first cannot own the slot a real burst needs (doppler#1004). Deliberately not `test_stat`: that is peak/noise\_est, and the noise estimate is a mean over the surface, so a BARE preamble  which raises no floor  outscores a real burst whose payload does. The raw peak measures what the comparison actually means, how much preamble the frame holds. 
 


        

<hr>



### variable phase 

```C++
uint32_t dp_burst_capture_pending_t::phase[DP_BURST_CAPTURE_MAX_PHASES];
```



Distinct code phases (epoch mod period) among the detections merged into this burst, the anchor's first. Refine scores every one: at the edge of the native span a Zadoff-Chu preamble's detections split between the true phase and one u^-1 samples along its delay-Doppler ridge, and the stronger is not always the true one (doppler#1519). 
 


        

<hr>



### variable refined 

```C++
int dp_burst_capture_pending_t::refined;
```



Non-zero once `start` is known. 
 


        

<hr>



### variable shadowed 

```C++
int dp_burst_capture_pending_t::shadowed;
```



Inside the span of a window already EMITTED. Held rather than dropped, because whether that window was a burst is a consumer's verdict (a CRC), not this object's: [**dp\_burst\_capture\_release()**](burst__capture__core_8h.md#function-dp_burst_capture_release) gives the span back, and the next push() drops whatever is still shadowed (doppler#1181). 
 


        

<hr>



### variable start 

```C++
uint64_t dp_burst_capture_pending_t::start;
```



Refined preamble start; valid once `refined`. 
 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/burst_capture/burst_capture_core.h`

