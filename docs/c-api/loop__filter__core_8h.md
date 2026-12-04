

# File loop\_filter\_core.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**loop\_filter**](dir_5a5f36bef1d931095e74791b275c008f.md) **>** [**loop\_filter\_core.h**](loop__filter__core_8h.md)

[Go to the source code of this file](loop__filter__core_8h_source.md)

_Second-order proportional-integral loop filter — the shared engine of every tracking loop (Costas/PLL, DLL, symbol timing)._ [More...](#detailed-description)

* `#include "doppler/clib_common.h"`
* `#include "doppler/dp_state.h"`
* `#include "doppler/jm_perf.h"`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_loop\_filter\_state\_t**](structdp__loop__filter__state__t.md) <br>_Second-order PI loop filter state (embeddable by value)._  |






















## Public Functions

| Type | Name |
| ---: | :--- |
|  int | [**dp\_loop\_filter\_configure**](#function-dp_loop_filter_configure) ([**dp\_loop\_filter\_state\_t**](structdp__loop__filter__state__t.md) \* state, double bn, double zeta, double t) <br>_Retune the loop gains_ `kp` _/_`ki` _for a new (bn, zeta, t) without disturbing the integrator._ |
|  [**dp\_loop\_filter\_state\_t**](structdp__loop__filter__state__t.md) \* | [**dp\_loop\_filter\_create**](#function-dp_loop_filter_create) (double bn, double zeta, double t) <br>_Create a second-order loop filter whose closed loop has noise bandwidth_ `bn` _, for a loop whose rest has unit gain._ |
|  double | [**dp\_loop\_filter\_delivered\_bandwidth**](#function-dp_loop_filter_delivered_bandwidth) (double bn, double zeta, double k, double delay) <br>_The noise bandwidth a loop of detector gain_ `k` _and a delay of_`delay` _updates delivers, from the discrete loop's own transfer function._ |
|  void | [**dp\_loop\_filter\_destroy**](#function-dp_loop_filter_destroy) ([**dp\_loop\_filter\_state\_t**](structdp__loop__filter__state__t.md) \* state) <br>_Destroy a loop\_filter instance and release all memory._  |
|  int | [**dp\_loop\_filter\_embedded\_ok**](#function-dp_loop_filter_embedded_ok) (const [**dp\_loop\_filter\_state\_t**](structdp__loop__filter__state__t.md) \* s) <br>_Whether a filter EMBEDDED by value is one its owner could hold: the all-zero struct of an embedding not yet seeded, or one_ [_**dp\_loop\_filter\_state\_ok()**_](loop__filter__core_8h.md#function-dp_loop_filter_state_ok) _accepts._ |
|  int | [**dp\_loop\_filter\_fll\_bn\_ok**](#function-dp_loop_filter_fll_bn_ok) (double bn\_fll) <br>_The domain of a first-order FLL-assist bandwidth:_ `bn_fll >= 0` _with a finite gain_`4 * bn_fll` _._ |
|  void | [**dp\_loop\_filter\_get\_state**](#function-dp_loop_filter_get_state) (const [**dp\_loop\_filter\_state\_t**](structdp__loop__filter__state__t.md) \* state, void \* blob) <br>_Serialize the loop state into_ `blob` _. Writes the whole struct: gains, integrator, bn, zeta and t._ |
|  void | [**dp\_loop\_filter\_init**](#function-dp_loop_filter_init) ([**dp\_loop\_filter\_state\_t**](structdp__loop__filter__state__t.md) \* state, double bn, double zeta, double t) <br>_Initialise a loop filter in place (no allocation)._  |
|  double | [**dp\_loop\_filter\_noise\_bandwidth**](#function-dp_loop_filter_noise_bandwidth) (const [**dp\_loop\_filter\_state\_t**](structdp__loop__filter__state__t.md) \* s, double k, double delay) <br>[_**dp\_loop\_filter\_delivered\_bandwidth()**_](loop__filter__core_8h.md#function-dp_loop_filter_delivered_bandwidth) _of THIS filter: its own_`bn` _and_`zeta` _, in_`bn` _'s own units._ |
|  int | [**dp\_loop\_filter\_params\_ok**](#function-dp_loop_filter_params_ok) (double bn, double zeta, double t) <br>_The domain the loop's gains are defined on:_ `bn >= 0` _,_`zeta > 0` _,_`t > 0` _, all three finite, and gains that come out finite._ |
|  void | [**dp\_loop\_filter\_reset**](#function-dp_loop_filter_reset) ([**dp\_loop\_filter\_state\_t**](structdp__loop__filter__state__t.md) \* state) <br>_Zero the integrator memory while keeping the configured gains._  |
|  int | [**dp\_loop\_filter\_set\_state**](#function-dp_loop_filter_set_state) ([**dp\_loop\_filter\_state\_t**](structdp__loop__filter__state__t.md) \* state, const void \* blob) <br>_Restore state; DP\_OK, or DP\_ERR\_INVALID if the blob is refused. The envelope (magic, version, endianness, size) is checked, then the payload is decoded into a temporary and accepted only when_ [_**dp\_loop\_filter\_state\_ok()**_](loop__filter__core_8h.md#function-dp_loop_filter_state_ok) _accepts it_ _the gains, bn, zeta and t that create() would refuse are refused (doppler#2641). The integrator is not checked: a NaN in it is garbage in (doppler#2128). An accepted payload is copied over the whole struct._ |
|  double | [**dp\_loop\_filter\_settle\_time**](#function-dp_loop_filter_settle_time) (double bn, double zeta, double eps) <br>_How long the loop takes to settle from a step: the last time the error of a unit phase step is larger than_ `eps` _._ |
|  size\_t | [**dp\_loop\_filter\_state\_bytes**](#function-dp_loop_filter_state_bytes) (const [**dp\_loop\_filter\_state\_t**](structdp__loop__filter__state__t.md) \* state) <br>_Serialized-state byte size._  |
|  int | [**dp\_loop\_filter\_state\_ok**](#function-dp_loop_filter_state_ok) (const [**dp\_loop\_filter\_state\_t**](structdp__loop__filter__state__t.md) \* s) <br>_Whether a stored filter is one a live filter could hold._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) [**JM\_HOT**](jm__perf_8h.md#define-jm_hot) double | [**dp\_loop\_filter\_step**](#function-dp_loop_filter_step) ([**dp\_loop\_filter\_state\_t**](structdp__loop__filter__state__t.md) \* state, double x) <br>_Advance the loop one update with error_ `x` _and return the control value the tracker should apply._ |
|  void | [**dp\_loop\_filter\_steps**](#function-dp_loop_filter_steps) ([**dp\_loop\_filter\_state\_t**](structdp__loop__filter__state__t.md) \* state, const double \* x, double \* out, size\_t n) <br>_Filter a whole block of loop errors, returning the control value for each update._  |
|  double | [**dp\_loop\_filter\_wn**](#function-dp_loop_filter_wn) (double bn, double zeta) <br>_Natural frequency implied by a loop bandwidth and damping._  |



























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_LOOP\_FILTER\_SETTLE\_EPS**](loop__filter__core_8h.md#define-dp_loop_filter_settle_eps)  `0.02`<br> |
| define  | [**LOOP\_FILTER\_STATE\_MAGIC**](loop__filter__core_8h.md#define-loop_filter_state_magic)  `[**DP\_FOURCC**](dp__state_8h.md#define-dp_fourcc)('L', 'P', 'F', 'L')`<br> |
| define  | [**LOOP\_FILTER\_STATE\_VERSION**](loop__filter__core_8h.md#define-loop_filter_state_version)  `1u`<br> |

## Detailed Description


An error `e` in, a control value out: `control = integ + kp*e`, with the integrator advancing `integ += ki*e`. The integrator therefore holds the running frequency/rate estimate; `kp*e` is the instantaneous (phase) nudge. Gains `kp` / `ki` come from a loop noise bandwidth, damping, and update period via the standard 2nd-order form ([**dp\_loop\_filter\_init()**](loop__filter__core_8h.md#function-dp_loop_filter_init)).


#### Keep &lt;tt&gt;bn \* t &lt;= 0.0112&lt;/tt&gt; and the bandwidth is the one you asked for



`bn` is the noise bandwidth of the CLOSED loop, in cycles per sample, and `t` is the update period in samples — so a loop ticking once per update has a bandwidth of `bn * t` cycles per update, and only that PRODUCT matters. Measured (`native/validation/loop_filter_noise_bw.c`), the delivered bandwidth is always slightly **wide**, never narrow, by a fractional excess with a closed form:  At `zeta` = 0.707 that is `bn*t <= 0.0112` for 1% and `<= 0.0552` for 5%; heavier damping is more forgiving (`0.0450` for 1% at zeta = 2.0). Every configuration shipped in this library sits inside the 1% figure. Being wide rather than narrow is the safe direction — a caller sizing jitter or settling off `bn` is conservative.


The promise holds only when the rest of the loop has unit gain, which this filter cannot see. What the caller must deliver, and what happens when it does not, is **the contract**, stated once on [**dp\_loop\_filter\_create()**](loop__filter__core_8h.md#function-dp_loop_filter_create) (and so on the Python class's docstring): the detector's slope at lock is 1, the actuator's gain is 1, and a gain K scales the bandwidth by `(4*K*zeta^2 + 1) / (4*zeta^2 + 1)`. See also docs/design/loop-filter.md section 3.


Settling follows from the same number: a step settles to +-5% within about 2.3 loop constants (`2.3/bn` updates) at zeta = 0.707, so the `5/bn` rule used throughout this library is comfortable rather than tight.


The state struct is **public** so a tracker can embed it by value (no heap) and drive it with [**dp\_loop\_filter\_init()**](loop__filter__core_8h.md#function-dp_loop_filter_init)/dp\_loop\_filter\_step() — e.g. a despreader keeps one for the carrier loop and one for the code loop. [**dp\_loop\_filter\_create()**](loop__filter__core_8h.md#function-dp_loop_filter_create) is the heap path used by the Python wrapper.


Lifecycle: `create -> (step / steps / configure / reset)* -> destroy`



```C++
dp_loop_filter_state_t *lf = dp_loop_filter_create(0.01, 0.707, 1.0);
double ctl = dp_loop_filter_step(lf, 0.25);   // integ += ki*e; ret integ+kp*e
dp_loop_filter_destroy(lf);
```
 



    
## Public Functions Documentation




### function dp\_loop\_filter\_configure 

_Retune the loop gains_ `kp` _/_`ki` _for a new (bn, zeta, t) without disturbing the integrator._
```C++
int dp_loop_filter_configure (
    dp_loop_filter_state_t * state,
    double bn,
    double zeta,
    double t
) 
```



Recomputes the proportional and integral gains from the standard 2nd-order form but leaves `integ` untouched, so a loop can be widened for fast acquisition and then narrowed for steady-state tracking while holding its accumulated frequency/rate estimate — the retune preserves lock.


A (bn, zeta, t) outside [**dp\_loop\_filter\_params\_ok()**](loop__filter__core_8h.md#function-dp_loop_filter_params_ok) is refused and changes nothing: a NaN gave gains that never recover, and a negative bn could zero the denominator (doppler#2103).




**Parameters:**


* `state` Must be non-NULL. 
* `bn` Loop noise bandwidth, normalized cycles/sample (&gt;= 0). 
* `zeta` Damping factor (typically 0.707). 
* `t` Update period in samples (&gt; 0). 



**Returns:**

`DP_OK`, or `DP_ERR_INVALID` outside [**dp\_loop\_filter\_params\_ok()**](loop__filter__core_8h.md#function-dp_loop_filter_params_ok).



```C++
>>> from doppler.track import LoopFilter
>>> lf = LoopFilter(bn=0.01, zeta=0.707, t=1.0)
>>> _ = lf.step(1.0)
>>> before = round(lf.integ, 6)
>>> lf.configure(0.05, 0.707, 1.0)   # widen the loop, keep lock
>>> round(lf.integ, 6) == before     # integrator preserved
True
>>> round(lf.kp, 6)                  # proportional gain rose
0.124728
```
 


        

<hr>



### function dp\_loop\_filter\_create 

_Create a second-order loop filter whose closed loop has noise bandwidth_ `bn` _, for a loop whose rest has unit gain._
```C++
dp_loop_filter_state_t * dp_loop_filter_create (
    double bn,
    double zeta,
    double t
) 
```



#### The contract



The closed loop's noise bandwidth is `bn` cycles per sample, a fixed function of `kp` and `ki`, provided the rest of the loop has unit gain. The filter cannot see the rest of the loop, so each of these is the caller's to deliver, and each is checkable:



* The error detector's slope at lock is 1 per unit of the filter's error input, open loop and noise free. The filter takes the error in the unit the control is applied in, per update: the product of the detector's slope and the actuator's gain, in the units they are given, is 1. A detector that returns radians and an oscillator that takes cycles need the factor of 2\*pi once, after the filter (as Costas converts the control to cycles per sample), never inside the loop gain and never twice.
* The actuator applies the control with unit gain, once per update, `t` samples apart.
* The loop is tracking, inside the detector's linear region.
* The error reaches the filter and the control reaches the actuator within the same update: no extra delay (every update of delay widens the loop; docs/design/loop-filter.md sections 11 and 12).




A loop gain K other than 1 (the detector's slope times the actuator's gain) scales the natural frequency and the damping each by the square root of K, so the noise bandwidth becomes `(4*K*zeta^2 + 1) / (4*zeta^2 + 1)` times `bn`: 5/3 at K = 2 and 3 at K = 4 for zeta = 0.707, and 2/3 at K = 0.5. A detector whose slope is 2 is the first instance found (doppler#3224). A detector whose slope is not 1, or rides on signal level or SNR, is scaled to unit slope before the filter, by dividing by its own slope; a slope that rides on level makes the bandwidth ride on level.


Held by `native/validation/loop_filter_noise_bw.c` (the promise), `test_loop_filter_contract.py` (the gain formula, and these sentences on every face) and test\_loop\_detector\_contract.py (the callers' side).



#### Arguments



This is the untrusted boundary — the Python constructor passes a caller's arbitrary doubles here — so unlike [**dp\_loop\_filter\_init()**](loop__filter__core_8h.md#function-dp_loop_filter_init) it **rejects** anything outside the declared domain rather than computing gains from it. `bn = 0` is inside the domain and is accepted: it means a deliberately frozen loop.




**Parameters:**


* `bn` Loop noise bandwidth, normalized cycles/sample, of the closed loop given a unit-slope detector (see the contract); &gt;= 0 and finite (default 0.01). 
* `zeta` Damping factor; &gt; 0 and finite (default 0.707). 
* `t` Update period in samples; &gt; 0 and finite (default 1.0). 



**Returns:**

Heap-allocated state, or NULL if any argument is outside the domain above or on allocation failure. The Python binding turns the former into a `ValueError`. 




**Note:**

Caller must call [**dp\_loop\_filter\_destroy()**](loop__filter__core_8h.md#function-dp_loop_filter_destroy) when done. 






        

<hr>



### function dp\_loop\_filter\_delivered\_bandwidth 

_The noise bandwidth a loop of detector gain_ `k` _and a delay of_`delay` _updates delivers, from the discrete loop's own transfer function._
```C++
double dp_loop_filter_delivered_bandwidth (
    double bn,
    double zeta,
    double k,
    double delay
) 
```



The loop is the filter of [**dp\_loop\_filter\_init()**](loop__filter__core_8h.md#function-dp_loop_filter_init) (with `t = 1`: `bn` is normalized to the UPDATE rate), a detector whose small-signal slope is `k` (the nominal gain is 1), an oscillator that integrates the control, and a delay of `delay` updates between the oscillator and the detector. With `u = exp(-j 2 pi f)`, the filter's gains `kp`, `ki`,  At `k = 1`, `delay = 0` this is the number loop\_filter\_noise\_bw.c checks against the loop's own impulse response (Parseval), and it exceeds `bn` by the fractional `16 zeta^2 / (4 zeta^2 + 1)^2 * bn`. A smaller `k` narrows the loop: at `zeta = 0.707` the continuous-loop closed form is `Bn / bn = (2 k + 1) / 3`. A fractional `delay` enters as the phase factor `u^delay` (magnitude 1): it is not a simulable half-update delay, it is the loop's response to one.


What it assumes: the loop is stable (it is, for the gains of any `bn*t` this library builds, up to `k` of a few and `delay` of a few updates), and linear. A loop the detector's slope makes nonlinear has no single `k:` [**dp\_loop\_bn\_twin()**](measure__core_8h.md#function-dp_loop_bn_twin) measures what such a loop delivers.


The integral is a trapezoid on `ceil (100 / bn)` points (at least 4096), so the grid resolves the loop's own bandwidth and the answer is exact to better than 1e-6 of itself.




**Parameters:**


* `bn` Loop noise bandwidth, normalized cycles/update, &gt; 0. 
* `zeta` Damping factor, &gt; 0. 
* `k` Detector slope (1 = nominal), &gt; 0. 
* `delay` Delay in updates, &gt;= 0. 



**Returns:**

The delivered one-sided noise bandwidth, cycles/update; NaN for an argument outside the domain. 





        

<hr>



### function dp\_loop\_filter\_destroy 

_Destroy a loop\_filter instance and release all memory._ 
```C++
void dp_loop_filter_destroy (
    dp_loop_filter_state_t * state
) 
```





**Parameters:**


* `state` May be NULL. 




        

<hr>



### function dp\_loop\_filter\_embedded\_ok 

_Whether a filter EMBEDDED by value is one its owner could hold: the all-zero struct of an embedding not yet seeded, or one_ [_**dp\_loop\_filter\_state\_ok()**_](loop__filter__core_8h.md#function-dp_loop_filter_state_ok) _accepts._
```C++
int dp_loop_filter_embedded_ok (
    const dp_loop_filter_state_t * s
) 
```



A composition that holds a loop filter by value holds it all-zero until its init runs (a receiver keeps its Costas loops that way until it seeds them), and its blob carries them zeroed; that state round-trips, so a composition's restore must not refuse it. [**dp\_loop\_filter\_state\_ok()**](loop__filter__core_8h.md#function-dp_loop_filter_state_ok) alone does (a zero interval is outside the domain) and stays the predicate for a standalone filter, which create() never leaves zero. Anything else still has to match its own bn, zeta and t, so a forged NaN or infinite gain is refused.




**Parameters:**


* `s` The embedded filter. 



**Returns:**

1 if `s` is all-zero or [**dp\_loop\_filter\_state\_ok()**](loop__filter__core_8h.md#function-dp_loop_filter_state_ok), 0 otherwise. 





        

<hr>



### function dp\_loop\_filter\_fll\_bn\_ok 

_The domain of a first-order FLL-assist bandwidth:_ `bn_fll >= 0` _with a finite gain_`4 * bn_fll` _._
```C++
int dp_loop_filter_fll_bn_ok (
    double bn_fll
) 
```



The FLL assist Costas and CarrierMpsk run beside their PLL has one gain, `k_fll = 4 * bn_fll`, and `0` means "pure PLL". A negative or NaN value would silently disable the assist while the getter reports it, and an infinite one drives the loop integrator to inf/NaN, so both objects' create() and set\_bn\_fll() refuse outside this predicate (doppler#2646).




**Parameters:**


* `bn_fll` FLL-assist bandwidth, normalized to the symbol rate. 



**Returns:**

1 inside the domain, 0 outside it (a NaN is outside). 





        

<hr>



### function dp\_loop\_filter\_get\_state 

_Serialize the loop state into_ `blob` _. Writes the whole struct: gains, integrator, bn, zeta and t._
```C++
void dp_loop_filter_get_state (
    const dp_loop_filter_state_t * state,
    void * blob
) 
```





**Parameters:**


* `state` Filter state. Must be non-NULL. 
* `blob` At least [**dp\_loop\_filter\_state\_bytes()**](loop__filter__core_8h.md#function-dp_loop_filter_state_bytes) bytes. 




        

<hr>



### function dp\_loop\_filter\_init 

_Initialise a loop filter in place (no allocation)._ 
```C++
void dp_loop_filter_init (
    dp_loop_filter_state_t * state,
    double bn,
    double zeta,
    double t
) 
```



Computes `kp` / `ki` from the loop noise bandwidth `bn` (normalized, cycles/sample), damping `zeta`, and update period `t` (samples), and stores `bn` / `zeta` / `t`. Does **not** touch `integ`, so it doubles as a reconfigure that preserves lock. Use this for a `dp_loop_filter_state_t` embedded by value; [**dp\_loop\_filter\_create()**](loop__filter__core_8h.md#function-dp_loop_filter_create) is calloc + [**dp\_loop\_filter\_init()**](loop__filter__core_8h.md#function-dp_loop_filter_init).


**Arguments are NOT validated here, on purpose.** This is the by-value path taken by the objects that embed a filter, all of which validate upstream; [**dp\_loop\_filter\_create()**](loop__filter__core_8h.md#function-dp_loop_filter_create) is the boundary that faces an untrusted caller and it rejects the same domain this documents. Passing `t = 0` here yields `kp = ki = 0` — a loop that never moves — and a non-finite argument yields NaN gains that never recover.




**Parameters:**


* `state` Must be non-NULL. 
* `bn` Loop noise bandwidth, normalized cycles/sample (&gt;= 0). 
* `zeta` Damping factor (typically 0.707), &gt; 0. 
* `t` Update period in samples (&gt; 0). 




        

<hr>



### function dp\_loop\_filter\_noise\_bandwidth 

[_**dp\_loop\_filter\_delivered\_bandwidth()**_](loop__filter__core_8h.md#function-dp_loop_filter_delivered_bandwidth) _of THIS filter: its own_`bn` _and_`zeta` _, in_`bn` _'s own units._
```C++
double dp_loop_filter_noise_bandwidth (
    const dp_loop_filter_state_t * s,
    double k,
    double delay
) 
```



The loop is the one the state describes (update period `t`): the answer is the delivered one-sided noise bandwidth in cycles per SAMPLE, the unit of `bn`, so at `k = 1`, `delay = 0` it is a little above `s->bn`. One line over the free function; there is no second copy of the formula.



```C++
>>> from doppler.track import LoopFilter
>>> lf = LoopFilter(bn=0.005, zeta=0.707, t=1.0)
>>> round(lf.noise_bandwidth() / 0.005, 3)   # a little wider than bn
1.004
>>> round(lf.noise_bandwidth(k=0.8), 6)      # a detector at 0.8 of nominal
0.004348
```





**Parameters:**


* `s` The filter. Non-NULL. 
* `k` Detector slope (1 = nominal), &gt; 0. 
* `delay` Delay in updates, &gt;= 0. 



**Returns:**

The delivered noise bandwidth, cycles/sample; NaN outside the domain. 





        

<hr>



### function dp\_loop\_filter\_params\_ok 

_The domain the loop's gains are defined on:_ `bn >= 0` _,_`zeta > 0` _,_`t > 0` _, all three finite, and gains that come out finite._
```C++
int dp_loop_filter_params_ok (
    double bn,
    double zeta,
    double t
) 
```



The ONE predicate. [**dp\_loop\_filter\_create()**](loop__filter__core_8h.md#function-dp_loop_filter_create) and [**dp\_loop\_filter\_configure()**](loop__filter__core_8h.md#function-dp_loop_filter_configure) refuse outside it, and an embedder that takes these numbers from a caller calls it before the unguarded [**dp\_loop\_filter\_init()**](loop__filter__core_8h.md#function-dp_loop_filter_init): a non-finite argument there yields NaN gains that never recover, a negative `bn` with `zeta >= 1` can drive the gains' denominator through zero, and a finite `bn` past ~7e153 at `t = 1` overflows the gains to NaN. It checks the gains init would write, from the same formula. The Dll, the Despreader's two loops, ratesync, the MPSK receiver, Costas, SymbolSync, CarrierMpsk and CarrierNda call it (doppler#2103, #2112).




**Parameters:**


* `bn` Loop noise bandwidth, normalized. 
* `zeta` Damping factor. 
* `t` Update period, in samples. 



**Returns:**

1 inside the domain, 0 outside it (a NaN is outside). 





        

<hr>



### function dp\_loop\_filter\_reset 

_Zero the integrator memory while keeping the configured gains._ 
```C++
void dp_loop_filter_reset (
    dp_loop_filter_state_t * state
) 
```



Clears the accumulated frequency/rate estimate (`integ`) back to zero but leaves `kp` / `ki` as configured, so the loop reacquires from a clean slate at its current bandwidth — the right thing when a tracker drops lock and must restart, without re-deriving gains.




**Parameters:**


* `state` Must be non-NULL.


```C++
>>> from doppler.track import LoopFilter
>>> lf = LoopFilter(bn=0.02, zeta=0.707, t=1.0)
>>> for _ in range(10):
...     _ = lf.step(1.0)             # ramp the integrator
>>> round(lf.integ, 6)
0.013849
>>> lf.reset()
>>> lf.integ                          # integrator cleared, gains kept
0.0
```
 


        

<hr>



### function dp\_loop\_filter\_set\_state 

_Restore state; DP\_OK, or DP\_ERR\_INVALID if the blob is refused. The envelope (magic, version, endianness, size) is checked, then the payload is decoded into a temporary and accepted only when_ [_**dp\_loop\_filter\_state\_ok()**_](loop__filter__core_8h.md#function-dp_loop_filter_state_ok) _accepts it_ _the gains, bn, zeta and t that create() would refuse are refused (doppler#2641). The integrator is not checked: a NaN in it is garbage in (doppler#2128). An accepted payload is copied over the whole struct._
```C++
int dp_loop_filter_set_state (
    dp_loop_filter_state_t * state,
    const void * blob
) 
```





**Parameters:**


* `state` Filter state to overwrite. Must be non-NULL. 
* `blob` Blob from [**dp\_loop\_filter\_get\_state()**](loop__filter__core_8h.md#function-dp_loop_filter_get_state). 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID on an envelope mismatch or a payload [**dp\_loop\_filter\_state\_ok()**](loop__filter__core_8h.md#function-dp_loop_filter_state_ok) refuses (and `state` is unchanged). 





        

<hr>



### function dp\_loop\_filter\_settle\_time 

_How long the loop takes to settle from a step: the last time the error of a unit phase step is larger than_ `eps` _._
```C++
double dp_loop_filter_settle_time (
    double bn,
    double zeta,
    double eps
) 
```



The loop this filter closes is second order, and its error after a phase step of 1 is known in closed form. With `wn` from [**dp\_loop\_filter\_wn()**](loop__filter__core_8h.md#function-dp_loop_filter_wn), below critical damping it is `exp(-zeta*wn*t) * cos(wd*t + asin(zeta)) / sqrt(1 - zeta^2)`, `wd = wn*sqrt(1 - zeta^2)`; at `zeta = 1` it is `(1 - wn*t) * exp(-wn*t)`; above, it is the difference of two decaying exponentials. This returns the last time that error's magnitude equals `eps:` from then on it stays under. It is exact for the continuous loop, so it holds for the filter where `bn*t` is small (the same condition the bandwidth itself holds under, at the top of this file).


The answer scales as `1/bn`. At `zeta = 0.707` and `eps = 0.02` it is `2.59/bn`, and at `eps = 0.001` it is `4.91/bn`, which is where the `5/bn` rule of thumb sits. Read in the reciprocal of `bn's` units: a `bn` normalized to the symbol rate gives symbols.


What it does not know: it is the loop's linear response, so the start must be inside the detector's monotone range, and a detector whose slope is `K` and not 1 runs the loop at `K` times this decay rate. A frequency offset at the start adds its own transient, which this does not count.



```C++
#include <doppler/loop_filter/loop_filter_core.h>
#include <stdio.h>

int
main (void)
{
  printf ("%.1f\n", dp_loop_filter_settle_time (0.005, 0.707, 0.02));
  printf ("%.1f\n", dp_loop_filter_settle_time (0.005, 1.0, 0.02));
  return 0;
}
```





**Parameters:**


* `bn` Loop noise bandwidth, normalized. 
* `zeta` Damping factor. 
* `eps` The error called settled, as a fraction of the step; DP\_LOOP\_FILTER\_SETTLE\_EPS is the library's. 



**Returns:**

The settling time, in the reciprocal of `bn's` units; 0 for `eps >= 1`; infinity for a loop that never settles (`bn <= 0`, `zeta <= 0`, `eps <= 0`, or a NaN). 





        

<hr>



### function dp\_loop\_filter\_state\_bytes 

_Serialized-state byte size._ 
```C++
size_t dp_loop_filter_state_bytes (
    const dp_loop_filter_state_t * state
) 
```





**Parameters:**


* `state` Filter state (unused: the size is fixed). 



**Returns:**

sizeof(dp\_state\_hdr\_t) + sizeof(dp\_loop\_filter\_state\_t). 





        

<hr>



### function dp\_loop\_filter\_state\_ok 

_Whether a stored filter is one a live filter could hold._ 
```C++
int dp_loop_filter_state_ok (
    const dp_loop_filter_state_t * s
) 
```



For restoring a serialized filter, whose gains are taken verbatim rather than recomputed. The filter must be in the domain at its OWN bn, zeta and t ([**dp\_loop\_filter\_params\_ok()**](loop__filter__core_8h.md#function-dp_loop_filter_params_ok)), and carry gains that match the one gains body at that bn, zeta and t to a relative tolerance of 1e-9. The tolerance lets a blob written by another compiler restore; a forged NaN, infinite or absurd gain is refused.




**Parameters:**


* `s` The stored filter. 



**Returns:**

1 if it is one a live filter could hold, 0 otherwise. 





        

<hr>



### function dp\_loop\_filter\_step 

_Advance the loop one update with error_ `x` _and return the control value the tracker should apply._
```C++
JM_FORCEINLINE  JM_HOT double dp_loop_filter_step (
    dp_loop_filter_state_t * state,
    double x
) 
```



The PI recurrence is `integ += ki*x; control = integ + kp*x`: the integrator accumulates the running frequency/rate estimate while the proportional term `kp*x` is the instantaneous phase nudge.


Fed a constant error with nothing closing the loop, the integrator — and therefore the control — **ramps without bound**; measured at 1.84x between updates 200 and 400 at `bn = 0.02`. That is the accumulation working, not a defect, and it is what pulls a Costas/DLL/timing loop into lock once the loop IS closed, because a converging loop is one whose error is being driven to zero by the correction. Convergence is a property of the closed loop; this function is one term in it.




**Parameters:**


* `state` Must be non-NULL. 
* `x` Loop error (discriminator output) for this update. 



**Returns:**

Control value `integ+kp*x` to drive the NCO / interpolator.



```C++
>>> from doppler.track import LoopFilter
>>> lf = LoopFilter(bn=0.02, zeta=0.707, t=1.0)
>>> round(lf.step(1.0), 6)   # unit error: control = ki + kp
0.05331
>>> round(lf.integ, 6)       # integrator now holds ki
0.001385
```
 


        

<hr>



### function dp\_loop\_filter\_steps 

_Filter a whole block of loop errors, returning the control value for each update._ 
```C++
void dp_loop_filter_steps (
    dp_loop_filter_state_t * state,
    const double * x,
    double * out,
    size_t n
) 
```



Equivalent to calling [**dp\_loop\_filter\_step()**](loop__filter__core_8h.md#function-dp_loop_filter_step) once per element of `x` in order, carrying the integrator across the block, so the loop's memory and lock state persist from one call to the next. This is the block path used to run a captured error sequence through the filter in one shot — a plain per-element loop, not a vectorized one: the recurrence is sequential, so each update depends on the one before it.




**Parameters:**


* `state` Component state (mutated across the block). 
* `x` Loop-error array, one discriminator sample per update. 
* `out` Control-value array (length &gt;= n; may alias `x`). 
* `n` Number of updates.


```C++
>>> import numpy as np
>>> from doppler.track import LoopFilter
>>> lf = LoopFilter(bn=0.05, zeta=0.707, t=1.0)
>>> ctl = lf.steps(np.full(50, 0.1))   # constant error into the loop
>>> round(float(ctl[0]), 4)            # first control nudge
0.0133
>>> round(float(ctl[-1]), 4)           # open loop: ramping
0.0541
```
 


        

<hr>



### function dp\_loop\_filter\_wn 

_Natural frequency implied by a loop bandwidth and damping._ 
```C++
double dp_loop_filter_wn (
    double bn,
    double zeta
) 
```



`wn = 8*zeta*bn / (4*zeta^2 + 1)`, which at `zeta = 0.707` is `1.8857*bn`. In the same units as `bn:` pass a `bn` normalised to the symbol rate and `wn` is per symbol; pass one normalised to the sample rate and it is per sample.


Public because it is the number every closed form about this loop is written in, and callers were re-deriving it rather than asking. The steady-state phase lag under a frequency RAMP of `r` (cycles per unit time squared) is `2*pi*r / wn^2` — the only one of the two standard disturbances that a type-2 loop does NOT null, and therefore the one a measurement can check a gain against. A frequency STEP is nulled regardless of gain, so it cannot.


The formula had five copies (this file, the loop's own C test, a validation harness, an example and a validation script) and no home; a gain error that moved `wn` would have had to be found five times.


Unguarded, like [**dp\_loop\_filter\_init()**](loop__filter__core_8h.md#function-dp_loop_filter_init) and for the same reason: this is the trusting path, and [**dp\_loop\_filter\_create()**](loop__filter__core_8h.md#function-dp_loop_filter_create) is the boundary that rejects the domain. `zeta = 0` divides by zero here exactly as it always has.




**Parameters:**


* `bn` Loop noise bandwidth, normalized (&gt;= 0). 
* `zeta` Damping factor (typically 0.707), &gt; 0. 



**Returns:**

The natural frequency, in `bn's` units. 





        

<hr>
## Macro Definition Documentation





### define DP\_LOOP\_FILTER\_SETTLE\_EPS 

```C++
#define DP_LOOP_FILTER_SETTLE_EPS `0.02`
```



The residual a loop is called settled at: the 2% settling-time convention of second-order systems. What the library's objects pass to [**dp\_loop\_filter\_settle\_time()**](loop__filter__core_8h.md#function-dp_loop_filter_settle_time) for their own `settle_time`. 


        

<hr>



### define LOOP\_FILTER\_STATE\_MAGIC 

```C++
#define LOOP_FILTER_STATE_MAGIC `DP_FOURCC ('L', 'P', 'F', 'L')`
```



State-blob magic ("LPFL") checked by [**dp\_loop\_filter\_set\_state()**](loop__filter__core_8h.md#function-dp_loop_filter_set_state). 


        

<hr>



### define LOOP\_FILTER\_STATE\_VERSION 

```C++
#define LOOP_FILTER_STATE_VERSION `1u`
```



State-blob layout version; bumped whenever the struct layout changes. 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/loop_filter/loop_filter_core.h`

