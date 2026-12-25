

# File nco\_core.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**nco**](dir_64d3c3497a73d925321234bd516bd8bf.md) **>** [**nco\_core.h**](nco__core_8h.md)

[Go to the source code of this file](nco__core_8h_source.md)

_Phase-accumulator NCO, and the one float-&gt;integer boundary everything that steers one has to pass through._ [More...](#detailed-description)

* `#include "doppler/clib_common.h"`
* `#include "doppler/dp_state.h"`
* `#include "doppler/jm_perf.h"`
* `#include <math.h>`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_nco\_state\_t**](structdp__nco__state__t.md) <br>_NCO state._  |






















## Public Functions

| Type | Name |
| ---: | :--- |
|  [**dp\_nco\_state\_t**](structdp__nco__state__t.md) \* | [**dp\_nco\_create**](#function-dp_nco_create) (double norm\_freq, uint32\_t nmax) <br>_Create an NCO instance. Allocates and initialises the phase accumulator to zero, converts norm\_freq to the integer phase\_inc = floor(frac(norm\_freq) × 2^32), and stores nmax for scaled output. The NCO is immediately ready to call dp\_nco\_steps\_u32 / dp\_nco\_steps\_u32\_scaled / dp\_nco\_steps\_u32\_ovf._  |
|  void | [**dp\_nco\_destroy**](#function-dp_nco_destroy) ([**dp\_nco\_state\_t**](structdp__nco__state__t.md) \* state) <br>_Free an NCO instance._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) uint32\_t | [**dp\_nco\_dwell\_center**](#function-dp_nco_dwell_center) (const [**dp\_nco\_state\_t**](structdp__nco__state__t.md) \* state) <br>_A sample's dwell-CENTER phase word: the phase half an increment on._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) float | [**dp\_nco\_frac\_to\_weight**](#function-dp_nco_frac_to_weight) (uint32\_t frac) <br>[_**dp\_nco\_word\_to\_grid()**_](nco__core_8h.md#function-dp_nco_word_to_grid) _'s fraction as a float interpolation weight, TRUNCATED._ |
|  double | [**dp\_nco\_get\_norm\_freq**](#function-dp_nco_get_norm_freq) (const [**dp\_nco\_state\_t**](structdp__nco__state__t.md) \* state) <br>_Normalised frequency (read/write). Setting norm\_freq recomputes phase\_inc = floor(frac(v) × 2^32) and takes effect on the next nco\_steps\_\* call; phase is NOT reset._  |
|  uint32\_t | [**dp\_nco\_get\_phase**](#function-dp_nco_get_phase) (const [**dp\_nco\_state\_t**](structdp__nco__state__t.md) \* state) <br>_Current phase accumulator value (read/write). Reading returns the current integer phase in_ `[0, 2^32)` _. Writing overrides the accumulator directly, allowing arbitrary phase offsets without re-creating the NCO._ |
|  uint32\_t | [**dp\_nco\_get\_phase\_inc**](#function-dp_nco_get_phase_inc) (const [**dp\_nco\_state\_t**](structdp__nco__state__t.md) \* state) <br>_Per-sample phase increment (read-only). Derived from norm\_freq as floor(frac(norm\_freq) × 2^32). Updated automatically whenever norm\_freq is written. A freq of 0.25 gives phase\_inc = 1073741824 (0x40000000)._  |
|  void | [**dp\_nco\_get\_state**](#function-dp_nco_get_state) (const [**dp\_nco\_state\_t**](structdp__nco__state__t.md) \* state, void \* blob) <br>_Serialize the phase accumulator into_ `blob` _._ |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) uint32\_t | [**dp\_nco\_norm\_fold\_**](#function-dp_nco_norm_fold_) (double norm) <br>_Fold a normalised quantity into_ `[0, 1)` _and scale it to a 32-bit phase word_ _the ONE shared body behind both faces._ |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) uint32\_t | [**dp\_nco\_norm\_freq\_to\_inc**](#function-dp_nco_norm_freq_to_inc) (double norm\_freq) <br>_Normalised FREQUENCY -&gt; per-sample phase increment._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) uint32\_t | [**dp\_nco\_norm\_phase\_to\_word**](#function-dp_nco_norm_phase_to_word) (double norm\_phase) <br>_Normalised PHASE -&gt; absolute phase word._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) uint32\_t | [**dp\_nco\_phase\_units**](#function-dp_nco_phase_units) (double units) <br>_Double -&gt; phase word: the ONLY float-to-integer conversion in the phase-accumulator family._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) uint32\_t | [**dp\_nco\_phase\_units\_mod**](#function-dp_nco_phase_units_mod) (double units) <br>_Total, MODULAR double -&gt; phase word: one whole period is 0._  |
|  void | [**dp\_nco\_reset**](#function-dp_nco_reset) ([**dp\_nco\_state\_t**](structdp__nco__state__t.md) \* state) <br>_Zero the phase accumulator. Sets phase to 0 so the next dp\_nco\_steps\_u32 call starts from the beginning of the cycle. norm\_freq, phase\_inc, and nmax are unchanged; the NCO is ready to generate samples again immediately._  |
|  void | [**dp\_nco\_set\_norm\_freq**](#function-dp_nco_set_norm_freq) ([**dp\_nco\_state\_t**](structdp__nco__state__t.md) \* state, double norm\_freq) <br>_Set the normalized frequency; recompute phase\_inc._  |
|  void | [**dp\_nco\_set\_phase**](#function-dp_nco_set_phase) ([**dp\_nco\_state\_t**](structdp__nco__state__t.md) \* state, uint32\_t phase) <br>_Overwrite the phase accumulator._  |
|  int | [**dp\_nco\_set\_state**](#function-dp_nco_set_state) ([**dp\_nco\_state\_t**](structdp__nco__state__t.md) \* state, const void \* blob) <br>_Restore the phase accumulator from a_ [_**dp\_nco\_get\_state()**_](nco__core_8h.md#function-dp_nco_get_state) _blob._ |
|  size\_t | [**dp\_nco\_state\_bytes**](#function-dp_nco_state_bytes) (const [**dp\_nco\_state\_t**](structdp__nco__state__t.md) \* state) <br>_Serialized-state byte size._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) double | [**dp\_nco\_steer\_scale**](#function-dp_nco_steer_scale) (double control, double lo, double hi) <br>_Bound a steered rate to a band about nominal._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) [**JM\_HOT**](jm__perf_8h.md#define-jm_hot) uint32\_t | [**dp\_nco\_step\_u32**](#function-dp_nco_step_u32) ([**dp\_nco\_state\_t**](structdp__nco__state__t.md) \* state) <br>_Emit the current raw phase, then advance the accumulator._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) [**JM\_HOT**](jm__perf_8h.md#define-jm_hot) uint32\_t | [**dp\_nco\_step\_u32\_ctrl**](#function-dp_nco_step_u32_ctrl) ([**dp\_nco\_state\_t**](structdp__nco__state__t.md) \* state, double ctrl) <br>_Emit the current raw phase, then advance by phase\_inc + ctrl. Single-sample form of_ [_**dp\_nco\_steps\_u32\_ctrl()**_](nco__core_8h.md#function-dp_nco_steps_u32_ctrl) __ _the control port for a tracking loop, see that function's doc comment. phase\_inc/norm\_freq are never modified; only the running phase advances._ |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) [**JM\_HOT**](jm__perf_8h.md#define-jm_hot) uint32\_t | [**dp\_nco\_step\_u32\_ovf**](#function-dp_nco_step_u32_ovf) ([**dp\_nco\_state\_t**](structdp__nco__state__t.md) \* state, uint8\_t \* carry) <br>_Emit the current raw phase and this step's carry, then advance. Single-sample form of_ [_**dp\_nco\_steps\_u32\_ovf()**_](nco__core_8h.md#function-dp_nco_steps_u32_ovf) _._ |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) [**JM\_HOT**](jm__perf_8h.md#define-jm_hot) uint32\_t | [**dp\_nco\_step\_u32\_ovf\_ctrl**](#function-dp_nco_step_u32_ovf_ctrl) ([**dp\_nco\_state\_t**](structdp__nco__state__t.md) \* state, double ctrl, uint8\_t \* carry) <br>_Emit the current raw phase and this step's cycle-boundary event, then advance by phase\_inc + ctrl._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) [**JM\_HOT**](jm__perf_8h.md#define-jm_hot) uint32\_t | [**dp\_nco\_step\_u32\_scaled**](#function-dp_nco_step_u32_scaled) ([**dp\_nco\_state\_t**](structdp__nco__state__t.md) \* state) <br>_Emit the current phase scaled to_ `[0, nmax)` _, then advance. Single-sample form of_[_**dp\_nco\_steps\_u32\_scaled()**_](nco__core_8h.md#function-dp_nco_steps_u32_scaled) __ _see that function's doc comment for the scaling identity and the nmax==0 special case._ |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) [**JM\_HOT**](jm__perf_8h.md#define-jm_hot) uint32\_t | [**dp\_nco\_step\_u32\_scaled\_ctrl**](#function-dp_nco_step_u32_scaled_ctrl) ([**dp\_nco\_state\_t**](structdp__nco__state__t.md) \* state, double ctrl) <br>_Emit the current phase scaled to_ `[0, nmax)` _, then advance by phase\_inc + ctrl. Single-sample form of_[_**dp\_nco\_steps\_u32\_scaled\_ctrl()**_](nco__core_8h.md#function-dp_nco_steps_u32_scaled_ctrl) _._ |
|  size\_t | [**dp\_nco\_steps\_u32**](#function-dp_nco_steps_u32) ([**dp\_nco\_state\_t**](structdp__nco__state__t.md) \* state, size\_t n, uint32\_t \* out, size\_t max\_out) <br>_Advance n samples; write raw uint32 accumulator values. Each element is the phase value BEFORE the increment fires, so_ `out[0]` _is the phase at the moment of the call. The accumulator wraps silently at 2^32, giving the full-resolution integer ramp that the scaled and carry variants derive from._ |
|  size\_t | [**dp\_nco\_steps\_u32\_ctrl**](#function-dp_nco_steps_u32_ctrl) ([**dp\_nco\_state\_t**](structdp__nco__state__t.md) \* state, const double \* ctrl, size\_t ctrl\_len, uint32\_t \* out, size\_t max\_out) <br>_Advance ctrl\_len samples; raw phase, with a per-sample control offset added on top of the fixed phase\_inc (not persisted)._  |
|  size\_t | [**dp\_nco\_steps\_u32\_ctrl\_max\_out**](#function-dp_nco_steps_u32_ctrl_max_out) ([**dp\_nco\_state\_t**](structdp__nco__state__t.md) \* state) <br>_Pre-allocation hint for_ [_**dp\_nco\_steps\_u32\_ctrl()**_](nco__core_8h.md#function-dp_nco_steps_u32_ctrl) _._ |
|  size\_t | [**dp\_nco\_steps\_u32\_max\_out**](#function-dp_nco_steps_u32_max_out) ([**dp\_nco\_state\_t**](structdp__nco__state__t.md) \* state) <br>_Pre-allocation hint: the buffer size the binding starts with._  |
|  size\_t | [**dp\_nco\_steps\_u32\_ovf**](#function-dp_nco_steps_u32_ovf) ([**dp\_nco\_state\_t**](structdp__nco__state__t.md) \* state, size\_t n, uint32\_t \* out, uint8\_t \* out1, size\_t max\_out) <br>_Advance n samples; write raw phase values and per-sample carry. Identical to dp\_nco\_steps\_u32 for the phase array, but simultaneously fills a parallel uint8 carry buffer:_ `out1[i]` _is 1 if the add that produced_`out[i]` _'s post-increment phase wrapped past 2^32, else 0. The carry marks the exact boundary of one input period and is the primitive for polyphase sample-clock and rational resampling engines._ |
|  size\_t | [**dp\_nco\_steps\_u32\_ovf\_ctrl**](#function-dp_nco_steps_u32_ovf_ctrl) ([**dp\_nco\_state\_t**](structdp__nco__state__t.md) \* state, const double \* ctrl, size\_t ctrl\_len, uint32\_t \* out, uint8\_t \* out1, size\_t max\_out) <br>_Advance ctrl\_len samples; raw phase + per-sample carry, with a per-sample control offset added on top of phase\_inc._  |
|  size\_t | [**dp\_nco\_steps\_u32\_ovf\_ctrl\_max\_out**](#function-dp_nco_steps_u32_ovf_ctrl_max_out) ([**dp\_nco\_state\_t**](structdp__nco__state__t.md) \* state) <br>_Pre-allocation hint for_ [_**dp\_nco\_steps\_u32\_ovf\_ctrl()**_](nco__core_8h.md#function-dp_nco_steps_u32_ovf_ctrl) _._ |
|  size\_t | [**dp\_nco\_steps\_u32\_ovf\_max\_out**](#function-dp_nco_steps_u32_ovf_max_out) ([**dp\_nco\_state\_t**](structdp__nco__state__t.md) \* state) <br>_Pre-allocation hint for_ [_**dp\_nco\_steps\_u32\_ovf()**_](nco__core_8h.md#function-dp_nco_steps_u32_ovf) _._ |
|  size\_t | [**dp\_nco\_steps\_u32\_scaled**](#function-dp_nco_steps_u32_scaled) ([**dp\_nco\_state\_t**](structdp__nco__state__t.md) \* state, size\_t n, uint32\_t \* out, size\_t max\_out) <br>_Advance n samples; values scaled to_ `[0, nmax)` _. Uses the branchless fixed-point identity_`out[i]` _= (uint64\_t)phase \* nmax &gt;&gt; 32 to map the full accumulator range uniformly onto [0, nmax) without a modulo operation. When nmax == 0 falls back to the raw accumulator (identical to dp\_nco\_steps\_u32). Useful for polyphase filter bank indexing and direct LUT addressing._ |
|  size\_t | [**dp\_nco\_steps\_u32\_scaled\_ctrl**](#function-dp_nco_steps_u32_scaled_ctrl) ([**dp\_nco\_state\_t**](structdp__nco__state__t.md) \* state, const double \* ctrl, size\_t ctrl\_len, uint32\_t \* out, size\_t max\_out) <br>_Advance ctrl\_len samples; values scaled to_ `[0, nmax)` _, with a per-sample control offset added on top of phase\_inc._ |
|  size\_t | [**dp\_nco\_steps\_u32\_scaled\_ctrl\_max\_out**](#function-dp_nco_steps_u32_scaled_ctrl_max_out) ([**dp\_nco\_state\_t**](structdp__nco__state__t.md) \* state) <br>_Pre-allocation hint for_ [_**dp\_nco\_steps\_u32\_scaled\_ctrl()**_](nco__core_8h.md#function-dp_nco_steps_u32_scaled_ctrl) _._ |
|  size\_t | [**dp\_nco\_steps\_u32\_scaled\_max\_out**](#function-dp_nco_steps_u32_scaled_max_out) ([**dp\_nco\_state\_t**](structdp__nco__state__t.md) \* state) <br>_Pre-allocation hint for_ [_**dp\_nco\_steps\_u32\_scaled()**_](nco__core_8h.md#function-dp_nco_steps_u32_scaled) _._ |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) uint32\_t | [**dp\_nco\_word\_to\_grid**](#function-dp_nco_word_to_grid) (uint32\_t word, uint32\_t n, uint32\_t \* frac) <br>_Where a phase word lands on an n-point grid over one period: the point at or before it, and the fraction to the next._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) double | [**dp\_nco\_word\_to\_norm**](#function-dp_nco_word_to_norm) (uint32\_t word) <br>_The INVERSE: a phase word back to normalised cycles in [0, 1)._  |


## Public Static Functions

| Type | Name |
| ---: | :--- |
|  uint8\_t | [**dp\_nco\_add\_ovf\_**](#function-dp_nco_add_ovf_) (uint32\_t a, uint32\_t b, uint32\_t \* res) <br>_Wrapping add with carry detection._  |

























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_NCO\_ADD\_OVF**](nco__core_8h.md#define-dp_nco_add_ovf) (a, b, res) `dp\_nco\_add\_ovf\_ ((a), (b), (res))`<br>`*res = a + b` _(uint32, wrapping); 1 if it carried out, else 0._ |
| define  | [**DP\_NCO\_STATE\_MAGIC**](nco__core_8h.md#define-dp_nco_state_magic)  `[**DP\_FOURCC**](dp__state_8h.md#define-dp_fourcc) ('N', 'C', 'O', '\_')`<br>_Magic tag ('NCO\_') in the NCO state-blob envelope header._  |
| define  | [**DP\_NCO\_STATE\_VERSION**](nco__core_8h.md#define-dp_nco_state_version)  `1u`<br>_NCO state-blob layout version; a mismatch is rejected._  |

## Detailed Description


Two layers, and the order matters: the second is exact integer arithmetic that C99 defines outright, so all the care lives in the first.


### 1. The float boundary — the ONLY double-&gt;integer conversion



dp\_nco\_phase\_units double -&gt; uint32 phase word, total and saturating dp\_nco\_norm\_fold\_ fold a normalised quantity into [0, 1), then convert dp\_nco\_steer\_scale bound `1 + control` to a band, BEFORE converting


The fold is unit-free, so it serves two dimensions, and each call site says which through the face it calls rather than leaving it to be inferred from what the result is assigned to:


dp\_nco\_norm\_freq\_to\_inc cycles per sample -&gt; a phase INCREMENT dp\_nco\_norm\_phase\_to\_word cycles, absolute -&gt; a phase WORD


"norm" is normalised to whatever the context's full scale is  the sample rate for a frequency, one period for a phase.


C99 guarantees the integer half: unsigned arithmetic is reduced modulo 2^32 for every unsigned type (6.2.5p9) and uint32\_t is exactly 32 bits with no padding (7.20.1.1), so wrapping, carry and borrow need no reasoning at all. Undefined behaviour can enter at exactly one place  a double whose truncated value the integer type cannot represent (6.3.1.4)  which makes confining that cast a STRUCTURAL rule, not a stylistic one. A second conversion site anywhere forfeits the guarantee no matter how careful this one is, so every double-valued phase quantity does its arithmetic in double and then passes through here.


[**dp\_nco\_steer\_scale()**](nco__core_8h.md#function-dp_nco_steer_scale) is the companion, and the reason the conversion should almost never be the one making a decision: a conversion can only saturate or floor a request that is already insane, and both are symptoms. Bounding the request is the fix.


Fold, then convert, is exact in VALUE but destroys the SIGN  -0.25 and +0.75 are the same phase word. Anything that needs direction (carry vs borrow) must therefore form the signed quantity BEFORE folding.



### 2. dp\_nco\_state\_t — the 32-bit phase accumulator



A phase register advancing by phase\_inc every sample, wrapping naturally at 2^32. Three output mappings, each with a matching per-sample control-port variant (`_ctrl`) and a single-sample primitive (dp\_nco\_step\_u32\*):


dp\_nco\_steps\_u32 raw accumulator value [0, 2^32) dp\_nco\_steps\_u32\_scaled (uint64)phase \* nmax &gt;&gt; 32 -&gt; [0, nmax) dp\_nco\_steps\_u32\_ovf raw phase + a per-sample cycle-boundary flag


The `_ovf` flag is signed by the composite rate, not by the raw carry: a forward crossing is a carry (one EXTRA output due), a backward one a borrow. It serves both roles this accumulator is asked to play  a phase to synthesise from (LUT index, carrier angle) and a timing strobe (a resampler asking "does this input complete an output period").


nmax = 0 in the scaled form is identical to the raw form. reset() zeroes phase only; norm\_freq and nmax are unchanged. Serializable via the standard bytes interface ([**dp\_state.h**](dp__state_8h.md)).



### 3. Reading a phase word on a grid — integer, no division



dp\_nco\_dwell\_center a sample's dwell-CENTER word: phase + phase\_inc/2 dp\_nco\_word\_to\_grid word -&gt; its point on an n-point grid over one period, and the 32-bit fraction to the next point dp\_nco\_frac\_to\_weight that fraction -&gt; a float weight, truncated


A table read at an NCO's phase  a code replica, a sine LUT, a polyphase bank  is a word on a grid of n points per period. The grid is the caller's: it picks `n`, and moves the grid's origin or a tap by ADDING a constant word (dp\_nco\_norm\_phase\_to\_word of the offset as a fraction of the period, computed once, off the per-sample path). The period's wrap is the word's own overflow, so no tap is folded, and one 32x32-&gt;64 multiply gives the point and the weight. The scaled step (dp\_nco\_step\_u32\_scaled) is this read with the fraction dropped.


Lifecycle: dp\_nco\_create -&gt; (steps / reset)\* -&gt; dp\_nco\_destroy. Owners that want it by value (symsync, dll, resamp) embed the struct and set phase/phase\_inc/norm\_freq directly.



```C++
dp_nco_state_t *nco = dp_nco_create(0.25, 0);
uint32_t out[4];
dp_nco_steps_u32 (nco, 4, out, 4);
// out[0]=0x00000000, out[1]=0x40000000,
// out[2]=0x80000000, out[3]=0xC0000000
dp_nco_destroy(nco);
```
 



    
## Public Functions Documentation




### function dp\_nco\_create 

_Create an NCO instance. Allocates and initialises the phase accumulator to zero, converts norm\_freq to the integer phase\_inc = floor(frac(norm\_freq) × 2^32), and stores nmax for scaled output. The NCO is immediately ready to call dp\_nco\_steps\_u32 / dp\_nco\_steps\_u32\_scaled / dp\_nco\_steps\_u32\_ovf._ 
```C++
dp_nco_state_t * dp_nco_create (
    double norm_freq,
    uint32_t nmax
) 
```





**Parameters:**


* `norm_freq` Normalised frequency in cycles per sample. Any real value; only the fractional part matters. Negative values fold correctly (−0.25 → 3×2^30). 
* `nmax` Wrap target for dp\_nco\_steps\_u32\_scaled. Pass 0 to return the raw 32-bit accumulator. 



**Returns:**

Heap-allocated state, or NULL on allocation failure. Free with [**dp\_nco\_destroy()**](nco__core_8h.md#function-dp_nco_destroy). 
```C++
>>> from doppler.source import NCO
>>> nco = NCO(norm_freq=0.25, nmax=0)
>>> nco.phase_inc
1073741824
```
 





        

<hr>



### function dp\_nco\_destroy 

_Free an NCO instance._ 
```C++
void dp_nco_destroy (
    dp_nco_state_t * state
) 
```





**Parameters:**


* `state` State from [**dp\_nco\_create()**](nco__core_8h.md#function-dp_nco_create); NULL is a no-op. 




        

<hr>



### function dp\_nco\_dwell\_center 

_A sample's dwell-CENTER phase word: the phase half an increment on._ 
```C++
JM_FORCEINLINE uint32_t dp_nco_dwell_center (
    const dp_nco_state_t * state
) 
```



A received sample is a zero-order hold over its dwell interval `[phase, phase + phase_inc)`. A table read at the dwell's START treats every sample as landing at the first instant of its hold, which biases a correlation by half a sample's worth of phase: measured on the Dll's code taps, an S-curve offset from zero by exactly 0.5/sps chips, gone when the taps read at the dwell's midpoint instead (an autocorrelation must satisfy R(tau) = R(-tau)). Read before the step advances the phase.




**Parameters:**


* `state` NCO state. Must be non-NULL. 



**Returns:**

`phase + phase_inc / 2`, wrapping as a phase word. 





        

<hr>



### function dp\_nco\_frac\_to\_weight 

[_**dp\_nco\_word\_to\_grid()**_](nco__core_8h.md#function-dp_nco_word_to_grid) _'s fraction as a float interpolation weight, TRUNCATED._
```C++
JM_FORCEINLINE float dp_nco_frac_to_weight (
    uint32_t frac
) 
```



The fraction's top 24 bits  a float's whole significand  scaled by 2^-24: exact, with no rounding anywhere (a 24-bit integer is representable, the scale is a power of two). The weight is therefore `frac / 2^32` truncated, in `[0, 1 - 2^-24]`: it never reaches 1, so a read never lands on the next point by rounding, the same rule as every other conversion in this header (truncate, never round). A bare `(float)frac` would round to nearest and give 1.0f for the top 128 fractions.




**Parameters:**


* `frac` A fraction of a grid point, times 2^32. 



**Returns:**

The weight toward the next point, in `[0, 1)`. 





        

<hr>



### function dp\_nco\_get\_norm\_freq 

_Normalised frequency (read/write). Setting norm\_freq recomputes phase\_inc = floor(frac(v) × 2^32) and takes effect on the next nco\_steps\_\* call; phase is NOT reset._ 
```C++
double dp_nco_get_norm_freq (
    const dp_nco_state_t * state
) 
```




```C++
>>> from doppler.source import NCO
>>> nco = NCO(0.25, 0)
>>> nco.norm_freq
0.25
>>> nco.norm_freq = 0.5
>>> nco.phase_inc
2147483648
```





**Parameters:**


* `state` NCO state. 



**Returns:**

Frequency in cycles/sample exactly as last set (not folded to [0, 1)); the create() value until first set. 





        

<hr>



### function dp\_nco\_get\_phase 

_Current phase accumulator value (read/write). Reading returns the current integer phase in_ `[0, 2^32)` _. Writing overrides the accumulator directly, allowing arbitrary phase offsets without re-creating the NCO._
```C++
uint32_t dp_nco_get_phase (
    const dp_nco_state_t * state
) 
```




```C++
>>> from doppler.source import NCO
>>> nco = NCO(0.25, 0)
>>> nco.phase
0
>>> nco.phase = 2147483648
>>> nco.phase
2147483648
```





**Parameters:**


* `state` NCO state. 



**Returns:**

Accumulator value in [0, 2^32) (2^32 = one cycle); the phase the next stepper call emits first. 0 after create/reset. 





        

<hr>



### function dp\_nco\_get\_phase\_inc 

_Per-sample phase increment (read-only). Derived from norm\_freq as floor(frac(norm\_freq) × 2^32). Updated automatically whenever norm\_freq is written. A freq of 0.25 gives phase\_inc = 1073741824 (0x40000000)._ 
```C++
uint32_t dp_nco_get_phase_inc (
    const dp_nco_state_t * state
) 
```




```C++
>>> from doppler.source import NCO
>>> nco = NCO(0.25, 0)
>>> nco.phase_inc
1073741824
```





**Parameters:**


* `state` NCO state. 



**Returns:**

Per-sample increment in phase-word units (2^32 = one cycle). 





        

<hr>



### function dp\_nco\_get\_state 

_Serialize the phase accumulator into_ `blob` _._
```C++
void dp_nco_get_state (
    const dp_nco_state_t * state,
    void * blob
) 
```



Writes the envelope header then `phase`. norm\_freq, phase\_inc and nmax are NOT included; the restoring instance keeps its own.




**Parameters:**


* `state` NCO state to snapshot. 
* `blob` Caller buffer of at least [**dp\_nco\_state\_bytes()**](nco__core_8h.md#function-dp_nco_state_bytes) bytes. 




        

<hr>



### function dp\_nco\_norm\_fold\_ 

_Fold a normalised quantity into_ `[0, 1)` _and scale it to a 32-bit phase word_ _the ONE shared body behind both faces._
```C++
JM_FORCEINLINE uint32_t dp_nco_norm_fold_ (
    double norm
) 
```



Call [**dp\_nco\_norm\_freq\_to\_inc**](nco__core_8h.md#function-dp_nco_norm_freq_to_inc) or [**dp\_nco\_norm\_phase\_to\_word**](nco__core_8h.md#function-dp_nco_norm_phase_to_word) instead of this: they are this function, and picking one is how a call site states which dimension it holds. The conversion itself is unit-free  fold modulo one, scale by 2^32  so it cannot tell a frequency (cycles per SAMPLE, landing on `phase_inc`) from a phase (cycles, absolute, landing on `phase`), and both are live: three sites in the library convert an absolute angle, two of them the proportional path of a carrier loop turning `kp*e` radians into a phase-word nudge.


Floor-normalises `norm` into `[0, 1)` before scaling and TRUNCATES toward zero (the bare C99 float-&gt;unsigned cast, 6.3.1.4) to an integer phase step  deliberately NOT `llround`. Every caller that needs this conversion (`dp_nco_create`/`dp_nco_set_norm_freq`, `LO`'s own phase accumulator, `Dll`'s code-phase NCO steering) MUST go through one of the two faces rather than growing its own private copy  duplicated copies of this exact formula have already drifted once (one truncated while a sibling copy rounded) before being consolidated here on the truncating convention.


A 32-bit phase word can only ever represent frequency in fs/2^32 steps (a one-time, unavoidable quantization  no fixed-width accumulator can be exact except at those specific levels). Note the accumulator truncating is inherent, but quantizing phase\_inc ONCE at setup is a separate choice, and it is made for reproducibility rather than accuracy.


**Truncation is the only quantization with no tie to break and nothing to contract.** That, and not a general claim about rounding being sloppy, is why it is the convention here. doppler compiles with `-ffast-math` project-wide (CMakeLists.txt), under which the tie behaviour of any rounding form is at the compiler's discretion. Disassembled at the project's own flags:  The `+ 0.5` form CONTRACTS into a single fused multiply-add on any target with baseline FMA  arm64, and x86-64-v3  while staying a separate multiply-then-add on the x86-64-v2 baseline doppler ships. One rounding versus two, disagreeing at exact ties: a live x86-vs-arm64 divergence at this project's exact target configuration. `llround` is not even a libm call under these flags; the compiler rewrites it into that same shape, differently again at each ISA level. The increment feeds closed tracking loops, so a constant that differs by host is precisely the reproducibility problem. If the half-LSB were ever worth having, it would have to be rounded in INTEGER arithmetic, where no compiler flag can reinterpret it.


A rounding form can also reach exactly 2^32 (verified: `llround` of `nextafter(1,0) * 2^32` is 2^32 on the nose), which as a bare cast is the undefined conversion that once froze this NCO on arm64. That is no longer an argument against rounding  [**dp\_nco\_phase\_units**](nco__core_8h.md#function-dp_nco_phase_units) saturates, so the value cannot reach a cast at all  but it is why the guard has to exist regardless of which convention is chosen.


Historical note, since the prose predates the evidence: this function was born truncating (84c46503) and `llround` was never live in it, so the earlier text here described a recollection rather than a fix this file ever made. The mechanism above is checkable instead.


The residual is a small constant bias a carrier/code loop nulls out anyway (a floor the integrator absorbs), so downstream tracking is unaffected. The realised frequency is at most one step LOW, never high.


\*\*Total, and it answers 0 where [**dp\_nco\_phase\_units**](nco__core_8h.md#function-dp_nco_phase_units) saturates.\*\* That looks like a divergence and is not: the two take different units. `dp_nco_phase_units` is handed a quantity ALREADY in phase-word units, so infinitely many of them saturate, which is the honest answer for a phase word. This function is handed a normalised RATE, and an infinite rate has no fractional part, so no phase word represents it  0, a stopped oscillator, is the honest answer here.


Infinity is not even a special case. `1.0`, `2^32` and `1e300` all give 0 by the same rule, their fractional part being exactly zero, and NaN gives 0 because [**dp\_nco\_phase\_units**](nco__core_8h.md#function-dp_nco_phase_units) rejects it. It is "only the fractional part matters" applied at the top of the range, exactly as a sub-LSB rate is that rule applied at the bottom. Both ends are pinned in `test_nco_core.c` (§C29 and §13), side by side with the saturating case so the pair reads as intended rather than being rediscovered as a defect.




**Parameters:**


* `norm` Any real normalised quantity; only the fractional part matters. Negative values fold correctly (e.g. -0.25 -&gt; 3x2^30). 



**Returns:**

Phase word in `[0, 2^32)`. 





        

<hr>



### function dp\_nco\_norm\_freq\_to\_inc 

_Normalised FREQUENCY -&gt; per-sample phase increment._ 
```C++
JM_FORCEINLINE uint32_t dp_nco_norm_freq_to_inc (
    double norm_freq
) 
```



`norm_freq` is in cycles per SAMPLE, normalised to the sample rate; the result belongs in `phase_inc` (or is added to one, as the `ctrl` ports do). The conversion is [**dp\_nco\_norm\_fold\_**](nco__core_8h.md#function-dp_nco_norm_fold_)  see it for the fold, the truncating convention and why this is the only double-&gt;integer boundary in the family.




**Parameters:**


* `norm_freq` Cycles per sample; any sign, any magnitude (only the fractional part survives the fold). 



**Returns:**

Phase increment in `[0, 2^32)`. 





        

<hr>



### function dp\_nco\_norm\_phase\_to\_word 

_Normalised PHASE -&gt; absolute phase word._ 
```C++
JM_FORCEINLINE uint32_t dp_nco_norm_phase_to_word (
    double norm_phase
) 
```



`norm_phase` is an angle in cycles, normalised to one period  a carrier loop's `kp*e / 2pi` proportional nudge, a code loop's `seed_chip / sf` starting offset. The result is a position on the accumulator, not a rate: it belongs in `phase`, or is added to one. The conversion is [**dp\_nco\_norm\_fold\_**](nco__core_8h.md#function-dp_nco_norm_fold_).


The fold is exact in value but destroys the SIGN (-0.25 and +0.75 are the same word), which is exactly right here  a phase is modular, so a negative angle IS the positive one that lands in the same place, and adding the word to `phase` retreats by wrapping. A caller needing DIRECTION (carry versus borrow) must form the signed quantity before this call; see [**dp\_nco\_step\_u32\_ovf\_ctrl**](nco__core_8h.md#function-dp_nco_step_u32_ovf_ctrl).




**Parameters:**


* `norm_phase` Cycles; any sign, any magnitude. 



**Returns:**

Phase word in `[0, 2^32)`. 





        

<hr>



### function dp\_nco\_phase\_units 

_Double -&gt; phase word: the ONLY float-to-integer conversion in the phase-accumulator family._ 
```C++
JM_FORCEINLINE uint32_t dp_nco_phase_units (
    double units
) 
```



C99 guarantees the integer half of a phase accumulator outright  unsigned arithmetic is reduced modulo 2^N for every unsigned type (6.2.5p9) and `uintN_t` is exactly N bits with no padding (7.20.1.1)  so wrapping, carry and borrow need no reasoning at any width. Undefined behaviour can enter at exactly one place: a `double` whose truncated value the integer type cannot represent (6.3.1.4). That makes confining the conversion a STRUCTURAL rule rather than a stylistic one. A second site anywhere forfeits the guarantee no matter how careful this function is, so every `double`-valued phase quantity  a folded frequency, a reciprocal `2^32 / rate`, a steered `inc * (1 + control)`  does its arithmetic in `double` and then passes through here.


Three real sites proved the point before this existed, each computing its own cast and each undefined at its boundary: `resamp` at `rate == 1.0` and `symsync` at `sps == 1` both produced **0** on x86 (a phase increment that never advances  a dead NCO) where arm64 saturates, and `symsync`'s loop steer did not clamp but WRAPPED, so a control asking to speed up returned roughly a ninth of the correct increment.


`resamp` needs the OTHER answer at that boundary, and it gets it from [**dp\_nco\_phase\_units\_mod**](nco__core_8h.md#function-dp_nco_phase_units_mod) rather than from a private cast. Under the interpolating rule, outputs are emitted every tick and the phase word only decides when to LOAD, so a step of one whole period per tick  rate 1  is an ordinary operating point whose exact encoding is 0, not a limit to be clamped. Saturation here remains right for a phase ACCUMULATOR, which is what this function converts for.


Two behaviours, ONE home. This paragraph used to argue the opposite  that resamp should keep the modular cast "in its own `resamp\_step\_inc`" so it would not be consolidated back  and it was right about the BEHAVIOUR and wrong about the HOME. The faces above already show one fold serving two dimensions; one cast can likewise serve two boundary conventions. The cost of the private home was not hypothetical: a file that already owned "the conversion" locally grew a SECOND one beside it  `dp_resamp_execute_ctrl_push`'s `(uint32_t)(frac * 2^32 + 0.5)`  whose rounding could carry past 2^32 into the undefined cast, stalling the interpolator for any composite rate in (1.0, 1.0 + 1.16e-10]. A Doppler ramp crosses that window at closest approach, and it cost a receiver its lock there.


Behaviour here is total and host-independent: below zero (and NaN, which the negated comparison rejects rather than passing to the cast) gives 0; at or above 2^32 saturates to 2^32-1; in between it TRUNCATES toward zero, so the realised value is at most one step low and never high  the convention [**dp\_nco\_norm\_fold\_**](nco__core_8h.md#function-dp_nco_norm_fold_) documents, now enforced in one place. Saturation is the honest answer at the limit: a phase word cannot express more than one cycle per sample, and clamping says so where a wrap would silently invert the caller's intent.




**Parameters:**


* `units` A phase quantity already scaled to phase-word units (i.e. cycles x 2^32). Any value, including NaN. 



**Returns:**

`units` truncated into `[0, 2^32)`. 





        

<hr>



### function dp\_nco\_phase\_units\_mod 

_Total, MODULAR double -&gt; phase word: one whole period is 0._ 
```C++
JM_FORCEINLINE uint32_t dp_nco_phase_units_mod (
    double units
) 
```



The resampling twin of [**dp\_nco\_phase\_units**](nco__core_8h.md#function-dp_nco_phase_units). Same single float boundary, opposite answer at the top of the range, and the choice belongs to the CALLER's dimension rather than to the value:



* A phase ACCUMULATOR cannot express more than one cycle per sample, so asking for more is out of range and [**dp\_nco\_phase\_units**](nco__core_8h.md#function-dp_nco_phase_units) clamps  saying so, where a wrap would silently invert the intent.
* A resampling STEP of one whole period per tick is not out of range at all: it is rate 1, an ordinary operating point, and its exact encoding is 0. Under the interpolator's rule (emit every tick, load when the accumulator fails to advance) a step of 0 means the accumulator never advances, so `u(k) <= u(k-1)` holds every tick, one input is consumed per output, and one arm serves throughout  which is precisely what rate 1 should do.




Clamping that case instead is wrong but undramatic, and the measured number is worth keeping because a comment once guessed it: 2^32-1 emits 4097 outputs for 4096 inputs (1.000244) where 0 emits exactly
* A slow drift, not a doubling.




Total for every double. NaN and anything &lt;= 0 give 0 (the negated comparison is what rejects NaN, as above). Below 2^32 the bare cast is defined and truncates toward zero. At or above 2^32 the value is reduced modulo one period first  `fmod` is exact, so the reduction introduces no error of its own, and it keeps the face total instead of trading one undefined cast for an assumed range. Callers converting a rate reciprocal reach it well inside 2^32 anyway; the reduction is there so no caller has to prove that before calling.




**Parameters:**


* `units` A step already scaled to phase-word units (cycles x 2^32). Any value, including NaN. 



**Returns:**

`units` reduced modulo 2^32 and truncated toward zero. 





        

<hr>



### function dp\_nco\_reset 

_Zero the phase accumulator. Sets phase to 0 so the next dp\_nco\_steps\_u32 call starts from the beginning of the cycle. norm\_freq, phase\_inc, and nmax are unchanged; the NCO is ready to generate samples again immediately._ 
```C++
void dp_nco_reset (
    dp_nco_state_t * state
) 
```





**Parameters:**


* `state` NCO state returned by [**dp\_nco\_create()**](nco__core_8h.md#function-dp_nco_create); must be non-NULL.


```C++
>>> from doppler.source import NCO
>>> nco = NCO(0.25, 0)
>>> _ = nco.steps_u32(2)
>>> nco.phase
2147483648
>>> nco.reset()
>>> nco.phase
0
>>> nco.norm_freq
0.25
```
 


        

<hr>



### function dp\_nco\_set\_norm\_freq 

_Set the normalized frequency; recompute phase\_inc._ 
```C++
void dp_nco_set_norm_freq (
    dp_nco_state_t * state,
    double norm_freq
) 
```



phase\_inc = floor(frac(`norm_freq`) \* 2^32); the phase accumulator is not touched, so the output stays phase-continuous.




**Parameters:**


* `state` NCO state. 
* `norm_freq` Frequency in cycles/sample; any real value, only the fractional part sets the rate. 




        

<hr>



### function dp\_nco\_set\_phase 

_Overwrite the phase accumulator._ 
```C++
void dp_nco_set_phase (
    dp_nco_state_t * state,
    uint32_t phase
) 
```





**Parameters:**


* `state` NCO state. 
* `phase` New accumulator value; 2^32 = one cycle, so 2^31 is a half-cycle (pi rad) offset. 




        

<hr>



### function dp\_nco\_set\_state 

_Restore the phase accumulator from a_ [_**dp\_nco\_get\_state()**_](nco__core_8h.md#function-dp_nco_get_state) _blob._
```C++
int dp_nco_set_state (
    dp_nco_state_t * state,
    const void * blob
) 
```



Validates magic, version, endianness and size first; on rejection `state` is left untouched. Only `phase` is restored.




**Parameters:**


* `state` NCO state to overwrite. 
* `blob` Blob of [**dp\_nco\_state\_bytes()**](nco__core_8h.md#function-dp_nco_state_bytes) bytes. 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID if the envelope is rejected. 





        

<hr>



### function dp\_nco\_state\_bytes 

_Serialized-state byte size._ 
```C++
size_t dp_nco_state_bytes (
    const dp_nco_state_t * state
) 
```



Constant for every NCO: the [**dp\_state\_hdr\_t**](structdp__state__hdr__t.md) envelope plus one uint32 phase word.




**Parameters:**


* `state` NCO state (not read; the size does not depend on it). 



**Returns:**

Size in bytes of the blob [**dp\_nco\_get\_state()**](nco__core_8h.md#function-dp_nco_get_state) writes. 





        

<hr>



### function dp\_nco\_steer\_scale 

_Bound a steered rate to a band about nominal._ 
```C++
JM_FORCEINLINE double dp_nco_steer_scale (
    double control,
    double lo,
    double hi
) 
```



The companion to [**dp\_nco\_phase\_units**](nco__core_8h.md#function-dp_nco_phase_units), and the reason that one should almost never be doing real work: a conversion can only ever saturate or floor an already-insane request, which are both symptoms. Bounding the REQUEST is the fix, and every steered oscillator in the library forms it the same way  nominal x (1 + control)  so it belongs here rather than being open-coded per object.


That saturate-or-floor distinction is not academic. Routing symsync's timing steer through [**dp\_nco\_phase\_units()**](nco__core_8h.md#function-dp_nco_phase_units) correctly killed an undefined cast, and turned a negative product into 0  a STOPPED timing NCO, which never strobes again and so can never recover. The undefined cast it replaced wrapped to a huge increment, slipping a cycle and recovering. Timing acquisition is non-linear and does reach control &lt; -1, so the honest conversion was strictly worse than the undefined one until the command itself was bounded.


The BAND is the caller's policy, not this function's: it is set by what the object can physically mean. symsync's `[2/3, 2]` is its long-standing rate\_est clamp of `[0.5, 1.5]` x sps, restated  `inst = sps/(1+control)` is monotone, so the two are the same constraint seen from either end.




**Parameters:**


* `control` Fractional rate deviation; the steer is `1 + control`. 
* `lo` Lower bound on the scale (e.g. 2/3 for -33%). Must be &gt; 0 for a rate that cannot run backwards. 
* `hi` Upper bound on the scale (e.g. 2.0 for +100%). 



**Returns:**

`1 + control` clamped to `[lo, hi]`; NaN gives `lo`. 





        

<hr>



### function dp\_nco\_step\_u32 

_Emit the current raw phase, then advance the accumulator._ 
```C++
JM_FORCEINLINE  JM_HOT uint32_t dp_nco_step_u32 (
    dp_nco_state_t * state
) 
```



Single-sample form, suitable for inlining into another module's own per-sample loop (e.g. a code-tracking loop's phase steer) with zero call overhead  the canonical primitive every batch stepper below and every OTHER module embedding a [**dp\_nco\_state\_t**](structdp__nco__state__t.md) by value should compose, rather than reimplementing this advance inline (see [**dp\_nco\_norm\_fold\_()**](nco__core_8h.md#function-dp_nco_norm_fold_)'s own doc comment on why duplicated copies of this exact class of arithmetic have already drifted once).




**Parameters:**


* `state` NCO state. Must be non-NULL. 



**Returns:**

Phase value BEFORE the increment. 





        

<hr>



### function dp\_nco\_step\_u32\_ctrl 

_Emit the current raw phase, then advance by phase\_inc + ctrl. Single-sample form of_ [_**dp\_nco\_steps\_u32\_ctrl()**_](nco__core_8h.md#function-dp_nco_steps_u32_ctrl) __ _the control port for a tracking loop, see that function's doc comment. phase\_inc/norm\_freq are never modified; only the running phase advances._
```C++
JM_FORCEINLINE  JM_HOT uint32_t dp_nco_step_u32_ctrl (
    dp_nco_state_t * state,
    double ctrl
) 
```





**Parameters:**


* `state` NCO state. Must be non-NULL. 
* `ctrl` Per-sample normalised-frequency control offset, any sign (the fractional cycle is taken, so it wraps correctly). 



**Returns:**

Phase value BEFORE the increment. 





        

<hr>



### function dp\_nco\_step\_u32\_ovf 

_Emit the current raw phase and this step's carry, then advance. Single-sample form of_ [_**dp\_nco\_steps\_u32\_ovf()**_](nco__core_8h.md#function-dp_nco_steps_u32_ovf) _._
```C++
JM_FORCEINLINE  JM_HOT uint32_t dp_nco_step_u32_ovf (
    dp_nco_state_t * state,
    uint8_t * carry
) 
```





**Parameters:**


* `state` NCO state. Must be non-NULL. 
* `carry` Out-param: set to 1 if this step's advance wrapped past 2^32, else 0. Must be non-NULL. 



**Returns:**

Phase value BEFORE the increment. 





        

<hr>



### function dp\_nco\_step\_u32\_ovf\_ctrl 

_Emit the current raw phase and this step's cycle-boundary event, then advance by phase\_inc + ctrl._ 
```C++
JM_FORCEINLINE  JM_HOT uint32_t dp_nco_step_u32_ovf_ctrl (
    dp_nco_state_t * state,
    double ctrl,
    uint8_t * carry
) 
```



Single-sample form of [**dp\_nco\_steps\_u32\_ovf\_ctrl()**](nco__core_8h.md#function-dp_nco_steps_u32_ovf_ctrl). The event flags THIS step's true advance crossing a full-cycle boundary, in the direction the composite rate is going: a **carry** when the phase runs forward past 2^32 (one EXTRA output/load for the consumer), a **borrow** when it runs backward past 0 (one FEWER). A steered consumer knows the sign of its own control, so one boolean carries both senses.


**The sign must be taken before the fold.** [**dp\_nco\_norm\_fold\_()**](nco__core_8h.md#function-dp_nco_norm_fold_) folds bipolar to unipolar by construction (-0.25 -&gt; 3x2^30), which keeps the modulo phase exact but destroys the direction: retreating by 0.25 cycles is indistinguishable, in the accumulator, from advancing by 0.75, and the bare 64-bit sum's bit 32 then sets on nearly every step (norm\_freq=0.5 steered by ctrl=-0.25 is a 0.25 cyc/sample composite  2 boundary crossings in 8 steps  yet reports 8). So the signed advance is formed as `delta = norm_freq + ctrl` in cycles, ahead of any folding.


Keying off the sign of `ctrl` alone would be wrong for the same reason in reverse: the composite can run forward while the control is negative (norm\_freq=0.5, ctrl=-1e-4 is a legitimate +0.4999 step). Only the composite's sign decides.


Given that sign, the event is the accumulator's own wrap  forward `phase_new < phase_old`, backward `phase_new > phase_old`  plus the whole-cycle term: \|delta\| &gt;= 1 crosses a boundary every step regardless of where the fractional part lands, which is both the multi-wrap case (0.9 + 0.9) and the exactly-unity case a resampler running at rate 1.0 sits on (fractional advance 0, one output per input). `delta == 0` is free-running and never events.




**Parameters:**


* `state` NCO state. Must be non-NULL. 
* `ctrl` Per-sample normalised-frequency control offset. 
* `carry` Out-param: set to 1 if this step's advance crossed a cycle boundary (carry if the composite rate is positive, borrow if negative), else 0. Must be non-NULL. 



**Returns:**

Phase value BEFORE the increment. 





        

<hr>



### function dp\_nco\_step\_u32\_scaled 

_Emit the current phase scaled to_ `[0, nmax)` _, then advance. Single-sample form of_[_**dp\_nco\_steps\_u32\_scaled()**_](nco__core_8h.md#function-dp_nco_steps_u32_scaled) __ _see that function's doc comment for the scaling identity and the nmax==0 special case._
```C++
JM_FORCEINLINE  JM_HOT uint32_t dp_nco_step_u32_scaled (
    dp_nco_state_t * state
) 
```





**Parameters:**


* `state` NCO state. Must be non-NULL. 



**Returns:**

Scaled phase value (or raw, if nmax == 0) BEFORE the increment. 





        

<hr>



### function dp\_nco\_step\_u32\_scaled\_ctrl 

_Emit the current phase scaled to_ `[0, nmax)` _, then advance by phase\_inc + ctrl. Single-sample form of_[_**dp\_nco\_steps\_u32\_scaled\_ctrl()**_](nco__core_8h.md#function-dp_nco_steps_u32_scaled_ctrl) _._
```C++
JM_FORCEINLINE  JM_HOT uint32_t dp_nco_step_u32_scaled_ctrl (
    dp_nco_state_t * state,
    double ctrl
) 
```





**Parameters:**


* `state` NCO state. Must be non-NULL. 
* `ctrl` Per-sample normalised-frequency control offset. 



**Returns:**

Scaled phase value (or raw, if nmax == 0) BEFORE the increment. 





        

<hr>



### function dp\_nco\_steps\_u32 

_Advance n samples; write raw uint32 accumulator values. Each element is the phase value BEFORE the increment fires, so_ `out[0]` _is the phase at the moment of the call. The accumulator wraps silently at 2^32, giving the full-resolution integer ramp that the scaled and carry variants derive from._
```C++
size_t dp_nco_steps_u32 (
    dp_nco_state_t * state,
    size_t n,
    uint32_t * out,
    size_t max_out
) 
```





**Parameters:**


* `state` NCO state returned by [**dp\_nco\_create()**](nco__core_8h.md#function-dp_nco_create). 
* `n` Number of samples to generate. 
* `out` Output buffer; must hold at least n uint32\_t values. 
* `max_out` Capacity of `out` in elements. Emission stops there, so the return value is the number actually written. 



**Returns:**

min(n, max\_out) samples. 
```C++
>>> from doppler.source import NCO
>>> nco = NCO(0.25, 0)
>>> out = nco.steps_u32(4)
>>> out.dtype
dtype('uint32')
>>> out.tolist()
[0, 1073741824, 2147483648, 3221225472]
```
 





        

<hr>



### function dp\_nco\_steps\_u32\_ctrl 

_Advance ctrl\_len samples; raw phase, with a per-sample control offset added on top of the fixed phase\_inc (not persisted)._ 
```C++
size_t dp_nco_steps_u32_ctrl (
    dp_nco_state_t * state,
    const double * ctrl,
    size_t ctrl_len,
    uint32_t * out,
    size_t max_out
) 
```



The NCO **control port** for a tracking loop: `ctrl` is a per-sample frequency control in normalised cycles/sample, added to the centre increment `phase_inc` for that step only. `phase_inc` / `norm_freq` are NEVER modified by this call  only the running `phase` advances, by `phase_inc + ctrl_inc` each sample  so a loop filter can drive the NCO with its full per-sample output (integrator + proportional term) without the caller ever touching the NCO's own configured rate. Mirrors `dp_lo_step_ctrl`/`dp_lo_steps_ctrl` ([**native/inc/doppler/lo/lo\_core.h**](lo__core_8h.md)), which does this for the CF32 phasor output; this is the same control-port pattern for NCO's raw phase output. With every `ctrl[i] == 0` this is bit-identical to [**dp\_nco\_steps\_u32()**](nco__core_8h.md#function-dp_nco_steps_u32).


Python's `out=` keyword writes into a caller-supplied buffer instead of allocating a fresh one. This used to claim it was "essential for
a hot per-epoch tracking loop"; measured, it is worth 0-25% below 8192 samples and nothing at or above it, so reach for it only if a profile says so.


The buffer must be sized to `steps_u32_ctrl_max_out()`, NOT just `len(ctrl)`  so a 64-sample call still needs a 65536-element buffer, which is most of what makes `out=` poor value here. That is this header's doing, not the binding's: `*_max_out(state)` takes only the state, so it is a bound over ALL calls and cannot say what THIS one needs. A generated binding may accept a request-sized buffer only where the bound is declared per-call (a `max_out(state, n)` prototype). The returned view is correctly sliced to `len(ctrl)` regardless of the buffer's size.




**Parameters:**


* `state` NCO state returned by [**dp\_nco\_create()**](nco__core_8h.md#function-dp_nco_create). 
* `ctrl` Per-sample normalised-frequency control offsets in `double`, any sign (the fractional cycle is taken, so it wraps correctly). `double` because that is the width the conversion works in and every scalar steer site already uses; a float32 port quantized the request before the fold ever saw it, so the same commanded rate landed on a different phase word depending on which face it entered by. 
* `ctrl_len` Number of elements in ctrl; equals output length. 
* `out` Output buffer; must hold at least ctrl\_len uint32\_t values. 
* `max_out` Capacity of `out` in elements. Emission stops there, so the return value is the number actually written. 



**Returns:**

min(ctrl\_len, max\_out) samples. 
```C++
>>> from doppler.source import NCO
>>> import numpy as np
>>> nco = NCO(norm_freq=0.0, nmax=0)
>>> ctrl = np.full(4, 0.25, dtype=np.float64)
>>> out = nco.steps_u32_ctrl(ctrl)
>>> out.tolist()
[0, 1073741824, 2147483648, 3221225472]
>>> nco.norm_freq
0.0
```
 





        

<hr>



### function dp\_nco\_steps\_u32\_ctrl\_max\_out 

_Pre-allocation hint for_ [_**dp\_nco\_steps\_u32\_ctrl()**_](nco__core_8h.md#function-dp_nco_steps_u32_ctrl) _._
```C++
size_t dp_nco_steps_u32_ctrl_max_out (
    dp_nco_state_t * state
) 
```



Same contract as [**dp\_nco\_steps\_u32\_max\_out()**](nco__core_8h.md#function-dp_nco_steps_u32_max_out): a starting buffer size, not a per-call limit; the stepper clamps to its own `max_out`.




**Parameters:**


* `state` NCO state (not read). 



**Returns:**

65536, for every instance. 





        

<hr>



### function dp\_nco\_steps\_u32\_max\_out 

_Pre-allocation hint: the buffer size the binding starts with._ 
```C++
size_t dp_nco_steps_u32_max_out (
    dp_nco_state_t * state
) 
```



NOT a limit on the call, and it used to say it was ("requesting more
samples per call is undefined behaviour"). That was the contract before `pass_capacity` (jm gh-138) started telling the kernel the caller's capacity: every stepper now clamps to its own `max_out` argument and returns what it actually wrote, and the Python binding grows its buffer on demand. Measured: all three faces return 70000 correct samples for a 70000-sample request. Size an `out=` buffer with this, or ignore it and let the binding allocate.




**Parameters:**


* `state` NCO state (not read). 



**Returns:**

65536, for every instance. 





        

<hr>



### function dp\_nco\_steps\_u32\_ovf 

_Advance n samples; write raw phase values and per-sample carry. Identical to dp\_nco\_steps\_u32 for the phase array, but simultaneously fills a parallel uint8 carry buffer:_ `out1[i]` _is 1 if the add that produced_`out[i]` _'s post-increment phase wrapped past 2^32, else 0. The carry marks the exact boundary of one input period and is the primitive for polyphase sample-clock and rational resampling engines._
```C++
size_t dp_nco_steps_u32_ovf (
    dp_nco_state_t * state,
    size_t n,
    uint32_t * out,
    uint8_t * out1,
    size_t max_out
) 
```





**Parameters:**


* `state` NCO state returned by [**dp\_nco\_create()**](nco__core_8h.md#function-dp_nco_create). 
* `n` Number of samples to generate. 
* `out` Phase output buffer; must hold at least n uint32\_t values. 
* `out1` Carry output buffer; must hold at least n uint8\_t values. 
* `max_out` Capacity of `out` and `out1` in elements (both receive the same count). Emission stops there, so the return value is the number actually written. 



**Returns:**

min(n, max\_out) samples. 
```C++
>>> from doppler.source import NCO
>>> nco = NCO(0.5, 0)
>>> ph, carry = nco.steps_u32_ovf(4)
>>> ph.tolist()
[0, 2147483648, 0, 2147483648]
>>> carry.tolist()
[0, 1, 0, 1]
>>> carry.dtype
dtype('uint8')
```
 





        

<hr>



### function dp\_nco\_steps\_u32\_ovf\_ctrl 

_Advance ctrl\_len samples; raw phase + per-sample carry, with a per-sample control offset added on top of phase\_inc._ 
```C++
size_t dp_nco_steps_u32_ovf_ctrl (
    dp_nco_state_t * state,
    const double * ctrl,
    size_t ctrl_len,
    uint32_t * out,
    uint8_t * out1,
    size_t max_out
) 
```



The [**dp\_nco\_steps\_u32\_ovf**](nco__core_8h.md#function-dp_nco_steps_u32_ovf) output mapping (raw phase plus a flag marking each sample whose advance crossed a cycle boundary) driven by the [**dp\_nco\_steps\_u32\_ctrl**](nco__core_8h.md#function-dp_nco_steps_u32_ctrl) control port  every stepper has a matching control-input counterpart. The flag reflects THIS sample's true SIGNED advance (`norm_freq + ctrl`, formed in cycles before either term is folded into the accumulator), not just phase\_inc alone  needed by any consumer (e.g. a coupled carrier/code tracker, or a resampler asking "does this input produce an output") that must detect a period boundary while the rate is being actively steered. A forward crossing is a carry (one EXTRA output/load), a backward one a borrow (one FEWER); see [**dp\_nco\_step\_u32\_ovf\_ctrl**](nco__core_8h.md#function-dp_nco_step_u32_ovf_ctrl) for why the sign cannot be recovered after the fold, nor taken from `ctrl` alone. With every `ctrl[i] == 0` and `norm_freq` in [0, 1) this is bit-identical to [**dp\_nco\_steps\_u32\_ovf()**](nco__core_8h.md#function-dp_nco_steps_u32_ovf).




**Parameters:**


* `state` NCO state returned by [**dp\_nco\_create()**](nco__core_8h.md#function-dp_nco_create). 
* `ctrl` Per-sample normalised-frequency control offsets in `double`, any sign (the fractional cycle is taken, so it wraps correctly). `double` because that is the width the conversion works in and every scalar steer site already uses; a float32 port quantized the request before the fold ever saw it, so the same commanded rate landed on a different phase word depending on which face it entered by. 
* `ctrl_len` Number of elements in ctrl; equals output length. 
* `out` Phase output buffer; must hold at least ctrl\_len uint32\_t values. 
* `out1` Cycle-boundary event buffer (carry when the composite rate is positive, borrow when negative); must hold at least ctrl\_len uint8\_t values. 
* `max_out` Capacity of `out` and `out1` in elements (both receive the same count). Emission stops there, so the return value is the number actually written. 



**Returns:**

min(ctrl\_len, max\_out) samples. 
```C++
>>> from doppler.source import NCO
>>> import numpy as np
>>> nco = NCO(norm_freq=0.25, nmax=0)
>>> ctrl = np.zeros(4, dtype=np.float64)
>>> ph, carry = nco.steps_u32_ovf_ctrl(ctrl)
>>> ph.tolist()
[0, 1073741824, 2147483648, 3221225472]
>>> carry.tolist()
[0, 0, 0, 1]
```
 





        

<hr>



### function dp\_nco\_steps\_u32\_ovf\_ctrl\_max\_out 

_Pre-allocation hint for_ [_**dp\_nco\_steps\_u32\_ovf\_ctrl()**_](nco__core_8h.md#function-dp_nco_steps_u32_ovf_ctrl) _._
```C++
size_t dp_nco_steps_u32_ovf_ctrl_max_out (
    dp_nco_state_t * state
) 
```



Same contract as [**dp\_nco\_steps\_u32\_max\_out()**](nco__core_8h.md#function-dp_nco_steps_u32_max_out): a starting buffer size, not a per-call limit; the stepper clamps to its own `max_out`.




**Parameters:**


* `state` NCO state (not read). 



**Returns:**

65536, for every instance. 





        

<hr>



### function dp\_nco\_steps\_u32\_ovf\_max\_out 

_Pre-allocation hint for_ [_**dp\_nco\_steps\_u32\_ovf()**_](nco__core_8h.md#function-dp_nco_steps_u32_ovf) _._
```C++
size_t dp_nco_steps_u32_ovf_max_out (
    dp_nco_state_t * state
) 
```



Same contract as [**dp\_nco\_steps\_u32\_max\_out()**](nco__core_8h.md#function-dp_nco_steps_u32_max_out): a starting buffer size, not a per-call limit; the stepper clamps to its own `max_out`.




**Parameters:**


* `state` NCO state (not read). 



**Returns:**

65536, for every instance. 





        

<hr>



### function dp\_nco\_steps\_u32\_scaled 

_Advance n samples; values scaled to_ `[0, nmax)` _. Uses the branchless fixed-point identity_`out[i]` _= (uint64\_t)phase \* nmax &gt;&gt; 32 to map the full accumulator range uniformly onto [0, nmax) without a modulo operation. When nmax == 0 falls back to the raw accumulator (identical to dp\_nco\_steps\_u32). Useful for polyphase filter bank indexing and direct LUT addressing._
```C++
size_t dp_nco_steps_u32_scaled (
    dp_nco_state_t * state,
    size_t n,
    uint32_t * out,
    size_t max_out
) 
```





**Parameters:**


* `state` NCO state returned by [**dp\_nco\_create()**](nco__core_8h.md#function-dp_nco_create). 
* `n` Number of samples to generate. 
* `out` Output buffer; must hold at least n uint32\_t values. 
* `max_out` Capacity of `out` in elements. Emission stops there, so the return value is the number actually written. 



**Returns:**

min(n, max\_out) samples. 
```C++
>>> from doppler.source import NCO
>>> nco = NCO(0.25, 4)
>>> out = nco.steps_u32_scaled(4)
>>> out.dtype
dtype('uint32')
>>> out.tolist()
[0, 1, 2, 3]
```
 





        

<hr>



### function dp\_nco\_steps\_u32\_scaled\_ctrl 

_Advance ctrl\_len samples; values scaled to_ `[0, nmax)` _, with a per-sample control offset added on top of phase\_inc._
```C++
size_t dp_nco_steps_u32_scaled_ctrl (
    dp_nco_state_t * state,
    const double * ctrl,
    size_t ctrl_len,
    uint32_t * out,
    size_t max_out
) 
```



The [**dp\_nco\_steps\_u32\_scaled**](nco__core_8h.md#function-dp_nco_steps_u32_scaled) output mapping (nmax=0 falls back to the raw accumulator) driven by the [**dp\_nco\_steps\_u32\_ctrl**](nco__core_8h.md#function-dp_nco_steps_u32_ctrl) control port  every stepper has a matching control-input counterpart, so a tracking loop can drive LUT-indexed output (nmax = table length) exactly as it would raw phase output, without ever touching phase\_inc/norm\_freq. With every `ctrl[i] == 0` this is bit-identical to [**dp\_nco\_steps\_u32\_scaled()**](nco__core_8h.md#function-dp_nco_steps_u32_scaled).




**Parameters:**


* `state` NCO state returned by [**dp\_nco\_create()**](nco__core_8h.md#function-dp_nco_create). 
* `ctrl` Per-sample normalised-frequency control offsets in `double`, any sign (the fractional cycle is taken, so it wraps correctly). `double` because that is the width the conversion works in and every scalar steer site already uses; a float32 port quantized the request before the fold ever saw it, so the same commanded rate landed on a different phase word depending on which face it entered by. 
* `ctrl_len` Number of elements in ctrl; equals output length. 
* `out` Output buffer; must hold at least ctrl\_len uint32\_t values. 
* `max_out` Capacity of `out` in elements. Emission stops there, so the return value is the number actually written. 



**Returns:**

min(ctrl\_len, max\_out) samples. 
```C++
>>> from doppler.source import NCO
>>> import numpy as np
>>> nco = NCO(norm_freq=0.0, nmax=4)
>>> ctrl = np.full(4, 0.25, dtype=np.float64)
>>> out = nco.steps_u32_scaled_ctrl(ctrl)
>>> out.tolist()
[0, 1, 2, 3]
```
 





        

<hr>



### function dp\_nco\_steps\_u32\_scaled\_ctrl\_max\_out 

_Pre-allocation hint for_ [_**dp\_nco\_steps\_u32\_scaled\_ctrl()**_](nco__core_8h.md#function-dp_nco_steps_u32_scaled_ctrl) _._
```C++
size_t dp_nco_steps_u32_scaled_ctrl_max_out (
    dp_nco_state_t * state
) 
```



Same contract as [**dp\_nco\_steps\_u32\_max\_out()**](nco__core_8h.md#function-dp_nco_steps_u32_max_out): a starting buffer size, not a per-call limit; the stepper clamps to its own `max_out`.




**Parameters:**


* `state` NCO state (not read). 



**Returns:**

65536, for every instance. 





        

<hr>



### function dp\_nco\_steps\_u32\_scaled\_max\_out 

_Pre-allocation hint for_ [_**dp\_nco\_steps\_u32\_scaled()**_](nco__core_8h.md#function-dp_nco_steps_u32_scaled) _._
```C++
size_t dp_nco_steps_u32_scaled_max_out (
    dp_nco_state_t * state
) 
```



Same contract as [**dp\_nco\_steps\_u32\_max\_out()**](nco__core_8h.md#function-dp_nco_steps_u32_max_out): a starting buffer size, not a per-call limit; the stepper clamps to its own `max_out`.




**Parameters:**


* `state` NCO state (not read). 



**Returns:**

65536, for every instance. 





        

<hr>



### function dp\_nco\_word\_to\_grid 

_Where a phase word lands on an n-point grid over one period: the point at or before it, and the fraction to the next._ 
```C++
JM_FORCEINLINE uint32_t dp_nco_word_to_grid (
    uint32_t word,
    uint32_t n,
    uint32_t * frac
) 
```



`(uint64_t)word * n` is the word's position in grid points as 32.32 fixed point: the high word is the point, in `[0, n)`, and the low word the fraction of a point past it, times 2^32. Exact  no rounding, no division  for any word and any `n` up to 2^32. Point `n - 1`'s neighbor is point 0: the caller wraps the NEXT index, since only it knows what a point holds (dp\_nco\_dwell\_center has the sampling rule; see the overview for moving the grid's origin).



```C++
uint32_t frac;
uint32_t i = dp_nco_word_to_grid (0x80000000u, 10, &frac); // half way
// i == 5, frac == 0: exactly on point 5 of 10
```





**Parameters:**


* `word` Any phase word. 
* `n` Grid points per period, &gt;= 1. 
* `frac` Out: the fraction of a point past `i`, times 2^32. Must be non-NULL. 



**Returns:**

The grid point at or before `word`, in `[0, n)`. 





        

<hr>



### function dp\_nco\_word\_to\_norm 

_The INVERSE: a phase word back to normalised cycles in [0, 1)._ 
```C++
JM_FORCEINLINE double dp_nco_word_to_norm (
    uint32_t word
) 
```



uint32 -&gt; double is exact and total  every phase word is representable, so unlike the forward direction there is no boundary, no undefined case and nothing to decide. It lives here anyway, for the duller reason: `word / 2^32` was written out at four sites, and a scale factor spelled by hand four times is a scale factor that can be mistyped in one of them. The forward faces are confined because they can trap; this one is shared because it is duplication.


Read it back in whatever unit the caller's full scale is  multiply by `sf` for chips, by a symbol period for symbols. Callers doing that are exactly the ones this saves from restating 2^32.




**Parameters:**


* `word` Any phase word. 



**Returns:**

`word / 2^32`, in `[0, 1)`. 





        

<hr>
## Public Static Functions Documentation




### function dp\_nco\_add\_ovf\_ 

_Wrapping add with carry detection._ 
```C++
static inline uint8_t dp_nco_add_ovf_ (
    uint32_t a,
    uint32_t b,
    uint32_t * res
) 
```



[**DP\_NCO\_ADD\_OVF(a, b, res)**](nco__core_8h.md#define-dp_nco_add_ovf) computes \*res = a + b and returns 1 if the addition wrapped (carry out), 0 otherwise. Branchless on x86/AArch64. 


        

<hr>
## Macro Definition Documentation





### define DP\_NCO\_ADD\_OVF 

`*res = a + b` _(uint32, wrapping); 1 if it carried out, else 0._
```C++
#define DP_NCO_ADD_OVF (
    a,
    b,
    res
) `dp_nco_add_ovf_ ((a), (b), (res))`
```




<hr>



### define DP\_NCO\_STATE\_MAGIC 

_Magic tag ('NCO\_') in the NCO state-blob envelope header._ 
```C++
#define DP_NCO_STATE_MAGIC `DP_FOURCC ('N', 'C', 'O', '_')`
```




<hr>



### define DP\_NCO\_STATE\_VERSION 

_NCO state-blob layout version; a mismatch is rejected._ 
```C++
#define DP_NCO_STATE_VERSION `1u`
```




<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/nco/nco_core.h`

