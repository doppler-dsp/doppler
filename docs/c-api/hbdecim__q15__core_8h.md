

# File hbdecim\_q15\_core.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**hbdecim\_q15**](dir_0dbd0f8cb615d6b620ef5cfddeb71b4a.md) **>** [**hbdecim\_q15\_core.h**](hbdecim__q15__core_8h.md)

[Go to the source code of this file](hbdecim__q15__core_8h_source.md)

_Fixed-point halfband 2:1 decimator for interleaved IQ int16 samples._ [More...](#detailed-description)

* `#include <stddef.h>`
* `#include <stdint.h>`
* `#include "doppler/dp_state.h"`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_hbdecim\_q15\_state\_t**](structdp__hbdecim__q15__state__t.md) <br>_HalfbandDecimatorQ15 state: Q15 FIR-branch coefficients, four dual-write int16 delay rings and a one-sample carry._  |






















## Public Functions

| Type | Name |
| ---: | :--- |
|  size\_t | [**dp\_hbdecim\_q15\_consumed**](#function-dp_hbdecim_q15_consumed) (const [**dp\_hbdecim\_q15\_state\_t**](structdp__hbdecim__q15__state__t.md) \* r) <br>_Complex input samples the last_ [_**dp\_hbdecim\_q15\_execute()**_](hbdecim__q15__core_8h.md#function-dp_hbdecim_q15_execute) _took._ |
|  [**dp\_hbdecim\_q15\_state\_t**](structdp__hbdecim__q15__state__t.md) \* | [**dp\_hbdecim\_q15\_create**](#function-dp_hbdecim_q15_create) (size\_t num\_taps, const float \* h) <br>_Allocate and initialise a fixed-point halfband 2:1 decimator. The FIR branch coefficients are supplied as float and converted internally to Q15 with a x0.5 polyphase rate scaling. The full halfband prototype is sparse (every other tap is zero); supply only the non-zero FIR branch taps, not the full sparse prototype._  |
|  void | [**dp\_hbdecim\_q15\_destroy**](#function-dp_hbdecim_q15_destroy) ([**dp\_hbdecim\_q15\_state\_t**](structdp__hbdecim__q15__state__t.md) \* r) <br>_Free all heap resources owned by the decimator state. Releases the Q15 coefficient buffer, all four delay rings, and the state struct itself. Passing NULL is a no-op. The Python wrapper calls this in_ **del** _and_**exit** _; call it explicitly only for deterministic release before GC reclaims the object._ |
|  size\_t | [**dp\_hbdecim\_q15\_execute**](#function-dp_hbdecim_q15_execute) ([**dp\_hbdecim\_q15\_state\_t**](structdp__hbdecim__q15__state__t.md) \* r, const int16\_t \* in, size\_t n\_in, int16\_t \* out, size\_t max\_out) <br>_Decimate a block of interleaved IQ int16 samples by 2. Input must be interleaved int16\_t IQ pairs (I₀ Q₀ I₁ Q₁ …); pass a 1-D array of 2\*n\_complex elements. Each pair of complex input samples produces one complex output sample, counting an IQ pair held from the previous call as the first of the block, so an array of length 2N yields at most (N + held) / 2 output pairs. An IQ pair left unpaired at the end is held for the next call, so contiguous blocks give the same output as one large block._  |
|  size\_t | [**dp\_hbdecim\_q15\_execute\_max\_out**](#function-dp_hbdecim_q15_execute_max_out) ([**dp\_hbdecim\_q15\_state\_t**](structdp__hbdecim__q15__state__t.md) \* r) <br>_Maximum output samples for a given input length._  |
|  size\_t | [**dp\_hbdecim\_q15\_get\_num\_taps**](#function-dp_hbdecim_q15_get_num_taps) (const [**dp\_hbdecim\_q15\_state\_t**](structdp__hbdecim__q15__state__t.md) \* r) <br>_FIR branch length as supplied to the constructor. This is the count of non-zero symmetric taps in the FIR branch, not the full sparse halfband prototype length. Useful for introspection when chaining multiple stages with programmatically computed filter banks._  |
|  double | [**dp\_hbdecim\_q15\_get\_rate**](#function-dp_hbdecim_q15_get_rate) (const [**dp\_hbdecim\_q15\_state\_t**](structdp__hbdecim__q15__state__t.md) \* r) <br>_The sample-rate reduction factor; always 0.5 for 2:1 decimation. Exposed as a read-only property so pipelines can query the rate of each stage programmatically without hard-coding the 2:1 assumption._  |
|  void | [**dp\_hbdecim\_q15\_get\_state**](#function-dp_hbdecim_q15_get_state) (const [**dp\_hbdecim\_q15\_state\_t**](structdp__hbdecim__q15__state__t.md) \* state, void \* blob) <br>_Serialize rings, heads and the pending pair into a blob._  |
|  void | [**dp\_hbdecim\_q15\_reset**](#function-dp_hbdecim_q15_reset) ([**dp\_hbdecim\_q15\_state\_t**](structdp__hbdecim__q15__state__t.md) \* r) <br>_Zero all delay rings and clear the pending-sample flag. After a reset the decimator behaves identically to a freshly constructed instance: the four dual-write delay rings are zeroed and has\_pending is cleared, so no partial IQ pair carries over. Call this between unrelated signal segments to prevent inter-segment leakage._  |
|  int | [**dp\_hbdecim\_q15\_set\_state**](#function-dp_hbdecim_q15_set_state) ([**dp\_hbdecim\_q15\_state\_t**](structdp__hbdecim__q15__state__t.md) \* state, const void \* blob) <br>_Restore rings, heads and the pending pair from a blob._  |
|  size\_t | [**dp\_hbdecim\_q15\_state\_bytes**](#function-dp_hbdecim_q15_state_bytes) (const [**dp\_hbdecim\_q15\_state\_t**](structdp__hbdecim__q15__state__t.md) \* state) <br>_Size of this instance's serialized state blob._  |



























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_HBDECIM\_Q15\_STATE\_MAGIC**](hbdecim__q15__core_8h.md#define-dp_hbdecim_q15_state_magic)  `[**DP\_FOURCC**](dp__state_8h.md#define-dp_fourcc) ('H','B','1','5')`<br>_State-blob magic ("HB15"); set\_state() rejects any other._  |
| define  | [**DP\_HBDECIM\_Q15\_STATE\_VERSION**](hbdecim__q15__core_8h.md#define-dp_hbdecim_q15_state_version)  `1u`<br>_State-blob layout version; bumped when the payload changes._  |

## Detailed Description


Input: interleaved int16\_t pairs (I₀ Q₀ I₁ Q₁ …) as produced by ADCIQ. Output: decimated 2:1 interleaved int16\_t IQ pairs.


### Algorithm



The halfband filter has the polyphase property: one branch is a pure delay (every other sample passes through unchanged) and the other branch carries the FIR computation. Caller supplies the FIR branch coefficients as float; they are converted to Q15 internally with the standard x0.5 rate scaling.


The symmetric-fold optimisation halves the number of multiplications: instead of computing Sum `h[k]`\*`x[n-k]` for all k, the filter computes Sum `h[k]`\*(`x[n-k]` + `x[n-(N-1-k)]`) for k = 0..N/2-1, exploiting `h[k]` = `h[N-1-k]`. The center tap is a single unconditional right-shift (x0.5, baked in as the polyphase rate identity).


On AVX2 the inner loop uses \_mm256\_madd\_epi16 to multiply 16 int16\_t coefficient values against 16 int16\_t delay-line samples in a single instruction, accumulating into 8 int32\_t lanes. The fold is never formed as an int16\_t (that would overflow above -6 dBFS): each 16-sample block is multiplied twice, once against the left slice and once against the reversed right slice, and the two products are summed in int32\_t. I and Q run as two independent madd chains on the same coefficient vector. The int32\_t lanes are reduced to int64\_t before the final round-and-shift to Q15 output, which saturates to the int16\_t range.



### Delay-line layout



Even- and odd-indexed input samples are demultiplexed into separate I and Q rings (four int16\_t dual-write rings total). The dual-write trick stores each value at position p and p+cap so the FIR inner loop reads a contiguous slice — no modulo arithmetic in the hot path.



### Lifecycle




```C++
dp_hbdecim_q15_state_t *r = dp_hbdecim_q15_create(num_taps, h_fir);
// in:  interleaved int16_t IQ, 2*n_in elements
// out: interleaved int16_t IQ, 2*n_out elements (n_out <= n_in/2)
size_t n = dp_hbdecim_q15_execute(r, in, n_in, out, max_out);
dp_hbdecim_q15_destroy(r);
```
 



    
## Public Functions Documentation




### function dp\_hbdecim\_q15\_consumed 

_Complex input samples the last_ [_**dp\_hbdecim\_q15\_execute()**_](hbdecim__q15__core_8h.md#function-dp_hbdecim_q15_execute) _took._
```C++
size_t dp_hbdecim_q15_consumed (
    const dp_hbdecim_q15_state_t * r
) 
```



Equal to its `n_in` unless `out` filled first; then the caller resumes at in + 2 \* consumed int16 elements. 0 after create, reset and set\_state.




**Parameters:**


* `r` Must be non-NULL. 



**Returns:**

Complex input samples taken by the last execute. 





        

<hr>



### function dp\_hbdecim\_q15\_create 

_Allocate and initialise a fixed-point halfband 2:1 decimator. The FIR branch coefficients are supplied as float and converted internally to Q15 with a x0.5 polyphase rate scaling. The full halfband prototype is sparse (every other tap is zero); supply only the non-zero FIR branch taps, not the full sparse prototype._ 
```C++
dp_hbdecim_q15_state_t * dp_hbdecim_q15_create (
    size_t num_taps,
    const float * h
) 
```





**Parameters:**


* `num_taps` Number of FIR branch coefficients in h (&gt;= 1). 
* `h` Float FIR branch coefficients of length num\_taps. Must be symmetric (`h[k]` == `h[num_taps-1-k]`): only the first num\_taps/2 are read, scaled by 0.5 and saturated to Q15. 



**Returns:**

Heap-allocated state, or NULL when `num_taps` is 0, `h` is NULL, or an allocation fails. 
```C++
>>> import numpy as np
>>> from doppler.resample import HalfbandDecimatorQ15
>>> h = np.array([0.25, 0.5, 0.25], dtype=np.float32)
>>> dec = HalfbandDecimatorQ15(h)
>>> dec.num_taps
3
>>> dec.rate
0.5
```
 





        

<hr>



### function dp\_hbdecim\_q15\_destroy 

_Free all heap resources owned by the decimator state. Releases the Q15 coefficient buffer, all four delay rings, and the state struct itself. Passing NULL is a no-op. The Python wrapper calls this in_ **del** _and_**exit** _; call it explicitly only for deterministic release before GC reclaims the object._
```C++
void dp_hbdecim_q15_destroy (
    dp_hbdecim_q15_state_t * r
) 
```





**Parameters:**


* `r` Decimator state, or NULL. 
```C++
>>> import numpy as np
>>> from doppler.resample import HalfbandDecimatorQ15
>>> h = np.array([0.25, 0.5, 0.25], dtype=np.float32)
>>> with HalfbandDecimatorQ15(h) as dec:
...     y = dec.execute(
...         np.array([1000, 0, 1000, 0, 1000, 0, 1000, 0],
...                  dtype=np.int16))
...     y.dtype
dtype('int16')
```
 




        

<hr>



### function dp\_hbdecim\_q15\_execute 

_Decimate a block of interleaved IQ int16 samples by 2. Input must be interleaved int16\_t IQ pairs (I₀ Q₀ I₁ Q₁ …); pass a 1-D array of 2\*n\_complex elements. Each pair of complex input samples produces one complex output sample, counting an IQ pair held from the previous call as the first of the block, so an array of length 2N yields at most (N + held) / 2 output pairs. An IQ pair left unpaired at the end is held for the next call, so contiguous blocks give the same output as one large block._ 
```C++
size_t dp_hbdecim_q15_execute (
    dp_hbdecim_q15_state_t * r,
    const int16_t * in,
    size_t n_in,
    int16_t * out,
    size_t max_out
) 
```





**Parameters:**


* `r` Decimator state. 
* `in` Interleaved int16\_t IQ input array of 2\*n\_in elements (I₀ Q₀ I₁ Q₁ …). 
* `n_in` Number of complex input pairs (half the int16 element count). 
* `out` Output buffer; caller must provide space for 2\*max\_out int16\_t values (one interleaved I/Q pair per output). 
* `max_out` Capacity of out in COMPLEX samples  half its int16\_t element count. The loop guards on the complex index, so a value in int16 units would let it write 2x the buffer. 



**Returns:**

min(available, max\_out) COMPLEX samples  twice that many int16\_t values; 0 when `n_in` or `max_out` is 0. When `max_out` stops the loop early, the call stops at the pair boundary and drops nothing: [**dp\_hbdecim\_q15\_consumed()**](hbdecim__q15__core_8h.md#function-dp_hbdecim_q15_consumed) says how much input it took, and offering the rest again resumes exactly (doppler#2643). 
```C++
>>> import numpy as np
>>> from doppler.resample import HalfbandDecimatorQ15
>>> h = np.array([0.25, 0.5, 0.25], dtype=np.float32)
>>> dec = HalfbandDecimatorQ15(h)
>>> x = np.array([1000, 0, 1000, 0, 1000, 0, 1000, 0], dtype=np.int16)
>>> y = dec.execute(x)
>>> y.dtype
dtype('int16')
>>> y.shape
(4,)
>>> y.tolist()
[0, 0, 625, 0]
```
 





        

<hr>



### function dp\_hbdecim\_q15\_execute\_max\_out 

_Maximum output samples for a given input length._ 
```C++
size_t dp_hbdecim_q15_execute_max_out (
    dp_hbdecim_q15_state_t * r
) 
```



Returns 0 to trigger the lazy-alloc path in the Python glue: the output buffer is sized to n\_in on first call (always sufficient for 2:1).




**Parameters:**


* `r` Decimator state (unused). 



**Returns:**

Always 0 (no fixed bound; size the output from n\_in). 





        

<hr>



### function dp\_hbdecim\_q15\_get\_num\_taps 

_FIR branch length as supplied to the constructor. This is the count of non-zero symmetric taps in the FIR branch, not the full sparse halfband prototype length. Useful for introspection when chaining multiple stages with programmatically computed filter banks._ 
```C++
size_t dp_hbdecim_q15_get_num_taps (
    const dp_hbdecim_q15_state_t * r
) 
```





**Parameters:**


* `r` Decimator state (non-NULL). 



**Returns:**

num\_taps as passed to [**dp\_hbdecim\_q15\_create()**](hbdecim__q15__core_8h.md#function-dp_hbdecim_q15_create). 
```C++
>>> import numpy as np
>>> from doppler.resample import HalfbandDecimatorQ15
>>> h = np.array([0.25, 0.5, 0.25], dtype=np.float32)
>>> HalfbandDecimatorQ15(h).num_taps
3
```
 





        

<hr>



### function dp\_hbdecim\_q15\_get\_rate 

_The sample-rate reduction factor; always 0.5 for 2:1 decimation. Exposed as a read-only property so pipelines can query the rate of each stage programmatically without hard-coding the 2:1 assumption._ 
```C++
double dp_hbdecim_q15_get_rate (
    const dp_hbdecim_q15_state_t * r
) 
```





**Parameters:**


* `r` Decimator state (unused). 



**Returns:**

0.5 (output rate / input rate). 
```C++
>>> import numpy as np
>>> from doppler.resample import HalfbandDecimatorQ15
>>> h = np.array([0.25, 0.5, 0.25], dtype=np.float32)
>>> HalfbandDecimatorQ15(h).rate
0.5
```
 





        

<hr>



### function dp\_hbdecim\_q15\_get\_state 

_Serialize rings, heads and the pending pair into a blob._ 
```C++
void dp_hbdecim_q15_get_state (
    const dp_hbdecim_q15_state_t * state,
    void * blob
) 
```





**Parameters:**


* `state` Instance to snapshot (non-NULL). 
* `blob` Destination of at least [**dp\_hbdecim\_q15\_state\_bytes()**](hbdecim__q15__core_8h.md#function-dp_hbdecim_q15_state_bytes) bytes. 




        

<hr>



### function dp\_hbdecim\_q15\_reset 

_Zero all delay rings and clear the pending-sample flag. After a reset the decimator behaves identically to a freshly constructed instance: the four dual-write delay rings are zeroed and has\_pending is cleared, so no partial IQ pair carries over. Call this between unrelated signal segments to prevent inter-segment leakage._ 
```C++
void dp_hbdecim_q15_reset (
    dp_hbdecim_q15_state_t * r
) 
```





**Parameters:**


* `r` Decimator state (non-NULL). 
```C++
>>> import numpy as np
>>> from doppler.resample import HalfbandDecimatorQ15
>>> h = np.array([0.25, 0.5, 0.25], dtype=np.float32)
>>> dec = HalfbandDecimatorQ15(h)
>>> x = np.array([1000, 0, 1000, 0, 1000, 0, 1000, 0], dtype=np.int16)
>>> _ = dec.execute(x)
>>> dec.reset()
>>> y = dec.execute(x)
>>> y.tolist()
[0, 0, 625, 0]
```
 




        

<hr>



### function dp\_hbdecim\_q15\_set\_state 

_Restore rings, heads and the pending pair from a blob._ 
```C++
int dp_hbdecim_q15_set_state (
    dp_hbdecim_q15_state_t * state,
    const void * blob
) 
```



The instance must have been created with the same num\_taps (the size check enforces the ring capacity, not the coefficients). The restored heads are not range-checked against cap.




**Parameters:**


* `state` Instance to overwrite (non-NULL). 
* `blob` Blob of [**dp\_hbdecim\_q15\_state\_bytes()**](hbdecim__q15__core_8h.md#function-dp_hbdecim_q15_state_bytes) bytes. 



**Returns:**

DP\_OK on success; DP\_ERR\_INVALID (state untouched) when the magic, version, endianness or size does not match. 





        

<hr>



### function dp\_hbdecim\_q15\_state\_bytes 

_Size of this instance's serialized state blob._ 
```C++
size_t dp_hbdecim_q15_state_bytes (
    const dp_hbdecim_q15_state_t * state
) 
```





**Parameters:**


* `state` Instance to size (non-NULL). 



**Returns:**

Bytes: envelope + two heads + pending flag and pair + the four 2\*cap rings. 





        

<hr>
## Macro Definition Documentation





### define DP\_HBDECIM\_Q15\_STATE\_MAGIC 

_State-blob magic ("HB15"); set\_state() rejects any other._ 
```C++
#define DP_HBDECIM_Q15_STATE_MAGIC `DP_FOURCC ('H','B','1','5')`
```




<hr>



### define DP\_HBDECIM\_Q15\_STATE\_VERSION 

_State-blob layout version; bumped when the payload changes._ 
```C++
#define DP_HBDECIM_Q15_STATE_VERSION `1u`
```




<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/hbdecim_q15/hbdecim_q15_core.h`

