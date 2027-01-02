

# File symsync\_core.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**symsync**](dir_f3bf1d4e9482041dff7e7824fe611ddf.md) **>** [**symsync\_core.h**](symsync__core_8h.md)

[Go to the source code of this file](symsync__core_8h_source.md)

_SymbolSync component API._ [More...](#detailed-description)

* `#include "doppler/clib_common.h"`
* `#include "doppler/dp_state.h"`
* `#include "doppler/farrow/farrow_core.h"`
* `#include "doppler/jm_perf.h"`
* `#include "doppler/lockdet/lockdet_core.h"`
* `#include "doppler/loop_filter/loop_filter_core.h"`
* `#include "doppler/nco/nco_core.h"`
* `#include "doppler/dp_tlm/dp_tlm_core.h"`
* `#include "doppler/telemetry/telemetry_core.h"`
* `#include "doppler/detection/detection_core.h"`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_symsync\_state\_t**](structdp__symsync__state__t.md) <br>_SymbolSync state._  |
| struct | [**dp\_symsync\_tlm\_t**](structdp__symsync__tlm__t.md) <br>_Telemetry attachment: a borrowed context + this object's probe ids. NULL ctx (the default) means detached — every probe site is then a single predicted-not-taken branch per recovered symbol. Zeroed in state blobs and preserved across set\_state (DP\_DEFINE\_POD\_STATE\_TLM)._  |


## Public Types

