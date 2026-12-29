

# File ber\_meter\_core.h



[**FileList**](files.md) **>** [**ber\_meter**](dir_88fe8aa1742881a2471cfb33f972e762.md) **>** [**ber\_meter\_core.h**](ber__meter__core_8h.md)

[Go to the source code of this file](ber__meter__core_8h_source.md)

_BerMeter — the error-rate accumulator._ [More...](#detailed-description)

* `#include "doppler/ber/ber_core.h"`
* `#include "doppler/clib_common.h"`
* `#include "doppler/detection/detection_core.h"`
* `#include "doppler/dp_state.h"`
* `#include "doppler/jm_perf.h"`
* `#include "doppler/dp_complex.h"`
* `#include <math.h>`
* `#include <stdint.h>`
* `#include "doppler/snr/snr_core.h"`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_ber\_meter\_report\_t**](structdp__ber__meter__report__t.md) <br>_An error rate with what is needed to believe it._  |
| struct | [**dp\_ber\_meter\_state\_t**](structdp__ber__meter__state__t.md) <br>_BerMeter state._  |


## Public Types

| Type | Name |
| ---: | :--- |
| enum  | [**ber\_\_meter\_\_core\_8h\_1adf764cbdea00d65edcd07bb9953ad2b7**](#enum-ber__meter__core_8h_1adf764cbdea00d65edcd07bb9953ad2b7)  <br>_The first reason not to believe a report, or that there is none: by name in Python,_ `BerMeter.verdict` _._ |




















## Public Functions

| Type | Name |
| ---: | :--- |
|  [**dp\_ber\_align\_t**](structdp__ber__align__t.md) | [**dp\_ber\_align\_detect**](#function-dp_ber_align_detect) (const float \_Complex \* rx, size\_t rx\_len, const uint8\_t \* truth, size\_t truth\_len, int m, size\_t t0, size\_t n\_marker, size\_t period, int lag\_span, double pfa) <br>_Detect the (lag, phase) alignment of_ `rx` _against a known marker._ |
|  const char \* | [**dp\_ber\_align\_why**](#function-dp_ber_align_why) (int refusal) <br>_One sentence for a DP\_BER\_REFUSAL\_\* value, for a message._  |
|  size\_t | [**dp\_ber\_marker\_place**](#function-dp_ber_marker_place) (const uint8\_t \* truth, size\_t n\_truth, const float \_Complex \* rx, size\_t n\_rx, int m, size\_t t, size\_t n\_marker, int lag\_span, double pfa, int dir) <br>_Where a marker borrowed from truth can fix an alignment at all._  |
|  int | [**dp\_ber\_meter\_align**](#function-dp_ber_meter_align) ([**dp\_ber\_meter\_state\_t**](structdp__ber__meter__state__t.md) \* state, const float \_Complex \* rx, size\_t rx\_len, size\_t t0, size\_t n\_marker, size\_t period, int lag\_span, double pfa) <br>_Detect where_ `rx` _sits against truth and REMEMBER that alignment._ |
|  [**dp\_rate\_interval\_t**](structdp__rate__interval__t.md) | [**dp\_ber\_meter\_ber**](#function-dp_ber_meter_ber) (const [**dp\_ber\_meter\_state\_t**](structdp__ber__meter__state__t.md) \* state) <br>_Gray-coded bit error rate over the scored bits, with its interval._  |
|  [**dp\_ber\_meter\_state\_t**](structdp__ber__meter__state__t.md) \* | [**dp\_ber\_meter\_create**](#function-dp_ber_meter_create) (int m, size\_t target\_errors, double conf) <br>_Create a meter for constellation_ `m` _stopping at_`target_errors` _._ |
|  void | [**dp\_ber\_meter\_destroy**](#function-dp_ber_meter_destroy) ([**dp\_ber\_meter\_state\_t**](structdp__ber__meter__state__t.md) \* state) <br>_Free a meter and its owned truth copy._  |
|  [**dp\_ber\_align\_t**](structdp__ber__align__t.md) | [**dp\_ber\_meter\_detect**](#function-dp_ber_meter_detect) (const [**dp\_ber\_meter\_state\_t**](structdp__ber__meter__state__t.md) \* state, const float \_Complex \* rx, size\_t rx\_len, size\_t t0, size\_t n\_marker, size\_t period, int lag\_span, double pfa) <br>_Pure detection: returns the alignment without touching state._  |
|  double | [**dp\_ber\_meter\_get\_align\_margin\_db**](#function-dp_ber_meter_get_align_margin_db) (const [**dp\_ber\_meter\_state\_t**](structdp__ber__meter__state__t.md) \* state) <br>_Headroom of the stored alignment over its threshold._  |
|  size\_t | [**dp\_ber\_meter\_get\_align\_occurrences**](#function-dp_ber_meter_get_align_occurrences) (const [**dp\_ber\_meter\_state\_t**](structdp__ber__meter__state__t.md) \* state) <br>_Marker occurrences combined by the stored alignment._  |
|  int | [**dp\_ber\_meter\_get\_align\_ok**](#function-dp_ber_meter_get_align_ok) (const [**dp\_ber\_meter\_state\_t**](structdp__ber__meter__state__t.md) \* state) <br>_Is the stored alignment trustworthy?_  |
|  int | [**dp\_ber\_meter\_get\_align\_refusal**](#function-dp_ber_meter_get_align_refusal) (const [**dp\_ber\_meter\_state\_t**](structdp__ber__meter__state__t.md) \* state) <br>_Why there is no alignment to score with._  |
|  double | [**dp\_ber\_meter\_get\_align\_runner\_db**](#function-dp_ber_meter_get_align_runner_db) (const [**dp\_ber\_meter\_state\_t**](structdp__ber__meter__state__t.md) \* state) <br>_Peak over runner-up of the stored alignment, dB._  |
|  int | [**dp\_ber\_meter\_get\_align\_saturated**](#function-dp_ber_meter_get_align_saturated) (const [**dp\_ber\_meter\_state\_t**](structdp__ber__meter__state__t.md) \* state) <br>_Did the stored alignment's peak sit on a search edge?_  |
|  size\_t | [**dp\_ber\_meter\_get\_align\_slips**](#function-dp_ber_meter_get_align_slips) (const [**dp\_ber\_meter\_state\_t**](structdp__ber__meter__state__t.md) \* state) <br>_Cycle slips seen by the stored alignment._  |
|  double | [**dp\_ber\_meter\_get\_align\_stat**](#function-dp_ber_meter_get_align_stat) (const [**dp\_ber\_meter\_state\_t**](structdp__ber__meter__state__t.md) \* state) <br>_Detection statistic at the stored alignment's peak._  |
|  size\_t | [**dp\_ber\_meter\_get\_bit\_errors**](#function-dp_ber_meter_get_bit_errors) (const [**dp\_ber\_meter\_state\_t**](structdp__ber__meter__state__t.md) \* state) <br>_Gray-coded bit errors counted so far._  |
|  size\_t | [**dp\_ber\_meter\_get\_bits**](#function-dp_ber_meter_get_bits) (const [**dp\_ber\_meter\_state\_t**](structdp__ber__meter__state__t.md) \* state) <br>_Bits scored so far._  |
|  double | [**dp\_ber\_meter\_get\_conf**](#function-dp_ber_meter_get_conf) (const [**dp\_ber\_meter\_state\_t**](structdp__ber__meter__state__t.md) \* state) <br>_Two-sided confidence level used by ser() and ber()._  |
|  int | [**dp\_ber\_meter\_get\_enough**](#function-dp_ber_meter_get_enough) (const [**dp\_ber\_meter\_state\_t**](structdp__ber__meter__state__t.md) \* state) <br>_Has the error target been reached? The inverse-binomial stop._  |
|  size\_t | [**dp\_ber\_meter\_get\_errors**](#function-dp_ber_meter_get_errors) (const [**dp\_ber\_meter\_state\_t**](structdp__ber__meter__state__t.md) \* state) <br>_Symbol errors counted so far._  |
|  int | [**dp\_ber\_meter\_get\_lag**](#function-dp_ber_meter_get_lag) (const [**dp\_ber\_meter\_state\_t**](structdp__ber__meter__state__t.md) \* state) <br>_Lag of the stored alignment._  |
|  int | [**dp\_ber\_meter\_get\_m**](#function-dp_ber_meter_get_m) (const [**dp\_ber\_meter\_state\_t**](structdp__ber__meter__state__t.md) \* state) <br>_Constellation order._  |
|  double | [**dp\_ber\_meter\_get\_phase**](#function-dp_ber_meter_get_phase) (const [**dp\_ber\_meter\_state\_t**](structdp__ber__meter__state__t.md) \* state) <br>_Absolute constellation rotation of the stored alignment._  |
|  size\_t | [**dp\_ber\_meter\_get\_skipped**](#function-dp_ber_meter_get_skipped) (const [**dp\_ber\_meter\_state\_t**](structdp__ber__meter__state__t.md) \* state) <br>_Symbols skipped by score()._  |
|  void | [**dp\_ber\_meter\_get\_state**](#function-dp_ber_meter_get_state) (const [**dp\_ber\_meter\_state\_t**](structdp__ber__meter__state__t.md) \* state, void \* blob) <br>_Serialize the counters, the alignment and the last verdict._  |
|  size\_t | [**dp\_ber\_meter\_get\_symbols**](#function-dp_ber_meter_get_symbols) (const [**dp\_ber\_meter\_state\_t**](structdp__ber__meter__state__t.md) \* state) <br>_Symbols scored so far._  |
|  size\_t | [**dp\_ber\_meter\_get\_target\_errors**](#function-dp_ber_meter_get_target_errors) (const [**dp\_ber\_meter\_state\_t**](structdp__ber__meter__state__t.md) \* state) <br>_The inverse-binomial stop condition._  |
|  [**dp\_rate\_interval\_t**](structdp__rate__interval__t.md) | [**dp\_ber\_meter\_interval**](#function-dp_ber_meter_interval) (const [**dp\_ber\_meter\_state\_t**](structdp__ber__meter__state__t.md) \* state, size\_t errors, size\_t symbols) <br>_Exact confidence interval for error/trial counts from ELSEWHERE._  |
|  [**dp\_ber\_loss\_t**](structdp__ber__loss__t.md) | [**dp\_ber\_meter\_loss**](#function-dp_ber_meter_loss) (const [**dp\_ber\_meter\_state\_t**](structdp__ber__meter__state__t.md) \* state, double esn0\_db) <br>_Implementation loss against the coherent bound, with its interval._  |
|  int64\_t | [**dp\_ber\_meter\_marker\_place**](#function-dp_ber_meter_marker_place) (const [**dp\_ber\_meter\_state\_t**](structdp__ber__meter__state__t.md) \* state, const float \_Complex \* rx, size\_t rx\_len, size\_t t0, size\_t n\_marker, int lag\_span, double pfa) <br>_The first stretch of the truth, from_ `t0` _on, that can fix an alignment: where to put align()'s marker._ |
|  [**dp\_ber\_meter\_report\_t**](structdp__ber__meter__report__t.md) | [**dp\_ber\_meter\_measure**](#function-dp_ber_meter_measure) ([**dp\_ber\_meter\_state\_t**](structdp__ber__meter__state__t.md) \* state, const float \_Complex \* rx, size\_t rx\_len, double esn0\_db, size\_t start, size\_t n\_marker, int lag\_span, double pfa) <br>_Measure one burst: place a marker, align, score, and report._  |
|  [**dp\_ber\_meter\_report\_t**](structdp__ber__meter__report__t.md) | [**dp\_ber\_meter\_report**](#function-dp_ber_meter_report) ([**dp\_ber\_meter\_state\_t**](structdp__ber__meter__state__t.md) \* state, double esn0\_db) <br>_The report on what has been accumulated, by measure() or score()._  |
|  void | [**dp\_ber\_meter\_reset**](#function-dp_ber_meter_reset) ([**dp\_ber\_meter\_state\_t**](structdp__ber__meter__state__t.md) \* state) <br>_Zero the running counters; keep the configuration and the truth._  |
|  size\_t | [**dp\_ber\_meter\_score**](#function-dp_ber_meter_score) ([**dp\_ber\_meter\_state\_t**](structdp__ber__meter__state__t.md) \* state, const float \_Complex \* rx, size\_t rx\_len, size\_t lo, size\_t hi) <br>_Score_ `rx[lo .. hi)` _against the truth and accumulate the counters._ |
|  [**dp\_rate\_interval\_t**](structdp__rate__interval__t.md) | [**dp\_ber\_meter\_ser**](#function-dp_ber_meter_ser) (const [**dp\_ber\_meter\_state\_t**](structdp__ber__meter__state__t.md) \* state) <br>_Symbol error rate over the scored symbols, with its exact interval._  |
|  void | [**dp\_ber\_meter\_set\_align**](#function-dp_ber_meter_set_align) ([**dp\_ber\_meter\_state\_t**](structdp__ber__meter__state__t.md) \* state, [**dp\_ber\_align\_t**](structdp__ber__align__t.md) align, size\_t t0, size\_t n\_marker, size\_t period) <br>_Install an alignment detected elsewhere (e.g. by_ [_**dp\_ber\_align\_detect()**_](ber__meter__core_8h.md#function-dp_ber_align_detect) _on a different buffer), with the marker geometry that produced it, so_[_**dp\_ber\_meter\_score()**_](ber__meter__core_8h.md#function-dp_ber_meter_score) _can use it._ |
|  int | [**dp\_ber\_meter\_set\_state**](#function-dp_ber_meter_set_state) ([**dp\_ber\_meter\_state\_t**](structdp__ber__meter__state__t.md) \* state, const void \* blob) <br>_Restore the counters, the alignment and the last verdict._  |
|  int | [**dp\_ber\_meter\_set\_truth**](#function-dp_ber_meter_set_truth) ([**dp\_ber\_meter\_state\_t**](structdp__ber__meter__state__t.md) \* state, const uint8\_t \* truth, size\_t truth\_len) <br>_Install the transmitted symbol sequence this meter scores against._  |
|  size\_t | [**dp\_ber\_meter\_state\_bytes**](#function-dp_ber_meter_state_bytes) (const [**dp\_ber\_meter\_state\_t**](structdp__ber__meter__state__t.md) \* state) <br>_Size in bytes of the meter's serialized state blob._  |
|  const char \* | [**dp\_ber\_verdict\_why**](#function-dp_ber_verdict_why) (int verdict) <br>_One sentence for a DP\_BER\_VERDICT\_\* value, for a message._  |



























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_BER\_ESN0\_NONE**](ber__meter__core_8h.md#define-dp_ber_esn0_none)  `NAN`<br>[_**dp\_ber\_meter\_measure()**_](ber__meter__core_8h.md#function-dp_ber_meter_measure) _'s_`esn0_db` _when it is not known._ |
| define  | [**DP\_BER\_EVM\_AGREE\_DB**](ber__meter__core_8h.md#define-dp_ber_evm_agree_db)  `2.0`<br>_How far the EVM may sit from_ [_**dp\_ber\_evm\_ideal\_db()**_](ber__core_8h.md#function-dp_ber_evm_ideal_db) _, dB: under it at the stated Es/N0, over it at the blind one. Decision errors pull an ideal stream up to 0.8 dB under (QPSK at 4 dB, 8PSK at 9), and six times its spread on 544 symbols, 0.19 dB, is the rest. The ber\_meter report prints both._ |
| define  | [**DP\_BER\_M2M4\_AGREE\_DB**](ber__meter__core_8h.md#define-dp_ber_m2m4_agree_db)  `3.0`<br>_How far the blind Es/N0 may sit from the stated one, dB: over five times its spread on 544 ideal symbols of BPSK at 4 dB, 0.52 dB. The ber\_meter report prints the spreads._  |
| define  | [**DP\_BER\_METER\_STATE\_MAGIC**](ber__meter__core_8h.md#define-dp_ber_meter_state_magic)  `[**DP\_FOURCC**](dp__state_8h.md#define-dp_fourcc) ('B', 'E', 'R', 'M')`<br>_State-blob magic tag for a BerMeter ("BERM")._  |
| define  | [**DP\_BER\_METER\_STATE\_VERSION**](ber__meter__core_8h.md#define-dp_ber_meter_state_version)  `2u`<br>_State-blob layout version for a BerMeter._  |

## Detailed Description


Owns the transmitted reference, the running error counters, the marker-based alignment detector and the exact confidence interval. A caller loops bursts until the ERROR target is met and reads a defensible rate off the end:



```C++
dp_ber_meter_state_t *m = dp_ber_meter_create (4, 200, 0.99);
dp_ber_meter_set_truth (m, truth, nsym);
while (!dp_ber_meter_get_enough (m))
  {
    size_t n = run_receiver (rx);
    if (dp_ber_meter_align (m, rx, n, t0, 0, 0, 0, 0.0))
      dp_ber_meter_score (m, rx, n, lo, n);
  }
dp_rate_interval_t ser = dp_ber_meter_ser (m);
dp_ber_meter_destroy (m);
```



The three gates a result has to pass, and why each exists, are on [**ber/ber\_core.h**](ber__core_8h.md). The one rule this file enforces by construction: the alignment handed to [**dp\_ber\_meter\_score()**](ber__meter__core_8h.md#function-dp_ber_meter_score) is DETECTED by [**dp\_ber\_meter\_align()**](ber__meter__core_8h.md#function-dp_ber_meter_align), never searched by minimising the error count. 


    
## Public Types Documentation




### enum ber\_\_meter\_\_core\_8h\_1adf764cbdea00d65edcd07bb9953ad2b7 

_The first reason not to believe a report, or that there is none: by name in Python,_ `BerMeter.verdict` _._
```C++
enum ber__meter__core_8h_1adf764cbdea00d65edcd07bb9953ad2b7 {
    DP_BER_VERDICT_UNMEASURED = 0,
    DP_BER_VERDICT_OK = 1,
    DP_BER_VERDICT_REFUSED = 2,
    DP_BER_VERDICT_NO_SYMBOLS = 3,
    DP_BER_VERDICT_EVM_TOO_GOOD = 4,
    DP_BER_VERDICT_BEATS_THEORY = 5,
    DP_BER_VERDICT_SNR_OFF = 6,
    DP_BER_VERDICT_SCATTERED = 7,
    DP_BER_VERDICT_FEW_ERRORS = 8
};
```




<hr>
## Public Functions Documentation




### function dp\_ber\_align\_detect 

_Detect the (lag, phase) alignment of_ `rx` _against a known marker._
```C++
dp_ber_align_t dp_ber_align_detect (
    const float _Complex * rx,
    size_t rx_len,
    const uint8_t * truth,
    size_t truth_len,
    int m,
    size_t t0,
    size_t n_marker,
    size_t period,
    int lag_span,
    double pfa
) 
```



The free-function form, needing only the truth sequence — BerMeter.align() is the stateful spelling. The marker is `truth[t0 .. t0 + n_marker)`, optionally repeating every `period` symbols; repeats are combined NON-COHERENTLY, which raises the processing gain and exposes cycle slips. The noise floor is estimated from the off-peak lags themselves (a CFAR reference), so nothing needs to know the Es/N0.


The peak's phase is the ABSOLUTE constellation rotation, so there is no residual M-fold ambiguity left to search: the marker resolves it. That is what removes the `min over rotation` bias from an error count. The processing gain is `sqrt(2*K*L)`, so a marker too short to identify an alignment simply cannot clear the threshold and reports `ok = 0` — the intended behaviour, and the opposite of returning a plausible wrong lag.


The threshold is the statistic's null law at `pfa` over the whole search, with the floor as uncertain as its lags leave it: det\_threshold\_f\_dof() on 2 degrees of freedom a correlation for m &gt;= 3, where a marker against unrelated symbols is circular, and on 1 at m = 2, where both are +/-1 on one axis (doppler#2496). A narrow search has few reference lags and pays for them with a longer marker (doppler#3568).


That rate is for a marker that looks random at every other lag, as a stretch of data or a PN code does. A marker with a pattern of its own is outside it: an alternating preamble agrees with itself two symbols away almost as well as at the true lag, so it can find a region but not say which repeat it is. Settle that from what the frame carries next, its start sequence, header and check. How to choose a marker, and what to do on a refusal: docs/guide/error-rates.md.




**Parameters:**


* `rx` Recovered symbols. 
* `rx_len` How many. 
* `truth` Transmitted symbol indices (0..m-1). 
* `truth_len` How many. 
* `m` Constellation order. 
* `t0` Truth index of the marker's first occurrence. 
* `n_marker` Marker length in symbols; 0 selects DP\_BER\_SYNC\_SYMS. 
* `period` Repeat period in symbols; 0 for a single occurrence. 
* `lag_span` Search half-width; 0 selects DP\_BER\_LAG\_SPAN. 
* `pfa` Whole-search false-alarm probability; 0 selects 1e-6. 



**Returns:**

The alignment, with `ok` saying whether to believe it. 





        

<hr>



### function dp\_ber\_align\_why 

_One sentence for a DP\_BER\_REFUSAL\_\* value, for a message._ 
```C++
const char * dp_ber_align_why (
    int refusal
) 
```





**Parameters:**


* `refusal` [**dp\_ber\_align\_t**](structdp__ber__align__t.md)'s `refusal`. 



**Returns:**

A static string; an unknown value reads as nothing tried. 





        

<hr>



### function dp\_ber\_marker\_place 

_Where a marker borrowed from truth can fix an alignment at all._ 
```C++
size_t dp_ber_marker_place (
    const uint8_t * truth,
    size_t n_truth,
    const float _Complex * rx,
    size_t n_rx,
    int m,
    size_t t,
    size_t n_marker,
    int lag_span,
    double pfa,
    int dir
) 
```



A blind marker (`sym = NULL`, `period = 0`) is a stretch of truth, and whether a stretch can fix an alignment is first a property of the truth: a run of identical symbols (a code-only window, an idle pattern, a preamble of ones) correlates the same at every lag, so no Es/N0 makes its peak unique. dp\_ber\_sync() then refuses, correctly, and a caller that placed its marker at a fixed offset loses the burst for a reason that is about where it looked, not about the receiver.


So this asks the detector itself. Starting at `t`, it replays truth noiselessly over the marker and the lag search either side, and runs [**dp\_ber\_align\_detect()**](ber__meter__core_8h.md#function-dp_ber_align_detect) on that replay with the same marker length, span and Pfa. Where `t` already is resolvable it is returned unchanged, so a caller that never sat near a degenerate stretch measures the same symbols as before.


A clean replay is not enough: the noise lifts the floor the peak is judged against, by an amount that depends on the true lag, which is not known here. So the stretch is judged at the worst lag in the span and at the noise measured on `rx`, the peak taken low by as many sigmas as `pfa` allows. The derivation is beside the code.


`rx` NULL is the noiseless case (`s2 = 0`), for a caller asking only whether the truth itself can align. A window shorter than M2M4 can read (20 symbols) reads as all noise and is refused.


Steps are half a marker, toward `dir`, until the marker would leave the truth. Single occurrences only (`period = 0`), as every caller syncs; a repeating marker would replay its K occurrences and add `n s2` per occurrence to the per-occurrence floor.




**Parameters:**


* `truth` Transmitted symbol indices (0..m-1). 
* `n_truth` How many. 
* `rx` The received symbols the caller will sync, indexed as the truth is up to the lag (`rx[i]` carries `truth[i + lag]`), or NULL for the noiseless question. 
* `n_rx` How many. 
* `m` Constellation order. 
* `t` The caller's preferred marker start. 
* `n_marker` Marker length; 0 selects DP\_BER\_SYNC\_SYMS. 
* `lag_span` The lag search half-width the caller will sync with; 0 selects DP\_BER\_LAG\_SPAN. 
* `pfa` The Pfa the caller will sync with; 0 selects DP\_BER\_SYNC\_PFA. 
* `dir` +1 to look later in the record, -1 earlier. 



**Returns:**

The marker start to use, or SIZE\_MAX when no stretch in that direction can fix an alignment. 





        

<hr>



### function dp\_ber\_meter\_align 

_Detect where_ `rx` _sits against truth and REMEMBER that alignment._
```C++
int dp_ber_meter_align (
    dp_ber_meter_state_t * state,
    const float _Complex * rx,
    size_t rx_len,
    size_t t0,
    size_t n_marker,
    size_t period,
    int lag_span,
    double pfa
) 
```



Correlates the known marker `truth[t0 .. t0 + n_marker)` against `rx` over a span of lags, gates the peak with a false-alarm probability, and stores the winning lag, absolute carrier phase and marker geometry on the meter so score() later uses exactly this detection — never a lag searched to minimise the error count. The peak's phase is the ABSOLUTE constellation rotation, so no M-fold ambiguity is left to resolve; a marker too short to clear the gate reports failure rather than a plausible wrong lag. Read the outcome through `align_ok`, `lag`, `phase` and `align_margin_db`.




**Parameters:**


* `state` Must be non-NULL, with truth installed by set\_truth(). 
* `rx` Recovered symbols to align against the truth. 
* `rx_len` How many recovered symbols. 
* `t0` Truth index of the marker's first occurrence. 
* `n_marker` Marker length in symbols; 0 selects DP\_BER\_SYNC\_SYMS. 
* `period` Repeat period in symbols; 0 for a single occurrence. 
* `lag_span` Search half-width in symbols; 0 selects DP\_BER\_LAG\_SPAN. 
* `pfa` Whole-search false-alarm probability; 0 selects 1e-6. 



**Returns:**

1 when the detection passed its false-alarm gate, else 0. 
```C++
>>> import numpy as np
>>> from doppler.ber import BerMeter
>>> rng = np.random.default_rng(0)
>>> truth = rng.integers(0, 4, size=600).astype(np.uint8)
>>> ang = 2 * np.pi * truth / 4 + np.pi / 4
>>> rx = np.exp(1j * ang).astype(np.complex64)
>>> met = BerMeter(m=4)
>>> met.set_truth(truth)
>>> met.align(rx, n_marker=64)     # correlate a 64-symbol marker
1
>>> met.lag, met.align_ok          # detected, so score() is valid
(0, 1)
```
 





        

<hr>



### function dp\_ber\_meter\_ber 

_Gray-coded bit error rate over the scored bits, with its interval._ 
```C++
dp_rate_interval_t dp_ber_meter_ber (
    const dp_ber_meter_state_t * state
) 
```



The same exact statistics as ser(), counted over Gray-coded bits rather than symbols, so a QPSK/8PSK symbol error contributes as many bit errors as its Gray labels differ by. Assert on `lo`, never on `p_hat`.




**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

A RateInterval record — `(p_hat, lo, hi, rel, conf, errors, symbols)` — the bit error rate with its exact two-sided limits (`errors` and `symbols` are bit counts here). 
```C++
>>> import numpy as np
>>> from doppler.ber import BerMeter
>>> rng = np.random.default_rng(1)
>>> truth = rng.integers(0, 4, size=800).astype(np.uint8)
>>> ang = 2 * np.pi * truth / 4 + np.pi / 4
>>> rx = np.exp(1j * ang).astype(np.complex64)
>>> rx[200:260:5] *= -1            # corrupt 12 symbols
>>> met = BerMeter(m=4)
>>> met.set_truth(truth)
>>> met.align(rx, n_marker=64)
1
>>> _ = met.score(rx)
>>> r = met.ber()                  # as ser(), but over bits
>>> r.errors, r.symbols
(24, 1472)
>>> round(r.lo, 4)
0.009
```
 





        

<hr>



### function dp\_ber\_meter\_create 

_Create a meter for constellation_ `m` _stopping at_`target_errors` _._
```C++
dp_ber_meter_state_t * dp_ber_meter_create (
    int m,
    size_t target_errors,
    double conf
) 
```





**Parameters:**


* `m` Constellation order (2, 4, 8). 
* `target_errors` Inverse-binomial stop condition; 0 selects 200. 
* `conf` Two-sided confidence level; 0 selects 0.99. 



**Returns:**

Heap-allocated meter with no truth installed and all counters and the stored alignment zeroed (so `align_ok` reads 0 and `lag`/`phase` read 0 before the first align()), or NULL when `m` is not 2, 4 or 8 or `conf` is outside (0, 1) and not 0. Release with [**dp\_ber\_meter\_destroy()**](ber__meter__core_8h.md#function-dp_ber_meter_destroy). 





        

<hr>



### function dp\_ber\_meter\_destroy 

_Free a meter and its owned truth copy._ 
```C++
void dp_ber_meter_destroy (
    dp_ber_meter_state_t * state
) 
```





**Parameters:**


* `state` Meter from [**dp\_ber\_meter\_create()**](ber__meter__core_8h.md#function-dp_ber_meter_create); NULL is a no-op. 




        

<hr>



### function dp\_ber\_meter\_detect 

_Pure detection: returns the alignment without touching state._ 
```C++
dp_ber_align_t dp_ber_meter_detect (
    const dp_ber_meter_state_t * state,
    const float _Complex * rx,
    size_t rx_len,
    size_t t0,
    size_t n_marker,
    size_t period,
    int lag_span,
    double pfa
) 
```



[**dp\_ber\_meter\_align()**](ber__meter__core_8h.md#function-dp_ber_meter_align) is the stateful spelling the Python binding uses. The marker comes from the truth installed by [**dp\_ber\_meter\_set\_truth()**](ber__meter__core_8h.md#function-dp_ber_meter_set_truth).




**Parameters:**


* `state` Must be non-NULL, with truth installed. 
* `rx` Recovered symbols. 
* `rx_len` How many. 
* `t0` Truth index of the marker's first occurrence. 
* `n_marker` Marker length in symbols; 0 selects DP\_BER\_SYNC\_SYMS. 
* `period` Repeat period in symbols; 0 for a single occurrence. 
* `lag_span` Search half-width; 0 selects DP\_BER\_LAG\_SPAN. 
* `pfa` Whole-search false-alarm probability; 0 selects 1e-6. 



**Returns:**

The alignment, with `ok` saying whether to believe it. 





        

<hr>



### function dp\_ber\_meter\_get\_align\_margin\_db 

_Headroom of the stored alignment over its threshold._ 
```C++
double dp_ber_meter_get_align_margin_db (
    const dp_ber_meter_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

`20*log10(stat/threshold)` in dB; -inf when a detection found no usable peak, 0 before the first align(). 





        

<hr>



### function dp\_ber\_meter\_get\_align\_occurrences 

_Marker occurrences combined by the stored alignment._ 
```C++
size_t dp_ber_meter_get_align_occurrences (
    const dp_ber_meter_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

Occurrence count K; 0 before the first align() and on a failed search. 





        

<hr>



### function dp\_ber\_meter\_get\_align\_ok 

_Is the stored alignment trustworthy?_ 
```C++
int dp_ber_meter_get_align_ok (
    const dp_ber_meter_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

1 when the peak beat its threshold, was not on a search edge and stood at least 3 dB over the runner-up, and the truth it came from is installed, else 0 (including before the first align()). 





        

<hr>



### function dp\_ber\_meter\_get\_align\_refusal 

_Why there is no alignment to score with._ 
```C++
int dp_ber_meter_get_align_refusal (
    const dp_ber_meter_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

A DP\_BER\_REFUSAL\_\* value: the last align()'s, or DP\_BER\_REFUSAL\_WRONG\_TRUTH while its truth is not installed. 





        

<hr>



### function dp\_ber\_meter\_get\_align\_runner\_db 

_Peak over runner-up of the stored alignment, dB._ 
```C++
double dp_ber_meter_get_align_runner_db (
    const dp_ber_meter_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

Ambiguity margin in dB (+inf when every off-peak lag is zero); 0 before the first align() and on a failed search. 





        

<hr>



### function dp\_ber\_meter\_get\_align\_saturated 

_Did the stored alignment's peak sit on a search edge?_ 
```C++
int dp_ber_meter_get_align_saturated (
    const dp_ber_meter_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

1 when the peak was at +/-lag\_span (widen the span), else 0. 





        

<hr>



### function dp\_ber\_meter\_get\_align\_slips 

_Cycle slips seen by the stored alignment._ 
```C++
size_t dp_ber_meter_get_align_slips (
    const dp_ber_meter_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

Occurrences whose phase differed from the peak's by more than pi/m; 0 before the first align(). 





        

<hr>



### function dp\_ber\_meter\_get\_align\_stat 

_Detection statistic at the stored alignment's peak._ 
```C++
double dp_ber_meter_get_align_stat (
    const dp_ber_meter_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

The normalized statistic R (dimensionless); 0 before the first align() and on a detection that found no peak. 





        

<hr>



### function dp\_ber\_meter\_get\_bit\_errors 

_Gray-coded bit errors counted so far._ 
```C++
size_t dp_ber_meter_get_bit_errors (
    const dp_ber_meter_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

Accumulated bit-error count; 0 after create() or reset(). 





        

<hr>



### function dp\_ber\_meter\_get\_bits 

_Bits scored so far._ 
```C++
size_t dp_ber_meter_get_bits (
    const dp_ber_meter_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

Scored symbols times log2(m); 0 after create() or reset(). 





        

<hr>



### function dp\_ber\_meter\_get\_conf 

_Two-sided confidence level used by ser() and ber()._ 
```C++
double dp_ber_meter_get_conf (
    const dp_ber_meter_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

create()'s level, or 0.99 when it was 0. 





        

<hr>



### function dp\_ber\_meter\_get\_enough 

_Has the error target been reached? The inverse-binomial stop._ 
```C++
int dp_ber_meter_get_enough (
    const dp_ber_meter_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

1 once the symbol-error count has reached target\_errors, else 0. Bit errors do not count toward it. 





        

<hr>



### function dp\_ber\_meter\_get\_errors 

_Symbol errors counted so far._ 
```C++
size_t dp_ber_meter_get_errors (
    const dp_ber_meter_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

Accumulated symbol-error count; 0 after create() or reset(). 





        

<hr>



### function dp\_ber\_meter\_get\_lag 

_Lag of the stored alignment._ 
```C++
int dp_ber_meter_get_lag (
    const dp_ber_meter_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

`rx[i]` carries `truth[i + lag]`, in symbols; 0 before the first align() or set\_align(). 





        

<hr>



### function dp\_ber\_meter\_get\_m 

_Constellation order._ 
```C++
int dp_ber_meter_get_m (
    const dp_ber_meter_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

The order passed to create(): 2, 4 or 8. 





        

<hr>



### function dp\_ber\_meter\_get\_phase 

_Absolute constellation rotation of the stored alignment._ 
```C++
double dp_ber_meter_get_phase (
    const dp_ber_meter_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

Residual rotation in radians, between -pi and pi; 0 before the first align() or set\_align(). 





        

<hr>



### function dp\_ber\_meter\_get\_skipped 

_Symbols skipped by score()._ 
```C++
size_t dp_ber_meter_get_skipped (
    const dp_ber_meter_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

Symbols excluded because a marker occurrence covered them or their truth index fell outside the installed sequence. 





        

<hr>



### function dp\_ber\_meter\_get\_state 

_Serialize the counters, the alignment and the last verdict._ 
```C++
void dp_ber_meter_get_state (
    const dp_ber_meter_state_t * state,
    void * blob
) 
```



Configuration (m, target\_errors, conf) and the truth sequence are not included.




**Parameters:**


* `state` Must be non-NULL. 
* `blob` Destination, at least [**dp\_ber\_meter\_state\_bytes()**](ber__meter__core_8h.md#function-dp_ber_meter_state_bytes) bytes. 




        

<hr>



### function dp\_ber\_meter\_get\_symbols 

_Symbols scored so far._ 
```C++
size_t dp_ber_meter_get_symbols (
    const dp_ber_meter_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

Accumulated scored-symbol count; 0 after create() or reset(). 





        

<hr>



### function dp\_ber\_meter\_get\_target\_errors 

_The inverse-binomial stop condition._ 
```C++
size_t dp_ber_meter_get_target_errors (
    const dp_ber_meter_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

Symbol-error target: create()'s value, or 200 when it was 0. 





        

<hr>



### function dp\_ber\_meter\_interval 

_Exact confidence interval for error/trial counts from ELSEWHERE._ 
```C++
dp_rate_interval_t dp_ber_meter_interval (
    const dp_ber_meter_state_t * state,
    size_t errors,
    size_t symbols
) 
```



The pure-function face of the meter's statistics, at this meter's own confidence level: hand it any error and trial counts and it returns the same exact Gamma/chi-square interval ser() would, with quantiles from doppler's own inverse regularized incomplete gamma rather than a normal approximation, so it stays honest at the small error counts where a Wald interval is worst. Assert on `lo`, never on `p_hat`.




**Parameters:**


* `state` Must be non-NULL. 
* `errors` Errors counted, `r`. 
* `symbols` Trials counted, `N` (symbols, or bits for a BER). 



**Returns:**

A RateInterval record — `(p_hat, lo, hi, rel, conf, errors, symbols)` — the unbiased rate with its exact two-sided limits. 
```C++
>>> from doppler.ber import BerMeter
>>> met = BerMeter(m=4, conf=0.99)
>>> ci = met.interval(errors=8, symbols=20000)   # external counts
>>> round(ci.p_hat, 6), round(ci.lo, 6), round(ci.hi, 6)
(0.00035, 0.000129, 0.000857)
```
 





        

<hr>



### function dp\_ber\_meter\_loss 

_Implementation loss against the coherent bound, with its interval._ 
```C++
dp_ber_loss_t dp_ber_meter_loss (
    const dp_ber_meter_state_t * state,
    double esn0_db
) 
```



[**dp\_ber\_loss\_db()**](ber__core_8h.md#function-dp_ber_loss_db) of ser(): the rate and both of its limits, each read through the theory curve. The interval is at the meter's own confidence. With no errors counted there is no loss to state, but `hi` still holds: the most the receiver can be losing.




**Parameters:**


* `state` Must be non-NULL. 
* `esn0_db` Matched-filter Es/N0 of the measurement, dB. 



**Returns:**

The loss in dB. A field is NAN where its rate is off the curve, as [**dp\_ber\_esn0\_db\_for\_ser()**](ber__core_8h.md#function-dp_ber_esn0_db_for_ser) is. 
```C++
>>> import math
>>> import numpy as np
>>> from doppler.ber import BerMeter
>>> rng = np.random.default_rng(0)
>>> truth = rng.integers(0, 4, size=600).astype(np.uint8)
>>> rx = np.exp(1j * (np.pi / 2 * truth + np.pi / 4))
>>> met = BerMeter(m=4)
>>> met.set_truth(truth)
>>> met.align(rx.astype(np.complex64), n_marker=64)
1
>>> met.score(rx.astype(np.complex64))
536
>>> loss = met.loss(esn0_db=12.0)       # no errors in 536 symbols
>>> math.isnan(loss.loss_db), round(loss.hi, 2)
(True, 3.61)
```
 





        

<hr>



### function dp\_ber\_meter\_marker\_place 

_The first stretch of the truth, from_ `t0` _on, that can fix an alignment: where to put align()'s marker._
```C++
int64_t dp_ber_meter_marker_place (
    const dp_ber_meter_state_t * state,
    const float _Complex * rx,
    size_t rx_len,
    size_t t0,
    size_t n_marker,
    int lag_span,
    double pfa
) 
```



Data that repeats, such as an idle pattern or a preamble of ones, looks the same at many lags, so a marker on it is refused at any Es/N0. This steps over such stretches. [**dp\_ber\_marker\_place()**](ber__meter__core_8h.md#function-dp_ber_marker_place) on the installed truth.




**Parameters:**


* `state` Must be non-NULL. 
* `rx` The burst to be aligned; its own noise is what the marker has to stand out of. 
* `rx_len` How many; 0 asks about the truth alone. 
* `t0` The preferred start. 
* `n_marker` Marker length; 0 selects 256. 
* `lag_span` Lags searched either side; 0 selects 200. 
* `pfa` False-alarm probability of the search; 0 selects 1e-6. 



**Returns:**

The marker start to hand to align() as `t0`, or -1 when no stretch from there on can fix an alignment. 
```C++
>>> import numpy as np
>>> from doppler.ber import BerMeter
>>> rng = np.random.default_rng(0)
>>> truth = rng.integers(0, 2, size=4000).astype(np.uint8)
>>> truth[:1000] = 1                    # an idle pattern first
>>> rx = (1.0 - 2.0 * truth).astype(np.complex64)
>>> met = BerMeter(m=2)
>>> met.set_truth(truth)
>>> met.align(rx), met.align_refusal    # on the idle pattern
(0, 'not_detected')
>>> met.align(rx, t0=met.marker_place(rx)), met.align_refusal
(1, 'none')
```
 





        

<hr>



### function dp\_ber\_meter\_measure 

_Measure one burst: place a marker, align, score, and report._ 
```C++
dp_ber_meter_report_t dp_ber_meter_measure (
    dp_ber_meter_state_t * state,
    const float _Complex * rx,
    size_t rx_len,
    double esn0_db,
    size_t start,
    size_t n_marker,
    int lag_span,
    double pfa
) 
```



The shortest call is `measure(rx)`: the received symbols, and the known ones installed by set\_truth(). It accumulates, so call it once a burst and read the last report.


The alignment is detected on a marker, a stretch of the truth that is then left out of the score, or the burst is refused. It is never scored at a guessed lag. A refused burst is counted in `refused`, its symbols are in no rate, and the verdict stays "refused" until reset().


**A receiver's pull-in is scored unless you leave it out.** The symbols before its loops settle are worse than the rest, and the call cannot tell them from a bad receiver's. Pass as `start` the later of [**dp\_ber\_lock\_window()**](ber__core_8h.md#function-dp_ber_lock_window)'s `at`, where the receiver publishes lock flags, and [**dp\_ber\_settle\_syms()**](ber__core_8h.md#function-dp_ber_settle_syms) of its loop bandwidths.


The marker lies a lag span past `start` and the score begins after it, at symbol 456 with the defaults and no lag. A burst that ends sooner is refused as "too\_short", and `least` is the length it needed.




**Parameters:**


* `state` Must be non-NULL. 
* `rx` Recovered symbols. 
* `rx_len` How many. 
* `esn0_db` Matched-filter Es/N0, dB, where it is known: the report then has the theory and the loss, and the verdict uses them. Left out (NaN), they are NaN. 
* `start` First symbol that may be scored. 
* `n_marker` Marker length; 0 selects 256. 
* `lag_span` Lags searched either side; 0 selects 200. 
* `pfa` Chance that unrelated symbols align, over the whole search; 0 selects 1e-6. 



**Returns:**

The report on everything accumulated so far. 
```C++
>>> import numpy as np
>>> from doppler.ber import BerMeter
>>> rng = np.random.default_rng(0)
>>> truth = rng.integers(0, 2, size=20000).astype(np.uint8)
>>> noise = rng.normal(size=(2, truth.size)) * 10 ** (-4 / 20) / 2**0.5
>>> rx = (1.0 - 2.0 * truth + noise[0] + 1j * noise[1]).astype(
...     np.complex64)
>>> met = BerMeter(m=2)
>>> met.set_truth(truth)
>>> rep = met.measure(rx)                 # an ideal receiver at 4 dB
>>> rep.ok, met.verdict, met.lag
(1, 'ok', 0)
>>> rep.ser_lo < 0.0125 < rep.ser_hi      # theory at 4 dB
True
>>> met.reset()
>>> rep = met.measure(rx, esn0_db=4.0)
>>> rep.loss_lo < 0.0 < rep.loss_hi
True
```
 





        

<hr>



### function dp\_ber\_meter\_report 

_The report on what has been accumulated, by measure() or score()._ 
```C++
dp_ber_meter_report_t dp_ber_meter_report (
    dp_ber_meter_state_t * state,
    double esn0_db
) 
```



The verdict is the first of these that holds:



* `refused`: measure() refused a burst;
* `no_symbols`: nothing was scored;
* `evm_too_good`: the EVM is 2 dB or more under what an ideal stream reads at `esn0_db` ([**dp\_ber\_evm\_ideal\_db()**](ber__core_8h.md#function-dp_ber_evm_ideal_db)), so `esn0_db` is wrong;
* `beats_theory`: so few errors that a receiver on the coherent bound at `esn0_db` makes them less than once in a million reports (DP\_BER\_SYNC\_PFA). The rate has to be 71 % under the theory with 10 errors counted, 36 % with 100 and 14 % with 1,000. Errors that come in pairs, as from differential decoding, vary more: up to once in about 1,000 reports;
* `snr_off`: the symbols' own Es/N0 ([**dp\_snr\_m2m4\_db()**](snr__core_8h.md#function-dp_snr_m2m4_db)) is over 3 dB from `esn0_db:` it is wrong, or the receiver loses that much;
* `scattered`: the EVM is over 2 dB worse than an ideal stream's at the symbols' own Es/N0, so the symbols are not where the noise alone would put them: a carrier not recovered, for one. Over 30 dB it is judged as at 30;
* `few_errors`: fewer than `target_errors`;
* `ok`.




Without `esn0_db` the three that use it are skipped.


\*\*`ok` is not proof of a steady constellation at low Es/N0.\*\* Where the noise is as wide as a decision sector, a spinning one looks the same as a still one: up to about 0 dB at BPSK, 7 at QPSK and 12 at 8PSK. Look at the error rate there: a spinning stream's is near chance, `(m - 1) / m`, however good the verdict.


The limits are for 544 scored symbols or more, a 1,000-symbol burst. On fewer, the readings scatter more and an ideal stream may be called wrong; the ber\_meter report says how often. None of the checks sees a window that is still settling: that is `start`'s to exclude.




**Parameters:**


* `state` Must be non-NULL. 
* `esn0_db` As in [**dp\_ber\_meter\_measure()**](ber__meter__core_8h.md#function-dp_ber_meter_measure). 



**Returns:**

The report.



```C++
>>> import numpy as np
>>> from doppler.ber import BerMeter
>>> sent = np.random.default_rng(0).integers(0, 2, 2000, dtype=np.uint8)
>>> met = BerMeter(m=2)
>>> met.set_truth(sent)
>>> _ = met.measure((1.0 - 2.0 * sent).astype(np.complex64))
>>> rep = met.report()                # the same again, no new burst
>>> rep.errors, rep.symbols, met.verdict
(0, 1544, 'few_errors')
```
 


        

<hr>



### function dp\_ber\_meter\_reset 

_Zero the running counters; keep the configuration and the truth._ 
```C++
void dp_ber_meter_reset (
    dp_ber_meter_state_t * state
) 
```



Returns the meter to a fresh count while preserving `m`, the error target, the confidence level and the installed truth sequence, so one meter can measure independent captures back to back without reinstalling truth. The last detected alignment is left untouched; call align() again for the next capture before scoring it.




**Parameters:**


* `state` Must be non-NULL. 
```C++
>>> import numpy as np
>>> from doppler.ber import BerMeter
>>> rng = np.random.default_rng(0)
>>> truth = rng.integers(0, 4, size=400).astype(np.uint8)
>>> ang = 2 * np.pi * truth / 4 + np.pi / 4
>>> rx = np.exp(1j * ang).astype(np.complex64)
>>> met = BerMeter(m=4)
>>> met.set_truth(truth)
>>> met.align(rx, n_marker=64)
1
>>> met.score(rx)
336
>>> met.symbols
336
>>> met.reset()               # reuse the meter for the next capture
>>> (met.errors, met.symbols)
(0, 0)
```
 




        

<hr>



### function dp\_ber\_meter\_score 

_Score_ `rx[lo .. hi)` _against the truth and accumulate the counters._
```C++
size_t dp_ber_meter_score (
    dp_ber_meter_state_t * state,
    const float _Complex * rx,
    size_t rx_len,
    size_t lo,
    size_t hi
) 
```



Demodulates each symbol in the window under the alignment the last align() detected — its lag and absolute phase — and tallies symbol and Gray-coded bit errors against the installed truth. The alignment is used VERBATIM: no lag search, no rotation search, no minimisation of any kind over the answer. Symbols covered by a marker occurrence are excluded, as are any whose truth index falls outside the installed sequence; both land in `skipped`. The EVM and the blind Es/N0 are read over the part of the window that the sequence covers, so what a receiver puts out before the first known symbol or after the last one does not count against it.




**Parameters:**


* `state` Must be non-NULL. Without a usable alignment  before any align(), or after one that failed (`ok == 0`), unless set\_align() installed one since  nothing is scored, the counters are untouched and 0 is returned, rather than scoring at lag 0, phase 0. The same with no truth installed, or another than the alignment came from ([**dp\_ber\_meter\_get\_align\_refusal()**](ber__meter__core_8h.md#function-dp_ber_meter_get_align_refusal) then says DP\_BER\_REFUSAL\_WRONG\_TRUTH), and with a NULL `rx`. 
* `rx` Recovered symbols to score. 
* `rx_len` How many recovered symbols. 
* `lo` First symbol index to score (inclusive). 
* `hi` One past the last symbol index to score. Any value past the end means the end, which is what Python passes when it is left out; `hi = 0` is an empty window. 



**Returns:**

Symbols actually scored (window length minus skipped symbols). 
```C++
>>> import numpy as np
>>> from doppler.ber import BerMeter
>>> rng = np.random.default_rng(1)
>>> truth = rng.integers(0, 4, size=800).astype(np.uint8)
>>> ang = 2 * np.pi * truth / 4 + np.pi / 4
>>> rx = np.exp(1j * ang).astype(np.complex64)
>>> met = BerMeter(m=4)
>>> met.set_truth(truth)
>>> met.align(rx, n_marker=64)
1
>>> met.score(rx)   # the 64 marker symbols are excluded
736
>>> met.errors, met.skipped
(0, 64)
```
 





        

<hr>



### function dp\_ber\_meter\_ser 

_Symbol error rate over the scored symbols, with its exact interval._ 
```C++
dp_rate_interval_t dp_ber_meter_ser (
    const dp_ber_meter_state_t * state
) 
```



Divides the accumulated symbol-error count by the symbols scored and wraps it in the exact Gamma/chi-square interval for inverse binomial sampling — no normal approximation anywhere. Assert on `lo`, never on `p_hat:` comparing the lower limit against a spec is the form that cannot flake on counting noise.




**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

A RateInterval record — `(p_hat, lo, hi, rel, conf, errors, symbols)` — the symbol error rate with its exact two-sided limits. 
```C++
>>> import numpy as np
>>> from doppler.ber import BerMeter
>>> rng = np.random.default_rng(1)
>>> truth = rng.integers(0, 4, size=800).astype(np.uint8)
>>> ang = 2 * np.pi * truth / 4 + np.pi / 4
>>> rx = np.exp(1j * ang).astype(np.complex64)
>>> rx[200:260:5] *= -1            # corrupt 12 symbols (pi rotation)
>>> met = BerMeter(m=4)
>>> met.set_truth(truth)
>>> met.align(rx, n_marker=64)
1
>>> _ = met.score(rx)
>>> r = met.ser()
>>> r.errors, r.symbols
(12, 736)
>>> round(r.lo, 4)                 # assert on lo, never on p_hat
0.0067
```
 





        

<hr>



### function dp\_ber\_meter\_set\_align 

_Install an alignment detected elsewhere (e.g. by_ [_**dp\_ber\_align\_detect()**_](ber__meter__core_8h.md#function-dp_ber_align_detect) _on a different buffer), with the marker geometry that produced it, so_[_**dp\_ber\_meter\_score()**_](ber__meter__core_8h.md#function-dp_ber_meter_score) _can use it._
```C++
void dp_ber_meter_set_align (
    dp_ber_meter_state_t * state,
    dp_ber_align_t align,
    size_t t0,
    size_t n_marker,
    size_t period
) 
```



The stateful [**dp\_ber\_meter\_align()**](ber__meter__core_8h.md#function-dp_ber_meter_align) is the usual path; this exists for the case where detection and scoring run over different buffers. It is deliberately the ONLY way to set an alignment other than detecting one — score() never takes a lag from its caller, because a lag that was passed in is a lag that could have been searched for.




**Parameters:**


* `state` Must be non-NULL. 
* `align` The alignment record to install verbatim. Its `ok` flag is stored but not checked: installing it is the caller's statement that it is known, so score() uses it, with the truth that is installed now. 
* `t0` Truth index of the marker's first occurrence. 
* `n_marker` Marker length in symbols; 0 selects DP\_BER\_SYNC\_SYMS. 
* `period` Repeat period in symbols; 0 for a single occurrence. 




        

<hr>



### function dp\_ber\_meter\_set\_state 

_Restore the counters, the alignment and the last verdict._ 
```C++
int dp_ber_meter_set_state (
    dp_ber_meter_state_t * state,
    const void * blob
) 
```



Configuration and truth stay as they are on the target. With the same truth installed, before or after this call, it goes on as the meter that was saved would have: score() uses the alignment restored, with no new align(). With none, or another, score() counts nothing and [**dp\_ber\_meter\_get\_align\_refusal()**](ber__meter__core_8h.md#function-dp_ber_meter_get_align_refusal) says DP\_BER\_REFUSAL\_WRONG\_TRUTH.




**Parameters:**


* `state` Must be non-NULL. 
* `blob` Blob written by [**dp\_ber\_meter\_get\_state()**](ber__meter__core_8h.md#function-dp_ber_meter_get_state). 



**Returns:**

DP\_OK on success, or DP\_ERR\_INVALID when the envelope (magic, version, endianness, size) does not match or the contents cannot be: no such verdict or refusal, more errors than symbols or bits, bits that are not the symbols' at this `m`, or a usable alignment with no finite phase. The state is then left untouched. 





        

<hr>



### function dp\_ber\_meter\_set\_truth 

_Install the transmitted symbol sequence this meter scores against._ 
```C++
int dp_ber_meter_set_truth (
    dp_ber_meter_state_t * state,
    const uint8_t * truth,
    size_t truth_len
) 
```



Copied, so the caller's buffer need not outlive the call, and reused across every burst. Values are symbol INDICES in `0..m-1` (not Gray labels): the meter Gray-encodes each side itself when it counts bit errors, so handing it Gray labels would double-encode and inflate the rate.


After installing a different truth, call align() or measure() before score(): an alignment belongs to the truth it came from, and score() counts nothing against another. Installing the same one again keeps the alignment. They are told apart by length and CRC-32.


The saved state holds the counts, not the sequence. After set\_state() on a new meter install it again, and counting goes on from there.




**Parameters:**


* `state` Must be non-NULL. 
* `truth` Transmitted symbol indices, each in `0..m-1`. 
* `truth_len` How many symbols the reference holds. 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID if any index is outside `0..m-1`. 
```C++
>>> import numpy as np
>>> from doppler.ber import BerMeter
>>> met = BerMeter(m=4)
>>> truth = np.array(
...     [0, 3, 1, 2, 2, 0], dtype=np.uint8)  # indices, 0..3
>>> met.set_truth(truth)
>>> met.set_truth(np.array([9], dtype=np.uint8))  # 9 is not in 0..3
Traceback (most recent call last):
ValueError: set_truth failed (rc=-4)
```
 





        

<hr>



### function dp\_ber\_meter\_state\_bytes 

_Size in bytes of the meter's serialized state blob._ 
```C++
size_t dp_ber_meter_state_bytes (
    const dp_ber_meter_state_t * state
) 
```



The blob holds the envelope header and 32 8-byte fields: the counters, the stored alignment, the length and CRC-32 of the truth it came from, the last window and the last verdict.




**Parameters:**


* `state` Meter (unused: the size is the same for every meter). 



**Returns:**

Blob size in bytes. 





        

<hr>



### function dp\_ber\_verdict\_why 

_One sentence for a DP\_BER\_VERDICT\_\* value, for a message._ 
```C++
const char * dp_ber_verdict_why (
    int verdict
) 
```





**Parameters:**


* `verdict` [**dp\_ber\_meter\_report\_t**](structdp__ber__meter__report__t.md)'s `verdict`. 



**Returns:**

A static string; an unknown value reads as nothing measured. 





        

<hr>
## Macro Definition Documentation





### define DP\_BER\_ESN0\_NONE 

[_**dp\_ber\_meter\_measure()**_](ber__meter__core_8h.md#function-dp_ber_meter_measure) _'s_`esn0_db` _when it is not known._
```C++
#define DP_BER_ESN0_NONE `NAN`
```




<hr>



### define DP\_BER\_EVM\_AGREE\_DB 

_How far the EVM may sit from_ [_**dp\_ber\_evm\_ideal\_db()**_](ber__core_8h.md#function-dp_ber_evm_ideal_db) _, dB: under it at the stated Es/N0, over it at the blind one. Decision errors pull an ideal stream up to 0.8 dB under (QPSK at 4 dB, 8PSK at 9), and six times its spread on 544 symbols, 0.19 dB, is the rest. The ber\_meter report prints both._
```C++
#define DP_BER_EVM_AGREE_DB `2.0`
```




<hr>



### define DP\_BER\_M2M4\_AGREE\_DB 

_How far the blind Es/N0 may sit from the stated one, dB: over five times its spread on 544 ideal symbols of BPSK at 4 dB, 0.52 dB. The ber\_meter report prints the spreads._ 
```C++
#define DP_BER_M2M4_AGREE_DB `3.0`
```




<hr>



### define DP\_BER\_METER\_STATE\_MAGIC 

_State-blob magic tag for a BerMeter ("BERM")._ 
```C++
#define DP_BER_METER_STATE_MAGIC `DP_FOURCC ('B', 'E', 'R', 'M')`
```




<hr>



### define DP\_BER\_METER\_STATE\_VERSION 

_State-blob layout version for a BerMeter._ 
```C++
#define DP_BER_METER_STATE_VERSION `2u`
```




<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/ber_meter/ber_meter_core.h`

