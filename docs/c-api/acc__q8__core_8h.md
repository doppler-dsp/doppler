

# File acc\_q8\_core.h



[**FileList**](files.md) **>** [**acc\_q8**](dir_ea0f50795da7b2248dba00cbaac7e694.md) **>** [**acc\_q8\_core.h**](acc__q8__core_8h.md)

[Go to the source code of this file](acc__q8__core_8h_source.md)

_AccQ8 — a running 32-bit integer accumulator for Q8 (int8\_t) samples. Internally sums each sample into a 32-bit accumulator, which can hold up to 2^24 maximum-magnitude Q8 samples before overflow. Use get() for a non-destructive read, or dump() to read-and-reset in one atomic call._ [More...](#detailed-description)

* `#include "doppler/clib_common.h"`
* `#include "doppler/jm_perf.h"`
* `#include "doppler/dp_state.h"`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_acc\_q8\_state\_t**](structdp__acc__q8__state__t.md) <br>_AccQ8 state._  |






















## Public Functions

| Type | Name |
| ---: | :--- |
|  [**dp\_acc\_q8\_state\_t**](structdp__acc__q8__state__t.md) \* | [**dp\_acc\_q8\_create**](#function-dp_acc_q8_create) (int32\_t acc) <br>_Allocate and initialise an AccQ8 accumulator. The accumulator starts at the supplied initial value and accepts Q8 (int8\_t) samples via step(), steps(), or madd(). The 32-bit internal register holds roughly 16 million max-magnitude samples; past int32 the signed overflow is undefined, so the caller must keep the sum in range._  |
|  void | [**dp\_acc\_q8\_destroy**](#function-dp_acc_q8_destroy) ([**dp\_acc\_q8\_state\_t**](structdp__acc__q8__state__t.md) \* state) <br>_Destroy an AccQ8 instance and release all memory. Safe to call with NULL._  |
|  int32\_t | [**dp\_acc\_q8\_dump**](#function-dp_acc_q8_dump) ([**dp\_acc\_q8\_state\_t**](structdp__acc__q8__state__t.md) \* state) <br>_Return the accumulated value and atomically reset it to zero. Avoids the need for a separate reset() call when processing a stream of non-overlapping blocks._  |
|  int32\_t | [**dp\_acc\_q8\_get**](#function-dp_acc_q8_get) ([**dp\_acc\_q8\_state\_t**](structdp__acc__q8__state__t.md) \* state) <br>_Return the current accumulated value without resetting it. Mirrors get\_acc() but exposed under the name used consistently across all Acc-family objects in the Python API._  |
|  int32\_t | [**dp\_acc\_q8\_get\_acc**](#function-dp_acc_q8_get_acc) (const [**dp\_acc\_q8\_state\_t**](structdp__acc__q8__state__t.md) \* state) <br>_Read the current accumulator value without modifying it. Permits repeated snapshots of the running sum mid-stream._  |
|  void | [**dp\_acc\_q8\_get\_state**](#function-dp_acc_q8_get_state) (const [**dp\_acc\_q8\_state\_t**](structdp__acc__q8__state__t.md) \* state, void \* blob) <br>_Serialize the accumulator into_ `blob` _(header + struct snapshot)._ |
|  void | [**dp\_acc\_q8\_madd**](#function-dp_acc_q8_madd) ([**dp\_acc\_q8\_state\_t**](structdp__acc__q8__state__t.md) \* state, const int8\_t \* a, size\_t a\_len, const int8\_t \* b, size\_t b\_len) <br>_Multiply-accumulate over the shorter of the two arrays. Computes acc += sum(_ `a[i]` _\*_`b[i]` _), widening int8\_t inputs to int32\_t before accumulation to prevent intermediate overflow._ |
|  void | [**dp\_acc\_q8\_reset**](#function-dp_acc_q8_reset) ([**dp\_acc\_q8\_state\_t**](structdp__acc__q8__state__t.md) \* state) <br>_Reset the accumulator to zero, mirroring the post-create state. Always resets to zero regardless of the original constructor value, so it is safe to call at the start of any new accumulation window._  |
|  void | [**dp\_acc\_q8\_set\_acc**](#function-dp_acc_q8_set_acc) ([**dp\_acc\_q8\_state\_t**](structdp__acc__q8__state__t.md) \* state, int32\_t val) <br>_Overwrite the accumulator with a new value. Useful for applying a bias before a new accumulation window, or for restoring a checkpointed accumulator state._  |
|  int | [**dp\_acc\_q8\_set\_state**](#function-dp_acc_q8_set_state) ([**dp\_acc\_q8\_state\_t**](structdp__acc__q8__state__t.md) \* state, const void \* blob) <br>_Restore the accumulator from a blob made by_ [_**dp\_acc\_q8\_get\_state()**_](acc__q8__core_8h.md#function-dp_acc_q8_get_state) _._ |
|  size\_t | [**dp\_acc\_q8\_state\_bytes**](#function-dp_acc_q8_state_bytes) (const [**dp\_acc\_q8\_state\_t**](structdp__acc__q8__state__t.md) \* state) <br>_Size in bytes of this object's state blob._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) [**JM\_HOT**](jm__perf_8h.md#define-jm_hot) void | [**dp\_acc\_q8\_step**](#function-dp_acc_q8_step) ([**dp\_acc\_q8\_state\_t**](structdp__acc__q8__state__t.md) \* state, int8\_t x) <br>_Accumulate one Q8 sample into the running total. The sample is sign-extended to 32 bits before addition so negative samples correctly subtract from the accumulator._  |
|  void | [**dp\_acc\_q8\_steps**](#function-dp_acc_q8_steps) ([**dp\_acc\_q8\_state\_t**](structdp__acc__q8__state__t.md) \* state, const int8\_t \* input, size\_t n) <br>_Accumulate a contiguous block of Q8 samples. Equivalent to calling step() n times; the single loop is more amenable to auto-vectorisation than repeated method calls._  |



























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_ACC\_Q8\_STATE\_MAGIC**](acc__q8__core_8h.md#define-dp_acc_q8_state_magic)  `[**DP\_FOURCC**](dp__state_8h.md#define-dp_fourcc) ('A', 'C', 'C', '8')`<br>_State-blob magic ('ACC8'); set\_state() rejects any other._  |
| define  | [**DP\_ACC\_Q8\_STATE\_VERSION**](acc__q8__core_8h.md#define-dp_acc_q8_state_version)  `1u`<br>_State-blob layout version; set\_state() rejects any other._  |

## Detailed Description


Lifecycle: create -&gt; `[step / steps / madd / reset]*` -&gt; `[get / dump]*` -&gt; destroy



```C++
>>> from doppler.arith import AccQ8
>>> obj = AccQ8(0)
>>> obj.get()
0
```
 


    
## Public Functions Documentation




### function dp\_acc\_q8\_create 

_Allocate and initialise an AccQ8 accumulator. The accumulator starts at the supplied initial value and accepts Q8 (int8\_t) samples via step(), steps(), or madd(). The 32-bit internal register holds roughly 16 million max-magnitude samples; past int32 the signed overflow is undefined, so the caller must keep the sum in range._ 
```C++
dp_acc_q8_state_t * dp_acc_q8_create (
    int32_t acc
) 
```





**Parameters:**


* `acc` Initial accumulator value (default: 0). 



**Returns:**

Heap-allocated state, or NULL on allocation failure. 




**Note:**

Caller must call [**dp\_acc\_q8\_destroy()**](acc__q8__core_8h.md#function-dp_acc_q8_destroy) when done.



```C++
>>> from doppler.arith import AccQ8
>>> obj = AccQ8(10)
>>> obj.get_acc()
10
```
 


        

<hr>



### function dp\_acc\_q8\_destroy 

_Destroy an AccQ8 instance and release all memory. Safe to call with NULL._ 
```C++
void dp_acc_q8_destroy (
    dp_acc_q8_state_t * state
) 
```





**Parameters:**


* `state` May be NULL.


```C++
>>> from doppler.arith import AccQ8
>>> obj = AccQ8(0)
>>> obj.destroy()
```
 


        

<hr>



### function dp\_acc\_q8\_dump 

_Return the accumulated value and atomically reset it to zero. Avoids the need for a separate reset() call when processing a stream of non-overlapping blocks._ 
```C++
int32_t dp_acc_q8_dump (
    dp_acc_q8_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

Accumulator value before the reset (int32\_t).



```C++
>>> from doppler.arith import AccQ8
>>> import numpy as np
>>> obj = AccQ8(0)
>>> obj.steps(np.array([1, 2, 3, 4, 5], dtype=np.int8))
>>> obj.dump()
15
>>> obj.get()
0
```
 


        

<hr>



### function dp\_acc\_q8\_get 

_Return the current accumulated value without resetting it. Mirrors get\_acc() but exposed under the name used consistently across all Acc-family objects in the Python API._ 
```C++
int32_t dp_acc_q8_get (
    dp_acc_q8_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

Current accumulator value (int32\_t).



```C++
>>> from doppler.arith import AccQ8
>>> import numpy as np
>>> obj = AccQ8(0)
>>> obj.steps(np.array([10, 20, 30], dtype=np.int8))
>>> obj.get()
60
```
 


        

<hr>



### function dp\_acc\_q8\_get\_acc 

_Read the current accumulator value without modifying it. Permits repeated snapshots of the running sum mid-stream._ 
```C++
int32_t dp_acc_q8_get_acc (
    const dp_acc_q8_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

Current accumulator value; the create() value before any step.



```C++
>>> from doppler.arith import AccQ8
>>> obj = AccQ8(0)
>>> obj.step(10)
>>> obj.get_acc()
10
```
 


        

<hr>



### function dp\_acc\_q8\_get\_state 

_Serialize the accumulator into_ `blob` _(header + struct snapshot)._
```C++
void dp_acc_q8_get_state (
    const dp_acc_q8_state_t * state,
    void * blob
) 
```





**Parameters:**


* `state` Must be non-NULL. 
* `blob` Destination; at least [**dp\_acc\_q8\_state\_bytes()**](acc__q8__core_8h.md#function-dp_acc_q8_state_bytes) bytes. 




        

<hr>



### function dp\_acc\_q8\_madd 

_Multiply-accumulate over the shorter of the two arrays. Computes acc += sum(_ `a[i]` _\*_`b[i]` _), widening int8\_t inputs to int32\_t before accumulation to prevent intermediate overflow._
```C++
void dp_acc_q8_madd (
    dp_acc_q8_state_t * state,
    const int8_t * a,
    size_t a_len,
    const int8_t * b,
    size_t b_len
) 
```





**Parameters:**


* `state` Must be non-NULL. 
* `a` First input array (int8\_t). 
* `a_len` Number of elements in a. 
* `b` Second input array (int8\_t), same length as a. 
* `b_len` Number of elements in b.


```C++
>>> from doppler.arith import AccQ8
>>> import numpy as np
>>> obj = AccQ8(0)
>>> a = np.array([10, 20, 30], dtype=np.int8)
>>> b = np.array([1, 2, 3], dtype=np.int8)
>>> obj.madd(a, b)
>>> obj.get()
140
```
 


        

<hr>



### function dp\_acc\_q8\_reset 

_Reset the accumulator to zero, mirroring the post-create state. Always resets to zero regardless of the original constructor value, so it is safe to call at the start of any new accumulation window._ 
```C++
void dp_acc_q8_reset (
    dp_acc_q8_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL.


```C++
>>> from doppler.arith import AccQ8
>>> obj = AccQ8(0)
>>> obj.step(42)
>>> obj.reset()
>>> obj.get()
0
```
 


        

<hr>



### function dp\_acc\_q8\_set\_acc 

_Overwrite the accumulator with a new value. Useful for applying a bias before a new accumulation window, or for restoring a checkpointed accumulator state._ 
```C++
void dp_acc_q8_set_acc (
    dp_acc_q8_state_t * state,
    int32_t val
) 
```





**Parameters:**


* `state` Must be non-NULL. 
* `val` Replacement accumulator value.


```C++
>>> from doppler.arith import AccQ8
>>> obj = AccQ8(0)
>>> obj.set_acc(50)
>>> obj.get_acc()
50
```
 


        

<hr>



### function dp\_acc\_q8\_set\_state 

_Restore the accumulator from a blob made by_ [_**dp\_acc\_q8\_get\_state()**_](acc__q8__core_8h.md#function-dp_acc_q8_get_state) _._
```C++
int dp_acc_q8_set_state (
    dp_acc_q8_state_t * state,
    const void * blob
) 
```





**Parameters:**


* `state` Must be non-NULL. 
* `blob` Source blob of [**dp\_acc\_q8\_state\_bytes()**](acc__q8__core_8h.md#function-dp_acc_q8_state_bytes) bytes. 



**Returns:**

`DP_OK`, or `DP_ERR_INVALID` (state untouched) when the header's magic, version, endianness or size does not match. 





        

<hr>



### function dp\_acc\_q8\_state\_bytes 

_Size in bytes of this object's state blob._ 
```C++
size_t dp_acc_q8_state_bytes (
    const dp_acc_q8_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

`sizeof(dp_state_hdr_t) + sizeof(dp_acc_q8_state_t)`; constant. 





        

<hr>



### function dp\_acc\_q8\_step 

_Accumulate one Q8 sample into the running total. The sample is sign-extended to 32 bits before addition so negative samples correctly subtract from the accumulator._ 
```C++
JM_FORCEINLINE  JM_HOT void dp_acc_q8_step (
    dp_acc_q8_state_t * state,
    int8_t x
) 
```





**Parameters:**


* `state` Must be non-NULL. 
* `x` Q8 input sample (int8\_t, range `[-128, 127]`).


```C++
>>> from doppler.arith import AccQ8
>>> obj = AccQ8(0)
>>> obj.step(10)
>>> obj.step(20)
>>> obj.get()
30
```
 


        

<hr>



### function dp\_acc\_q8\_steps 

_Accumulate a contiguous block of Q8 samples. Equivalent to calling step() n times; the single loop is more amenable to auto-vectorisation than repeated method calls._ 
```C++
void dp_acc_q8_steps (
    dp_acc_q8_state_t * state,
    const int8_t * input,
    size_t n
) 
```





**Parameters:**


* `state` Must be non-NULL. 
* `input` Input array of int8\_t samples. 
* `n` Number of samples in input.


```C++
>>> from doppler.arith import AccQ8
>>> import numpy as np
>>> obj = AccQ8(0)
>>> obj.steps(np.array([1, 2, 3, 4, 5], dtype=np.int8))
>>> obj.get()
15
```
 


        

<hr>
## Macro Definition Documentation





### define DP\_ACC\_Q8\_STATE\_MAGIC 

_State-blob magic ('ACC8'); set\_state() rejects any other._ 
```C++
#define DP_ACC_Q8_STATE_MAGIC `DP_FOURCC ('A', 'C', 'C', '8')`
```




<hr>



### define DP\_ACC\_Q8\_STATE\_VERSION 

_State-blob layout version; set\_state() rejects any other._ 
```C++
#define DP_ACC_Q8_STATE_VERSION `1u`
```




<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/acc_q8/acc_q8_core.h`

