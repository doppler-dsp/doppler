

# File fft2d\_core.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**fft2d**](dir_384db21119e775e355fd287e1a7652d5.md) **>** [**fft2d\_core.h**](fft2d__core_8h.md)

[Go to the source code of this file](fft2d__core_8h_source.md)

_Per-instance 2-D FFT using pocketfft directly._ [More...](#detailed-description)

* `#include "doppler/clib_common.h"`
* `#include "doppler/pocketfft/pocketfft.h"`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_fft2d\_state\_t**](structdp__fft2d__state__t.md) <br>_2-D FFT engine state: two fixed ny x nx plans plus scratch._  |






















## Public Functions

| Type | Name |
| ---: | :--- |
|  [**dp\_fft2d\_state\_t**](structdp__fft2d__state__t.md) \* | [**dp\_fft2d\_create**](#function-dp_fft2d_create) (size\_t ny, size\_t nx, int sign, int nthreads) <br>_Allocate a reusable 2-D FFT engine for a fixed ny×nx grid. Two pocketfft 2-D plans are built at construction time — one CF64, one CF32. All execute calls accept and return flat row-major arrays of length ny\*nx; the Python layer may reshape them with .reshape(ny, nx)._ `nthreads` _is accepted for API parity but ignored. Threads: the execute calls release the Python GIL, so independent instances run in parallel from Python threads. One instance is NOT safe to share between threads: two concurrent calls on it race on its plan and scratch. Use one instance per thread (just-makeit#3073 tracks refusing a concurrent call instead)._ |
|  void | [**dp\_fft2d\_destroy**](#function-dp_fft2d_destroy) ([**dp\_fft2d\_state\_t**](structdp__fft2d__state__t.md) \* state) <br>_Destroy and free an fft2d instance._  |
|  size\_t | [**dp\_fft2d\_execute\_cf32**](#function-dp_fft2d_execute_cf32) ([**dp\_fft2d\_state\_t**](structdp__fft2d__state__t.md) \* state, const float \_Complex \* in, size\_t n\_in, float \_Complex \* out, size\_t max\_out) <br>_Compute an out-of-place 2-D DFT on a single-precision complex grid. Single-precision variant of_ [_**dp\_fft2d\_execute\_cf64()**_](fft2d__core_8h.md#function-dp_fft2d_execute_cf64) _. Accepts and returns flat row-major CF32 arrays of length ny\*nx. Output is unnormalised;_`in` _and_`out` _must not alias._ |
|  size\_t | [**dp\_fft2d\_execute\_cf32\_max\_out**](#function-dp_fft2d_execute_cf32_max_out) ([**dp\_fft2d\_state\_t**](structdp__fft2d__state__t.md) \* state) <br>_Output capacity_ [_**dp\_fft2d\_execute\_cf32()**_](fft2d__core_8h.md#function-dp_fft2d_execute_cf32) _needs._ |
|  size\_t | [**dp\_fft2d\_execute\_cf64**](#function-dp_fft2d_execute_cf64) ([**dp\_fft2d\_state\_t**](structdp__fft2d__state__t.md) \* state, const double \_Complex \* in, size\_t n\_in, double \_Complex \* out, size\_t max\_out) <br>_Compute an out-of-place 2-D DFT on a double-precision complex grid._ `in` _is a flat row-major CF64 array of length ny\*nx. The output is written to the caller-supplied_`out` _buffer (also ny\*nx); the two must not alias. The transform is unnormalised._ |
|  size\_t | [**dp\_fft2d\_execute\_cf64\_max\_out**](#function-dp_fft2d_execute_cf64_max_out) ([**dp\_fft2d\_state\_t**](structdp__fft2d__state__t.md) \* state) <br>_Output capacity_ [_**dp\_fft2d\_execute\_cf64()**_](fft2d__core_8h.md#function-dp_fft2d_execute_cf64) _needs._ |
|  size\_t | [**dp\_fft2d\_execute\_inplace\_cf32**](#function-dp_fft2d_execute_inplace_cf32) ([**dp\_fft2d\_state\_t**](structdp__fft2d__state__t.md) \* state, const float \_Complex \* in, size\_t n\_in, float \_Complex \* out, size\_t max\_out) <br>_Copy_ `in` _into_`out` _, then transform_`out` _in-place (CF32 2-D). Single-precision variant of_[_**dp\_fft2d\_execute\_inplace\_cf64()**_](fft2d__core_8h.md#function-dp_fft2d_execute_inplace_cf64) _. Copies ny\*nx CF32 samples then applies the CF32 2-D pocketfft plan to_`out` _._ |
|  size\_t | [**dp\_fft2d\_execute\_inplace\_cf32\_max\_out**](#function-dp_fft2d_execute_inplace_cf32_max_out) ([**dp\_fft2d\_state\_t**](structdp__fft2d__state__t.md) \* state) <br>_Output capacity_ [_**dp\_fft2d\_execute\_inplace\_cf32()**_](fft2d__core_8h.md#function-dp_fft2d_execute_inplace_cf32) _needs._ |
|  size\_t | [**dp\_fft2d\_execute\_inplace\_cf64**](#function-dp_fft2d_execute_inplace_cf64) ([**dp\_fft2d\_state\_t**](structdp__fft2d__state__t.md) \* state, const double \_Complex \* in, size\_t n\_in, double \_Complex \* out, size\_t max\_out) <br>_Copy_ `in` _into_`out` _, then transform_`out` _in-place (CF64 2-D). The ny\*nx CF64 samples from_`in` _are first memcpy'd to_`out` _; the 2-D DFT is then applied to_`out` _in-place._`in` _is left unmodified. Useful when the caller owns_`out` _and wants to preserve_`in` _._ |
|  size\_t | [**dp\_fft2d\_execute\_inplace\_cf64\_max\_out**](#function-dp_fft2d_execute_inplace_cf64_max_out) ([**dp\_fft2d\_state\_t**](structdp__fft2d__state__t.md) \* state) <br>_Output capacity_ [_**dp\_fft2d\_execute\_inplace\_cf64()**_](fft2d__core_8h.md#function-dp_fft2d_execute_inplace_cf64) _needs._ |
|  void | [**dp\_fft2d\_reset**](#function-dp_fft2d_reset) ([**dp\_fft2d\_state\_t**](structdp__fft2d__state__t.md) \* state) <br>_No-op reset (plans are immutable after creation)._  |




























## Detailed Description


Holds two pocketfft plans — one CF64, one CF32 — for an ny × nx row-major transform. Input and output arrays are flat buffers of length ny\*nx; the Python wrapper class reshapes them. nthreads is accepted for API compatibility but ignored.


Lifecycle: 
```C++
dp_fft2d_state_t *fft = dp_fft2d_create(64, 64, -1, 1);
double _Complex out[64 * 64];
dp_fft2d_execute_cf64(fft, in, 64 * 64, out, 64 * 64);
dp_fft2d_destroy(fft);
```
 


    
## Public Functions Documentation




### function dp\_fft2d\_create 

_Allocate a reusable 2-D FFT engine for a fixed ny×nx grid. Two pocketfft 2-D plans are built at construction time — one CF64, one CF32. All execute calls accept and return flat row-major arrays of length ny\*nx; the Python layer may reshape them with .reshape(ny, nx)._ `nthreads` _is accepted for API parity but ignored. Threads: the execute calls release the Python GIL, so independent instances run in parallel from Python threads. One instance is NOT safe to share between threads: two concurrent calls on it race on its plan and scratch. Use one instance per thread (just-makeit#3073 tracks refusing a concurrent call instead)._
```C++
dp_fft2d_state_t * dp_fft2d_create (
    size_t ny,
    size_t nx,
    int sign,
    int nthreads
) 
```





**Parameters:**


* `ny` Number of rows (outer dimension). 
* `nx` Number of columns (inner dimension). 
* `sign` -1 for the forward DFT, +1 for the inverse DFT. 
* `nthreads` Accepted for API compatibility; ignored. 



**Returns:**

Heap-allocated state, or NULL if allocation or either plan build fails. Free with [**dp\_fft2d\_destroy()**](fft2d__core_8h.md#function-dp_fft2d_destroy). 
```C++
>>> from doppler.spectral import FFT2D
>>> import numpy as np
>>> fft2d = FFT2D(ny=4, nx=4, sign=-1, nthreads=1)
>>> fft2d.ny, fft2d.nx, fft2d.sign
(4, 4, -1)
>>> x = np.zeros(16, dtype=np.complex64); x[0] = 1.0
>>> out = fft2d.execute_cf32(x)
>>> out.shape, out.dtype
((16,), dtype('complex64'))
>>> bool(np.allclose(out, 1.0))
True
```
 





        

<hr>



### function dp\_fft2d\_destroy 

_Destroy and free an fft2d instance._ 
```C++
void dp_fft2d_destroy (
    dp_fft2d_state_t * state
) 
```





**Parameters:**


* `state` May be NULL. 




        

<hr>



### function dp\_fft2d\_execute\_cf32 

_Compute an out-of-place 2-D DFT on a single-precision complex grid. Single-precision variant of_ [_**dp\_fft2d\_execute\_cf64()**_](fft2d__core_8h.md#function-dp_fft2d_execute_cf64) _. Accepts and returns flat row-major CF32 arrays of length ny\*nx. Output is unnormalised;_`in` _and_`out` _must not alias._
```C++
size_t dp_fft2d_execute_cf32 (
    dp_fft2d_state_t * state,
    const float _Complex * in,
    size_t n_in,
    float _Complex * out,
    size_t max_out
) 
```





**Parameters:**


* `state` Allocated FFT2D engine (non-NULL). 
* `in` Flat row-major CF32 input, length ny\*nx. 
* `n_in` Number of input samples; must equal ny\*nx; else REFUSED. 
* `out` Flat row-major CF32 output, length &gt;= ny\*nx (caller-allocated). 
* `max_out` Capacity of `out` in samples. Normally ny\*nx; if it is smaller the first max\_out samples of the transform are written and the rest is discarded. 



**Returns:**

min(ny\*nx, max\_out) samples. If `n_in` is not the required length the call is REFUSED with nothing read, written or counted: SIZE\_MAX in C, ValueError in Python (#1925). 
```C++
>>> from doppler.spectral import FFT2D
>>> import numpy as np
>>> fft2d = FFT2D(ny=4, nx=4, sign=-1)
>>> x = np.zeros(16, dtype=np.complex64); x[0] = 1.0
>>> out = fft2d.execute_cf32(x)
>>> out.shape, out.dtype
((16,), dtype('complex64'))
>>> bool(np.allclose(out, 1.0))
True
```
 





        

<hr>



### function dp\_fft2d\_execute\_cf32\_max\_out 

_Output capacity_ [_**dp\_fft2d\_execute\_cf32()**_](fft2d__core_8h.md#function-dp_fft2d_execute_cf32) _needs._
```C++
size_t dp_fft2d_execute_cf32_max_out (
    dp_fft2d_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

ny \* nx samples. 





        

<hr>



### function dp\_fft2d\_execute\_cf64 

_Compute an out-of-place 2-D DFT on a double-precision complex grid._ `in` _is a flat row-major CF64 array of length ny\*nx. The output is written to the caller-supplied_`out` _buffer (also ny\*nx); the two must not alias. The transform is unnormalised._
```C++
size_t dp_fft2d_execute_cf64 (
    dp_fft2d_state_t * state,
    const double _Complex * in,
    size_t n_in,
    double _Complex * out,
    size_t max_out
) 
```





**Parameters:**


* `state` Allocated FFT2D engine (non-NULL). 
* `in` Flat row-major CF64 input, length ny\*nx. 
* `n_in` Number of input samples; must equal ny\*nx; else REFUSED. 
* `out` Flat row-major CF64 output, length &gt;= ny\*nx (caller-allocated). 
* `max_out` Capacity of `out` in samples. Normally ny\*nx; if it is smaller the first max\_out samples of the transform are written and the rest is discarded. 



**Returns:**

min(ny\*nx, max\_out) samples. If `n_in` is not the required length the call is REFUSED with nothing read, written or counted: SIZE\_MAX in C, ValueError in Python (#1925). 
```C++
>>> from doppler.spectral import FFT2D
>>> import numpy as np
>>> fft2d = FFT2D(ny=4, nx=4, sign=-1)
>>> x = np.zeros(16, dtype=np.complex128); x[0] = 1.0
>>> out = fft2d.execute_cf64(x)
>>> out.shape, out.dtype
((16,), dtype('complex128'))
>>> bool(np.allclose(out, 1.0))
True
```
 





        

<hr>



### function dp\_fft2d\_execute\_cf64\_max\_out 

_Output capacity_ [_**dp\_fft2d\_execute\_cf64()**_](fft2d__core_8h.md#function-dp_fft2d_execute_cf64) _needs._
```C++
size_t dp_fft2d_execute_cf64_max_out (
    dp_fft2d_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

ny \* nx samples. 





        

<hr>



### function dp\_fft2d\_execute\_inplace\_cf32 

_Copy_ `in` _into_`out` _, then transform_`out` _in-place (CF32 2-D). Single-precision variant of_[_**dp\_fft2d\_execute\_inplace\_cf64()**_](fft2d__core_8h.md#function-dp_fft2d_execute_inplace_cf64) _. Copies ny\*nx CF32 samples then applies the CF32 2-D pocketfft plan to_`out` _._
```C++
size_t dp_fft2d_execute_inplace_cf32 (
    dp_fft2d_state_t * state,
    const float _Complex * in,
    size_t n_in,
    float _Complex * out,
    size_t max_out
) 
```





**Parameters:**


* `state` Allocated FFT2D engine (non-NULL). 
* `in` Source, ny\*nx CF32 flat row-major; not modified. 
* `n_in` Number of input samples; must equal ny\*nx; else REFUSED. 
* `out` Destination, length &gt;= ny\*nx; must not alias in. 
* `max_out` Capacity of `out` in samples. Normally ny\*nx; if it is smaller the copy-and-transform happens in scratch and only the first max\_out samples reach `out`. 



**Returns:**

min(ny\*nx, max\_out) samples. If `n_in` is not the required length the call is REFUSED with nothing read, written or counted: SIZE\_MAX in C, ValueError in Python (#1925). 
```C++
>>> from doppler.spectral import FFT2D
>>> import numpy as np
>>> fft2d = FFT2D(ny=4, nx=4, sign=-1)
>>> x = np.zeros(16, dtype=np.complex64); x[0] = 1.0
>>> out = fft2d.execute_inplace_cf32(x)
>>> bool(np.allclose(out, 1.0))
True
```
 





        

<hr>



### function dp\_fft2d\_execute\_inplace\_cf32\_max\_out 

_Output capacity_ [_**dp\_fft2d\_execute\_inplace\_cf32()**_](fft2d__core_8h.md#function-dp_fft2d_execute_inplace_cf32) _needs._
```C++
size_t dp_fft2d_execute_inplace_cf32_max_out (
    dp_fft2d_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

ny \* nx samples. 





        

<hr>



### function dp\_fft2d\_execute\_inplace\_cf64 

_Copy_ `in` _into_`out` _, then transform_`out` _in-place (CF64 2-D). The ny\*nx CF64 samples from_`in` _are first memcpy'd to_`out` _; the 2-D DFT is then applied to_`out` _in-place._`in` _is left unmodified. Useful when the caller owns_`out` _and wants to preserve_`in` _._
```C++
size_t dp_fft2d_execute_inplace_cf64 (
    dp_fft2d_state_t * state,
    const double _Complex * in,
    size_t n_in,
    double _Complex * out,
    size_t max_out
) 
```





**Parameters:**


* `state` Allocated FFT2D engine (non-NULL). 
* `in` Source, ny\*nx CF64 flat row-major; not modified. 
* `n_in` Number of input samples; must equal ny\*nx; else REFUSED. 
* `out` Destination, length &gt;= ny\*nx; must not alias in. 
* `max_out` Capacity of `out` in samples. Normally ny\*nx; if it is smaller the copy-and-transform happens in scratch and only the first max\_out samples reach `out`. 



**Returns:**

min(ny\*nx, max\_out) samples. If `n_in` is not the required length the call is REFUSED with nothing read, written or counted: SIZE\_MAX in C, ValueError in Python (#1925). 
```C++
>>> from doppler.spectral import FFT2D
>>> import numpy as np
>>> fft2d = FFT2D(ny=4, nx=4, sign=-1)
>>> x = np.zeros(16, dtype=np.complex128); x[0] = 1.0
>>> out = fft2d.execute_inplace_cf64(x)
>>> bool(np.allclose(out, 1.0))
True
```
 





        

<hr>



### function dp\_fft2d\_execute\_inplace\_cf64\_max\_out 

_Output capacity_ [_**dp\_fft2d\_execute\_inplace\_cf64()**_](fft2d__core_8h.md#function-dp_fft2d_execute_inplace_cf64) _needs._
```C++
size_t dp_fft2d_execute_inplace_cf64_max_out (
    dp_fft2d_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

ny \* nx samples. 





        

<hr>



### function dp\_fft2d\_reset 

_No-op reset (plans are immutable after creation)._ 
```C++
void dp_fft2d_reset (
    dp_fft2d_state_t * state
) 
```





**Parameters:**


* `state` Unused; may be any value. 




        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/fft2d/fft2d_core.h`

