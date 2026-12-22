

# File fft\_core.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**fft**](dir_1dec96a47631eec21a10469aab3e9a96.md) **>** [**fft\_core.h**](fft__core_8h.md)

[Go to the source code of this file](fft__core_8h_source.md)

_Per-instance 1-D FFT using pocketfft directly._ [More...](#detailed-description)

* `#include "doppler/clib_common.h"`
* `#include "doppler/dp_parallel.h"`
* `#include "doppler/pocketfft/pocketfft.h"`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_fft\_state**](structdp__fft__state.md) <br>_FFT engine state: two fixed-length pocketfft plans (CF64, CF32) plus a lazily allocated truncation scratch._  |


## Public Types

| Type | Name |
| ---: | :--- |
| typedef struct [**dp\_fft\_state**](structdp__fft__state.md) | [**dp\_fft\_state\_t**](#typedef-dp_fft_state_t)  <br>_FFT engine state: two fixed-length pocketfft plans (CF64, CF32) plus a lazily allocated truncation scratch._  |




















## Public Functions

| Type | Name |
| ---: | :--- |
|  [**dp\_fft\_state\_t**](fft__core_8h.md#typedef-dp_fft_state_t) \* | [**dp\_fft\_create**](#function-dp_fft_create) (size\_t n, int sign, int nthreads) <br>_Allocate a reusable 1-D FFT engine for a fixed length and sign. Two pocketfft plans are created at construction time — one for CF64 and one for CF32 — so execute calls carry no plan-setup overhead. The same instance may be called repeatedly for independent input vectors of the same length._  |
|  void | [**dp\_fft\_destroy**](#function-dp_fft_destroy) ([**dp\_fft\_state\_t**](fft__core_8h.md#typedef-dp_fft_state_t) \* state) <br>_Destroy and free an fft instance._  |
|  size\_t | [**dp\_fft\_execute\_cf32**](#function-dp_fft_execute_cf32) ([**dp\_fft\_state\_t**](fft__core_8h.md#typedef-dp_fft_state_t) \* state, const float \_Complex \* in, size\_t n\_in, float \_Complex \* out, size\_t max\_out) <br>_Compute an out-of-place 1-D DFT on a single-precision complex input. Identical to_ [_**dp\_fft\_execute\_cf64()**_](fft__core_8h.md#function-dp_fft_execute_cf64) _but operates on float \_Complex (CF32) buffers, halving memory bandwidth relative to the double-precision variant. Output is unnormalised;_`in` _and_`out` _must not alias._ |
|  size\_t | [**dp\_fft\_execute\_cf32\_max\_out**](#function-dp_fft_execute_cf32_max_out) ([**dp\_fft\_state\_t**](fft__core_8h.md#typedef-dp_fft_state_t) \* state) <br>_Output capacity for_ [_**dp\_fft\_execute\_cf32()**_](fft__core_8h.md#function-dp_fft_execute_cf32) _._ |
|  size\_t | [**dp\_fft\_execute\_cf64**](#function-dp_fft_execute_cf64) ([**dp\_fft\_state\_t**](fft__core_8h.md#typedef-dp_fft_state_t) \* state, const double \_Complex \* in, size\_t n\_in, double \_Complex \* out, size\_t max\_out) <br>_Compute an out-of-place 1-D DFT on a double-precision complex input. The output is written to a fresh caller-supplied buffer;_ `in` _and_`out` _must not alias. The transform is unnormalised: the inverse DFT (sign=+1) does NOT divide by n. Both buffers must be exactly state-&gt;n elements long._ |
|  size\_t | [**dp\_fft\_execute\_cf64\_max\_out**](#function-dp_fft_execute_cf64_max_out) ([**dp\_fft\_state\_t**](fft__core_8h.md#typedef-dp_fft_state_t) \* state) <br>_Output capacity for_ [_**dp\_fft\_execute\_cf64()**_](fft__core_8h.md#function-dp_fft_execute_cf64) _._ |
|  size\_t | [**dp\_fft\_execute\_ci16**](#function-dp_fft_execute_ci16) ([**dp\_fft\_state\_t**](fft__core_8h.md#typedef-dp_fft_state_t) \* state, const int16\_t \* in, size\_t n\_in, float \_Complex \* out) <br>_Compute an out-of-place 1-D DFT directly on integer IQ (ci16)._ `in` _is interleaved int16 I/Q (2 ints per complex sample, length 2\*n); the result is float \_Complex (CF32). The int-&gt;float scale (v/32768, full-scale ±1.0, matching the cvt module) is folded into the transform's input read, so this is a single fused pass — faster than a separate i16\_to\_f32 conversion followed by_[_**dp\_fft\_execute\_cf32()**_](fft__core_8h.md#function-dp_fft_execute_cf32) _. Output is unnormalised._ |
|  size\_t | [**dp\_fft\_execute\_ci16\_max\_out**](#function-dp_fft_execute_ci16_max_out) ([**dp\_fft\_state\_t**](fft__core_8h.md#typedef-dp_fft_state_t) \* state) <br>_Output capacity for_ [_**dp\_fft\_execute\_ci16()**_](fft__core_8h.md#function-dp_fft_execute_ci16) _._ |
|  size\_t | [**dp\_fft\_execute\_ci8**](#function-dp_fft_execute_ci8) ([**dp\_fft\_state\_t**](fft__core_8h.md#typedef-dp_fft_state_t) \* state, const int8\_t \* in, size\_t n\_in, float \_Complex \* out) <br>_Compute an out-of-place 1-D DFT directly on integer IQ (ci8). As_ [_**dp\_fft\_execute\_ci16()**_](fft__core_8h.md#function-dp_fft_execute_ci16) _but_`in` _is interleaved int8 I/Q (scale v/128)._ |
|  size\_t | [**dp\_fft\_execute\_ci8\_max\_out**](#function-dp_fft_execute_ci8_max_out) ([**dp\_fft\_state\_t**](fft__core_8h.md#typedef-dp_fft_state_t) \* state) <br>_Output capacity for_ [_**dp\_fft\_execute\_ci8()**_](fft__core_8h.md#function-dp_fft_execute_ci8) _._ |
|  size\_t | [**dp\_fft\_execute\_inplace\_cf32**](#function-dp_fft_execute_inplace_cf32) ([**dp\_fft\_state\_t**](fft__core_8h.md#typedef-dp_fft_state_t) \* state, const float \_Complex \* in, size\_t n\_in, float \_Complex \* out, size\_t max\_out) <br>_Copy_ `in` _into_`out` _, then transform_`out` _in-place (CF32). Single-precision variant of_[_**dp\_fft\_execute\_inplace\_cf64()**_](fft__core_8h.md#function-dp_fft_execute_inplace_cf64) _. Copies state-&gt;n CF32 samples from_`in` _to_`out` _, then transforms_`out` _with the CF32 pocketfft plan._`in` _is left unmodified._ |
|  size\_t | [**dp\_fft\_execute\_inplace\_cf32\_max\_out**](#function-dp_fft_execute_inplace_cf32_max_out) ([**dp\_fft\_state\_t**](fft__core_8h.md#typedef-dp_fft_state_t) \* state) <br>_Output capacity for_ [_**dp\_fft\_execute\_inplace\_cf32()**_](fft__core_8h.md#function-dp_fft_execute_inplace_cf32) _._ |
|  size\_t | [**dp\_fft\_execute\_inplace\_cf64**](#function-dp_fft_execute_inplace_cf64) ([**dp\_fft\_state\_t**](fft__core_8h.md#typedef-dp_fft_state_t) \* state, const double \_Complex \* in, size\_t n\_in, double \_Complex \* out, size\_t max\_out) <br>_Copy_ `in` _into_`out` _, then transform_`out` _in-place (CF64). The copy step lets callers preserve their input while keeping the output buffer hot in cache. Semantically identical to_[_**dp\_fft\_execute\_cf64()**_](fft__core_8h.md#function-dp_fft_execute_cf64) _for separate_`in` _/_`out` _pointers; use this variant when the caller already owns_`out` _and wants the result there without a second allocation._ |
|  size\_t | [**dp\_fft\_execute\_inplace\_cf64\_max\_out**](#function-dp_fft_execute_inplace_cf64_max_out) ([**dp\_fft\_state\_t**](fft__core_8h.md#typedef-dp_fft_state_t) \* state) <br>_Output capacity for_ [_**dp\_fft\_execute\_inplace\_cf64()**_](fft__core_8h.md#function-dp_fft_execute_inplace_cf64) _._ |
|  size\_t | [**dp\_fft\_execute\_many\_cf32**](#function-dp_fft_execute_many_cf32) ([**dp\_fft\_state\_t**](fft__core_8h.md#typedef-dp_fft_state_t) \* state, const float \_Complex \* in, size\_t len, size\_t count, ptrdiff\_t in\_stride, ptrdiff\_t in\_dist, const float \_Complex \* w, float \_Complex \* out, ptrdiff\_t out\_stride, ptrdiff\_t out\_dist, size\_t max\_out) <br>_Transform many sequences, each zero-padded to n, at any strides._  |
|  size\_t | [**dp\_fft\_execute\_many\_cf64**](#function-dp_fft_execute_many_cf64) ([**dp\_fft\_state\_t**](fft__core_8h.md#typedef-dp_fft_state_t) \* state, const double \_Complex \* in, size\_t len, size\_t count, ptrdiff\_t in\_stride, ptrdiff\_t in\_dist, const double \_Complex \* w, double \_Complex \* out, ptrdiff\_t out\_stride, ptrdiff\_t out\_dist, size\_t max\_out) <br>_Double-precision_ [_**dp\_fft\_execute\_many\_cf32()**_](fft__core_8h.md#function-dp_fft_execute_many_cf32) _: many sequences, zero-padded to n, at any strides, with the CF64 plan._ |
|  void | [**dp\_fft\_pad\_spectrum**](#function-dp_fft_pad_spectrum) (const float \_Complex \* p, size\_t n, float \_Complex \* q, size\_t m) <br>_Zero-pad a spectrum from_ `n` _bins to_`m` _&gt;=_`n` _, so that its inverse transform interpolates the length-_`n` _sequence._ |
|  void | [**dp\_fft\_reset**](#function-dp_fft_reset) ([**dp\_fft\_state\_t**](fft__core_8h.md#typedef-dp_fft_state_t) \* state) <br>_No-op reset: an FFT keeps no running state between calls._  |
|  size\_t | [**dp\_fft\_smooth\_floor**](#function-dp_fft_smooth_floor) (size\_t n) <br>_The largest 7-smooth length at most_ `n:` _the longest transform no longer than_`n` _whose only prime factors are 2, 3, 5 and 7._ |




























## Detailed Description


Holds two pocketfft plans — one for CF64, one for CF32 — allocated at create time for the requested transform length and sign. One transform runs on one thread; [**dp\_fft\_execute\_many\_cf32()**](fft__core_8h.md#function-dp_fft_execute_many_cf32) / \_cf64() split a batch of sequences across up to nthreads workers (see [**dp\_fft\_create()**](fft__core_8h.md#function-dp_fft_create)).


Lifecycle: 
```C++
#include "doppler/fft/fft_core.h"
static double _Complex in[1024] = { 1 }, out[1024];
dp_fft_state_t *fft = dp_fft_create(1024, -1, 1);
dp_fft_execute_cf64(fft, in, 1024, out, 1024);
dp_fft_destroy(fft);
```
 


    
## Public Types Documentation




### typedef dp\_fft\_state\_t 

_FFT engine state: two fixed-length pocketfft plans (CF64, CF32) plus a lazily allocated truncation scratch._ 
```C++
typedef struct dp_fft_state dp_fft_state_t;
```



Every field but `work_trunc` and the `many_` scratch is config set at [**dp\_fft\_create()**](fft__core_8h.md#function-dp_fft_create); the scratch is allocated by the first call that needs it and holds nothing between calls. Allocate with [**dp\_fft\_create()**](fft__core_8h.md#function-dp_fft_create). 


        

<hr>
## Public Functions Documentation




### function dp\_fft\_create 

_Allocate a reusable 1-D FFT engine for a fixed length and sign. Two pocketfft plans are created at construction time — one for CF64 and one for CF32 — so execute calls carry no plan-setup overhead. The same instance may be called repeatedly for independent input vectors of the same length._ 
```C++
dp_fft_state_t * dp_fft_create (
    size_t n,
    int sign,
    int nthreads
) 
```



`nthreads` workers split [**dp\_fft\_execute\_many\_cf32()**](fft__core_8h.md#function-dp_fft_execute_many_cf32) / \_cf64()'s batch between them, whole sequences each; one transform always runs on one thread, so nthreads changes nothing for a single execute. The split is by sequence and every sequence takes the path (SIMD lanes or one at a time) it takes with one worker, so the output is byte-identical for every nthreads. The helpers are created here, once, and park between calls.


`nthreads` is a switch, not a hint: above 1, every batch of 8 sequences or more is split, up to one worker per 4 sequences, whatever its size. Fewer than 8 run on the caller. Waking a worker costs the same for little work as for much, so a small batch can be slower split; docs/guide/threads.md has the measured sizes.


Threads: the execute calls release the Python GIL, so independent instances run in parallel from Python threads. Each instance brings its own `nthreads` workers, so N instances called at once run up to N \* nthreads threads. One instance is NOT safe to share between threads: two concurrent calls on it race on its plans, scratch and workers. Use one instance per thread (just-makeit#3073 tracks refusing a concurrent call instead).




**Parameters:**


* `n` Transform length in samples (power of two recommended). 
* `sign` -1 for the forward DFT, +1 for the inverse DFT. 
* `nthreads` Workers for a batched call, the caller included: 1 (the default) is serial, &lt;= 0 every usable processor. A worker whose plans cannot be built is dropped, never a failed create; `threads` says how many there are. 



**Returns:**

Heap-allocated state, or NULL when `n` is 0 or an allocation fails. `sign` is not validated. 
```C++
>>> from doppler.spectral import FFT
>>> import numpy as np
>>> fft = FFT(n=4, sign=-1, nthreads=1)
>>> fft.n, fft.sign, fft.threads
(4, -1, 1)
>>> x = np.array([1, 0, 0, 0], dtype=np.complex64)
>>> fft.execute_cf32(x).tolist()
[(1+0j), (1+0j), (1+0j), (1+0j)]
```
 





        

<hr>



### function dp\_fft\_destroy 

_Destroy and free an fft instance._ 
```C++
void dp_fft_destroy (
    dp_fft_state_t * state
) 
```





**Parameters:**


* `state` May be NULL. 




        

<hr>



### function dp\_fft\_execute\_cf32 

_Compute an out-of-place 1-D DFT on a single-precision complex input. Identical to_ [_**dp\_fft\_execute\_cf64()**_](fft__core_8h.md#function-dp_fft_execute_cf64) _but operates on float \_Complex (CF32) buffers, halving memory bandwidth relative to the double-precision variant. Output is unnormalised;_`in` _and_`out` _must not alias._
```C++
size_t dp_fft_execute_cf32 (
    dp_fft_state_t * state,
    const float _Complex * in,
    size_t n_in,
    float _Complex * out,
    size_t max_out
) 
```



It runs natively in single precision (PFFFT) when state-&gt;n is a multiple of 16 with no prime factor above 5; any other length is promoted to double, transformed by pocketfft and narrowed back. The path is chosen by the method, not the input's dtype: in Python `execute_cf32` refuses a complex128 array with TypeError rather than narrowing it, while `execute_cf64` accepts complex64 and widens it.




**Parameters:**


* `state` Allocated FFT engine (non-NULL). 
* `in` Input buffer of length state-&gt;n (CF32, row-major). 
* `n_in` Number of input samples; must equal state-&gt;n; else REFUSED. 
* `out` Output buffer of length &gt;= state-&gt;n (CF32, caller-allocated). 
* `max_out` Capacity of `out` in samples. Normally state-&gt;n; if it is smaller the first max\_out bins are written and the rest of the transform is discarded. 



**Returns:**

min(state-&gt;n, max\_out) bins. If `n_in` is not the required length the call is REFUSED with nothing read, written or counted: SIZE\_MAX in C, ValueError in Python (#1925). 
```C++
>>> from doppler.spectral import FFT
>>> import numpy as np
>>> fft = FFT(n=4, sign=-1)
>>> x = np.ones(4, dtype=np.complex64)
>>> fft.execute_cf32(x).tolist()
[(4+0j), 0j, 0j, 0j]
```
 





        

<hr>



### function dp\_fft\_execute\_cf32\_max\_out 

_Output capacity for_ [_**dp\_fft\_execute\_cf32()**_](fft__core_8h.md#function-dp_fft_execute_cf32) _._
```C++
size_t dp_fft_execute_cf32_max_out (
    dp_fft_state_t * state
) 
```





**Parameters:**


* `state` Allocated FFT engine (non-NULL). 



**Returns:**

state-&gt;n, the number of bins one call writes. 





        

<hr>



### function dp\_fft\_execute\_cf64 

_Compute an out-of-place 1-D DFT on a double-precision complex input. The output is written to a fresh caller-supplied buffer;_ `in` _and_`out` _must not alias. The transform is unnormalised: the inverse DFT (sign=+1) does NOT divide by n. Both buffers must be exactly state-&gt;n elements long._
```C++
size_t dp_fft_execute_cf64 (
    dp_fft_state_t * state,
    const double _Complex * in,
    size_t n_in,
    double _Complex * out,
    size_t max_out
) 
```





**Parameters:**


* `state` Allocated FFT engine (non-NULL). 
* `in` Input buffer of length state-&gt;n (CF64, row-major). 
* `n_in` Number of input samples; must equal state-&gt;n; else REFUSED. 
* `out` Output buffer of length &gt;= state-&gt;n (CF64, caller-allocated). 
* `max_out` Capacity of `out` in samples. Normally state-&gt;n; if it is smaller the first max\_out bins are written and the rest of the transform is discarded. 



**Returns:**

min(state-&gt;n, max\_out) bins. If `n_in` is not the required length the call is REFUSED with nothing read, written or counted: SIZE\_MAX in C, ValueError in Python (#1925). 
```C++
>>> from doppler.spectral import FFT
>>> import numpy as np
>>> fft = FFT(n=4, sign=-1)
>>> x = np.array([1, 0, 0, 0], dtype=np.complex128)
>>> fft.execute_cf64(x).tolist()
[(1+0j), (1+0j), (1+0j), (1+0j)]
```
 





        

<hr>



### function dp\_fft\_execute\_cf64\_max\_out 

_Output capacity for_ [_**dp\_fft\_execute\_cf64()**_](fft__core_8h.md#function-dp_fft_execute_cf64) _._
```C++
size_t dp_fft_execute_cf64_max_out (
    dp_fft_state_t * state
) 
```





**Parameters:**


* `state` Allocated FFT engine (non-NULL). 



**Returns:**

state-&gt;n, the number of bins one call writes. 





        

<hr>



### function dp\_fft\_execute\_ci16 

_Compute an out-of-place 1-D DFT directly on integer IQ (ci16)._ `in` _is interleaved int16 I/Q (2 ints per complex sample, length 2\*n); the result is float \_Complex (CF32). The int-&gt;float scale (v/32768, full-scale ±1.0, matching the cvt module) is folded into the transform's input read, so this is a single fused pass — faster than a separate i16\_to\_f32 conversion followed by_[_**dp\_fft\_execute\_cf32()**_](fft__core_8h.md#function-dp_fft_execute_cf32) _. Output is unnormalised._
```C++
size_t dp_fft_execute_ci16 (
    dp_fft_state_t * state,
    const int16_t * in,
    size_t n_in,
    float _Complex * out
) 
```





**Parameters:**


* `state` Allocated FFT engine (non-NULL). 
* `in` Interleaved int16 I/Q, 2\*state-&gt;n samples. 
* `n_in` Number of complex samples; must equal state-&gt;n; else REFUSED. 
* `out` Output buffer of length &gt;= state-&gt;n (CF32, caller-allocated). 



**Returns:**

n (number of complex samples written). If `n_in` is not the required length the call is REFUSED with nothing read, written or counted: SIZE\_MAX in C, ValueError in Python (#1925). 
```C++
>>> import numpy as np
>>> from doppler.spectral import FFT
>>> fft = FFT(n=4, sign=-1)
>>> iq = np.full(8, 32768 // 4, dtype=np.int16)   # ~0.25 + 0.25j
>>> np.round(fft.execute_ci16(iq).real, 3).tolist()
[1.0, 0.0, 0.0, 0.0]
```
 





        

<hr>



### function dp\_fft\_execute\_ci16\_max\_out 

_Output capacity for_ [_**dp\_fft\_execute\_ci16()**_](fft__core_8h.md#function-dp_fft_execute_ci16) _._
```C++
size_t dp_fft_execute_ci16_max_out (
    dp_fft_state_t * state
) 
```





**Parameters:**


* `state` Allocated FFT engine (non-NULL). 



**Returns:**

state-&gt;n, the number of bins one call writes. 





        

<hr>



### function dp\_fft\_execute\_ci8 

_Compute an out-of-place 1-D DFT directly on integer IQ (ci8). As_ [_**dp\_fft\_execute\_ci16()**_](fft__core_8h.md#function-dp_fft_execute_ci16) _but_`in` _is interleaved int8 I/Q (scale v/128)._
```C++
size_t dp_fft_execute_ci8 (
    dp_fft_state_t * state,
    const int8_t * in,
    size_t n_in,
    float _Complex * out
) 
```





**Parameters:**


* `state` Allocated FFT engine (non-NULL). 
* `in` Interleaved int8 I/Q, 2\*state-&gt;n samples. 
* `n_in` Number of complex samples; must equal state-&gt;n; else REFUSED. 
* `out` Output buffer of length &gt;= state-&gt;n (CF32, caller-allocated). 



**Returns:**

n (number of complex samples written). If `n_in` is not the required length the call is REFUSED with nothing read, written or counted: SIZE\_MAX in C, ValueError in Python (#1925). 
```C++
>>> import numpy as np
>>> from doppler.spectral import FFT
>>> fft = FFT(n=4, sign=-1)
>>> iq = np.full(8, 32, dtype=np.int8)            # 0.25 + 0.25j
>>> np.round(fft.execute_ci8(iq).real, 3).tolist()
[1.0, 0.0, 0.0, 0.0]
```
 





        

<hr>



### function dp\_fft\_execute\_ci8\_max\_out 

_Output capacity for_ [_**dp\_fft\_execute\_ci8()**_](fft__core_8h.md#function-dp_fft_execute_ci8) _._
```C++
size_t dp_fft_execute_ci8_max_out (
    dp_fft_state_t * state
) 
```





**Parameters:**


* `state` Allocated FFT engine (non-NULL). 



**Returns:**

state-&gt;n, the number of bins one call writes. 





        

<hr>



### function dp\_fft\_execute\_inplace\_cf32 

_Copy_ `in` _into_`out` _, then transform_`out` _in-place (CF32). Single-precision variant of_[_**dp\_fft\_execute\_inplace\_cf64()**_](fft__core_8h.md#function-dp_fft_execute_inplace_cf64) _. Copies state-&gt;n CF32 samples from_`in` _to_`out` _, then transforms_`out` _with the CF32 pocketfft plan._`in` _is left unmodified._
```C++
size_t dp_fft_execute_inplace_cf32 (
    dp_fft_state_t * state,
    const float _Complex * in,
    size_t n_in,
    float _Complex * out,
    size_t max_out
) 
```





**Parameters:**


* `state` Allocated FFT engine (non-NULL). 
* `in` Source buffer, state-&gt;n CF32 samples; not modified. 
* `n_in` Number of input samples; must equal state-&gt;n; else REFUSED. 
* `out` Destination buffer, length &gt;= state-&gt;n; must not alias in. 
* `max_out` Capacity of `out` in samples. Normally state-&gt;n; if it is smaller the copy-and-transform happens in scratch and only the first max\_out bins reach `out`. 



**Returns:**

min(state-&gt;n, max\_out) bins. If `n_in` is not the required length the call is REFUSED with nothing read, written or counted: SIZE\_MAX in C, ValueError in Python (#1925). 
```C++
>>> from doppler.spectral import FFT
>>> import numpy as np
>>> fft = FFT(n=4, sign=-1)
>>> x = np.array([1, 0, 0, 0], dtype=np.complex64)
>>> fft.execute_inplace_cf32(x).tolist()
[(1+0j), (1+0j), (1+0j), (1+0j)]
```
 





        

<hr>



### function dp\_fft\_execute\_inplace\_cf32\_max\_out 

_Output capacity for_ [_**dp\_fft\_execute\_inplace\_cf32()**_](fft__core_8h.md#function-dp_fft_execute_inplace_cf32) _._
```C++
size_t dp_fft_execute_inplace_cf32_max_out (
    dp_fft_state_t * state
) 
```





**Parameters:**


* `state` Allocated FFT engine (non-NULL). 



**Returns:**

state-&gt;n, the number of bins one call writes. 





        

<hr>



### function dp\_fft\_execute\_inplace\_cf64 

_Copy_ `in` _into_`out` _, then transform_`out` _in-place (CF64). The copy step lets callers preserve their input while keeping the output buffer hot in cache. Semantically identical to_[_**dp\_fft\_execute\_cf64()**_](fft__core_8h.md#function-dp_fft_execute_cf64) _for separate_`in` _/_`out` _pointers; use this variant when the caller already owns_`out` _and wants the result there without a second allocation._
```C++
size_t dp_fft_execute_inplace_cf64 (
    dp_fft_state_t * state,
    const double _Complex * in,
    size_t n_in,
    double _Complex * out,
    size_t max_out
) 
```





**Parameters:**


* `state` Allocated FFT engine (non-NULL). 
* `in` Source buffer, state-&gt;n CF64 samples; not modified. 
* `n_in` Number of input samples; must equal state-&gt;n; else REFUSED. 
* `out` Destination buffer, length &gt;= state-&gt;n; must not alias in. 
* `max_out` Capacity of `out` in samples. Normally state-&gt;n; if it is smaller the copy-and-transform happens in scratch and only the first max\_out bins reach `out`. 



**Returns:**

min(state-&gt;n, max\_out) bins. If `n_in` is not the required length the call is REFUSED with nothing read, written or counted: SIZE\_MAX in C, ValueError in Python (#1925). 
```C++
>>> from doppler.spectral import FFT
>>> import numpy as np
>>> fft = FFT(n=4, sign=-1)
>>> x = np.array([1, 0, 0, 0], dtype=np.complex128)
>>> fft.execute_inplace_cf64(x).tolist()
[(1+0j), (1+0j), (1+0j), (1+0j)]
```
 





        

<hr>



### function dp\_fft\_execute\_inplace\_cf64\_max\_out 

_Output capacity for_ [_**dp\_fft\_execute\_inplace\_cf64()**_](fft__core_8h.md#function-dp_fft_execute_inplace_cf64) _._
```C++
size_t dp_fft_execute_inplace_cf64_max_out (
    dp_fft_state_t * state
) 
```





**Parameters:**


* `state` Allocated FFT engine (non-NULL). 



**Returns:**

state-&gt;n, the number of bins one call writes. 





        

<hr>



### function dp\_fft\_execute\_many\_cf32 

_Transform many sequences, each zero-padded to n, at any strides._ 
```C++
size_t dp_fft_execute_many_cf32 (
    dp_fft_state_t * state,
    const float _Complex * in,
    size_t len,
    size_t count,
    ptrdiff_t in_stride,
    ptrdiff_t in_dist,
    const float _Complex * w,
    float _Complex * out,
    ptrdiff_t out_stride,
    ptrdiff_t out_dist,
    size_t max_out
) 
```



Runs `count` 1-D transforms of length state-&gt;n in one call. Sequence k (k &lt; count) is the `len` samples at `in[k * in_dist + j * in_stride]` (j &lt; len), each multiplied by `w[j]` when `w` is non-NULL, followed by n - len zeros. Its n bins are written to `out[k * out_dist + b * out_stride]` (b &lt; n). Strides and distances are in ELEMENTS and may be negative, so rows (`in_stride` 1, `in_dist` row length), columns (`in_stride` row length, `in_dist` 1), a slice of either, and a reversed view are all one call with no copy.


Accuracy, not bits: each bin is within B(n) (u sum\_j \|x\_j w\_j\| + 2 n m) of the exact DFT of the sequence weighted exactly and padded, as long as nothing overflows and, when `w` is given, no sample or weight is itself subnormal. u is the unit roundoff (2^-24 for CF32, 2^-53 for CF64) and m the smallest normal number (2^-126, 2^-1022). The 2 n m is what underflow can cost, whether it is gradual or flushed to zero; it is the smaller term once sum\_j \|x\_j w\_j\| is above n 2^-101 (CF32) or n 2^-968 (CF64), and is left out of what follows. Factor n as pocketfft does  fours first, then at most one two, then odd primes  and B(n) = 6 + sum over the factors p of b(p), with b(4) = 10, b(2) = 8 and b(p) = p + 13 for an odd p: B(1024) = 56, B(2046) = 98, B(800) = 70. For an n whose prime factors are all at most 47, B(n) &lt;= 11 log2(n) + 6. B is a guarantee, not an estimate: it is derived for the worst input (docs/design/fft-many-simd.md), and what is typically measured is 1 to 4 u sum\_j \|x\_j w\_j\| at every length test\_fft\_core.c sweeps, 14 to 1400 times less (it prints each length's worst beside its B). To choose between CF32 and CF64, compare those typical figures in each type's u. The same bound holds for [**dp\_fft\_execute\_cf32()**](fft__core_8h.md#function-dp_fft_execute_cf32) and \_cf64() on the one sequence, on every path a length takes. The last bits of a bin differ between platforms and releases. In one build they depend on the sequence and `w` alone, not on the batch size or the sequence's place in it, with one exception: at a length pffft does not take (2046, 90; not a multiple of 16 with no prime factor above 5), a CF32 call runs groups of four sequences in float lanes, about twice as fast, where the compiler has the GCC/Clang vector extension, and the rest one at a time, and the two may round differently. A CF64 call needs no exception: at each length it runs every sequence the same way.


`w` (length `len`) is the place to fuse a per-sample factor that depends only on the position along the transform  a window, or the quadratic phase exp(-j pi r t\_j^2) that de-chirps a Doppler rate (#3746); with NULL a sequence that is contiguous and already n long is transformed where it lies.


The geometry is checked before anything is read or written. `out` must not overlap `in` or `w`, and distinct (k, b) must address distinct elements of `out`; neither is checked. The plan keeps scratch that grows with n, allocated by the first call that needs it. For CF64 that is 64 bytes a point per thread for contiguous sequences and 96 or 160 for strided ones, and the first batch pays for the new pages: 8 rows of 65536 points took 2.9 to 3.1 ms and then 1.5 on one aarch64 machine (`make bench-fft-gather64-sweep` prints it). When the allocator refuses it the call runs with less, down to O(n): a refusal costs speed and nothing else, and only that O(n) floor, like any grow-on-demand buffer here, aborts on exhaustion; none of it is ever a refusal of the call. A CF64 batch of whole contiguous sequences without weights has no such floor: refused its scratch, it runs one sequence at a time where they lie. Not safe to call on one state from two threads.




**Parameters:**


* `state` Allocated FFT engine (non-NULL). 
* `in` First sample of sequence 0. 
* `len` Samples per sequence, 1 &lt;= len &lt;= state-&gt;n. 
* `count` Number of sequences; 0 does nothing and returns 0. 
* `in_stride` Elements between consecutive samples of a sequence. 
* `in_dist` Elements between the first samples of consecutive sequences. 
* `w` `len` weights, or NULL for none. 
* `out` Bin 0 of sequence 0. 
* `out_stride` Elements between consecutive bins; non-zero. 
* `out_dist` Elements between bin 0 of consecutive sequences. 
* `max_out` Output elements the caller has room for; must be at least count \* state-&gt;n. 



**Returns:**

count \* state-&gt;n. If `len` is 0 or above state-&gt;n, `out_stride` is 0, count \* n overflows, or `max_out` is short, the call is REFUSED with nothing read, written or counted: SIZE\_MAX in C, ValueError in Python. 
```C++
#include <complex.h>
#include "doppler/fft/fft_core.h"
int main(void) {
  // three rows of a 3 x 2 matrix, each zero-padded to 4 points
  float _Complex x[6] = { 1, 1, 2, 0, 0, 1 }, y[12];
  dp_fft_state_t *f = dp_fft_create(4, -1, 1);
  size_t got = dp_fft_execute_many_cf32(f, x, 2, 3, 1, 2, NULL,
                                        y, 1, 4, 12);
  dp_fft_destroy(f);
  // row 0 is {1, 1, 0, 0}: its DC bin is 2
  return !(got == 12 && crealf(y[0]) == 2.0f);
}
```
 





        

<hr>



### function dp\_fft\_execute\_many\_cf64 

_Double-precision_ [_**dp\_fft\_execute\_many\_cf32()**_](fft__core_8h.md#function-dp_fft_execute_many_cf32) _: many sequences, zero-padded to n, at any strides, with the CF64 plan._
```C++
size_t dp_fft_execute_many_cf64 (
    dp_fft_state_t * state,
    const double _Complex * in,
    size_t len,
    size_t count,
    ptrdiff_t in_stride,
    ptrdiff_t in_dist,
    const double _Complex * w,
    double _Complex * out,
    ptrdiff_t out_stride,
    ptrdiff_t out_dist,
    size_t max_out
) 
```



Every rule of [**dp\_fft\_execute\_many\_cf32()**](fft__core_8h.md#function-dp_fft_execute_many_cf32) holds, with CF64 samples, weights and bins, u = 2^-53.


The last bits of a bin may differ from [**dp\_fft\_execute\_cf64()**](fft__core_8h.md#function-dp_fft_execute_cf64)'s on the same sequence, weighted: where the compiler has the GCC/Clang vector extension this call runs two sequences at a time (#3768), at every length but one pocketfft runs by Bluestein. Each result is within B(n) u sum\_j \|x\_j w\_j\| of the exact DFT, so the two are within 2 B(n) u sum\_j \|x\_j w\_j\| of each other. What is typically measured is 1 to 2 u sum\_j \|x\_j w\_j\|; test\_fft\_core.c prints the difference at each length it runs.




**Parameters:**


* `state` Allocated FFT engine (non-NULL). 
* `in` First sample of sequence 0. 
* `len` Samples per sequence, 1 &lt;= len &lt;= state-&gt;n. 
* `count` Number of sequences; 0 does nothing and returns 0. 
* `in_stride` Elements between consecutive samples of a sequence. 
* `in_dist` Elements between the first samples of consecutive sequences. 
* `w` `len` weights, or NULL for none. 
* `out` Bin 0 of sequence 0. 
* `out_stride` Elements between consecutive bins; non-zero. 
* `out_dist` Elements between bin 0 of consecutive sequences. 
* `max_out` Output elements the caller has room for; must be at least count \* state-&gt;n. 



**Returns:**

count \* state-&gt;n, or SIZE\_MAX (REFUSED, nothing touched) on the geometry [**dp\_fft\_execute\_many\_cf32()**](fft__core_8h.md#function-dp_fft_execute_many_cf32) refuses. 





        

<hr>



### function dp\_fft\_pad\_spectrum 

_Zero-pad a spectrum from_ `n` _bins to_`m` _&gt;=_`n` _, so that its inverse transform interpolates the length-_`n` _sequence._
```C++
void dp_fft_pad_spectrum (
    const float _Complex * p,
    size_t n,
    float _Complex * q,
    size_t m
) 
```



The low half of `p` (bins 0 … n/2) goes to the start of `q`, the high (negative-frequency) half to its end, and the bins between are zero. For an even `n` the Nyquist bin belongs to both halves, so it is split in two: half at +n/2, half at m - n/2. Output k of the length-`m` inverse of `q` is then the band-limited interpolation of the length-`n` inverse of `p` at k \* n / m of its samples  unnormalised inverse transforms, as dp\_fft gives  so when `n` divides `m` every m/n-th output is exactly a sample of it (it matches scipy.signal.resample to machine precision). A circular correlation stays circular: this is how a code-period correlation is read on a finer, or a faster, lag grid without changing what it computes. `m` == `n` is a copy.




**Parameters:**


* `p` Input spectrum, `n` bins in FFT order. 
* `n` Bins in `p`, at least 1. 
* `q` Output, `m` bins; must not overlap `p`. 
* `m` Bins in `q`, at least `n`. Outside that domain (n == 0, or m &lt; n) nothing is written. 
```C++
#include <assert.h>
#include <complex.h>
#include <math.h>
#include "doppler/fft/fft_core.h"
int main (void)
{
  // a 6-sample sequence read on an 8-point grid
  float _Complex x[6] = { 1, 2, 3, 2, 1, 0 }, X[6], Q[8], y[8];
  dp_fft_state_t *f = dp_fft_create (6, -1, 1);
  dp_fft_state_t *g = dp_fft_create (8, +1, 1);
  dp_fft_execute_cf32 (f, x, 6, X, 6);
  dp_fft_pad_spectrum (X, 6, Q, 8);
  dp_fft_execute_cf32 (g, Q, 8, y, 8);
  assert (fabsf (crealf (y[0]) / 6 - 1.0f) < 1e-5f); // lag 0 kept
  dp_fft_destroy (f);
  dp_fft_destroy (g);
  return 0;
}
```
 




        

<hr>



### function dp\_fft\_reset 

_No-op reset: an FFT keeps no running state between calls._ 
```C++
void dp_fft_reset (
    dp_fft_state_t * state
) 
```





**Parameters:**


* `state` FFT engine (unused). 




        

<hr>



### function dp\_fft\_smooth\_floor 

_The largest 7-smooth length at most_ `n:` _the longest transform no longer than_`n` _whose only prime factors are 2, 3, 5 and 7._
```C++
size_t dp_fft_smooth_floor (
    size_t n
) 
```



pocketfft's cost tracks the factorization of the length, not its size. It has its own passes for 2, 3, 4, 5, 7 and 11; a prime factor of 13 or more goes the generic way. Measured at the async-DSSS design point (a slow-time axis of 2D points, one thread, doppler#2457): D = 13 cost 1.22x D = 12, D = 23 1.35x D = 21, and D = 94 (2 x 47) 1.46x D = 90, while a factor of 7 cost 3-5% over its 5-smooth neighbours. A caller free to choose a length at or below a bound  a coherent depth, a block size  rounds the bound down with this. The round-down gives up at most about 9% of the length (11 -&gt; 10) and less as `n` grows. A caller whose length is fixed by the signal (a code period) cannot use it.




**Parameters:**


* `n` Upper bound on the length. 



**Returns:**

The largest m &lt;= `n` with m = 2^a 3^b 5^c 7^d; 0 when `n` is 0. 
```C++
#include <assert.h>
#include "doppler/fft/fft_core.h"
int main (void)
{
  assert (dp_fft_smooth_floor (94) == 90);   // 2 x 47 -> 2 x 3^2 x 5
  assert (dp_fft_smooth_floor (96) == 96);   // already smooth
  assert (dp_fft_smooth_floor (14) == 14);   // 2 x 7 is kept
  assert (dp_fft_smooth_floor (13) == 12);   // a prime of 13 is not
  assert (dp_fft_smooth_floor (407) == 405); // 11 x 37 -> 3^4 x 5
  assert (dp_fft_smooth_floor (1) == 1);
  return 0;
}
```
 





        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/fft/fft_core.h`