| Type | Name |
| ---: | :--- |
| enum  | [**symsync\_\_core\_8h\_1a05589fbab0657f08285ebdfe93f5ec9e**](#enum-symsync__core_8h_1a05589fbab0657f08285ebdfe93f5ec9e)  <br>_Pulse code for_ [_**dp\_symsync\_ted\_slope()**_](symsync__core_8h.md#function-dp_symsync_ted_slope) _; values match dp\_rc\_pulse\_t._ |
| enum  | [**symsync\_\_core\_8h\_1ac36f475ca5b446f4fde4c9b90bec77c8**](#enum-symsync__core_8h_1ac36f475ca5b446f4fde4c9b90bec77c8)  <br>_Timing-error-detector selection for_ [_**dp\_symsync\_state\_t::ted**_](structdp__symsync__state__t.md#variable-ted) _._ |




















## Public Functions

| Type | Name |
| ---: | :--- |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) double | [**dp\_dttl\_ted**](#function-dp_dttl_ted) (float \_Complex mid, float \_Complex y, float \_Complex prev) <br>_Sign-sign DTTL: gate the transition sample by the hard-decision transition on each rail._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) double | [**dp\_gardner\_ted**](#function-dp_gardner_ted) (float \_Complex mid, float \_Complex diff) <br>_Gardner timing-error detector: Re{ conj(mid) \* (y - prev) }._  |
|  int | [**dp\_symsync\_configure**](#function-dp_symsync_configure) ([**dp\_symsync\_state\_t**](structdp__symsync__state__t.md) \* state, double bn, double zeta) <br>_Recompute the loop gains for a new (bn, zeta); preserve the timing estimate._  |
|  int | [**dp\_symsync\_configure\_lock**](#function-dp_symsync_configure_lock) ([**dp\_symsync\_state\_t**](structdp__symsync__state__t.md) \* state, double rolloff, double esno\_min\_db, double pfa, double pd) <br>_Tune the always-on timing-lock detector to a target (pfa, pd) at a given link operating point._  |
|  void | [**dp\_symsync\_configure\_lock\_raw**](#function-dp_symsync_configure_lock_raw) ([**dp\_symsync\_state\_t**](structdp__symsync__state__t.md) \* state, size\_t avgs, double up\_thresh, double down\_thresh, uint32\_t n\_up, uint32\_t n\_down) <br>_Set the lock detector's raw geometry directly._  |
|  [**dp\_symsync\_state\_t**](structdp__symsync__state__t.md) \* | [**dp\_symsync\_create**](#function-dp_symsync_create) (size\_t sps, double bn, double zeta, int order, int ted) <br>_Create a symbol-timing recovery loop on the heap._  |
|  void | [**dp\_symsync\_destroy**](#function-dp_symsync_destroy) ([**dp\_symsync\_state\_t**](structdp__symsync__state__t.md) \* state) <br>_Destroy a symsync instance and release all memory._  |
|  double | [**dp\_symsync\_get\_bn**](#function-dp_symsync_get_bn) (const [**dp\_symsync\_state\_t**](structdp__symsync__state__t.md) \* state) <br>_Loop noise bandwidth the timing loop is running._  |
|  double | [**dp\_symsync\_get\_lock\_stat**](#function-dp_symsync_get_lock_stat) (const [**dp\_symsync\_state\_t**](structdp__symsync__state__t.md) \* state) <br>_Last block-averaged lock statistic: mean(2\*(\|on-time\|^2-\|mid\|^2)/(\|on-time\|^2+\|mid\|^2)) over the configured avgs looks; compare against the configured threshold (see dp\_symsync\_configure\_lock)._  |
|  int | [**dp\_symsync\_get\_locked**](#function-dp_symsync_get_locked) (const [**dp\_symsync\_state\_t**](structdp__symsync__state__t.md) \* state) <br>_Current lock decision (1 = locked, 0 = not), with the configured verify-count / hysteresis rule applied._  |
|  double | [**dp\_symsync\_get\_rate**](#function-dp_symsync_get_rate) (const [**dp\_symsync\_state\_t**](structdp__symsync__state__t.md) \* state) <br>_Samples per symbol the loop is currently tracking._  |
|  void | [**dp\_symsync\_get\_state**](#function-dp_symsync_get_state) (const [**dp\_symsync\_state\_t**](structdp__symsync__state__t.md) \* state, void \* blob) <br>_Snapshot the whole state struct into_ `blob` _, with the telemetry attachment zeroed._ |
|  double | [**dp\_symsync\_get\_timing\_error**](#function-dp_symsync_get_timing_error) (const [**dp\_symsync\_state\_t**](structdp__symsync__state__t.md) \* state) <br>_Most recent timing-detector output._  |
|  void | [**dp\_symsync\_init**](#function-dp_symsync_init) ([**dp\_symsync\_state\_t**](structdp__symsync__state__t.md) \* s, size\_t sps, double bn, double zeta, int order, int ted) <br>_Initialise a SymbolSync in place (no allocation)._  |
|  void | [**dp\_symsync\_reset**](#function-dp_symsync_reset) ([**dp\_symsync\_state\_t**](structdp__symsync__state__t.md) \* state) <br>_Re-seed the timing loop to its nominal rate and zero phase._  |
|  int | [**dp\_symsync\_set\_bn**](#function-dp_symsync_set_bn) ([**dp\_symsync\_state\_t**](structdp__symsync__state__t.md) \* state, double val) <br>_Retune bn, keeping zeta:_ [_**dp\_symsync\_configure()**_](symsync__core_8h.md#function-dp_symsync_configure) _'s refusal and status. As a writable property a refusal raises ValueError and the value stays put (doppler#1987)._ |
|  int | [**dp\_symsync\_set\_state**](#function-dp_symsync_set_state) ([**dp\_symsync\_state\_t**](structdp__symsync__state__t.md) \* state, const void \* blob) <br>_Restore the state from a blob made by_ [_**dp\_symsync\_get\_state()**_](symsync__core_8h.md#function-dp_symsync_get_state) _, keeping this object's live telemetry attachment._ |
|  int | [**dp\_symsync\_set\_telemetry**](#function-dp_symsync_set_telemetry) ([**dp\_symsync\_state\_t**](structdp__symsync__state__t.md) \* state, [**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* tlm, const char \* prefix, uint32\_t decim) <br>_Attach (or detach) a telemetry context and register the timing loop's probes on it. Registers five probes, emitted once per recovered symbol and further thinned by decim: "&lt;prefix&gt;.e" (the normalised TED error — the loop stress), "&lt;prefix&gt;.freq" (the loop-filter control steering the timing NCO, fractional rate offset), "&lt;prefix&gt;.rate" (the smoothed tracked samples/symbol), "&lt;prefix&gt;.lock" (the last block-averaged lock\_signal, held between avgs-look updates) and "&lt;prefix&gt;.locked" (the verify-counted lockdet decision, 0/1). Passing NULL detaches._  |
|  int | [**dp\_symsync\_set\_telemetry\_on**](#function-dp_symsync_set_telemetry_on) ([**dp\_symsync\_state\_t**](structdp__symsync__state__t.md) \* state, [**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* tlm, const char \* prefix, uint32\_t decim, int enable) <br>[_**dp\_symsync\_set\_telemetry()**_](symsync__core_8h.md#function-dp_symsync_set_telemetry) _for a SymbolSync inside another object: its probes go on an enable that object registered._ |
|  size\_t | [**dp\_symsync\_state\_bytes**](#function-dp_symsync_state_bytes) (const [**dp\_symsync\_state\_t**](structdp__symsync__state__t.md) \* state) <br>_Size in bytes of this object's state blob._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) [**JM\_HOT**](jm__perf_8h.md#define-jm_hot) int | [**dp\_symsync\_step**](#function-dp_symsync_step) ([**dp\_symsync\_state\_t**](structdp__symsync__state__t.md) \* s, float \_Complex x, float \_Complex \* y\_out) <br>_Per-sample symbol-timing step (the inline composition API)._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) [**JM\_HOT**](jm__perf_8h.md#define-jm_hot) int | [**dp\_symsync\_step\_ted**](#function-dp_symsync_step_ted) ([**dp\_symsync\_state\_t**](structdp__symsync__state__t.md) \* s, float \_Complex x, float \_Complex \* y\_out, int ted) <br>_Per-sample symbol-timing step with the TED selection as a parameter._  |
|  size\_t | [**dp\_symsync\_steps**](#function-dp_symsync_steps) ([**dp\_symsync\_state\_t**](structdp__symsync__state__t.md) \* state, const float \_Complex \* x, size\_t x\_len, float \_Complex \* out, size\_t max\_out) <br>_Recover symbol timing from an oversampled cf32 baseband block._  |
|  size\_t | [**dp\_symsync\_steps\_max\_out**](#function-dp_symsync_steps_max_out) ([**dp\_symsync\_state\_t**](structdp__symsync__state__t.md) \* state) <br>_Minimum output capacity_ [_**dp\_symsync\_steps()**_](symsync__core_8h.md#function-dp_symsync_steps) _asks for beyond the input length._ |
|  double | [**dp\_symsync\_ted\_slope**](#function-dp_symsync_ted_slope) (int ted, int pulse, double beta, size\_t span) <br>_The detector's OWN contribution to the loop gain:_ `|dS/dtau|` _at the lock point, for a unit-amplitude symbol stream._ |
|  void | [**dp\_symsync\_tlm\_flush**](#function-dp_symsync_tlm_flush) (const [**dp\_symsync\_state\_t**](structdp__symsync__state__t.md) \* s) <br>_Report the symbol just recovered: a block of one event._  |
|  void | [**dp\_symsync\_tlm\_step**](#function-dp_symsync_tlm_step) ([**dp\_symsync\_state\_t**](structdp__symsync__state__t.md) \* s, int symbol) <br>[_**dp\_symsync\_step()**_](symsync__core_8h.md#function-dp_symsync_step) _'s telemetry: count the sample, and place and report the symbol if one came out on it._ |



























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_SYMSYNC\_LOCK\_BUDGET**](symsync__core_8h.md#define-dp_symsync_lock_budget)  `1e-6`<br>_The per-decision false-transition budget the lock's verify counts are derived from, at the (pfa, pd)_ [_**dp\_symsync\_configure\_lock()**_](symsync__core_8h.md#function-dp_symsync_configure_lock) _sizes the threshold at: n\_up = dp\_det\_verify\_count(pfa, budget), n\_down = dp\_det\_verify\_count(1 - pd, budget). 1e-6 is the library's convention for a detector's own default: the Dll's declare budget at its default pfa, and the async receiver's code-lock drop._ |
| define  | [**DP\_SYMSYNC\_LOCK\_EPS**](symsync__core_8h.md#define-dp_symsync_lock_eps)  `1e-12`<br>_Numerical guard added to the on-time + mid-symbol energy sum that normalizes the lock statistic, so a silent input cannot divide by zero (not tunable)._  |
| define  | [**DP\_SYMSYNC\_STATE\_MAGIC**](symsync__core_8h.md#define-dp_symsync_state_magic)  `[**DP\_FOURCC**](dp__state_8h.md#define-dp_fourcc) ('S', 'Y', 'N', 'C')`<br>_State-blob magic ('SYNC'); set\_state() rejects any other._  |
| define  | [**DP\_SYMSYNC\_STATE\_VERSION**](symsync__core_8h.md#define-dp_symsync_state_version)  `/* multi line expression */`<br>_State-blob layout version; set\_state() rejects any other._  |

## Detailed Description


Lifecycle: `create -> (step / steps / reset)* -> destroy`


Example: 
```C++
dp_symsync_state_t *obj = dp_symsync_create(4, 0.01, 0.707, 0, 0);
float _Complex y = dp_symsync_step(obj, 0.0f + 0.0f * I);
dp_symsync_destroy(obj);
```
 


    
## Public Types Documentation




### enum symsync\_\_core\_8h\_1a05589fbab0657f08285ebdfe93f5ec9e 

_Pulse code for_ [_**dp\_symsync\_ted\_slope()**_](symsync__core_8h.md#function-dp_symsync_ted_slope) _; values match dp\_rc\_pulse\_t._
```C++
enum symsync__core_8h_1a05589fbab0657f08285ebdfe93f5ec9e {
    DP_SYMSYNC_PULSE_IANDD = 0,
    DP_SYMSYNC_PULSE_RRC = 1
};
```




<hr>



### enum symsync\_\_core\_8h\_1ac36f475ca5b446f4fde4c9b90bec77c8 

_Timing-error-detector selection for_ [_**dp\_symsync\_state\_t::ted**_](structdp__symsync__state__t.md#variable-ted) _._
```C++
enum symsync__core_8h_1ac36f475ca5b446f4fde4c9b90bec77c8 {
    DP_SYMSYNC_TED_GARDNER = 0,
    DP_SYMSYNC_TED_DTTL = 1
};
```




<hr>
## Public Functions Documentation




### function dp\_dttl\_ted 

_Sign-sign DTTL: gate the transition sample by the hard-decision transition on each rail._ 
```C++
JM_FORCEINLINE double dp_dttl_ted (
    float _Complex mid,
    float _Complex y,
    float _Complex prev
) 
```



Decision-directed (M.K. Simon's Data Transition Tracking Loop, digital point-sample reduction): zero unless a rail's hard decision actually flips between `on_time[k-1]` and `on_time[k]`, in which case the error is the transition-gate sample's value on that rail. Valid only for constellations with independent, rectangular I/Q decision boundaries (BPSK, QPSK/OQPSK)  not 8PSK/QAM. Diff order (current minus previous) matches dp\_gardner\_ted's convention so both TEDs share one loop-filter polarity.




**Note:**

**Contract: unit amplitude in.** This is a raw numerator and it carries the signal amplitude — `A^1` here, not `A^2` as in [**dp\_gardner\_ted**](symsync__core_8h.md#function-dp_gardner_ted), because the transition term is a hard decision of fixed size and only `mid` is signal. That difference in degree is why no single normaliser applied outside can serve both detectors, and why each divides by its own slope instead: [**dp\_symsync\_ted\_slope**](symsync__core_8h.md#function-dp_symsync_ted_slope), a construct-time constant computed at `A = 1`. Feed this anything else and the loop gain is off by `A`. Levelling the symbols is the one upstream AGC's job — there is deliberately no level loop in here, and there used to be.




**Parameters:**


* `mid` Mid-symbol (transition-gate) interpolant. 
* `y` `on_time[k]`. 
* `prev` `on_time[k-1]`. 



**Returns:**

Raw, un-normalized timing error. 




**See also:** [**dp\_symsync\_ted\_slope**](symsync__core_8h.md#function-dp_symsync_ted_slope) 



        

<hr>



### function dp\_gardner\_ted 

_Gardner timing-error detector: Re{ conj(mid) \* (y - prev) }._ 
```C++
JM_FORCEINLINE double dp_gardner_ted (
    float _Complex mid,
    float _Complex diff
) 
```



Blind (non-data-aided): correlates the transition-gate sample against the on-time step, so it locks for any constellation but pays a non-transition-symbol self-noise cost. 

**See also:** [**dp\_dttl\_ted**](symsync__core_8h.md#function-dp_dttl_ted) for the decision-directed alternative.


**Note:**

**Contract: unit amplitude in.** This is a raw numerator and it carries the signal amplitude — `A^2` here, since both factors are signal — which it deliberately does not divide out. What makes `bn` mean one bandwidth is dividing by the detector's OWN slope, [**dp\_symsync\_ted\_slope**](symsync__core_8h.md#function-dp_symsync_ted_slope), and that is a construct-time constant computed at `A = 1`; feed this anything else and the loop gain is off by `A^2`. Levelling the symbols is the one upstream AGC's job — there is deliberately no level loop in here, and there used to be.




**Parameters:**


* `mid` Mid-symbol (transition-gate) interpolant. 
* `diff` `on_time[k] - on_time[k-1]`. 



**Returns:**

Raw, un-normalized timing error. 




**See also:** [**dp\_symsync\_ted\_slope**](symsync__core_8h.md#function-dp_symsync_ted_slope) 



        

<hr>



### function dp\_symsync\_configure 

_Recompute the loop gains for a new (bn, zeta); preserve the timing estimate._ 
```C++
int dp_symsync_configure (
    dp_symsync_state_t * state,
    double bn,
    double zeta
) 
```



Retunes the PI timing loop in place: the proportional/integral gains are recomputed from the new noise bandwidth and damping, while the NCO phase, tracked rate and loop-filter integrator carry over — so a locked loop is re-bandwidthed (e.g. narrowed after acquisition) without losing lock.




**Parameters:**


* `state` Must be non-NULL. 
* `bn` Loop noise bandwidth, normalised to the symbol rate (&gt;= 0). 
* `zeta` Damping factor (1.0 = critical; 0.707 usual). 
```C++
>>> from doppler.track import SymbolSync
>>> ss = SymbolSync(sps=4, bn=0.01, zeta=0.707)
>>> ss.configure(bn=0.05, zeta=1.0)   # widen + over-damp, to acquire
>>> round(ss.bn, 3)
0.05
```
 



**Returns:**

`DP_OK`, or `DP_ERR_INVALID` for a (bn, zeta) outside [**dp\_loop\_filter\_params\_ok()**](loop__filter__core_8h.md#function-dp_loop_filter_params_ok); a refusal changes nothing, so the bandwidth the getter reports is always the one the loop runs (doppler#2112). 





        

<hr>



### function dp\_symsync\_configure\_lock 

_Tune the always-on timing-lock detector to a target (pfa, pd) at a given link operating point._ 
```C++
int dp_symsync_configure_lock (
    dp_symsync_state_t * state,
    double rolloff,
    double esno_min_db,
    double pfa,
    double pd
) 
```



Sizes the non-coherent block size (avgs) and declare threshold from a Gaussian sizing of the eye-opening statistic lock\_signal = 2\*(\|on-time\|^2-\|mid\|^2)/(\|on-time\|^2+\|mid\|^2): a per-look mean (mean\_lock\_detect, from rolloff and the minimum operating Es/N0) drives the classic N = variance\*((Q^-1(pfa)-Q^-1(pd))/mean)^2 / threshold = Q^-1(pfa)\*mean/(Q^-1(pfa)-Q^-1(pd)) derivation, computed by the detection module ([**dp\_det\_dwell\_gauss()**](detection__core_8h.md#function-dp_det_dwell_gauss) for avgs, [**dp\_det\_threshold\_gauss()**](detection__core_8h.md#function-dp_det_threshold_gauss) for the threshold) from a formula supplied by a doppler user (not re-derived against a primary source), with "variance" set from a direct measurement of lock\_signal's real per-look variance under noise (~1.343, 5,000,000-sample Monte Carlo) rather than the placeholder "8" this API originally shipped with  see symsync\_core.c's SYMSYNC\_LOCK\_STAT\_VARIANCE comment for the full derivation (a factor-of-2 correction for the erfcinv-vs-Q^-1 convention applies on top of the measured variance; the two hypotheses were empirically compared before picking one). Empirically validated at the default operating point (avgs=133, threshold=0.311): 429 false declares over 500,000 independent noise-only blocks against a nominal pfa=1e-3 (8.58e-4, correctly sized with safe margin, not accidentally oversized); 2000/2000 true declares at the esno\_min design SNR against a nominal pd=0.9  see native/validation/symsync\_lock.c for the harness. No level hysteresis by default (up = down = threshold, matching dp\_dll\_configure\_lock's shape); the raw escape hatch (dp\_symsync\_configure\_lock\_raw) exposes split thresholds, an explicit avgs, and independent n\_up/n\_down.


It also states the detector's rates ([**dp\_lockdet\_set\_rates()**](lockdet__core_8h.md#function-dp_lockdet_set_rates)): one check every avgs x sps samples, missed with chance 1 - pd at `esno_min_db` and passed with chance pfa on noise. They are this sizing's targets, which holds no term for the loop's own bandwidth. The raw call clears them.




**Parameters:**


* `state` Must be non-NULL. 
* `rolloff` Matched-filter excess bandwidth (e.g. 0.35 for a typical RRC system). 
* `esno_min_db` Minimum operating Es/N0, dB  the worst-case link point the detector must still declare lock at. 
* `pfa` Target false-alarm probability per decision, in (0, 1). 
* `pd` Target detection probability per decision, in (0, 1); must exceed pfa. 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID if pfa/pd are out of range or pd &lt;= pfa. 
```C++
>>> from doppler.track import SymbolSync
>>> ss = SymbolSync(sps=4, bn=0.01, zeta=0.707)
>>> ss.configure_lock(rolloff=0.35, esno_min_db=10.0, pfa=1e-3, pd=0.9)
>>> ss.locked
False
>>> ss.configure_lock(rolloff=0.35, esno_min_db=10.0, pfa=0.9, pd=0.9)
Traceback (most recent call last):
    ...
ValueError: configure_lock failed (rc=-4)
```
 





        

<hr>



### function dp\_symsync\_configure\_lock\_raw 

_Set the lock detector's raw geometry directly._ 
```C++
void dp_symsync_configure_lock_raw (
    dp_symsync_state_t * state,
    size_t avgs,
    double up_thresh,
    double down_thresh,
    uint32_t n_up,
    uint32_t n_down
) 
```



The escape hatch under [**dp\_symsync\_configure\_lock()**](symsync__core_8h.md#function-dp_symsync_configure_lock) for a caller that derives its own averaging/threshold geometry: the block size (avgs), a split declare/drop threshold pair on lock\_stat (level hysteresis), and both verify counts (time hysteresis). Re-tuning clears the in-flight block sum and drops the lock so the next decision uses only looks gathered under the new config.




**Parameters:**


* `state` Must be non-NULL. 
* `avgs` Non-coherent block size (looks/decision); clamped &gt;= 1. 
* `up_thresh` Declare threshold on lock\_stat. 
* `down_thresh` Drop threshold; choose &lt;= up\_thresh for level hysteresis. 
* `n_up` Consecutive above-threshold decisions to declare; clamped &gt;= 1. 
* `n_down` Consecutive below-threshold decisions to drop; clamped &gt;= 1. 
```C++
>>> from doppler.track import SymbolSync
>>> ss = SymbolSync(sps=4, bn=0.01, zeta=0.707)
>>> ss.configure_lock_raw(64, 0.3, 0.3, 1, 8)   # 64-look block, 8-drop
>>> ss.locked
False
>>> round(ss.lock_stat, 3)
0.0
```
 




        

<hr>



### function dp\_symsync\_create 

_Create a symbol-timing recovery loop on the heap._ 
```C++
dp_symsync_state_t * dp_symsync_create (
    size_t sps,
    double bn,
    double zeta,
    int order,
    int ted
) 
```



Validates (bn, zeta), allocates, then runs [**dp\_symsync\_init()**](symsync__core_8h.md#function-dp_symsync_init).




**Parameters:**


* `sps` Nominal input samples per symbol (default: 4). 
* `bn` Loop noise bandwidth, normalized to the symbol rate (default: 0.01), of the closed loop given a unit-slope detector (see LoopFilter). The detector is divided by a running power average, not by its own slope, so the delivered bandwidth is 0.54 times `bn` at roll-off 0.1 and 1.99 times at 0.9 for Gardner (doppler#3238), and DTTL's slope goes as the inverse of the amplitude. 
* `zeta` Loop damping factor (default: 0.707). 
* `order` Enum index; 0=linear…2=cubic. 
* `ted` Enum index; 0=gardner, 1=dttl (BPSK/QPSK only). 



**Returns:**

Heap-allocated state, or NULL when [**dp\_loop\_filter\_params\_ok()**](loop__filter__core_8h.md#function-dp_loop_filter_params_ok) refuses (bn, zeta), `order` is outside 0..2, or allocation fails. 




**Note:**

Caller must call [**dp\_symsync\_destroy()**](symsync__core_8h.md#function-dp_symsync_destroy) when done. 





        

<hr>



### function dp\_symsync\_destroy 

_Destroy a symsync instance and release all memory._ 
```C++
void dp_symsync_destroy (
    dp_symsync_state_t * state
) 
```





**Parameters:**


* `state` May be NULL. 




        

<hr>



### function dp\_symsync\_get\_bn 

_Loop noise bandwidth the timing loop is running._ 
```C++
double dp_symsync_get_bn (
    const dp_symsync_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

bn, normalized to the symbol rate: the create() value or the last one [**dp\_symsync\_configure()**](symsync__core_8h.md#function-dp_symsync_configure) / [**dp\_symsync\_set\_bn()**](symsync__core_8h.md#function-dp_symsync_set_bn) accepted. 





        

<hr>



### function dp\_symsync\_get\_lock\_stat 

_Last block-averaged lock statistic: mean(2\*(\|on-time\|^2-\|mid\|^2)/(\|on-time\|^2+\|mid\|^2)) over the configured avgs looks; compare against the configured threshold (see dp\_symsync\_configure\_lock)._ 
```C++
double dp_symsync_get_lock_stat (
    const dp_symsync_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

The statistic, nominally between -2 and 2; 0.0 until the first full block of avgs symbols after create() or reset(). 





        

<hr>



### function dp\_symsync\_get\_locked 

_Current lock decision (1 = locked, 0 = not), with the configured verify-count / hysteresis rule applied._ 
```C++
int dp_symsync_get_locked (
    const dp_symsync_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

1 when locked, 0 otherwise (0 after create() and reset()). 





        

<hr>



### function dp\_symsync\_get\_rate 

_Samples per symbol the loop is currently tracking._ 
```C++
double dp_symsync_get_rate (
    const dp_symsync_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

An exponential average (weight 0.02 per symbol) of the instantaneous strobe spacing, in input samples per symbol; equal to the nominal sps after create() or reset(). 





        

<hr>



### function dp\_symsync\_get\_state 

_Snapshot the whole state struct into_ `blob` _, with the telemetry attachment zeroed._
```C++
void dp_symsync_get_state (
    const dp_symsync_state_t * state,
    void * blob
) 
```





**Parameters:**


* `state` Must be non-NULL. 
* `blob` Destination; at least [**dp\_symsync\_state\_bytes()**](symsync__core_8h.md#function-dp_symsync_state_bytes) bytes. 




        

<hr>



### function dp\_symsync\_get\_timing\_error 

_Most recent timing-detector output._ 
```C++
double dp_symsync_get_timing_error (
    const dp_symsync_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

The last TED error, normalized by the running symbol power (dimensionless); 0.0 after create() or reset(), before the first symbol. 





        

<hr>



### function dp\_symsync\_init 

_Initialise a SymbolSync in place (no allocation)._ 
```C++
void dp_symsync_init (
    dp_symsync_state_t * s,
    size_t sps,
    double bn,
    double zeta,
    int order,
    int ted
) 
```



The by-value counterpart to [**dp\_symsync\_create()**](symsync__core_8h.md#function-dp_symsync_create): lets a composing object embed a [**dp\_symsync\_state\_t**](structdp__symsync__state__t.md) by value and initialise it without a heap allocation ([**dp\_symsync\_state\_t**](structdp__symsync__state__t.md) holds no heap members — the NCO, Farrow and loop filter are all by value). Mirrors [**dp\_loop\_filter\_init()**](loop__filter__core_8h.md#function-dp_loop_filter_init)/dp\_costas\_init().




**Parameters:**


* `s` State to initialise. Must be non-NULL. 
* `sps` Nominal samples per symbol. 
* `bn` Loop noise bandwidth (normalised to the symbol rate). 
* `zeta` Damping factor (1.0 = critical; 0.707 usual). 
* `order` Farrow interpolator order (0=linear, 1=parabolic, 2=cubic). 
* `ted` Timing-error detector: DP\_SYMSYNC\_TED\_GARDNER (0, blind) or DP\_SYMSYNC\_TED\_DTTL (1, decision-directed; BPSK/QPSK only).

Unguarded, as the by-value path: the caller checks (bn, zeta) with [**dp\_loop\_filter\_params\_ok()**](loop__filter__core_8h.md#function-dp_loop_filter_params_ok) first. Outside it the loop's gains go NaN (doppler#2103). 


        

<hr>



### function dp\_symsync\_reset 

_Re-seed the timing loop to its nominal rate and zero phase._ 
```C++
void dp_symsync_reset (
    dp_symsync_state_t * state
) 
```



Restores the object to its post-create state: the timing NCO is zeroed to the nominal one-wrap-per-symbol rate, the Farrow history and TED state are cleared, the loop-filter integrator is emptied and the lock detector is dropped. The configured (bn, zeta), TED selection and any lock geometry are preserved, so the same object can be re-run on a fresh stream.




**Parameters:**


* `state` Must be non-NULL. 
```C++
>>> import numpy as np
>>> from doppler.track import SymbolSync
>>> ss = SymbolSync(sps=4, bn=0.02, zeta=0.707)
>>> _ = ss.steps(np.repeat([1.0, -1.0], 4 * 40).astype(np.complex64))
>>> ss.reset()
>>> round(ss.rate, 1)              # back to the nominal sps
4.0
>>> round(ss.timing_error, 3)      # loop stress cleared
0.0
```
 




        

<hr>



### function dp\_symsync\_set\_bn 

_Retune bn, keeping zeta:_ [_**dp\_symsync\_configure()**_](symsync__core_8h.md#function-dp_symsync_configure) _'s refusal and status. As a writable property a refusal raises ValueError and the value stays put (doppler#1987)._
```C++
int dp_symsync_set_bn (
    dp_symsync_state_t * state,
    double val
) 
```





**Parameters:**


* `state` Must be non-NULL. 
* `val` New loop noise bandwidth, normalized to the symbol rate. 



**Returns:**

`DP_OK`, or `DP_ERR_INVALID` (nothing changed) for a bn [**dp\_loop\_filter\_params\_ok()**](loop__filter__core_8h.md#function-dp_loop_filter_params_ok) refuses. 





        

<hr>



### function dp\_symsync\_set\_state 

_Restore the state from a blob made by_ [_**dp\_symsync\_get\_state()**_](symsync__core_8h.md#function-dp_symsync_get_state) _, keeping this object's live telemetry attachment._
```C++
int dp_symsync_set_state (
    dp_symsync_state_t * state,
    const void * blob
) 
```





**Parameters:**


* `state` Must be non-NULL. 
* `blob` Source blob of [**dp\_symsync\_state\_bytes()**](symsync__core_8h.md#function-dp_symsync_state_bytes) bytes. 



**Returns:**

`DP_OK`, or `DP_ERR_INVALID` (state untouched) when the header's magic, version, endianness or size does not match. 





        

<hr>



### function dp\_symsync\_set\_telemetry 

_Attach (or detach) a telemetry context and register the timing loop's probes on it. Registers five probes, emitted once per recovered symbol and further thinned by decim: "&lt;prefix&gt;.e" (the normalised TED error — the loop stress), "&lt;prefix&gt;.freq" (the loop-filter control steering the timing NCO, fractional rate offset), "&lt;prefix&gt;.rate" (the smoothed tracked samples/symbol), "&lt;prefix&gt;.lock" (the last block-averaged lock\_signal, held between avgs-look updates) and "&lt;prefix&gt;.locked" (the verify-counted lockdet decision, 0/1). Passing NULL detaches._ 
```C++
int dp_symsync_set_telemetry (
    dp_symsync_state_t * state,
    dp_tlm_t * tlm,
    const char * prefix,
    uint32_t decim
) 
```



A record's `n` is the input sample whose arrival completed the symbol, whatever blocks the input came in: the probes are on the enable "&lt;prefix&gt;.symbol", numbered from the attach, and from a reset or a restored state on. "&lt;prefix&gt;.locked" is a flag and is recorded when it changes, not at every symbol ([**dp\_tlm\_probe\_state()**](dp__tlm__core_8h.md#function-dp_tlm_probe_state)). Setup path, never hot: call before the producer thread starts stepping; the context is borrowed and must outlive the attachment (SPSC rules in [**dp\_tlm/dp\_tlm\_core.h**](dp__tlm__core_8h.md)). 

**Parameters:**


* `state` Must be non-NULL. 
* `tlm` Telemetry context to attach, or NULL to detach. 
* `prefix` Probe-name prefix, e.g. "sync" or "rx.sync". 
* `decim` Emit every decim-th symbol; &gt;= 1. 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID when the probe table cannot take all five probes (the attach fails whole; the object stays detached). 
```C++
>>> import numpy as np
>>> from doppler.track import SymbolSync
>>> from doppler.telemetry import Telemetry
>>> tlm = Telemetry(1 << 12)
>>> ss = SymbolSync(sps=4, bn=0.01, zeta=0.707)
>>> ss.set_telemetry(tlm, "sync")
>>> sorted(tlm.probe_names)
['sync.e', 'sync.freq', 'sync.lock', 'sync.locked', 'sync.rate']
>>> x = np.repeat([1 + 1j, -1 - 1j], 4 * 64).astype(np.complex64)
>>> _ = ss.steps(x)
>>> recs = tlm.read_dict()   # of a value, one per recovered symbol
>>> len(recs["sync.e"]), len(recs["sync.lock"])
(127, 127)
>>> len(recs["sync.locked"])   # of a flag, its first and each change
1
```
 





        

<hr>



### function dp\_symsync\_set\_telemetry\_on 

[_**dp\_symsync\_set\_telemetry()**_](symsync__core_8h.md#function-dp_symsync_set_telemetry) _for a SymbolSync inside another object: its probes go on an enable that object registered._
```C++
int dp_symsync_set_telemetry_on (
    dp_symsync_state_t * state,
    dp_tlm_t * tlm,
    const char * prefix,
    uint32_t decim,
    int enable
) 
```



See [**dp\_dll\_set\_telemetry\_on()**](dll__core_8h.md#function-dp_dll_set_telemetry_on), which it is the same as.




**Parameters:**


* `state` Must be non-NULL. 
* `tlm` Telemetry context to attach, or NULL to detach. 
* `prefix` Probe-name prefix, as there. 
* `decim` Emit every decim-th symbol; &gt;= 1. 
* `enable` The composer's enable, 0 for the block's, or DP\_TLM\_OWN for what [**dp\_symsync\_set\_telemetry()**](symsync__core_8h.md#function-dp_symsync_set_telemetry) does. 



**Returns:**

As [**dp\_symsync\_set\_telemetry()**](symsync__core_8h.md#function-dp_symsync_set_telemetry); also DP\_ERR\_INVALID on an enable the context never issued. 





        

<hr>



### function dp\_symsync\_state\_bytes 

_Size in bytes of this object's state blob._ 
```C++
size_t dp_symsync_state_bytes (
    const dp_symsync_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

`sizeof(dp_state_hdr_t) + sizeof(dp_symsync_state_t)`; constant. 





        

<hr>



### function dp\_symsync\_step 

_Per-sample symbol-timing step (the inline composition API)._ 
```C++
JM_FORCEINLINE  JM_HOT int dp_symsync_step (
    dp_symsync_state_t * s,
    float _Complex x,
    float _Complex * y_out
) 
```



The public form of [**dp\_symsync\_step\_ted()**](symsync__core_8h.md#function-dp_symsync_step_ted): dispatches on the state's configured detector (`s->ted`) and flushes telemetry when attached. [**dp\_symsync\_steps()**](symsync__core_8h.md#function-dp_symsync_steps) is this in a loop (with the TED specialised per detector); a tracking channel inlines it to drive a downstream carrier loop on the recovered symbols.




**Parameters:**


* `s` State. Must be non-NULL. 
* `x` One input sample. 
* `y_out` Receives the symbol when the return is 1. 



**Returns:**

1 if a symbol was emitted (into `y_out`), 0 otherwise. 





        

<hr>



### function dp\_symsync\_step\_ted 

_Per-sample symbol-timing step with the TED selection as a parameter._ 
```C++
JM_FORCEINLINE  JM_HOT int dp_symsync_step_ted (
    dp_symsync_state_t * s,
    float _Complex x,
    float _Complex * y_out,
    int ted
) 
```



The workhorse behind [**dp\_symsync\_step()**](symsync__core_8h.md#function-dp_symsync_step)/dp\_symsync\_steps(). Pushes one input sample into the Farrow history and advances the integer timing NCO. When the NCO crosses its half-scale (mid-symbol) it stores the transition-gate interpolant; when it wraps (on-time) it forms the on-time interpolant, runs the selected TED (see dp\_gardner\_ted / dp\_dttl\_ted), steers the NCO frequency, and emits the timing-corrected symbol.


Passing a literal `ted` (DP\_SYMSYNC\_TED\_GARDNER / DP\_SYMSYNC\_TED\_DTTL) lets the force-inlined body constant-fold the detector branch away, so a specialised block loop carries exactly one TED — the runtime `s->ted` branch inside the 64k-block loop measured ~30% slower (both TED bodies kept live across the per-sample path). Compositions that hardcode a detector (the MPSK receiver is Gardner-only) call this directly with the literal; runtime-configured callers use [**dp\_symsync\_step()**](symsync__core_8h.md#function-dp_symsync_step).




**Parameters:**


* `s` State. Must be non-NULL. 
* `x` One input sample. 
* `y_out` Receives the symbol when the return is 1. 
* `ted` DP\_SYMSYNC\_TED\_GARDNER or DP\_SYMSYNC\_TED\_DTTL — pass a literal for a specialised (branch-free) instantiation. 



**Returns:**

1 if a symbol was emitted (into `y_out`), 0 otherwise. 





        

<hr>



### function dp\_symsync\_steps 

_Recover symbol timing from an oversampled cf32 baseband block._ 
```C++
size_t dp_symsync_steps (
    dp_symsync_state_t * state,
    const float _Complex * x,
    size_t x_len,
    float _Complex * out,
    size_t max_out
) 
```



[**dp\_symsync\_step()**](symsync__core_8h.md#function-dp_symsync_step) in a loop, with the TED specialised per detector. Each input sample feeds the Farrow interpolator and advances the integer timing NCO; on a mid-symbol crossing the transition-gate interpolant is stored, and on a wrap the on-time interpolant is formed, the selected TED (Gardner or DTTL) measures the timing error, the PI loop steers the NCO rate, and one symbol-rate sample is emitted at the recovered instant. State carries across calls, so contiguous blocks give the same symbols as one large block.




**Parameters:**


* `state` Must be non-NULL. 
* `x` Oversampled input samples (~sps samples per symbol). 
* `x_len` Number of input samples. 
* `out` Recovered symbol-rate samples. 
* `max_out` Capacity of `out`. 



**Returns:**

Number of recovered symbols written to `out`. 
```C++
>>> import numpy as np
>>> from doppler.track import SymbolSync
>>> ss = SymbolSync(sps=4, bn=0.02, zeta=0.707)
>>> x = np.repeat([1.0, -1.0, 1.0, -1.0], 4 * 32).astype(np.complex64)
>>> y = ss.steps(x)             # oversampled -> one sample/symbol
>>> y.shape[0]
127
>>> sorted(set(np.where(y.real >= 0, 1, -1).tolist()))  # got +/-1
[-1, 1]
>>> round(ss.rate, 1)              # tracked samples/symbol
4.0
```
 





        

<hr>



### function dp\_symsync\_steps\_max\_out 

_Minimum output capacity_ [_**dp\_symsync\_steps()**_](symsync__core_8h.md#function-dp_symsync_steps) _asks for beyond the input length._
```C++
size_t dp_symsync_steps_max_out (
    dp_symsync_state_t * state
) 
```





**Parameters:**


* `state` Unused. 



**Returns:**

Always 0: at least one input sample per recovered symbol, so an `out` as long as the input always suffices. 





        

<hr>



### function dp\_symsync\_ted\_slope 

_The detector's OWN contribution to the loop gain:_ `|dS/dtau|` _at the lock point, for a unit-amplitude symbol stream._
```C++
double dp_symsync_ted_slope (
    int ted,
    int pulse,
    double beta,
    size_t span
) 
```



A TED's raw output is a timing error multiplied by three things it did not choose — the signal amplitude, the transition density, and the detector's own slope against this pulse. Only the last belongs to the detector, and only it can be computed rather than estimated: the matched pair's composite is a raised cosine in closed form (dp\_wfm\_rc\_h()), so for i.i.d. symbols  and the answer is a construct-time number. Amplitude does NOT appear: it enters as `A^2` (Gardner) or `A^1` (DTTL) and is the AGC's business, not the detector's — a unity-gain matched cascade delivers the symbol amplitude it was sent ([**dp\_RateConverter\_gain()**](RateConverter__core_8h.md#function-dp_rateconverter_gain)). Transition density is left alone, because it is data.


Divide a raw TED output by this and the result has unit slope per symbol of timing error, so a loop bandwidth means the same thing at every roll-off, on either detector. Measured through a real matched cascade at the stable zero (`validate_ratesync_scurve` phase 3, within its tolerance of 0.12): Gardner's worst is 0.9447 at beta 0.1, where the pulse's tails are truncated hardest, and DTTL reads 0.9998 to 1.0013 from beta 0.1 to 0.9. `test_loop_detector_contract.py` reads the same slope through Python by the same method.




**Note:**

This comment used to claim the opposite — "the shipped
normalisation's slope varies 10.6x between beta 0.1 and 0.9" — and that claim is **withdrawn**. It came from a measurement that differentiated the S-curve about a fixed offset of zero, which through that cascade is the UNSTABLE T/2 equilibrium rather than the eye centre. DTTL's S-curve is not sinusoidal, so its two zeros carry very different slopes and the error surfaced as a spurious roll-off dependence; Gardner's is, so its two agree to 0.001 and nothing looked wrong on the default detector. Recorded because the sentence outlived its evidence and was cited, in good faith, as independent confirmation of the report finding it came from. See the RateSync validation report's finding `normalised_slope_unity`, and gh-669.


Caller multiplies by the reciprocal — see [**dp\_ratesync\_loop\_t::ted\_scale**](structdp__ratesync__loop__t.md#variable-ted_scale). Never call this on a hot path; it is a construct-time quantity.




**Parameters:**


* `ted` DP\_SYMSYNC\_TED\_GARDNER or DP\_SYMSYNC\_TED\_DTTL. 
* `pulse` DP\_SYMSYNC\_PULSE\_RRC or DP\_SYMSYNC\_PULSE\_IANDD. 
* `beta` RRC roll-off; ignored for the rectangle. 
* `span` one-sided pulse span in symbols; sets the summation range. 



**Returns:**

`|dS/dtau|` at the lock point, unit amplitude. Positive.



```C++
double k = dp_symsync_ted_slope (DP_SYMSYNC_TED_GARDNER, DP_SYMSYNC_PULSE_RRC,
                              0.35, 8);
printf ("%.3f\n", k);   // 1.077
```
 


        

<hr>



### function dp\_symsync\_tlm\_flush 

_Report the symbol just recovered: a block of one event._ 
```C++
void dp_symsync_tlm_flush (
    const dp_symsync_state_t * s
) 
```



For a caller that steps the loop itself ([**dp\_symsync\_step\_ted()**](symsync__core_8h.md#function-dp_symsync_step_ted)), once a symbol. On an enable of its own the event is on the first sample of the last [**dp\_tlm\_event\_take()**](dp__tlm__core_8h.md#function-dp_tlm_event_take).




**Parameters:**


* `s` Must be non-NULL; detached, this does nothing. 




        

<hr>



### function dp\_symsync\_tlm\_step 

[_**dp\_symsync\_step()**_](symsync__core_8h.md#function-dp_symsync_step) _'s telemetry: count the sample, and place and report the symbol if one came out on it._
```C++
void dp_symsync_tlm_step (
    dp_symsync_state_t * s,
    int symbol
) 
```





**Parameters:**


* `s` State with a non-NULL tlm.ctx (caller-checked). 
* `symbol` What the step returned. 




        

<hr>
## Macro Definition Documentation





### define DP\_SYMSYNC\_LOCK\_BUDGET 

_The per-decision false-transition budget the lock's verify counts are derived from, at the (pfa, pd)_ [_**dp\_symsync\_configure\_lock()**_](symsync__core_8h.md#function-dp_symsync_configure_lock) _sizes the threshold at: n\_up = dp\_det\_verify\_count(pfa, budget), n\_down = dp\_det\_verify\_count(1 - pd, budget). 1e-6 is the library's convention for a detector's own default: the Dll's declare budget at its default pfa, and the async receiver's code-lock drop._
```C++
#define DP_SYMSYNC_LOCK_BUDGET `1e-6`
```




<hr>



### define DP\_SYMSYNC\_LOCK\_EPS 

_Numerical guard added to the on-time + mid-symbol energy sum that normalizes the lock statistic, so a silent input cannot divide by zero (not tunable)._ 
```C++
#define DP_SYMSYNC_LOCK_EPS `1e-12`
```




<hr>



### define DP\_SYMSYNC\_STATE\_MAGIC 

_State-blob magic ('SYNC'); set\_state() rejects any other._ 
```C++
#define DP_SYMSYNC_STATE_MAGIC `DP_FOURCC ('S', 'Y', 'N', 'C')`
```




<hr>



### define DP\_SYMSYNC\_STATE\_VERSION 

_State-blob layout version; set\_state() rejects any other._ 
```C++
#define DP_SYMSYNC_STATE_VERSION `/* multi line expression */`
```




<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/symsync/symsync_core.h`

