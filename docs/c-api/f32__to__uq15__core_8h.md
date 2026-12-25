

# File f32\_to\_uq15\_core.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**f32\_to\_uq15**](dir_8d86eabfdce5eb918e7f78782ceed683.md) **>** [**f32\_to\_uq15\_core.h**](f32__to__uq15__core_8h.md)

[Go to the source code of this file](f32__to__uq15__core_8h_source.md)

_Scale-and-saturate float-to-UQ15 (offset-binary uint16) converter._ [More...](#detailed-description)

* `#include "doppler/clib_common.h"`
* `#include "doppler/dp_state.h"`
* `#include "doppler/jm_perf.h"`
* `#include <math.h>`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_f32\_to\_uq15\_state\_t**](structdp__f32__to__uq15__state__t.md) <br>_F32ToUQ15 state._  |






















## Public Functions

| Type | Name |
| ---: | :--- |
|  [**dp\_f32\_to\_uq15\_state\_t**](structdp__f32__to__uq15__state__t.md) \* | [**dp\_f32\_to\_uq15\_create**](#function-dp_f32_to_uq15_create) (float scale) <br>_Create a f32\_to\_uq15 instance._  |
|  void | [**dp\_f32\_to\_uq15\_destroy**](#function-dp_f32_to_uq15_destroy) ([**dp\_f32\_to\_uq15\_state\_t**](structdp__f32__to__uq15__state__t.md) \* state) <br>_Destroy a f32\_to\_uq15 instance and release all memory._  |
|  void | [**dp\_f32\_to\_uq15\_get\_state**](#function-dp_f32_to_uq15_get_state) (const [**dp\_f32\_to\_uq15\_state\_t**](structdp__f32__to__uq15__state__t.md) \* state, void \* blob) <br>_Serialize the converter (scale and clip flag) into_ `blob` _._ |
|  void | [**dp\_f32\_to\_uq15\_reset**](#function-dp_f32_to_uq15_reset) ([**dp\_f32\_to\_uq15\_state\_t**](structdp__f32__to__uq15__state__t.md) \* state) <br>_Clear the sticky clip flag, starting a fresh saturation history._  |
|  int | [**dp\_f32\_to\_uq15\_set\_state**](#function-dp_f32_to_uq15_set_state) ([**dp\_f32\_to\_uq15\_state\_t**](structdp__f32__to__uq15__state__t.md) \* state, const void \* blob) <br>_Restore the converter from a blob made by_ [_**dp\_f32\_to\_uq15\_get\_state()**_](f32__to__uq15__core_8h.md#function-dp_f32_to_uq15_get_state) _._ |
|  size\_t | [**dp\_f32\_to\_uq15\_state\_bytes**](#function-dp_f32_to_uq15_state_bytes) (const [**dp\_f32\_to\_uq15\_state\_t**](structdp__f32__to__uq15__state__t.md) \* state) <br>_Size in bytes of the blob_ [_**dp\_f32\_to\_uq15\_get\_state()**_](f32__to__uq15__core_8h.md#function-dp_f32_to_uq15_get_state) _writes._ |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) [**JM\_HOT**](jm__perf_8h.md#define-jm_hot) uint16\_t | [**dp\_f32\_to\_uq15\_step**](#function-dp_f32_to_uq15_step) ([**dp\_f32\_to\_uq15\_state\_t**](structdp__f32__to__uq15__state__t.md) \* state, float x) <br>_Scale one float sample to an offset-binary UQ15 uint16 code._  |
|  void | [**dp\_f32\_to\_uq15\_steps**](#function-dp_f32_to_uq15_steps) ([**dp\_f32\_to\_uq15\_state\_t**](structdp__f32__to__uq15__state__t.md) \* state, const float \* input, uint16\_t \* output, size\_t n) <br>_Process a block of float samples to UQ15 uint16._  |



























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_F32\_TO\_UQ15\_STATE\_MAGIC**](f32__to__uq15__core_8h.md#define-dp_f32_to_uq15_state_magic)  `[**DP\_FOURCC**](dp__state_8h.md#define-dp_fourcc) ('F','U','1','5')`<br>_Blob magic ("FU15") that_ [_**dp\_f32\_to\_uq15\_set\_state()**_](f32__to__uq15__core_8h.md#function-dp_f32_to_uq15_set_state) _requires._ |
| define  | [**DP\_F32\_TO\_UQ15\_STATE\_VERSION**](f32__to__uq15__core_8h.md#define-dp_f32_to_uq15_state_version)  `1u`<br>_Blob layout version; a blob of any other version is rejected._  |

## Detailed Description


Converts a normalised float sample to offset-binary uint16 (UQ15 format). The Q15 quantised value is biased by +32768 so that the full unsigned range maps to the signed float domain: -1.0 → uint16 0 (0x0000) 0.0 → uint16 32768 (0x8000) +1.0 → uint16 65535 (0xFFFF)


Encoding: 
```C++
v_Q15 = clamp(round(x * scale), -32768, 32767)
u     = (uint16_t)((int32_t)v_Q15 + 32768)
```



This is the unsigned wire format used by some DAC and file-format conventions that cannot represent negative integer values. UQ15ToF32 performs the exact inverse. A sticky `clipped` flag is raised on saturation and cleared only by reset().


Lifecycle: create -&gt; (step / steps / reset)\* -&gt; destroy



```C++
>>> from doppler.cvt import F32ToUQ15
>>> import numpy as np
>>> obj = F32ToUQ15(scale=32768.0)
>>> obj.step(0.0)
32768
>>> obj.step(-1.0)
0
>>> obj.clipped
False
>>> obj.step(1.0)
65535
>>> obj.clipped
True
>>> obj.reset()
>>> x = np.array([-1.0, 0.0, 1.0], dtype=np.float32)
>>> obj.steps(x).tolist()
[0, 32768, 65535]
```
 


    
## Public Functions Documentation




### function dp\_f32\_to\_uq15\_create 

_Create a f32\_to\_uq15 instance._ 
```C++
dp_f32_to_uq15_state_t * dp_f32_to_uq15_create (
    float scale
) 
```



Stores `scale` and initialises the sticky `clipped` flag to 0.




**Parameters:**


* `scale` Multiply factor applied before quantisation and saturation (default: 32768.0f). Use 32768.0 to convert normalised `[-1, +1]` floats to the full UQ15 range `[0, 65535]`. Must be positive and finite; NULL otherwise. 



**Returns:**

Heap-allocated state, or NULL on invalid args or allocation failure. 




**Note:**

Caller must call [**dp\_f32\_to\_uq15\_destroy()**](f32__to__uq15__core_8h.md#function-dp_f32_to_uq15_destroy) when done. 





        

<hr>



### function dp\_f32\_to\_uq15\_destroy 

_Destroy a f32\_to\_uq15 instance and release all memory._ 
```C++
void dp_f32_to_uq15_destroy (
    dp_f32_to_uq15_state_t * state
) 
```





**Parameters:**


* `state` May be NULL. 




        

<hr>



### function dp\_f32\_to\_uq15\_get\_state 

_Serialize the converter (scale and clip flag) into_ `blob` _._
```C++
void dp_f32_to_uq15_get_state (
    const dp_f32_to_uq15_state_t * state,
    void * blob
) 
```





**Parameters:**


* `state` Instance to snapshot; not modified. 
* `blob` Caller buffer of at least [**dp\_f32\_to\_uq15\_state\_bytes()**](f32__to__uq15__core_8h.md#function-dp_f32_to_uq15_state_bytes) bytes. 




        

<hr>



### function dp\_f32\_to\_uq15\_reset 

_Clear the sticky clip flag, starting a fresh saturation history._ 
```C++
void dp_f32_to_uq15_reset (
    dp_f32_to_uq15_state_t * state
) 
```



Zeroes `clipped` so a subsequent clipped query reflects only samples seen after this call; `scale` is preserved. Call it at a buffer or segment boundary so a saturation on one block does not leak into the next.




**Parameters:**


* `state` Must be non-NULL.


```C++
>>> from doppler.cvt import F32ToUQ15
>>> c = F32ToUQ15()
>>> c.step(2.0)       # out of range -> saturates 0xFFFF, latches
65535
>>> c.reset()            # forget the clip history
>>> c.clipped
False
```
 


        

<hr>



### function dp\_f32\_to\_uq15\_set\_state 

_Restore the converter from a blob made by_ [_**dp\_f32\_to\_uq15\_get\_state()**_](f32__to__uq15__core_8h.md#function-dp_f32_to_uq15_get_state) _._
```C++
int dp_f32_to_uq15_set_state (
    dp_f32_to_uq15_state_t * state,
    const void * blob
) 
```



The whole struct is copied, so the blob's `scale` replaces the one this instance was created with.




**Parameters:**


* `state` Instance to overwrite. 
* `blob` Blob to restore from; its envelope (magic, version, endianness, size) is validated before anything is copied. 



**Returns:**

DP\_OK on success; DP\_ERR\_INVALID if the envelope does not match, in which case `state` is left unchanged. 





        

<hr>



### function dp\_f32\_to\_uq15\_state\_bytes 

_Size in bytes of the blob_ [_**dp\_f32\_to\_uq15\_get\_state()**_](f32__to__uq15__core_8h.md#function-dp_f32_to_uq15_get_state) _writes._
```C++
size_t dp_f32_to_uq15_state_bytes (
    const dp_f32_to_uq15_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL (its contents do not affect the size). 



**Returns:**

sizeof(dp\_state\_hdr\_t) + sizeof(dp\_f32\_to\_uq15\_state\_t). 





        

<hr>



### function dp\_f32\_to\_uq15\_step 

_Scale one float sample to an offset-binary UQ15 uint16 code._ 
```C++
JM_FORCEINLINE  JM_HOT uint16_t dp_f32_to_uq15_step (
    dp_f32_to_uq15_state_t * state,
    float x
) 
```



Computes `round(x * scale)`, clamps to `[-32768, 32767]`, then adds the 32768 offset-binary bias so the signed float domain maps onto the full unsigned uint16 range. Latches the sticky `clipped` flag if the scaled value saturated before clamping. Suits DAC and file formats that store only unsigned integers.


A NaN input counts as clipped: it latches `clipped` and returns the negative full-scale code, 0 (offset-binary -32768).




**Parameters:**


* `state` Must be non-NULL. 
* `x` Input sample, normally a normalised float in `[-1, +1]`. 



**Returns:**

Offset-binary uint16 in `[0, 65535]`: -1.0 -&gt; 0, 0.0 -&gt; 32768, +1.0 -&gt; 65535.



```C++
>>> from doppler.cvt import F32ToUQ15
>>> c = F32ToUQ15(scale=32768.0)
>>> c.step(0.0)          # midscale maps to the offset-binary bias
32768
>>> c.step(-1.0)         # full-negative maps to code 0
0
```
 


        

<hr>



### function dp\_f32\_to\_uq15\_steps 

_Process a block of float samples to UQ15 uint16._ 
```C++
void dp_f32_to_uq15_steps (
    dp_f32_to_uq15_state_t * state,
    const float * input,
    uint16_t * output,
    size_t n
) 
```



Applies step() to every element. The `clipped` flag is updated cumulatively across the block. The C function writes into the caller's `output`, which must be non-NULL; the Python binding allocates a fresh array when no output array is passed.




**Parameters:**


* `state` Must be non-NULL. 
* `input` Input float32 array; must contain at least `n` elements. 
* `output` Output uint16 offset-binary array; must contain at least `n` elements. 
* `n` Number of samples to process.


```C++
>>> from doppler.cvt import F32ToUQ15
>>> import numpy as np
>>> F32ToUQ15().steps(
...     np.array([-1.0, 0.0, 0.999], dtype=np.float32)).tolist()
[0, 32768, 65503]
```
 


        

<hr>
## Macro Definition Documentation





### define DP\_F32\_TO\_UQ15\_STATE\_MAGIC 

_Blob magic ("FU15") that_ [_**dp\_f32\_to\_uq15\_set\_state()**_](f32__to__uq15__core_8h.md#function-dp_f32_to_uq15_set_state) _requires._
```C++
#define DP_F32_TO_UQ15_STATE_MAGIC `DP_FOURCC ('F','U','1','5')`
```




<hr>



### define DP\_F32\_TO\_UQ15\_STATE\_VERSION 

_Blob layout version; a blob of any other version is rejected._ 
```C++
#define DP_F32_TO_UQ15_STATE_VERSION `1u`
```




<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/f32_to_uq15/f32_to_uq15_core.h`

