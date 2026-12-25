

# File farrow\_core.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**farrow**](dir_f5d5da611c5546f094b053d8a6116219.md) **>** [**farrow\_core.h**](farrow__core_8h.md)

[Go to the source code of this file](farrow__core_8h_source.md)

_Farrow fractional-delay interpolator — linear / parabolic / cubic._ [More...](#detailed-description)

* `#include "doppler/clib_common.h"`
* `#include "doppler/jm_perf.h"`
* `#include "doppler/dp_state.h"`
* `#include "doppler/dp_complex.h"`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_farrow\_state\_t**](structdp__farrow__state__t.md) <br>_Farrow interpolator state (4-tap delay line + order)._  |


## Public Types

| Type | Name |
| ---: | :--- |
| enum  | [**farrow\_\_core\_8h\_1a06fc87d81c62e9abb8790b6e5713c55b**](#enum-farrow__core_8h_1a06fc87d81c62e9abb8790b6e5713c55b)  <br>_Interpolator order, passed to_ [_**dp\_farrow\_create()**_](farrow__core_8h.md#function-dp_farrow_create) _/_[_**dp\_farrow\_init()**_](farrow__core_8h.md#function-dp_farrow_init) _._ |




















## Public Functions

| Type | Name |
| ---: | :--- |
|  [**dp\_farrow\_state\_t**](structdp__farrow__state__t.md) \* | [**dp\_farrow\_create**](#function-dp_farrow_create) (int order) <br>_Create a Farrow interpolator._  |
|  size\_t | [**dp\_farrow\_delay**](#function-dp_farrow_delay) ([**dp\_farrow\_state\_t**](structdp__farrow__state__t.md) \* state, const float \_Complex \* x, size\_t x\_len, double mu, float \_Complex \* out, size\_t max\_out) <br>_Apply a constant fractional delay of_ `mu` _samples to a CF32 block._ |
|  size\_t | [**dp\_farrow\_delay\_max\_out**](#function-dp_farrow_delay_max_out) ([**dp\_farrow\_state\_t**](structdp__farrow__state__t.md) \* state) <br>_Output capacity hint for_ [_**dp\_farrow\_delay()**_](farrow__core_8h.md#function-dp_farrow_delay) _._ |
|  void | [**dp\_farrow\_destroy**](#function-dp_farrow_destroy) ([**dp\_farrow\_state\_t**](structdp__farrow__state__t.md) \* state) <br>_Destroy a Farrow interpolator._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) [**JM\_HOT**](jm__perf_8h.md#define-jm_hot) float \_Complex | [**dp\_farrow\_eval**](#function-dp_farrow_eval) (const [**dp\_farrow\_state\_t**](structdp__farrow__state__t.md) \* s, float mu) <br>_Interpolate at fractional offset_ `mu` _∈_`[0,1)` _between_`d[1]` _and_`d[2]` _._ |
|  size\_t | [**dp\_farrow\_get\_group\_delay**](#function-dp_farrow_get_group_delay) (const [**dp\_farrow\_state\_t**](structdp__farrow__state__t.md) \* state) <br>_Group delay of the interpolator, in samples._  |
|  void | [**dp\_farrow\_get\_state**](#function-dp_farrow_get_state) (const [**dp\_farrow\_state\_t**](structdp__farrow__state__t.md) \* state, void \* blob) <br>_Serialize the whole state struct (delay line and order)._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) void | [**dp\_farrow\_init**](#function-dp_farrow_init) ([**dp\_farrow\_state\_t**](structdp__farrow__state__t.md) \* s, int order) <br>_Initialise in place: set order, clear the delay line._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) [**JM\_HOT**](jm__perf_8h.md#define-jm_hot) void | [**dp\_farrow\_push**](#function-dp_farrow_push) ([**dp\_farrow\_state\_t**](structdp__farrow__state__t.md) \* s, float \_Complex x) <br>_Push one input sample into the delay line (oldest drops out)._  |
|  void | [**dp\_farrow\_reset**](#function-dp_farrow_reset) ([**dp\_farrow\_state\_t**](structdp__farrow__state__t.md) \* state) <br>_Clear the interpolator delay line; keep the order._  |
|  int | [**dp\_farrow\_set\_state**](#function-dp_farrow_set_state) ([**dp\_farrow\_state\_t**](structdp__farrow__state__t.md) \* state, const void \* blob) <br>_Restore the whole state struct (delay line and order) from_ `blob` _._ |
|  size\_t | [**dp\_farrow\_state\_bytes**](#function-dp_farrow_state_bytes) (const [**dp\_farrow\_state\_t**](structdp__farrow__state__t.md) \* state) <br>_Size in bytes of the blob_ [_**dp\_farrow\_get\_state()**_](farrow__core_8h.md#function-dp_farrow_get_state) _writes._ |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) int | [**dp\_farrow\_state\_ok**](#function-dp_farrow_state_ok) (const [**dp\_farrow\_state\_t**](structdp__farrow__state__t.md) \* s) <br>_A Farrow state a blob may carry: one of the three orders._  |



























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_FARROW\_GROUP\_DELAY**](farrow__core_8h.md#define-dp_farrow_group_delay)  `2u`<br>_Group delay in samples, identical for every order._  |
| define  | [**DP\_FARROW\_STATE\_MAGIC**](farrow__core_8h.md#define-dp_farrow_state_magic)  `[**DP\_FOURCC**](dp__state_8h.md#define-dp_fourcc) ('F', 'R', 'R', 'W')`<br>_Envelope magic ("FRRW") identifying a Farrow state blob._  |
| define  | [**DP\_FARROW\_STATE\_VERSION**](farrow__core_8h.md#define-dp_farrow_state_version)  `1u`<br>_Layout version of the Farrow state blob._  |

## Detailed Description


A selectable-order Lagrange interpolator in Farrow (Horner-in-µ) form — the lean alternative to a full polyphase resampler when all you need is a fractional-delay tap for a timing loop. All three orders share one 4-tap delay line and interpolate at the SAME point — between the two middle taps — so the **group delay is 2 samples regardless of order**, which keeps a driving symbol-timing loop order-agnostic. Push input samples with [**dp\_farrow\_push()**](farrow__core_8h.md#function-dp_farrow_push); evaluate the output at a fractional offset µ ∈ `[0,1)` with [**dp\_farrow\_eval()**](farrow__core_8h.md#function-dp_farrow_eval). The fractional offset is meant to come from an integer timing NCO (the post-wrap accumulator value), so the timing stays drift-free while only the interpolation itself is floating point.


order: 0 = linear (2-tap Lagrange), 1 = parabolic (4-tap symmetric piecewise-parabolic Farrow, α = 0.5), 2 = cubic (4-tap cubic Lagrange). All three are symmetric about the interpolation point, so the phase (delay) response is linear — no timing bias. Linear and cubic are exact for degree 1 and 3 polynomials; the piecewise-parabolic trades exactness for a flatter magnitude response than linear at no delay cost.


Lifecycle: dp\_farrow\_create -&gt; (push / eval / reset)\* -&gt; dp\_farrow\_destroy, or embed by value with [**dp\_farrow\_init()**](farrow__core_8h.md#function-dp_farrow_init).



```C++
dp_farrow_state_t f;
dp_farrow_init(&f, DP_FARROW_CUBIC);
for (size_t i = 0; i < n; i++) dp_farrow_push(&f, x[i]);
float _Complex y = dp_farrow_eval(&f, 0.3f);   // x interpolated 0.3 past tap[1]
```
 


    
## Public Types Documentation




### enum farrow\_\_core\_8h\_1a06fc87d81c62e9abb8790b6e5713c55b 

_Interpolator order, passed to_ [_**dp\_farrow\_create()**_](farrow__core_8h.md#function-dp_farrow_create) _/_[_**dp\_farrow\_init()**_](farrow__core_8h.md#function-dp_farrow_init) _._
```C++
enum farrow__core_8h_1a06fc87d81c62e9abb8790b6e5713c55b {
    DP_FARROW_LINEAR = 0,
    DP_FARROW_PARABOLIC = 1,
    DP_FARROW_CUBIC = 2
};
```




<hr>
## Public Functions Documentation




### function dp\_farrow\_create 

_Create a Farrow interpolator._ 
```C++
dp_farrow_state_t * dp_farrow_create (
    int order
) 
```





**Parameters:**


* `order` 0 = linear, 1 = parabolic, 2 = cubic; any other value is refused. Python takes the string "linear", "parabolic" or "cubic" (default "cubic"). 



**Returns:**

Heap-allocated state with a zeroed delay line, or NULL on an unknown `order` or allocation failure. 




**Note:**

Caller must call [**dp\_farrow\_destroy()**](farrow__core_8h.md#function-dp_farrow_destroy) when done. 





        

<hr>



### function dp\_farrow\_delay 

_Apply a constant fractional delay of_ `mu` _samples to a CF32 block._
```C++
size_t dp_farrow_delay (
    dp_farrow_state_t * state,
    const float _Complex * x,
    size_t x_len,
    double mu,
    float _Complex * out,
    size_t max_out
) 
```



Pushes each input sample through the delay line and evaluates the interpolator at the same fixed offset, so the whole block is delayed by a constant, non-integer amount. Output sample i is the input interpolated at `i - group_delay + mu`, i.e. the stream shifted later by `group_delay - mu` samples; the first `group_delay` outputs are the delay-line filling transient and should be discarded. Because the offset is held constant this is the open-loop use of the interpolator — a timing loop instead steers `mu` per sample via [**dp\_farrow\_push()**](farrow__core_8h.md#function-dp_farrow_push)/dp\_farrow\_eval().




**Parameters:**


* `state` Pointer to a valid [**dp\_farrow\_state\_t**](structdp__farrow__state__t.md). 
* `x` CF32 input samples. 
* `x_len` Number of input samples. 
* `mu` Fractional delay in samples; the offset in `[0,1)` into the interpolation interval (values outside extrapolate). 
* `out` Output buffer; one output per input sample. 
* `max_out` Capacity of `out` in samples. Processing stops once it is full: inputs past it are not pushed. 



**Returns:**

Number of samples written to `out`, `min(x_len, max_out)`; from Python, the CF32 output array (same length as `x`), each sample delayed by `group_delay - mu`.



```C++
>>> from doppler.resample import Farrow
>>> import numpy as np
>>> f = Farrow(order="cubic")
>>> x = np.arange(8, dtype=np.complex64)   # a ramp: exact interp
>>> y = f.delay(x, 0.5)                  # delay group_delay - 0.5
>>> [round(float(v.real), 4) for v in y]  # first 2 are transient
[0.0, -0.0625, 0.4375, 1.5, 2.5, 3.5, 4.5, 5.5]
```
 


        

<hr>



### function dp\_farrow\_delay\_max\_out 

_Output capacity hint for_ [_**dp\_farrow\_delay()**_](farrow__core_8h.md#function-dp_farrow_delay) _._
```C++
size_t dp_farrow_delay_max_out (
    dp_farrow_state_t * state
) 
```



delay() emits exactly one output per input sample, so the caller sizes `out` to the input length; this returns the "caller sizes it" sentinel.




**Parameters:**


* `state` Unused; may be any value. 



**Returns:**

Always 0. 





        

<hr>



### function dp\_farrow\_destroy 

_Destroy a Farrow interpolator._ 
```C++
void dp_farrow_destroy (
    dp_farrow_state_t * state
) 
```





**Parameters:**


* `state` May be NULL. 




        

<hr>



### function dp\_farrow\_eval 

_Interpolate at fractional offset_ `mu` _∈_`[0,1)` _between_`d[1]` _and_`d[2]` _._
```C++
JM_FORCEINLINE  JM_HOT float _Complex dp_farrow_eval (
    const dp_farrow_state_t * s,
    float mu
) 
```



Horner-in-µ evaluation of the order's Lagrange polynomial. µ = 0 returns `d[1]` (= input at i - 2); µ → 1 returns `d[2]`.




**Parameters:**


* `s` State. Must be non-NULL. 
* `mu` Fractional offset in `[0,1)`; values outside extrapolate. 



**Returns:**

The interpolated sample. An order other than linear or parabolic is evaluated as cubic. 





        

<hr>



### function dp\_farrow\_get\_group\_delay 

_Group delay of the interpolator, in samples._ 
```C++
size_t dp_farrow_get_group_delay (
    const dp_farrow_state_t * state
) 
```



The same for every order, since all three interpolate between the two middle taps.




**Parameters:**


* `state` Unused; may be any value. 



**Returns:**

DP\_FARROW\_GROUP\_DELAY (2). 





        

<hr>



### function dp\_farrow\_get\_state 

_Serialize the whole state struct (delay line and order)._ 
```C++
void dp_farrow_get_state (
    const dp_farrow_state_t * state,
    void * blob
) 
```





**Parameters:**


* `state` Must be non-NULL. 
* `blob` Caller-owned buffer of at least [**dp\_farrow\_state\_bytes()**](farrow__core_8h.md#function-dp_farrow_state_bytes) bytes. 




        

<hr>



### function dp\_farrow\_init 

_Initialise in place: set order, clear the delay line._ 
```C++
JM_FORCEINLINE void dp_farrow_init (
    dp_farrow_state_t * s,
    int order
) 
```





**Parameters:**


* `s` State to initialise (e.g. embedded by value). Must be non-NULL. 
* `order` DP\_FARROW\_LINEAR, DP\_FARROW\_PARABOLIC or DP\_FARROW\_CUBIC. Not refused here ([**dp\_farrow\_create()**](farrow__core_8h.md#function-dp_farrow_create) is the checked door): [**dp\_farrow\_eval()**](farrow__core_8h.md#function-dp_farrow_eval) reads any other value as cubic, so init stores exactly that. The state then carries an order [**dp\_farrow\_state\_ok()**](farrow__core_8h.md#function-dp_farrow_state_ok) accepts, and a round trip of a stream built from an out-of-range order does not fail on restore. 




        

<hr>



### function dp\_farrow\_push 

_Push one input sample into the delay line (oldest drops out)._ 
```C++
JM_FORCEINLINE  JM_HOT void dp_farrow_push (
    dp_farrow_state_t * s,
    float _Complex x
) 
```





**Parameters:**


* `s` State. Must be non-NULL. 
* `x` New input sample; becomes `d[3]`. 




        

<hr>



### function dp\_farrow\_reset 

_Clear the interpolator delay line; keep the order._ 
```C++
void dp_farrow_reset (
    dp_farrow_state_t * state
) 
```



Zeroes the 4-tap delay line so the next block starts from a filling transient again, exactly as a freshly created interpolator would. The order (linear / parabolic / cubic) is preserved, so the same object can be reused across independent bursts without rebuilding the polynomial. Call it between unrelated signal segments to stop the tail of one leaking into the head of the next.




**Parameters:**


* `state` Must be non-NULL.


```C++
>>> from doppler.resample import Farrow
>>> import numpy as np
>>> f = Farrow(order="cubic")
>>> _ = f.delay(np.ones(8, dtype=np.complex64), 0.25)  # leaves state
>>> f.reset()                                 # back to pristine
>>> x = np.arange(8, dtype=np.complex64)
>>> f.delay(x, 0.5)[3:].real.tolist()   # steady part: ramp - 1.5
[1.5, 2.5, 3.5, 4.5, 5.5]
```
 


        

<hr>



### function dp\_farrow\_set\_state 

_Restore the whole state struct (delay line and order) from_ `blob` _._
```C++
int dp_farrow_set_state (
    dp_farrow_state_t * state,
    const void * blob
) 
```



The envelope is validated first; on rejection `state` is unchanged.




**Parameters:**


* `state` Must be non-NULL. 
* `blob` A blob produced by [**dp\_farrow\_get\_state()**](farrow__core_8h.md#function-dp_farrow_get_state). 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID if the magic, version, endianness or size in the envelope does not match. 





        

<hr>



### function dp\_farrow\_state\_bytes 

_Size in bytes of the blob_ [_**dp\_farrow\_get\_state()**_](farrow__core_8h.md#function-dp_farrow_get_state) _writes._
```C++
size_t dp_farrow_state_bytes (
    const dp_farrow_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL (the size does not depend on it). 



**Returns:**

`sizeof(dp_state_hdr_t) + sizeof(dp_farrow_state_t)`. 





        

<hr>



### function dp\_farrow\_state\_ok 

_A Farrow state a blob may carry: one of the three orders._ 
```C++
JM_FORCEINLINE int dp_farrow_state_ok (
    const dp_farrow_state_t * s
) 
```



[**dp\_farrow\_create()**](farrow__core_8h.md#function-dp_farrow_create) refuses any other order, so a blob carrying one is forged, not a state (#2142). [**dp\_farrow\_eval()**](farrow__core_8h.md#function-dp_farrow_eval) would read it as cubic. Every set\_state that carries a Farrow, by itself or embedded, refuses it.




**Parameters:**


* `s` Decoded Farrow state. Must be non-NULL. 



**Returns:**

Non-zero when `order` is DP\_FARROW\_LINEAR, \_PARABOLIC or \_CUBIC. 





        

<hr>
## Macro Definition Documentation





### define DP\_FARROW\_GROUP\_DELAY 

_Group delay in samples, identical for every order._ 
```C++
#define DP_FARROW_GROUP_DELAY `2u`
```



All orders interpolate between tap `d[1]` and `d[2]`; `d[3]` is the newest sample, so the interpolation point (at mu = 0) lags the newest input by DP\_FARROW\_GROUP\_DELAY samples. 


        

<hr>



### define DP\_FARROW\_STATE\_MAGIC 

_Envelope magic ("FRRW") identifying a Farrow state blob._ 
```C++
#define DP_FARROW_STATE_MAGIC `DP_FOURCC ('F', 'R', 'R', 'W')`
```




<hr>



### define DP\_FARROW\_STATE\_VERSION 

_Layout version of the Farrow state blob._ 
```C++
#define DP_FARROW_STATE_VERSION `1u`
```




<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/farrow/farrow_core.h`

