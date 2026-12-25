

# File acc\_trace\_core.h



[**FileList**](files.md) **>** [**acc\_trace**](dir_ea4259ba3dd1c044f0efb519286a18a5.md) **>** [**acc\_trace\_core.h**](acc__trace__core_8h.md)

[Go to the source code of this file](acc__trace__core_8h_source.md)

_AccTrace — per-bin vector trace accumulator._ [More...](#detailed-description)

* `#include "doppler/clib_common.h"`
* `#include "doppler/jm_perf.h"`
* `#include "doppler/dp_state.h"`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_acc\_trace\_state\_t**](structdp__acc__trace__state__t.md) <br>_AccTrace state. Allocate with_ [_**dp\_acc\_trace\_create()**_](acc__trace__core_8h.md#function-dp_acc_trace_create) _._ |


## Public Types

| Type | Name |
| ---: | :--- |
| enum  | [**dp\_acc\_trace\_mode\_t**](#enum-dp_acc_trace_mode_t)  <br>_Trace reduction mode. The Python faces (AccTrace, PSD) name these "mean", "exp", "maxhold" and "minhold", bound to the constants by name (just-makeit.toml,_ `[[enum]] acc_trace_mode` _)._ |




















## Public Functions

| Type | Name |
| ---: | :--- |
|  void | [**dp\_acc\_trace\_accumulate**](#function-dp_acc_trace_accumulate) ([**dp\_acc\_trace\_state\_t**](structdp__acc__trace__state__t.md) \* state, const float \* p, size\_t p\_len) <br>_Fold one length-n frame into the running trace. Frames shorter than_ `n` _are ignored; if_`p_len` _exceeds_`n` _only the first_`n` _samples are used. The first accumulated frame seeds the trace directly (every mode), so a single frame followed by value() returns that frame unchanged._ |
|  [**dp\_acc\_trace\_state\_t**](structdp__acc__trace__state__t.md) \* | [**dp\_acc\_trace\_create**](#function-dp_acc_trace_create) (size\_t n, int mode, double alpha) <br>_Create a length-_ `n` _trace accumulator._ |
|  void | [**dp\_acc\_trace\_destroy**](#function-dp_acc_trace_destroy) ([**dp\_acc\_trace\_state\_t**](structdp__acc__trace__state__t.md) \* state) <br>_Destroy an AccTrace instance and release all memory._  |
|  void | [**dp\_acc\_trace\_get\_state**](#function-dp_acc_trace_get_state) (const [**dp\_acc\_trace\_state\_t**](structdp__acc__trace__state__t.md) \* state, void \* blob) <br>_Serialize mode, count, alpha and the running trace into_ `blob` _._ |
|  void | [**dp\_acc\_trace\_reset**](#function-dp_acc_trace_reset) ([**dp\_acc\_trace\_state\_t**](structdp__acc__trace__state__t.md) \* state) <br>_Discard the running trace; the next accumulate re-seeds it. The mode, alpha, and length are preserved._  |
|  int | [**dp\_acc\_trace\_set\_alpha**](#function-dp_acc_trace_set_alpha) ([**dp\_acc\_trace\_state\_t**](structdp__acc__trace__state__t.md) \* state, double alpha) <br>_Set the EMA smoothing factor, under_ [_**dp\_acc\_trace\_create()**_](acc__trace__core_8h.md#function-dp_acc_trace_create) _'s rule._ |
|  int | [**dp\_acc\_trace\_set\_state**](#function-dp_acc_trace_set_state) ([**dp\_acc\_trace\_state\_t**](structdp__acc__trace__state__t.md) \* state, const void \* blob) <br>_Restore a trace from a blob made by_ [_**dp\_acc\_trace\_get\_state()**_](acc__trace__core_8h.md#function-dp_acc_trace_get_state) _._ |
|  size\_t | [**dp\_acc\_trace\_state\_bytes**](#function-dp_acc_trace_state_bytes) (const [**dp\_acc\_trace\_state\_t**](structdp__acc__trace__state__t.md) \* state) <br>_Size in bytes of this trace's state blob._  |
|  size\_t | [**dp\_acc\_trace\_value**](#function-dp_acc_trace_value) ([**dp\_acc\_trace\_state\_t**](structdp__acc__trace__state__t.md) \* state, size\_t n, float \* out, size\_t max\_out) <br>_Return the current reduced trace, one value per bin. Writes the length-n reading out to the caller (in mean mode the per-bin sum divided by the count, in double, then rounded; otherwise the trace itself) and returns the number of samples written; the Python wrapper turns that into a fresh float32 array of the reduced trace (the running mean, EMA, max-hold, or min-hold, per the construction_ `mode` _). Before any frame has been accumulated the trace is empty: the count is 0, which the wrapper renders as_`None` _. Reading is non-destructive — the running trace keeps accumulating across later frames._ |
|  size\_t | [**dp\_acc\_trace\_value\_max\_out**](#function-dp_acc_trace_value_max_out) ([**dp\_acc\_trace\_state\_t**](structdp__acc__trace__state__t.md) \* state) <br>_Output capacity value() needs: the trace length n._  |



























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_ACC\_TRACE\_STATE\_MAGIC**](acc__trace__core_8h.md#define-dp_acc_trace_state_magic)  `[**DP\_FOURCC**](dp__state_8h.md#define-dp_fourcc) ('A','T','R','C')`<br>_State-blob magic ('ATRC'); set\_state() rejects any other._  |
| define  | [**DP\_ACC\_TRACE\_STATE\_VERSION**](acc__trace__core_8h.md#define-dp_acc_trace_state_version)  `3u`<br>_State-blob layout version (3: a mean trace holds the per-bin sum)._  |

## Detailed Description


Folds a stream of equal-length frames into a single running trace using one of four reduction modes: linear mean, exponential moving average (EMA), max-hold, or min-hold. Where the scalar `acc_f32` / `acc_cf64` accumulators reduce a frame to one running sum, AccTrace keeps a value _per bin_, which is what spectrum averaging, waterfalls/spectrograms, and video-averaged displays need. Accumulation is done in double precision regardless of the float32 input/output to keep the running mean numerically stable over long captures.


The first frame seeds the trace in every mode; subsequent frames update it:
* mean : `acc += p`, a per-bin sum; value() divides by count
* exp : `acc = alpha*p + (1-alpha)*acc` (EMA)
* maxhold : `acc = max(acc, p)` per bin
* minhold : `acc = min(acc, p)` per bin




Lifecycle: create -&gt; (accumulate / reset)\* -&gt; value -&gt; destroy 


    
## Public Types Documentation




### enum dp\_acc\_trace\_mode\_t 

_Trace reduction mode. The Python faces (AccTrace, PSD) name these "mean", "exp", "maxhold" and "minhold", bound to the constants by name (just-makeit.toml,_ `[[enum]] acc_trace_mode` _)._
```C++
enum dp_acc_trace_mode_t {
    DP_ACC_TRACE_MEAN = 0,
    DP_ACC_TRACE_EXP = 1,
    DP_ACC_TRACE_MAXHOLD = 2,
    DP_ACC_TRACE_MINHOLD = 3
};
```




<hr>
## Public Functions Documentation




### function dp\_acc\_trace\_accumulate 

_Fold one length-n frame into the running trace. Frames shorter than_ `n` _are ignored; if_`p_len` _exceeds_`n` _only the first_`n` _samples are used. The first accumulated frame seeds the trace directly (every mode), so a single frame followed by value() returns that frame unchanged._
```C++
void dp_acc_trace_accumulate (
    dp_acc_trace_state_t * state,
    const float * p,
    size_t p_len
) 
```





**Parameters:**


* `state` Must be non-NULL. 
* `p` Input frame (float32). 
* `p_len` Number of samples in `p`; must be &gt;= n to take effect.


```C++
>>> import numpy as np
>>> from doppler.accumulator import AccTrace
>>> acc = AccTrace(n=4, mode="mean")
>>> acc.accumulate(np.array([1, 3, 5, 7], dtype=np.float32))
>>> acc.accumulate(np.array([3, 5, 7, 9], dtype=np.float32))
>>> acc.value().tolist()
[2.0, 4.0, 6.0, 8.0]
```
 


        

<hr>



### function dp\_acc\_trace\_create 

_Create a length-_ `n` _trace accumulator._
```C++
dp_acc_trace_state_t * dp_acc_trace_create (
    size_t n,
    int mode,
    double alpha
) 
```





**Parameters:**


* `n` Trace length in bins. Must be &gt; 0, with n doubles a byte count a size\_t holds; returns NULL otherwise. 
* `mode` Reduction mode: "mean", "exp", "maxhold" or "minhold". 
* `alpha` EMA smoothing factor, read only by `exp` mode, where it must lie in (0, 1]. Outside it the trace is not an average: 0 never leaves the first frame, a negative alpha extrapolates away from the data (a power trace goes negative), and above 1 the EMA step saturates to pass-through. A NaN is refused too. Ignored, and so not checked, in the other modes. 



**Returns:**

Heap-allocated state, or NULL on invalid argument (including an exp-mode `alpha` outside (0, 1]) or OOM. 




**Note:**

Caller must call [**dp\_acc\_trace\_destroy()**](acc__trace__core_8h.md#function-dp_acc_trace_destroy) when done.



```C++
>>> from doppler.accumulator import AccTrace
>>> acc = AccTrace(n=8, mode="mean")
>>> acc.n, acc.count
(8, 0)
```
 


        

<hr>



### function dp\_acc\_trace\_destroy 

_Destroy an AccTrace instance and release all memory._ 
```C++
void dp_acc_trace_destroy (
    dp_acc_trace_state_t * state
) 
```





**Parameters:**


* `state` May be NULL (no-op). 




        

<hr>



### function dp\_acc\_trace\_get\_state 

_Serialize mode, count, alpha and the running trace into_ `blob` _._
```C++
void dp_acc_trace_get_state (
    const dp_acc_trace_state_t * state,
    void * blob
) 
```





**Parameters:**


* `state` Must be non-NULL. 
* `blob` Destination; at least [**dp\_acc\_trace\_state\_bytes()**](acc__trace__core_8h.md#function-dp_acc_trace_state_bytes) bytes. 




        

<hr>



### function dp\_acc\_trace\_reset 

_Discard the running trace; the next accumulate re-seeds it. The mode, alpha, and length are preserved._ 
```C++
void dp_acc_trace_reset (
    dp_acc_trace_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL.


```C++
>>> import numpy as np
>>> from doppler.accumulator import AccTrace
>>> acc = AccTrace(n=4, mode="mean")
>>> acc.accumulate(np.ones(4, dtype=np.float32))
>>> acc.reset()
>>> acc.count
0
```
 


        

<hr>



### function dp\_acc\_trace\_set\_alpha 

_Set the EMA smoothing factor, under_ [_**dp\_acc\_trace\_create()**_](acc__trace__core_8h.md#function-dp_acc_trace_create) _'s rule._
```C++
int dp_acc_trace_set_alpha (
    dp_acc_trace_state_t * state,
    double alpha
) 
```



In `exp` mode an `alpha` outside (0, 1], or a NaN, is refused and the trace keeps the alpha it had; the other modes never read it and accept any value, as create() does. The running trace is not touched either way.




**Parameters:**


* `state` Must be non-NULL. 
* `alpha` New smoothing factor. 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID when refused (state unchanged). 





        

<hr>



### function dp\_acc\_trace\_set\_state 

_Restore a trace from a blob made by_ [_**dp\_acc\_trace\_get\_state()**_](acc__trace__core_8h.md#function-dp_acc_trace_get_state) _._
```C++
int dp_acc_trace_set_state (
    dp_acc_trace_state_t * state,
    const void * blob
) 
```





**Parameters:**


* `state` Must be non-NULL, created with the same n. 
* `blob` Source blob of [**dp\_acc\_trace\_state\_bytes()**](acc__trace__core_8h.md#function-dp_acc_trace_state_bytes) bytes. 



**Returns:**

`DP_OK`, or `DP_ERR_INVALID` (state untouched) for a header mismatch, a blob from another mode, or an alpha the setter would refuse. 





        

<hr>



### function dp\_acc\_trace\_state\_bytes 

_Size in bytes of this trace's state blob._ 
```C++
size_t dp_acc_trace_state_bytes (
    const dp_acc_trace_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

Header + mode (u32) + count (u64) + alpha (f64) + n doubles. 





        

<hr>



### function dp\_acc\_trace\_value 

_Return the current reduced trace, one value per bin. Writes the length-n reading out to the caller (in mean mode the per-bin sum divided by the count, in double, then rounded; otherwise the trace itself) and returns the number of samples written; the Python wrapper turns that into a fresh float32 array of the reduced trace (the running mean, EMA, max-hold, or min-hold, per the construction_ `mode` _). Before any frame has been accumulated the trace is empty: the count is 0, which the wrapper renders as_`None` _. Reading is non-destructive — the running trace keeps accumulating across later frames._
```C++
size_t dp_acc_trace_value (
    dp_acc_trace_state_t * state,
    size_t n,
    float * out,
    size_t max_out
) 
```





**Parameters:**


* `state` Must be non-NULL. 
* `n` Caller buffer capacity (ignored; buffer is pre-sized to n). 
* `out` Destination, at least n float32 elements. 
* `max_out` Capacity of `out` in elements. Emission stops there, so the return value is the number actually written. 



**Returns:**

min(trace length, `max_out`) samples written, or 0 before the first frame (or after reset()).



```C++
>>> import numpy as np
>>> from doppler.accumulator import AccTrace
>>> acc = AccTrace(n=3, mode="maxhold")
>>> acc.value() is None            # empty until the first frame
True
>>> acc.accumulate(np.array([1, 5, 2], dtype=np.float32))
>>> acc.accumulate(np.array([4, 3, 6], dtype=np.float32))
>>> acc.value().tolist()           # per-bin running maximum
[4.0, 5.0, 6.0]
```
 


        

<hr>



### function dp\_acc\_trace\_value\_max\_out 

_Output capacity value() needs: the trace length n._ 
```C++
size_t dp_acc_trace_value_max_out (
    dp_acc_trace_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

The trace length n (bins) given to create(); constant. 





        

<hr>
## Macro Definition Documentation





### define DP\_ACC\_TRACE\_STATE\_MAGIC 

_State-blob magic ('ATRC'); set\_state() rejects any other._ 
```C++
#define DP_ACC_TRACE_STATE_MAGIC `DP_FOURCC ('A','T','R','C')`
```




<hr>



### define DP\_ACC\_TRACE\_STATE\_VERSION 

_State-blob layout version (3: a mean trace holds the per-bin sum)._ 
```C++
#define DP_ACC_TRACE_STATE_VERSION `3u`
```




<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/acc_trace/acc_trace_core.h`

