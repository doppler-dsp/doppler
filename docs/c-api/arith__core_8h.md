

# File arith\_core.h



[**FileList**](files.md) **>** [**arith**](dir_d0f844c85d44525a1700464c9da275c4.md) **>** [**arith\_core.h**](arith__core_8h.md)

[Go to the source code of this file](arith__core_8h_source.md)

_Arith module — public C API for fixed-point arithmetic on Q15 (int16\_t) and Q8 (int8\_t) arrays. All elementwise operations write into a caller-supplied output buffer of the same length as the shorter input. Saturation clamps results to the representable range rather than wrapping, matching the two's-complement DSP convention._ 

* `#include "doppler/clib_common.h"`





































## Public Functions

| Type | Name |
| ---: | :--- |
|  void | [**dp\_add\_q15**](#function-dp_add_q15) (const int16\_t \* a, size\_t a\_len, const int16\_t \* b, size\_t b\_len, int16\_t \* out) <br>_Elementwise saturating add of two Q15 arrays. Each pair of samples is added as int32\_t and then clamped to_ `[-32768, 32767]` _before storing, so overflow wraps to the saturation boundary rather than producing garbage bits. The shorter input sets the length: min(a\_len, b\_len) elements are computed, and Python returns an array of that many._ |
|  void | [**dp\_add\_q8**](#function-dp_add_q8) (const int8\_t \* a, size\_t a\_len, const int8\_t \* b, size\_t b\_len, int8\_t \* out) <br>_Elementwise saturating add of two Q8 arrays. Each pair of samples is added as int16\_t and then clamped to_ `[-128, 127]` _before storing, preventing overflow wrap on near-boundary values. The shorter input sets the length: min(a\_len, b\_len) elements are computed, and Python returns an array of that many._ |
|  void | [**dp\_cmul\_cf32**](#function-dp_cmul_cf32) (const float \_Complex \* a, size\_t a\_len, const float \_Complex \* b, size\_t b\_len, float \_Complex \* out) <br>_Elementwise complex multiply,_ `out[i] = a[i] * b[i]` _, at the speed of the plain loop, with one result per element._ |
|  void | [**dp\_cmul\_cf64**](#function-dp_cmul_cf64) (const double \_Complex \* a, size\_t a\_len, const double \_Complex \* b, size\_t b\_len, double \_Complex \* out) <br>_Elementwise complex multiply at double precision,_ `out[i] = a[i] * b[i]` _:_[_**dp\_cmul\_cf32()**_](arith__core_8h.md#function-dp_cmul_cf32) _for complex double._ |
|  int64\_t | [**dp\_dot\_q15**](#function-dp_dot_q15) (const int16\_t \* a, size\_t a\_len, const int16\_t \* b, size\_t b\_len) <br>_Inner product of two Q15 arrays, returning the raw Q30 sum. Accumulates products as int64\_t — no scaling or saturation is applied here. The caller shifts the result right 15 bits (e.g. via shr\_i64) to recover a Q15 scalar, or keeps the Q30 value for further arithmetic._  |
|  int32\_t | [**dp\_dot\_q8**](#function-dp_dot_q8) (const int8\_t \* a, size\_t a\_len, const int8\_t \* b, size\_t b\_len) <br>_Inner product of two Q8 arrays, returning the raw Q14 sum. Accumulates products as int32\_t — no scaling or saturation is applied. The result lives in Q14 space (each product is Q7\*Q7 = Q14); the caller shifts right 7 to recover a Q7 scalar if needed._  |
|  void | [**dp\_mul\_q15**](#function-dp_mul_q15) (const int16\_t \* a, size\_t a\_len, const int16\_t \* b, size\_t b\_len, int16\_t \* out) <br>_Elementwise Q15 multiply with round-half-up and saturation. Computes_ `out[i]` _= dp\_sat16((_`a[i]` _\*_`b[i]` _+ 16384) &gt;&gt; 15). The bias 16384 (= 1 &lt;&lt; 14) implements round-half-up before the 15-bit right shift, so 0.5 \* 0.5 = 0.25 in Q15 arithmetic (16384 \* 16384 -&gt; 8192) rather than truncating toward zero. The shorter input sets the length: min(a\_len, b\_len) elements are computed, and Python returns an array of that many._ |
|  void | [**dp\_mul\_q8**](#function-dp_mul_q8) (const int8\_t \* a, size\_t a\_len, const int8\_t \* b, size\_t b\_len, int8\_t \* out) <br>_Elementwise Q8 multiply with round-half-up and saturation. Computes_ `out[i]` _= dp\_sat8((_`a[i]` _\*_`b[i]` _+ 64) &gt;&gt; 7). The bias 64 (= 1 &lt;&lt; 6) rounds at the half-LSB position before the 7-bit shift, mirroring the rounding convention of mul\_q15 but for 8-bit fixed-point. In Q8 terms, 0.5 \* 0.5 = 0.25 (64 \* 64 -&gt; 32). The shorter input sets the length: min(a\_len, b\_len) elements are computed, and Python returns an array of that many._ |
|  void | [**dp\_shl\_i64**](#function-dp_shl_i64) (const int64\_t \* a, size\_t a\_len, int64\_t \* out, int n) <br>_Elementwise logical left shift of an int64\_t array. No saturation is applied — the caller is responsible for ensuring that no element will overflow 64 bits. Shifts &gt;= 63 produce zero. Designed to scale int64\_t accumulators (e.g. after a chain of multiply-accumulate operations) before final truncation._  |
|  void | [**dp\_shl\_q15**](#function-dp_shl_q15) (const int16\_t \* a, size\_t a\_len, int16\_t \* out, int n) <br>_Elementwise arithmetic left shift of a Q15 array with saturation. Computes_ `out[i]` _= dp\_sat16(_`a[i]` _&lt;&lt; n), equivalent to multiplying by 2^n in fixed-point. Any shifted value that exceeds the int16\_t range is clamped, preventing silent wraparound._ |
|  void | [**dp\_shl\_q8**](#function-dp_shl_q8) (const int8\_t \* a, size\_t a\_len, int8\_t \* out, int n) <br>_Elementwise arithmetic left shift of a Q8 array with saturation. Computes_ `out[i]` _= dp\_sat8(_`a[i]` _&lt;&lt; n). Shifts that would exceed the int8\_t range are clamped, preventing silent wraparound into wrong-sign results._ |
|  void | [**dp\_shr\_i64**](#function-dp_shr_i64) (const int64\_t \* a, size\_t a\_len, int64\_t \* out, int n) <br>_Elementwise arithmetic right shift of an int64\_t array with round-half-up. Adds 1 &lt;&lt; (n-1) as a bias before shifting, so values at the half-LSB boundary round up. Primarily used to normalise the raw Q30 output of dot\_q15 back to Q15 by shifting right 15 bits._  |
|  void | [**dp\_shr\_q15**](#function-dp_shr_q15) (const int16\_t \* a, size\_t a\_len, int16\_t \* out, int n) <br>_Elementwise arithmetic right shift of a Q15 array with round-half-up. Adds 1 &lt;&lt; (n-1) as a rounding bias before shifting, so values exactly at the half-LSB boundary round up rather than truncating. Equivalent to dividing by 2^n in Q15 fixed-point with correct rounding._  |
|  void | [**dp\_shr\_q8**](#function-dp_shr_q8) (const int8\_t \* a, size\_t a\_len, int8\_t \* out, int n) <br>_Elementwise arithmetic right shift of a Q8 array with round-half-up. Adds 1 &lt;&lt; (n-1) as a rounding bias before shifting, matching the rounding convention of shr\_q15 at 8-bit precision._  |
|  void | [**dp\_sub\_q15**](#function-dp_sub_q15) (const int16\_t \* a, size\_t a\_len, const int16\_t \* b, size\_t b\_len, int16\_t \* out) <br>_Elementwise saturating subtract of two Q15 arrays. Computes_ `out[i]` _= dp\_sat16(_`a[i]` _-_`b[i]` _) for i in_`[0, min(len(a), len(b)))` _. The intermediate difference is computed as int32\_t to detect overflow before clamping, preserving the correct sign at the saturation boundary. The shorter input sets the length: min(a\_len, b\_len) elements are computed, and Python returns an array of that many._ |
|  void | [**dp\_sub\_q8**](#function-dp_sub_q8) (const int8\_t \* a, size\_t a\_len, const int8\_t \* b, size\_t b\_len, int8\_t \* out) <br>_Elementwise saturating subtract of two Q8 arrays. Computes_ `out[i]` _= dp\_sat8(_`a[i]` _-_`b[i]` _) for i in_`[0, min(len(a), len(b)))` _. The intermediate difference is computed as int16\_t so overflow is detected before clamping. The shorter input sets the length: min(a\_len, b\_len) elements are computed, and Python returns an array of that many._ |


## Public Static Functions

| Type | Name |
| ---: | :--- |
|  int16\_t | [**dp\_sat16**](#function-dp_sat16) (int32\_t x) <br> |
|  int8\_t | [**dp\_sat8**](#function-dp_sat8) (int16\_t x) <br> |


























## Public Functions Documentation




### function dp\_add\_q15 

_Elementwise saturating add of two Q15 arrays. Each pair of samples is added as int32\_t and then clamped to_ `[-32768, 32767]` _before storing, so overflow wraps to the saturation boundary rather than producing garbage bits. The shorter input sets the length: min(a\_len, b\_len) elements are computed, and Python returns an array of that many._
```C++
void dp_add_q15 (
    const int16_t * a,
    size_t a_len,
    const int16_t * b,
    size_t b_len,
    int16_t * out
) 
```





**Parameters:**


* `a` First input array (int16\_t). 
* `a_len` Number of elements in a. 
* `b` Second input array (int16\_t). 
* `b_len` Number of elements in b. 
* `out` Output array (int16\_t). The caller provides at least min(a\_len, b\_len) elements; only those are written.


```C++
>>> from doppler.arith import add_q15
>>> import numpy as np
>>> a = np.array([100, 20000, -20000], dtype=np.int16)
>>> b = np.array([50,  20000, -20000], dtype=np.int16)
>>> add_q15(a, b).tolist()
[150, 32767, -32768]
```
 


        

<hr>



### function dp\_add\_q8 

_Elementwise saturating add of two Q8 arrays. Each pair of samples is added as int16\_t and then clamped to_ `[-128, 127]` _before storing, preventing overflow wrap on near-boundary values. The shorter input sets the length: min(a\_len, b\_len) elements are computed, and Python returns an array of that many._
```C++
void dp_add_q8 (
    const int8_t * a,
    size_t a_len,
    const int8_t * b,
    size_t b_len,
    int8_t * out
) 
```





**Parameters:**


* `a` First input array (int8\_t). 
* `a_len` Number of elements in a. 
* `b` Second input array (int8\_t). 
* `b_len` Number of elements in b. 
* `out` Output array (int8\_t). The caller provides at least min(a\_len, b\_len) elements; only those are written.


```C++
>>> from doppler.arith import add_q8
>>> import numpy as np
>>> a = np.array([50, 100, -100], dtype=np.int8)
>>> b = np.array([50,  30,  -50], dtype=np.int8)
>>> add_q8(a, b).tolist()
[100, 127, -128]
```
 


        

<hr>



### function dp\_cmul\_cf32 

_Elementwise complex multiply,_ `out[i] = a[i] * b[i]` _, at the speed of the plain loop, with one result per element._
```C++
void dp_cmul_cf32 (
    const float _Complex * a,
    size_t a_len,
    const float _Complex * b,
    size_t b_len,
    float _Complex * out
) 
```



Each element is computed the same way wherever it sits: the real part as fma(-ai, bi, ar \* br) and the imaginary part as fma(ar, bi, ai \* br) where fused multiply-add is an instruction (aarch64, or x86 built with FMA), and unfused, ar \* br - ai \* bi and ar \* bi + ai \* br, where it is not. The file is compiled without -ffast-math (cmul\_cf32.c), so the compiler may vectorize the loop but may not change those operations. So splitting an array at any point, or multiplying in place rather than into a new buffer, gives the same bytes in one build: a stream's output does not depend on how it was chunked ([#2805](https://github.com/doppler-dsp/doppler/issues/2805)). Each part is within 2 u \|a\| \|b\| of the exact product, u the unit roundoff (2^-24 for cf32, 2^-53 for cf64): the bound for either form, and 1.94 u \|a\| \|b\| measured over 2^20 samples, a quarter of them near cancellation. A build with fused multiply-add and one without may differ in the last bits; no call within one build does. An inline `a[i] * b[i]` under this tree's -ffast-math promises neither: a compiler may round a vectorised body and its scalar tail differently. The waveform synth's carrier mix multiplies through it.


Against the plain `out[i] = a[i] * b[i]` loop under the tree's flags, 8192 samples take 1.00x to 1.02x as long, in place or not, cf32 or cf64, on aarch64 with GCC 15.2; `bench_arith_core`'s cmul rows print the ratios.




**Parameters:**


* `a` First input array. 
* `a_len` Number of elements in a. 
* `b` Second input array. 
* `b_len` Number of elements in b. 
* `out` Output, min(a\_len, b\_len) elements. It may be `a` or `b` itself (in place); any other overlap with either is undefined.


```C++
>>> from doppler.arith import cmul_cf32
>>> import numpy as np
>>> a = np.array([1 + 1j, 2, 1j], dtype=np.complex64)
>>> b = np.array([1 - 1j, 1j, 1j], dtype=np.complex64)
>>> cmul_cf32(a, b).tolist()
[(2+0j), 2j, (-1+0j)]
```
 


        

<hr>



### function dp\_cmul\_cf64 

_Elementwise complex multiply at double precision,_ `out[i] = a[i] * b[i]` _:_[_**dp\_cmul\_cf32()**_](arith__core_8h.md#function-dp_cmul_cf32) _for complex double._
```C++
void dp_cmul_cf64 (
    const double _Complex * a,
    size_t a_len,
    const double _Complex * b,
    size_t b_len,
    double _Complex * out
) 
```



The same operations, the same speed and the same rules as [**dp\_cmul\_cf32()**](arith__core_8h.md#function-dp_cmul_cf32) (cmul\_cf64.c): an element's bits do not depend on where it sits or which call made it, in one build.




**Parameters:**


* `a` First input array. 
* `a_len` Number of elements in a. 
* `b` Second input array. 
* `b_len` Number of elements in b. 
* `out` Output, min(a\_len, b\_len) elements; may be `a` or `b` itself, and any other overlap is undefined.


```C++
#include <complex.h>
#include "doppler/arith/arith_core.h"
int main(void) {
  double _Complex x[3] = { 1 + 1 * I, 2, 1 * I };
  double _Complex w[3] = { 1 - 1 * I, 1 * I, 1 * I };
  dp_cmul_cf64(x, 3, w, 3, x);   // in place
  return !(creal(x[0]) == 2.0 && cimag(x[1]) == 2.0);
}
```




```C++
>>> from doppler.arith import cmul_cf64
>>> import numpy as np
>>> a = np.array([1 + 1j, 2, 1j], dtype=np.complex128)
>>> b = np.array([1 - 1j, 1j, 1j], dtype=np.complex128)
>>> cmul_cf64(a, b).tolist()
[(2+0j), 2j, (-1+0j)]
```
 


        

<hr>



### function dp\_dot\_q15 

_Inner product of two Q15 arrays, returning the raw Q30 sum. Accumulates products as int64\_t — no scaling or saturation is applied here. The caller shifts the result right 15 bits (e.g. via shr\_i64) to recover a Q15 scalar, or keeps the Q30 value for further arithmetic._ 
```C++
int64_t dp_dot_q15 (
    const int16_t * a,
    size_t a_len,
    const int16_t * b,
    size_t b_len
) 
```





**Parameters:**


* `a` First input array (int16\_t). 
* `a_len` Number of elements in a. 
* `b` Second input array (int16\_t), same length as a. 
* `b_len` Number of elements in b. 



**Returns:**

Raw Q30 accumulation (int64\_t).



```C++
>>> from doppler.arith import dot_q15
>>> import numpy as np
>>> a = np.array([100, 200, 300], dtype=np.int16)
>>> b = np.array([1, 2, 3], dtype=np.int16)
>>> dot_q15(a, b)
1400
```
 


        

<hr>



### function dp\_dot\_q8 

_Inner product of two Q8 arrays, returning the raw Q14 sum. Accumulates products as int32\_t — no scaling or saturation is applied. The result lives in Q14 space (each product is Q7\*Q7 = Q14); the caller shifts right 7 to recover a Q7 scalar if needed._ 
```C++
int32_t dp_dot_q8 (
    const int8_t * a,
    size_t a_len,
    const int8_t * b,
    size_t b_len
) 
```





**Parameters:**


* `a` First input array (int8\_t). 
* `a_len` Number of elements in a. 
* `b` Second input array (int8\_t), same length as a. 
* `b_len` Number of elements in b. 



**Returns:**

Raw Q14 accumulation (int32\_t).



```C++
>>> from doppler.arith import dot_q8
>>> import numpy as np
>>> a = np.array([10, 20, 30], dtype=np.int8)
>>> b = np.array([1, 2, 3], dtype=np.int8)
>>> dot_q8(a, b)
140
```
 


        

<hr>



### function dp\_mul\_q15 

_Elementwise Q15 multiply with round-half-up and saturation. Computes_ `out[i]` _= dp\_sat16((_`a[i]` _\*_`b[i]` _+ 16384) &gt;&gt; 15). The bias 16384 (= 1 &lt;&lt; 14) implements round-half-up before the 15-bit right shift, so 0.5 \* 0.5 = 0.25 in Q15 arithmetic (16384 \* 16384 -&gt; 8192) rather than truncating toward zero. The shorter input sets the length: min(a\_len, b\_len) elements are computed, and Python returns an array of that many._
```C++
void dp_mul_q15 (
    const int16_t * a,
    size_t a_len,
    const int16_t * b,
    size_t b_len,
    int16_t * out
) 
```





**Parameters:**


* `a` First input array (int16\_t). 
* `a_len` Number of elements in a. 
* `b` Second input array (int16\_t). 
* `b_len` Number of elements in b. 
* `out` Output array (int16\_t). The caller provides at least min(a\_len, b\_len) elements; only those are written.


```C++
>>> from doppler.arith import mul_q15
>>> import numpy as np
>>> a = np.array([16384, 16384, 32767], dtype=np.int16)
>>> b = np.array([16384, -16384, 32767], dtype=np.int16)
>>> mul_q15(a, b).tolist()
[8192, -8192, 32766]
```
 


        

<hr>



### function dp\_mul\_q8 

_Elementwise Q8 multiply with round-half-up and saturation. Computes_ `out[i]` _= dp\_sat8((_`a[i]` _\*_`b[i]` _+ 64) &gt;&gt; 7). The bias 64 (= 1 &lt;&lt; 6) rounds at the half-LSB position before the 7-bit shift, mirroring the rounding convention of mul\_q15 but for 8-bit fixed-point. In Q8 terms, 0.5 \* 0.5 = 0.25 (64 \* 64 -&gt; 32). The shorter input sets the length: min(a\_len, b\_len) elements are computed, and Python returns an array of that many._
```C++
void dp_mul_q8 (
    const int8_t * a,
    size_t a_len,
    const int8_t * b,
    size_t b_len,
    int8_t * out
) 
```





**Parameters:**


* `a` First input array (int8\_t). 
* `a_len` Number of elements in a. 
* `b` Second input array (int8\_t). 
* `b_len` Number of elements in b. 
* `out` Output array (int8\_t). The caller provides at least min(a\_len, b\_len) elements; only those are written.


```C++
>>> from doppler.arith import mul_q8
>>> import numpy as np
>>> a = np.array([64,  64, -64], dtype=np.int8)
>>> b = np.array([64, -64,  64], dtype=np.int8)
>>> mul_q8(a, b).tolist()
[32, -32, -32]
```
 


        

<hr>



### function dp\_shl\_i64 

_Elementwise logical left shift of an int64\_t array. No saturation is applied — the caller is responsible for ensuring that no element will overflow 64 bits. Shifts &gt;= 63 produce zero. Designed to scale int64\_t accumulators (e.g. after a chain of multiply-accumulate operations) before final truncation._ 
```C++
void dp_shl_i64 (
    const int64_t * a,
    size_t a_len,
    int64_t * out,
    int n
) 
```





**Parameters:**


* `a` Input array (int64\_t). 
* `a_len` Number of elements in a. 
* `out` Output array (int64\_t), same length as a. 
* `n` Shift count (non-negative integer; &gt;= 63 yields 0).


```C++
>>> from doppler.arith import shl_i64
>>> import numpy as np
>>> a = np.array([100, 200, -200], dtype=np.int64)
>>> shl_i64(a, 3).tolist()
[800, 1600, -1600]
```
 


        

<hr>



### function dp\_shl\_q15 

_Elementwise arithmetic left shift of a Q15 array with saturation. Computes_ `out[i]` _= dp\_sat16(_`a[i]` _&lt;&lt; n), equivalent to multiplying by 2^n in fixed-point. Any shifted value that exceeds the int16\_t range is clamped, preventing silent wraparound._
```C++
void dp_shl_q15 (
    const int16_t * a,
    size_t a_len,
    int16_t * out,
    int n
) 
```





**Parameters:**


* `a` Input array (int16\_t). 
* `a_len` Number of elements in a. 
* `out` Output array (int16\_t), same length as a. 
* `n` Shift count (non-negative integer).


```C++
>>> from doppler.arith import shl_q15
>>> import numpy as np
>>> a = np.array([8192, 16384, 20000], dtype=np.int16)
>>> shl_q15(a, 1).tolist()
[16384, 32767, 32767]
```
 


        

<hr>



### function dp\_shl\_q8 

_Elementwise arithmetic left shift of a Q8 array with saturation. Computes_ `out[i]` _= dp\_sat8(_`a[i]` _&lt;&lt; n). Shifts that would exceed the int8\_t range are clamped, preventing silent wraparound into wrong-sign results._
```C++
void dp_shl_q8 (
    const int8_t * a,
    size_t a_len,
    int8_t * out,
    int n
) 
```





**Parameters:**


* `a` Input array (int8\_t). 
* `a_len` Number of elements in a. 
* `out` Output array (int8\_t), same length as a. 
* `n` Shift count (non-negative integer).


```C++
>>> from doppler.arith import shl_q8
>>> import numpy as np
>>> a = np.array([10, 50, 64], dtype=np.int8)
>>> shl_q8(a, 1).tolist()
[20, 100, 127]
```
 


        

<hr>



### function dp\_shr\_i64 

_Elementwise arithmetic right shift of an int64\_t array with round-half-up. Adds 1 &lt;&lt; (n-1) as a bias before shifting, so values at the half-LSB boundary round up. Primarily used to normalise the raw Q30 output of dot\_q15 back to Q15 by shifting right 15 bits._ 
```C++
void dp_shr_i64 (
    const int64_t * a,
    size_t a_len,
    int64_t * out,
    int n
) 
```





**Parameters:**


* `a` Input array (int64\_t). 
* `a_len` Number of elements in a. 
* `out` Output array (int64\_t), same length as a. 
* `n` Shift count (non-negative integer; &gt;= 63 is clamped to 63).


```C++
>>> from doppler.arith import dot_q15, shr_i64
>>> import numpy as np
>>> raw = dot_q15(
...     np.array([16384, 16384], dtype=np.int16),
...     np.array([16384, 16384], dtype=np.int16),
... )
>>> shr_i64(np.array([raw], dtype=np.int64), 15).tolist()
[16384]
```
 


        

<hr>



### function dp\_shr\_q15 

_Elementwise arithmetic right shift of a Q15 array with round-half-up. Adds 1 &lt;&lt; (n-1) as a rounding bias before shifting, so values exactly at the half-LSB boundary round up rather than truncating. Equivalent to dividing by 2^n in Q15 fixed-point with correct rounding._ 
```C++
void dp_shr_q15 (
    const int16_t * a,
    size_t a_len,
    int16_t * out,
    int n
) 
```





**Parameters:**


* `a` Input array (int16\_t). 
* `a_len` Number of elements in a. 
* `out` Output array (int16\_t), same length as a. 
* `n` Shift count (non-negative integer).


```C++
>>> from doppler.arith import shr_q15
>>> import numpy as np
>>> a = np.array([100, 101, 102, -100], dtype=np.int16)
>>> shr_q15(a, 2).tolist()
[25, 25, 26, -25]
```
 


        

<hr>



### function dp\_shr\_q8 

_Elementwise arithmetic right shift of a Q8 array with round-half-up. Adds 1 &lt;&lt; (n-1) as a rounding bias before shifting, matching the rounding convention of shr\_q15 at 8-bit precision._ 
```C++
void dp_shr_q8 (
    const int8_t * a,
    size_t a_len,
    int8_t * out,
    int n
) 
```





**Parameters:**


* `a` Input array (int8\_t). 
* `a_len` Number of elements in a. 
* `out` Output array (int8\_t), same length as a. 
* `n` Shift count (non-negative integer).


```C++
>>> from doppler.arith import shr_q8
>>> import numpy as np
>>> a = np.array([10, 11, 12, -10], dtype=np.int8)
>>> shr_q8(a, 2).tolist()
[3, 3, 3, -2]
```
 


        

<hr>



### function dp\_sub\_q15 

_Elementwise saturating subtract of two Q15 arrays. Computes_ `out[i]` _= dp\_sat16(_`a[i]` _-_`b[i]` _) for i in_`[0, min(len(a), len(b)))` _. The intermediate difference is computed as int32\_t to detect overflow before clamping, preserving the correct sign at the saturation boundary. The shorter input sets the length: min(a\_len, b\_len) elements are computed, and Python returns an array of that many._
```C++
void dp_sub_q15 (
    const int16_t * a,
    size_t a_len,
    const int16_t * b,
    size_t b_len,
    int16_t * out
) 
```





**Parameters:**


* `a` Minuend array (int16\_t). 
* `a_len` Number of elements in a. 
* `b` Subtrahend array (int16\_t). 
* `b_len` Number of elements in b. 
* `out` Output array (int16\_t). The caller provides at least min(a\_len, b\_len) elements; only those are written.


```C++
>>> from doppler.arith import sub_q15
>>> import numpy as np
>>> a = np.array([100,  0, -32768], dtype=np.int16)
>>> b = np.array([50,   0,     10], dtype=np.int16)
>>> sub_q15(a, b).tolist()
[50, 0, -32768]
```
 


        

<hr>



### function dp\_sub\_q8 

_Elementwise saturating subtract of two Q8 arrays. Computes_ `out[i]` _= dp\_sat8(_`a[i]` _-_`b[i]` _) for i in_`[0, min(len(a), len(b)))` _. The intermediate difference is computed as int16\_t so overflow is detected before clamping. The shorter input sets the length: min(a\_len, b\_len) elements are computed, and Python returns an array of that many._
```C++
void dp_sub_q8 (
    const int8_t * a,
    size_t a_len,
    const int8_t * b,
    size_t b_len,
    int8_t * out
) 
```





**Parameters:**


* `a` Minuend array (int8\_t). 
* `a_len` Number of elements in a. 
* `b` Subtrahend array (int8\_t). 
* `b_len` Number of elements in b. 
* `out` Output array (int8\_t). The caller provides at least min(a\_len, b\_len) elements; only those are written.


```C++
>>> from doppler.arith import sub_q8
>>> import numpy as np
>>> a = np.array([50,   0, -128], dtype=np.int8)
>>> b = np.array([30,   0,   10], dtype=np.int8)
>>> sub_q8(a, b).tolist()
[20, 0, -128]
```
 


        

<hr>
## Public Static Functions Documentation




### function dp\_sat16 

```C++
static inline int16_t dp_sat16 (
    int32_t x
) 
```




<hr>



### function dp\_sat8 

```C++
static inline int8_t dp_sat8 (
    int16_t x
) 
```




<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/arith/arith_core.h`

