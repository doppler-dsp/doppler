

# File pn\_core.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**pn**](dir_95c43a97468bba5f35ca9859d48b4113.md) **>** [**pn\_core.h**](pn__core_8h.md)

[Go to the source code of this file](pn__core_8h_source.md)

_PN component API._ [More...](#detailed-description)

* `#include "doppler/clib_common.h"`
* `#include "doppler/dp_state.h"`
* `#include "doppler/jm_perf.h"`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_pn\_state\_t**](structdp__pn__state__t.md) <br>_PN state._  |


## Public Types

| Type | Name |
| ---: | :--- |
| enum  | [**pn\_\_core\_8h\_1abc6126af1d45847bc59afa0aa3216b04**](#enum-pn__core_8h_1abc6126af1d45847bc59afa0aa3216b04)  <br> |




















## Public Functions

| Type | Name |
| ---: | :--- |
|  [**dp\_pn\_state\_t**](structdp__pn__state__t.md) \* | [**dp\_pn\_create**](#function-dp_pn_create) (uint64\_t poly, uint64\_t seed, uint32\_t length, int lfsr) <br>_Allocate and initialise a maximal-length-sequence LFSR. The register is seeded from_ `seed` _and will produce a pseudo-random binary sequence with period 2^length - 1 for any primitive_`poly` _. Both Galois and Fibonacci realizations share the same primitive polynomial and therefore the same period; they differ only in chip ordering/phase._ |
|  [**dp\_pn\_state\_t**](structdp__pn__state__t.md) \* | [**dp\_pn\_create\_mls**](#function-dp_pn_create_mls) (uint64\_t poly, uint64\_t seed, uint32\_t length, int lfsr) <br>_Allocate and initialise a maximal-length-sequence LFSR. The register is seeded from_ `seed` _and will produce a pseudo-random binary sequence with period 2^length - 1 for any primitive_`poly` _. Both Galois and Fibonacci realizations share the same primitive polynomial and therefore the same period; they differ only in chip ordering/phase. Leave_`poly` _at 0 and the maximal-length polynomial for_`length` _is used, so_`PN(seed=1, length=7)` _is the 127-chip m-sequence._ |
|  void | [**dp\_pn\_destroy**](#function-dp_pn_destroy) ([**dp\_pn\_state\_t**](structdp__pn__state__t.md) \* state) <br>_Destroy a pn instance and release all memory. Idempotent when_ `state` _is NULL; safe to call at any point in the lifecycle. After return the pointer is dangling — do not dereference it._ |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) int | [**dp\_pn\_fits\_register**](#function-dp_pn_fits_register) (uint64\_t v, uint32\_t n) <br>_Non-zero when_ `v` _fits a register of_`n` _bits: no bit at or above bit_`n` _._ |
|  size\_t | [**dp\_pn\_generate**](#function-dp_pn_generate) ([**dp\_pn\_state\_t**](structdp__pn__state__t.md) \* state, size\_t n, uint8\_t \* out, size\_t max\_out) <br>_Generate_ `n` _chips into_`out` _and advance the LFSR by_`n` _positions. Each element of_`out` _is 0 or 1. Requesting more than one MLS period is valid — the sequence simply wraps around. The Python binding returns a zero-copy NumPy uint8 view over a pre-allocated buffer; copy the result before calling generate again if you need a snapshot._ |
|  size\_t | [**dp\_pn\_generate\_max\_out**](#function-dp_pn_generate_max_out) ([**dp\_pn\_state\_t**](structdp__pn__state__t.md) \* state) <br>_Output capacity hint for_ [_**dp\_pn\_generate()**_](pn__core_8h.md#function-dp_pn_generate) _: always 0._ |
|  void | [**dp\_pn\_get\_state**](#function-dp_pn_get_state) (const [**dp\_pn\_state\_t**](structdp__pn__state__t.md) \* state, void \* blob) <br>_Serialize the LFSR register into_ `blob` _._ |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) uint64\_t | [**dp\_pn\_mls\_poly**](#function-dp_pn_mls_poly) (uint32\_t n) <br>_Maximal-length-sequence (MLS) primitive polynomial for a register of length_ `n` _, in this module's right-shift Galois convention._ |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) uint64\_t | [**dp\_pn\_register\_mask**](#function-dp_pn_register_mask) (uint32\_t n) <br>_The bits of an_ `n-bit` _register: what_[_**dp\_pn\_create()**_](pn__core_8h.md#function-dp_pn_create) _and_[_**dp\_gold\_create()**_](gold__core_8h.md#function-dp_gold_create) _keep of a seed, a poly or a tap set. All ones at 64._ |
|  void | [**dp\_pn\_reset**](#function-dp_pn_reset) ([**dp\_pn\_state\_t**](structdp__pn__state__t.md) \* state) <br>_Reset PN to its post-create state. Reloads the LFSR register from the original seed so the sequence restarts from chip 0. Useful for reproducible captures without re-allocating._  |
|  int | [**dp\_pn\_set\_state**](#function-dp_pn_set_state) ([**dp\_pn\_state\_t**](structdp__pn__state__t.md) \* state, const void \* blob) <br>_Restore the register from a_ [_**dp\_pn\_get\_state()**_](pn__core_8h.md#function-dp_pn_get_state) _blob._ |
|  size\_t | [**dp\_pn\_state\_bytes**](#function-dp_pn_state_bytes) (const [**dp\_pn\_state\_t**](structdp__pn__state__t.md) \* state) <br>_Serialized-state byte size._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) uint8\_t | [**dp\_pn\_step**](#function-dp_pn_step) ([**dp\_pn\_state\_t**](structdp__pn__state__t.md) \* state) <br>_Advance the LFSR one step and return the output chip (0 or 1). Both realizations output the register LSB and then shift right. Galois XORs the tap polynomial on a 1 output bit (internal feedback); Fibonacci computes the parity of all tapped positions and inserts it at the top (external feedback). Same primitive polynomial, same period. Inlined so per-sample modulators (e.g. synth's bpsk/qpsk data source) can pull chips in a tight hot loop without call overhead._  |



























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_PN\_STATE\_MAGIC**](pn__core_8h.md#define-dp_pn_state_magic)  `[**DP\_FOURCC**](dp__state_8h.md#define-dp_fourcc)('P', 'N', '\_', '\_')`<br>_State-blob magic for PN (FourCC "PN\_\_")._  |
| define  | [**DP\_PN\_STATE\_VERSION**](pn__core_8h.md#define-dp_pn_state_version)  `1u`<br>_State-blob layout version for PN._  |

## Detailed Description


Lifecycle: create -&gt; `[step / steps / reset]*` -&gt; destroy


Example: 
```C++
dp_pn_state_t *obj = dp_pn_create(96, 1, 7);
uint8_t y = dp_pn_step(obj);
dp_pn_destroy(obj);
```
 


    
## Public Types Documentation




### enum pn\_\_core\_8h\_1abc6126af1d45847bc59afa0aa3216b04 

```C++
enum pn__core_8h_1abc6126af1d45847bc59afa0aa3216b04 {
    DP_PN_GALOIS = 0,
    DP_PN_FIBONACCI = 1
};
```



LFSR realization: Galois (internal XOR) or Fibonacci (external XOR). 


        

<hr>
## Public Functions Documentation




### function dp\_pn\_create 

_Allocate and initialise a maximal-length-sequence LFSR. The register is seeded from_ `seed` _and will produce a pseudo-random binary sequence with period 2^length - 1 for any primitive_`poly` _. Both Galois and Fibonacci realizations share the same primitive polynomial and therefore the same period; they differ only in chip ordering/phase._
```C++
dp_pn_state_t * dp_pn_create (
    uint64_t poly,
    uint64_t seed,
    uint32_t length,
    int lfsr
) 
```





**Parameters:**


* `poly` Galois feedback tap polynomial (right-shift convention). The LSB is the tap at position 0 (always 1 for a primitive poly); bit k=1 means tap at position k. Default 96 (0x60) is primitive for length=7, giving period 127. The Fibonacci taps are derived automatically so you only supply one value. 
* `seed` Initial LFSR register state; must be non-zero WITHIN the register, `seed & dp_pn_register_mask (length)`  the all-zero state is a fixed point, and a seed that masks to it (128 on 7 bits) is refused like 0. Default 1. 
* `length` Register width in bits, 1..64. The sequence period is 2^length - 1 for a primitive polynomial. Default 7. 
* `lfsr` Realization: DP\_PN\_GALOIS (0, default) or DP\_PN\_FIBONACCI (1). Any other value selects DP\_PN\_GALOIS. 



**Returns:**

Heap-allocated state, or NULL if `length` is outside 1..64, the masked `seed` is zero, or allocation fails. 




**Note:**

Caller must call [**dp\_pn\_destroy()**](pn__core_8h.md#function-dp_pn_destroy) when done. 
```C++
>>> from doppler.wfm import PN
>>> import numpy as np
>>> p = PN(poly=96, seed=1, length=7)
>>> chips = p.generate(127)
>>> chips.dtype
dtype('uint8')
>>> int(chips.sum())   # 64 ones per MLS period (2^(n-1))
64
```
 





        

<hr>



### function dp\_pn\_create\_mls 

_Allocate and initialise a maximal-length-sequence LFSR. The register is seeded from_ `seed` _and will produce a pseudo-random binary sequence with period 2^length - 1 for any primitive_`poly` _. Both Galois and Fibonacci realizations share the same primitive polynomial and therefore the same period; they differ only in chip ordering/phase. Leave_`poly` _at 0 and the maximal-length polynomial for_`length` _is used, so_`PN(seed=1, length=7)` _is the 127-chip m-sequence._
```C++
dp_pn_state_t * dp_pn_create_mls (
    uint64_t poly,
    uint64_t seed,
    uint32_t length,
    int lfsr
) 
```





**Parameters:**


* `poly` Galois feedback tap polynomial (right-shift convention). The LSB is the tap at position 0 (always 1 for a primitive poly); bit k=1 means tap at position k. 0 (the default) selects the maximal-length polynomial for `length`. The Fibonacci taps are derived automatically so you only supply one value. 
* `seed` Initial LFSR register state; must be non-zero WITHIN the register, `seed & dp_pn_register_mask (length)`  the all-zero state is a fixed point, and a seed that masks to it (128 on 7 bits) is refused like 0. 
* `length` Register width in bits, 1..64. The sequence period is 2^length - 1 for a primitive polynomial. 
* `lfsr` Realization: DP\_PN\_GALOIS (0, default) or DP\_PN\_FIBONACCI (1). 



**Returns:**

Heap-allocated state, or NULL on a refused argument or allocation failure. 




**Note:**

Caller must call [**dp\_pn\_destroy()**](pn__core_8h.md#function-dp_pn_destroy) when done. A width with no m-sequence (anything outside 2..64) leaves `poly` at 0, which [**dp\_pn\_create()**](pn__core_8h.md#function-dp_pn_create) takes verbatim: a register with no feedback. 
```C++
>>> from doppler.wfm import PN
>>> p = PN(poly=96, seed=1, length=7)
>>> chips = p.generate(127)
>>> chips.dtype
dtype('uint8')
>>> int(chips.sum())   # 64 ones per MLS period (2^(n-1))
64
>>> int(PN(seed=1, length=7).generate(127).sum())
64
```
 





        

<hr>



### function dp\_pn\_destroy 

_Destroy a pn instance and release all memory. Idempotent when_ `state` _is NULL; safe to call at any point in the lifecycle. After return the pointer is dangling — do not dereference it._
```C++
void dp_pn_destroy (
    dp_pn_state_t * state
) 
```





**Parameters:**


* `state` Pointer to heap-allocated state; may be NULL (no-op). 
```C++
>>> from doppler.wfm import PN
>>> p = PN(poly=96, seed=1, length=7)
>>> p.destroy()   # explicit teardown; no exception
```
 




        

<hr>



### function dp\_pn\_fits\_register 

_Non-zero when_ `v` _fits a register of_`n` _bits: no bit at or above bit_`n` _._
```C++
JM_FORCEINLINE int dp_pn_fits_register (
    uint64_t v,
    uint32_t n
) 
```



The other half of the convention [**dp\_pn\_mls\_poly()**](pn__core_8h.md#function-dp_pn_mls_poly) states. [**dp\_pn\_create()**](pn__core_8h.md#function-dp_pn_create) and [**dp\_gold\_create()**](gold__core_8h.md#function-dp_gold_create) MASK a poly, a tap set or a seed to the register, silently, so a value with a bit above it is a different register from the one written: `0x40` on a 5-bit register is no feedback at all, and a seed of 32 is the all-zero register. Every caller that takes these numbers from a person refuses what this rejects, rather than letting the mask repair it  the Field grammar (doppler#1624) and a source's `pn_poly` (doppler#1636).



```C++
dp_pn_fits_register (0x12, 5);   // 1: x^5 + x^2 + 1's taps, inside 5 bits
dp_pn_fits_register (0x40, 5);   // 0: bit 6, above the register
dp_pn_fits_register (~0ull, 64); // 1: a 64-bit register holds every value
```





**Parameters:**


* `v` Poly, tap set or seed to test. 
* `n` Register length in bits; 64 or more accepts every value. 



**Returns:**

1 when `v` has no bit at or above bit `n`, else 0. 





        

<hr>



### function dp\_pn\_generate 

_Generate_ `n` _chips into_`out` _and advance the LFSR by_`n` _positions. Each element of_`out` _is 0 or 1. Requesting more than one MLS period is valid — the sequence simply wraps around. The Python binding returns a zero-copy NumPy uint8 view over a pre-allocated buffer; copy the result before calling generate again if you need a snapshot._
```C++
size_t dp_pn_generate (
    dp_pn_state_t * state,
    size_t n,
    uint8_t * out,
    size_t max_out
) 
```





**Parameters:**


* `state` Initialised PN state returned by `dp_pn_create`. 
* `n` Number of chips to produce. 
* `out` Output buffer of at least `n` uint8 elements; each element receives 0 or 1. 
* `max_out` Capacity of `out` in elements. Emission stops there, so the return value is the number actually written. 



**Returns:**

min(n, max\_out) chips. 
```C++
>>> from doppler.wfm import PN
>>> import numpy as np
>>> p = PN(poly=96, seed=1, length=7)
>>> chips = p.generate(127)
>>> chips[:8].tolist()
[1, 0, 0, 0, 0, 0, 1, 1]
>>> int(chips.sum())   # 64 ones per MLS period
64
```
 





        

<hr>



### function dp\_pn\_generate\_max\_out 

_Output capacity hint for_ [_**dp\_pn\_generate()**_](pn__core_8h.md#function-dp_pn_generate) _: always 0._
```C++
size_t dp_pn_generate_max_out (
    dp_pn_state_t * state
) 
```



The chip count is the caller's `n`, not a function of the state, so there is no state-derived bound; size `out` to `n`.




**Parameters:**


* `state` Unused. 



**Returns:**

0. 





        

<hr>



### function dp\_pn\_get\_state 

_Serialize the LFSR register into_ `blob` _._
```C++
void dp_pn_get_state (
    const dp_pn_state_t * state,
    void * blob
) 
```





**Parameters:**


* `state` Must be non-NULL. 
* `blob` Caller-owned buffer of at least [**dp\_pn\_state\_bytes()**](pn__core_8h.md#function-dp_pn_state_bytes) bytes. 




        

<hr>



### function dp\_pn\_mls\_poly 

_Maximal-length-sequence (MLS) primitive polynomial for a register of length_ `n` _, in this module's right-shift Galois convention._
```C++
JM_FORCEINLINE uint64_t dp_pn_mls_poly (
    uint32_t n
) 
```



The table lives here because the convention is pn's: `poly` is [**dp\_pn\_create()**](pn__core_8h.md#function-dp_pn_create)'s tap mask, and "which mask makes it maximal-length" is a fact about this LFSR, not about any caller. It is header-only so no component grows a link-line dependency for a lookup.


**A zero `poly` is not a polynomial.** [**dp\_pn\_create()**](pn__core_8h.md#function-dp_pn_create) takes the mask verbatim, so `poly = 0` is a register with no feedback: it shifts out the seed and then emits zeros forever. Every caller that lets a user say "default" therefore resolves it as `poly ? poly : dp_pn_mls_poly (n)`  wfm\_synth's create does, wfm\_frame's PN sequence kind does, and [**dp\_pn\_create\_mls()**](pn__core_8h.md#function-dp_pn_create_mls) is that resolution as a constructor (the `PN` binding calls it). A caller that forgets gets a constant field that still looks like a field.


Returns 0 for lengths outside 2..64 (caller errors). Generated from verified primitive polynomials (period 2^n-1); the n=2..16 values are unchanged.




**Parameters:**


* `n` Register length in bits. 



**Returns:**

Galois tap mask giving period 2^n - 1, or 0 when `n` is outside 2..64. 





        

<hr>



### function dp\_pn\_register\_mask 

_The bits of an_ `n-bit` _register: what_[_**dp\_pn\_create()**_](pn__core_8h.md#function-dp_pn_create) _and_[_**dp\_gold\_create()**_](gold__core_8h.md#function-dp_gold_create) _keep of a seed, a poly or a tap set. All ones at 64._
```C++
JM_FORCEINLINE uint64_t dp_pn_register_mask (
    uint32_t n
) 
```



A seed is refused when `(seed & dp_pn_register_mask (n)) == 0`, not when `seed == 0`: 128 on a 7-bit register is non-zero and masks to the all-zero register, the fixed point the rule exists to keep out (doppler#1640). A wide seed that masks to non-zero  129 to 1  is fine, and documented.




**Parameters:**


* `n` Register length in bits. 



**Returns:**

`(1 << n) - 1`, or all ones when `n` &gt;= 64. 





        

<hr>



### function dp\_pn\_reset 

_Reset PN to its post-create state. Reloads the LFSR register from the original seed so the sequence restarts from chip 0. Useful for reproducible captures without re-allocating._ 
```C++
void dp_pn_reset (
    dp_pn_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 
```C++
>>> from doppler.wfm import PN
>>> import numpy as np
>>> p = PN(poly=96, seed=1, length=7)
>>> a = p.generate(8).copy()
>>> p.reset()
>>> np.array_equal(a, p.generate(8))
True
```
 




        

<hr>



### function dp\_pn\_set\_state 

_Restore the register from a_ [_**dp\_pn\_get\_state()**_](pn__core_8h.md#function-dp_pn_get_state) _blob._
```C++
int dp_pn_set_state (
    dp_pn_state_t * state,
    const void * blob
) 
```



The poly, length and realization are the receiving instance's own, so restore into an identically built PN. The register must be what a live one can hold: no bit above the length (the Fibonacci step never masks), and non-zero unless this configuration can reach zero (doppler#2641). Only a Galois `poly` without the x^length term (bit length-1) can: its step is not invertible, so a seed create() accepts may run down to the all-zero register, which then emits zeros forever. Such a PN's own blob restores; every other configuration refuses a zero register.




**Parameters:**


* `state` Must be non-NULL. 
* `blob` Blob from [**dp\_pn\_get\_state()**](pn__core_8h.md#function-dp_pn_get_state). 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID on a magic, version, endian or size mismatch, an over-wide register, or a zero register this configuration cannot reach (`state` untouched). 





        

<hr>



### function dp\_pn\_state\_bytes 

_Serialized-state byte size._ 
```C++
size_t dp_pn_state_bytes (
    const dp_pn_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL (its contents do not affect the size). 



**Returns:**

Bytes: the [**dp\_state\_hdr\_t**](structdp__state__hdr__t.md) envelope plus one uint64 register. 





        

<hr>



### function dp\_pn\_step 

_Advance the LFSR one step and return the output chip (0 or 1). Both realizations output the register LSB and then shift right. Galois XORs the tap polynomial on a 1 output bit (internal feedback); Fibonacci computes the parity of all tapped positions and inserts it at the top (external feedback). Same primitive polynomial, same period. Inlined so per-sample modulators (e.g. synth's bpsk/qpsk data source) can pull chips in a tight hot loop without call overhead._ 
```C++
JM_FORCEINLINE uint8_t dp_pn_step (
    dp_pn_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

Output chip: 0 or 1 (register LSB before the shift). 





        

<hr>
## Macro Definition Documentation





### define DP\_PN\_STATE\_MAGIC 

_State-blob magic for PN (FourCC "PN\_\_")._ 
```C++
#define DP_PN_STATE_MAGIC `DP_FOURCC ('P', 'N', '_', '_')`
```




<hr>



### define DP\_PN\_STATE\_VERSION 

_State-blob layout version for PN._ 
```C++
#define DP_PN_STATE_VERSION `1u`
```




<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/pn/pn_core.h`

