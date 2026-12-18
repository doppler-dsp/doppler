

# File dp\_simd.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**dp\_simd.h**](dp__simd_8h.md)

[Go to the source code of this file](dp__simd_8h_source.md)

_doppler's own composite SIMD reductions, layered over_ `jm_simd.h` _._[More...](#detailed-description)

* `#include <stddef.h>`
* `#include "doppler/jm_simd.h"`







































## Public Static Functions

| Type | Name |
| ---: | :--- |
|  void | [**dp\_dot\_rows\_f32**](#function-dp_dot_rows_f32) (const float \* x\_re, const float \* x\_im, const float \* rows, size\_t nrows, size\_t n, float \* out\_re, float \* out\_im) <br>_One split-complex vector against_ `nrows` _real rows._ |
|  float | [**dp\_dot\_rows\_finish\_f32**](#function-dp_dot_rows_finish_f32) ([**JM\_VEC\_F32**](jm__simd_8h.md#typedef-jm_vec_f32) acc, const float \* x, const float \* k, size\_t from, size\_t n) <br>_Finish one row's dot product: horizontal sum, then scalar tail._  |

























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_SUMSQ\_F32**](dp__simd_8h.md#define-dp_sumsq_f32) (dst, ptr, n) `/* multi line expression */`<br>_Sum of squares: dst = Σ ptr&#91;i&#93;² for i in &#91;0, n)._  |

## Detailed Description


just-makeit ships the TIER primitives — `JM_VEC_F32`, `JM_LOAD_F32`, `JM_FMA_F32`, `JM_HSUM_F32`, `JM_SIMD_WIDTH_F32` — one set per ISA (AVX-512 / AVX2 / NEON / scalar). Anything doppler builds ON those belongs here, in a header doppler owns.


That distinction is the whole reason this file exists. `DP_SUMSQ_F32` lived in `native/inc/doppler/jm_simd.h` from `bda43475` (the log-domain AGC) until it was lost, and the way it was lost is worth recording: jm's headers are **create-only**, so `jm apply` never rewrites them — which is exactly what let a local addition survive there for months, and exactly why nothing warned when the create-only migration (delete, re-apply, pick up the newer upstream file) discarded it. A local extension inside a vendored file is protected by nothing but the tool's reluctance to touch it.


It also carried the wrong namespace. `JM_` belongs to just-makeit, and a future release is free to define `JM_SUMSQ_F32` itself with different semantics or arity; this is doppler's primitive, so it is `DP_`. 


    
## Public Static Functions Documentation




### function dp\_dot\_rows\_f32 

_One split-complex vector against_ `nrows` _real rows._
```C++
static inline void dp_dot_rows_f32 (
    const float * x_re,
    const float * x_im,
    const float * rows,
    size_t nrows,
    size_t n,
    float * out_re,
    float * out_im
) 
```



For each row r, computes the real dot product of that row with the real and the imaginary part of the vector: `out_re[r]` = Σ `x_re[i]` times `rows[r*n+i]`, and `out_im[r]` = Σ `x_im[i]` times `rows[r*n+i]`, for i in [0, n).


The loop is register-blocked. Rows are taken in groups of four: inside a group, each SIMD block of the vector is loaded once and FMA'd against the four rows' kernel blocks, so eight accumulators (real and imaginary for each row) are live at once. A remainder of one to three rows takes a single-row loop. The grouping changes which rows share a loop over blocks, not the arithmetic a row sees. Four is the measured choice: four measured against eight on aarch64 and AVX2, see the bench commit.


**Row independence.** Every row runs the same operations in the same order whatever group it lands in, so row r of a call is bit-identical to row r computed alone with `nrows = 1`. A caller may batch or split rows without changing any result.


This is the division from `jm_dot_f32`: a one-vector dot against one vector is `jm_dot_f32`, one vector against many real rows is this. Neither grows into the other's case, and there is no `nrows = 1` fast path that duplicates `jm_dot_f32`. The bulk runs JM\_SIMD\_WIDTH\_F32-wide with FMA; the trailing `n % JM_SIMD_WIDTH_F32` elements of each row are summed scalar.


**Rounding.** The lanes sum in a different order from a left-to-right scalar loop, so the result differs from it by rounding. That difference is bounded by n \* eps \* Σ\|x·k\| for each output, where eps is the float machine epsilon and the sum is over the products' magnitudes. The test `test_dp_simd` uses that bound.




**Parameters:**


* `x_re` const float \* — real parts of the vector, n elements. 
* `x_im` const float \* — imaginary parts of the vector, n elements. 
* `rows` const float \* — nrows rows of n reals, row-major. 
* `nrows` row count; zero writes nothing. 
* `n` elements per row and per vector part; zero gives zeros. 
* `out_re` float \* — nrows real dot products, one per row. 
* `out_im` float \* — nrows imaginary dot products, one per row.


```C++
float x_re[2] = { 1.0f, 2.0f };
float x_im[2] = { 3.0f, 4.0f };
float rows[4] = { 1.0f, 1.0f,    // row 0
                  0.0f, 2.0f };  // row 1
float o_re[2], o_im[2];
dp_dot_rows_f32 (x_re, x_im, rows, 2, 2, o_re, o_im);
// o_re = { 3.0, 4.0 }, o_im = { 7.0, 8.0 }
```
 


        

<hr>



### function dp\_dot\_rows\_finish\_f32 

_Finish one row's dot product: horizontal sum, then scalar tail._ 
```C++
static inline float dp_dot_rows_finish_f32 (
    JM_VEC_F32 acc,
    const float * x,
    const float * k,
    size_t from,
    size_t n
) 
```



Both paths of dp\_dot\_rows\_f32 end every row here, so the per-row operations are one piece of code. That is what makes row independence hold by construction rather than by two loops agreeing.




**Parameters:**


* `acc` the row's accumulator after the block loop. 
* `x` the vector part this row multiplies (real or imaginary). 
* `k` the row's kernel, n elements. 
* `from` first element not covered by the blocks (n minus n % width). 
* `n` elements per row. 



**Returns:**

Σ over the blocks (horizontal) plus the scalar tail. 





        

<hr>
## Macro Definition Documentation





### define DP\_SUMSQ\_F32 

_Sum of squares: dst = Σ ptr&#91;i&#93;² for i in &#91;0, n)._ 
```C++
#define DP_SUMSQ_F32 (
    dst,
    ptr,
    n
) `/* multi line expression */`
```



The bulk runs JM\_SIMD\_WIDTH\_F32-wide via FMA accumulation; the trailing `n` % JM\_SIMD\_WIDTH\_F32 elements are summed scalar. When `n` is a multiple of the SIMD width the remainder loop has zero trips and folds away, leaving a pure vector reduction.


A macro rather than a function, and single-pointer rather than a dot product against itself: `jm_dot_f32(a, a, n)` would be undefined behaviour, because both of its parameters are `JM_RESTRICT` and passing one pointer to two restrict-qualified parameters tells the compiler the buffers do not overlap when they are the same buffer.




**Parameters:**


* `dst` lvalue of type float — receives the sum. 
* `ptr` const float \* — base of the contiguous input. 
* `n` element count (size\_t-convertible).


```C++
float e;
DP_SUMSQ_F32 (e, buf, 256);   // e = energy of buf[0..255]
```
 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/dp_simd.h`

