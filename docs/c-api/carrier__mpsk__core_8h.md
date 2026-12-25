

# File carrier\_mpsk\_core.h



[**FileList**](files.md) **>** [**carrier\_mpsk**](dir_bb3a0f9e61a286c66b69840ec2385900.md) **>** [**carrier\_mpsk\_core.h**](carrier__mpsk__core_8h.md)

[Go to the source code of this file](carrier__mpsk__core_8h_source.md)

_M-PSK carrier-tracking loop (integer-NCO de-rotation + decision PLL)._ [More...](#detailed-description)

* `#include "doppler/clib_common.h"`
* `#include "doppler/dp_state.h"`
* `#include "doppler/jm_perf.h"`
* `#include "doppler/lo/lo_core.h"`
* `#include "doppler/loop_filter/loop_filter_core.h"`
* `#include "doppler/mpsk/mpsk_core.h"`
* `#include <math.h>`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_carrier\_mpsk\_state\_t**](structdp__carrier__mpsk__state__t.md) <br>_M-PSK carrier loop state._  |






















## Public Functions

| Type | Name |
| ---: | :--- |
|  int | [**dp\_carrier\_mpsk\_configure**](#function-dp_carrier_mpsk_configure) ([**dp\_carrier\_mpsk\_state\_t**](structdp__carrier__mpsk__state__t.md) \* state, double bn, double zeta) <br>_Recompute the loop gains for a new (bn, zeta); keep the estimate._  |
|  [**dp\_carrier\_mpsk\_state\_t**](structdp__carrier__mpsk__state__t.md) \* | [**dp\_carrier\_mpsk\_create**](#function-dp_carrier_mpsk_create) (double bn, double zeta, double init\_norm\_freq, size\_t tsamps, double bn\_fll, int m) <br>_Create an M-PSK carrier loop instance._  |
|  void | [**dp\_carrier\_mpsk\_destroy**](#function-dp_carrier_mpsk_destroy) ([**dp\_carrier\_mpsk\_state\_t**](structdp__carrier__mpsk__state__t.md) \* state) <br>_Destroy an M-PSK carrier loop instance and release all memory._  |
|  double | [**dp\_carrier\_mpsk\_get\_bn**](#function-dp_carrier_mpsk_get_bn) (const [**dp\_carrier\_mpsk\_state\_t**](structdp__carrier__mpsk__state__t.md) \* state) <br>_PLL loop noise bandwidth in force, normalised to the symbol rate._  |
|  double | [**dp\_carrier\_mpsk\_get\_bn\_fll**](#function-dp_carrier_mpsk_get_bn_fll) (const [**dp\_carrier\_mpsk\_state\_t**](structdp__carrier__mpsk__state__t.md) \* state) <br>_FLL-assist bandwidth (0 = pure PLL)._  |
|  double | [**dp\_carrier\_mpsk\_get\_last\_error**](#function-dp_carrier_mpsk_get_last_error) (const [**dp\_carrier\_mpsk\_state\_t**](structdp__carrier__mpsk__state__t.md) \* state) <br>_Last PLL phase-discriminator output,_ `Im(P conj(ahat))/|P|` _._ |
|  double | [**dp\_carrier\_mpsk\_get\_lock\_metric**](#function-dp_carrier_mpsk_get_lock_metric) (const [**dp\_carrier\_mpsk\_state\_t**](structdp__carrier__mpsk__state__t.md) \* state) <br>_Decision-aligned lock metric._  |
|  int | [**dp\_carrier\_mpsk\_get\_m**](#function-dp_carrier_mpsk_get_m) (const [**dp\_carrier\_mpsk\_state\_t**](structdp__carrier__mpsk__state__t.md) \* state) <br>_Constellation order M._  |
|  double | [**dp\_carrier\_mpsk\_get\_norm\_freq**](#function-dp_carrier_mpsk_get_norm_freq) (const [**dp\_carrier\_mpsk\_state\_t**](structdp__carrier__mpsk__state__t.md) \* state) <br>_Current carrier-NCO frequency estimate, cycles/sample._  |
|  void | [**dp\_carrier\_mpsk\_get\_state**](#function-dp_carrier_mpsk_get_state) (const [**dp\_carrier\_mpsk\_state\_t**](structdp__carrier__mpsk__state__t.md) \* state, void \* blob) <br>_Serialize the full loop state (config and running) into_ `blob` _._ |
|  void | [**dp\_carrier\_mpsk\_init**](#function-dp_carrier_mpsk_init) ([**dp\_carrier\_mpsk\_state\_t**](structdp__carrier__mpsk__state__t.md) \* s, double bn, double zeta, double init\_norm\_freq, size\_t tsamps, double bn\_fll, int m) <br>_Initialise an M-PSK carrier loop in place (no allocation)._  |
|  void | [**dp\_carrier\_mpsk\_reset**](#function-dp_carrier_mpsk_reset) ([**dp\_carrier\_mpsk\_state\_t**](structdp__carrier__mpsk__state__t.md) \* state) <br>_Re-seed the loop to its create-time frequency/phase; keep config._  |
|  int | [**dp\_carrier\_mpsk\_set\_bn**](#function-dp_carrier_mpsk_set_bn) ([**dp\_carrier\_mpsk\_state\_t**](structdp__carrier__mpsk__state__t.md) \* state, double val) <br>_Retune bn, keeping zeta:_ [_**dp\_carrier\_mpsk\_configure()**_](carrier__mpsk__core_8h.md#function-dp_carrier_mpsk_configure) _'s refusal and status. As a writable property a refusal raises ValueError and the value stays put (doppler#1987)._ |
|  int | [**dp\_carrier\_mpsk\_set\_bn\_fll**](#function-dp_carrier_mpsk_set_bn_fll) ([**dp\_carrier\_mpsk\_state\_t**](structdp__carrier__mpsk__state__t.md) \* state, double val) <br>_Set the FLL-assist bandwidth, live; the loop estimate is kept._  |
|  void | [**dp\_carrier\_mpsk\_set\_norm\_freq**](#function-dp_carrier_mpsk_set_norm_freq) ([**dp\_carrier\_mpsk\_state\_t**](structdp__carrier__mpsk__state__t.md) \* state, double val) <br>_Re-seed the loop at a new carrier frequency._  |
|  int | [**dp\_carrier\_mpsk\_set\_state**](#function-dp_carrier_mpsk_set_state) ([**dp\_carrier\_mpsk\_state\_t**](structdp__carrier__mpsk__state__t.md) \* state, const void \* blob) <br>_Restore the full loop state (config and running) from_ `blob` _._ |
|  size\_t | [**dp\_carrier\_mpsk\_state\_bytes**](#function-dp_carrier_mpsk_state_bytes) (const [**dp\_carrier\_mpsk\_state\_t**](structdp__carrier__mpsk__state__t.md) \* state) <br>_Serialized-state byte size._  |
|  size\_t | [**dp\_carrier\_mpsk\_steps**](#function-dp_carrier_mpsk_steps) ([**dp\_carrier\_mpsk\_state\_t**](structdp__carrier__mpsk__state__t.md) \* state, const float \_Complex \* x, size\_t x\_len, float \_Complex \* out, size\_t max\_out) <br>_Track the residual carrier over a block, one prompt per symbol._  |
|  size\_t | [**dp\_carrier\_mpsk\_steps\_max\_out**](#function-dp_carrier_mpsk_steps_max_out) ([**dp\_carrier\_mpsk\_state\_t**](structdp__carrier__mpsk__state__t.md) \* state) <br>_Output capacity hint for_ [_**dp\_carrier\_mpsk\_steps()**_](carrier__mpsk__core_8h.md#function-dp_carrier_mpsk_steps) _._ |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) [**JM\_HOT**](jm__perf_8h.md#define-jm_hot) void | [**dp\_carrier\_mpsk\_update**](#function-dp_carrier_mpsk_update) ([**dp\_carrier\_mpsk\_state\_t**](structdp__carrier__mpsk__state__t.md) \* s, float \_Complex P) <br>_Per-symbol carrier update: decision discriminator -&gt; loop -&gt; NCO._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) [**JM\_HOT**](jm__perf_8h.md#define-jm_hot) float \_Complex | [**dp\_carrier\_mpsk\_wipeoff**](#function-dp_carrier_mpsk_wipeoff) ([**dp\_carrier\_mpsk\_state\_t**](structdp__carrier__mpsk__state__t.md) \* s, float \_Complex x) <br>_Per-sample carrier wipe-off: de-rotate_ `x` _by the NCO, advance it._ |



























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_CARRIER\_MPSK\_EPS**](carrier__mpsk__core_8h.md#define-dp_carrier_mpsk_eps)  `1e-12f`<br>_Guard added to \|P\| in the discriminator so a zero prompt cannot divide by zero (not tunable)._  |
| define  | [**DP\_CARRIER\_MPSK\_LOCK\_ALPHA**](carrier__mpsk__core_8h.md#define-dp_carrier_mpsk_lock_alpha)  `0.1`<br>_Per-symbol EMA weight of the decision-aligned lock metric (status diagnostic; ~10-symbol time constant)._  |
| define  | [**DP\_CARRIER\_MPSK\_STATE\_MAGIC**](carrier__mpsk__core_8h.md#define-dp_carrier_mpsk_state_magic)  `[**DP\_FOURCC**](dp__state_8h.md#define-dp_fourcc)('C', 'M', 'P', 'K')`<br>_Envelope magic ("CMPK") identifying a CarrierMpsk state blob._  |
| define  | [**DP\_CARRIER\_MPSK\_STATE\_VERSION**](carrier__mpsk__core_8h.md#define-dp_carrier_mpsk_state_version)  `1u`<br>_Layout version of the CarrierMpsk state blob._  |

## Detailed Description


The M-ary generalization of the Costas loop ([**costas\_core.h**](costas__core_8h.md)): per sample it de-rotates the input with the integer-phase `lo` NCO (carrier wipe-off); every `tsamps` samples it dumps the coherent integrate-and-dump prompt, runs a **decision-directed M-PSK** phase discriminator, filters the error through an embedded 2nd-order [**dp\_loop\_filter\_state\_t**](structdp__loop__filter__state__t.md), and steers the NCO frequency + phase. It tracks a small _residual_ carrier (bulk Doppler is removed upstream by acquisition); the steering NCO is `lo`, so the phase is bounded and exactly reproducible.


The discriminator slices the prompt to the nearest constellation point `ahat = dp_mpsk_slice(P, m)` and uses `e = Im(P * conj(ahat)) / |P|` (= sin of the phase error near lock). At `m` = 2 this reduces _exactly_ to the BPSK Costas discriminator. An optional decision-directed cross-product **FLL assist** (`bn_fll > 0`) widens the frequency pull-in.


The loop locks to one of `m` phases — an **M-fold ambiguity** on absolute phase. Resolve it downstream with differential demapping (mpsk\_diff\_demap) or a sync word; this loop only recovers the carrier and emits the prompts.


The block API (dp\_carrier\_mpsk\_steps) is the Python face; the JM\_FORCEINLINE [**dp\_carrier\_mpsk\_wipeoff()**](carrier__mpsk__core_8h.md#function-dp_carrier_mpsk_wipeoff)/dp\_carrier\_mpsk\_update() are the C composition API a receiver inlines into its own sample loop.



```C++
// QPSK carrier loop, 64 samples/symbol, FLL-assisted
dp_carrier_mpsk_state_t *c = dp_carrier_mpsk_create(0.05, 0.707, 0.0, 64, 0.01, 4);
float _Complex sym[16];
size_t k = dp_carrier_mpsk_steps(c, rx, rx_len, sym, 16);
double f = c->nco.norm_freq;                 // tracked residual carrier
dp_carrier_mpsk_destroy(c);
```
 


    
## Public Functions Documentation




### function dp\_carrier\_mpsk\_configure 

_Recompute the loop gains for a new (bn, zeta); keep the estimate._ 
```C++
int dp_carrier_mpsk_configure (
    dp_carrier_mpsk_state_t * state,
    double bn,
    double zeta
) 
```



Re-derives the proportional/integral gains of the embedded 2nd-order loop filter for the new noise bandwidth and damping, leaving the running frequency and phase estimate (the NCO and the loop integrator) untouched — a live lock survives a re-tune. Use it to widen the loop for fast pull-in and then narrow it for low-jitter tracking, mid-stream.




**Parameters:**


* `state` Must be non-NULL. 
* `bn` Loop noise bandwidth, normalised to the symbol rate. 
* `zeta` Damping factor (1.0 = critical; 0.707 usual). 
```C++
>>> from doppler.track import CarrierMpsk
>>> c = CarrierMpsk(bn=0.02, zeta=0.707, init_norm_freq=0.01,
...                 tsamps=16, bn_fll=0.0, m=4)
>>> round(c.bn, 3)
0.02
>>> c.configure(bn=0.05, zeta=1.0)   # widen the loop mid-stream
>>> round(c.bn, 3)
0.05
>>> round(c.norm_freq, 3)            # frequency estimate preserved
0.01
```
 



**Returns:**

`DP_OK`, or `DP_ERR_INVALID` for a (bn, zeta) outside [**dp\_loop\_filter\_params\_ok()**](loop__filter__core_8h.md#function-dp_loop_filter_params_ok); a refusal changes nothing, so the bandwidth the getter reports is always the one the loop runs (doppler#2112). 





        

<hr>



### function dp\_carrier\_mpsk\_create 

_Create an M-PSK carrier loop instance._ 
```C++
dp_carrier_mpsk_state_t * dp_carrier_mpsk_create (
    double bn,
    double zeta,
    double init_norm_freq,
    size_t tsamps,
    double bn_fll,
    int m
) 
```





**Parameters:**


* `bn` Loop noise bandwidth (default 0.05), of the closed loop given a unit-slope detector (see LoopFilter). The detector's slope is 1 per radian at every signal level and falls below 1 as the SNR per symbol falls (about 0.6 at 0 dB for BPSK, and near 0 at 6 dB for 8-PSK), so the delivered loop is narrower at low SNR. 
* `zeta` Damping factor (default 0.707). 
* `init_norm_freq` Seed carrier frequency, cycles/sample (default 0.0). 
* `tsamps` Samples per symbol (default 64); 0 is refused. 
* `bn_fll` FLL-assist bandwidth (default 0.0 = pure PLL). 
* `m` Constellation order M, 2/4/8 (default 4 = QPSK). 



**Returns:**

Heap-allocated state, or NULL if `m` is not 2, 4 or 8, if `tsamps` is 0, if (bn, zeta) fails [**dp\_loop\_filter\_params\_ok()**](loop__filter__core_8h.md#function-dp_loop_filter_params_ok), if `bn_fll` fails [**dp\_loop\_filter\_fll\_bn\_ok()**](loop__filter__core_8h.md#function-dp_loop_filter_fll_bn_ok), or on allocation failure. 




**Note:**

Caller must call [**dp\_carrier\_mpsk\_destroy()**](carrier__mpsk__core_8h.md#function-dp_carrier_mpsk_destroy) when done. 





        

<hr>



### function dp\_carrier\_mpsk\_destroy 

_Destroy an M-PSK carrier loop instance and release all memory._ 
```C++
void dp_carrier_mpsk_destroy (
    dp_carrier_mpsk_state_t * state
) 
```





**Parameters:**


* `state` May be NULL. 




        

<hr>



### function dp\_carrier\_mpsk\_get\_bn 

_PLL loop noise bandwidth in force, normalised to the symbol rate._ 
```C++
double dp_carrier_mpsk_get_bn (
    const dp_carrier_mpsk_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

The last bn accepted by create, configure or set\_bn. 





        

<hr>



### function dp\_carrier\_mpsk\_get\_bn\_fll 

_FLL-assist bandwidth (0 = pure PLL)._ 
```C++
double dp_carrier_mpsk_get_bn_fll (
    const dp_carrier_mpsk_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

The value from create or the last set\_bn\_fll. 





        

<hr>



### function dp\_carrier\_mpsk\_get\_last\_error 

_Last PLL phase-discriminator output,_ `Im(P conj(ahat))/|P|` _._
```C++
double dp_carrier_mpsk_get_last_error (
    const dp_carrier_mpsk_state_t * state
) 
```



Roughly sin(phase error), dimensionless; a measure of loop stress.




**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

The last symbol's error; 0 after create, reset or set\_norm\_freq. 





        

<hr>



### function dp\_carrier\_mpsk\_get\_lock\_metric 

_Decision-aligned lock metric._ 
```C++
double dp_carrier_mpsk_get_lock_metric (
    const dp_carrier_mpsk_state_t * state
) 
```



EMA (weight DP\_CARRIER\_MPSK\_LOCK\_ALPHA per symbol) of `Re(P conj(ahat))/|P|`: near 1 when phase-locked, near 0 with no carrier. A status diagnostic, not a decision.




**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

The metric; 0 after create, reset or set\_norm\_freq. 





        

<hr>



### function dp\_carrier\_mpsk\_get\_m 

_Constellation order M._ 
```C++
int dp_carrier_mpsk_get_m (
    const dp_carrier_mpsk_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

2, 4 or 8 (fixed at create). 





        

<hr>



### function dp\_carrier\_mpsk\_get\_norm\_freq 

_Current carrier-NCO frequency estimate, cycles/sample._ 
```C++
double dp_carrier_mpsk_get_norm_freq (
    const dp_carrier_mpsk_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

The seed frequency until the first symbol completes, then the loop's tracked estimate. 





        

<hr>



### function dp\_carrier\_mpsk\_get\_state 

_Serialize the full loop state (config and running) into_ `blob` _._
```C++
void dp_carrier_mpsk_get_state (
    const dp_carrier_mpsk_state_t * state,
    void * blob
) 
```





**Parameters:**


* `state` Must be non-NULL. 
* `blob` Caller-owned buffer of at least [**dp\_carrier\_mpsk\_state\_bytes()**](carrier__mpsk__core_8h.md#function-dp_carrier_mpsk_state_bytes) bytes. 




        

<hr>



### function dp\_carrier\_mpsk\_init 

_Initialise an M-PSK carrier loop in place (no allocation)._ 
```C++
void dp_carrier_mpsk_init (
    dp_carrier_mpsk_state_t * s,
    double bn,
    double zeta,
    double init_norm_freq,
    size_t tsamps,
    double bn_fll,
    int m
) 
```



Seeds the NCO at `init_norm_freq` and the loop integrator to the matching per-symbol frequency so de-rotation is correct from the first sample.




**Parameters:**


* `s` State to initialise. Must be non-NULL. 
* `bn` Loop noise bandwidth, normalised to the symbol rate. 
* `zeta` Damping factor (1.0 = critical; 0.707 usual). 
* `init_norm_freq` Seed carrier frequency, cycles/sample. 
* `tsamps` Samples per symbol (the integrate-and-dump period); 0 is taken as 1. 
* `bn_fll` FLL-assist bandwidth (0 = pure PLL). 
* `m` Constellation order M (2, 4, 8); not validated here.

Unguarded, as the by-value path: the caller checks (bn, zeta) with [**dp\_loop\_filter\_params\_ok()**](loop__filter__core_8h.md#function-dp_loop_filter_params_ok) first. Outside it the loop's gains go NaN (doppler#2103). 


        

<hr>



### function dp\_carrier\_mpsk\_reset 

_Re-seed the loop to its create-time frequency/phase; keep config._ 
```C++
void dp_carrier_mpsk_reset (
    dp_carrier_mpsk_state_t * state
) 
```



Returns the NCO to the seed carrier passed at construction, zeroes the integrate-and-dump accumulator, the FLL history, and the lock/error diagnostics, and re-primes the loop integrator to the matching per-symbol frequency — the exact state a fresh [**dp\_carrier\_mpsk\_create()**](carrier__mpsk__core_8h.md#function-dp_carrier_mpsk_create) leaves. The tuning (bn, zeta, bn\_fll, tsamps, m) is untouched. Call it at a capture boundary so a lock reached on one segment does not bias an unrelated next one.




**Parameters:**


* `state` Must be non-NULL. 
```C++
>>> import numpy as np
>>> from doppler.mpsk import mpsk_map
>>> from doppler.track import CarrierMpsk
>>> rng = np.random.default_rng(1)
>>> sig = np.repeat(
...     mpsk_map(rng.integers(0, 4, 100).astype(np.uint8), 4),
...                 16).astype(np.complex64)
>>> rx = (sig * np.exp(2j * np.pi * 0.003 * np.arange(len(sig)))
...       ).astype(np.complex64)
>>> c = CarrierMpsk(bn=0.04, zeta=0.707, init_norm_freq=0.0,
...                 tsamps=16, bn_fll=0.02, m=4)
>>> _ = c.steps(rx)
>>> round(c.norm_freq, 3)   # loop pulled onto the residual carrier
0.003
>>> c.reset()               # back to the create-time seed
>>> round(c.norm_freq, 3)
0.0
```
 




        

<hr>



### function dp\_carrier\_mpsk\_set\_bn 

_Retune bn, keeping zeta:_ [_**dp\_carrier\_mpsk\_configure()**_](carrier__mpsk__core_8h.md#function-dp_carrier_mpsk_configure) _'s refusal and status. As a writable property a refusal raises ValueError and the value stays put (doppler#1987)._
```C++
int dp_carrier_mpsk_set_bn (
    dp_carrier_mpsk_state_t * state,
    double val
) 
```





**Parameters:**


* `state` Must be non-NULL. 
* `val` New loop noise bandwidth, normalised to the symbol rate. 



**Returns:**

`DP_OK`, or `DP_ERR_INVALID` (nothing changed) for a value outside [**dp\_loop\_filter\_params\_ok()**](loop__filter__core_8h.md#function-dp_loop_filter_params_ok). 





        

<hr>



### function dp\_carrier\_mpsk\_set\_bn\_fll 

_Set the FLL-assist bandwidth, live; the loop estimate is kept._ 
```C++
int dp_carrier_mpsk_set_bn_fll (
    dp_carrier_mpsk_state_t * state,
    double val
) 
```



Re-derives the FLL gain as 4 \* `val`; 0 is a pure PLL. A value outside [**dp\_loop\_filter\_fll\_bn\_ok()**](loop__filter__core_8h.md#function-dp_loop_filter_fll_bn_ok) (negative, NaN, or one whose gain overflows) is refused and nothing changes.




**Parameters:**


* `state` Must be non-NULL. 
* `val` New FLL-assist bandwidth, normalised to the symbol rate. 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID when `val` is refused. 





        

<hr>



### function dp\_carrier\_mpsk\_set\_norm\_freq 

_Re-seed the loop at a new carrier frequency._ 
```C++
void dp_carrier_mpsk_set_norm_freq (
    dp_carrier_mpsk_state_t * state,
    double val
) 
```



Not a nudge: it replaces the create-time seed (so a later reset() returns here), resets the loop filter, re-primes its integrator to `val`, and clears the I&D accumulator, FLL history and lock/error diagnostics. Tuning (bn, zeta, bn\_fll, tsamps, m) is kept.




**Parameters:**


* `state` Must be non-NULL. 
* `val` New seed carrier frequency, cycles/sample. 




        

<hr>



### function dp\_carrier\_mpsk\_set\_state 

_Restore the full loop state (config and running) from_ `blob` _._
```C++
int dp_carrier_mpsk_set_state (
    dp_carrier_mpsk_state_t * state,
    const void * blob
) 
```





**Parameters:**


* `state` Must be non-NULL. 
* `blob` A blob produced by [**dp\_carrier\_mpsk\_get\_state()**](carrier__mpsk__core_8h.md#function-dp_carrier_mpsk_get_state). 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID if the envelope rejects (state then unchanged). 





        

<hr>



### function dp\_carrier\_mpsk\_state\_bytes 

_Serialized-state byte size._ 
```C++
size_t dp_carrier_mpsk_state_bytes (
    const dp_carrier_mpsk_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL (the size does not depend on it). 



**Returns:**

`sizeof(dp_state_hdr_t) + sizeof(dp_carrier_mpsk_state_t)`. 





        

<hr>



### function dp\_carrier\_mpsk\_steps 

_Track the residual carrier over a block, one prompt per symbol._ 
```C++
size_t dp_carrier_mpsk_steps (
    dp_carrier_mpsk_state_t * state,
    const float _Complex * x,
    size_t x_len,
    float _Complex * out,
    size_t max_out
) 
```



The block form of the inline wipeoff/update pair: for each input sample it de-rotates by the carrier NCO and accumulates the coherent integrate-and-dump; every `tsamps` samples it dumps the prompt, runs the decision-directed M-PSK discriminator (slice to the nearest constellation point, error `Im(P conj(ahat))/|P|`, plus the optional cross-product FLL assist), filters the error, and steers the NCO frequency and phase. Exactly one de-rotated prompt is emitted per completed symbol; a trailing partial symbol is carried in the accumulator to the next call, so a stream can be fed in blocks of any length with no seam.


The loop locks to one of `m` carrier phases — an M-fold ambiguity on the absolute constellation orientation. Resolve it downstream (differential demapping or a sync word); this call only recovers the carrier and returns the prompts. At `m` = 2 it is exactly the BPSK Costas loop.




**Parameters:**


* `state` Carrier loop state (mutated). Must be non-NULL. 
* `x` Input block, one complex baseband sample per element. 
* `x_len` Number of input samples. 
* `out` Prompt output buffer. Each prompt is the I&D sum divided by `tsamps` (the mean de-rotated sample). 
* `max_out` Capacity of `out`, in symbols. Symbols completed once it is full still steer the loop but are not written. 



**Returns:**

Number of prompts written: one per completed integrate-and-dump period, `(carried + x_len) / tsamps` where `carried` is the partial symbol held from the previous call, capped at `max_out`. From Python, the prompt array. 
```C++
>>> import numpy as np
>>> from doppler.mpsk import mpsk_map
>>> from doppler.track import CarrierMpsk
>>> rng = np.random.default_rng(0)
>>> sps = 16
>>> labels = rng.integers(0, 4, 400).astype(np.uint8)
>>> sig = np.repeat(mpsk_map(labels, 4), sps).astype(np.complex64)
>>> k = np.arange(len(sig))
>>> rx = (sig * np.exp(2j * np.pi * 0.002 * k)).astype(np.complex64)
>>> c = CarrierMpsk(bn=0.04, zeta=0.707, init_norm_freq=0.0,
...                 tsamps=sps, bn_fll=0.02, m=4)
>>> prompts = c.steps(rx)          # one prompt per symbol
>>> prompts.shape
(400,)
>>> round(c.norm_freq, 4)       # tracked the residual carrier 0.002
0.002
>>> round(c.lock_metric, 2)        # decision-aligned lock metric -> 1
1.0
```
 





        

<hr>



### function dp\_carrier\_mpsk\_steps\_max\_out 

_Output capacity hint for_ [_**dp\_carrier\_mpsk\_steps()**_](carrier__mpsk__core_8h.md#function-dp_carrier_mpsk_steps) _._
```C++
size_t dp_carrier_mpsk_steps_max_out (
    dp_carrier_mpsk_state_t * state
) 
```



steps() emits at most one prompt per input sample, so the binding sizes the buffer to the input length; this returns the "caller sizes it" sentinel.




**Parameters:**


* `state` Unused; may be any value. 



**Returns:**

Always 0. 





        

<hr>



### function dp\_carrier\_mpsk\_update 

_Per-symbol carrier update: decision discriminator -&gt; loop -&gt; NCO._ 
```C++
JM_FORCEINLINE  JM_HOT void dp_carrier_mpsk_update (
    dp_carrier_mpsk_state_t * s,
    float _Complex P
) 
```



Slices the prompt `P` to the nearest M-PSK point `ahat`, forms the decision-directed phase error `e = Im(P conj(ahat)) / |P|`, optionally runs a decision-directed cross-product FLL on the data-wiped prompts, filters, and steers the NCO frequency + a proportional phase nudge. Updates the lock metric (decision-aligned `Re(P conj(ahat))/|P|`) and last\_error. Inline.




**Parameters:**


* `s` Carrier loop state. Must be non-NULL. 
* `P` The dumped integrate-and-dump prompt for this symbol. 




        

<hr>



### function dp\_carrier\_mpsk\_wipeoff 

_Per-sample carrier wipe-off: de-rotate_ `x` _by the NCO, advance it._
```C++
JM_FORCEINLINE  JM_HOT float _Complex dp_carrier_mpsk_wipeoff (
    dp_carrier_mpsk_state_t * s,
    float _Complex x
) 
```



`x * conj(dp_lo_step(nco))` — strips the (tracked) carrier ahead of the matched-filter integrate-and-dump. Inline, zero call overhead.




**Parameters:**


* `s` Carrier loop state. Must be non-NULL. 
* `x` One input sample. 



**Returns:**

The de-rotated sample to feed the integrator. 





        

<hr>
## Macro Definition Documentation





### define DP\_CARRIER\_MPSK\_EPS 

_Guard added to \|P\| in the discriminator so a zero prompt cannot divide by zero (not tunable)._ 
```C++
#define DP_CARRIER_MPSK_EPS `1e-12f`
```




<hr>



### define DP\_CARRIER\_MPSK\_LOCK\_ALPHA 

_Per-symbol EMA weight of the decision-aligned lock metric (status diagnostic; ~10-symbol time constant)._ 
```C++
#define DP_CARRIER_MPSK_LOCK_ALPHA `0.1`
```




<hr>



### define DP\_CARRIER\_MPSK\_STATE\_MAGIC 

_Envelope magic ("CMPK") identifying a CarrierMpsk state blob._ 
```C++
#define DP_CARRIER_MPSK_STATE_MAGIC `DP_FOURCC ('C', 'M', 'P', 'K')`
```




<hr>



### define DP\_CARRIER\_MPSK\_STATE\_VERSION 

_Layout version of the CarrierMpsk state blob._ 
```C++
#define DP_CARRIER_MPSK_STATE_VERSION `1u`
```




<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/carrier_mpsk/carrier_mpsk_core.h`

