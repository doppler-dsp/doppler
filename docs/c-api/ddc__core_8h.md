

# File ddc\_core.h



[**FileList**](files.md) **>** [**ddc**](dir_4a67ebc391a3fd8e8259ec0993c7169b.md) **>** [**ddc\_core.h**](ddc__core_8h.md)

[Go to the source code of this file](ddc__core_8h_source.md)

_Digital Down-Converter — composes LO + RateConverter cascade._ [More...](#detailed-description)

* `#include "doppler/dp_complex.h"`
* `#include <stdbool.h>`
* `#include <stddef.h>`
* `#include <stdint.h>`
* `#include "doppler/lo/lo_core.h"`
* `#include "doppler/RateConverter/RateConverter_core.h"`
* `#include "doppler/resamp/resamp_core.h"`
* `#include "doppler/hbdecim/hbdecim_core.h"`
* `#include "doppler/cic/cic_core.h"`
* `#include "doppler/fir/fir_core.h"`
* `#include "doppler/resample/resample_core.h"`
* `#include "doppler/agc/agc_core.h"`
* `#include "doppler/dp_tlm/dp_tlm_core.h"`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_ddc\_extra\_t**](structdp__ddc__extra__t.md) <br>_DDC-specific blob header, written after the envelope and before the LO and RateConverter child blobs._  |
| struct | [**dp\_ddc\_state**](structdp__ddc__state.md) <br>_Ddc state — an LO and the cascade it feeds._  |


## Public Types

