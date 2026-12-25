

# File gold\_core.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**gold**](dir_3809e94b548bea726f665dae5e933c35.md) **>** [**gold\_core.h**](gold__core_8h.md)

[Go to the source code of this file](gold__core_8h_source.md)

_Gold code component API._ [More...](#detailed-description)

* `#include "doppler/clib_common.h"`
* `#include "doppler/dp_state.h"`
* `#include "doppler/jm_perf.h"`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_gold\_state\_t**](structdp__gold__state__t.md) <br>_Gold state._  |






















## Public Functions

| Type | Name |
| ---: | :--- |
|  [**dp\_gold\_state\_t**](structdp__gold__state__t.md) \* | [**dp\_gold\_create**](#function-dp_gold_create) (uint64\_t taps\_a, uint64\_t seed\_a, uint64\_t taps\_b, uint64\_t seed\_b, uint32\_t length) <br>_Allocate and initialise a CCSDS-style Gold code generator. Two independent Fibonacci LFSRs of the same_ `length` _free-run in lock-step; each output chip is the XOR of both registers' current top-bit (stage_`length` _, i.e. bit_`length-1` _). Both registers shift left one bit per chip: the new bit (parity of the tapped stages, read__before_ _the shift) enters at stage 1 (bit 0), and the old stage-_`length` _bit is discarded after being XORed into the output. The sequence period is_`2^length - 1` _for primitive_`taps_a` _/_`taps_b` _. With the CCSDS default polynomials the two m-sequences form a genuine "preferred pair" — their XOR family has a strict three-valued periodic autocorrelation/cross-correlation set_`{-1, -65, 63}` _— so varying_`seed_a` _(User dependent per the standard) walks the 2\*\*length-1 XOR members of the Gold-code family while Register B stays fixed._ |
|  void | [**dp\_gold\_destroy**](#function-dp_gold_destroy) ([**dp\_gold\_state\_t**](structdp__gold__state__t.md) \* state) <br>_Destroy a gold instance and release all memory. Idempotent when_ `state` _is NULL; safe to call at any point in the lifecycle. After return the pointer is dangling — do not dereference it._ |
|  size\_t | [**dp\_gold\_generate**](#function-dp_gold_generate) ([**dp\_gold\_state\_t**](structdp__gold__state__t.md) \* state, size\_t n, uint8\_t \* out, size\_t max\_out) <br>_Generate_ `n` _chips into_`out` _and advance both LFSRs by_`n` _positions. Each element of_`out` _is 0 or 1. Requesting more than one period is valid — the sequence simply wraps around. The Python binding returns a zero-copy NumPy uint8 view over a pre-allocated buffer; copy the result before calling generate again if you need a snapshot._ |
|  size\_t | [**dp\_gold\_generate\_max\_out**](#function-dp_gold_generate_max_out) ([**dp\_gold\_state\_t**](structdp__gold__state__t.md) \* state) <br>_Output capacity hint for_ [_**dp\_gold\_generate()**_](gold__core_8h.md#function-dp_gold_generate) _: always 0._ |
|  void | [**dp\_gold\_get\_state**](#function-dp_gold_get_state) (const [**dp\_gold\_state\_t**](structdp__gold__state__t.md) \* state, void \* blob) <br>_Serialize both LFSR registers into_ `blob` _._ |
|  void | [**dp\_gold\_reset**](#function-dp_gold_reset) ([**dp\_gold\_state\_t**](structdp__gold__state__t.md) \* state) <br>_Reset Gold to its post-create state. Reloads both LFSR registers from their original seeds so the sequence restarts from chip 0. Useful for reproducible captures without re-allocating._  |
|  int | [**dp\_gold\_set\_state**](#function-dp_gold_set_state) ([**dp\_gold\_state\_t**](structdp__gold__state__t.md) \* state, const void \* blob) <br>_Restore both registers; DP\_OK, or DP\_ERR\_INVALID if rejected._  |
|  size\_t | [**dp\_gold\_state\_bytes**](#function-dp_gold_state_bytes) (const [**dp\_gold\_state\_t**](structdp__gold__state__t.md) \* state) <br>_Serialized-state byte size._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) uint8\_t | [**dp\_gold\_step**](#function-dp_gold_step) ([**dp\_gold\_state\_t**](structdp__gold__state__t.md) \* state) <br>_Advance both LFSRs one chip and return the XOR-combined output chip (0 or 1). Each register outputs its current stage-_ `length` _bit (the top bit), computes its own feedback (parity of the tapped stages), and shifts left with the feedback bit entering at stage 1. Inlined so composing objects (e.g. a DSSS spreader) can pull chips in a tight hot loop without call overhead — mirrors_[_**pn\_core.h**_](pn__core_8h.md) _'s_[_**dp\_pn\_step()**_](pn__core_8h.md#function-dp_pn_step) _._ |



























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_GOLD\_STATE\_MAGIC**](gold__core_8h.md#define-dp_gold_state_magic)  `[**DP\_FOURCC**](dp__state_8h.md#define-dp_fourcc)('G', 'O', 'L', 'D')`<br>_State-blob magic tag for a Gold generator ("GOLD")._  |
| define  | [**DP\_GOLD\_STATE\_VERSION**](gold__core_8h.md#define-dp_gold_state_version)  `1u`<br>_State-blob layout version for a Gold generator._  |

## Detailed Description


CCSDS Command Link Gold Code Generator (CCSDS 415.0-G-1, section 5.2.2.4, Figure 5-1): two same-clocked Fibonacci LFSRs ("Register A" and "Register B"), each with its own fixed feedback-tap polynomial, XOR- combined chip-by-chip into a single 1023-chip (length=10) Gold code. The two m-sequences form a genuine "preferred pair" — their XOR family has a strict three-valued periodic autocorrelation/cross-correlation set {-1, -65, 63} (verified: see native/tests/gold/test\_gold\_core.c). Register A's initial condition is "User dependent" per the standard — varying it walks the 2^length-1 XOR members of the family (1023 at length=10; the seed must be nonzero). The family itself has 2^length+1 members: those plus the two constituent m-sequences, which this generator does not emit because it always XORs both registers. Register B's taps and initial condition are both fixed by the standard.


Lifecycle: create -&gt; generate/reset (repeatable) -&gt; destroy


Example: 
```C++
dp_gold_state_t *obj = dp_gold_create(934, 350, 567, 73, 10);
uint8_t chips[16];
dp_gold_generate (obj, 16, chips, 16);
dp_gold_destroy(obj);
```
 


    
## Public Functions Documentation




### function dp\_gold\_create 

_Allocate and initialise a CCSDS-style Gold code generator. Two independent Fibonacci LFSRs of the same_ `length` _free-run in lock-step; each output chip is the XOR of both registers' current top-bit (stage_`length` _, i.e. bit_`length-1` _). Both registers shift left one bit per chip: the new bit (parity of the tapped stages, read__before_ _the shift) enters at stage 1 (bit 0), and the old stage-_`length` _bit is discarded after being XORed into the output. The sequence period is_`2^length - 1` _for primitive_`taps_a` _/_`taps_b` _. With the CCSDS default polynomials the two m-sequences form a genuine "preferred pair" — their XOR family has a strict three-valued periodic autocorrelation/cross-correlation set_`{-1, -65, 63}` _— so varying_`seed_a` _(User dependent per the standard) walks the 2\*\*length-1 XOR members of the Gold-code family while Register B stays fixed._
```C++
dp_gold_state_t * dp_gold_create (
    uint64_t taps_a,
    uint64_t seed_a,
    uint64_t taps_b,
    uint64_t seed_b,
    uint32_t length
) 
```





**Parameters:**


* `taps_a` Register A feedback-tap mask; bit k set means stage k+1 is XORed into the feedback. Default 934 (stages 2,3,6,8,9,10 — the CCSDS-fixed Register A polynomial x^10+x^9+x^8+x^6+x^3+x^2+1). 
* `seed_a` Register A initial value; must be non-zero within the register (`seed_a & dp_pn_register_mask (length)`: a multiple of 2^length is refused like 0). Per CCSDS this is "User dependent" — each of the 2^length-1 nonzero values selects a different member of the family (1023 distinct codes at length=10, verified in test\_gold\_core.c). Default 350 is the worked example from CCSDS 415.0-G-1 Figure 5-2 (PN Code Library Table 1, Code Number 365). 
* `taps_b` Register B feedback-tap mask, same bit convention as `taps_a`. Default 567 (stages 1,2,3,5,6,10 — the CCSDS-fixed Register B polynomial). 
* `seed_b` Register B initial value; must be non-zero within the register, as `seed_a`. Default 73 (stages 1,4,7 — CCSDS's fixed Register B initial value 1001001000, unique per the standard, not user-selectable). 
* `length` Register width in bits, 1..64. CCSDS command link uses 10 (period 1023). Default 10. 



**Returns:**

Heap-allocated state, or NULL on allocation failure or invalid arguments (zero seed, zero/out-of-range length). 




**Note:**

Caller must call [**dp\_gold\_destroy()**](gold__core_8h.md#function-dp_gold_destroy) when done. 
```C++
>>> from doppler.wfm import Gold
>>> import numpy as np
>>> g = Gold()
>>> chips = g.generate(1023)
>>> chips.dtype
dtype('uint8')
>>> chips[:15].tolist()   # CCSDS Code #365 worked example
[0, 1, 0, 0, 0, 1, 0, 1, 1, 1, 0, 1, 1, 1, 1]
>>> int(chips.sum()), int((1 - chips).sum())   # 512 ones, 511 zeros
(512, 511)
```
 





        

<hr>



### function dp\_gold\_destroy 

_Destroy a gold instance and release all memory. Idempotent when_ `state` _is NULL; safe to call at any point in the lifecycle. After return the pointer is dangling — do not dereference it._
```C++
void dp_gold_destroy (
    dp_gold_state_t * state
) 
```





**Parameters:**


* `state` Pointer to heap-allocated state; may be NULL (no-op). 
```C++
>>> from doppler.wfm import Gold
>>> g = Gold()
>>> g.destroy()   # explicit teardown; no exception
```
 




        

<hr>



### function dp\_gold\_generate 

_Generate_ `n` _chips into_`out` _and advance both LFSRs by_`n` _positions. Each element of_`out` _is 0 or 1. Requesting more than one period is valid — the sequence simply wraps around. The Python binding returns a zero-copy NumPy uint8 view over a pre-allocated buffer; copy the result before calling generate again if you need a snapshot._
```C++
size_t dp_gold_generate (
    dp_gold_state_t * state,
    size_t n,
    uint8_t * out,
    size_t max_out
) 
```





**Parameters:**


* `state` Initialised Gold state returned by `dp_gold_create`. 
* `n` Number of chips to produce. 
* `out` Output buffer of at least `n` uint8 elements; each element receives 0 or 1. 
* `max_out` Capacity of `out` in elements. Emission stops there, so the return value is the number actually written. 



**Returns:**

min(n, max\_out) chips. 
```C++
>>> from doppler.wfm import Gold
>>> import numpy as np
>>> g = Gold()
>>> chips = g.generate(1023)
>>> len(chips)
1023
```
 





        

<hr>



### function dp\_gold\_generate\_max\_out 

_Output capacity hint for_ [_**dp\_gold\_generate()**_](gold__core_8h.md#function-dp_gold_generate) _: always 0._
```C++
size_t dp_gold_generate_max_out (
    dp_gold_state_t * state
) 
```



The chip count is the caller-requested `n` of [**dp\_gold\_generate()**](gold__core_8h.md#function-dp_gold_generate), so there is no fixed per-call maximum; size the output buffer to `n`.




**Parameters:**


* `state` Gold state (unused). 



**Returns:**

0, meaning "no fixed bound; the output length is n". 





        

<hr>



### function dp\_gold\_get\_state 

_Serialize both LFSR registers into_ `blob` _._
```C++
void dp_gold_get_state (
    const dp_gold_state_t * state,
    void * blob
) 
```





**Parameters:**


* `state` Must be non-NULL. 
* `blob` Destination buffer of at least [**dp\_gold\_state\_bytes()**](gold__core_8h.md#function-dp_gold_state_bytes) bytes. 




        

<hr>



### function dp\_gold\_reset 

_Reset Gold to its post-create state. Reloads both LFSR registers from their original seeds so the sequence restarts from chip 0. Useful for reproducible captures without re-allocating._ 
```C++
void dp_gold_reset (
    dp_gold_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 
```C++
>>> from doppler.wfm import Gold
>>> import numpy as np
>>> g = Gold()
>>> a = g.generate(8).copy()
>>> g.reset()
>>> np.array_equal(a, g.generate(8))
True
```
 




        

<hr>



### function dp\_gold\_set\_state 

_Restore both registers; DP\_OK, or DP\_ERR\_INVALID if rejected._ 
```C++
int dp_gold_set_state (
    dp_gold_state_t * state,
    const void * blob
) 
```



Only the two running registers are restored; taps, seeds and length come from the target's own [**dp\_gold\_create()**](gold__core_8h.md#function-dp_gold_create) arguments, so create the target with the same configuration. Each register must be what a live one can hold: no bit above the length, and zero only where its taps and seed can reach zero (doppler#2641). A zero register is a fixed point that leaves the other register's m-sequence alone (doppler#1640). Taps that include the top stage (bit length-1, as every primitive tap set does) step by a bijection that fixes zero, so such a register is zero exactly when its seed is: never, from the non-zero seed create() requires, and always from the zero seed a view's constructor may load (`Gold3gpp` at `c_init = 0`, in [**doppler/cellular/cellular\_core.h**](cellular__core_8h.md)). Taps without the top stage can shift a register down to zero, and the Gold's own blob then restores it.




**Parameters:**


* `state` Must be non-NULL. 
* `blob` Blob written by [**dp\_gold\_get\_state()**](gold__core_8h.md#function-dp_gold_get_state). 



**Returns:**

DP\_OK on success, or DP\_ERR\_INVALID when the envelope (magic, version, endianness, size) does not match, a register is wider than the length, or a register is zero, or non-zero, where its taps and seed cannot make it so; the state is then left untouched. 





        

<hr>



### function dp\_gold\_state\_bytes 

_Serialized-state byte size._ 
```C++
size_t dp_gold_state_bytes (
    const dp_gold_state_t * state
) 
```





**Parameters:**


* `state` Gold state (unused: the size is the same for every instance). 



**Returns:**

Envelope header plus two uint64 registers, in bytes. 





        

<hr>



### function dp\_gold\_step 

_Advance both LFSRs one chip and return the XOR-combined output chip (0 or 1). Each register outputs its current stage-_ `length` _bit (the top bit), computes its own feedback (parity of the tapped stages), and shifts left with the feedback bit entering at stage 1. Inlined so composing objects (e.g. a DSSS spreader) can pull chips in a tight hot loop without call overhead — mirrors_[_**pn\_core.h**_](pn__core_8h.md) _'s_[_**dp\_pn\_step()**_](pn__core_8h.md#function-dp_pn_step) _._
```C++
JM_FORCEINLINE uint8_t dp_gold_step (
    dp_gold_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

Output chip: 0 or 1. 





        

<hr>
## Macro Definition Documentation





### define DP\_GOLD\_STATE\_MAGIC 

_State-blob magic tag for a Gold generator ("GOLD")._ 
```C++
#define DP_GOLD_STATE_MAGIC `DP_FOURCC ('G', 'O', 'L', 'D')`
```




<hr>



### define DP\_GOLD\_STATE\_VERSION 

_State-blob layout version for a Gold generator._ 
```C++
#define DP_GOLD_STATE_VERSION `1u`
```




<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/gold/gold_core.h`

