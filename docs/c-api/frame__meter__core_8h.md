

# File frame\_meter\_core.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**frame\_meter**](dir_ea37d4cf1a6c64bbd4d366fb73a4d95d.md) **>** [**frame\_meter\_core.h**](frame__meter__core_8h.md)

[Go to the source code of this file](frame__meter__core_8h_source.md)

_Frame outcomes accumulated across a record: FER, and sync detection._ [More...](#detailed-description)

* `#include "doppler/ber/ber_core.h"`
* `#include "doppler/dp_state.h"`
* `#include <stddef.h>`
* `#include <stdint.h>`
* `#include "doppler/detection/detection_core.h"`
* `#include "doppler/ber_meter/ber_meter_core.h"`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_frame\_meter\_state\_t**](structdp__frame__meter__state__t.md) <br>_Frame-outcome accumulator. Allocate with_ [_**dp\_frame\_meter\_create()**_](frame__meter__core_8h.md#function-dp_frame_meter_create) _._ |






















## Public Functions

| Type | Name |
| ---: | :--- |
|  void | [**dp\_frame\_meter\_add**](#function-dp_frame_meter_add) ([**dp\_frame\_meter\_state\_t**](structdp__frame__meter__state__t.md) \* state, int sync\_ok, int crc) <br>_Record one frame's outcome._  |
|  [**dp\_frame\_meter\_state\_t**](structdp__frame__meter__state__t.md) \* | [**dp\_frame\_meter\_create**](#function-dp_frame_meter_create) (size\_t target\_errors, double conf) <br>_Create an accumulator._  |
|  void | [**dp\_frame\_meter\_destroy**](#function-dp_frame_meter_destroy) ([**dp\_frame\_meter\_state\_t**](structdp__frame__meter__state__t.md) \* state) <br>_Release the meter._  |
|  [**dp\_rate\_interval\_t**](structdp__rate__interval__t.md) | [**dp\_frame\_meter\_fer**](#function-dp_frame_meter_fer) (const [**dp\_frame\_meter\_state\_t**](structdp__frame__meter__state__t.md) \* state) <br>_Frame error rate with its exact interval._  |
|  size\_t | [**dp\_frame\_meter\_get\_crc\_passed**](#function-dp_frame_meter_get_crc_passed) (const [**dp\_frame\_meter\_state\_t**](structdp__frame__meter__state__t.md) \* state) <br>_Frames whose CRC checked._  |
|  int | [**dp\_frame\_meter\_get\_enough**](#function-dp_frame_meter_get_enough) (const [**dp\_frame\_meter\_state\_t**](structdp__frame__meter__state__t.md) \* state) <br>_Non-zero once_ `target_errors` _frame errors have accumulated._ |
|  size\_t | [**dp\_frame\_meter\_get\_errors**](#function-dp_frame_meter_get_errors) (const [**dp\_frame\_meter\_state\_t**](structdp__frame__meter__state__t.md) \* state) <br>_Frames not delivered: no sync, or a failed CRC._  |
|  size\_t | [**dp\_frame\_meter\_get\_frames**](#function-dp_frame_meter_get_frames) (const [**dp\_frame\_meter\_state\_t**](structdp__frame__meter__state__t.md) \* state) <br>_Frames attempted._  |
|  void | [**dp\_frame\_meter\_get\_state**](#function-dp_frame_meter_get_state) (const [**dp\_frame\_meter\_state\_t**](structdp__frame__meter__state__t.md) \* state, void \* blob) <br>_Serialize the running counters into_ `blob` _._ |
|  size\_t | [**dp\_frame\_meter\_get\_sync\_detected**](#function-dp_frame_meter_get_sync_detected) (const [**dp\_frame\_meter\_state\_t**](structdp__frame__meter__state__t.md) \* state) <br>_Frames whose sync word was detected._  |
|  void | [**dp\_frame\_meter\_reset**](#function-dp_frame_meter_reset) ([**dp\_frame\_meter\_state\_t**](structdp__frame__meter__state__t.md) \* state) <br>_Clear every counter; the configuration is untouched._  |
|  int | [**dp\_frame\_meter\_set\_state**](#function-dp_frame_meter_set_state) ([**dp\_frame\_meter\_state\_t**](structdp__frame__meter__state__t.md) \* state, const void \* blob) <br>_Restore the four running counters from_ `blob` _._ |
|  size\_t | [**dp\_frame\_meter\_state\_bytes**](#function-dp_frame_meter_state_bytes) (const [**dp\_frame\_meter\_state\_t**](structdp__frame__meter__state__t.md) \* state) <br>_Serialized-state byte size._  |
|  [**dp\_rate\_interval\_t**](structdp__rate__interval__t.md) | [**dp\_frame\_meter\_sync\_miss**](#function-dp_frame_meter_sync_miss) (const [**dp\_frame\_meter\_state\_t**](structdp__frame__meter__state__t.md) \* state) <br>_Sync MISS rate with its exact interval._  |



























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_FRAME\_METER\_STATE\_MAGIC**](frame__meter__core_8h.md#define-dp_frame_meter_state_magic)  `[**DP\_FOURCC**](dp__state_8h.md#define-dp_fourcc) ('F', 'R', 'M', 'M')`<br>_Envelope magic ("FRMM") identifying a FrameMeter state blob._  |
| define  | [**DP\_FRAME\_METER\_STATE\_VERSION**](frame__meter__core_8h.md#define-dp_frame_meter_state_version)  `1u`<br>_Layout version of the FrameMeter state blob._  |

## Detailed Description


The fourth metric, and the only one that needs NO TRUTH and still catches a false lock. `ber_evm_db` and `snr_m2m4_db` need no truth either, and a stationary-but-wrong constellation reads clean on both — measured across orders in `test_mpsk_receiver_performance.py`, with the penalty SHRINKING as M rises. BER sees it but needs truth and a trustworthy alignment. A CRC-checked frame needs no payload truth at all: it either checks or it does not, and a false lock fails it. That makes a frame error rate the one metric usable on a real capture that still detects the failure this receiver family is most prone to.


### What a frame outcome is



Two independent things can go wrong, and collapsing them loses the diagnosis: the sync word may not be FOUND, or the frame may be found and fail its CRC. Both are frame errors — a frame you did not detect is a frame you did not deliver — but "the sync is too short at this Es/N0" and "the
demodulator is making bit errors" are different repairs, so both counts come back separately.


A frame carrying no CRC (`crc = -1`, which is exactly what `dp_wfm_frame_desc_crc_ok()` returns for one) counts as delivered when its sync was detected. Counting it as an error instead would make every unprotected frame fail, which is a measurement of the frame format rather than the receiver.



### The stopping rule is the ERROR count, and that is not decoration



`dp_ber_confidence()` is the exact Gamma/chi-square interval for INVERSE BINOMIAL sampling — fix the errors, let the trial count fall out. Its relative standard error is `1/sqrt(r)`, a function of the error count ALONE, which is why a run stopped on errors gives a consistent measurement and one stopped on a fixed count does not. This meter therefore uses the same rule as `ber_meter`, exposes the same `enough` read-back, and hands the same interval back. **Reusing that interval under a fixed-frame-count stopping rule would be the wrong sampling model**: that one is binomial, and its interval is `dp_det_rate_interval()` (`doppler.detection`).



### When &lt;tt&gt;FrameReader&lt;/tt&gt; does it for you



To read frames from a stream and get their error rate, use `doppler.wfm.FrameReader`: it holds one of these meters and fills it. Use the meter itself when you find and check frames your own way, or when you know what was sent and want the frames never found counted too.




**See also:** docs/design/rx-test.md section 2.5 




    
## Public Functions Documentation




### function dp\_frame\_meter\_add 

_Record one frame's outcome._ 
```C++
void dp_frame_meter_add (
    dp_frame_meter_state_t * state,
    int sync_ok,
    int crc
) 
```





**Parameters:**


* `state` the meter. 
* `sync_ok` non-zero when the frame's sync word was detected. Pass the detector's own decision — `dp_ber_align_t::ok`, or `burst_demod`'s frame\_offset validity — never a threshold applied afterwards to a statistic. 
* `crc` `dp_wfm_frame_desc_crc_ok()`'s return, passed straight through: 1 pass, 0 fail, -1 the frame carries no CRC. From a dp\_wfm\_frame\_check\_t: `passed` when `units` is not 0, else -1.

A frame counts as an error when its sync was not detected, or when it was and the CRC failed. With `crc = -1` a detected frame counts as delivered, because nothing about it can be checked.



```C++
>>> from doppler.ber import FrameMeter
>>> met = FrameMeter(target_errors=10)
>>> met.add(1, 1)    # found, and it checked
>>> met.add(1, 0)    # found, and the CRC failed
>>> met.add(0, 0)    # never found: still a frame you did not deliver
>>> met.add(1, -1)   # found, no CRC: delivered but not CHECKED
>>> met.frames, met.sync_detected, met.crc_passed, met.errors
(4, 3, 1, 2)
```
 


        

<hr>



### function dp\_frame\_meter\_create 

_Create an accumulator._ 
```C++
dp_frame_meter_state_t * dp_frame_meter_create (
    size_t target_errors,
    double conf
) 
```





**Parameters:**


* `target_errors` frame errors to accumulate before `enough`; 0 is taken as DP\_BER\_TARGET\_ERRORS. 
* `conf` confidence level in (0, 1); 0 is taken as DP\_BER\_CONF. 



**Returns:**

the meter (caller frees with [**dp\_frame\_meter\_destroy()**](frame__meter__core_8h.md#function-dp_frame_meter_destroy)), or NULL if `conf` is negative or &gt;= 1, or on allocation failure. 





        

<hr>



### function dp\_frame\_meter\_destroy 

_Release the meter._ 
```C++
void dp_frame_meter_destroy (
    dp_frame_meter_state_t * state
) 
```





**Parameters:**


* `state` the meter; may be NULL. 




        

<hr>



### function dp\_frame\_meter\_fer 

_Frame error rate with its exact interval._ 
```C++
dp_rate_interval_t dp_frame_meter_fer (
    const dp_frame_meter_state_t * state
) 
```



`dp_ber_confidence(errors, frames, conf)` — the same interval `ber_meter` reports, which is generic over trials and therefore applies to frames unchanged. Assert on `lo`, never on `p_hat`.




**Parameters:**


* `state` the meter. 



**Returns:**

the rate with its exact interval. 
```C++
>>> from doppler.ber import FrameMeter
>>> met = FrameMeter(target_errors=4)
>>> for i in range(20):
...     met.add(1, 0 if i % 5 == 0 else 1)
>>> met.enough
1
>>> fer = met.fer()
>>> round(fer.p_hat, 3), fer.lo < fer.p_hat < fer.hi
(0.158, True)
```
 





        

<hr>



### function dp\_frame\_meter\_get\_crc\_passed 

_Frames whose CRC checked._ 
```C++
size_t dp_frame_meter_get_crc_passed (
    const dp_frame_meter_state_t * state
) 
```





**Parameters:**


* `state` the meter; must be non-NULL. 



**Returns:**

count of detected frames with `crc` &gt; 0. A detected frame with no CRC (`crc` &lt; 0) is delivered but not counted here. 





        

<hr>



### function dp\_frame\_meter\_get\_enough 

_Non-zero once_ `target_errors` _frame errors have accumulated._
```C++
int dp_frame_meter_get_enough (
    const dp_frame_meter_state_t * state
) 
```



The stopping condition, so a caller loops records until the measurement has the precision it asked for rather than until a frame count someone guessed.




**Parameters:**


* `state` the meter; must be non-NULL. 



**Returns:**

1 when errors &gt;= target\_errors, else 0. 





        

<hr>



### function dp\_frame\_meter\_get\_errors 

_Frames not delivered: no sync, or a failed CRC._ 
```C++
size_t dp_frame_meter_get_errors (
    const dp_frame_meter_state_t * state
) 
```





**Parameters:**


* `state` the meter; must be non-NULL. 



**Returns:**

frame-error count, the numerator of [**dp\_frame\_meter\_fer()**](frame__meter__core_8h.md#function-dp_frame_meter_fer). 





        

<hr>



### function dp\_frame\_meter\_get\_frames 

_Frames attempted._ 
```C++
size_t dp_frame_meter_get_frames (
    const dp_frame_meter_state_t * state
) 
```





**Parameters:**


* `state` the meter; must be non-NULL. 



**Returns:**

every [**dp\_frame\_meter\_add()**](frame__meter__core_8h.md#function-dp_frame_meter_add) call since create/reset. 





        

<hr>



### function dp\_frame\_meter\_get\_state 

_Serialize the running counters into_ `blob` _._
```C++
void dp_frame_meter_get_state (
    const dp_frame_meter_state_t * state,
    void * blob
) 
```



Only frames, sync\_detected, crc\_passed and errors travel; the target and confidence are restored by create(), not carried.




**Parameters:**


* `state` the meter; must be non-NULL. 
* `blob` caller-owned buffer of at least [**dp\_frame\_meter\_state\_bytes()**](frame__meter__core_8h.md#function-dp_frame_meter_state_bytes) bytes. 




        

<hr>



### function dp\_frame\_meter\_get\_sync\_detected 

_Frames whose sync word was detected._ 
```C++
size_t dp_frame_meter_get_sync_detected (
    const dp_frame_meter_state_t * state
) 
```





**Parameters:**


* `state` the meter; must be non-NULL. 



**Returns:**

count of adds with a non-zero `sync_ok`. 





        

<hr>



### function dp\_frame\_meter\_reset 

_Clear every counter; the configuration is untouched._ 
```C++
void dp_frame_meter_reset (
    dp_frame_meter_state_t * state
) 
```



The target and the confidence level are what the caller asked for, so resetting the accumulation must not silently re-negotiate them. Use it between records, or to discard a run that turned out to be measuring the wrong thing.




**Parameters:**


* `state` the meter. 
```C++
>>> from doppler.ber import FrameMeter
>>> met = FrameMeter(target_errors=10)
>>> met.add(1, 0)
>>> met.frames, met.errors
(1, 1)
>>> met.reset()
>>> met.frames, met.errors
(0, 0)
```
 




        

<hr>



### function dp\_frame\_meter\_set\_state 

_Restore the four running counters from_ `blob` _._
```C++
int dp_frame_meter_set_state (
    dp_frame_meter_state_t * state,
    const void * blob
) 
```





**Parameters:**


* `state` the meter; must be non-NULL. Its configuration is kept. 
* `blob` a blob produced by [**dp\_frame\_meter\_get\_state()**](frame__meter__core_8h.md#function-dp_frame_meter_get_state). 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID if the blob is rejected (state then unchanged). 





        

<hr>



### function dp\_frame\_meter\_state\_bytes 

_Serialized-state byte size._ 
```C++
size_t dp_frame_meter_state_bytes (
    const dp_frame_meter_state_t * state
) 
```





**Parameters:**


* `state` the meter (the size does not depend on it). 



**Returns:**

envelope + four uint64 counters. 





        

<hr>



### function dp\_frame\_meter\_sync\_miss 

_Sync MISS rate with its exact interval._ 
```C++
dp_rate_interval_t dp_frame_meter_sync_miss (
    const dp_frame_meter_state_t * state
) 
```



Reported as a miss rate rather than a detection rate so it is an ERROR rate like every other number here, and so the same interval applies without reinterpretation. **This is what turns "is this sync word long
enough at this Es/N0" into a measurement** — `dp_ber_align_detect()` already returns `margin_db` and `runner_db` per attempt, and accumulating the decisions is what answers the question with a number.




**Parameters:**


* `state` the meter. 



**Returns:**

the miss rate with its exact interval. 
```C++
>>> from doppler.ber import FrameMeter
>>> met = FrameMeter()
>>> for i in range(50):
...     met.add(0 if i % 10 == 0 else 1, 1)
>>> met.frames, met.sync_detected
(50, 45)
>>> miss = met.sync_miss()
>>> round(miss.p_hat, 3), miss.hi > miss.p_hat
(0.082, True)
```
 





        

<hr>
## Macro Definition Documentation





### define DP\_FRAME\_METER\_STATE\_MAGIC 

_Envelope magic ("FRMM") identifying a FrameMeter state blob._ 
```C++
#define DP_FRAME_METER_STATE_MAGIC `DP_FOURCC ('F', 'R', 'M', 'M')`
```




<hr>



### define DP\_FRAME\_METER\_STATE\_VERSION 

_Layout version of the FrameMeter state blob._ 
```C++
#define DP_FRAME_METER_STATE_VERSION `1u`
```




<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/frame_meter/frame_meter_core.h`