| Type | Name |
| ---: | :--- |
| typedef struct [**dp\_ddc\_state**](structdp__ddc__state.md) | [**dp\_ddc\_state\_t**](#typedef-dp_ddc_state_t)  <br>_Ddc state — an LO and the cascade it feeds._  |




















## Public Functions

| Type | Name |
| ---: | :--- |
|  size\_t | [**dp\_ddc\_consumed**](#function-dp_ddc_consumed) (const [**dp\_ddc\_state\_t**](ddc__core_8h.md#typedef-dp_ddc_state_t) \* state) <br>_Whether the last call took all it was given._  |
|  [**dp\_ddc\_state\_t**](ddc__core_8h.md#typedef-dp_ddc_state_t) \* | [**dp\_ddc\_create**](#function-dp_ddc_create) (double norm\_freq, double rate, int compensate) <br>_Create a complex-input Digital Down-Converter. Allocates internal state for the LO and RateConverter cascade. The RateConverter selects the cheapest multi-stage decimation chain (CIC + optional halfband + polyphase resampler) for the given rate._  |
|  [**dp\_ddc\_state\_t**](ddc__core_8h.md#typedef-dp_ddc_state_t) \* | [**dp\_ddc\_create\_matched**](#function-dp_ddc_create_matched) (double norm\_freq, double rate, int pulse, double beta, size\_t span, double pulse\_sps, size\_t num\_phases) <br>_Create a DDC whose cascade's terminal stage IS a matched filter._  |
|  [**dp\_ddc\_state\_t**](ddc__core_8h.md#typedef-dp_ddc_state_t) \* | [**dp\_ddc\_create\_matched\_scaled**](#function-dp_ddc_create_matched_scaled) (double norm\_freq, double rate, int pulse, double beta, size\_t span, double pulse\_sps, size\_t num\_phases, int arms) <br>[_**dp\_ddc\_create\_matched()**_](ddc__core_8h.md#function-dp_ddc_create_matched) _, with the terminal stage's arm kind chosen._ |
|  void | [**dp\_ddc\_destroy**](#function-dp_ddc_destroy) ([**dp\_ddc\_state\_t**](ddc__core_8h.md#typedef-dp_ddc_state_t) \* state) <br>_Free all resources held by a DDC instance. Releases the RateConverter and LO substructures, then the struct itself. Passing NULL is a no-op._  |
|  size\_t | [**dp\_ddc\_execute**](#function-dp_ddc_execute) ([**dp\_ddc\_state\_t**](ddc__core_8h.md#typedef-dp_ddc_state_t) \* state, const float \_Complex \* x, size\_t x\_len, float \_Complex \* out, size\_t max\_out) <br>_Mix and resample a block of CF32 samples. Multiplies each input sample by the current LO phasor (advancing the NCO phase per sample), then feeds the mixed block into the RateConverter. The resampler maintains history across calls, so arbitrary block sizes produce contiguous output with no edge artefacts. Output length ≈ x\_len \* rate (varies by ±1 due to polyphase indexing)._  |
|  size\_t | [**dp\_ddc\_execute\_ctrl**](#function-dp_ddc_execute_ctrl) ([**dp\_ddc\_state\_t**](ddc__core_8h.md#typedef-dp_ddc_state_t) \* state, const float \_Complex \* x, size\_t x\_len, double rate\_ctrl, double freq\_ctrl, float \_Complex \* out, size\_t max\_out) <br>_Mix and resample a block, steering both control ports._  |
|  size\_t | [**dp\_ddc\_execute\_ctrl\_max\_out**](#function-dp_ddc_execute_ctrl_max_out) ([**dp\_ddc\_state\_t**](ddc__core_8h.md#typedef-dp_ddc_state_t) \* state, size\_t x\_len, double rate\_ctrl) <br>_Maximum output samples one execute\_ctrl() of x\_len inputs can produce._  |
|  size\_t | [**dp\_ddc\_execute\_ctrl\_push**](#function-dp_ddc_execute_ctrl_push) ([**dp\_ddc\_state\_t**](ddc__core_8h.md#typedef-dp_ddc_state_t) \* state, float \_Complex x, double rate\_ctrl, double freq\_ctrl, float \_Complex \* out, size\_t max\_out) <br>_Push ONE input sample; emit whatever outputs it completes._  |
|  size\_t | [**dp\_ddc\_execute\_ctrl\_push\_max\_out**](#function-dp_ddc_execute_ctrl_push_max_out) ([**dp\_ddc\_state\_t**](ddc__core_8h.md#typedef-dp_ddc_state_t) \* state, double rate\_ctrl) <br>_Output-buffer capacity for one execute\_ctrl\_push() call._  |
|  size\_t | [**dp\_ddc\_execute\_ctrl\_push\_pair**](#function-dp_ddc_execute_ctrl_push_pair) ([**dp\_ddc\_state\_t**](ddc__core_8h.md#typedef-dp_ddc_state_t) \* s, float \_Complex x, double rate\_ctrl, double freq\_ctrl, float \_Complex \* out, float \_Complex \* dout, uint32\_t \* arm, double \* cu, size\_t max\_out, float \_Complex \* lo\_out, int \* n\_lo, float \_Complex \* pre\_out, int \* n\_pre) <br>[_**dp\_ddc\_execute\_ctrl\_push\_tap2()**_](ddc__core_8h.md#function-dp_ddc_execute_ctrl_push_tap2) _, also returning each output's derivative-bank value, its arm and the factor to the unit-noise arm._ |
|  size\_t | [**dp\_ddc\_execute\_ctrl\_push\_tap**](#function-dp_ddc_execute_ctrl_push_tap) ([**dp\_ddc\_state\_t**](ddc__core_8h.md#typedef-dp_ddc_state_t) \* state, float \_Complex x, double rate\_ctrl, double freq\_ctrl, float \_Complex \* out, size\_t max\_out, float \_Complex \* lo\_out, int \* n\_lo) <br>[_**dp\_ddc\_execute\_ctrl\_push()**_](ddc__core_8h.md#function-dp_ddc_execute_ctrl_push) _that also hands back the post-LO sample._ |
|  size\_t | [**dp\_ddc\_execute\_ctrl\_push\_tap2**](#function-dp_ddc_execute_ctrl_push_tap2) ([**dp\_ddc\_state\_t**](ddc__core_8h.md#typedef-dp_ddc_state_t) \* state, float \_Complex x, double rate\_ctrl, double freq\_ctrl, float \_Complex \* out, size\_t max\_out, float \_Complex \* lo\_out, int \* n\_lo, float \_Complex \* pre\_out, int \* n\_pre) <br>[_**dp\_ddc\_execute\_ctrl\_push\_tap()**_](ddc__core_8h.md#function-dp_ddc_execute_ctrl_push_tap) _, plus the PRE-TERMINAL tap._ |
|  size\_t | [**dp\_ddc\_execute\_max\_out**](#function-dp_ddc_execute_max_out) ([**dp\_ddc\_state\_t**](ddc__core_8h.md#typedef-dp_ddc_state_t) \* state, size\_t x\_len) <br>_Maximum output samples one execute() of x\_len inputs can produce._  |
|  double | [**dp\_ddc\_get\_bank\_sps**](#function-dp_ddc_get_bank_sps) (const [**dp\_ddc\_state\_t**](ddc__core_8h.md#typedef-dp_ddc_state_t) \* state) <br>_Samples per symbol of the pre-terminal tap; a planner outcome._  |
|  bool | [**dp\_ddc\_get\_clipped**](#function-dp_ddc_get_clipped) (const [**dp\_ddc\_state\_t**](ddc__core_8h.md#typedef-dp_ddc_state_t) \* state) <br>_Has the cascade's CIC clipped its input since the last reset?_  |
|  double | [**dp\_ddc\_get\_group\_delay**](#function-dp_ddc_get_group_delay) (const [**dp\_ddc\_state\_t**](ddc__core_8h.md#typedef-dp_ddc_state_t) \* state) <br>_The DDC's group delay, in its INPUT samples._  |
|  bool | [**dp\_ddc\_get\_narrow\_pulse**](#function-dp_ddc_get_narrow_pulse) (const [**dp\_ddc\_state\_t**](ddc__core_8h.md#typedef-dp_ddc_state_t) \* state) <br>_Is this object's rectangular matched filter degenerately narrow?_  |
|  double | [**dp\_ddc\_get\_norm\_freq**](#function-dp_ddc_get_norm_freq) (const [**dp\_ddc\_state\_t**](ddc__core_8h.md#typedef-dp_ddc_state_t) \* state) <br>_Return the current LO normalised frequency (cycles/sample)._  |
|  double | [**dp\_ddc\_get\_rate**](#function-dp_ddc_get_rate) (const [**dp\_ddc\_state\_t**](ddc__core_8h.md#typedef-dp_ddc_state_t) \* state) <br>_Return the configured output/input rate ratio (read-only). The rate is fixed at create time; change it by destroying and recreating the DDC with the new value._  |
|  void | [**dp\_ddc\_get\_state**](#function-dp_ddc_get_state) (const [**dp\_ddc\_state\_t**](ddc__core_8h.md#typedef-dp_ddc_state_t) \* state, void \* blob) <br>_Serialize_ `state's` _LO + RateConverter state into_`blob` _._ |
|  int | [**dp\_ddc\_has\_derivative**](#function-dp_ddc_has_derivative) (const [**dp\_ddc\_state\_t**](ddc__core_8h.md#typedef-dp_ddc_state_t) \* s) <br>_Whether the cascade carries the derivative bank_ [_**dp\_ddc\_execute\_ctrl\_push\_pair()**_](ddc__core_8h.md#function-dp_ddc_execute_ctrl_push_pair) _reads._ |
|  size\_t | [**dp\_ddc\_num\_stages**](#function-dp_ddc_num_stages) (const [**dp\_ddc\_state\_t**](ddc__core_8h.md#typedef-dp_ddc_state_t) \* state) <br>_Number of cascade stages (backs the_ `stages` _property)._ |
|  void | [**dp\_ddc\_reset**](#function-dp_ddc_reset) ([**dp\_ddc\_state\_t**](ddc__core_8h.md#typedef-dp_ddc_state_t) \* state) <br>_Zero LO phase and resampler history. After reset, the next execute call produces the same output as the first execute after create — useful for reproducible block-by-block processing or looped test fixtures. Also clears the cascade's sticky CIC clip flag (see_ [_**dp\_ddc\_get\_clipped()**_](ddc__core_8h.md#function-dp_ddc_get_clipped) _). The configured norm\_freq and rate are kept._ |
|  size\_t | [**dp\_ddc\_run**](#function-dp_ddc_run) ([**dp\_ddc\_state\_t**](ddc__core_8h.md#typedef-dp_ddc_state_t) \* state, const void \* state\_in, void \* state\_out, const float \_Complex \* in, size\_t n\_in, float \_Complex \* out, size\_t max\_out) <br>_Pure run:_ `(state_in, input) -> (state_out, output)` _; either blob may be NULL (NULL in = current; NULL out = discard)._ |
|  void | [**dp\_ddc\_set\_norm\_freq**](#function-dp_ddc_set_norm_freq) ([**dp\_ddc\_state\_t**](ddc__core_8h.md#typedef-dp_ddc_state_t) \* state, double val) <br>_Retune the LO without resetting phase or resampler history. Updates the NCO phase increment atomically so the carrier shift changes seamlessly across block boundaries. The resampler history and LO phase accumulator are left intact, avoiding the transient that a full reset would cause._  |
|  int | [**dp\_ddc\_set\_state**](#function-dp_ddc_set_state) ([**dp\_ddc\_state\_t**](ddc__core_8h.md#typedef-dp_ddc_state_t) \* state, const void \* blob) <br>_Restore LO + RateConverter state from_ `blob` _._ |
|  int | [**dp\_ddc\_set\_telemetry**](#function-dp_ddc_set_telemetry) ([**dp\_ddc\_state\_t**](ddc__core_8h.md#typedef-dp_ddc_state_t) \* state, [**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* tlm, const char \* prefix, uint32\_t decim) <br>_Attach (or detach) a telemetry context on the cascade's AGC._  |
|  const char \* | [**dp\_ddc\_stages\_value**](#function-dp_ddc_stages_value) (const [**dp\_ddc\_state\_t**](ddc__core_8h.md#typedef-dp_ddc_state_t) \* state, size\_t i) <br>_Label of cascade stage_ `i` _, as_[_**dp\_RateConverter\_stages\_value()**_](RateConverter__core_8h.md#function-dp_rateconverter_stages_value) _._ |
|  size\_t | [**dp\_ddc\_state\_bytes**](#function-dp_ddc_state_bytes) (const [**dp\_ddc\_state\_t**](ddc__core_8h.md#typedef-dp_ddc_state_t) \* state) <br>_Byte size of_ `state's` _blob (envelope + extra + lo + rc)._ |



























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_DDC\_STATE\_MAGIC**](ddc__core_8h.md#define-dp_ddc_state_magic)  `[**DP\_FOURCC**](dp__state_8h.md#define-dp_fourcc) ('D', 'D', 'C', '\_')`<br>_Blob magic for a DDC state blob ("DDC\_")._  |
| define  | [**DP\_DDC\_STATE\_VERSION**](ddc__core_8h.md#define-dp_ddc_state_version)  `1u`<br>_Blob layout version for a DDC state blob._  |

## Detailed Description


Two types:


Ddc — LO mix → RateConverter (the plain flavor) MatchedDDC — the same, with the pulse on the cascade's terminal stage


Streaming: any block size per execute call. The real-input twin lives in [**ddcr/ddcr\_core.h**](ddcr__core_8h.md) (halfband R2C → LO mix → RateConverter); it is the same chain behind a real-to-complex front end.


RateConverter selects the cheapest cascade (CIC + optional halfband + polyphase resampler) for the requested rate at create time. This makes large-ratio decimation (e.g., 100:1) significantly cheaper than a single polyphase stage.


#### Ddc signal chain




```C++
CF32 in (fs_in)  →  LO mix  →  RateConverter  →  CF32 out (fs_out)
```



norm\_freq: NCO normalised frequency (cycles/sample at fs\_in). Set to -f\_carrier to shift a carrier at f\_carrier to DC.



#### Pulse and the two control ports



Both this type and its real-input twin have a matched _flavor_ (`dp_ddc_create_matched` / `dp_ddcr_create_matched`), which is passed straight through to the cascade: the terminal stage carries a matched-filter bank instead of the default Kaiser one, so the chain mixes, decimates and matched-filters in the same dot products it was already doing (see [**dp\_RateConverter\_create\_matched()**](RateConverter__core_8h.md#function-dp_rateconverter_create_matched)).


That makes a DDC steerable on **two** ports, which are duals of each other:



```C++
freq_ctrl ──> LO phase accumulator      (carrier, at the INPUT rate)
rate_ctrl ──> terminal stage accumulator (timing, at the OUTPUT rate)
```



Both are per-input deviations added on top of the configured centre value for that sample only, so a tracking loop supplies its full filter output every time and the DDC holds no loop state. A receiver therefore closes a carrier loop and a timing loop with the same `loop_filter`, one per port — the object itself contains no loop.


The LO sits at the input rate (the intermediate rate fs\_in/2 for DdcR), which is where predetection de-rotation belongs: the carrier is wiped off before any filter narrows the band around it.



#### Retuning vs. rebuilding




* **Retune** (centre-frequency change): call dp\_ddc\_set\_norm\_freq / dp\_ddcr\_set\_norm\_freq. Cheap — updates the LO phase increment without disturbing the resampler history. Seamless across block boundaries.
* **Rate change** (span / decimation change): destroy and recreate the DDC for the new rate.





#### Usage




```C++
// Complex DDC: shift a carrier at +0.1·fs to DC, decimate by 4
dp_ddc_state_t *ddc = dp_ddc_create(-0.1, 0.25, 0);
float _Complex out[4096];
size_t n = dp_ddc_execute(ddc, in, 1024, out, 4096);
dp_ddc_destroy(ddc);
```
 



    
## Public Types Documentation




### typedef dp\_ddc\_state\_t 

_Ddc state — an LO and the cascade it feeds._ 
```C++
typedef struct dp_ddc_state dp_ddc_state_t;
```



Do not initialise directly; use [**dp\_ddc\_create()**](ddc__core_8h.md#function-dp_ddc_create) or [**dp\_ddc\_create\_matched()**](ddc__core_8h.md#function-dp_ddc_create_matched). 


        

<hr>
## Public Functions Documentation




### function dp\_ddc\_consumed 

_Whether the last call took all it was given._ 
```C++
size_t dp_ddc_consumed (
    const dp_ddc_state_t * state
) 
```



Answers for the last [**dp\_ddc\_execute()**](ddc__core_8h.md#function-dp_ddc_execute) or [**dp\_ddc\_execute\_ctrl()**](ddc__core_8h.md#function-dp_ddc_execute_ctrl), and for the last push, in any form, whose length is 1, as [**dp\_RateConverter\_consumed()**](RateConverter__core_8h.md#function-dp_rateconverter_consumed) does. 0 means that input or outputs were lost: call [**dp\_ddc\_reset()**](ddc__core_8h.md#function-dp_ddc_reset) before going on. Until then this can stay 0. An empty block answers its length, 0.




**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

The block's length, 1 for a push, when nothing was lost, else 0. 





        

<hr>



### function dp\_ddc\_create 

_Create a complex-input Digital Down-Converter. Allocates internal state for the LO and RateConverter cascade. The RateConverter selects the cheapest multi-stage decimation chain (CIC + optional halfband + polyphase resampler) for the given rate._ 
```C++
dp_ddc_state_t * dp_ddc_create (
    double norm_freq,
    double rate,
    int compensate
) 
```





**Parameters:**


* `norm_freq` LO frequency in cycles/sample at the input rate. Set to -f\_carrier to shift a carrier at f\_carrier to DC. Any real value is accepted. 
* `rate` Output rate / input rate. Must be &gt; 0. Values &gt;= 1 are up-sampling; typical use is decimation (0 &lt; rate &lt; 1). 
* `compensate` Non-zero appends the RateConverter's CIC droop compensator after a CIC stage ([**dp\_RateConverter\_create()**](RateConverter__core_8h.md#function-dp_rateconverter_create)). Without it a CIC plan's channel is flat only to about 0.1 fs\_out: an N = 4 CIC's (sin(pi f)/(pi f))^4 is -3.6 dB at 0.25 fs\_out (#1571). With it the residual is at most 0.20 dB to 0.25 fs\_out; the band and the out-of-band residuals are in [**dp\_ciccompmf()**](resample__core_8h.md#function-dp_ciccompmf). A plan with no CIC (halfbands and a Resampler only) is unchanged either way. The compensator is a linear-phase FIR, so it adds its centre to [**dp\_ddc\_get\_group\_delay()**](ddc__core_8h.md#function-dp_ddc_get_group_delay); `stages` names it, as `CIC(R)+FIR`. Python defaults it to 0. 



**Returns:**

A heap-allocated state owned by the caller (free it with [**dp\_ddc\_destroy()**](ddc__core_8h.md#function-dp_ddc_destroy)), or NULL when `rate <= 0`, when the RateConverter cannot plan the rate, or on OOM.



```C++
>>> from doppler.ddc import DDC
>>> ddc = DDC(norm_freq=-0.1, rate=0.25)
>>> ddc.norm_freq
-0.1
>>> ddc.rate
0.25
>>> DDC(norm_freq=-0.1, rate=1 / 64).stages
['CIC(64)']
>>> DDC(norm_freq=-0.1, rate=1 / 64, compensate=1).stages
['CIC(64)+FIR']
```
 


        

<hr>



### function dp\_ddc\_create\_matched 

_Create a DDC whose cascade's terminal stage IS a matched filter._ 
```C++
dp_ddc_state_t * dp_ddc_create_matched (
    double norm_freq,
    double rate,
    int pulse,
    double beta,
    size_t span,
    double pulse_sps,
    size_t num_phases
) 
```



The matched _flavor_ of the same object — same state, same methods, one different constructor (Python: `MatchedDDC`). The pulse is a straight passthrough to the cascade, so everything [**dp\_RateConverter\_create\_matched()**](RateConverter__core_8h.md#function-dp_rateconverter_create_matched) documents holds here unchanged: the terminal fractional stage always exists, the bank is sized by the POST-decimation rate, and the CIC droop folds into the bank rather than costing a stage. What this layer adds is the mix in front of it, and with it the second control port — [**dp\_ddc\_execute\_ctrl()**](ddc__core_8h.md#function-dp_ddc_execute_ctrl) steers the matched filter's polyphase arm (timing) and the LO's phase accumulator (carrier) together.


Droop compensation is not a parameter because it is unconditional here: the fold is worth 28 dB of EVM for six taps per arm and no extra pass over the data, so no operating point wants it off. (The plain [**dp\_ddc\_create()**](ddc__core_8h.md#function-dp_ddc_create) path compensates only when asked.)




**Parameters:**


* `norm_freq` LO frequency in cycles/sample at the input rate, as [**dp\_ddc\_create()**](ddc__core_8h.md#function-dp_ddc_create). 
* `rate` Output-to-input sample rate ratio. Rate-agnostic: a caller wanting `m` outputs per symbol asks for `rate = m/sps`; the cascade never learns about symbols. 
* `pulse` DP\_RC\_PULSE\_RRC / DP\_RC\_PULSE\_IANDD. DP\_RC\_PULSE\_NONE is invalid here — use [**dp\_ddc\_create()**](ddc__core_8h.md#function-dp_ddc_create) for a plain down-conversion. 
* `beta` RRC roll-off in `[0, 1]` (ignored for the rectangle). 
* `span` One-sided RRC span in symbols (ignored for the rectangle, whose support is exactly one symbol). 
* `pulse_sps` The pulse's period in **output** samples (2 = two samples per symbol out). 
* `num_phases` Terminal-stage arms; a power of two. Sets the timing resolution to `1/num_phases` of an output period. 



**Returns:**

A heap-allocated state owned by the caller (free it with [**dp\_ddc\_destroy()**](ddc__core_8h.md#function-dp_ddc_destroy)), or NULL on a bad parameter (`rate <= 0`, `pulse == DP_RC_PULSE_NONE`, or anything [**dp\_RateConverter\_create\_matched()**](RateConverter__core_8h.md#function-dp_rateconverter_create_matched) rejects) or on OOM.



```C++
>>> from doppler.ddc import MatchedDDC
>>> rx = MatchedDDC(norm_freq=-0.1, rate=2 / 16, pulse="rrc")
>>> rx.rate
0.125
```
 


        

<hr>



### function dp\_ddc\_create\_matched\_scaled 

[_**dp\_ddc\_create\_matched()**_](ddc__core_8h.md#function-dp_ddc_create_matched) _, with the terminal stage's arm kind chosen._
```C++
dp_ddc_state_t * dp_ddc_create_matched_scaled (
    double norm_freq,
    double rate,
    int pulse,
    double beta,
    size_t span,
    double pulse_sps,
    size_t num_phases,
    int arms
) 
```



The arm kind passes straight through to [**dp\_RateConverter\_create\_matched\_scaled()**](RateConverter__core_8h.md#function-dp_rateconverter_create_matched_scaled), and that function's documentation holds here unchanged. DP\_RC\_ARM\_SAMPLED is what [**dp\_ddc\_create\_matched()**](ddc__core_8h.md#function-dp_ddc_create_matched) builds, and Gardner and the DTTL read these arms. DP\_RC\_ARM\_SYMBOL and DP\_RC\_ARM\_UNIT\_NOISE build the optimum arms with the derivative tables beside them, which a derivative-bank timing detector reads through [**dp\_ddc\_execute\_ctrl\_push\_pair()**](ddc__core_8h.md#function-dp_ddc_execute_ctrl_push_pair) (docs/design/ratesync-timing.md, 9.1). [**dp\_ddcr\_create\_matched\_scaled()**](ddcr__core_8h.md#function-dp_ddcr_create_matched_scaled) is the real-input twin.




**Parameters:**


* `norm_freq` As [**dp\_ddc\_create\_matched()**](ddc__core_8h.md#function-dp_ddc_create_matched). 
* `rate` As [**dp\_ddc\_create\_matched()**](ddc__core_8h.md#function-dp_ddc_create_matched). 
* `pulse` As [**dp\_ddc\_create\_matched()**](ddc__core_8h.md#function-dp_ddc_create_matched). 
* `beta` As [**dp\_ddc\_create\_matched()**](ddc__core_8h.md#function-dp_ddc_create_matched). 
* `span` As [**dp\_ddc\_create\_matched()**](ddc__core_8h.md#function-dp_ddc_create_matched). 
* `pulse_sps` As [**dp\_ddc\_create\_matched()**](ddc__core_8h.md#function-dp_ddc_create_matched). 
* `num_phases` As [**dp\_ddc\_create\_matched()**](ddc__core_8h.md#function-dp_ddc_create_matched). 
* `arms` DP\_RC\_ARM\_SAMPLED, DP\_RC\_ARM\_SYMBOL or DP\_RC\_ARM\_UNIT\_NOISE. 



**Returns:**

As [**dp\_ddc\_create\_matched()**](ddc__core_8h.md#function-dp_ddc_create_matched), and NULL for an `arms` that is none of the three. 





        

<hr>



### function dp\_ddc\_destroy 

_Free all resources held by a DDC instance. Releases the RateConverter and LO substructures, then the struct itself. Passing NULL is a no-op._ 
```C++
void dp_ddc_destroy (
    dp_ddc_state_t * state
) 
```





**Parameters:**


* `state` DDC to free, or NULL. Invalid after this call.


```C++
>>> from doppler.ddc import DDC
>>> ddc = DDC(norm_freq=0.0, rate=0.25)
>>> ddc.destroy()   # releases C memory immediately
```
 


        

<hr>



### function dp\_ddc\_execute 

_Mix and resample a block of CF32 samples. Multiplies each input sample by the current LO phasor (advancing the NCO phase per sample), then feeds the mixed block into the RateConverter. The resampler maintains history across calls, so arbitrary block sizes produce contiguous output with no edge artefacts. Output length ≈ x\_len \* rate (varies by ±1 due to polyphase indexing)._ 
```C++
size_t dp_ddc_execute (
    dp_ddc_state_t * state,
    const float _Complex * x,
    size_t x_len,
    float _Complex * out,
    size_t max_out
) 
```





**Parameters:**


* `state` Must be non-NULL. 
* `x` CF32 input block; accepted as float32 (auto-cast). 
* `x_len` Number of input samples (C-only, hidden from Python). 
* `out` CF32 output buffer (C-only, hidden from Python). 
* `max_out` Output buffer capacity (C-only, hidden from Python). 



**Returns:**

Number of output samples written (C-only); 0 when `x_len` is 0 or the temporary mix buffer cannot be allocated.



```C++
>>> from doppler.ddc import DDC
>>> import numpy as np
>>> ddc = DDC(norm_freq=-0.1, rate=0.25)
>>> t = np.arange(4096)
>>> x = np.exp(1j * 2 * np.pi * 0.1 * t).astype(np.complex64)
>>> y = ddc.execute(x)
>>> y.shape
(1024,)
>>> y.dtype
dtype('complex64')
>>> round(float(abs(y[500])), 2)   # shifted to DC; amplitude ≈ 1
1.0
```
 


        

<hr>



### function dp\_ddc\_execute\_ctrl 

_Mix and resample a block, steering both control ports._ 
```C++
size_t dp_ddc_execute_ctrl (
    dp_ddc_state_t * state,
    const float _Complex * x,
    size_t x_len,
    double rate_ctrl,
    double freq_ctrl,
    float _Complex * out,
    size_t max_out
) 
```



The control-port form of [**dp\_ddc\_execute()**](ddc__core_8h.md#function-dp_ddc_execute): the LO advances by `phase_inc + freq_ctrl` on every sample of this block, and the cascade's terminal stage runs at `stage_rate + rate_ctrl`. Neither deviation is persisted — the centre norm\_freq and rate are untouched — so a tracking loop passes its full filter output on every call and the DDC holds no loop state of its own.


Feeding a stream through [**dp\_ddc\_execute\_ctrl\_push()**](ddc__core_8h.md#function-dp_ddc_execute_ctrl_push) one sample at a time reproduces this call bit-for-bit when both controls are held constant, so the cheap block form stays correct for open-loop use (a fixed Doppler offset, a rate trim) and the push form is what a closed loop uses.




**Parameters:**


* `state` Must be non-NULL. 
* `x` CF32 input block. 
* `x_len` Number of input samples. 
* `rate_ctrl` Rate deviation added to the terminal Resampler stage's rate. Referenced to the terminal (post-decimation) rate, not the overall rate; ignored by a plan whose last stage is an integer HB/CIC with nothing to steer. 
* `freq_ctrl` Frequency deviation added to the LO, in cycles/sample at the INPUT rate (any sign). 
* `out` CF32 output buffer. 
* `max_out` Capacity of `out` in samples. 



**Returns:**

Number of output samples written; 0 when `x_len` is 0 or the temporary mix buffer cannot be allocated.



```C++
>>> from doppler.ddc import DDC
>>> import numpy as np
>>> ddc = DDC(norm_freq=0.0, rate=0.25)   # LO centred at DC
>>> t = np.arange(4096)
>>> x = np.exp(1j * 2 * np.pi * 0.1 * t).astype(np.complex64)
>>> y = ddc.execute_ctrl(x, 0.0, -0.1)    # freq_ctrl steers +0.1 to DC
>>> y.shape
(1024,)
>>> round(float(abs(y[100:].mean())), 2)  # settled output sits at DC
1.0
```
 


        

<hr>



### function dp\_ddc\_execute\_ctrl\_max\_out 

_Maximum output samples one execute\_ctrl() of x\_len inputs can produce._ 
```C++
size_t dp_ddc_execute_ctrl_max_out (
    dp_ddc_state_t * state,
    size_t x_len,
    double rate_ctrl
) 
```



It serves every block up to that length at this control. On a matched DDC, ask again after a call with another control: it can leave a sample whose output the next block gives.




**Parameters:**


* `state` Must be non-NULL. 
* `x_len` Number of input samples the matching call sees. 
* `rate_ctrl` The rate deviation it gets. The frequency control does not change how many samples come out. 



**Returns:**

Output capacity in samples; 0 for an empty block. 





        

<hr>



### function dp\_ddc\_execute\_ctrl\_push 

_Push ONE input sample; emit whatever outputs it completes._ 
```C++
size_t dp_ddc_execute_ctrl_push (
    dp_ddc_state_t * state,
    float _Complex x,
    double rate_ctrl,
    double freq_ctrl,
    float _Complex * out,
    size_t max_out
) 
```



The per-input streaming form of [**dp\_ddc\_execute\_ctrl()**](ddc__core_8h.md#function-dp_ddc_execute_ctrl), and the only form a closed loop can use: a block call has to know its whole control history up front, whereas a carrier or timing loop computes each correction _from_ the outputs already emitted. Both loops close once per symbol, so both ports need this form.


The mix costs one LO step per input; the cascade then emits 0 outputs (the common decimating case, between strobes), 1, or several.




**Parameters:**


* `state` Must be non-NULL. 
* `x` One CF32 input sample. 
* `rate_ctrl` Rate deviation for this input (terminal-stage rate). 
* `freq_ctrl` Frequency deviation for this input, cycles/sample at the input rate. 
* `out` Output buffer for any emitted samples. 
* `max_out` Capacity of `out` (emission stops at this bound). 



**Returns:**

Number of outputs written (0, 1, or more).



```C++
>>> from doppler.ddc import DDC
>>> import numpy as np
>>> ddc = DDC(norm_freq=-0.1, rate=0.25)
>>> t = np.arange(64)
>>> x = np.exp(1j * 2 * np.pi * 0.1 * t).astype(np.complex64)
>>> outs = [ddc.execute_ctrl_push(complex(s), 0.0, 0.0) for s in x]
>>> int(sum(len(o) for o in outs))   # 64 inputs, rate 1/4 -> 16 outs
16
>>> [len(o) for o in outs[:4]]        # 0 outs until a strobe completes
[0, 0, 0, 1]
```
 


        

<hr>



### function dp\_ddc\_execute\_ctrl\_push\_max\_out 

_Output-buffer capacity for one execute\_ctrl\_push() call._ 
```C++
size_t dp_ddc_execute_ctrl_push_max_out (
    dp_ddc_state_t * state,
    double rate_ctrl
) 
```





**Parameters:**


* `state` Must be non-NULL. 
* `rate_ctrl` The rate deviation the input gets. 



**Returns:**

Output capacity in samples. 





        

<hr>



### function dp\_ddc\_execute\_ctrl\_push\_pair 

[_**dp\_ddc\_execute\_ctrl\_push\_tap2()**_](ddc__core_8h.md#function-dp_ddc_execute_ctrl_push_tap2) _, also returning each output's derivative-bank value, its arm and the factor to the unit-noise arm._
```C++
size_t dp_ddc_execute_ctrl_push_pair (
    dp_ddc_state_t * s,
    float _Complex x,
    double rate_ctrl,
    double freq_ctrl,
    float _Complex * out,
    float _Complex * dout,
    uint32_t * arm,
    double * cu,
    size_t max_out,
    float _Complex * lo_out,
    int * n_lo,
    float _Complex * pre_out,
    int * n_pre
) 
```



The front end ahead of the cascade is the tap call's, verbatim: one body serves both. The cascade's part is [**dp\_RateConverter\_execute\_ctrl\_push\_pair()**](RateConverter__core_8h.md#function-dp_rateconverter_execute_ctrl_push_pair). `out` is bit for bit the tap call's output, and `dout`, `arm` and `cu` are as that call documents. A derivative-bank detector forms `Re{ conj(cu y) dy }` from them and holds no table of its own. A front end with no derivative table ([**dp\_ddc\_has\_derivative()**](ddc__core_8h.md#function-dp_ddc_has_derivative) is 0) writes 0 to `dout` and `cu`. [**dp\_ddcr\_execute\_ctrl\_push\_pair()**](ddcr__core_8h.md#function-dp_ddcr_execute_ctrl_push_pair) is the real-input twin.




**Parameters:**


* `s` Must be non-NULL. 
* `x` One input sample. 
* `rate_ctrl` As [**dp\_ddc\_execute\_ctrl\_push\_tap2()**](ddc__core_8h.md#function-dp_ddc_execute_ctrl_push_tap2). 
* `freq_ctrl` As [**dp\_ddc\_execute\_ctrl\_push\_tap2()**](ddc__core_8h.md#function-dp_ddc_execute_ctrl_push_tap2). 
* `out` Terminal outputs. 
* `dout` Derivative-bank values, parallel to `out`. Non-NULL. 
* `arm` Arm indices, parallel to `out`. Non-NULL. 
* `cu` Factors to the unit-noise arm, parallel to `out`. Non-NULL. 
* `max_out` Capacity of `out`, `dout`, `arm` and `cu`. 
* `lo_out` As [**dp\_ddc\_execute\_ctrl\_push\_tap2()**](ddc__core_8h.md#function-dp_ddc_execute_ctrl_push_tap2); may be NULL. 
* `n_lo` As [**dp\_ddc\_execute\_ctrl\_push\_tap2()**](ddc__core_8h.md#function-dp_ddc_execute_ctrl_push_tap2); may be NULL. 
* `pre_out` As [**dp\_ddc\_execute\_ctrl\_push\_tap2()**](ddc__core_8h.md#function-dp_ddc_execute_ctrl_push_tap2); may be NULL. 
* `n_pre` As [**dp\_ddc\_execute\_ctrl\_push\_tap2()**](ddc__core_8h.md#function-dp_ddc_execute_ctrl_push_tap2); may be NULL. 



**Returns:**

Number of terminal outputs written. 





        

<hr>



### function dp\_ddc\_execute\_ctrl\_push\_tap 

[_**dp\_ddc\_execute\_ctrl\_push()**_](ddc__core_8h.md#function-dp_ddc_execute_ctrl_push) _that also hands back the post-LO sample._
```C++
size_t dp_ddc_execute_ctrl_push_tap (
    dp_ddc_state_t * state,
    float _Complex x,
    double rate_ctrl,
    double freq_ctrl,
    float _Complex * out,
    size_t max_out,
    float _Complex * lo_out,
    int * n_lo
) 
```



Identical in every respect, plus a tap on the signal _between_ the mix and the cascade — de-rotated, but not yet decimated or matched-filtered.


The tap exists because a carrier discriminator's unambiguous frequency range is set by the rate it UPDATES at: an M-th-power detector running at rate `F` can only see `|df| < F/(2M)`. Take it from the terminal stage's on-time strobe and that rate is the symbol rate, which is the cleanest possible input and the narrowest possible pull-in. Take it here and the rate is the full input rate — `sps` times wider — at the cost of no matched filtering, so a caller wanting SNR back must run its own arm filter over this stream. That trade is the caller's to make, which is why this is a tap rather than a mode.




**Parameters:**


* `state` Must be non-NULL. 
* `x` One CF32 input sample. 
* `rate_ctrl` Rate deviation for this input (terminal-stage rate). 
* `freq_ctrl` Frequency deviation for this input, cycles/sample at the input rate. 
* `out` Output buffer for any emitted outputs. 
* `max_out` Capacity of `out` (emission stops at this bound). 
* `lo_out` Receives the post-LO, pre-cascade sample when `n_lo` comes back 1. May be NULL. 
* `n_lo` Receives 1 (this front end mixes every input, so always 1 here; the real-input twin gates on its halfband and can return 0). May be NULL. 



**Returns:**

Number of terminal outputs written (0, 1, or more). 





        

<hr>



### function dp\_ddc\_execute\_ctrl\_push\_tap2 

[_**dp\_ddc\_execute\_ctrl\_push\_tap()**_](ddc__core_8h.md#function-dp_ddc_execute_ctrl_push_tap) _, plus the PRE-TERMINAL tap._
```C++
size_t dp_ddc_execute_ctrl_push_tap2 (
    dp_ddc_state_t * state,
    float _Complex x,
    double rate_ctrl,
    double freq_ctrl,
    float _Complex * out,
    size_t max_out,
    float _Complex * lo_out,
    int * n_lo,
    float _Complex * pre_out,
    int * n_pre
) 
```



Two taps, at the two points a carrier discriminator can read without symbol timing, and they are not equivalent:



|tap   |where   |cost    |
|-----|-----|-----|
|`lo_out`   |post-LO, pre-cascade   |full input noise BW    |
|`pre_out`   |post-cascade, post-AGC, pre-MF   |none of the above   |






`pre_out` is the better-conditioned of the two for the reasons docs/design/mpsk.md §3.3 gives: the cascade's own filters have already band-limited it and the AGC has already levelled it, so a half-symbol arm filter bolted onto `lo_out` is a hand-rolled approximation of what this node gives for free. Its rate is [**dp\_ddc\_get\_bank\_sps()**](ddc__core_8h.md#function-dp_ddc_get_bank_sps) samples per symbol.




**Note:**

"Better conditioned" is not "more accurate", and the distinction is measured rather than assumed. The retired tap sweep found no residual-frequency-error advantage for this node over the symbol-rate strobe — three taps carrying one loop bandwidth over one signal settle to the same jitter. What it buys is a usable discriminator with no symbol timing and no arm filter; see doppler#766 for the pull-in-range question that would actually separate them.




**Parameters:**


* `state` Must be non-NULL. 
* `x` One CF32 input sample. 
* `rate_ctrl` Rate deviation for this input (terminal-stage rate). 
* `freq_ctrl` Frequency deviation for this input, cycles/sample at the input rate. 
* `out` Output buffer for any emitted outputs. 
* `max_out` Capacity of `out` (emission stops at this bound). 
* `lo_out` Receives the post-LO, pre-cascade sample when `n_lo` comes back 1. May be NULL. 
* `n_lo` Receives 1 (this front end mixes every input, so always 1 here). May be NULL. 
* `pre_out` Receives the pre-terminal sample; may be NULL. 
* `n_pre` Receives 1 if `pre_out` was written, else 0; may be NULL. A non-terminal stage swallows inputs between its decimation strobes, so this is 0 on those calls. 



**Returns:**

Number of terminal outputs written (0, 1, or more). 





        

<hr>



### function dp\_ddc\_execute\_max\_out 

_Maximum output samples one execute() of x\_len inputs can produce._ 
```C++
size_t dp_ddc_execute_max_out (
    dp_ddc_state_t * state,
    size_t x_len
) 
```



The mix gives one sample for each it takes, so this is what the cascade answers, [**dp\_RateConverter\_execute\_max\_out()**](RateConverter__core_8h.md#function-dp_rateconverter_execute_max_out), below, at and above rate 1. A buffer sized once serves every block up to that length. On a matched DDC, ask again after a steered call: it can leave a sample whose output the next block gives.




**Parameters:**


* `state` Must be non-NULL. 
* `x_len` Number of input samples the matching execute() call sees. 



**Returns:**

Room for that call's output, in samples; 0 for 0. 





        

<hr>



### function dp\_ddc\_get\_bank\_sps 

_Samples per symbol of the pre-terminal tap; a planner outcome._ 
```C++
double dp_ddc_get_bank_sps (
    const dp_ddc_state_t * state
) 
```



Forwarded from [**dp\_RateConverter\_get\_bank\_sps()**](RateConverter__core_8h.md#function-dp_rateconverter_get_bank_sps): the symbol period on the terminal stage's input grid, `pulse_sps / terminal_stage_rate`, fixed at construction. This is the rate of the `pre_out` tap of [**dp\_ddc\_execute\_ctrl\_push\_tap2()**](ddc__core_8h.md#function-dp_ddc_execute_ctrl_push_tap2).




**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

Samples per symbol at the pre-terminal node for the matched flavor; 0.0 for the plain flavor, which has no pulse. 





        

<hr>



### function dp\_ddc\_get\_clipped 

_Has the cascade's CIC clipped its input since the last reset?_ 
```C++
bool dp_ddc_get_clipped (
    const dp_ddc_state_t * state
) 
```



Forwarded from [**dp\_RateConverter\_get\_clipped()**](RateConverter__core_8h.md#function-dp_rateconverter_get_clipped): a CIC bounds its input to its full scale (DP\_CIC\_PAPR\_WIDE as built, 12 dB above unity — see [**cic\_core.h**](cic__core_8h.md)) and clips silently at and past it — the output stays finite and plausible, merely distorted, at a cost of ~25 dB of EVM that no downstream metric attributes to the front end. Sticky until [**dp\_ddc\_reset()**](ddc__core_8h.md#function-dp_ddc_reset); always false for a plan with no CIC stage, which is the honest answer since those plans are scale-free.




**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

true if any CIC input sample has been clipped since create or the last [**dp\_ddc\_reset()**](ddc__core_8h.md#function-dp_ddc_reset); false otherwise. 





        

<hr>



### function dp\_ddc\_get\_group\_delay 

_The DDC's group delay, in its INPUT samples._ 
```C++
double dp_ddc_get_group_delay (
    const dp_ddc_state_t * state
) 
```



Output `k` carries the input at index `k / rate - group_delay`, both counted from create or the last [**dp\_ddc\_reset()**](ddc__core_8h.md#function-dp_ddc_reset), across every execute call: the cascade keeps its history between calls, so one execute of a block and many of its pieces give the same outputs and the same figure. The LO mixes sample by sample and delays nothing, so this is [**dp\_RateConverter\_get\_group\_delay()**](RateConverter__core_8h.md#function-dp_rateconverter_get_group_delay) of the cascade; it includes the droop compensator's centre when `compensate` built one. A caller putting an output against the input's timeline (an event's timestamp) subtracts it. On the matched flavor it is the figure with no control applied: `rate_ctrl` moves the timing by what it has accumulated.




**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

The group delay in input samples; fractional when the cascade ends in a Resampler.



```C++
>>> from doppler.ddc import DDC
>>> DDC(norm_freq=-0.1, rate=0.25).group_delay
54.0
>>> DDC(norm_freq=-0.1, rate=1 / 64).group_delay
63.0
>>> DDC(norm_freq=-0.1, rate=1 / 64, compensate=1).group_delay
255.0
```
 


        

<hr>



### function dp\_ddc\_get\_narrow\_pulse 

_Is this object's rectangular matched filter degenerately narrow?_ 
```C++
bool dp_ddc_get_narrow_pulse (
    const dp_ddc_state_t * state
) 
```



True only for the matched flavor built with `pulse = DP_RC_PULSE_IANDD` and fewer than four output samples per symbol: the rectangle is exactly one symbol wide, so its matched filter is a 2-3 tap sum there. It works, it just barely opens the eye — measured on the timing loop this feeds, a lock statistic of -0.34 at two samples per symbol against +0.95 at four. The RRC spans many symbols and is never affected. Construction also raises a UserWarning, so this is the pull half of the same diagnostic.




**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

true when the matched flavor has `pulse == DP_RC_PULSE_IANDD` and `pulse_sps < 4`; false otherwise (always false for the plain flavor). Fixed at construction. 





        

<hr>



### function dp\_ddc\_get\_norm\_freq 

_Return the current LO normalised frequency (cycles/sample)._ 
```C++
double dp_ddc_get_norm_freq (
    const dp_ddc_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

The LO centre frequency in cycles/sample at the input rate, as last set by create or [**dp\_ddc\_set\_norm\_freq()**](ddc__core_8h.md#function-dp_ddc_set_norm_freq). Per-call `freq_ctrl` deviations are never folded in.



```C++
>>> from doppler.ddc import DDC
>>> ddc = DDC(norm_freq=-0.1, rate=0.25)
>>> ddc.norm_freq
-0.1
```
 


        

<hr>



### function dp\_ddc\_get\_rate 

_Return the configured output/input rate ratio (read-only). The rate is fixed at create time; change it by destroying and recreating the DDC with the new value._ 
```C++
double dp_ddc_get_rate (
    const dp_ddc_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

The output/input sample-rate ratio passed at create time.



```C++
>>> from doppler.ddc import DDC
>>> ddc = DDC(norm_freq=0.0, rate=0.25)
>>> ddc.rate
0.25
```
 


        

<hr>



### function dp\_ddc\_get\_state 

_Serialize_ `state's` _LO + RateConverter state into_`blob` _._
```C++
void dp_ddc_get_state (
    const dp_ddc_state_t * state,
    void * blob
) 
```





**Parameters:**


* `state` Must be non-NULL; not modified. 
* `blob` Caller-owned buffer of at least [**dp\_ddc\_state\_bytes()**](ddc__core_8h.md#function-dp_ddc_state_bytes) bytes. 




        

<hr>



### function dp\_ddc\_has\_derivative 

_Whether the cascade carries the derivative bank_ [_**dp\_ddc\_execute\_ctrl\_push\_pair()**_](ddc__core_8h.md#function-dp_ddc_execute_ctrl_push_pair) _reads._
```C++
int dp_ddc_has_derivative (
    const dp_ddc_state_t * s
) 
```



Forwarded from [**dp\_RateConverter\_has\_derivative()**](RateConverter__core_8h.md#function-dp_rateconverter_has_derivative). A derivative-bank detector checks this when it is built.




**Parameters:**


* `s` Must be non-NULL. 



**Returns:**

1 or 0. 





        

<hr>



### function dp\_ddc\_num\_stages 

_Number of cascade stages (backs the_ `stages` _property)._
```C++
size_t dp_ddc_num_stages (
    const dp_ddc_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

[**dp\_RateConverter\_num\_stages()**](RateConverter__core_8h.md#function-dp_rateconverter_num_stages) of the cascade. 





        

<hr>



### function dp\_ddc\_reset 

_Zero LO phase and resampler history. After reset, the next execute call produces the same output as the first execute after create — useful for reproducible block-by-block processing or looped test fixtures. Also clears the cascade's sticky CIC clip flag (see_ [_**dp\_ddc\_get\_clipped()**_](ddc__core_8h.md#function-dp_ddc_get_clipped) _). The configured norm\_freq and rate are kept._
```C++
void dp_ddc_reset (
    dp_ddc_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL.


```C++
>>> from doppler.ddc import DDC
>>> import numpy as np
>>> ddc = DDC(norm_freq=0.0, rate=0.25)
>>> x = np.ones(64, dtype=np.complex64)
>>> y1 = ddc.execute(x)
>>> ddc.reset()
>>> y2 = ddc.execute(x)
>>> bool(np.array_equal(y1, y2))
True
```
 


        

<hr>



### function dp\_ddc\_run 

_Pure run:_ `(state_in, input) -> (state_out, output)` _; either blob may be NULL (NULL in = current; NULL out = discard)._
```C++
size_t dp_ddc_run (
    dp_ddc_state_t * state,
    const void * state_in,
    void * state_out,
    const float _Complex * in,
    size_t n_in,
    float _Complex * out,
    size_t max_out
) 
```



Restores `state_in` into `state` (when non-NULL), runs [**dp\_ddc\_execute()**](ddc__core_8h.md#function-dp_ddc_execute), then exports the resulting state to `state_out` (when non-NULL).




**Parameters:**


* `state` Must be non-NULL; the working instance. 
* `state_in` Blob to restore first, or NULL to keep the current state. 
* `state_out` Buffer of [**dp\_ddc\_state\_bytes()**](ddc__core_8h.md#function-dp_ddc_state_bytes) bytes that receives the post-run state, or NULL to discard it. 
* `in` CF32 input block. 
* `n_in` Number of input samples. 
* `out` CF32 output buffer. 
* `max_out` Capacity of `out` in samples. 



**Returns:**

Number of output samples written; 0 (and nothing run) when `state_in` is rejected by [**dp\_ddc\_set\_state()**](ddc__core_8h.md#function-dp_ddc_set_state). 





        

<hr>



### function dp\_ddc\_set\_norm\_freq 

_Retune the LO without resetting phase or resampler history. Updates the NCO phase increment atomically so the carrier shift changes seamlessly across block boundaries. The resampler history and LO phase accumulator are left intact, avoiding the transient that a full reset would cause._ 
```C++
void dp_ddc_set_norm_freq (
    dp_ddc_state_t * state,
    double val
) 
```





**Parameters:**


* `state` Must be non-NULL. 
* `val` New normalised frequency (cycles/sample at input rate).


```C++
>>> from doppler.ddc import DDC
>>> ddc = DDC(norm_freq=-0.1, rate=0.25)
>>> ddc.norm_freq = -0.2
>>> ddc.norm_freq
-0.2
```
 


        

<hr>



### function dp\_ddc\_set\_state 

_Restore LO + RateConverter state from_ `blob` _._
```C++
int dp_ddc_set_state (
    dp_ddc_state_t * state,
    const void * blob
) 
```





**Parameters:**


* `state` Must be non-NULL; built with the same rate (and the same flavor/pulse) as the instance that wrote `blob`. 
* `blob` Blob written by [**dp\_ddc\_get\_state()**](ddc__core_8h.md#function-dp_ddc_get_state). 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID if the envelope/rate rejects. 





        

<hr>



### function dp\_ddc\_set\_telemetry 

_Attach (or detach) a telemetry context on the cascade's AGC._ 
```C++
int dp_ddc_set_telemetry (
    dp_ddc_state_t * state,
    dp_tlm_t * tlm,
    const char * prefix,
    uint32_t decim
) 
```



Forwarded verbatim to [**dp\_RateConverter\_set\_telemetry()**](RateConverter__core_8h.md#function-dp_rateconverter_set_telemetry): the mixer and the fixed stages have no loop to report, so the one instrumented child is the cascade's pre-terminal AGC ("&lt;prefix&gt;.gain\_db" and "&lt;prefix&gt;.level\_db"). DP\_OK with no probes when the cascade has no AGC enabled. Setup path, never hot; the context is borrowed and must outlive the attachment. A record's `n` is the block's index, dp\_tlm\_set\_now()'s, and not the sample of the gain update.




**Parameters:**


* `state` Must be non-NULL. 
* `tlm` Telemetry context to attach, or NULL to detach. 
* `prefix` Probe-name prefix, e.g. "rx.agc". 
* `decim` Emit every decim-th gain update; &gt;= 1. 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID when the probe table cannot take the AGC's probes (the attach fails whole). 





        

<hr>



### function dp\_ddc\_stages\_value 

_Label of cascade stage_ `i` _, as_[_**dp\_RateConverter\_stages\_value()**_](RateConverter__core_8h.md#function-dp_rateconverter_stages_value) _._
```C++
const char * dp_ddc_stages_value (
    const dp_ddc_state_t * state,
    size_t i
) 
```





**Parameters:**


* `state` Must be non-NULL. 
* `i` Stage index in `[0, dp_ddc_num_stages(state))`. 



**Returns:**

The label, e.g. `HalfbandDecimator` or `CIC(64)+FIR`.



```C++
>>> from doppler.ddc import DDC
>>> DDC(norm_freq=-0.1, rate=0.25).stages
['HalfbandDecimator', 'HalfbandDecimator']
```
 


        

<hr>



### function dp\_ddc\_state\_bytes 

_Byte size of_ `state's` _blob (envelope + extra + lo + rc)._
```C++
size_t dp_ddc_state_bytes (
    const dp_ddc_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

Size in bytes of the buffer [**dp\_ddc\_get\_state()**](ddc__core_8h.md#function-dp_ddc_get_state) writes and [**dp\_ddc\_set\_state()**](ddc__core_8h.md#function-dp_ddc_set_state) expects; fixed for a given construction. 





        

<hr>
## Macro Definition Documentation





### define DP\_DDC\_STATE\_MAGIC 

_Blob magic for a DDC state blob ("DDC\_")._ 
```C++
#define DP_DDC_STATE_MAGIC `DP_FOURCC ('D', 'D', 'C', '_')`
```




<hr>



### define DP\_DDC\_STATE\_VERSION 

_Blob layout version for a DDC state blob._ 
```C++
#define DP_DDC_STATE_VERSION `1u`
```




<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/ddc/ddc_core.h`

