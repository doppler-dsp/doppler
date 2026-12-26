

# File state\_filter\_core.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**state\_filter**](dir_f99952e39f9637fbb70decda0be42187.md) **>** [**state\_filter\_core.h**](state__filter__core_8h.md)

[Go to the source code of this file](state__filter__core_8h_source.md)

_A filter over an explicit state vector (the frequency estimate and its rate): the fixed-gain third-order tracking loop._ [More...](#detailed-description)

* `#include "doppler/clib_common.h"`
* `#include "doppler/dp_state.h"`
* `#include <stdbool.h>`
* `#include "doppler/jm_perf.h"`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_state\_filter\_margins\_t**](structdp__state__filter__margins__t.md) <br>_How far a loop is from losing stability, from_ [_**dp\_state\_filter\_loop\_margins()**_](state__filter__core_8h.md#function-dp_state_filter_loop_margins) _._ |
| struct | [**dp\_state\_filter\_state\_t**](structdp__state__filter__state__t.md) <br>_Third-order tracking-loop filter state (embeddable by value)._  |






















## Public Functions

| Type | Name |
| ---: | :--- |
|  double | [**dp\_state\_filter\_bandwidth**](#function-dp_state_filter_bandwidth) (const [**dp\_state\_filter\_state\_t**](structdp__state__filter__state__t.md) \* state, double delay, double gain) <br>_This filter's exact delivered noise bandwidth at a detector delay and loop gain._  |
|  double | [**dp\_state\_filter\_coast**](#function-dp_state_filter_coast) ([**dp\_state\_filter\_state\_t**](structdp__state__filter__state__t.md) \* state) <br>_Advance the filter one update without a measurement, on the marked estimate, and return the control value: the frequency alone._  |
|  double | [**dp\_state\_filter\_coast\_lag**](#function-dp_state_filter_coast_lag) (const [**dp\_state\_filter\_state\_t**](structdp__state__filter__state__t.md) \* state, double j, size\_t n) <br>_The frequency error a coast ends with when the rate itself changes._  |
|  double | [**dp\_state\_filter\_coast\_noise**](#function-dp_state_filter_coast_noise) (const [**dp\_state\_filter\_state\_t**](structdp__state__filter__state__t.md) \* state, double s, size\_t n, double s\_d, size\_t d) <br>_The rms frequency error a coast ends with, from detector noise._  |
|  int | [**dp\_state\_filter\_configure**](#function-dp_state_filter_configure) ([**dp\_state\_filter\_state\_t**](structdp__state__filter__state__t.md) \* state, double bn, double t) <br>_Retune the gains for a new_ `(bn, t)` _without disturbing the frequency and rate estimates._ |
|  [**dp\_state\_filter\_state\_t**](structdp__state__filter__state__t.md) \* | [**dp\_state\_filter\_create**](#function-dp_state_filter_create) (double bn, double t) <br>_Create a state filter, validating its arguments. The binding calls_ [_**dp\_state\_filter\_create\_why()**_](state__filter__core_8h.md#function-dp_state_filter_create_why) _, which also says why it refused._ |
|  [**dp\_state\_filter\_state\_t**](structdp__state__filter__state__t.md) \* | [**dp\_state\_filter\_create\_why**](#function-dp_state_filter_create_why) (double bn, double t, const char \*\* why) <br>_Create a third-order state filter whose closed loop has noise bandwidth_ `bn` _, for a loop whose rest has unit gain: the one constructor the Python class_`StateFilter` _calls._ |
|  void | [**dp\_state\_filter\_destroy**](#function-dp_state_filter_destroy) ([**dp\_state\_filter\_state\_t**](structdp__state__filter__state__t.md) \* state) <br>_Destroy a state filter and release all memory._  |
|  void | [**dp\_state\_filter\_get\_state**](#function-dp_state_filter_get_state) (const [**dp\_state\_filter\_state\_t**](structdp__state__filter__state__t.md) \* state, void \* blob) <br>_Serialize the filter into_ `blob:` _gains, estimates, bn, t, the rate's average and the mark._ |
|  void | [**dp\_state\_filter\_init**](#function-dp_state_filter_init) ([**dp\_state\_filter\_state\_t**](structdp__state__filter__state__t.md) \* state, double bn, double t) <br>_Initialise a filter in place (no allocation)._  |
|  double | [**dp\_state\_filter\_loop\_bandwidth**](#function-dp_state_filter_loop_bandwidth) (int order, double kp, double ki, double kr, double delay, double gain) <br>_The exact delivered noise bandwidth of that loop, in cycles per update:_ `Bn = (1/2) * sum h[n]^2` _of its impulse response. The phase is the oscillator's at the detector instant, the phase the error is formed from; the phase just after the proportional step of the same update has a smaller sum of squares (design page section 11.1, which gives the ratio)._ |
|  [**dp\_state\_filter\_margins\_t**](structdp__state__filter__margins__t.md) | [**dp\_state\_filter\_loop\_margins**](#function-dp_state_filter_loop_margins) (int order, double kp, double ki, double kr, double delay) <br>_The gain, phase and delay margins of that loop at its nominal gain._  |
|  double | [**dp\_state\_filter\_loop\_settle\_time**](#function-dp_state_filter_loop_settle_time) (int order, double kp, double ki, double kr, double delay, double eps) <br>_How long that loop takes to settle from a phase step._  |
|  int | [**dp\_state\_filter\_loop\_stable**](#function-dp_state_filter_loop_stable) (int order, double kp, double ki, double kr, double delay, double gain) <br>_Whether a loop of this order with these gains is stable._  |
|  [**dp\_state\_filter\_margins\_t**](structdp__state__filter__margins__t.md) | [**dp\_state\_filter\_margins**](#function-dp_state_filter_margins) (const [**dp\_state\_filter\_state\_t**](structdp__state__filter__state__t.md) \* state, double delay) <br>_This filter's gain, phase and delay margins at a detector delay._  |
|  void | [**dp\_state\_filter\_mark**](#function-dp_state_filter_mark) ([**dp\_state\_filter\_state\_t**](structdp__state__filter__state__t.md) \* state) <br>_Trust the present estimate: a later coast runs on it._  |
|  int | [**dp\_state\_filter\_params\_ok**](#function-dp_state_filter_params_ok) (double bn, double t) <br>_The domain the loop is defined on:_ `bn >= 0` _,_`t > 0` _, both finite, and_`bn*t` _zero or between DP\_STATE\_FILTER\_BNT\_MIN and DP\_STATE\_FILTER\_BNT\_MAX._ |
|  const char \* | [**dp\_state\_filter\_params\_why**](#function-dp_state_filter_params_why) (double bn, double t) <br>_The reason (_ `bn` _,_`t` _) is outside the domain, naming the argument, or NULL when it is inside._ |
|  void | [**dp\_state\_filter\_reset**](#function-dp_state_filter_reset) ([**dp\_state\_filter\_state\_t**](structdp__state__filter__state__t.md) \* state) <br>_Zero the frequency and rate estimates and the mark, keeping the gains and the averaging time:_ [_**dp\_state\_filter\_seed()**_](state__filter__core_8h.md#function-dp_state_filter_seed) _with zeros._ |
|  void | [**dp\_state\_filter\_seed**](#function-dp_state_filter_seed) ([**dp\_state\_filter\_state\_t**](structdp__state__filter__state__t.md) \* state, double integ, double rate) <br>_Start the filter on a known frequency and rate._  |
|  int | [**dp\_state\_filter\_set\_rate\_average**](#function-dp_state_filter_set_rate_average) ([**dp\_state\_filter\_state\_t**](structdp__state__filter__state__t.md) \* state, double t\_avg) <br>_Set the time the held rate is averaged over._  |
|  int | [**dp\_state\_filter\_set\_state**](#function-dp_state_filter_set_state) ([**dp\_state\_filter\_state\_t**](structdp__state__filter__state__t.md) \* state, const void \* blob) <br>_Restore state; DP\_OK, or DP\_ERR\_INVALID if the blob is refused. The envelope is checked, the flavor word must be 0, and the payload is decoded into a temporary and accepted only when_ [_**dp\_state\_filter\_state\_ok()**_](state__filter__core_8h.md#function-dp_state_filter_state_ok) _accepts it. The estimates are not checked: a NaN in them is garbage in. A refused blob leaves_`state` _unchanged._ |
|  double | [**dp\_state\_filter\_settle\_time**](#function-dp_state_filter_settle_time) (const [**dp\_state\_filter\_state\_t**](structdp__state__filter__state__t.md) \* state, double delay, double eps) <br>_How long this filter's loop takes to settle from a phase step, in samples._  |
|  bool | [**dp\_state\_filter\_stable**](#function-dp_state_filter_stable) (const [**dp\_state\_filter\_state\_t**](structdp__state__filter__state__t.md) \* state, double delay, double gain) <br>_Whether this filter is stable at a detector delay and loop gain._  |
|  size\_t | [**dp\_state\_filter\_state\_bytes**](#function-dp_state_filter_state_bytes) (const [**dp\_state\_filter\_state\_t**](structdp__state__filter__state__t.md) \* state) <br>_Serialized-state byte size._  |
|  int | [**dp\_state\_filter\_state\_ok**](#function-dp_state_filter_state_ok) (const [**dp\_state\_filter\_state\_t**](structdp__state__filter__state__t.md) \* s) <br>_Whether a stored filter is one a live filter could hold._  |
|  double | [**dp\_state\_filter\_steady\_error**](#function-dp_state_filter_steady_error) (int order, double ki, double kr, int input\_order, double x) <br>_The steady phase error of a loop of this order to a polynomial input, from the final-value theorem on the discrete loop._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) [**JM\_HOT**](jm__perf_8h.md#define-jm_hot) double | [**dp\_state\_filter\_step**](#function-dp_state_filter_step) ([**dp\_state\_filter\_state\_t**](structdp__state__filter__state__t.md) \* state, double x) <br>_Advance the loop one update with error_ `x` _and return the control value the tracker should apply._ |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) [**JM\_HOT**](jm__perf_8h.md#define-jm_hot) double | [**dp\_state\_filter\_step\_held**](#function-dp_state_filter_step_held) ([**dp\_state\_filter\_state\_t**](structdp__state__filter__state__t.md) \* state, double x) <br>_Advance the loop one update with error_ `x` _and the rate held._ |
|  void | [**dp\_state\_filter\_steps**](#function-dp_state_filter_steps) ([**dp\_state\_filter\_state\_t**](structdp__state__filter__state__t.md) \* state, const double \* x, double \* out, size\_t n) <br>_Filter a block of loop errors, one control value per update._  |
|  void | [**dp\_state\_filter\_to\_mark**](#function-dp_state_filter_to_mark) ([**dp\_state\_filter\_state\_t**](structdp__state__filter__state__t.md) \* state) <br>_Put the filter back on its mark, where that is now. It is not an update._  |



























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_STATE\_FILTER\_BNT\_MAX**](state__filter__core_8h.md#define-dp_state_filter_bnt_max)  `0.12`<br>_See DP\_STATE\_FILTER\_K\_MIN._  |
| define  | [**DP\_STATE\_FILTER\_BNT\_MIN**](state__filter__core_8h.md#define-dp_state_filter_bnt_min)  `1e-30`<br>_The smallest nonzero_ `bn*t` _the filter accepts._ |
| define  | [**DP\_STATE\_FILTER\_DELAY\_LIMIT**](state__filter__core_8h.md#define-dp_state_filter_delay_limit)  `4.0`<br>_The largest detector delay, in updates, the exact functions take._  |
| define  | [**DP\_STATE\_FILTER\_DELAY\_MAX**](state__filter__core_8h.md#define-dp_state_filter_delay_max)  `2.0`<br>_See DP\_STATE\_FILTER\_K\_MIN._  |
| define  | [**DP\_STATE\_FILTER\_K\_MAX**](state__filter__core_8h.md#define-dp_state_filter_k_max)  `2.0`<br>_See DP\_STATE\_FILTER\_K\_MIN._  |
| define  | [**DP\_STATE\_FILTER\_K\_MIN**](state__filter__core_8h.md#define-dp_state_filter_k_min)  `0.5`<br>_The stability rectangle the automatic case is good for._  |
| define  | [**DP\_STATE\_FILTER\_SETTLE\_MAX**](state__filter__core_8h.md#define-dp_state_filter_settle_max)  `1e6`<br>_The most updates_ [_**dp\_state\_filter\_loop\_settle\_time()**_](state__filter__core_8h.md#function-dp_state_filter_loop_settle_time) _follows a loop for._ |
| define  | [**DP\_STATE\_FILTER\_SHAPE\_A**](state__filter__core_8h.md#define-dp_state_filter_shape_a)  `2.0`<br>_The shape of the loop: the analog prototype is_ `s^3 + B*w0*s^2 + A*w0^2*s + w0^3` _._ |
| define  | [**DP\_STATE\_FILTER\_SHAPE\_B**](state__filter__core_8h.md#define-dp_state_filter_shape_b)  `2.0`<br>_See DP\_STATE\_FILTER\_SHAPE\_A._  |
| define  | [**DP\_STATE\_FILTER\_STATE\_MAGIC**](state__filter__core_8h.md#define-dp_state_filter_state_magic)  `[**DP\_FOURCC**](dp__state_8h.md#define-dp_fourcc) ('S', 'F', 'L', 'T')`<br> |
| define  | [**DP\_STATE\_FILTER\_STATE\_VERSION**](state__filter__core_8h.md#define-dp_state_filter_state_version)  `3u /\* v3: the average's start \*/`<br> |

## Detailed Description


An error `e` in, a control value out, with two accumulators in cascade:  so `F(z) = kp + ki/(1 - z^-1) + kr/(1 - z^-1)^2`. `integ` keeps the meaning it has in [**dp\_loop\_filter\_state\_t**](structdp__loop__filter__state__t.md) (the running frequency estimate, in the caller's control units per update); `rate` is its slope, in the same units per update. A loop with this filter has no steady phase error on a frequency ramp, where the second-order loop's error is `r/ki`.


#### The caller gives &lt;tt&gt;bn&lt;/tt&gt; and &lt;tt&gt;t&lt;/tt&gt;, and gets a stable loop



The three gains come from a loop noise bandwidth `bn` (cycles per sample) and an update period `t` (samples), with no other coefficient to pick. The loop's shape is fixed: the analog prototype `s^3 + b*w0*s^2 + a*w0^2*s + w0^3` with `DP_STATE_FILTER_SHAPE_A` and `DP_STATE_FILTER_SHAPE_B` (a Butterworth placement) has the gains `kp = b*th`, `ki = a*th^2`, `kr = th^3`. The scale `th` is SOLVED so that the exact noise bandwidth of the discrete loop equals `bn*t`: the delivered bandwidth is the one asked for at a detector delay of zero, with no excess to correct for. The derivation is docs/design/loop-filter.md section 11.1.



#### What it needs of the rest of the loop



Like the second-order filter, the promise assumes a unit-gain loop: the contract is stated on [**dp\_state\_filter\_create\_why()**](state__filter__core_8h.md#function-dp_state_filter_create_why) (and so on the Python class's docstring) and in docs/design/loop-filter.md section 3. A third-order loop is CONDITIONALLY stable in the loop gain `K` (the discriminator slope times the oscillator gain): it needs `K` above a lower edge near `1/(a*b)` of nominal, and the sampled loop has an upper edge that falls with the detector's delay. [**dp\_state\_filter\_create()**](state__filter__core_8h.md#function-dp_state_filter_create) accepts a `bn*t` up to DP\_STATE\_FILTER\_BNT\_MAX, the largest for which the loop is stable at every gain from DP\_STATE\_FILTER\_K\_MIN to DP\_STATE\_FILTER\_K\_MAX and every detector delay up to DP\_STATE\_FILTER\_DELAY\_MAX updates. The object cannot see the gain or the delay: a discriminator whose slope is below the lower edge breaks the loop with no error reported. [**dp\_state\_filter\_stable()**](state__filter__core_8h.md#function-dp_state_filter_stable) and [**dp\_state\_filter\_bandwidth()**](state__filter__core_8h.md#function-dp_state_filter_bandwidth) answer for a gain and delay you know.



#### A signal that goes away: mark and coast



The filter also carries a second estimate, the MARK: the last one its owner trusted. It advances with every update, so it is always that estimate brought up to now, and nobody counts updates:  The updates are the filter's clock, so the owner calls exactly one of step, step\_held and coast each update. [**dp\_state\_filter\_coast()**](state__filter__core_8h.md#function-dp_state_filter_coast) says what one call too few or too many does. The rate a coast runs on can be averaged ([**dp\_state\_filter\_set\_rate\_average()**](state__filter__core_8h.md#function-dp_state_filter_set_rate_average)), and [**dp\_state\_filter\_coast\_noise()**](state__filter__core_8h.md#function-dp_state_filter_coast_noise) and [**dp\_state\_filter\_coast\_lag()**](state__filter__core_8h.md#function-dp_state_filter_coast_lag) give the error a coast ends with. The derivation is docs/design/loop-filter.md section 16.


The state struct is public so a tracker can embed it by value, as with [**dp\_loop\_filter\_state\_t**](structdp__loop__filter__state__t.md), and drive it with [**dp\_state\_filter\_init()**](state__filter__core_8h.md#function-dp_state_filter_init) and the inline [**dp\_state\_filter\_step()**](state__filter__core_8h.md#function-dp_state_filter_step).


Lifecycle: `create -> (step / steps / mark / coast / seed / configure / reset)* -> destroy`



```C++
dp_state_filter_state_t *sf = dp_state_filter_create(0.01, 1.0);
double ctl = dp_state_filter_step(sf, 0.25);
dp_state_filter_destroy(sf);
```
 



    
## Public Functions Documentation




### function dp\_state\_filter\_bandwidth 

_This filter's exact delivered noise bandwidth at a detector delay and loop gain._ 
```C++
double dp_state_filter_bandwidth (
    const dp_state_filter_state_t * state,
    double delay,
    double gain
) 
```





**Parameters:**


* `state` Must be non-NULL. 
* `delay` Detector delay in updates. 
* `gain` Loop gain as a multiple of nominal. 



**Returns:**

Cycles per update, or NaN if not stable there. 




**See also:** [**dp\_state\_filter\_loop\_bandwidth()**](state__filter__core_8h.md#function-dp_state_filter_loop_bandwidth)

```C++
>>> from doppler.track import StateFilter
>>> sf = StateFilter(bn=0.03, t=1.0)
>>> round(sf.bandwidth(), 6)           # delay 0: the bandwidth asked for
0.03
>>> round(sf.bandwidth(delay=1.0), 6)  # one update of detector delay
0.032646
>>> sf.bandwidth(gain=0.05)            # unstable: no bandwidth
nan
```
 


        

<hr>



### function dp\_state\_filter\_coast 

_Advance the filter one update without a measurement, on the marked estimate, and return the control value: the frequency alone._ 
```C++
double dp_state_filter_coast (
    dp_state_filter_state_t * state
) 
```



It is [**dp\_state\_filter\_step()**](state__filter__core_8h.md#function-dp_state_filter_step) with an error of zero, taken from the marked estimate, so it follows a constant rate exactly. Whatever steps ran since the mark are discarded, from the rate's average too, which goes on from where the mark left it; and a second coast starts where an unbroken one would be. Repeat it for as long as the signal is away; the next step ends it and carries on from the frequency it reached.


Exactly one of step, step\_held and coast belongs to each update. The filter cannot see a broken count. An update with none leaves the live and the marked frequency one `rate` and one `held_rate` short. An update with both advances the mark twice, so it is one `held_rate` ahead, and the live estimate is what the later of the two calls made of it.




**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

Control value: the marked frequency at this update.



```C++
>>> from doppler.track import StateFilter
>>> sf = StateFilter(bn=0.05, t=1.0)
>>> sf.seed(0.0, 0.5)
>>> sf.coast(), sf.coast()
(0.5, 1.0)
>>> _ = sf.step(3.0)                   # an update on noise, not marked
>>> sf.coast()                         # as if it had coasted throughout
2.0
```
 


        

<hr>



### function dp\_state\_filter\_coast\_lag 

_The frequency error a coast ends with when the rate itself changes._ 
```C++
double dp_state_filter_coast_lag (
    const dp_state_filter_state_t * state,
    double j,
    size_t n
) 
```



A rate that changes by `j` every update leaves the settled estimate behind by a fixed amount, and the coast adds what the held rate misses: `j * (kp/kr + n*(ki/kr + (1-g)/g) + n*(n+1)/2)`, with `g` the average's weight. It is exact, and 0 on a constant rate.




**Parameters:**


* `state` Must be non-NULL; its gains and averaging time are used. 
* `j` Change of the rate per update. 
* `n` Updates since the mark. 



**Returns:**

The frequency the input has while the control is applied, less the control, in control units per update; infinite, with the sign of `j`, for a frozen loop.



```C++
>>> from doppler.track import StateFilter
>>> sf = StateFilter(bn=0.01, t=1.0)
>>> sf.coast_lag(0.0, 900)             # a constant rate is followed
0.0
```
 


        

<hr>



### function dp\_state\_filter\_coast\_noise 

_The rms frequency error a coast ends with, from detector noise._ 
```C++
double dp_state_filter_coast_noise (
    const dp_state_filter_state_t * state,
    double s,
    size_t n,
    double s_d,
    size_t d
) 
```



Exact for this filter in a loop of unit gain and no delay whose detector error is white: the covariance of the settled discrete loop, carried through the updates given. The loop has run on a signal long enough for itself and the average to settle, then `d` updates on noise alone before the mark (a lock flag falls after the signal does), then `n` updates after it. It costs one Lyapunov solve and a loop over `d:` a sizing call, not one for every update.




**Parameters:**


* `state` Must be non-NULL; its gains and averaging time are used. 
* `s` Rms of the detector's error an update, on the signal. 
* `n` Updates since the mark. 
* `s_d` Rms of the detector's error an update, on noise alone. 
* `d` Updates on noise alone before the mark; 0 for none. 



**Returns:**

Rms error of the frequency, control units per update, or NaN where the settled loop has none (a frozen loop).



```C++
>>> from doppler.track import StateFilter
>>> sf = StateFilter(bn=0.01, t=1.0)
>>> raw = sf.coast_noise(0.1, 900)
>>> sf.set_rate_average(900.0)
>>> sf.coast_noise(0.1, 900) < raw / 4 # averaging the rate pays
True
```
 


        

<hr>



### function dp\_state\_filter\_configure 

_Retune the gains for a new_ `(bn, t)` _without disturbing the frequency and rate estimates._
```C++
int dp_state_filter_configure (
    dp_state_filter_state_t * state,
    double bn,
    double t
) 
```



As [**dp\_loop\_filter\_configure()**](loop__filter__core_8h.md#function-dp_loop_filter_configure) does for the second-order filter: widen to acquire, narrow to track, holding the estimates, the mark and the averaging time. A `(bn, t)` outside [**dp\_state\_filter\_params\_ok()**](state__filter__core_8h.md#function-dp_state_filter_params_ok) is refused and changes nothing. The rates are per update: after a change of `t` the owner seeds them again.




**Parameters:**


* `state` Must be non-NULL. 
* `bn` Loop noise bandwidth, normalized cycles/sample. 
* `t` Update period in samples. 



**Returns:**

`DP_OK`, or `DP_ERR_INVALID` outside the domain.



```C++
>>> from doppler.track import StateFilter
>>> sf = StateFilter(bn=0.01, t=1.0)
>>> _ = sf.step(1.0)
>>> before = sf.rate
>>> sf.configure(0.05, 1.0)            # widen the loop, keep lock
>>> sf.rate == before                  # the estimates are preserved
True
>>> round(sf.kp, 6)                    # the gains rose
0.111058
```
 


        

<hr>



### function dp\_state\_filter\_create 

_Create a state filter, validating its arguments. The binding calls_ [_**dp\_state\_filter\_create\_why()**_](state__filter__core_8h.md#function-dp_state_filter_create_why) _, which also says why it refused._
```C++
dp_state_filter_state_t * dp_state_filter_create (
    double bn,
    double t
) 
```





**Parameters:**


* `bn` Loop noise bandwidth, normalized cycles/sample; &gt;= 0 (default 0.01). `bn = 0` is a deliberately frozen loop. 
* `t` Update period in samples; &gt; 0 (default 1.0). 



**Returns:**

Heap-allocated state, or NULL if `(bn, t)` is outside [**dp\_state\_filter\_params\_ok()**](state__filter__core_8h.md#function-dp_state_filter_params_ok) or on allocation failure. 




**Note:**

Caller must call [**dp\_state\_filter\_destroy()**](state__filter__core_8h.md#function-dp_state_filter_destroy) when done. 





        

<hr>



### function dp\_state\_filter\_create\_why 

_Create a third-order state filter whose closed loop has noise bandwidth_ `bn` _, for a loop whose rest has unit gain: the one constructor the Python class_`StateFilter` _calls._
```C++
dp_state_filter_state_t * dp_state_filter_create_why (
    double bn,
    double t,
    const char ** why
) 
```



#### The contract



The closed loop's noise bandwidth is `bn` cycles per sample, a fixed function of `kp`, `ki` and `kr`, provided the rest of the loop has unit gain. The filter cannot see the rest of the loop, so each of these is the caller's to deliver, and each is checkable:



* The error detector's slope at lock is 1 per unit of the filter's error input, open loop and noise free, in the unit the control is applied in per update; the radians-to-cycles factor, where the oscillator takes cycles, is applied once after the filter, never inside the loop gain.
* The actuator applies the control with unit gain, once per update, `t` samples apart.
* The loop is tracking, inside the detector's linear region.
* The error reaches the filter and the control the actuator within the same update: the delivered bandwidth is the one asked for at a delay of zero.




A loop gain K other than 1 changes the delivered bandwidth, and this third-order loop is also stable only for K above a lower edge near `1/(a*b)` of nominal and below an upper edge that falls with the delay (docs/design/loop-filter.md section 12), so a detector slope below that edge breaks the loop with no error reported. The second-order closed form `(4*K*zeta^2 + 1) / (4*zeta^2 + 1)` does not apply to it. A detector whose slope is not 1, or rides on signal level or SNR, is scaled to unit slope before the filter; a slope that rides on level makes the bandwidth ride on level.


Held by the state filter's own tests for the promise, `test_loop_filter_contract.py` for these sentences on every face, and the test\_loop\_detector\_contract.py for the callers' side.



#### Arguments





**Parameters:**


* `bn` Loop noise bandwidth, normalized cycles/sample, of the closed loop given a unit-slope detector (see the contract); &gt;= 0 (default 0.01). `bn = 0` is a deliberately frozen loop. 
* `t` Update period in samples; &gt; 0 (default 1.0). 
* `why` Where the refusal's sentence goes, naming the argument it refused ([**dp\_state\_filter\_params\_why()**](state__filter__core_8h.md#function-dp_state_filter_params_why)); set to NULL when the filter is built. May be NULL. 



**Returns:**

Heap-allocated state, or NULL (with `why` set) outside the domain or on allocation failure. 




**Note:**

Caller must call [**dp\_state\_filter\_destroy()**](state__filter__core_8h.md#function-dp_state_filter_destroy) when done.



```C++
>>> from doppler.track import StateFilter
>>> sf = StateFilter(bn=0.01, t=1.0)
>>> round(sf.kp, 6), round(sf.ki, 6)   # the gains follow from bn and t
(0.023622, 0.000279)
>>> sf.integ, sf.rate                  # both estimates start at zero
(0.0, 0.0)
>>> StateFilter(bn=0.5)                # bn*t past the stability bound
Traceback (most recent call last):
    ...
ValueError: bn*t is above the largest the filter accepts, the bound the third-order loop is stable to
```
 



        

<hr>



### function dp\_state\_filter\_destroy 

_Destroy a state filter and release all memory._ 
```C++
void dp_state_filter_destroy (
    dp_state_filter_state_t * state
) 
```





**Parameters:**


* `state` May be NULL. 




        

<hr>



### function dp\_state\_filter\_get\_state 

_Serialize the filter into_ `blob:` _gains, estimates, bn, t, the rate's average and the mark._
```C++
void dp_state_filter_get_state (
    const dp_state_filter_state_t * state,
    void * blob
) 
```





**Parameters:**


* `state` Filter state. Must be non-NULL. 
* `blob` At least [**dp\_state\_filter\_state\_bytes()**](state__filter__core_8h.md#function-dp_state_filter_state_bytes) bytes. 




        

<hr>



### function dp\_state\_filter\_init 

_Initialise a filter in place (no allocation)._ 
```C++
void dp_state_filter_init (
    dp_state_filter_state_t * state,
    double bn,
    double t
) 
```



Computes the gains for `bn` and `t` and stores both, with no averaging of the held rate ([**dp\_state\_filter\_set\_rate\_average()**](state__filter__core_8h.md#function-dp_state_filter_set_rate_average) asks for it, and [**dp\_state\_filter\_configure()**](state__filter__core_8h.md#function-dp_state_filter_configure) keeps it). Does **not** touch the estimates: `integ`, `rate`, their average and the mark. A filter built in place starts them with [**dp\_state\_filter\_seed()**](state__filter__core_8h.md#function-dp_state_filter_seed). Arguments are NOT validated here, on purpose, as in [**dp\_loop\_filter\_init()**](loop__filter__core_8h.md#function-dp_loop_filter_init): the embedder checks [**dp\_state\_filter\_params\_ok()**](state__filter__core_8h.md#function-dp_state_filter_params_ok) first. An argument outside it gives gains no stability claim is made for (past DP\_STATE\_FILTER\_BNT\_MAX the corner of the rectangle goes unstable, but only well past it: the exact bound is about 0.1248).




**Parameters:**


* `state` Must be non-NULL. 
* `bn` Loop noise bandwidth, normalized cycles/sample. 
* `t` Update period in samples. 




        

<hr>



### function dp\_state\_filter\_loop\_bandwidth 

_The exact delivered noise bandwidth of that loop, in cycles per update:_ `Bn = (1/2) * sum h[n]^2` _of its impulse response. The phase is the oscillator's at the detector instant, the phase the error is formed from; the phase just after the proportional step of the same update has a smaller sum of squares (design page section 11.1, which gives the ratio)._
```C++
double dp_state_filter_loop_bandwidth (
    int order,
    double kp,
    double ki,
    double kr,
    double delay,
    double gain
) 
```



Solved exactly (a discrete Lyapunov equation), not summed. For order 2 at `delay = 0` and `gain = 1` it equals `(2 kp^2 + (2 + kp) ki) / (2 kp (4 - 2 kp - ki))`. The delay and gain model are those of [**dp\_state\_filter\_loop\_stable()**](state__filter__core_8h.md#function-dp_state_filter_loop_stable). The solve is on the loop's own state space, where a slow loop is a matrix near the identity, so it holds a relative accuracy near 1e-10 for gains of a loop of `bn*t` down to 1e-6; it is not claimed below that.




**Parameters:**


* `order` 2 or 3. 
* `kp` Proportional gain. 
* `ki` Frequency-path gain. 
* `kr` Rate-path gain (order 3). 
* `delay` Detector delay in updates, from 0 to DP\_STATE\_FILTER\_DELAY\_LIMIT. 
* `gain` Loop gain as a multiple of nominal, &gt; 0. 



**Returns:**

The bandwidth, or NaN if the loop is not stable there or an argument is outside its domain. 





        

<hr>



### function dp\_state\_filter\_loop\_margins 

_The gain, phase and delay margins of that loop at its nominal gain._ 
```C++
dp_state_filter_margins_t dp_state_filter_loop_margins (
    int order,
    double kp,
    double ki,
    double kr,
    double delay
) 
```



The loop is stable for every loop gain between `gain_low` and `gain_high`, and on neither edge. A pole can only cross the unit circle at a gain where the open loop reads exactly -1 there, which is a root of a polynomial in `sin^2(w/2)`; the function finds every root in the band, so no gain is skipped as one on a grid could be. The edges are exact for the delay model of [**dp\_state\_filter\_loop\_stable()**](state__filter__core_8h.md#function-dp_state_filter_loop_stable).


A third-order loop always has a lower edge: near `z = 1` its open loop goes as `kr/(z-1)^3`, so at a small enough gain two of the three poles there are outside the circle, whatever the gains are. A second-order loop with no delay has none.


**Which delay to ask about.** A detector that averages the phase over an update, with a control spread over the next one, is exactly `delay = 0.5`. So is a moving average of two updates. A longer moving average of `m` updates is `delay = (m-1)/2` only nearly: at `bn*t` from 0.001 to 0.04 and `m` from 3 to 9 the lower edge is right to 0.5 %, and the upper edge reads 27 % to 36 % under the true one, so an answer inside it is safe.




**Parameters:**


* `order` 2 or 3. 
* `kp` Proportional gain. 
* `ki` Frequency-path gain. 
* `kr` Rate-path gain (order 3). 
* `delay` Detector delay in updates, from 0 to DP\_STATE\_FILTER\_DELAY\_LIMIT. 



**Returns:**

The margins, or NaN in every field if the loop is not stable at a gain of 1 or an argument is outside its domain. 





        

<hr>



### function dp\_state\_filter\_loop\_settle\_time 

_How long that loop takes to settle from a phase step._ 
```C++
double dp_state_filter_loop_settle_time (
    int order,
    double kp,
    double ki,
    double kr,
    double delay,
    double eps
) 
```



The number of updates after which the phase error of a unit phase step stays at or under `eps`, from the step. It is read off the loop's own response, update by update, so it holds at every gain and delay [**dp\_state\_filter\_loop\_stable()**](state__filter__core_8h.md#function-dp_state_filter_loop_stable) has a verdict on. A loop slower than `kp = 1e-3`, or a delay past DP\_STATE\_FILTER\_DELAY\_LIMIT, is answered on longer updates, as many at once as brings it back inside: the response of a slow loop depends on the product of its gains and the time alone, and the answer is then within 0.1 % for `eps` up to 0.2.


A loop that has not settled in DP\_STATE\_FILTER\_SETTLE\_MAX updates (longer ones where it is answered on those) is answered infinity, so the call is short for every loop. It takes a loop all but at its stability edge.


It is the linear loop's answer. The step has to be inside the detector's linear range, and time spent slipping or pulling in from a frequency error comes on top.




**Parameters:**


* `order` 2 or 3. 
* `kp` Proportional gain. 
* `ki` Frequency-path gain. 
* `kr` Rate-path gain (order 3). 
* `delay` Detector delay in updates, &gt;= 0. 
* `eps` The error called settled, as a fraction of the step, &gt; 0. 



**Returns:**

The updates; 0 for `eps >= 1`; infinity for a loop that does not settle (not stable, or frozen), or not within DP\_STATE\_FILTER\_SETTLE\_MAX updates, or an argument outside its domain. 





        

<hr>



### function dp\_state\_filter\_loop\_stable 

_Whether a loop of this order with these gains is stable._ 
```C++
int dp_state_filter_loop_stable (
    int order,
    double kp,
    double ki,
    double kr,
    double delay,
    double gain
) 
```



The exact test on the characteristic polynomial of the discrete loop of docs/design/loop-filter.md section 11.1: a unit detector, the filter, an oscillator that accumulates the control, a detector delay of `delay` updates, and a loop gain of `gain` times nominal. The one function for both orders: `order` 2 is [**dp\_loop\_filter\_state\_t**](structdp__loop__filter__state__t.md)'s recurrence (`kr` is ignored), `order` 3 this object's.


At an integer `delay` the delay is a real transport delay and the answer is exact. Between integers the model is linear interpolation of the detector's error between the two nearest updates, which low-passes the detector, a different model from a pure fractional delay, whose stability this function does not state; the rectangle's claim is exact at integer delays and holds under this model between them. A detector that averages the phase over an update is this model at a delay of 0.5; [**dp\_state\_filter\_loop\_margins()**](state__filter__core_8h.md#function-dp_state_filter_loop_margins) says how near a longer average is to it.


The test is whether the sum `P = sum_k A^k b b^T (A^T)^k` converges (below), which is stability only when the loop's state is driven (the pair (A, b) is controllable): `P` is then the solution of the loop's Lyapunov equation, and it exists exactly when every pole is inside the unit circle. Where the state is not driven, the answer is 0: a gain at zero leaves a state undriven or marginal, so the frozen loop (`bn = 0`, every gain zero), an order-3 loop with `kr = 0` and an order-2 loop with `ki = 0` (a pole-zero cancellation at `z = 1`) all read as not stable, and [**dp\_state\_filter\_loop\_bandwidth()**](state__filter__core_8h.md#function-dp_state_filter_loop_bandwidth) is NaN for them.


Both answers come from one computation in `double` on every platform: the loop's state matrix `A` is balanced by a power-of-two diagonal similarity and then squared repeatedly while `P = sum_k A^k b b^T (A^T)^k` accumulates by `P <- P + A P A^T`, `A <- A A`. Each term of the sum is positive semidefinite, so the sum cannot lose definiteness by cancellation (an individual entry may be negative); the bandwidth is `(d^2 + c P c^T) / 2` of that `P`.


The decision rule is exact: after each pass the largest absolute entry of the balanced `A^(2^j)` is read. Below 1e-12 the loop is stable and the sum is complete (every later term is under 1e-24 of the last). Non-finite or above 1e150 the loop is not stable, and the function returns 0 there, before overflow can make any entry NaN. After 64 passes without either, the loop is not stable (a pole at radius `1 - delta` is decided in about `log2 (40/delta)` passes, so the cap reaches `delta` near 1e-17). A pole within about 1e-12 of the unit circle is within rounding of it, and the answer there is not guaranteed either way; a marginal loop (a gain at zero, a pole at `z = 1`) never goes to zero and reads as not stable.


What the tests run, and what they do not: the exact bandwidth at delay 0 and loop gain 1 against the bandwidth asked for, from `bn*t` 1e-6 to DP\_STATE\_FILTER\_BNT\_MAX (1203 cells, within 1e-9; not claimed below 1e-6, which is above DP\_STATE\_FILTER\_BNT\_MIN); the verdict and the bandwidth against a simulation of the real step at one design loop (`bn*t` 0.03) for delays 0, 0.5, 1, 1.25, 2 and 3 and loop gains 1, 0.7 and 1.6; loops built at a known radius either side of 1 (1e-6 and 1e-9); and gains off the design manifold (a Kalman filter's gains while its covariance converges, `bn*t` 1e-3 to 0.08) against a simulation of the loop's own state recursion. The full sweep (every `bn*t` from the floor to the bound, delays 0 to 4, loop gains 0.5 to 2) is not run.




**Parameters:**


* `order` 2 or 3. 
* `kp` Proportional gain. 
* `ki` Frequency-path gain. 
* `kr` Rate-path gain (order 3). 
* `delay` Detector delay in updates, from 0 to DP\_STATE\_FILTER\_DELAY\_LIMIT. 
* `gain` Loop gain as a multiple of nominal, &gt; 0. 



**Returns:**

1 if every pole is strictly inside the unit circle, 0 if not, if the loop is not controllable, or if an argument is outside its domain. 





        

<hr>



### function dp\_state\_filter\_margins 

_This filter's gain, phase and delay margins at a detector delay._ 
```C++
dp_state_filter_margins_t dp_state_filter_margins (
    const dp_state_filter_state_t * state,
    double delay
) 
```





**Parameters:**


* `state` Must be non-NULL. 
* `delay` Detector delay in updates, from 0 to DP\_STATE\_FILTER\_DELAY\_LIMIT. 



**Returns:**

The margins, or NaN in every field if the loop is not stable there. 




**See also:** [**dp\_state\_filter\_loop\_margins()**](state__filter__core_8h.md#function-dp_state_filter_loop_margins)

```C++
>>> from doppler.track import StateFilter
>>> sf = StateFilter(bn=0.01, t=1.0)
>>> m = sf.margins(delay=0.5)          # averaged over an update
>>> round(m.gain_low, 3), round(m.gain_high, 1)
(0.25, 83.7)
>>> round(m.phase_deg, 1), round(m.delay, 1)
(59.3, 43.2)
```
 


        

<hr>



### function dp\_state\_filter\_mark 

_Trust the present estimate: a later coast runs on it._ 
```C++
void dp_state_filter_mark (
    dp_state_filter_state_t * state
) 
```



Holds the frequency and the averaged rate, with the weight a new rate has in that average. Call it after the step whose estimate is good. It is not an update: it does not advance the filter.




**Parameters:**


* `state` Must be non-NULL.


```C++
>>> from doppler.track import StateFilter
>>> sf = StateFilter(bn=0.05, t=1.0)
>>> _ = sf.step(1.0)
>>> sf.mark()
>>> (sf.held_integ, sf.held_rate) == (sf.integ, sf.rate)
True
>>> _ = sf.step(5.0)                   # noise: never marked
>>> sf.held_integ == sf.integ
False
```
 


        

<hr>



### function dp\_state\_filter\_params\_ok 

_The domain the loop is defined on:_ `bn >= 0` _,_`t > 0` _, both finite, and_`bn*t` _zero or between DP\_STATE\_FILTER\_BNT\_MIN and DP\_STATE\_FILTER\_BNT\_MAX._
```C++
int dp_state_filter_params_ok (
    double bn,
    double t
) 
```



The ONE predicate; [**dp\_state\_filter\_create()**](state__filter__core_8h.md#function-dp_state_filter_create) and [**dp\_state\_filter\_configure()**](state__filter__core_8h.md#function-dp_state_filter_configure) refuse outside it, and an embedder that takes these numbers from a caller calls it before the unguarded [**dp\_state\_filter\_init()**](state__filter__core_8h.md#function-dp_state_filter_init).




**Parameters:**


* `bn` Loop noise bandwidth, normalized cycles/sample. 
* `t` Update period, in samples. 



**Returns:**

1 inside the domain, 0 outside it (a NaN is outside). 





        

<hr>



### function dp\_state\_filter\_params\_why 

_The reason (_ `bn` _,_`t` _) is outside the domain, naming the argument, or NULL when it is inside._
```C++
const char * dp_state_filter_params_why (
    double bn,
    double t
) 
```



The same predicate as [**dp\_state\_filter\_params\_ok()**](state__filter__core_8h.md#function-dp_state_filter_params_ok), with a sentence for the first condition that fails: `t` not positive and finite, `bn` NaN, `bn` negative, `bn` infinite, or `bn*t` under the floor or over the bound. The strings are static.




**Parameters:**


* `bn` Loop noise bandwidth. 
* `t` Update period in samples. 



**Returns:**

A static sentence, or NULL if the pair is inside the domain. 





        

<hr>



### function dp\_state\_filter\_reset 

_Zero the frequency and rate estimates and the mark, keeping the gains and the averaging time:_ [_**dp\_state\_filter\_seed()**_](state__filter__core_8h.md#function-dp_state_filter_seed) _with zeros._
```C++
void dp_state_filter_reset (
    dp_state_filter_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL.


```C++
>>> from doppler.track import StateFilter
>>> sf = StateFilter(bn=0.02, t=1.0)
>>> for _ in range(10):
...     _ = sf.step(1.0)               # open loop: both estimates ramp
>>> round(sf.integ, 6), round(sf.rate, 6)
(0.011506, 0.000126)
>>> sf.reset()
>>> sf.integ, sf.rate                  # cleared, gains kept
(0.0, 0.0)
```
 


        

<hr>



### function dp\_state\_filter\_seed 

_Start the filter on a known frequency and rate._ 
```C++
void dp_state_filter_seed (
    dp_state_filter_state_t * state,
    double integ,
    double rate
) 
```



Sets the estimates, the rate's average and the mark, so a coast before the first [**dp\_state\_filter\_mark()**](state__filter__core_8h.md#function-dp_state_filter_mark) runs on the seed. `integ` is the frequency at the last update: the next step or coast adds `rate` to it. Writing `integ` or `rate` directly moves the live estimate only.


The average starts over: `rate` is what a coast runs on until the first step, and no part of the average after it.




**Parameters:**


* `state` Must be non-NULL. 
* `integ` Frequency, control units per update. 
* `rate` Its slope, control units per update per update (R Hz/s at an update period of T seconds is `R * T^2`).


```C++
>>> from doppler.track import StateFilter
>>> sf = StateFilter(bn=0.01, t=1.0)
>>> sf.seed(0.5, 0.25)
>>> sf.coast(), sf.coast()             # it runs on the seed
(0.75, 1.0)
```
 


        

<hr>



### function dp\_state\_filter\_set\_rate\_average 

_Set the time the held rate is averaged over._ 
```C++
int dp_state_filter_set_rate_average (
    dp_state_filter_state_t * state,
    double t_avg
) 
```



[**dp\_state\_filter\_mark()**](state__filter__core_8h.md#function-dp_state_filter_mark) holds a first-order average of `rate` with this time constant. The loop's own output does not depend on it. A long average lowers the noise of a coast ([**dp\_state\_filter\_coast\_noise()**](state__filter__core_8h.md#function-dp_state_filter_coast_noise)) and follows a rate that changes later ([**dp\_state\_filter\_coast\_lag()**](state__filter__core_8h.md#function-dp_state_filter_coast_lag)). The average itself is kept across the call; with 0 the mark holds `rate` as it is.


The average starts at the first step after [**dp\_state\_filter\_seed()**](state__filter__core_8h.md#function-dp_state_filter_seed), [**dp\_state\_filter\_reset()**](state__filter__core_8h.md#function-dp_state_filter_reset), [**dp\_state\_filter\_init()**](state__filter__core_8h.md#function-dp_state_filter_init) or no averaging. At first it is the plain mean of the rates since, each new one weighed 1, 1/2, 1/3 and so on, until that weight has fallen to the average's own; from there it is the first-order average. So the seeded rate is in it only through what the loop still holds of it. The price is paid by a seed that was right: before the mean is as long as the average, a coast has more noise than one on the seed would have.




**Parameters:**


* `state` Must be non-NULL. 
* `t_avg` Averaging time in samples, finite and &gt;= 0; 0 is none. 



**Returns:**

`DP_OK`, or `DP_ERR_INVALID`, changing nothing.



```C++
>>> from doppler.track import StateFilter
>>> sf = StateFilter(bn=0.01, t=1.0)
>>> sf.t_avg                           # none unless asked for
0.0
>>> sf.set_rate_average(900.0)
>>> sf.t_avg
900.0
```
 


        

<hr>



### function dp\_state\_filter\_set\_state 

_Restore state; DP\_OK, or DP\_ERR\_INVALID if the blob is refused. The envelope is checked, the flavor word must be 0, and the payload is decoded into a temporary and accepted only when_ [_**dp\_state\_filter\_state\_ok()**_](state__filter__core_8h.md#function-dp_state_filter_state_ok) _accepts it. The estimates are not checked: a NaN in them is garbage in. A refused blob leaves_`state` _unchanged._
```C++
int dp_state_filter_set_state (
    dp_state_filter_state_t * state,
    const void * blob
) 
```





**Parameters:**


* `state` Filter state to overwrite. Must be non-NULL. 
* `blob` Blob from [**dp\_state\_filter\_get\_state()**](state__filter__core_8h.md#function-dp_state_filter_get_state). 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID. 





        

<hr>



### function dp\_state\_filter\_settle\_time 

_How long this filter's loop takes to settle from a phase step, in samples._ 
```C++
double dp_state_filter_settle_time (
    const dp_state_filter_state_t * state,
    double delay,
    double eps
) 
```



[**dp\_state\_filter\_loop\_settle\_time()**](state__filter__core_8h.md#function-dp_state_filter_loop_settle_time) times the update period. `t_avg` is not in it: the averaged rate is what a coast runs on and feeds no detector while the loop tracks.




**Parameters:**


* `state` Must be non-NULL. 
* `delay` Detector delay in updates, &gt;= 0. 
* `eps` The error called settled, as a fraction of the step, &gt; 0. 



**Returns:**

The samples; infinity for a loop that does not settle.



```C++
>>> from doppler.track import StateFilter
>>> StateFilter(bn=0.01, t=1.0).settle_time()
566.0
>>> StateFilter(bn=0.0001, t=100.0).settle_time(delay=2.25)
55800.0
>>> StateFilter(bn=0.0).settle_time()      # a frozen loop
inf
```
 


        

<hr>



### function dp\_state\_filter\_stable 

_Whether this filter is stable at a detector delay and loop gain._ 
```C++
bool dp_state_filter_stable (
    const dp_state_filter_state_t * state,
    double delay,
    double gain
) 
```





**Parameters:**


* `state` Must be non-NULL. 
* `delay` Detector delay in updates. 
* `gain` Loop gain as a multiple of nominal. 



**Returns:**

true if stable, false if not. 




**See also:** [**dp\_state\_filter\_loop\_stable()**](state__filter__core_8h.md#function-dp_state_filter_loop_stable)

```C++
>>> from doppler.track import StateFilter
>>> sf = StateFilter(bn=0.12, t=1.0)   # the bound itself
>>> sf.stable(delay=2.0, gain=2.0)     # worst corner of the rectangle
True
>>> sf.stable(delay=2.0, gain=400.0)   # a detector slope far too high
False
>>> sf.stable(gain=0.05)               # ...and far too low
False
```
 


        

<hr>



### function dp\_state\_filter\_state\_bytes 

_Serialized-state byte size._ 
```C++
size_t dp_state_filter_state_bytes (
    const dp_state_filter_state_t * state
) 
```





**Parameters:**


* `state` Filter state (unused: the size is fixed). 



**Returns:**

Envelope, the flavor word and the fourteen doubles. 





        

<hr>



### function dp\_state\_filter\_state\_ok 

_Whether a stored filter is one a live filter could hold._ 
```C++
int dp_state_filter_state_ok (
    const dp_state_filter_state_t * s
) 
```



For restoring a serialized filter, whose gains are taken verbatim: the filter must be inside [**dp\_state\_filter\_params\_ok()**](state__filter__core_8h.md#function-dp_state_filter_params_ok) at its own `bn` and `t`, and its gains must match the ones [**dp\_state\_filter\_init()**](state__filter__core_8h.md#function-dp_state_filter_init) writes there to a relative tolerance of 1e-9. Its averaging time must be one [**dp\_state\_filter\_set\_rate\_average()**](state__filter__core_8h.md#function-dp_state_filter_set_rate_average) takes, with the weight that call writes, to the same tolerance, and the average's present weight and the mark's must lie between that one and 1. The estimates, live and marked, are not checked.


The 1e-9 is an allowance between platforms, and what is known of the spread is this: the test holds the gains within 1e-12 of a long double solve of the same closed form on every platform whose long double is wider than double (x86-64 Linux, 80-bit; arm64 Linux, 128-bit), so two such platforms agree within 2e-12 and the tolerance is 500 times that. macOS and Windows have no wider reference and are not covered by the number; the tolerance is to be tightened to a stated multiple once they have one.




**Parameters:**


* `s` The stored filter. 



**Returns:**

1 if it is one a live filter could hold, 0 otherwise. 





        

<hr>



### function dp\_state\_filter\_steady\_error 

_The steady phase error of a loop of this order to a polynomial input, from the final-value theorem on the discrete loop._ 
```C++
double dp_state_filter_steady_error (
    int order,
    double ki,
    double kr,
    int input_order,
    double x
) 
```



`input_order` 1 is a frequency step, 2 a frequency ramp, 3 a frequency acceleration; `x` is the input's size in cycles per update raised to its order (a ramp of `R` Hz/s at an update period of `T` seconds is `x = R*T^2`). The error is 0 where the loop nulls the input (a step in either order, a ramp in order 3), `x/ki` for a ramp in order 2, `x/kr` for an acceleration in order 3, and +infinity where it does not settle (an acceleration in order 2, whose error grows by `x/ki` every update).




**Parameters:**


* `order` 2 or 3. 
* `ki` Frequency-path gain. 
* `kr` Rate-path gain (order 3). 
* `input_order` 1, 2 or 3. 
* `x` Size of the input, cycles per update to the power of its order. 



**Returns:**

The steady phase error in cycles, or NaN for an unknown order. 





        

<hr>



### function dp\_state\_filter\_step 

_Advance the loop one update with error_ `x` _and return the control value the tracker should apply._
```C++
JM_FORCEINLINE  JM_HOT double dp_state_filter_step (
    dp_state_filter_state_t * state,
    double x
) 
```



`rate += kr*x; integ += rate + ki*x; control = integ + kp*x`. It also averages the rate and advances the mark, neither of which the control depends on. Inline, with no test of its input: this is the hot step of a tracking loop.




**Parameters:**


* `state` Must be non-NULL. 
* `x` Loop error (discriminator output) for this update. 



**Returns:**

Control value `integ + kp*x`.



```C++
>>> from doppler.track import StateFilter
>>> sf = StateFilter(bn=0.02, t=1.0)
>>> round(sf.step(1.0), 6)             # unit error: kr + ki + kp
0.047602
>>> round(sf.rate, 8), round(sf.integ, 8)
(1.257e-05, 0.00109406)
```
 


        

<hr>



### function dp\_state\_filter\_step\_held 

_Advance the loop one update with error_ `x` _and the rate held._
```C++
JM_FORCEINLINE  JM_HOT double dp_state_filter_step_held (
    dp_state_filter_state_t * state,
    double x
) 
```



`integ += rate + ki*x; control = integ + kp*x`: [**dp\_state\_filter\_step()**](state__filter__core_8h.md#function-dp_state_filter_step) with the rate and its average left as they are. It is a second-order loop, of damping 0.707, on a ramp taken as known, so it has no lower gain edge and an error it takes in while pulling in does not move the rate. It follows a signal whose rate is the one held; on another it has the second-order loop's steady error, `dr / ki` for a rate `dr` off, and past the detector's range it does not pull in at all. So its caller limits how long it runs.




**Parameters:**


* `state` Must be non-NULL. 
* `x` Loop error (discriminator output) for this update. 



**Returns:**

Control value `integ + kp*x`.



```C++
>>> from doppler.track import StateFilter
>>> sf = StateFilter(bn=0.05, t=1.0)
>>> sf.seed(0.0, 0.5)
>>> _ = sf.step_held(3.0)              # the error moves the frequency
>>> sf.integ > 0.5, sf.rate            # and not the rate
(True, 0.5)
```
 


        

<hr>



### function dp\_state\_filter\_steps 

_Filter a block of loop errors, one control value per update._ 
```C++
void dp_state_filter_steps (
    dp_state_filter_state_t * state,
    const double * x,
    double * out,
    size_t n
) 
```



Equivalent to [**dp\_state\_filter\_step()**](state__filter__core_8h.md#function-dp_state_filter_step) once per element in order, carrying both accumulators across the block.




**Parameters:**


* `state` Component state (mutated across the block). 
* `x` Loop-error array, one discriminator sample per update. 
* `out` Control-value array (length &gt;= n; may alias `x`). 
* `n` Number of updates.


```C++
>>> import numpy as np
>>> from doppler.track import StateFilter
>>> sf = StateFilter(bn=0.05, t=1.0)
>>> ctl = sf.steps(np.full(50, 0.1))   # constant error into the loop
>>> round(float(ctl[0]), 4)            # the first nudge
0.0117
>>> round(float(ctl[-1]), 4)           # open loop: ramping
0.0638
```
 


        

<hr>



### function dp\_state\_filter\_to\_mark 

_Put the filter back on its mark, where that is now. It is not an update._ 
```C++
void dp_state_filter_to_mark (
    dp_state_filter_state_t * state
) 
```



What [**dp\_state\_filter\_coast()**](state__filter__core_8h.md#function-dp_state_filter_coast) does once it has advanced the mark. For an embedder that returns to the mark between two updates, whose next step, step\_held or coast is still to come.




**Parameters:**


* `state` Must be non-NULL. 




        

<hr>
## Macro Definition Documentation





### define DP\_STATE\_FILTER\_BNT\_MAX 

_See DP\_STATE\_FILTER\_K\_MIN._ 
```C++
#define DP_STATE_FILTER_BNT_MAX `0.12`
```




<hr>



### define DP\_STATE\_FILTER\_BNT\_MIN 

_The smallest nonzero_ `bn*t` _the filter accepts._
```C++
#define DP_STATE_FILTER_BNT_MIN `1e-30`
```



Below it the gains `th`, `a*th^2` and `th^3` approach the underflow of a double (`th^3` reaches zero near `th = 1e-108`), where the closed form the gains are solved from is 0/0. `bn = 0` is not below it: it is the frozen loop, with all three gains zero. 


        

<hr>



### define DP\_STATE\_FILTER\_DELAY\_LIMIT 

_The largest detector delay, in updates, the exact functions take._ 
```C++
#define DP_STATE_FILTER_DELAY_LIMIT `4.0`
```




<hr>



### define DP\_STATE\_FILTER\_DELAY\_MAX 

_See DP\_STATE\_FILTER\_K\_MIN._ 
```C++
#define DP_STATE_FILTER_DELAY_MAX `2.0`
```




<hr>



### define DP\_STATE\_FILTER\_K\_MAX 

_See DP\_STATE\_FILTER\_K\_MIN._ 
```C++
#define DP_STATE_FILTER_K_MAX `2.0`
```




<hr>



### define DP\_STATE\_FILTER\_K\_MIN 

_The stability rectangle the automatic case is good for._ 
```C++
#define DP_STATE_FILTER_K_MIN `0.5`
```



The loop is stable at every loop gain from DP\_STATE\_FILTER\_K\_MIN to DP\_STATE\_FILTER\_K\_MAX times nominal and every detector delay from 0 to DP\_STATE\_FILTER\_DELAY\_MAX updates (exactly at an integer delay; between integers under the interpolation model of [**dp\_state\_filter\_loop\_stable()**](state__filter__core_8h.md#function-dp_state_filter_loop_stable)), for `bn*t` up to DP\_STATE\_FILTER\_BNT\_MAX. `K_MIN` is the floor the automatic case covers for a detector whose slope falls with signal-to-noise ratio: a requirement, with no measured source of that slope on main yet (the async receiver's pull-in validator will print one, #3135); `DELAY_MAX` covers the delay a detector that updates on a sample grid sweeps through. The bound is the largest `bn*t` for which the exact stability test passes at the upper corner (`K_MAX`, `DELAY_MAX`), rounded down; the C test derives it from [**dp\_state\_filter\_loop\_stable()**](state__filter__core_8h.md#function-dp_state_filter_loop_stable) rather than restating it.


What `K_MIN` constrains is the claim, not the predicate: the lower gain edge is set by the shape (about `1/(A*B)` of nominal, a little higher with delay), so no `bn*t` bound can move it, and the predicate bounds `bn*t` from the upper corner alone. The C test asserts that the measured lower edge at the bound, at every delay up to `DELAY_MAX`, is below `K_MIN`, and prints the margin. At the bound that edge is 0.236 of nominal at a delay of zero and 0.310 at `DELAY_MAX`, 4.1 dB under `K_MIN`. 


        

<hr>



### define DP\_STATE\_FILTER\_SETTLE\_MAX 

_The most updates_ [_**dp\_state\_filter\_loop\_settle\_time()**_](state__filter__core_8h.md#function-dp_state_filter_loop_settle_time) _follows a loop for._
```C++
#define DP_STATE_FILTER_SETTLE_MAX `1e6`
```



It bounds the call's time. Only a loop a hair inside its stability edge reaches it: a slow loop is answered on longer updates, and a StateFilter's own, with no delay, needs under a fortieth of it to 2 %. A delay near the edge takes more: a thousandth of an update under it, at `bn = 0.12`, about an eleventh. 


        

<hr>



### define DP\_STATE\_FILTER\_SHAPE\_A 

_The shape of the loop: the analog prototype is_ `s^3 + B*w0*s^2 + A*w0^2*s + w0^3` _._
```C++
#define DP_STATE_FILTER_SHAPE_A `2.0`
```



Both constants live here and nowhere else; a different placement is a change of these two numbers and a rerun of the validator. `A = B = 2` is the third-order Butterworth polynomial `(s+1)(s^2+s+1)`, whose lower gain edge is `1/(A*B) = 0.25` of nominal. The noise bandwidth of the prototype is `w0 * (A*B^2 + A^2 - B) / (4*(A*B - 1))`. 


        

<hr>



### define DP\_STATE\_FILTER\_SHAPE\_B 

_See DP\_STATE\_FILTER\_SHAPE\_A._ 
```C++
#define DP_STATE_FILTER_SHAPE_B `2.0`
```




<hr>



### define DP\_STATE\_FILTER\_STATE\_MAGIC 

```C++
#define DP_STATE_FILTER_STATE_MAGIC `DP_FOURCC ('S', 'F', 'L', 'T')`
```



State-blob magic ("SFLT") checked by [**dp\_state\_filter\_set\_state()**](state__filter__core_8h.md#function-dp_state_filter_set_state). 


        

<hr>



### define DP\_STATE\_FILTER\_STATE\_VERSION 

```C++
#define DP_STATE_FILTER_STATE_VERSION `3u /* v3: the average's start */`
```



State-blob layout version. 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/state_filter/state_filter_core.h`

