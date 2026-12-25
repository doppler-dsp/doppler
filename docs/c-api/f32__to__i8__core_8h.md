

# File f32\_to\_i8\_core.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**f32\_to\_i8**](dir_ed78fc1c59eed5a28e12ccfcd3b5d37e.md) **>** [**f32\_to\_i8\_core.h**](f32__to__i8__core_8h.md)

[Go to the source code of this file](f32__to__i8__core_8h_source.md)

_Scale-and-saturate float-to-int8 converter._ [More...](#detailed-description)

* `#include "doppler/clib_common.h"`
* `#include "doppler/dp_state.h"`
* `#include "doppler/jm_perf.h"`
* `#include <math.h>`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_f32\_to\_i8\_state\_t**](structdp__f32__to__i8__state__t.md) <br>_F32ToI8 state._  |






















## Public Functions

| Type | Name |
| ---: | :--- |
|  [**dp\_f32\_to\_i8\_state\_t**](structdp__f32__to__i8__state__t.md) \* | [**dp\_f32\_to\_i8\_create**](#function-dp_f32_to_i8_create) (float scale) <br>_Create a f32\_to\_i8 instance._  |
|  void | [**dp\_f32\_to\_i8\_destroy**](#function-dp_f32_to_i8_destroy) ([**dp\_f32\_to\_i8\_state\_t**](structdp__f32__to__i8__state__t.md) \* state) <br>_Destroy a f32\_to\_i8 instance and release all memory._  |
|  void | [**dp\_f32\_to\_i8\_get\_state**](#function-dp_f32_to_i8_get_state) (const [**dp\_f32\_to\_i8\_state\_t**](structdp__f32__to__i8__state__t.md) \* state, void \* blob) <br>_Serialize the full state (scale and sticky clip flag)._  |
|  void | [**dp\_f32\_to\_i8\_reset**](#function-dp_f32_to_i8_reset) ([**dp\_f32\_to\_i8\_state\_t**](structdp__f32__to__i8__state__t.md) \* state) <br>_Clear the sticky clip flag, starting a fresh saturation history._  |
|  int | [**dp\_f32\_to\_i8\_set\_state**](#function-dp_f32_to_i8_set_state) ([**dp\_f32\_to\_i8\_state\_t**](structdp__f32__to__i8__state__t.md) \* state, const void \* blob) <br>_Restore a state blob written by_ [_**dp\_f32\_to\_i8\_get\_state()**_](f32__to__i8__core_8h.md#function-dp_f32_to_i8_get_state) _._ |
|  size\_t | [**dp\_f32\_to\_i8\_state\_bytes**](#function-dp_f32_to_i8_state_bytes) (const [**dp\_f32\_to\_i8\_state\_t**](structdp__f32__to__i8__state__t.md) \* state) <br>_Size in bytes of this instance's serialized state blob._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) [**JM\_HOT**](jm__perf_8h.md#define-jm_hot) int8\_t | [**dp\_f32\_to\_i8\_step**](#function-dp_f32_to_i8_step) ([**dp\_f32\_to\_i8\_state\_t**](structdp__f32__to__i8__state__t.md) \* state, float x) <br>_Scale one float sample by_ `scale` _, round, and saturate to int8._ |
|  void | [**dp\_f32\_to\_i8\_steps**](#function-dp_f32_to_i8_steps) ([**dp\_f32\_to\_i8\_state\_t**](structdp__f32__to__i8__state__t.md) \* state, const float \* input, int8\_t \* output, size\_t n) <br>_Process a block of float samples to int8._  |



























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_F32\_TO\_I8\_STATE\_MAGIC**](f32__to__i8__core_8h.md#define-dp_f32_to_i8_state_magic)  `[**DP\_FOURCC**](dp__state_8h.md#define-dp_fourcc) ('F','2','\_','8')`<br> |
| define  | [**DP\_F32\_TO\_I8\_STATE\_VERSION**](f32__to__i8__core_8h.md#define-dp_f32_to_i8_state_version)  `1u`<br> |

## Detailed Description


Multiplies the input by `scale`, rounds to the nearest integer, and saturates (clamps) the result to the int8 range `[-128, 127]`. The default scale of 128.0 maps a normalised `[-1, +1]` float to the full 8-bit integer range, making it the exact counterpart of I8ToF32. A sticky `clipped` flag is raised on any sample that saturates and is cleared only by reset().


The full scale is 2^7, not 127: the code grid a converter actually has is 2^8 equally spaced steps of 1/2^7, so scaling by 2^7 maps the normalised range onto that grid exactly and a dyadic input round-trips with no error. An input of exactly +1.0 lands on 128, one past INT8\_MAX by construction, and saturating it is what this mapping means rather than a failure of it.


Lifecycle: create -&gt; (step / steps / reset)\* -&gt; destroy



```C++
>>> from doppler.cvt import F32ToI8
>>> import numpy as np
>>> obj = F32ToI8(scale=128.0)
>>> obj.step(0.5)
64
>>> obj.step(-1.0)
-128
>>> obj.clipped
False
>>> obj.step(1.0)
127
>>> obj.clipped
True
>>> obj.reset()
>>> obj.clipped
False
>>> x = np.array([0.5, -0.5, 1.0], dtype=np.float32)
>>> obj.steps(x).tolist()
[64, -64, 127]
```
 


    
## Public Functions Documentation




### function dp\_f32\_to\_i8\_create 

_Create a f32\_to\_i8 instance._ 
```C++
dp_f32_to_i8_state_t * dp_f32_to_i8_create (
    float scale
) 
```



Allocates state and stores `scale`. The `clipped` flag is initialised to 0. Returns NULL for a scale that is not positive and finite, which is the only failure a caller can cause; the allocation itself aborts on exhaustion (dp\_xcalloc) rather than handing back an unwind path no test can reach.




**Parameters:**


* `scale` Multiply factor applied before rounding and saturation (default: 128.0f). Use 128.0 to convert a normalised `[-1, +1]` signal to the full 8-bit range. 



**Returns:**

Heap-allocated state, or NULL if `scale` is not positive and finite (zero, negative, NaN or infinite). 




**Note:**

Caller must call [**dp\_f32\_to\_i8\_destroy()**](f32__to__i8__core_8h.md#function-dp_f32_to_i8_destroy) when done. 





        

<hr>



### function dp\_f32\_to\_i8\_destroy 

_Destroy a f32\_to\_i8 instance and release all memory._ 
```C++
void dp_f32_to_i8_destroy (
    dp_f32_to_i8_state_t * state
) 
```





**Parameters:**


* `state` Instance from [**dp\_f32\_to\_i8\_create()**](f32__to__i8__core_8h.md#function-dp_f32_to_i8_create); may be NULL (no-op). 




        

<hr>



### function dp\_f32\_to\_i8\_get\_state 

_Serialize the full state (scale and sticky clip flag)._ 
```C++
void dp_f32_to_i8_get_state (
    const dp_f32_to_i8_state_t * state,
    void * blob
) 
```





**Parameters:**


* `state` Instance to snapshot; non-NULL. 
* `blob` Destination of at least [**dp\_f32\_to\_i8\_state\_bytes()**](f32__to__i8__core_8h.md#function-dp_f32_to_i8_state_bytes) bytes. 




        

<hr>



### function dp\_f32\_to\_i8\_reset 

_Clear the sticky clip flag, starting a fresh saturation history._ 
```C++
void dp_f32_to_i8_reset (
    dp_f32_to_i8_state_t * state
) 
```



Zeroes `clipped` so a subsequent clipped query reflects only samples seen after this call; `scale` is preserved. Call it at a buffer or segment boundary so a saturation on one block does not leak into the next.




**Parameters:**


* `state` Must be non-NULL.


```C++
>>> from doppler.cvt import F32ToI8
>>> c = F32ToI8()
>>> c.step(9.0)          # out of range -> saturates, latches clipped
127
>>> c.reset()            # forget the clip history
>>> c.clipped
False
```
 


        

<hr>



### function dp\_f32\_to\_i8\_set\_state 

_Restore a state blob written by_ [_**dp\_f32\_to\_i8\_get\_state()**_](f32__to__i8__core_8h.md#function-dp_f32_to_i8_get_state) _._
```C++
int dp_f32_to_i8_set_state (
    dp_f32_to_i8_state_t * state,
    const void * blob
) 
```



Validates the envelope (magic, version, endianness, size) first and leaves `state` untouched on rejection. On success the whole struct, `scale` included, is overwritten.




**Parameters:**


* `state` Instance to overwrite; non-NULL. 
* `blob` Blob of [**dp\_f32\_to\_i8\_state\_bytes()**](f32__to__i8__core_8h.md#function-dp_f32_to_i8_state_bytes) bytes. 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID if the envelope does not match. 





        

<hr>



### function dp\_f32\_to\_i8\_state\_bytes 

_Size in bytes of this instance's serialized state blob._ 
```C++
size_t dp_f32_to_i8_state_bytes (
    const dp_f32_to_i8_state_t * state
) 
```



A fixed size: the 16-byte [**dp\_state\_hdr\_t**](structdp__state__hdr__t.md) envelope plus sizeof(dp\_f32\_to\_i8\_state\_t) (the whole struct is snapshotted).




**Parameters:**


* `state` Instance to size; not dereferenced. 



**Returns:**

Blob size in bytes; allocate this much for [**dp\_f32\_to\_i8\_get\_state()**](f32__to__i8__core_8h.md#function-dp_f32_to_i8_get_state). 





        

<hr>



### function dp\_f32\_to\_i8\_step 

_Scale one float sample by_ `scale` _, round, and saturate to int8._
```C++
JM_FORCEINLINE  JM_HOT int8_t dp_f32_to_i8_step (
    dp_f32_to_i8_state_t * state,
    float x
) 
```



Computes `round(x * scale)`, clamps to the int8 range `[-128, 127]`, and latches the sticky `clipped` flag if the scaled value fell outside that range before clamping (and before rounding, so 127.3 latches it even though it would round to 127). At the default scale of 128 a normalised `[-1, +1]` input maps to the full 8-bit code range.


A NaN input counts as clipped: it latches `clipped` and returns the negative full-scale code, -128.




**Parameters:**


* `state` Instance to update (clip flag); must be non-NULL. 
* `x` Input sample, normally a normalised float in `[-1, +1]`. 



**Returns:**

Saturated int8 code in `[-128, 127]`.



```C++
>>> from doppler.cvt import F32ToI8
>>> c = F32ToI8(scale=128.0)    # normalised float -> full-scale int8
>>> c.step(0.5)                 # 0.5 * 128
64
>>> c.step(2.0)                 # beyond +1.0 -> saturates to max
127
>>> c.clipped                   # sticky flag latched by the clip
True
```
 


        

<hr>



### function dp\_f32\_to\_i8\_steps 

_Process a block of float samples to int8._ 
```C++
void dp_f32_to_i8_steps (
    dp_f32_to_i8_state_t * state,
    const float * input,
    int8_t * output,
    size_t n
) 
```



Applies step() to every element. The `clipped` flag is updated cumulatively across the block — a single saturating sample raises it for the entire call. The C function writes into `output` and never allocates; the Python binding allocates the output array when its optional `out` is omitted.




**Parameters:**


* `state` Instance to update (clip flag); must be non-NULL. 
* `input` Input float32 array; must contain at least `n` elements. 
* `output` Output int8 array; must hold at least `n` elements and must be non-NULL. 
* `n` Number of samples to process (0 is a no-op).


```C++
>>> from doppler.cvt import F32ToI8
>>> import numpy as np
>>> x = np.array([0.0, 0.5, -1.0, 0.99], dtype=np.float32)
>>> F32ToI8().steps(x).tolist()   # scale=128 -> full-scale int8
[0, 64, -128, 127]
```
 


        

<hr>
## Macro Definition Documentation





### define DP\_F32\_TO\_I8\_STATE\_MAGIC 

```C++
#define DP_F32_TO_I8_STATE_MAGIC `DP_FOURCC ('F','2','_','8')`
```



FourCC type tag ("F2\_8") stamped in every F32ToI8 state blob. 


        

<hr>



### define DP\_F32\_TO\_I8\_STATE\_VERSION 

```C++
#define DP_F32_TO_I8_STATE_VERSION `1u`
```



F32ToI8 state blob format version; another version is rejected. 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/f32_to_i8/f32_to_i8_core.h`

