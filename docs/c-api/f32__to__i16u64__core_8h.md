

# File f32\_to\_i16u64\_core.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**f32\_to\_i16u64**](dir_9062d1e43f9eb10312d10225fea9c765.md) **>** [**f32\_to\_i16u64\_core.h**](f32__to__i16u64__core_8h.md)

[Go to the source code of this file](f32__to__i16u64__core_8h_source.md)

_Scale-and-saturate float to Q15-in-uint64 converter._ [More...](#detailed-description)

* `#include "doppler/clib_common.h"`
* `#include "doppler/dp_state.h"`
* `#include "doppler/jm_perf.h"`
* `#include <math.h>`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_f32\_to\_i16u64\_state\_t**](structdp__f32__to__i16u64__state__t.md) <br>_F32ToI16U64 state._  |






















## Public Functions

| Type | Name |
| ---: | :--- |
|  [**dp\_f32\_to\_i16u64\_state\_t**](structdp__f32__to__i16u64__state__t.md) \* | [**dp\_f32\_to\_i16u64\_create**](#function-dp_f32_to_i16u64_create) (float scale) <br>_Create a f32\_to\_i16u64 instance._  |
|  void | [**dp\_f32\_to\_i16u64\_destroy**](#function-dp_f32_to_i16u64_destroy) ([**dp\_f32\_to\_i16u64\_state\_t**](structdp__f32__to__i16u64__state__t.md) \* state) <br>_Destroy a f32\_to\_i16u64 instance and release all memory._  |
|  void | [**dp\_f32\_to\_i16u64\_get\_state**](#function-dp_f32_to_i16u64_get_state) (const [**dp\_f32\_to\_i16u64\_state\_t**](structdp__f32__to__i16u64__state__t.md) \* state, void \* blob) <br>_Serialize the state (scale and sticky clip flag) into_ `blob` _._ |
|  void | [**dp\_f32\_to\_i16u64\_reset**](#function-dp_f32_to_i16u64_reset) ([**dp\_f32\_to\_i16u64\_state\_t**](structdp__f32__to__i16u64__state__t.md) \* state) <br>_Clear the sticky clip flag, starting a fresh saturation history._  |
|  int | [**dp\_f32\_to\_i16u64\_set\_state**](#function-dp_f32_to_i16u64_set_state) ([**dp\_f32\_to\_i16u64\_state\_t**](structdp__f32__to__i16u64__state__t.md) \* state, const void \* blob) <br>_Restore a state previously written by_ [_**dp\_f32\_to\_i16u64\_get\_state()**_](f32__to__i16u64__core_8h.md#function-dp_f32_to_i16u64_get_state) _._ |
|  size\_t | [**dp\_f32\_to\_i16u64\_state\_bytes**](#function-dp_f32_to_i16u64_state_bytes) (const [**dp\_f32\_to\_i16u64\_state\_t**](structdp__f32__to__i16u64__state__t.md) \* state) <br>_Size of the serialized state blob._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) [**JM\_HOT**](jm__perf_8h.md#define-jm_hot) uint64\_t | [**dp\_f32\_to\_i16u64\_step**](#function-dp_f32_to_i16u64_step) ([**dp\_f32\_to\_i16u64\_state\_t**](structdp__f32__to__i16u64__state__t.md) \* state, float x) <br>_Scale one float sample to a saturated Q15 code packed in a uint64._  |
|  void | [**dp\_f32\_to\_i16u64\_steps**](#function-dp_f32_to_i16u64_steps) ([**dp\_f32\_to\_i16u64\_state\_t**](structdp__f32__to__i16u64__state__t.md) \* state, const float \* input, uint64\_t \* output, size\_t n) <br>_Process a block of float samples to Q15-in-uint64._  |



























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_F32\_TO\_I16U64\_STATE\_MAGIC**](f32__to__i16u64__core_8h.md#define-dp_f32_to_i16u64_state_magic)  `[**DP\_FOURCC**](dp__state_8h.md#define-dp_fourcc) ('F','U','6','4')`<br>_State-blob magic for F32ToI16U64 (FourCC "FU64")._  |
| define  | [**DP\_F32\_TO\_I16U64\_STATE\_VERSION**](f32__to__i16u64__core_8h.md#define-dp_f32_to_i16u64_state_version)  `1u`<br>_State-blob layout version for F32ToI16U64._  |

## Detailed Description


Identical semantics to F32ToI16U32 but the zero-extended Q15 result occupies the lower 16 bits of a uint64, providing 48 bits of upper headroom. This is the input format for the NCO's uint64 phase accumulator pipeline, where the upper bits carry phase increment headroom across accumulations.


input +1.0 → int16 32767 → uint64 0x0000000000007FFF input -1.0 → int16 -32768 → uint64 0x0000000000008000


The default scale of 32768.0 maps `[-1, +1]` float to Q15 range. A sticky `clipped` flag is raised on saturation and cleared only by reset().


Lifecycle: create -&gt; (step / steps / reset)\* -&gt; destroy



```C++
>>> from doppler.cvt import F32ToI16U64
>>> import numpy as np
>>> obj = F32ToI16U64(scale=32768.0)
>>> hex(obj.step(-1.0))
'0x8000'
>>> hex(obj.step(1.0))
'0x7fff'
>>> obj.step(0.0)
0
>>> x = np.array([-1.0, 0.0, 1.0], dtype=np.float32)
>>> obj.steps(x).tolist()
[32768, 0, 32767]
```
 


    
## Public Functions Documentation




### function dp\_f32\_to\_i16u64\_create 

_Create a f32\_to\_i16u64 instance._ 
```C++
dp_f32_to_i16u64_state_t * dp_f32_to_i16u64_create (
    float scale
) 
```



Stores `scale` and initialises the sticky `clipped` flag to 0.




**Parameters:**


* `scale` Multiply factor applied before quantisation and saturation (default: 32768.0f). Use 32768.0 to convert normalised `[-1, +1]` samples to Q15 packed into the low 16 bits of a uint64. Must be positive and finite. 



**Returns:**

Heap-allocated state, or NULL if `scale` is not positive and finite, or allocation fails. 




**Note:**

Caller must call [**dp\_f32\_to\_i16u64\_destroy()**](f32__to__i16u64__core_8h.md#function-dp_f32_to_i16u64_destroy) when done. 





        

<hr>



### function dp\_f32\_to\_i16u64\_destroy 

_Destroy a f32\_to\_i16u64 instance and release all memory._ 
```C++
void dp_f32_to_i16u64_destroy (
    dp_f32_to_i16u64_state_t * state
) 
```





**Parameters:**


* `state` May be NULL. 




        

<hr>



### function dp\_f32\_to\_i16u64\_get\_state 

_Serialize the state (scale and sticky clip flag) into_ `blob` _._
```C++
void dp_f32_to_i16u64_get_state (
    const dp_f32_to_i16u64_state_t * state,
    void * blob
) 
```





**Parameters:**


* `state` Must be non-NULL. 
* `blob` Caller-owned buffer of at least [**dp\_f32\_to\_i16u64\_state\_bytes()**](f32__to__i16u64__core_8h.md#function-dp_f32_to_i16u64_state_bytes) bytes. 




        

<hr>



### function dp\_f32\_to\_i16u64\_reset 

_Clear the sticky clip flag, starting a fresh saturation history._ 
```C++
void dp_f32_to_i16u64_reset (
    dp_f32_to_i16u64_state_t * state
) 
```



Zeroes `clipped` so a subsequent clipped query reflects only samples seen after this call; `scale` is preserved. Call it at a buffer or segment boundary so a saturation on one block does not leak into the next.




**Parameters:**


* `state` Must be non-NULL.


```C++
>>> from doppler.cvt import F32ToI16U64
>>> c = F32ToI16U64()
>>> c.step(5.0)          # out of range -> saturates, latches clipped
32767
>>> c.reset()            # forget the clip history
>>> c.clipped
False
```
 


        

<hr>



### function dp\_f32\_to\_i16u64\_set\_state 

_Restore a state previously written by_ [_**dp\_f32\_to\_i16u64\_get\_state()**_](f32__to__i16u64__core_8h.md#function-dp_f32_to_i16u64_get_state) _._
```C++
int dp_f32_to_i16u64_set_state (
    dp_f32_to_i16u64_state_t * state,
    const void * blob
) 
```



The envelope is validated first; on rejection `state` is left untouched. The blob carries `scale` too, so the restored instance takes the sender's scale.




**Parameters:**


* `state` Must be non-NULL. 
* `blob` Blob from [**dp\_f32\_to\_i16u64\_get\_state()**](f32__to__i16u64__core_8h.md#function-dp_f32_to_i16u64_get_state). 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID on a magic, version, endian or size mismatch. 





        

<hr>



### function dp\_f32\_to\_i16u64\_state\_bytes 

_Size of the serialized state blob._ 
```C++
size_t dp_f32_to_i16u64_state_bytes (
    const dp_f32_to_i16u64_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL (its contents do not affect the size). 



**Returns:**

Bytes: the [**dp\_state\_hdr\_t**](structdp__state__hdr__t.md) envelope plus the whole state struct. 





        

<hr>



### function dp\_f32\_to\_i16u64\_step 

_Scale one float sample to a saturated Q15 code packed in a uint64._ 
```C++
JM_FORCEINLINE  JM_HOT uint64_t dp_f32_to_i16u64_step (
    dp_f32_to_i16u64_state_t * state,
    float x
) 
```



Computes `round(x * scale)`, saturates to `[-32768, 32767]`, then zero-extends the 16-bit two's-complement pattern into the lower 16 bits of a uint64 (upper 48 bits are always zero — headroom for the NCO phase accumulator). Latches the sticky `clipped` flag on saturation.


A NaN input counts as clipped: it latches `clipped` and returns the negative full-scale code, -32768 (0x8000).




**Parameters:**


* `state` Must be non-NULL. 
* `x` Input sample, normally a normalised float in `[-1, +1]`. 



**Returns:**

Q15 code in the low 16 bits of a uint64; e.g. -32768 -&gt; 0x8000.



```C++
>>> from doppler.cvt import F32ToI16U64
>>> c = F32ToI16U64(scale=32768.0)
>>> c.step(0.5)              # 0.5 -> Q15 16384, upper 48 bits zero
16384
>>> hex(c.step(-1.0))        # -32768 as an unsigned low-16 pattern
'0x8000'
```
 


        

<hr>



### function dp\_f32\_to\_i16u64\_steps 

_Process a block of float samples to Q15-in-uint64._ 
```C++
void dp_f32_to_i16u64_steps (
    dp_f32_to_i16u64_state_t * state,
    const float * input,
    uint64_t * output,
    size_t n
) 
```



Applies step() to every element. The `clipped` flag is updated cumulatively across the block. In C, `output` must be non-NULL; the Python binding allocates a fresh array when no `out=` is passed.




**Parameters:**


* `state` Must be non-NULL. 
* `input` Input float32 array; must contain at least `n` elements. 
* `output` Output uint64 array; must contain at least `n` elements. 
* `n` Number of samples to process.


```C++
>>> from doppler.cvt import F32ToI16U64
>>> import numpy as np
>>> F32ToI16U64().steps(
...     np.array([0.0, 0.5], dtype=np.float32)).tolist()
[0, 16384]
```
 


        

<hr>
## Macro Definition Documentation





### define DP\_F32\_TO\_I16U64\_STATE\_MAGIC 

_State-blob magic for F32ToI16U64 (FourCC "FU64")._ 
```C++
#define DP_F32_TO_I16U64_STATE_MAGIC `DP_FOURCC ('F','U','6','4')`
```




<hr>



### define DP\_F32\_TO\_I16U64\_STATE\_VERSION 

_State-blob layout version for F32ToI16U64._ 
```C++
#define DP_F32_TO_I16U64_STATE_VERSION `1u`
```




<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/f32_to_i16u64/f32_to_i16u64_core.h`

