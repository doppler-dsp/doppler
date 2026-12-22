

# File fft2d\_core.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**fft2d**](dir_384db21119e775e355fd287e1a7652d5.md) **>** [**fft2d\_core.h**](fft2d__core_8h.md)

[Go to the source code of this file](fft2d__core_8h_source.md)

_Per-instance 2-D FFT: the rows, then the columns._ [More...](#detailed-description)

* `#include "doppler/clib_common.h"`
* `#include "doppler/fft/fft_core.h"`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_fft2d\_state\_t**](structdp__fft2d__state__t.md) <br>_2-D FFT engine state: a row and a column 1-D engine plus scratch._  |






















## Public Functions

| Type | Name |
| ---: | :--- |
|  [**dp\_fft2d\_state\_t**](structdp__fft2d__state__t.md) \* | [**dp\_fft2d\_create**](#function-dp_fft2d_create) (size\_t ny, size\_t nx, int sign, int nthreads) <br>_Allocate a reusable 2-D FFT engine for a fixed ny×nx grid. A length-nx and a length-ny 1-D engine (_ [_**dp\_fft\_create()**_](fft__core_8h.md#function-dp_fft_create) _) are built at construction time; the grid between their passes is allocated by the first execute. All execute calls accept and return flat row-major arrays of length ny\*nx; the Python layer may reshape them with .reshape(ny, nx)._ |
|  void | [**dp\_fft2d\_destroy**](#function-dp_fft2d_destroy) ([**dp\_fft2d\_state\_t**](structdp__fft2d__state__t.md) \* state) <br>_Destroy and free an fft2d instance._  |
|  size\_t | [**dp\_fft2d\_execute\_cf32**](#function-dp_fft2d_execute_cf32) ([**dp\_fft2d\_state\_t**](structdp__fft2d__state__t.md) \* state, const float \_Complex \* in, size\_t n\_in, float \_Complex \* out, size\_t max\_out) <br>_Compute an out-of-place 2-D DFT on a single-precision complex grid. Single-precision variant of_ [_**dp\_fft2d\_execute\_cf64()**_](fft2d__core_8h.md#function-dp_fft2d_execute_cf64) _. Accepts and returns flat row-major CF32 arrays of length ny\*nx. Output is unnormalised;_`in` _and_`out` _must not alias._ |
|  size\_t | [**dp\_fft2d\_execute\_cf32\_max\_out**](#function-dp_fft2d_execute_cf32_max_out) ([**dp\_fft2d\_state\_t**](structdp__fft2d__state__t.md) \* state) <br>_Output capacity_ [_**dp\_fft2d\_execute\_cf32()**_](fft2d__core_8h.md#function-dp_fft2d_execute_cf32) _needs._ |
|  size\_t | [**dp\_fft2d\_execute\_cf64**](#function-dp_fft2d_execute_cf64) ([**dp\_fft2d\_state\_t**](structdp__fft2d__state__t.md) \* state, const double \_Complex \* in, size\_t n\_in, double \_Complex \* out, size\_t max\_out) <br>_Compute an out-of-place 2-D DFT on a double-precision complex grid._ `in` _is a flat row-major CF64 array of length ny\*nx. The output is written to the caller-supplied_`out` _buffer (also ny\*nx); the two must not alias. The transform is unnormalised._ |
|  size\_t | [**dp\_fft2d\_execute\_cf64\_max\_out**](#function-dp_fft2d_execute_cf64_max_out) ([**dp\_fft2d\_state\_t**](structdp__fft2d__state__t.md) \* state) <br>_Output capacity_ [_**dp\_fft2d\_execute\_cf64()**_](fft2d__core_8h.md#function-dp_fft2d_execute_cf64) _needs._ |
|  size\_t | [**dp\_fft2d\_execute\_inplace\_cf32**](#function-dp_fft2d_execute_inplace_cf32) ([**dp\_fft2d\_state\_t**](structdp__fft2d__state__t.md) \* state, const float \_Complex \* in, size\_t n\_in, float \_Complex \* out, size\_t max\_out) <br>_2-D DFT of_ `in` _into_`out` _(CF32). Single-precision variant of_[_**dp\_fft2d\_execute\_inplace\_cf64()**_](fft2d__core_8h.md#function-dp_fft2d_execute_inplace_cf64) _:_`out` _receives the same result as_[_**dp\_fft2d\_execute\_cf32()**_](fft2d__core_8h.md#function-dp_fft2d_execute_cf32) _._ |
|  size\_t | [**dp\_fft2d\_execute\_inplace\_cf32\_max\_out**](#function-dp_fft2d_execute_inplace_cf32_max_out) ([**dp\_fft2d\_state\_t**](structdp__fft2d__state__t.md) \* state) <br>_Output capacity_ [_**dp\_fft2d\_execute\_inplace\_cf32()**_](fft2d__core_8h.md#function-dp_fft2d_execute_inplace_cf32) _needs._ |
|  size\_t | [**dp\_fft2d\_execute\_inplace\_cf64**](#function-dp_fft2d_execute_inplace_cf64) ([**dp\_fft2d\_state\_t**](structdp__fft2d__state__t.md) \* state, const double \_Complex \* in, size\_t n\_in, double \_Complex \* out, size\_t max\_out) <br>_2-D DFT of_ `in` _into_`out` _(CF64)._`out` _receives the 2-D DFT of the ny\*nx CF64 samples of_`in` _, which is left unmodified: the same result as_[_**dp\_fft2d\_execute\_cf64()**_](fft2d__core_8h.md#function-dp_fft2d_execute_cf64) _, kept for callers written against the copy-then-transform form. Useful when the caller owns_`out` _and wants to preserve_`in` _._ |
|  size\_t | [**dp\_fft2d\_execute\_inplace\_cf64\_max\_out**](#function-dp_fft2d_execute_inplace_cf64_max_out) ([**dp\_fft2d\_state\_t**](structdp__fft2d__state__t.md) \* state) <br>_Output capacity_ [_**dp\_fft2d\_execute\_inplace\_cf64()**_](fft2d__core_8h.md#function-dp_fft2d_execute_inplace_cf64) _needs._ |
|  void | [**dp\_fft2d\_reset**](#function-dp_fft2d_reset) ([**dp\_fft2d\_state\_t**](structdp__fft2d__state__t.md) \* state) <br>_No-op reset (plans are immutable after creation)._  |




























## Detailed Description


A 2-D DFT is separable, so it is computed as two passes of 1-D transforms through [**dp\_fft\_execute\_many\_cf32()**](fft__core_8h.md#function-dp_fft_execute_many_cf32) / \_cf64(): the ny rows of length nx into a grid-sized work buffer, then the nx columns of length ny from there into the caller's output. Each pass is the 1-D engine's own batched path (pffft, SIMD lanes, or pocketfft one at a time), so the 2-D transform is held to the 1-D error bound, twice. Input and output arrays are flat row-major buffers of length ny\*nx; the Python wrapper class reshapes them. nthreads workers split each pass by rows, then by columns ([**dp\_fft2d\_create()**](fft2d__core_8h.md#function-dp_fft2d_create)).


Lifecycle: 
```C++
dp_fft2d_state_t *fft = dp_fft2d_create(64, 64, -1, 1);
double _Complex out[64 * 64];
dp_fft2d_execute_cf64(fft, in, 64 * 64, out, 64 * 64);
dp_fft2d_destroy(fft);
```
 


    
## Public Functions Documentation




### function dp\_fft2d\_create 

_Allocate a reusable 2-D FFT engine for a fixed ny×nx grid. A length-nx and a length-ny 1-D engine (_ [_**dp\_fft\_create()**_](fft__core_8h.md#function-dp_fft_create) _) are built at construction time; the grid between their passes is allocated by the first execute. All execute calls accept and return flat row-major arrays of length ny\*nx; the Python layer may reshape them with .reshape(ny, nx)._
```C++
dp_fft2d_state_t * dp_fft2d_create (
    size_t ny,
    size_t nx,
    int sign,
    int nthreads
) 
```



`nthreads` workers split each pass: the ny rows, then the nx columns, whole rows or columns each, so the output is byte-identical for every nthreads ([**dp\_fft\_create()**](fft__core_8h.md#function-dp_fft_create) states the rule). A pass of 8 or more rows (or columns) is split whatever its size, and one of fewer runs on the caller, so a small grid can be slower with workers than with one; docs/guide/threads.md has the measured sizes.


Threads: the execute calls release the Python GIL, so independent instances run in parallel from Python threads. Each instance brings its own `nthreads` workers per pass, so N instances called at once run up to N \* nthreads threads. One instance is NOT safe to share between threads: two concurrent calls on it race on its plans, scratch and workers. Use one instance per thread (just-makeit#3073 tracks refusing a concurrent call instead).




**Parameters:**


* `ny` Number of rows (outer dimension). 
* `nx` Number of columns (inner dimension). 
* `sign` -1 for the forward DFT, +1 for the inverse DFT. 
* `nthreads` Workers per pass, the caller included: 1 (the default) is serial, &lt;= 0 every usable processor. A worker whose plans cannot be built is dropped, never a failed create; `threads` says how many there are. 



**Returns:**

Heap-allocated state, or NULL if allocation or either plan build fails. Free with [**dp\_fft2d\_destroy()**](fft2d__core_8h.md#function-dp_fft2d_destroy). 
```C++
>>> from doppler.spectral import FFT2D
>>> import numpy as np
>>> fft2d = FFT2D(ny=4, nx=4, sign=-1, nthreads=1)
>>> fft2d.ny, fft2d.nx, fft2d.sign, fft2d.threads
(4, 4, -1, 1)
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



Accuracy, not bits: each bin is within (B(nx) + B(ny)) u sum \|x\| of the exact 2-D DFT, the sum over the whole grid, u the unit roundoff (2^-24 for CF32, 2^-53 for CF64) and B the 1-D bound [**dp\_fft\_execute\_many\_cf32()**](fft__core_8h.md#function-dp_fft_execute_many_cf32) states. The rows leave each bin within B(nx) u of its row's sum; the columns add B(ny) u of their input's sum and carry the row errors through a DFT, whose output is at most the sum of its input (docs/design/fft-many-simd.md, first order like B). Underflow adds at most (B(nx) + B(ny)) 2 nx ny m, m the smallest normal number, as it does there. B(1024) + B(1024) = 112; 90 x 2046 gives 98 + 64 = 162. The last bits differ from releases before the separable form, and between platforms.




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

_2-D DFT of_ `in` _into_`out` _(CF32). Single-precision variant of_[_**dp\_fft2d\_execute\_inplace\_cf64()**_](fft2d__core_8h.md#function-dp_fft2d_execute_inplace_cf64) _:_`out` _receives the same result as_[_**dp\_fft2d\_execute\_cf32()**_](fft2d__core_8h.md#function-dp_fft2d_execute_cf32) _._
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

_2-D DFT of_ `in` _into_`out` _(CF64)._`out` _receives the 2-D DFT of the ny\*nx CF64 samples of_`in` _, which is left unmodified: the same result as_[_**dp\_fft2d\_execute\_cf64()**_](fft2d__core_8h.md#function-dp_fft2d_execute_cf64) _, kept for callers written against the copy-then-transform form. Useful when the caller owns_`out` _and wants to preserve_`in` _._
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

