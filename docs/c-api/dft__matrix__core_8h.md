

# File dft\_matrix\_core.h



[**FileList**](files.md) **>** [**dft\_matrix**](dir_8f186e4f760edeeb81122f1228a7fada.md) **>** [**dft\_matrix\_core.h**](dft__matrix__core_8h.md)

[Go to the source code of this file](dft__matrix__core_8h_source.md)

_Matrix DFT: a few off-grid DFT bins of a 2-D section, with no FFT._ [More...](#detailed-description)

* `#include "doppler/clib_common.h"`
* `#include "doppler/jm_perf.h"`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_dft\_axis\_t**](structdp__dft__axis__t.md) <br>_One axis of the section: its centre, spacing and bin count._  |


## Public Types

| Type | Name |
| ---: | :--- |
| typedef struct [**dp\_dft\_matrix\_state\_t**](dft__matrix__core_8h.md#typedef-dp_dft_matrix_state_t) | [**dp\_dft\_matrix\_state\_t**](#typedef-dp_dft_matrix_state_t)  <br>_Opaque matrix DFT object. Allocate with dp\_dft\_matrix\_create._  |




















## Public Functions

| Type | Name |
| ---: | :--- |
|  [**dp\_dft\_matrix\_state\_t**](dft__matrix__core_8h.md#typedef-dp_dft_matrix_state_t) \* | [**dp\_dft\_matrix\_create**](#function-dp_dft_matrix_create) (size\_t ly, size\_t lx, [**dp\_dft\_axis\_t**](structdp__dft__axis__t.md) rows, [**dp\_dft\_axis\_t**](structdp__dft__axis__t.md) cols, int sign, int nthreads) <br>_Create a matrix DFT object over an Ly x Lx section._  |
|  [**dp\_dft\_matrix\_state\_t**](dft__matrix__core_8h.md#typedef-dp_dft_matrix_state_t) \* | [**dp\_dft\_matrix\_create\_flat**](#function-dp_dft_matrix_create_flat) (size\_t ly, size\_t lx, double fc\_rows, double df\_rows, size\_t count\_rows, double fc\_cols, double df\_cols, size\_t count\_cols, int sign, int nthreads) <br>_Create with scalar arguments: the Python constructor._  |
|  void | [**dp\_dft\_matrix\_destroy**](#function-dp_dft_matrix_destroy) ([**dp\_dft\_matrix\_state\_t**](dft__matrix__core_8h.md#typedef-dp_dft_matrix_state_t) \* s) <br>_Release an object and its kernels, phasors and scratch._  |
|  size\_t | [**dp\_dft\_matrix\_execute**](#function-dp_dft_matrix_execute) ([**dp\_dft\_matrix\_state\_t**](dft__matrix__core_8h.md#typedef-dp_dft_matrix_state_t) \* s, const float \_Complex \* in, size\_t n\_in, size\_t in\_row\_stride, float \_Complex \* out, size\_t max\_out) <br>_Evaluate the R x C bins of one section._  |
|  size\_t | [**dp\_dft\_matrix\_execute\_max\_out**](#function-dp_dft_matrix_execute_max_out) (const [**dp\_dft\_matrix\_state\_t**](dft__matrix__core_8h.md#typedef-dp_dft_matrix_state_t) \* s, size\_t n\_in) <br>_The largest output a call can write, R \* C._  |
|  size\_t | [**dp\_dft\_matrix\_execute\_order**](#function-dp_dft_matrix_execute_order) ([**dp\_dft\_matrix\_state\_t**](dft__matrix__core_8h.md#typedef-dp_dft_matrix_state_t) \* s, const float \_Complex \* in, size\_t n\_in, size\_t in\_row\_stride, float \_Complex \* out, size\_t max\_out, int x\_first) <br>_Test seam: execute with the stage order chosen by the caller._  |
|  size\_t | [**dp\_dft\_matrix\_get\_count\_cols**](#function-dp_dft_matrix_get_count_cols) (const [**dp\_dft\_matrix\_state\_t**](dft__matrix__core_8h.md#typedef-dp_dft_matrix_state_t) \* s) <br>_Column-bin count C._  |
|  size\_t | [**dp\_dft\_matrix\_get\_count\_rows**](#function-dp_dft_matrix_get_count_rows) (const [**dp\_dft\_matrix\_state\_t**](dft__matrix__core_8h.md#typedef-dp_dft_matrix_state_t) \* s) <br>_Row-bin count R._  |
|  size\_t | [**dp\_dft\_matrix\_get\_lx**](#function-dp_dft_matrix_get_lx) (const [**dp\_dft\_matrix\_state\_t**](dft__matrix__core_8h.md#typedef-dp_dft_matrix_state_t) \* s) <br>_Input length Lx of the object._  |
|  size\_t | [**dp\_dft\_matrix\_get\_ly**](#function-dp_dft_matrix_get_ly) (const [**dp\_dft\_matrix\_state\_t**](dft__matrix__core_8h.md#typedef-dp_dft_matrix_state_t) \* s) <br>_Input length Ly of the object._  |
|  void | [**dp\_dft\_matrix\_get\_state**](#function-dp_dft_matrix_get_state) (const [**dp\_dft\_matrix\_state\_t**](dft__matrix__core_8h.md#typedef-dp_dft_matrix_state_t) \* s, void \* blob) <br>_Write the create parameters and the two centres into_ `blob` _._ |
|  void | [**dp\_dft\_matrix\_reset**](#function-dp_dft_matrix_reset) ([**dp\_dft\_matrix\_state\_t**](dft__matrix__core_8h.md#typedef-dp_dft_matrix_state_t) \* s) <br>_Return the object to its post-create state._  |
|  int | [**dp\_dft\_matrix\_retune**](#function-dp_dft_matrix_retune) ([**dp\_dft\_matrix\_state\_t**](dft__matrix__core_8h.md#typedef-dp_dft_matrix_state_t) \* s, double fc\_rows, double fc\_cols) <br>_Move the two centres and rebuild the phasors._  |
|  int | [**dp\_dft\_matrix\_set\_state**](#function-dp_dft_matrix_set_state) ([**dp\_dft\_matrix\_state\_t**](dft__matrix__core_8h.md#typedef-dp_dft_matrix_state_t) \* s, const void \* blob) <br>_Restore a blob into_ `s` _._ |
|  size\_t | [**dp\_dft\_matrix\_state\_bytes**](#function-dp_dft_matrix_state_bytes) (const [**dp\_dft\_matrix\_state\_t**](dft__matrix__core_8h.md#typedef-dp_dft_matrix_state_t) \* s) <br>_Bytes in the blob_ [_**dp\_dft\_matrix\_get\_state()**_](dft__matrix__core_8h.md#function-dp_dft_matrix_get_state) _writes._ |




























## Detailed Description


The object evaluates the DFT directly at an R x C block of bins of an unpadded Ly x Lx section. Each axis is centre-based: bin m of a count-bin axis sits at `fc + (m - (count - 1) / 2.0) * df`, in cycles per sample, so a caller retunes to a peak by passing the peak as the centre. The division is real, not integer. An odd count has a bin at `fc`. An even count has none: its bins sit at half-odd offsets, `fc +- df/2`, `fc +- 3df/2`, and so on. For example, count 2 puts its bins at `fc - df/2` and `fc + df/2`. The contract and its error bound are in `docs/design/matrix-dft.md`, decision 5.


#### Configuration and bytes



An output is a function of the object's configuration (geometry, both centres, counts, order) and the input block only. Same configuration and same input give the same bytes, whatever ran before on the object. The same absolute frequency asked through a different centre or count agrees within the decision-5 bound, not bit for bit: the object factors each frequency into a centre phasor times a kernel offset, and that split depends on the configuration, so the two float products round differently. The off-grid and dyadic measurements behind this are in the validation report.



#### Computation



For a section `X` (row `y`, column `x`) the output is  with `E_x[c][n] = exp(j sign 2 pi (fc_x + o_c df_x) n)` and `o_c` the centred offset of bin `c`. Each `E` is a fixed phasor `a[n]` times a baseband kernel `B[c][n]` that depends only on `df` and `count`. The kernel is built once at create. Retune rebuilds only the phasors `a[n]`.


The two axes are evaluated in one of two orders, chosen by the cost formula in decision 4: stage x first costs `Ly Lx C + R Ly C` multiplies, stage y first costs `Lx Ly R + R Lx C`. The smaller total runs first, and a tie runs x first. Both orders give the same result within the bound.



#### Input stride



The input is read at `in[y * in_row_stride + x]`. A stride of `Lx` is a contiguous block, and a stride of 0 selects that same contiguous block: 0 is never a usable stride, so it names the default. A larger stride lets a C caller point at a `Lx`-wide window inside a larger 2-D array without copying it, which is the use this exists for: the coarse-to-fine detector's band is a window of a row stream.



#### Sign



`sign` is `-1` for the forward transform and `+1` for the inverse, so the phasor is `exp(-j 2 pi ...)` for `-1`.



#### Threads



`nthreads` is accepted and ignored until the threads step lands. Results do not depend on it, and a state blob does not record it, so a blob from one thread count restores into an object built with another.



#### Refusals



`execute` returns `SIZE_MAX` and writes nothing when any of these holds:



* `in_row_stride` between 1 and `Lx - 1`, which would make rows overlap (0 is not refused: it selects `Lx`);
* `(Ly - 1) * in_row_stride + Lx` overflows `size_t`;
* `n_in` is shorter than that extent, so the last row would read past the input;
* `max_out < R * C`, the output a call writes.




`create` returns `NULL` for a zero length or count, a non-finite centre or spacing, a `sign` other than `-1` or `+1`, or a product that overflows. A finite centre or spacing is refused too when the largest phase the object would form from it passes `DBL_MAX / 8`, which leaves room for any grouping of the products: a centre unless `|fc| max(L - 1, 1) <= DBL_MAX / 8`, and a spacing unless `2 pi d_max |df| max(L - 1, 1) <= DBL_MAX / 8`, with `d_max = (K - 1) / 2` the largest bin offset. `max(L - 1, 1)` makes the rule hold at `L = 1`, where the object forms no phase past `n = 0`. A one-bin axis's spacing need only be finite. `retune` and `set_state` refuse a centre by the same rule. `dp_dft_matrix_create_flat` is the Python constructor. It unpacks scalars into the two axes and calls `dp_dft_matrix_create`, so it refuses nothing of its own.



#### State



The state is the create parameters and the two centres. A blob reject-keys on `ly`, `lx`, both counts, `sign`, and both spacings, because each changes what the blob describes. The centres are restored. The phasors and kernels are recomputed on restore, never stored.



#### Thread safety



`execute` owns the scratch that holds the mixed lines and the stage-1 intermediate, so it takes a non-const state. One object serves one caller at a time.



#### Example



A 4 x 8 contiguous section, evaluated at 3 row bins and 5 column bins around a centre, then destroyed:



```C++
#include "doppler/dft_matrix/dft_matrix_core.h"
#include <stdio.h>

int
main (void)
{
    dp_dft_matrix_state_t *s = dp_dft_matrix_create_flat (
        4, 8, 0.0, 0.125, 3, 0.25, 0.125, 5, -1, 1);
    float _Complex x[4 * 8] = { 0 };
    float _Complex y[3 * 5];
    x[0] = 1.0f;
    size_t n = dp_dft_matrix_execute (s, x, 4 * 8, 8, y, 3 * 5);
    printf ("%zu\n", n);
    dp_dft_matrix_destroy (s);
    return 0;
}
```
 



    
## Public Types Documentation




### typedef dp\_dft\_matrix\_state\_t 

_Opaque matrix DFT object. Allocate with dp\_dft\_matrix\_create._ 
```C++
typedef struct dp_dft_matrix_state_t dp_dft_matrix_state_t;
```




<hr>
## Public Functions Documentation




### function dp\_dft\_matrix\_create 

_Create a matrix DFT object over an Ly x Lx section._ 
```C++
dp_dft_matrix_state_t * dp_dft_matrix_create (
    size_t ly,
    size_t lx,
    dp_dft_axis_t rows,
    dp_dft_axis_t cols,
    int sign,
    int nthreads
) 
```



Builds the two baseband kernels and the phasors for the given centres.




**Parameters:**


* `ly` Rows of the input section, Ly. Must be non-zero. 
* `lx` Columns of the input section, Lx. Must be non-zero. 
* `rows` Row-axis centre, spacing and count (R bins). 
* `cols` Column-axis centre, spacing and count (C bins). 
* `sign` -1 for the forward transform, +1 for the inverse. 
* `nthreads` Accepted and ignored until the threads step lands. 



**Returns:**

A new object, or NULL when an argument is refused or memory runs out. Release it with [**dp\_dft\_matrix\_destroy()**](dft__matrix__core_8h.md#function-dp_dft_matrix_destroy). 





        

<hr>



### function dp\_dft\_matrix\_create\_flat 

_Create with scalar arguments: the Python constructor._ 
```C++
dp_dft_matrix_state_t * dp_dft_matrix_create_flat (
    size_t ly,
    size_t lx,
    double fc_rows,
    double df_rows,
    size_t count_rows,
    double fc_cols,
    double df_cols,
    size_t count_cols,
    int sign,
    int nthreads
) 
```



Unpacks `fc_rows, df_rows, count_rows` into the row axis and the three column arguments into the column axis, then calls [**dp\_dft\_matrix\_create()**](dft__matrix__core_8h.md#function-dp_dft_matrix_create). It refuses nothing of its own: every refusal is [**dp\_dft\_matrix\_create()**](dft__matrix__core_8h.md#function-dp_dft_matrix_create)'s.


A 4 x 8 section of ones holds one tone at zero frequency. Three row bins and five column bins centred there peak at the middle bin, with the sum of the 32 samples:



```C++
>>> import numpy as np
>>> from doppler.dft import MatrixDFT
>>> m = MatrixDFT(ly=4, lx=8, fc_rows=0.0, df_rows=0.125, count_rows=3,
...               fc_cols=0.0, df_cols=0.0625, count_cols=5)
>>> y = m.execute(np.ones(32, dtype=np.complex64)).reshape(3, 5)
>>> [int(i) for i in np.unravel_index(np.abs(y).argmax(), y.shape)]
[1, 2]
>>> round(float(y[1, 2].real), 3)
32.0
```





**Parameters:**


* `ly` Rows of the input section. 
* `lx` Columns of the input section. 
* `fc_rows` Row-axis centre. 
* `df_rows` Row-axis spacing. 
* `count_rows` Row-axis bin count, R. 
* `fc_cols` Column-axis centre. 
* `df_cols` Column-axis spacing. 
* `count_cols` Column-axis bin count, C. 
* `sign` -1 forward, +1 inverse. 
* `nthreads` Accepted and ignored until the threads step lands. 



**Returns:**

As [**dp\_dft\_matrix\_create()**](dft__matrix__core_8h.md#function-dp_dft_matrix_create). 





        

<hr>



### function dp\_dft\_matrix\_destroy 

_Release an object and its kernels, phasors and scratch._ 
```C++
void dp_dft_matrix_destroy (
    dp_dft_matrix_state_t * s
) 
```





**Parameters:**


* `s` May be NULL. 




        

<hr>



### function dp\_dft\_matrix\_execute 

_Evaluate the R x C bins of one section._ 
```C++
size_t dp_dft_matrix_execute (
    dp_dft_matrix_state_t * s,
    const float _Complex * in,
    size_t n_in,
    size_t in_row_stride,
    float _Complex * out,
    size_t max_out
) 
```



The input is read at `in[y * in_row_stride + x]` for `y < Ly` and `x < Lx`. The output is R x C row-major, `out[r * C + c]`. The stage order is the one the cost formula chooses (see the file comment).


The output is flat, R \* C samples, row-major: sample `r * C + c` is bin `(r, c)`, with rows the y bins. Reshape it to `(R, C)` to read it that way.



```C++
>>> import numpy as np
>>> from doppler.dft import MatrixDFT
>>> m = MatrixDFT(ly=4, lx=8, fc_rows=0.1, df_rows=0.0625,
...               count_rows=3, fc_cols=0.2, df_cols=0.125,
...               count_cols=5)
>>> y = m.execute(np.ones(32, dtype=np.complex64), in_row_stride=8)
>>> y.reshape(3, 5).shape
(3, 5)
```



Takes a non-const state because it owns the scratch.




**Parameters:**


* `s` Must be non-NULL. 
* `in` The input, at least `n_in` samples. 
* `n_in` Length of `in`, in samples. 
* `in_row_stride` Distance between row starts. 0 selects `Lx`; any other value must be at least `Lx`. 
* `out` Receives R \* C samples. 
* `max_out` Length of `out`, in samples. 



**Returns:**

R \* C on success. `SIZE_MAX` with nothing written when any refusal in the file comment holds. 





        

<hr>



### function dp\_dft\_matrix\_execute\_max\_out 

_The largest output a call can write, R \* C._ 
```C++
size_t dp_dft_matrix_execute_max_out (
    const dp_dft_matrix_state_t * s,
    size_t n_in
) 
```



Independent of `n_in`. Use it to size an `out` buffer before execute().




**Parameters:**


* `s` Must be non-NULL. 
* `n_in` Ignored. Present so the size query matches execute(). 



**Returns:**

R \* C samples. 





        

<hr>



### function dp\_dft\_matrix\_execute\_order 

_Test seam: execute with the stage order chosen by the caller._ 
```C++
size_t dp_dft_matrix_execute_order (
    dp_dft_matrix_state_t * s,
    const float _Complex * in,
    size_t n_in,
    size_t in_row_stride,
    float _Complex * out,
    size_t max_out,
    int x_first
) 
```



Has the same contract and refusals as [**dp\_dft\_matrix\_execute()**](dft__matrix__core_8h.md#function-dp_dft_matrix_execute). Only `x_first` differs: nonzero runs stage x first, zero runs stage y first. The tests use it to check that both orders agree within the bound. Callers do not need it, because the formula's order is the one that is fast.




**Parameters:**


* `s` Must be non-NULL. 
* `in` As [**dp\_dft\_matrix\_execute()**](dft__matrix__core_8h.md#function-dp_dft_matrix_execute). 
* `n_in` As [**dp\_dft\_matrix\_execute()**](dft__matrix__core_8h.md#function-dp_dft_matrix_execute). 
* `in_row_stride` As [**dp\_dft\_matrix\_execute()**](dft__matrix__core_8h.md#function-dp_dft_matrix_execute). 
* `out` As [**dp\_dft\_matrix\_execute()**](dft__matrix__core_8h.md#function-dp_dft_matrix_execute). 
* `max_out` As [**dp\_dft\_matrix\_execute()**](dft__matrix__core_8h.md#function-dp_dft_matrix_execute). 
* `x_first` Nonzero for stage x first, zero for stage y first. 



**Returns:**

As [**dp\_dft\_matrix\_execute()**](dft__matrix__core_8h.md#function-dp_dft_matrix_execute). 





        

<hr>



### function dp\_dft\_matrix\_get\_count\_cols 

_Column-bin count C._ 
```C++
size_t dp_dft_matrix_get_count_cols (
    const dp_dft_matrix_state_t * s
) 
```





**Parameters:**


* `s` Must be non-NULL. 



**Returns:**

The number of column bins, fixed at create. 





        

<hr>



### function dp\_dft\_matrix\_get\_count\_rows 

_Row-bin count R._ 
```C++
size_t dp_dft_matrix_get_count_rows (
    const dp_dft_matrix_state_t * s
) 
```





**Parameters:**


* `s` Must be non-NULL. 



**Returns:**

The number of row bins, fixed at create. 





        

<hr>



### function dp\_dft\_matrix\_get\_lx 

_Input length Lx of the object._ 
```C++
size_t dp_dft_matrix_get_lx (
    const dp_dft_matrix_state_t * s
) 
```





**Parameters:**


* `s` Must be non-NULL. 



**Returns:**

The column-axis input length, fixed at create. 





        

<hr>



### function dp\_dft\_matrix\_get\_ly 

_Input length Ly of the object._ 
```C++
size_t dp_dft_matrix_get_ly (
    const dp_dft_matrix_state_t * s
) 
```





**Parameters:**


* `s` Must be non-NULL. 



**Returns:**

The row-axis input length, fixed at create. 





        

<hr>



### function dp\_dft\_matrix\_get\_state 

_Write the create parameters and the two centres into_ `blob` _._
```C++
void dp_dft_matrix_get_state (
    const dp_dft_matrix_state_t * s,
    void * blob
) 
```





**Parameters:**


* `s` Must be non-NULL. 
* `blob` At least dp\_dft\_matrix\_state\_bytes(s) bytes. 




        

<hr>



### function dp\_dft\_matrix\_reset 

_Return the object to its post-create state._ 
```C++
void dp_dft_matrix_reset (
    dp_dft_matrix_state_t * s
) 
```



The centres are the ones given at create. The scratch is not cleared: each execute overwrites the scratch it reads, so a reset would only spend a memset. Nothing here changes what a blob records.



```C++
>>> import numpy as np
>>> from doppler.dft import MatrixDFT
>>> m = MatrixDFT(ly=2, lx=4, fc_rows=0.1, df_rows=0.5, count_rows=1,
...               fc_cols=0.2, df_cols=0.25, count_cols=1)
>>> x = np.arange(8, dtype=np.complex64)
>>> at_create = m.execute(x)
>>> m.retune(0.3, 0.4)
>>> bool((m.execute(x) == at_create).all())  # moved to 0.3 and 0.4
False
>>> m.reset()  # back to 0.1 and 0.2; the scratch is left as it is
>>> bool((m.execute(x) == at_create).all())
True
```





**Parameters:**


* `s` Must be non-NULL. 




        

<hr>



### function dp\_dft\_matrix\_retune 

_Move the two centres and rebuild the phasors._ 
```C++
int dp_dft_matrix_retune (
    dp_dft_matrix_state_t * s,
    double fc_rows,
    double fc_cols
) 
```



The spacings and counts are fixed at create, so the baseband kernels are not rebuilt. Only the phasors `a[n]` of both axes are recomputed, which is the cost one candidate pays per retune.


A non-finite centre is refused before anything is written, so the object keeps the centres it had. So is a finite centre past the range rule of create, `|fc| max(L - 1, 1) <= DBL_MAX / 8` on its axis (`1e308` on an axis of any length). The Python method raises ValueError on refusal.



```C++
>>> from doppler.dft import MatrixDFT
>>> m = MatrixDFT(ly=2, lx=4, fc_rows=0.1, df_rows=0.5, count_rows=1,
...               fc_cols=0.2, df_cols=0.25, count_cols=1)
>>> m.retune(0.3, 0.4)  # moves the centres; the kernels are not rebuilt
```





**Parameters:**


* `s` Must be non-NULL. 
* `fc_rows` New row-axis centre. Refused unless `|fc_rows| max(Ly - 1, 1) <= DBL_MAX / 8`. 
* `fc_cols` New column-axis centre. Refused unless `|fc_cols| max(Lx - 1, 1) <= DBL_MAX / 8`. 



**Returns:**

DP\_OK when the centres moved; DP\_ERR\_INVALID when either was refused. 





        

<hr>



### function dp\_dft\_matrix\_set\_state 

_Restore a blob into_ `s` _._
```C++
int dp_dft_matrix_set_state (
    dp_dft_matrix_state_t * s,
    const void * blob
) 
```



The blob is checked whole before anything is written. It is rejected, and `s` is left unchanged, when its envelope does not match, or when `ly`, `lx`, either count, `sign` or either spacing differs from `s`. The thread count is not in the blob, so any blob of the same geometry restores.




**Parameters:**


* `s` Must be non-NULL. 
* `blob` A blob from [**dp\_dft\_matrix\_get\_state()**](dft__matrix__core_8h.md#function-dp_dft_matrix_get_state). 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID on any rejection. 





        

<hr>



### function dp\_dft\_matrix\_state\_bytes 

_Bytes in the blob_ [_**dp\_dft\_matrix\_get\_state()**_](dft__matrix__core_8h.md#function-dp_dft_matrix_get_state) _writes._
```C++
size_t dp_dft_matrix_state_bytes (
    const dp_dft_matrix_state_t * s
) 
```





**Parameters:**


* `s` Must be non-NULL. 



**Returns:**

The envelope plus payload size, in bytes. 





        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/dft_matrix/dft_matrix_core.h`

