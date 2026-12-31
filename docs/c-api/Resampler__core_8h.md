

# File Resampler\_core.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**Resampler**](dir_9b0990bb8296ade48d8f038050fb64f1.md) **>** [**Resampler\_core.h**](Resampler__core_8h.md)

[Go to the source code of this file](Resampler__core_8h_source.md)

_Continuously-variable polyphase resampler, CF32 IQ._ [More...](#detailed-description)

* `#include <stdint.h>`
* `#include "doppler/resamp/resamp_core.h"`

















## Public Types

| Type | Name |
| ---: | :--- |
| typedef [**dp\_resamp\_state\_t**](structdp__resamp__state__t.md) | [**dp\_Resampler\_state\_t**](#typedef-dp_resampler_state_t)  <br> |




















## Public Functions

| Type | Name |
| ---: | :--- |
|  [**dp\_Resampler\_state\_t**](Resampler__core_8h.md#typedef-dp_resampler_state_t) \* | [**dp\_Resampler\_create**](#function-dp_resampler_create) (double rate) <br>_Create a Resampler with the built-in 4096×19 Kaiser bank. The bank provides ~60 dB alias rejection with 0.4/0.6 pass/stop normalised cutoffs. It is computed once, by the first Resampler built without a bank of its own, and shared by every later one in the same program, shared library or Python extension module, so creating another designs no filter; the first may come from several threads at once. Pass rate &gt;= 1.0 to interpolate (upsample); pass rate &lt; 1.0 to decimate (downsample). For a custom bank use_ [_**dp\_Resampler\_create\_custom()**_](Resampler__core_8h.md#function-dp_resampler_create_custom) _instead (from Python, pass bank=)._ |
|  [**dp\_Resampler\_state\_t**](Resampler__core_8h.md#typedef-dp_resampler_state_t) \* | [**dp\_Resampler\_create\_banks**](#function-dp_resampler_create_banks) (double rate, const float \* bank, size\_t num\_phases, size\_t num\_taps, const float \* dbank, size\_t dbank\_phases, size\_t dbank\_taps) <br>_Create a Resampler over an optional bank and an optional second bank: the constructor Python's_ `Resampler(rate, bank, dbank)` _calls, each absent array arriving as NULL. Without a bank it reads the built-in Kaiser one, which is computed once, by the first Resampler built that way, and shared by every later one in the same program, shared library or Python extension module: creating another designs no filter, and the first may come from several threads at once. A bank passed in is copied, so changing the array afterwards changes nothing._ |
|  [**dp\_Resampler\_state\_t**](Resampler__core_8h.md#typedef-dp_resampler_state_t) \* | [**dp\_Resampler\_create\_custom**](#function-dp_resampler_create_custom) (size\_t num\_phases, size\_t num\_taps, const float \* bank, double rate) <br>_Create a Resampler with a user-supplied polyphase bank._  |
|  void | [**dp\_Resampler\_destroy**](#function-dp_resampler_destroy) ([**dp\_Resampler\_state\_t**](Resampler__core_8h.md#typedef-dp_resampler_state_t) \* state) <br>_Free the bank, the delay lines and the state itself._  |
|  size\_t | [**dp\_Resampler\_execute**](#function-dp_resampler_execute) ([**dp\_Resampler\_state\_t**](Resampler__core_8h.md#typedef-dp_resampler_state_t) \* state, const float \_Complex \* x, size\_t x\_len, float \_Complex \* out, size\_t max\_out) <br>_Resample a block of CF32 samples at the fixed base rate. Uses the dual-mode polyphase engine: output-driven for rate &gt;= 1 (interpolation), input-driven transposed-form for rate &lt; 1 (decimation). State carries over between calls, so contiguous blocks produce the same result as one large block._  |
|  int64\_t | [**dp\_Resampler\_execute\_ctrl**](#function-dp_resampler_execute_ctrl) ([**dp\_Resampler\_state\_t**](Resampler__core_8h.md#typedef-dp_resampler_state_t) \* state, const float \_Complex \* x, size\_t x\_len, const double \* ctrl, size\_t ctrl\_len, float \_Complex \* out, size\_t max\_out) <br>_Resample with per-sample additive rate deviations. Effective rate for sample i is base\_rate +_ `ctrl[i]` _. Uses a unified double-precision accumulator that handles both interpolation and decimation in a single code path — suitable for Doppler-shift simulation and fractional-sample timing correction. ctrl and x must have the same length._ |
|  size\_t | [**dp\_Resampler\_execute\_ctrl\_max\_out**](#function-dp_resampler_execute_ctrl_max_out) ([**dp\_Resampler\_state\_t**](Resampler__core_8h.md#typedef-dp_resampler_state_t) \* state, size\_t x\_len, const double \* ctrl, size\_t ctrl\_len) <br>_Output samples_ [_**dp\_Resampler\_execute\_ctrl()**_](Resampler__core_8h.md#function-dp_resampler_execute_ctrl) _needs room for to take this block._ |
|  int64\_t | [**dp\_Resampler\_execute\_ctrl\_pair**](#function-dp_resampler_execute_ctrl_pair) ([**dp\_Resampler\_state\_t**](Resampler__core_8h.md#typedef-dp_resampler_state_t) \* state, const float \_Complex \* x, size\_t x\_len, const double \* ctrl, size\_t ctrl\_len, float \_Complex \* out, float \_Complex \* out1, uint32\_t \* out2, size\_t max\_out) <br>[_**dp\_Resampler\_execute\_ctrl()**_](Resampler__core_8h.md#function-dp_resampler_execute_ctrl) _, also returning each output's second-bank value and the arm both were read at (_[_**dp\_resamp\_execute\_ctrl\_pair()**_](resamp__core_8h.md#function-dp_resamp_execute_ctrl_pair) _)._ |
|  size\_t | [**dp\_Resampler\_execute\_ctrl\_pair\_max\_out**](#function-dp_resampler_execute_ctrl_pair_max_out) ([**dp\_Resampler\_state\_t**](Resampler__core_8h.md#typedef-dp_resampler_state_t) \* state, size\_t x\_len, const double \* ctrl, size\_t ctrl\_len) <br>_Output samples_ [_**dp\_Resampler\_execute\_ctrl\_pair()**_](Resampler__core_8h.md#function-dp_resampler_execute_ctrl_pair) _needs room for to take this block._ |
|  size\_t | [**dp\_Resampler\_execute\_max\_out**](#function-dp_resampler_execute_max_out) ([**dp\_Resampler\_state\_t**](Resampler__core_8h.md#typedef-dp_resampler_state_t) \* state, size\_t x\_len) <br>_Samples to allocate for one execute() of x\_len inputs._  |
|  double | [**dp\_Resampler\_get\_actual\_rate**](#function-dp_resampler_get_actual_rate) (const [**dp\_Resampler\_state\_t**](Resampler__core_8h.md#typedef-dp_resampler_state_t) \* state) <br>_The output-to-input rate execute() really runs at (_ [_**dp\_resamp\_get\_actual\_rate()**_](resamp__core_8h.md#function-dp_resamp_get_actual_rate) _)._ |
|  size\_t | [**dp\_Resampler\_get\_consumed**](#function-dp_resampler_get_consumed) (const [**dp\_Resampler\_state\_t**](Resampler__core_8h.md#typedef-dp_resampler_state_t) \* state) <br>_Input samples the last execute() or execute\_ctrl() took._  |
|  double | [**dp\_Resampler\_get\_ctrl\_acc**](#function-dp_resampler_get_ctrl_acc) (const [**dp\_Resampler\_state\_t**](Resampler__core_8h.md#typedef-dp_resampler_state_t) \* state) <br>_The control accumulator's fractional phase, in [0, 1)._  |
|  double | [**dp\_Resampler\_get\_delay**](#function-dp_resampler_get_delay) (const [**dp\_Resampler\_state\_t**](Resampler__core_8h.md#typedef-dp_resampler_state_t) \* state) <br>_Group delay of the interpolator, in input samples: the delay of execute\_ctrl() at every rate, and of execute() at rate &gt;= 1._  |
|  double | [**dp\_Resampler\_get\_execute\_delay**](#function-dp_resampler_get_execute_delay) (const [**dp\_Resampler\_state\_t**](Resampler__core_8h.md#typedef-dp_resampler_state_t) \* state) <br>_Group delay of execute(), in input samples, on the path its rate runs (_ [_**dp\_resamp\_get\_execute\_delay()**_](resamp__core_8h.md#function-dp_resamp_get_execute_delay) _)._ |
|  size\_t | [**dp\_Resampler\_get\_num\_phases**](#function-dp_resampler_get_num_phases) (const [**dp\_Resampler\_state\_t**](Resampler__core_8h.md#typedef-dp_resampler_state_t) \* state) <br>_Number of polyphase branches in the filter bank. Always a power of two. The built-in bank has 4096 phases giving sub-sample timing resolution of 1/4096 of an input sample period._  |
|  size\_t | [**dp\_Resampler\_get\_num\_taps**](#function-dp_resampler_get_num_taps) (const [**dp\_Resampler\_state\_t**](Resampler__core_8h.md#typedef-dp_resampler_state_t) \* state) <br>_Taps per polyphase branch. Total prototype filter length is num\_phases \* num\_taps - 1. The built-in bank uses 19 taps per branch._  |
|  double | [**dp\_Resampler\_get\_rate**](#function-dp_resampler_get_rate) (const [**dp\_Resampler\_state\_t**](Resampler__core_8h.md#typedef-dp_resampler_state_t) \* state) <br>_Get / set the output-to-input sample rate ratio. The setter recomputes the phase increment immediately. On the same side of 1.0 the delay line and phase accumulator are preserved, so in-stream rate changes are glitch-free. Crossing 1.0 switches the engine between its interpolation and decimation modes (the doctest below goes 0.5 -&gt; 1.5); the mode taking over was never advanced, so the crossing resets the state as reset() does, and the output from there on is what a fresh Resampler at the new rate gives. A rate that is not finite and &gt; 0 raises ValueError and leaves the rate as it was._  |
|  void | [**dp\_Resampler\_get\_state**](#function-dp_resampler_get_state) (const [**dp\_Resampler\_state\_t**](Resampler__core_8h.md#typedef-dp_resampler_state_t) \* state, void \* blob) <br>_Serialize the resampler's phase + delay-line state into_ `blob` _._ |
|  void | [**dp\_Resampler\_reset**](#function-dp_resampler_reset) ([**dp\_Resampler\_state\_t**](Resampler__core_8h.md#typedef-dp_resampler_state_t) \* state) <br>_Zero the delay line and phase accumulator. Rate and polyphase bank are preserved so the resampler can be resumed at the same ratio. Zeroing state eliminates transient artefacts when starting a new signal burst. The control accumulator read by_ [_**dp\_Resampler\_get\_ctrl\_acc()**_](Resampler__core_8h.md#function-dp_resampler_get_ctrl_acc) _returns to 0.0 as well._ |
|  int | [**dp\_Resampler\_set\_rate**](#function-dp_resampler_set_rate) ([**dp\_Resampler\_state\_t**](Resampler__core_8h.md#typedef-dp_resampler_state_t) \* state, double rate) <br>_Set the output-to-input sample rate ratio (see_ [_**dp\_Resampler\_get\_rate()**_](Resampler__core_8h.md#function-dp_resampler_get_rate) _for the mid-stream semantics)._ |
|  int | [**dp\_Resampler\_set\_state**](#function-dp_resampler_set_state) ([**dp\_Resampler\_state\_t**](Resampler__core_8h.md#typedef-dp_resampler_state_t) \* state, const void \* blob) <br>_Restore state from_ `blob` _._ |
|  size\_t | [**dp\_Resampler\_state\_bytes**](#function-dp_resampler_state_bytes) (const [**dp\_Resampler\_state\_t**](Resampler__core_8h.md#typedef-dp_resampler_state_t) \* state) <br>_Serialized-state byte size (forwarded to the resamp leaf)._  |




























## Detailed Description


Thin adapter over resamp\_core ([**dp\_resamp\_state\_t**](structdp__resamp__state__t.md)). Exposes a Resampler-prefixed API so the generated ext.c compiles without changes.


Lifecycle: 
```C++
dp_Resampler_state_t *r = dp_Resampler_create(0.5);
float _Complex out[4096];
size_t n = dp_Resampler_execute(r, in, 1024, out, 1024);
dp_Resampler_destroy(r);
```



Output buffer sizing: execute: allocate dp\_Resampler\_execute\_max\_out(r, x\_len) samples. execute\_ctrl: dp\_Resampler\_execute\_ctrl\_max\_out(r, x\_len, ctrl, x\_len). 


    
## Public Types Documentation




### typedef dp\_Resampler\_state\_t 

```C++
typedef dp_resamp_state_t dp_Resampler_state_t;
```



Resampler state: an alias of the resamp leaf's [**dp\_resamp\_state\_t**](structdp__resamp__state__t.md), so every dp\_Resampler\_\* call forwards to the matching dp\_resamp\_\* one. 


        

<hr>
## Public Functions Documentation




### function dp\_Resampler\_create 

_Create a Resampler with the built-in 4096×19 Kaiser bank. The bank provides ~60 dB alias rejection with 0.4/0.6 pass/stop normalised cutoffs. It is computed once, by the first Resampler built without a bank of its own, and shared by every later one in the same program, shared library or Python extension module, so creating another designs no filter; the first may come from several threads at once. Pass rate &gt;= 1.0 to interpolate (upsample); pass rate &lt; 1.0 to decimate (downsample). For a custom bank use_ [_**dp\_Resampler\_create\_custom()**_](Resampler__core_8h.md#function-dp_resampler_create_custom) _instead (from Python, pass bank=)._
```C++
dp_Resampler_state_t * dp_Resampler_create (
    double rate
) 
```





**Parameters:**


* `rate` Output-to-input sample rate ratio: finite and &gt; 0 ([**dp\_resamp\_rate\_ok()**](resamp__core_8h.md#function-dp_resamp_rate_ok)). Values &gt;= 1.0 interpolate; values &lt; 1.0 decimate. From Python it defaults to 1.0. 



**Returns:**

Non-NULL on success, owned by the caller and released with [**dp\_Resampler\_destroy()**](Resampler__core_8h.md#function-dp_resampler_destroy); NULL if `rate` is outside [**dp\_resamp\_rate\_ok()**](resamp__core_8h.md#function-dp_resamp_rate_ok), or on OOM.



```C++
>>> from doppler.resample import Resampler
>>> import numpy as np
>>> r = Resampler(rate=2.0)
>>> r.num_phases, r.num_taps
(4096, 19)
>>> r.rate
2.0
```
 


        

<hr>



### function dp\_Resampler\_create\_banks 

_Create a Resampler over an optional bank and an optional second bank: the constructor Python's_ `Resampler(rate, bank, dbank)` _calls, each absent array arriving as NULL. Without a bank it reads the built-in Kaiser one, which is computed once, by the first Resampler built that way, and shared by every later one in the same program, shared library or Python extension module: creating another designs no filter, and the first may come from several threads at once. A bank passed in is copied, so changing the array afterwards changes nothing._
```C++
dp_Resampler_state_t * dp_Resampler_create_banks (
    double rate,
    const float * bank,
    size_t num_phases,
    size_t num_taps,
    const float * dbank,
    size_t dbank_phases,
    size_t dbank_taps
) 
```



`bank` NULL is [**dp\_Resampler\_create()**](Resampler__core_8h.md#function-dp_resampler_create)'s bank; otherwise it is [**dp\_Resampler\_create\_custom()**](Resampler__core_8h.md#function-dp_resampler_create_custom)'s copy. `dbank`, when given, is attached as the second bank ([**dp\_resamp\_set\_dbank()**](resamp__core_8h.md#function-dp_resamp_set_dbank)), read beside the first at the same arm by [**dp\_Resampler\_execute\_ctrl\_pair()**](Resampler__core_8h.md#function-dp_resampler_execute_ctrl_pair), so its shape must be the bank's: the built-in one's (4096 x 19) when `bank` is NULL.




**Parameters:**


* `rate` As [**dp\_Resampler\_create()**](Resampler__core_8h.md#function-dp_resampler_create). 
* `bank` Row-major `num_phases x num_taps` floats, or NULL. 
* `num_phases` The bank's arms (0 with NULL `bank`). 
* `num_taps` The bank's taps an arm (0 with NULL `bank`). 
* `dbank` Row-major second bank, or NULL for none. 
* `dbank_phases` The second bank's arms (0 with NULL `dbank`). 
* `dbank_taps` The second bank's taps an arm (0 with NULL `dbank`). 



**Returns:**

As [**dp\_Resampler\_create\_custom()**](Resampler__core_8h.md#function-dp_resampler_create_custom); also NULL when `dbank's` shape is not the bank's.



```C++
>>> from doppler.resample import Resampler
>>> import numpy as np
>>> b = np.ones((4, 3), np.float32)
>>> Resampler(rate=1.0, bank=b, dbank=2 * b).num_phases
4
```
 


        

<hr>



### function dp\_Resampler\_create\_custom 

_Create a Resampler with a user-supplied polyphase bank._ 
```C++
dp_Resampler_state_t * dp_Resampler_create_custom (
    size_t num_phases,
    size_t num_taps,
    const float * bank,
    double rate
) 
```



The bank is copied: the caller keeps ownership of `bank` and may change or free it, and no other Resampler reads the copy.




**Parameters:**


* `num_phases` Number of polyphase branches; a power of two, at most 2^32 (any other count is refused: the branch select would read past the bank, and its 32-bit phase word cannot address more than 2^32 branches). 
* `num_taps` Taps per branch; &gt; 0. 
* `bank` Row-major float32 array, shape num\_phases × num\_taps. 
* `rate` Initial output-to-input sample rate ratio; finite and &gt; 0 ([**dp\_resamp\_rate\_ok()**](resamp__core_8h.md#function-dp_resamp_rate_ok)). 



**Returns:**

Non-NULL on success, owned by the caller and released with [**dp\_Resampler\_destroy()**](Resampler__core_8h.md#function-dp_resampler_destroy); NULL if `num_phases` is 0, not a power of two or above 2^32, `num_taps` is 0, `bank` is NULL, `rate` is outside [**dp\_resamp\_rate\_ok()**](resamp__core_8h.md#function-dp_resamp_rate_ok), or on OOM. 





        

<hr>



### function dp\_Resampler\_destroy 

_Free the bank, the delay lines and the state itself._ 
```C++
void dp_Resampler_destroy (
    dp_Resampler_state_t * state
) 
```





**Parameters:**


* `state` Resampler to free; NULL is a no-op. 




        

<hr>



### function dp\_Resampler\_execute 

_Resample a block of CF32 samples at the fixed base rate. Uses the dual-mode polyphase engine: output-driven for rate &gt;= 1 (interpolation), input-driven transposed-form for rate &lt; 1 (decimation). State carries over between calls, so contiguous blocks produce the same result as one large block._ 
```C++
size_t dp_Resampler_execute (
    dp_Resampler_state_t * state,
    const float _Complex * x,
    size_t x_len,
    float _Complex * out,
    size_t max_out
) 
```





**Parameters:**


* `state` Pointer to a valid dp\_Resampler\_state\_t. 
* `x` CF32 input samples. 
* `x_len` Number of input samples. 
* `out` Output buffer; [**dp\_Resampler\_execute\_max\_out()**](Resampler__core_8h.md#function-dp_resampler_execute_max_out) samples hold the whole block's output. 
* `max_out` Capacity of `out` in elements. Emission stops there, so the return value is the number actually written. 



**Returns:**

CF32 output array; length is approximately x\_len \* rate, capped at max\_out. A full `out` stops the call with input unread, never dropped: [**dp\_Resampler\_get\_consumed()**](Resampler__core_8h.md#function-dp_resampler_get_consumed) (Python: `consumed`) says where to resume.



```C++
>>> from doppler.resample import Resampler
>>> import numpy as np
>>> r = Resampler(rate=2.0)
>>> y = r.execute(np.zeros(128, dtype=np.complex64))
>>> y.shape, y.dtype
((256,), dtype('complex64'))
```
 


        

<hr>



### function dp\_Resampler\_execute\_ctrl 

_Resample with per-sample additive rate deviations. Effective rate for sample i is base\_rate +_ `ctrl[i]` _. Uses a unified double-precision accumulator that handles both interpolation and decimation in a single code path — suitable for Doppler-shift simulation and fractional-sample timing correction. ctrl and x must have the same length._
```C++
int64_t dp_Resampler_execute_ctrl (
    dp_Resampler_state_t * state,
    const float _Complex * x,
    size_t x_len,
    const double * ctrl,
    size_t ctrl_len,
    float _Complex * out,
    size_t max_out
) 
```





**Parameters:**


* `state` Pointer to a valid dp\_Resampler\_state\_t. 
* `x` CF32 input samples. 
* `x_len` Number of input samples. 
* `ctrl` Real float64 array, same length as x; the per-sample rate addend. Anything numpy can safely widen to float64 is accepted (float32, a plain list); a complex array is refused rather than truncated. 
* `ctrl_len` Number of control samples; at least x\_len. 
* `out` Output buffer of `max_out` samples; [**dp\_Resampler\_execute\_ctrl\_max\_out()**](Resampler__core_8h.md#function-dp_resampler_execute_ctrl_max_out) holds the block. 
* `max_out` Capacity of `out` in elements. Emission stops there, so the return value is the number actually written. 



**Returns:**

CF32 output array; length depends on accumulated rate deviations, capped at max\_out. In C, the count written (&gt;= 0), or DP\_ERR\_INVALID (negative) when `ctrl_len` is shorter than `x_len:` nothing is written. 0 stays a valid, empty result, so the sign alone tells a refusal from it (doppler#1869). A full `out` stops the call with input unread, never dropped: [**dp\_Resampler\_get\_consumed()**](Resampler__core_8h.md#function-dp_resampler_get_consumed) (Python: `consumed`) says where to resume.



```C++
>>> from doppler.resample import Resampler
>>> import numpy as np
>>> r = Resampler(rate=1.0)
>>> x = np.zeros(64, dtype=np.complex64)
>>> ctrl = np.zeros(64)
>>> y = r.execute_ctrl(x, ctrl)
>>> y.shape, y.dtype
((64,), dtype('complex64'))
```
 


        

<hr>



### function dp\_Resampler\_execute\_ctrl\_max\_out 

_Output samples_ [_**dp\_Resampler\_execute\_ctrl()**_](Resampler__core_8h.md#function-dp_resampler_execute_ctrl) _needs room for to take this block._
```C++
size_t dp_Resampler_execute_ctrl_max_out (
    dp_Resampler_state_t * state,
    size_t x_len,
    const double * ctrl,
    size_t ctrl_len
) 
```



Enough, not the count: it is the room for `x_len` samples that all have the block's largest control. One high control in a block asks for room at that rate for the whole of it, and an output buffer has to be that long. Ask again for each block.




**Parameters:**


* `state` Must be non-NULL. 
* `x_len` Input samples of the block. 
* `ctrl` The block's rate deviations, one a sample. 
* `ctrl_len` Their number; 0 is returned when it is below `x_len`. 



**Returns:**

Output capacity in samples; 0 for an empty block. 





        

<hr>



### function dp\_Resampler\_execute\_ctrl\_pair 

[_**dp\_Resampler\_execute\_ctrl()**_](Resampler__core_8h.md#function-dp_resampler_execute_ctrl) _, also returning each output's second-bank value and the arm both were read at (_[_**dp\_resamp\_execute\_ctrl\_pair()**_](resamp__core_8h.md#function-dp_resamp_execute_ctrl_pair) _)._
```C++
int64_t dp_Resampler_execute_ctrl_pair (
    dp_Resampler_state_t * state,
    const float _Complex * x,
    size_t x_len,
    const double * ctrl,
    size_t ctrl_len,
    float _Complex * out,
    float _Complex * out1,
    uint32_t * out2,
    size_t max_out
) 
```



The output is [**dp\_Resampler\_execute\_ctrl()**](Resampler__core_8h.md#function-dp_resampler_execute_ctrl)'s from the same state and input, to a T-tap dot product's rounding (T \* FLT\_EPSILON \* the arm's sum of \|taps\| \* max \|x\|): both run one body, but -O3 with fast math reassociates each inlined copy's reduction in its own order (measured at 1 float32 ULP). Beside it, the second bank's value at the same arm over the same delay line (0 with no second bank), and the arm's index. What the derivative-bank timing detector reads (docs/design/ratesync-timing.md §9.1).




**Parameters:**


* `state` Must be non-NULL. 
* `x` Input CF32 samples. 
* `x_len` Number of input samples. 
* `ctrl` Rate deviations, parallel to `x`. 
* `ctrl_len` Number of rate deviations; at least `x_len`. 
* `out` The outputs. 
* `out1` The second-bank values, parallel to `out`. 
* `out2` The arm indices, parallel to `out`. 
* `max_out` Capacity of each output array. 



**Returns:**

The count written, or DP\_ERR\_INVALID (negative) when `ctrl_len` is shorter than `x_len`, as [**dp\_Resampler\_execute\_ctrl()**](Resampler__core_8h.md#function-dp_resampler_execute_ctrl).



```C++
>>> from doppler.resample import Resampler
>>> import numpy as np
>>> r = Resampler(rate=1.0)
>>> y, dy, arm = r.execute_ctrl_pair(np.ones(64, np.complex64),
...                                  np.zeros(64))
>>> y.shape == dy.shape == arm.shape, float(abs(dy).max())
(True, 0.0)
```
 


        

<hr>



### function dp\_Resampler\_execute\_ctrl\_pair\_max\_out 

_Output samples_ [_**dp\_Resampler\_execute\_ctrl\_pair()**_](Resampler__core_8h.md#function-dp_resampler_execute_ctrl_pair) _needs room for to take this block._
```C++
size_t dp_Resampler_execute_ctrl_pair_max_out (
    dp_Resampler_state_t * state,
    size_t x_len,
    const double * ctrl,
    size_t ctrl_len
) 
```



Enough, not the count: it is the room for `x_len` samples that all have the block's largest control. One high control in a block asks for room at that rate for the whole of it, and an output buffer has to be that long. Ask again for each block.




**Parameters:**


* `state` Must be non-NULL. 
* `x_len` Input samples of the block. 
* `ctrl` The block's rate deviations, one a sample. 
* `ctrl_len` Their number; 0 is returned when it is below `x_len`. 



**Returns:**

Output capacity in samples; 0 for an empty block. 





        

<hr>



### function dp\_Resampler\_execute\_max\_out 

_Samples to allocate for one execute() of x\_len inputs._ 
```C++
size_t dp_Resampler_execute_max_out (
    dp_Resampler_state_t * state,
    size_t x_len
) 
```



With this much room a call takes the whole block. A buffer sized once serves every block up to that length, whatever came before it, until the rate changes.




**Parameters:**


* `state` Pointer to a valid dp\_Resampler\_state\_t. 
* `x_len` Input samples of the longest block. 



**Returns:**

Output capacity in samples, at most one more than a block can write; 0 for an empty block.



```C++
>>> from doppler.resample import Resampler
>>> Resampler(rate=2.0).execute_max_out(1000)
2000
```
 


        

<hr>



### function dp\_Resampler\_get\_actual\_rate 

_The output-to-input rate execute() really runs at (_ [_**dp\_resamp\_get\_actual\_rate()**_](resamp__core_8h.md#function-dp_resamp_get_actual_rate) _)._
```C++
double dp_Resampler_get_actual_rate (
    const dp_Resampler_state_t * state
) 
```



execute() steps a 32-bit phase, so the rate asked for is cut to a whole step. The two are equal at every power of two; elsewhere this one is just below rate when decimating and just above it when interpolating. The gap shows only in a count that runs for minutes: output `k` of a long stream is at input `k / actual_rate - execute_delay`. execute\_ctrl() takes its step from rate and the control, and is not described by it.



```C++
>>> from doppler.resample import Resampler
>>> r = Resampler(rate=0.5)
>>> r.actual_rate == r.rate
True
>>> r = Resampler(rate=0.3)
>>> 0 < r.rate - r.actual_rate < 1e-9
True
>>> r = Resampler(rate=1.3)
>>> 0 < r.actual_rate - r.rate < 1e-9
True
```





**Parameters:**


* `state` Pointer to a valid dp\_Resampler\_state\_t. 



**Returns:**

Outputs per input, &gt; 0. 





        

<hr>



### function dp\_Resampler\_get\_consumed 

_Input samples the last execute() or execute\_ctrl() took._ 
```C++
size_t dp_Resampler_get_consumed (
    const dp_Resampler_state_t * state
) 
```



Both calls stop when `out` is full and leave the rest of the input unread rather than dropping it. Python's calls make room for the whole block. Equal to the input length when everything fit; otherwise offer `x[consumed:]` (and `ctrl[consumed:]`) to the next call and the output resumes bit-exact (doppler#2643). 0 after create and reset; a call refused for a short `ctrl` leaves it unchanged.



```C++
>>> from doppler.resample import Resampler
>>> import numpy as np
>>> r = Resampler(rate=2.0)
>>> x = np.ones(50000, dtype=np.complex64)
>>> y = r.execute_ctrl(x, np.zeros(50000))
>>> r.consumed == len(x)
True
```





**Parameters:**


* `state` Pointer to a valid dp\_Resampler\_state\_t. 



**Returns:**

Input samples consumed by the last execute() or execute\_ctrl(). 





        

<hr>



### function dp\_Resampler\_get\_ctrl\_acc 

_The control accumulator's fractional phase, in [0, 1)._ 
```C++
double dp_Resampler_get_ctrl_acc (
    const dp_Resampler_state_t * state
) 
```



The timing NCO's state, and the only way to see what a closed timing loop is doing to the sampling instant. `floor(mu * num_phases)` is the polyphase arm the NEXT output will read; a steady value means the loop has settled on a sampling phase, while one that slews and wraps means a residual RATE error it has not absorbed, one input interval per wrap.


Reports the CONTROL accumulator, so it stays 0.0 unless you are driving this object through execute\_ctrl(): the free-running phase used by execute() is a separate accumulator with no accessor.



```C++
>>> from doppler.resample import Resampler
>>> Resampler(rate=1.0).ctrl_acc
0.0
```





**Parameters:**


* `state` Pointer to a valid dp\_Resampler\_state\_t. 



**Returns:**

Control-accumulator phase as a fraction of one input interval. 





        

<hr>



### function dp\_Resampler\_get\_delay 

_Group delay of the interpolator, in input samples: the delay of execute\_ctrl() at every rate, and of execute() at rate &gt;= 1._ 
```C++
double dp_Resampler_get_delay (
    const dp_Resampler_state_t * state
) 
```



The prototype's centre plus the one input the pipeline holds back ([**dp\_resamp\_get\_delay()**](resamp__core_8h.md#function-dp_resamp_get_delay)): output `k` carries the input at `k / rate + (accumulated ctrl) - delay`. 10.5 for the built-in bank. Below unity execute() runs the decimator instead, whose delay is [**dp\_Resampler\_get\_execute\_delay()**](Resampler__core_8h.md#function-dp_resampler_get_execute_delay)'s.



```C++
>>> from doppler.resample import Resampler
>>> Resampler(rate=1.0).delay
10.5
```





**Parameters:**


* `state` Pointer to a valid dp\_Resampler\_state\_t. 



**Returns:**

Group delay in input samples. 





        

<hr>



### function dp\_Resampler\_get\_execute\_delay 

_Group delay of execute(), in input samples, on the path its rate runs (_ [_**dp\_resamp\_get\_execute\_delay()**_](resamp__core_8h.md#function-dp_resamp_get_execute_delay) _)._
```C++
double dp_Resampler_get_execute_delay (
    const dp_Resampler_state_t * state
) 
```



At rate &gt;= 1 it is the delay property's. Below unity execute() runs the decimator, whose delay is `8.5 / rate` input samples for the built-in bank: output `k` of execute() carries the input at `k / actual_rate - execute_delay` from a fresh stream. A caller mapping a position found on the output back to the input subtracts this.



```C++
>>> from doppler.resample import Resampler
>>> Resampler(rate=1.0).execute_delay
10.5
>>> Resampler(rate=0.5).execute_delay
17.0
```





**Parameters:**


* `state` Pointer to a valid dp\_Resampler\_state\_t. 



**Returns:**

Group delay in input samples. 





        

<hr>



### function dp\_Resampler\_get\_num\_phases 

_Number of polyphase branches in the filter bank. Always a power of two. The built-in bank has 4096 phases giving sub-sample timing resolution of 1/4096 of an input sample period._ 
```C++
size_t dp_Resampler_get_num_phases (
    const dp_Resampler_state_t * state
) 
```




```C++
>>> from doppler.resample import Resampler
>>> Resampler(rate=1.0).num_phases
4096
```





**Parameters:**


* `state` Pointer to a valid dp\_Resampler\_state\_t. 



**Returns:**

Number of polyphase arms. 





        

<hr>



### function dp\_Resampler\_get\_num\_taps 

_Taps per polyphase branch. Total prototype filter length is num\_phases \* num\_taps - 1. The built-in bank uses 19 taps per branch._ 
```C++
size_t dp_Resampler_get_num_taps (
    const dp_Resampler_state_t * state
) 
```




```C++
>>> from doppler.resample import Resampler
>>> Resampler(rate=1.0).num_taps
19
```





**Parameters:**


* `state` Pointer to a valid dp\_Resampler\_state\_t. 



**Returns:**

Taps per polyphase arm. 





        

<hr>



### function dp\_Resampler\_get\_rate 

_Get / set the output-to-input sample rate ratio. The setter recomputes the phase increment immediately. On the same side of 1.0 the delay line and phase accumulator are preserved, so in-stream rate changes are glitch-free. Crossing 1.0 switches the engine between its interpolation and decimation modes (the doctest below goes 0.5 -&gt; 1.5); the mode taking over was never advanced, so the crossing resets the state as reset() does, and the output from there on is what a fresh Resampler at the new rate gives. A rate that is not finite and &gt; 0 raises ValueError and leaves the rate as it was._ 
```C++
double dp_Resampler_get_rate (
    const dp_Resampler_state_t * state
) 
```




```C++
>>> from doppler.resample import Resampler
>>> r = Resampler(rate=0.5)
>>> r.rate
0.5
>>> r.rate = 1.5
>>> r.rate
1.5
```





**Parameters:**


* `state` Pointer to a valid dp\_Resampler\_state\_t. 



**Returns:**

Current output-to-input sample rate ratio. 





        

<hr>



### function dp\_Resampler\_get\_state 

_Serialize the resampler's phase + delay-line state into_ `blob` _._
```C++
void dp_Resampler_get_state (
    const dp_Resampler_state_t * state,
    void * blob
) 
```





**Parameters:**


* `state` Pointer to a valid dp\_Resampler\_state\_t. 
* `blob` Destination; must hold [**dp\_Resampler\_state\_bytes()**](Resampler__core_8h.md#function-dp_resampler_state_bytes) bytes. 




        

<hr>



### function dp\_Resampler\_reset 

_Zero the delay line and phase accumulator. Rate and polyphase bank are preserved so the resampler can be resumed at the same ratio. Zeroing state eliminates transient artefacts when starting a new signal burst. The control accumulator read by_ [_**dp\_Resampler\_get\_ctrl\_acc()**_](Resampler__core_8h.md#function-dp_resampler_get_ctrl_acc) _returns to 0.0 as well._
```C++
void dp_Resampler_reset (
    dp_Resampler_state_t * state
) 
```





**Parameters:**


* `state` Pointer to a valid dp\_Resampler\_state\_t.


```C++
>>> from doppler.resample import Resampler
>>> import numpy as np
>>> r = Resampler(rate=2.0)
>>> _ = r.execute(np.ones(64, dtype=np.complex64))
>>> r.reset()
>>> r.rate
2.0
```
 


        

<hr>



### function dp\_Resampler\_set\_rate 

_Set the output-to-input sample rate ratio (see_ [_**dp\_Resampler\_get\_rate()**_](Resampler__core_8h.md#function-dp_resampler_get_rate) _for the mid-stream semantics)._
```C++
int dp_Resampler_set_rate (
    dp_Resampler_state_t * state,
    double rate
) 
```





**Parameters:**


* `state` Pointer to a valid dp\_Resampler\_state\_t. 
* `rate` New ratio; finite and &gt; 0 ([**dp\_resamp\_rate\_ok()**](resamp__core_8h.md#function-dp_resamp_rate_ok)). 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID if `rate` is refused (nothing changes). 





        

<hr>



### function dp\_Resampler\_set\_state 

_Restore state from_ `blob` _._
```C++
int dp_Resampler_set_state (
    dp_Resampler_state_t * state,
    const void * blob
) 
```





**Parameters:**


* `state` Resampler built with the same bank shape as the writer. 
* `blob` Blob from [**dp\_Resampler\_get\_state()**](Resampler__core_8h.md#function-dp_resampler_get_state). 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID if the blob is rejected. 





        

<hr>



### function dp\_Resampler\_state\_bytes 

_Serialized-state byte size (forwarded to the resamp leaf)._ 
```C++
size_t dp_Resampler_state_bytes (
    const dp_Resampler_state_t * state
) 
```





**Parameters:**


* `state` Pointer to a valid dp\_Resampler\_state\_t. 



**Returns:**

Size in bytes of the blob [**dp\_Resampler\_get\_state()**](Resampler__core_8h.md#function-dp_resampler_get_state) writes; the blob carries the resamp leaf's own envelope. 





        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/Resampler/Resampler_core.h`

