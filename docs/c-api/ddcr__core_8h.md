

# File ddcr\_core.h



[**FileList**](files.md) **>** [**ddcr**](dir_18bb1adfae8df578c1da0090bbf10ccf.md) **>** [**ddcr\_core.h**](ddcr__core_8h.md)

[Go to the source code of this file](ddcr__core_8h_source.md)

_Real-input Digital Down-Converter — halfband R2C + LO + cascade._ [More...](#detailed-description)

* `#include "doppler/dp_complex.h"`
* `#include <stdbool.h>`
* `#include <stddef.h>`
* `#include <stdint.h>`
* `#include "doppler/lo/lo_core.h"`
* `#include "doppler/RateConverter/RateConverter_core.h"`
* `#include "doppler/resamp/resamp_core.h"`
* `#include "doppler/hbdecim/hbdecim_core.h"`
* `#include "doppler/hbdecim/hbdecim_r2c_core.h"`
* `#include "doppler/cic/cic_core.h"`
* `#include "doppler/fir/fir_core.h"`
* `#include "doppler/resample/resample_core.h"`
* `#include "doppler/agc/agc_core.h"`
* `#include "doppler/dp_tlm/dp_tlm_core.h"`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_ddcr\_extra\_t**](structdp__ddcr__extra__t.md) <br>_DDCR-level payload that follows the state envelope: the one config value the blob layout depends on, checked on restore._  |
| struct | [**dp\_ddcr\_state**](structdp__ddcr__state.md) <br>_DdcR state — the real-to-complex front end, an LO and a cascade._  |


## Public Types

| Type | Name |
| ---: | :--- |
| typedef struct [**dp\_ddcr\_state**](structdp__ddcr__state.md) | [**dp\_ddcr\_state\_t**](#typedef-dp_ddcr_state_t)  <br>_DdcR state — the real-to-complex front end, an LO and a cascade._  |




















## Public Functions

| Type | Name |
| ---: | :--- |
|  size\_t | [**dp\_ddcr\_consumed**](#function-dp_ddcr_consumed) (const [**dp\_ddcr\_state\_t**](ddcr__core_8h.md#typedef-dp_ddcr_state_t) \* s) <br>_Whether the last call took all it was given._  |
|  [**dp\_ddcr\_state\_t**](ddcr__core_8h.md#typedef-dp_ddcr_state_t) \* | [**dp\_ddcr\_create**](#function-dp_ddcr_create) (double norm\_freq, double rate, int compensate) <br>_Create a real-input Digital Down-Converter (Architecture D2). The signal chain is: halfband R2C (2:1, bakes in +fs/4 shift) -&gt; fine LO mix at the intermediate rate (fs\_in/2) -&gt; RateConverter -&gt; CF32 output. The halfband stage uses +-1/0 coefficients (no multiplications) and puts the fine LO and the cascade at fs\_in/2. That is worth ~1.1-1.7x in a whole receiver (it halves the rate ahead of the polyphase matched filter, so the gain grows with samples/symbol) and close to nothing for the front end alone_  _see the file header for the measurements. Use it because the input IS real._ |
|  [**dp\_ddcr\_state\_t**](ddcr__core_8h.md#typedef-dp_ddcr_state_t) \* | [**dp\_ddcr\_create\_matched**](#function-dp_ddcr_create_matched) (double norm\_freq, double rate, int pulse, double beta, size\_t span, double pulse\_sps, size\_t num\_phases) <br>_Create a real-input DDC whose terminal stage IS a matched filter._  |
|  [**dp\_ddcr\_state\_t**](ddcr__core_8h.md#typedef-dp_ddcr_state_t) \* | [**dp\_ddcr\_create\_matched\_scaled**](#function-dp_ddcr_create_matched_scaled) (double norm\_freq, double rate, int pulse, double beta, size\_t span, double pulse\_sps, size\_t num\_phases, int arms) <br>[_**dp\_ddcr\_create\_matched()**_](ddcr__core_8h.md#function-dp_ddcr_create_matched) _, with the terminal stage's arm kind chosen._ |
|  void | [**dp\_ddcr\_destroy**](#function-dp_ddcr_destroy) ([**dp\_ddcr\_state\_t**](ddcr__core_8h.md#typedef-dp_ddcr_state_t) \* s) <br>_Free all resources held by a DDCR instance. Releases the halfband, RateConverter, and LO substructures, then the struct itself. Passing NULL is a no-op._  |
|  size\_t | [**dp\_ddcr\_execute**](#function-dp_ddcr_execute) ([**dp\_ddcr\_state\_t**](ddcr__core_8h.md#typedef-dp_ddcr_state_t) \* s, const float \* in, size\_t n\_in, float \_Complex \* out, size\_t max\_out) <br>_Process a block of real float32 samples through the full DDCR signal chain: halfband R2C → LO mix → RateConverter → CF32. The halfband decimates by 2 and applies a built-in +fs/4 frequency shift; the fine NCO then completes the tuning. State is maintained across calls for contiguous streaming. Output length ≈ n\_in \* rate (±1 from polyphase indexing). A real tone at input normalised frequency f\_c has amplitude 0.5 in the baseband output (one-sided spectrum), consistent with analytic signal theory._  |
|  size\_t | [**dp\_ddcr\_execute\_ctrl**](#function-dp_ddcr_execute_ctrl) ([**dp\_ddcr\_state\_t**](ddcr__core_8h.md#typedef-dp_ddcr_state_t) \* s, const float \* x, size\_t n\_in, double rate\_ctrl, double freq\_ctrl, float \_Complex \* out, size\_t max\_out) <br>_Process a real block, steering both control ports._  |
|  size\_t | [**dp\_ddcr\_execute\_ctrl\_max\_out**](#function-dp_ddcr_execute_ctrl_max_out) ([**dp\_ddcr\_state\_t**](ddcr__core_8h.md#typedef-dp_ddcr_state_t) \* s, size\_t x\_len, double rate\_ctrl) <br>_Output samples_ [_**dp\_ddcr\_execute\_ctrl()**_](ddcr__core_8h.md#function-dp_ddcr_execute_ctrl) _needs room for to take a whole block: more than it takes in, when the control asks for it. It serves every block up to that length at this control. On a matched Ddcr, ask again after a call with another control: it can leave a sample whose output the next block gives._ |
|  size\_t | [**dp\_ddcr\_execute\_ctrl\_push**](#function-dp_ddcr_execute_ctrl_push) ([**dp\_ddcr\_state\_t**](ddcr__core_8h.md#typedef-dp_ddcr_state_t) \* s, float x, double rate\_ctrl, double freq\_ctrl, float \_Complex \* out, size\_t max\_out) <br>_Push ONE real input sample; emit whatever outputs it completes._  |
|  size\_t | [**dp\_ddcr\_execute\_ctrl\_push\_max\_out**](#function-dp_ddcr_execute_ctrl_push_max_out) ([**dp\_ddcr\_state\_t**](ddcr__core_8h.md#typedef-dp_ddcr_state_t) \* s, double rate\_ctrl) <br>_Output-buffer size for ONE pushed input._  |
|  size\_t | [**dp\_ddcr\_execute\_ctrl\_push\_pair**](#function-dp_ddcr_execute_ctrl_push_pair) ([**dp\_ddcr\_state\_t**](ddcr__core_8h.md#typedef-dp_ddcr_state_t) \* s, float x, double rate\_ctrl, double freq\_ctrl, float \_Complex \* out, float \_Complex \* dout, uint32\_t \* arm, double \* cu, size\_t max\_out, float \_Complex \* lo\_out, int \* n\_lo, float \_Complex \* pre\_out, int \* n\_pre) <br>[_**dp\_ddcr\_execute\_ctrl\_push\_tap2()**_](ddcr__core_8h.md#function-dp_ddcr_execute_ctrl_push_tap2) _, also returning each output's derivative-bank value, its arm and the factor to the unit-noise arm._ |
|  size\_t | [**dp\_ddcr\_execute\_ctrl\_push\_tap**](#function-dp_ddcr_execute_ctrl_push_tap) ([**dp\_ddcr\_state\_t**](ddcr__core_8h.md#typedef-dp_ddcr_state_t) \* s, float x, double rate\_ctrl, double freq\_ctrl, float \_Complex \* out, size\_t max\_out, float \_Complex \* lo\_out, int \* n\_lo) <br>[_**dp\_ddcr\_execute\_ctrl\_push()**_](ddcr__core_8h.md#function-dp_ddcr_execute_ctrl_push) _that also hands back the post-LO sample._ |
|  size\_t | [**dp\_ddcr\_execute\_ctrl\_push\_tap2**](#function-dp_ddcr_execute_ctrl_push_tap2) ([**dp\_ddcr\_state\_t**](ddcr__core_8h.md#typedef-dp_ddcr_state_t) \* s, float x, double rate\_ctrl, double freq\_ctrl, float \_Complex \* out, size\_t max\_out, float \_Complex \* lo\_out, int \* n\_lo, float \_Complex \* pre\_out, int \* n\_pre) <br>[_**dp\_ddcr\_execute\_ctrl\_push\_tap()**_](ddcr__core_8h.md#function-dp_ddcr_execute_ctrl_push_tap) _, plus the MFR-INPUT tap._ |
|  size\_t | [**dp\_ddcr\_execute\_max\_out**](#function-dp_ddcr_execute_max_out) ([**dp\_ddcr\_state\_t**](ddcr__core_8h.md#typedef-dp_ddcr_state_t) \* s, size\_t x\_len) <br>_Maximum output samples one execute() of x\_len inputs can produce._  |
|  double | [**dp\_ddcr\_get\_bank\_sps**](#function-dp_ddcr_get_bank_sps) (const [**dp\_ddcr\_state\_t**](ddcr__core_8h.md#typedef-dp_ddcr_state_t) \* s) <br>_Samples per symbol of the MFR-input tap; a planner outcome. Identical to the complex twin's at every rate ratio —_ `bank_sps` _is symbol-relative, so the halfband's 2:1 is absorbed by the plan._ |
|  bool | [**dp\_ddcr\_get\_clipped**](#function-dp_ddcr_get_clipped) (const [**dp\_ddcr\_state\_t**](ddcr__core_8h.md#typedef-dp_ddcr_state_t) \* s) <br>_Has the cascade's CIC clipped its input since the last reset?_  |
|  double | [**dp\_ddcr\_get\_group\_delay**](#function-dp_ddcr_get_group_delay) (const [**dp\_ddcr\_state\_t**](ddcr__core_8h.md#typedef-dp_ddcr_state_t) \* s) <br>_The DDCR's group delay, in its INPUT samples._  |
|  bool | [**dp\_ddcr\_get\_narrow\_pulse**](#function-dp_ddcr_get_narrow_pulse) (const [**dp\_ddcr\_state\_t**](ddcr__core_8h.md#typedef-dp_ddcr_state_t) \* s) <br>_Is this object's rectangular matched filter degenerately narrow?_  |
|  double | [**dp\_ddcr\_get\_norm\_freq**](#function-dp_ddcr_get_norm_freq) (const [**dp\_ddcr\_state\_t**](ddcr__core_8h.md#typedef-dp_ddcr_state_t) \* s) <br>_Return the current fine NCO normalised frequency at the intermediate rate (fs\_in/2, cycles/sample)._  |
|  double | [**dp\_ddcr\_get\_rate**](#function-dp_ddcr_get_rate) (const [**dp\_ddcr\_state\_t**](ddcr__core_8h.md#typedef-dp_ddcr_state_t) \* s) <br>_Return the total configured rate (fs\_out / fs\_in, read-only). This is the end-to-end ratio from ADC input to CF32 output. Change it by destroying and recreating the DDCR._  |
|  void | [**dp\_ddcr\_get\_state**](#function-dp_ddcr_get_state) (const [**dp\_ddcr\_state\_t**](ddcr__core_8h.md#typedef-dp_ddcr_state_t) \* s, void \* blob) <br>_Serialize_ `s's` _full-chain state into_`blob` _._ |
|  int | [**dp\_ddcr\_has\_derivative**](#function-dp_ddcr_has_derivative) (const [**dp\_ddcr\_state\_t**](ddcr__core_8h.md#typedef-dp_ddcr_state_t) \* s) <br>_Whether the cascade carries the derivative bank_ [_**dp\_ddcr\_execute\_ctrl\_push\_pair()**_](ddcr__core_8h.md#function-dp_ddcr_execute_ctrl_push_pair) _reads._ |
|  size\_t | [**dp\_ddcr\_num\_stages**](#function-dp_ddcr_num_stages) (const [**dp\_ddcr\_state\_t**](ddcr__core_8h.md#typedef-dp_ddcr_state_t) \* s) <br>_Number of stages, the R2C halfband first (backs_ `stages` _)._ |
|  void | [**dp\_ddcr\_reset**](#function-dp_ddcr_reset) ([**dp\_ddcr\_state\_t**](ddcr__core_8h.md#typedef-dp_ddcr_state_t) \* s) <br>_Zero halfband filter history, LO phase, and resampler history. After reset, the next execute call reproduces the output of the first call after create, enabling repeatable block-by-block tests. The tuning (norm\_freq) and rate are kept; the CIC clip flag reported by_ [_**dp\_ddcr\_get\_clipped()**_](ddcr__core_8h.md#function-dp_ddcr_get_clipped) _is cleared with the cascade._ |
|  size\_t | [**dp\_ddcr\_run**](#function-dp_ddcr_run) ([**dp\_ddcr\_state\_t**](ddcr__core_8h.md#typedef-dp_ddcr_state_t) \* s, const void \* state\_in, void \* state\_out, const float \* in, size\_t n\_in, float \_Complex \* out, size\_t max\_out) <br>_Pure run: inject_ `state_in` _, process_`in` _, export_`state_out` _—_`(state_in, input) -> (state_out, output)` _over an engine treated as immutable config. Either state may be NULL (NULL in = use current; NULL out = discard)._`state_in` _/_`state_out` _may alias._ |
|  void | [**dp\_ddcr\_set\_norm\_freq**](#function-dp_ddcr_set_norm_freq) ([**dp\_ddcr\_state\_t**](ddcr__core_8h.md#typedef-dp_ddcr_state_t) \* s, double norm\_freq) <br>_Retune the fine NCO without resetting halfband or resampler history. Updates the LO phase increment only; state is preserved for seamless tuning across block boundaries._  |
|  int | [**dp\_ddcr\_set\_state**](#function-dp_ddcr_set_state) ([**dp\_ddcr\_state\_t**](ddcr__core_8h.md#typedef-dp_ddcr_state_t) \* s, const void \* blob) <br>_Restore full-chain state from_ `blob` _into_`s` _._ |
|  int | [**dp\_ddcr\_set\_telemetry**](#function-dp_ddcr_set_telemetry) ([**dp\_ddcr\_state\_t**](ddcr__core_8h.md#typedef-dp_ddcr_state_t) \* s, [**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* tlm, const char \* prefix, uint32\_t decim) <br>_Attach (or detach) a telemetry context on the cascade's AGC._  |
|  const char \* | [**dp\_ddcr\_stages\_value**](#function-dp_ddcr_stages_value) (const [**dp\_ddcr\_state\_t**](ddcr__core_8h.md#typedef-dp_ddcr_state_t) \* s, size\_t i) <br>_Label of stage_ `i:` __`HalfbandDecimatorR2C` _, then the cascade's labels (_[_**dp\_RateConverter\_stages\_value()**_](RateConverter__core_8h.md#function-dp_rateconverter_stages_value) _)._ |
|  size\_t | [**dp\_ddcr\_state\_bytes**](#function-dp_ddcr_state_bytes) (const [**dp\_ddcr\_state\_t**](ddcr__core_8h.md#typedef-dp_ddcr_state_t) \* s) <br>_Byte size of_ `s's` _state blob (envelope + extra + chain)._ |



























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_DDCR\_STATE\_MAGIC**](ddcr__core_8h.md#define-dp_ddcr_state_magic)  `[**DP\_FOURCC**](dp__state_8h.md#define-dp_fourcc) ('D', 'D', 'C', 'R')`<br>_Magic tag ("DDCR") stamped in a DDCR state blob's envelope._  |
| define  | [**DP\_DDCR\_STATE\_VERSION**](ddcr__core_8h.md#define-dp_ddcr_state_version)  `1u`<br>_Layout version of the DDCR state blob; bumped on any change._  |

## Detailed Description


The real-input twin of [**ddc/ddc\_core.h**](ddc__core_8h.md)'s Ddc: identical from the LO onwards, behind a real-to-complex front end.



```C++
float in (fs_in)  →  halfband R2C (2:1, embedded fs/4 shift)
                  →  LO mix at intermediate rate (fs_in/2)
                  →  RateConverter  →  CF32 out (fs_out)
```



norm\_freq: Fine NCO frequency at the INTERMEDIATE rate (fs\_in/2). To tune a real tone at f\_carrier (input normalised) to DC: set norm\_freq = -(2\*f\_carrier + 0.5). Total output rate: fs\_out = rate \* fs\_in (rate &lt; 0.5).


The halfband R2C step has an fs/4 frequency shift baked in at zero extra multiplications — the +/-1/0 coefficients multiply for free — and everything after it (the fine LO and the whole cascade) runs at fs\_in/2.


What that is worth, measured rather than assumed: for the FRONT END alone, against Ddc fed the same stream promoted to complex, essentially nothing — 1.04x to 1.40x end to end at total rates 0.25/0.125/0.0625, and 0.74x to 1.13x once the real-&gt;complex promote is charged to Ddc, with the ratio wandering by block size the way a memory-bound measurement does. The free coefficients are real; multiplies are simply not what this path pays for.


Where the half rate DOES pay is a whole receiver, because it halves the sample rate ahead of the polyphase matched filter: MpskReceiverR against MpskReceiver on the same stream measures 1.13x at sps=20/m\_out=8, 1.50x at sps=32/m\_out=8 and 1.69x at sps=64/m\_out=8. It rises toward 2x with sps (more of the total cost is then pre-MF) but cannot reach it, since both paths fire the same m\_out terminal dot products per symbol and those dominate at low sps. Choose DdcR because your input IS real, not for a factor of two.


Like Ddc it has a matched _flavor_ (dp\_ddcr\_create\_matched, Python `MatchedDdcr`) that puts the pulse on the cascade's terminal stage, and the same two control ports — see [**ddc/ddc\_core.h**](ddc__core_8h.md)'s file header for what the ports are and why they are duals.



```C++
// Tune a real tone at +0.1*fs to DC, decimate by 4
// norm_freq at intermediate rate: -(2 * 0.1 + 0.5) = -0.7
dp_ddcr_state_t *ddcr = dp_ddcr_create(-0.7, 0.25, 0);
float _Complex out[4096];
size_t m = dp_ddcr_execute(ddcr, real_in, 1024, out, 4096);
dp_ddcr_destroy(ddcr);
```
 


    
## Public Types Documentation




### typedef dp\_ddcr\_state\_t 

_DdcR state — the real-to-complex front end, an LO and a cascade._ 
```C++
typedef struct dp_ddcr_state dp_ddcr_state_t;
```



Do not initialise directly; use [**dp\_ddcr\_create()**](ddcr__core_8h.md#function-dp_ddcr_create) or [**dp\_ddcr\_create\_matched()**](ddcr__core_8h.md#function-dp_ddcr_create_matched). 


        

<hr>
## Public Functions Documentation




### function dp\_ddcr\_consumed 

_Whether the last call took all it was given._ 
```C++
size_t dp_ddcr_consumed (
    const dp_ddcr_state_t * s
) 
```



Answers for the last [**dp\_ddcr\_execute()**](ddcr__core_8h.md#function-dp_ddcr_execute) or [**dp\_ddcr\_execute\_ctrl()**](ddcr__core_8h.md#function-dp_ddcr_execute_ctrl), and for the last push, in any form, whose length is 1, as [**dp\_RateConverter\_consumed()**](RateConverter__core_8h.md#function-dp_rateconverter_consumed) does. A sample the halfband holds for its pair is taken, also with no room. 0 means that input or outputs were lost: call [**dp\_ddcr\_reset()**](ddcr__core_8h.md#function-dp_ddcr_reset) before going on. Until then this can stay 0. An empty block answers its length, 0.




**Parameters:**


* `s` Must be non-NULL. 



**Returns:**

The block's length, 1 for a push, when nothing was lost, else 0. 





        

<hr>



### function dp\_ddcr\_create 

_Create a real-input Digital Down-Converter (Architecture D2). The signal chain is: halfband R2C (2:1, bakes in +fs/4 shift) -&gt; fine LO mix at the intermediate rate (fs\_in/2) -&gt; RateConverter -&gt; CF32 output. The halfband stage uses +-1/0 coefficients (no multiplications) and puts the fine LO and the cascade at fs\_in/2. That is worth ~1.1-1.7x in a whole receiver (it halves the rate ahead of the polyphase matched filter, so the gain grows with samples/symbol) and close to nothing for the front end alone_  _see the file header for the measurements. Use it because the input IS real._
```C++
dp_ddcr_state_t * dp_ddcr_create (
    double norm_freq,
    double rate,
    int compensate
) 
```





**Parameters:**


* `norm_freq` Fine NCO frequency at the intermediate rate (fs\_in/2, cycles/sample). To tune a real tone at normalised input frequency f\_c to DC, set norm\_freq = -(2\*f\_c + 0.5). 
* `rate` Total output/input rate. Must be in (0, 0.5) because the halfband pre-decimates by 2. 
* `compensate` As [**dp\_ddc\_create()**](ddc__core_8h.md#function-dp_ddc_create): non-zero appends the cascade's CIC droop compensator after a CIC stage, which flattens a CIC plan's channel (at most 0.20 dB to 0.25 fs\_out; the band is in [**dp\_ciccompmf()**](resample__core_8h.md#function-dp_ciccompmf)); a plan with no CIC is unchanged. It adds its centre to [**dp\_ddcr\_get\_group\_delay()**](ddcr__core_8h.md#function-dp_ddcr_get_group_delay). Python defaults it to 0. 



**Returns:**

Non-NULL on success, NULL on OOM or invalid args.



```C++
>>> from doppler.ddc import Ddcr
>>> ddcr = Ddcr(norm_freq=-0.7, rate=0.25)
>>> ddcr.norm_freq
-0.7
>>> ddcr.rate
0.25
>>> Ddcr(norm_freq=-0.7, rate=1 / 64, compensate=1).stages
['HalfbandDecimatorR2C', 'CIC(32)+FIR']
```
 


        

<hr>



### function dp\_ddcr\_create\_matched 

_Create a real-input DDC whose terminal stage IS a matched filter._ 
```C++
dp_ddcr_state_t * dp_ddcr_create_matched (
    double norm_freq,
    double rate,
    int pulse,
    double beta,
    size_t span,
    double pulse_sps,
    size_t num_phases
) 
```



The matched flavor of DdcR (Python: `MatchedDdcr`), and identical to [**dp\_ddc\_create\_matched()**](ddc__core_8h.md#function-dp_ddc_create_matched) from the LO onwards — the halfband R2C front end is a fixed 2:1 integer stage, so the pulse still lands on the cascade's terminal stage and both control ports mean exactly what they mean there.


Note the rate arithmetic the halfband imposes: the cascade behind it runs at `2*rate`, and this function does that on the caller's behalf, so a caller wanting `m` outputs per symbol still passes the TOTAL `rate = m/sps`. `pulse_sps` is in **output** samples, so the front end does not affect it.




**Parameters:**


* `norm_freq` Fine NCO frequency at the INTERMEDIATE rate (fs\_in/2) — the same reference [**dp\_ddcr\_create()**](ddcr__core_8h.md#function-dp_ddcr_create) uses. 
* `rate` Total output/input rate; must be in (0, 0.5). 
* `pulse` DP\_RC\_PULSE\_RRC / DP\_RC\_PULSE\_IANDD (DP\_RC\_PULSE\_NONE is invalid here — use [**dp\_ddcr\_create()**](ddcr__core_8h.md#function-dp_ddcr_create)). 
* `beta` RRC roll-off in `[0, 1]` (ignored for the rectangle). 
* `span` One-sided RRC span in symbols (ignored for the rectangle). 
* `pulse_sps` The pulse's period in **output** samples. 
* `num_phases` Terminal-stage arms; a power of two. 



**Returns:**

Non-NULL on success, NULL on a bad parameter or OOM.



```C++
>>> from doppler.ddc import MatchedDdcr
>>> rx = MatchedDdcr(norm_freq=-0.6875, rate=2 / 16, pulse="rrc")
>>> rx.rate
0.125
```
 


        

<hr>



### function dp\_ddcr\_create\_matched\_scaled 

[_**dp\_ddcr\_create\_matched()**_](ddcr__core_8h.md#function-dp_ddcr_create_matched) _, with the terminal stage's arm kind chosen._
```C++
dp_ddcr_state_t * dp_ddcr_create_matched_scaled (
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



The arm kind passes straight through to [**dp\_RateConverter\_create\_matched\_scaled()**](RateConverter__core_8h.md#function-dp_rateconverter_create_matched_scaled), and that function's documentation holds here unchanged. DP\_RC\_ARM\_SAMPLED is what [**dp\_ddcr\_create\_matched()**](ddcr__core_8h.md#function-dp_ddcr_create_matched) builds, and Gardner and the DTTL read these arms. DP\_RC\_ARM\_SYMBOL and DP\_RC\_ARM\_UNIT\_NOISE build the optimum arms with the derivative tables beside them, which a derivative-bank timing detector reads through [**dp\_ddcr\_execute\_ctrl\_push\_pair()**](ddcr__core_8h.md#function-dp_ddcr_execute_ctrl_push_pair) (docs/design/ratesync-timing.md, 9.1). The real-input twin of [**dp\_ddc\_create\_matched\_scaled()**](ddc__core_8h.md#function-dp_ddc_create_matched_scaled).




**Parameters:**


* `norm_freq` As [**dp\_ddcr\_create\_matched()**](ddcr__core_8h.md#function-dp_ddcr_create_matched). 
* `rate` As [**dp\_ddcr\_create\_matched()**](ddcr__core_8h.md#function-dp_ddcr_create_matched). 
* `pulse` As [**dp\_ddcr\_create\_matched()**](ddcr__core_8h.md#function-dp_ddcr_create_matched). 
* `beta` As [**dp\_ddcr\_create\_matched()**](ddcr__core_8h.md#function-dp_ddcr_create_matched). 
* `span` As [**dp\_ddcr\_create\_matched()**](ddcr__core_8h.md#function-dp_ddcr_create_matched). 
* `pulse_sps` As [**dp\_ddcr\_create\_matched()**](ddcr__core_8h.md#function-dp_ddcr_create_matched). 
* `num_phases` As [**dp\_ddcr\_create\_matched()**](ddcr__core_8h.md#function-dp_ddcr_create_matched). 
* `arms` DP\_RC\_ARM\_SAMPLED, DP\_RC\_ARM\_SYMBOL or DP\_RC\_ARM\_UNIT\_NOISE. 



**Returns:**

As [**dp\_ddcr\_create\_matched()**](ddcr__core_8h.md#function-dp_ddcr_create_matched), and NULL for an `arms` that is none of the three. 





        

<hr>



### function dp\_ddcr\_destroy 

_Free all resources held by a DDCR instance. Releases the halfband, RateConverter, and LO substructures, then the struct itself. Passing NULL is a no-op._ 
```C++
void dp_ddcr_destroy (
    dp_ddcr_state_t * s
) 
```





**Parameters:**


* `s` DDCR to free, or NULL. Invalid after the call.


```C++
>>> from doppler.ddc import Ddcr
>>> ddcr = Ddcr(norm_freq=0.0, rate=0.25)
>>> ddcr.close()   # releases C memory immediately
```
 


        

<hr>



### function dp\_ddcr\_execute 

_Process a block of real float32 samples through the full DDCR signal chain: halfband R2C → LO mix → RateConverter → CF32. The halfband decimates by 2 and applies a built-in +fs/4 frequency shift; the fine NCO then completes the tuning. State is maintained across calls for contiguous streaming. Output length ≈ n\_in \* rate (±1 from polyphase indexing). A real tone at input normalised frequency f\_c has amplitude 0.5 in the baseband output (one-sided spectrum), consistent with analytic signal theory._ 
```C++
size_t dp_ddcr_execute (
    dp_ddcr_state_t * s,
    const float * in,
    size_t n_in,
    float _Complex * out,
    size_t max_out
) 
```



Uses a scratch buffer kept in the state (about n\_in complex samples), grown when a block is larger than any before it. The growth aborts on out-of-memory, as every library allocation does (dp\_xrealloc()), so a return of 0 always means "no output yet", never a failure.




**Parameters:**


* `s` Must be non-NULL. 
* `in` Real float32 input block. 
* `n_in` Number of input samples (C-only, hidden from Python). 
* `out` CF32 output buffer (C-only, hidden from Python). 
* `max_out` Output buffer capacity (C-only, hidden from Python). 



**Returns:**

Number of output samples written (C-only); 0 for n\_in == 0.



```C++
>>> from doppler.ddc import Ddcr
>>> import numpy as np
>>> ddcr = Ddcr(norm_freq=-0.7, rate=0.25)
>>> t = np.arange(4096)
>>> x = np.cos(2 * np.pi * 0.1 * t).astype(np.float32)
>>> out = np.empty(len(x), dtype=np.complex64)
>>> y = ddcr.execute(x, out)
>>> y.shape
(1024,)
>>> y.dtype
dtype('complex64')
>>> round(float(abs(y[500])), 2)   # analytic signal of a unit cosine
1.0
```
 


        

<hr>



### function dp\_ddcr\_execute\_ctrl 

_Process a real block, steering both control ports._ 
```C++
size_t dp_ddcr_execute_ctrl (
    dp_ddcr_state_t * s,
    const float * x,
    size_t n_in,
    double rate_ctrl,
    double freq_ctrl,
    float _Complex * out,
    size_t max_out
) 
```



The control-port form of [**dp\_ddcr\_execute()**](ddcr__core_8h.md#function-dp_ddcr_execute); see [**dp\_ddc\_execute\_ctrl()**](ddc__core_8h.md#function-dp_ddc_execute_ctrl) for the semantics, which are identical except for where the LO lives.




**Parameters:**


* `s` Must be non-NULL. 
* `x` Real float32 input block. 
* `n_in` Number of input samples. 
* `rate_ctrl` Rate deviation added to the terminal Resampler stage's rate (referenced to the terminal, post-decimation rate). 
* `freq_ctrl` Frequency deviation added to the fine LO, in cycles/sample at the INTERMEDIATE rate (fs\_in/2) — the halfband has already decimated by two by the time the mix happens, so a discriminator working in cycles per ADC sample must be doubled before it lands here. 
* `out` CF32 output buffer. 
* `max_out` Capacity of `out` in samples. 



**Returns:**

Number of output samples written.



```C++
>>> from doppler.ddc import Ddcr
>>> import numpy as np
>>> ddcr = Ddcr(norm_freq=-0.5, rate=0.25)  # LO 0.2 short of tune
>>> t = np.arange(4096)
>>> x = np.cos(2 * np.pi * 0.1 * t).astype(np.float32)
>>> y = ddcr.execute_ctrl(x, 0.0, -0.2)     # ctrl completes the tune
>>> y.shape
(1024,)
>>> round(float(abs(y[100:].mean())), 2)    # real tone -> DC, amp 1.0
1.0
```
 


        

<hr>



### function dp\_ddcr\_execute\_ctrl\_max\_out 

_Output samples_ [_**dp\_ddcr\_execute\_ctrl()**_](ddcr__core_8h.md#function-dp_ddcr_execute_ctrl) _needs room for to take a whole block: more than it takes in, when the control asks for it. It serves every block up to that length at this control. On a matched Ddcr, ask again after a call with another control: it can leave a sample whose output the next block gives._
```C++
size_t dp_ddcr_execute_ctrl_max_out (
    dp_ddcr_state_t * s,
    size_t x_len,
    double rate_ctrl
) 
```





**Parameters:**


* `s` Must be non-NULL. 
* `x_len` Real input samples of the block. 
* `rate_ctrl` The rate deviation it gets. 



**Returns:**

Output capacity in samples; 0 for an empty block. 





        

<hr>



### function dp\_ddcr\_execute\_ctrl\_push 

_Push ONE real input sample; emit whatever outputs it completes._ 
```C++
size_t dp_ddcr_execute_ctrl_push (
    dp_ddcr_state_t * s,
    float x,
    double rate_ctrl,
    double freq_ctrl,
    float _Complex * out,
    size_t max_out
) 
```



The per-input streaming form of [**dp\_ddcr\_execute\_ctrl()**](ddcr__core_8h.md#function-dp_ddcr_execute_ctrl), for a closed loop. The halfband consumes two inputs per intermediate sample, so every other push does no mixing and emits nothing at all — the LO advances (and its control is applied) once per _intermediate_ sample, which is the rate the LO runs at.




**Parameters:**


* `s` Must be non-NULL. 
* `x` One real float32 input sample. 
* `rate_ctrl` Rate deviation for this input (terminal-stage rate). 
* `freq_ctrl` Frequency deviation, cycles/sample at fs\_in/2. 
* `out` Output buffer for any emitted samples. 
* `max_out` Capacity of `out`. 



**Returns:**

Number of outputs written (0, 1, or more).



```C++
>>> from doppler.ddc import Ddcr
>>> import numpy as np
>>> ddcr = Ddcr(norm_freq=-0.7, rate=0.25)
>>> x = np.cos(2 * np.pi * 0.1 * np.arange(128)).astype(np.float32)
>>> outs = [ddcr.execute_ctrl_push(float(s), 0.0, 0.0) for s in x]
>>> int(sum(len(o) for o in outs))  # 128 real inputs, rate 1/4 -> 32
32
>>> [len(o) for o in outs[:4]]      # halfband: 0 until a strobe
[0, 0, 0, 1]
```
 


        

<hr>



### function dp\_ddcr\_execute\_ctrl\_push\_max\_out 

_Output-buffer size for ONE pushed input._ 
```C++
size_t dp_ddcr_execute_ctrl_push_max_out (
    dp_ddcr_state_t * s,
    double rate_ctrl
) 
```





**Parameters:**


* `s` Must be non-NULL. 
* `rate_ctrl` The rate deviation it gets. 



**Returns:**

Output capacity in samples. 





        

<hr>



### function dp\_ddcr\_execute\_ctrl\_push\_pair 

[_**dp\_ddcr\_execute\_ctrl\_push\_tap2()**_](ddcr__core_8h.md#function-dp_ddcr_execute_ctrl_push_tap2) _, also returning each output's derivative-bank value, its arm and the factor to the unit-noise arm._
```C++
size_t dp_ddcr_execute_ctrl_push_pair (
    dp_ddcr_state_t * s,
    float x,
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



The front end ahead of the cascade is the tap call's, verbatim: one body serves both. The cascade's part is [**dp\_RateConverter\_execute\_ctrl\_push\_pair()**](RateConverter__core_8h.md#function-dp_rateconverter_execute_ctrl_push_pair). `out` is bit for bit the tap call's output, and `dout`, `arm` and `cu` are as that call documents. A derivative-bank detector forms `Re{ conj(cu y) dy }` from them and holds no table of its own. A front end with no derivative table ([**dp\_ddcr\_has\_derivative()**](ddcr__core_8h.md#function-dp_ddcr_has_derivative) is 0) writes 0 to `dout` and `cu`. The real-input twin of [**dp\_ddc\_execute\_ctrl\_push\_pair()**](ddc__core_8h.md#function-dp_ddc_execute_ctrl_push_pair). On a push the halfband swallows, it writes nothing and returns 0.




**Parameters:**


* `s` Must be non-NULL. 
* `x` One input sample. 
* `rate_ctrl` As [**dp\_ddcr\_execute\_ctrl\_push\_tap2()**](ddcr__core_8h.md#function-dp_ddcr_execute_ctrl_push_tap2). 
* `freq_ctrl` As [**dp\_ddcr\_execute\_ctrl\_push\_tap2()**](ddcr__core_8h.md#function-dp_ddcr_execute_ctrl_push_tap2). 
* `out` Terminal outputs. 
* `dout` Derivative-bank values, parallel to `out`. Non-NULL. 
* `arm` Arm indices, parallel to `out`. Non-NULL. 
* `cu` Factors to the unit-noise arm, parallel to `out`. Non-NULL. 
* `max_out` Capacity of `out`, `dout`, `arm` and `cu`. 
* `lo_out` As [**dp\_ddcr\_execute\_ctrl\_push\_tap2()**](ddcr__core_8h.md#function-dp_ddcr_execute_ctrl_push_tap2); may be NULL. 
* `n_lo` As [**dp\_ddcr\_execute\_ctrl\_push\_tap2()**](ddcr__core_8h.md#function-dp_ddcr_execute_ctrl_push_tap2); may be NULL. 
* `pre_out` As [**dp\_ddcr\_execute\_ctrl\_push\_tap2()**](ddcr__core_8h.md#function-dp_ddcr_execute_ctrl_push_tap2); may be NULL. 
* `n_pre` As [**dp\_ddcr\_execute\_ctrl\_push\_tap2()**](ddcr__core_8h.md#function-dp_ddcr_execute_ctrl_push_tap2); may be NULL. 



**Returns:**

Number of terminal outputs written. 





        

<hr>



### function dp\_ddcr\_execute\_ctrl\_push\_tap 

[_**dp\_ddcr\_execute\_ctrl\_push()**_](ddcr__core_8h.md#function-dp_ddcr_execute_ctrl_push) _that also hands back the post-LO sample._
```C++
size_t dp_ddcr_execute_ctrl_push_tap (
    dp_ddcr_state_t * s,
    float x,
    double rate_ctrl,
    double freq_ctrl,
    float _Complex * out,
    size_t max_out,
    float _Complex * lo_out,
    int * n_lo
) 
```



The real-input twin of [**dp\_ddc\_execute\_ctrl\_push\_tap()**](ddc__core_8h.md#function-dp_ddc_execute_ctrl_push_tap); see that function for why the tap exists (a carrier discriminator's unambiguous range is set by the rate it updates at, so a caller may want the widest, least-filtered stream rather than the cleanest one).


The one difference is that this front end does NOT mix every input: the 2:1 halfband consumes two real inputs per intermediate sample, so `n_lo` comes back 0 on every other push and `lo_out` is untouched. The tapped stream therefore runs at `fs_in/2`, the LO's own rate — half as fast as the complex twin's for the same nominal `sps`, which halves this tap's frequency range in input-referred terms exactly as it halves everything else the LO sees.




**Parameters:**


* `s` Must be non-NULL. 
* `x` One real float32 input sample. 
* `rate_ctrl` Rate deviation for this input (terminal-stage rate). 
* `freq_ctrl` Frequency deviation, cycles/sample at fs\_in/2. 
* `out` Output buffer for any emitted outputs. 
* `max_out` Capacity of `out`. 
* `lo_out` Receives the post-LO, pre-cascade sample when `n_lo` comes back 1. May be NULL. 
* `n_lo` Receives 1 when the halfband fired for this input and the LO stepped, 0 otherwise. May be NULL. 



**Returns:**

Number of terminal outputs written (0, 1, or more). 





        

<hr>



### function dp\_ddcr\_execute\_ctrl\_push\_tap2 

[_**dp\_ddcr\_execute\_ctrl\_push\_tap()**_](ddcr__core_8h.md#function-dp_ddcr_execute_ctrl_push_tap) _, plus the MFR-INPUT tap._
```C++
size_t dp_ddcr_execute_ctrl_push_tap2 (
    dp_ddcr_state_t * s,
    float x,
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



The real-input twin of [**dp\_ddc\_execute\_ctrl\_push\_tap2()**](ddc__core_8h.md#function-dp_ddc_execute_ctrl_push_tap2). `pre_out` receives the cascade's output after every integer stage and after the AGC but ahead of the terminal matched filter — the node an NDA carrier discriminator can read with no symbol timing. Its rate is [**dp\_ddcr\_get\_bank\_sps()**](ddcr__core_8h.md#function-dp_ddcr_get_bank_sps) samples per symbol.


The halfband gates the whole call: on the inputs it swallows there is no LO step and no cascade push, so `n_lo` and `n_pre` both come back 0.




**Parameters:**


* `s` Must be non-NULL. 
* `x` One real input sample. 
* `rate_ctrl` Rate deviation for this input (terminal-stage rate). 
* `freq_ctrl` Frequency deviation, cycles/sample at the LO's own (halved) intermediate rate. 
* `out` Output buffer for any emitted outputs. 
* `max_out` Capacity of `out`. 
* `lo_out` Receives the post-LO, pre-cascade sample when `n_lo` comes back 1. May be NULL. 
* `n_lo` Receives 1 when the halfband emitted and the LO stepped, else 0. May be NULL. 
* `pre_out` Receives the MFR-input sample; may be NULL. 
* `n_pre` Receives 1 if `pre_out` was written, else 0; may be NULL. 



**Returns:**

Number of terminal outputs written. 





        

<hr>



### function dp\_ddcr\_execute\_max\_out 

_Maximum output samples one execute() of x\_len inputs can produce._ 
```C++
size_t dp_ddcr_execute_max_out (
    dp_ddcr_state_t * s,
    size_t x_len
) 
```



What the cascade answers for the halfband's half of the block, [**dp\_RateConverter\_execute\_max\_out()**](RateConverter__core_8h.md#function-dp_rateconverter_execute_max_out). It can be more than the block: one sample can complete a CIC's sum, and a resampler behind it then gives two. A buffer sized once serves every block up to that length. On a matched Ddcr, ask again after a steered call: it can leave a sample whose output the next block gives. 

**Parameters:**


* `s` Must be non-NULL. 
* `x_len` Real input samples the matching execute() call sees. 



**Returns:**

Room for that call's output, in samples; 0 for 0. 





        

<hr>



### function dp\_ddcr\_get\_bank\_sps 

_Samples per symbol of the MFR-input tap; a planner outcome. Identical to the complex twin's at every rate ratio —_ `bank_sps` _is symbol-relative, so the halfband's 2:1 is absorbed by the plan._
```C++
double dp_ddcr_get_bank_sps (
    const dp_ddcr_state_t * s
) 
```





**Parameters:**


* `s` Must be non-NULL. 



**Returns:**

[**dp\_RateConverter\_get\_bank\_sps()**](RateConverter__core_8h.md#function-dp_rateconverter_get_bank_sps) of the cascade. 





        

<hr>



### function dp\_ddcr\_get\_clipped 

_Has the cascade's CIC clipped its input since the last reset?_ 
```C++
bool dp_ddcr_get_clipped (
    const dp_ddcr_state_t * s
) 
```



Forwarded from [**dp\_RateConverter\_get\_clipped()**](RateConverter__core_8h.md#function-dp_rateconverter_get_clipped); see [**dp\_ddc\_get\_clipped()**](ddc__core_8h.md#function-dp_ddc_get_clipped). The halfband R2C front end has unity passband gain and a real tone lands at amplitude 0.5 in the analytic output, so a full-scale ADC stream sits comfortably inside the CIC's bound — but a scaled-up input does not.




**Parameters:**


* `s` Must be non-NULL. 



**Returns:**

true if any CIC stage has clipped since create or the last [**dp\_ddcr\_reset()**](ddcr__core_8h.md#function-dp_ddcr_reset); always false when the plan has no CIC. 





        

<hr>



### function dp\_ddcr\_get\_group\_delay 

_The DDCR's group delay, in its INPUT samples._ 
```C++
double dp_ddcr_get_group_delay (
    const dp_ddcr_state_t * s
) 
```



Output `k` carries the input at index `k / rate - group_delay`, both counted from create or the last reset, across every execute call. It is the R2C halfband's delay ([**dp\_hbdecim\_r2c\_get\_group\_delay()**](hbdecim__r2c__core_8h.md#function-dp_hbdecim_r2c_get_group_delay), at the input rate) plus twice the cascade's ([**dp\_RateConverter\_get\_group\_delay()**](RateConverter__core_8h.md#function-dp_rateconverter_get_group_delay), at the halfband's output rate, where each sample is two inputs); the LO delays nothing. With `compensate` it includes the compensator's centre. On the matched flavor it is the figure with no control applied.




**Parameters:**


* `s` Must be non-NULL. 



**Returns:**

The group delay in input samples.



```C++
>>> from doppler.ddc import Ddcr
>>> Ddcr(norm_freq=-0.7, rate=0.25).group_delay
54.0
>>> Ddcr(norm_freq=-0.7, rate=1 / 64, compensate=1).group_delay
272.0
```
 


        

<hr>



### function dp\_ddcr\_get\_narrow\_pulse 

_Is this object's rectangular matched filter degenerately narrow?_ 
```C++
bool dp_ddcr_get_narrow_pulse (
    const dp_ddcr_state_t * s
) 
```



The real chain's copy of [**dp\_ddc\_get\_narrow\_pulse()**](ddc__core_8h.md#function-dp_ddc_get_narrow_pulse): true only for the matched flavor with `pulse = DP_RC_PULSE_IANDD` and fewer than four output samples per symbol, where the one-symbol-wide rectangle's matched filter is a 2-3 tap sum. Construction also raises a UserWarning.




**Parameters:**


* `s` Must be non-NULL. 



**Returns:**

true for a matched IANDD flavor with pulse\_sps &lt; 4, else false; fixed at construction. 





        

<hr>



### function dp\_ddcr\_get\_norm\_freq 

_Return the current fine NCO normalised frequency at the intermediate rate (fs\_in/2, cycles/sample)._ 
```C++
double dp_ddcr_get_norm_freq (
    const dp_ddcr_state_t * s
) 
```





**Parameters:**


* `s` Must be non-NULL. 



**Returns:**

The LO's norm\_freq as last set by create or [**dp\_ddcr\_set\_norm\_freq()**](ddcr__core_8h.md#function-dp_ddcr_set_norm_freq); excludes any per-call freq\_ctrl.



```C++
>>> from doppler.ddc import Ddcr
>>> ddcr = Ddcr(norm_freq=-0.7, rate=0.25)
>>> ddcr.norm_freq
-0.7
```
 


        

<hr>



### function dp\_ddcr\_get\_rate 

_Return the total configured rate (fs\_out / fs\_in, read-only). This is the end-to-end ratio from ADC input to CF32 output. Change it by destroying and recreating the DDCR._ 
```C++
double dp_ddcr_get_rate (
    const dp_ddcr_state_t * s
) 
```





**Parameters:**


* `s` Must be non-NULL. 



**Returns:**

The rate passed to create, in (0, 0.5).



```C++
>>> from doppler.ddc import Ddcr
>>> ddcr = Ddcr(norm_freq=0.0, rate=0.25)
>>> ddcr.rate
0.25
```
 


        

<hr>



### function dp\_ddcr\_get\_state 

_Serialize_ `s's` _full-chain state into_`blob` _._
```C++
void dp_ddcr_get_state (
    const dp_ddcr_state_t * s,
    void * blob
) 
```





**Parameters:**


* `s` Must be non-NULL; not modified. 
* `blob` Caller-owned buffer of at least dp\_ddcr\_state\_bytes(s) bytes. 




        

<hr>



### function dp\_ddcr\_has\_derivative 

_Whether the cascade carries the derivative bank_ [_**dp\_ddcr\_execute\_ctrl\_push\_pair()**_](ddcr__core_8h.md#function-dp_ddcr_execute_ctrl_push_pair) _reads._
```C++
int dp_ddcr_has_derivative (
    const dp_ddcr_state_t * s
) 
```



Forwarded from [**dp\_RateConverter\_has\_derivative()**](RateConverter__core_8h.md#function-dp_rateconverter_has_derivative). A derivative-bank detector checks this when it is built.




**Parameters:**


* `s` Must be non-NULL. 



**Returns:**

1 or 0. 





        

<hr>



### function dp\_ddcr\_num\_stages 

_Number of stages, the R2C halfband first (backs_ `stages` _)._
```C++
size_t dp_ddcr_num_stages (
    const dp_ddcr_state_t * s
) 
```





**Parameters:**


* `s` Must be non-NULL. 



**Returns:**

1 + [**dp\_RateConverter\_num\_stages()**](RateConverter__core_8h.md#function-dp_rateconverter_num_stages) of the cascade. 





        

<hr>



### function dp\_ddcr\_reset 

_Zero halfband filter history, LO phase, and resampler history. After reset, the next execute call reproduces the output of the first call after create, enabling repeatable block-by-block tests. The tuning (norm\_freq) and rate are kept; the CIC clip flag reported by_ [_**dp\_ddcr\_get\_clipped()**_](ddcr__core_8h.md#function-dp_ddcr_get_clipped) _is cleared with the cascade._
```C++
void dp_ddcr_reset (
    dp_ddcr_state_t * s
) 
```





**Parameters:**


* `s` Must be non-NULL.


```C++
>>> from doppler.ddc import Ddcr
>>> import numpy as np
>>> ddcr = Ddcr(norm_freq=0.0, rate=0.25)
>>> x = np.ones(64, dtype=np.float32)
>>> out = np.empty(64, dtype=np.complex64)
>>> y1 = ddcr.execute(x, out).copy()
>>> ddcr.reset()
>>> y2 = ddcr.execute(x, out)
>>> bool(np.array_equal(y1, y2))
True
```
 


        

<hr>



### function dp\_ddcr\_run 

_Pure run: inject_ `state_in` _, process_`in` _, export_`state_out` _—_`(state_in, input) -> (state_out, output)` _over an engine treated as immutable config. Either state may be NULL (NULL in = use current; NULL out = discard)._`state_in` _/_`state_out` _may alias._
```C++
size_t dp_ddcr_run (
    dp_ddcr_state_t * s,
    const void * state_in,
    void * state_out,
    const float * in,
    size_t n_in,
    float _Complex * out,
    size_t max_out
) 
```





**Parameters:**


* `s` Must be non-NULL. 
* `state_in` Blob to restore before processing, or NULL to keep the current state. 
* `state_out` Buffer of dp\_ddcr\_state\_bytes(s) bytes that receives the state after processing, or NULL. 
* `in` Real float32 input block. 
* `n_in` Number of input samples. 
* `out` CF32 output buffer. 
* `max_out` Capacity of `out` in samples. 



**Returns:**

Number of CF32 output samples written; 0 (with nothing processed and `state_out` untouched) if `state_in` is rejected. 





        

<hr>



### function dp\_ddcr\_set\_norm\_freq 

_Retune the fine NCO without resetting halfband or resampler history. Updates the LO phase increment only; state is preserved for seamless tuning across block boundaries._ 
```C++
void dp_ddcr_set_norm_freq (
    dp_ddcr_state_t * s,
    double norm_freq
) 
```





**Parameters:**


* `s` Must be non-NULL. 
* `norm_freq` New frequency at the intermediate rate (fs\_in/2).


```C++
>>> from doppler.ddc import Ddcr
>>> ddcr = Ddcr(norm_freq=-0.7, rate=0.25)
>>> ddcr.norm_freq = -0.5
>>> ddcr.norm_freq
-0.5
```
 


        

<hr>



### function dp\_ddcr\_set\_state 

_Restore full-chain state from_ `blob` _into_`s` _._
```C++
int dp_ddcr_set_state (
    dp_ddcr_state_t * s,
    const void * blob
) 
```



Children are restored in chain order (halfband, LO, cascade), each validating its own sub-envelope; a child that rejects aborts the restore with DP\_ERR\_INVALID, leaving any earlier children already restored.




**Parameters:**


* `s` Must be non-NULL; built with the same descriptor as the engine that produced `blob`. 
* `blob` A blob from [**dp\_ddcr\_get\_state()**](ddcr__core_8h.md#function-dp_ddcr_get_state), of dp\_ddcr\_state\_bytes(s) bytes. 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID if the envelope/rate disagree with `s` (rebuild the engine from the matching descriptor first). 





        

<hr>



### function dp\_ddcr\_set\_telemetry 

_Attach (or detach) a telemetry context on the cascade's AGC._ 
```C++
int dp_ddcr_set_telemetry (
    dp_ddcr_state_t * s,
    dp_tlm_t * tlm,
    const char * prefix,
    uint32_t decim
) 
```



The twin of [**dp\_ddc\_set\_telemetry()**](ddc__core_8h.md#function-dp_ddc_set_telemetry), forwarded to the same [**dp\_RateConverter\_set\_telemetry()**](RateConverter__core_8h.md#function-dp_rateconverter_set_telemetry) over the same cascade: the R2C front end and the fixed stages have no loop to report, so the one instrumented child is the pre-terminal AGC ("&lt;prefix&gt;.gain\_db" and "&lt;prefix&gt;.level\_db"). DP\_OK with no probes when the cascade has no AGC enabled. A record's `n` is the block's index, dp\_tlm\_set\_now()'s, and not the sample of the gain update.




**Parameters:**


* `s` Must be non-NULL. 
* `tlm` Telemetry context to attach, or NULL to detach. 
* `prefix` Probe-name prefix, e.g. "rx.agc". 
* `decim` Emit every decim-th gain update; &gt;= 1. 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID when the probe table cannot take the AGC's probes (the attach fails whole). 





        

<hr>



### function dp\_ddcr\_stages\_value 

_Label of stage_ `i:` __`HalfbandDecimatorR2C` _, then the cascade's labels (_[_**dp\_RateConverter\_stages\_value()**_](RateConverter__core_8h.md#function-dp_rateconverter_stages_value) _)._
```C++
const char * dp_ddcr_stages_value (
    const dp_ddcr_state_t * s,
    size_t i
) 
```





**Parameters:**


* `s` Must be non-NULL. 
* `i` Stage index in `[0, dp_ddcr_num_stages(s))`. 



**Returns:**

The label; NULL if `i` is out of range.



```C++
>>> from doppler.ddc import Ddcr
>>> Ddcr(norm_freq=-0.7, rate=0.25).stages
['HalfbandDecimatorR2C', 'HalfbandDecimator']
```
 


        

<hr>



### function dp\_ddcr\_state\_bytes 

_Byte size of_ `s's` _state blob (envelope + extra + chain)._
```C++
size_t dp_ddcr_state_bytes (
    const dp_ddcr_state_t * s
) 
```





**Parameters:**


* `s` Must be non-NULL. 



**Returns:**

Bytes the caller must provide to [**dp\_ddcr\_get\_state()**](ddcr__core_8h.md#function-dp_ddcr_get_state); fixed for a given (rate, pulse) configuration. 





        

<hr>
## Macro Definition Documentation





### define DP\_DDCR\_STATE\_MAGIC 

_Magic tag ("DDCR") stamped in a DDCR state blob's envelope._ 
```C++
#define DP_DDCR_STATE_MAGIC `DP_FOURCC ('D', 'D', 'C', 'R')`
```




<hr>



### define DP\_DDCR\_STATE\_VERSION 

_Layout version of the DDCR state blob; bumped on any change._ 
```C++
#define DP_DDCR_STATE_VERSION `1u`
```




<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/ddcr/ddcr_core.h`

