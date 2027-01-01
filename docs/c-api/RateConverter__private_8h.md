

# File RateConverter\_private.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**RateConverter**](dir_f243cfbf2f82d96e6953dd99cc2498dd.md) **>** [**RateConverter\_private.h**](RateConverter__private_8h.md)

[Go to the source code of this file](RateConverter__private_8h_source.md)

_A matched RateConverter's sizing internals: the lone-symbol eye and the outputs as a linear map._ [More...](#detailed-description)

* `#include "doppler/RateConverter/RateConverter_core.h"`
* `#include <stddef.h>`
* `#include <stdint.h>`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_rc\_pre\_t**](structdp__rc__pre__t.md) <br>_The stages ahead of a matched converter's bank as one filter at its input rate: output_ `q` _of the last of them is_`sum_j g[j] x[a q + b - j]` _._ |
| struct | [**dp\_rc\_reader\_t**](structdp__rc__reader__t.md) <br>_What the output model and the eyes read from a matched converter, built once for a group of reads (#3514)._  |






















## Public Functions

| Type | Name |
| ---: | :--- |
|  double | [**dp\_RateConverter\_get\_lone\_eye**](#function-dp_rateconverter_get_lone_eye) (const [**dp\_RateConverter\_state\_t**](structdp__RateConverter__state__t.md) \* s) <br>[_**dp\_RateConverter\_get\_data\_eye()**_](RateConverter__core_8h.md#function-dp_rateconverter_get_data_eye) _for a lone symbol: the same sum with no neighbor._ |
|  int | [**dp\_RateConverter\_output\_model**](#function-dp_rateconverter_output_model) (const [**dp\_RateConverter\_state\_t**](structdp__RateConverter__state__t.md) \* s, size\_t n\_out, const double \* at, const int \* deriv, double phase, int n0, size\_t n\_sym, double \* resp, double \* cov, uint32\_t \* arm, double \* es) <br>_The converter's outputs as a linear map of the symbols and the noise, from its tables: what a timing detector's statistics are computed from (docs/design/ratesync-timing.md, 9.4)._  |
|  size\_t | [**dp\_\_RateConverter\_execute\_ctrl\_push\_pos**](#function-dp__rateconverter_execute_ctrl_push_pos) ([**dp\_RateConverter\_state\_t**](structdp__RateConverter__state__t.md) \* s, float \_Complex x, double ctrl, float \_Complex \* out, double \* pos, size\_t max\_out) <br>[_**dp\_RateConverter\_execute\_ctrl\_push\_tap()**_](RateConverter__core_8h.md#function-dp_rateconverter_execute_ctrl_push_tap) _with no taps, also returning where each output sits on the terminal stage's input._ |
|  size\_t | [**dp\_\_RateConverter\_inputs\_until**](#function-dp__rateconverter_inputs_until) (const [**dp\_RateConverter\_state\_t**](structdp__RateConverter__state__t.md) \* s, size\_t k, double ctrl) <br>_The inputs until the_ `k-th` _output from here, that one's included._ |
|  size\_t | [**dp\_\_RateConverter\_last\_push**](#function-dp__rateconverter_last_push) ([**dp\_RateConverter\_state\_t**](structdp__RateConverter__state__t.md) \* s, float \_Complex v, double ctrl, float \_Complex \* out, size\_t max\_out) <br>_One sample of_ [_**dp\_\_RateConverter\_run\_ahead()**_](RateConverter__private_8h.md#function-dp__rateconverter_run_ahead) _'s through the AGC and the last stage._ |
|  double | [**dp\_\_RateConverter\_pre\_decim**](#function-dp__rateconverter_pre_decim) (const [**dp\_RateConverter\_state\_t**](structdp__RateConverter__state__t.md) \* s) <br>_The converter inputs one terminal-stage input stands for: the decimation of the integer stages ahead of the terminal resampler, or of the whole plan when it has no fractional tail._  |
|  size\_t | [**dp\_\_RateConverter\_push\_block**](#function-dp__rateconverter_push_block) ([**dp\_RateConverter\_state\_t**](structdp__RateConverter__state__t.md) \* s, const float \_Complex \* x, size\_t n, double ctrl, float \_Complex \* out, size\_t max\_out) <br>[_**dp\_RateConverter\_execute\_ctrl\_push()**_](RateConverter__core_8h.md#function-dp_rateconverter_execute_ctrl_push) _on each of_`n` _samples, at one control: the same outputs and the same state._ |
|  int | [**dp\_\_RateConverter\_run\_ahead**](#function-dp__rateconverter_run_ahead) ([**dp\_RateConverter\_state\_t**](structdp__RateConverter__state__t.md) \* s, const float \_Complex \*\* x, size\_t \* n) <br>_The stages ahead of the last one, on a block._  |
|  void | [**dp\_rc\_reader\_close**](#function-dp_rc_reader_close) ([**dp\_rc\_reader\_t**](structdp__rc__reader__t.md) \* r) <br>_Release what a reader holds and zero it. A NULL, zeroed or closed reader is a no-op; closing twice is safe._  |
|  int | [**dp\_rc\_reader\_open**](#function-dp_rc_reader_open) (const [**dp\_RateConverter\_state\_t**](structdp__RateConverter__state__t.md) \* s, int with\_noise, [**dp\_rc\_reader\_t**](structdp__rc__reader__t.md) \* r) <br>_Open a reader on a matched converter with derivative tables._  |
|  int | [**dp\_rc\_reader\_output\_model**](#function-dp_rc_reader_output_model) (const [**dp\_rc\_reader\_t**](structdp__rc__reader__t.md) \* r, size\_t n\_out, const double \* at, const int \* deriv, double phase, int n0, size\_t n\_sym, double \* resp, double \* cov, uint32\_t \* arm, double \* es) <br>[_**dp\_RateConverter\_output\_model()**_](RateConverter__private_8h.md#function-dp_rateconverter_output_model) _from an open reader._ |


## Public Static Functions

| Type | Name |
| ---: | :--- |
|  double | [**dp\_\_RateConverter\_pos\_to\_input**](#function-dp__rateconverter_pos_to_input) (double pos, double decim, double gd) <br>_A_ [_**dp\_\_RateConverter\_execute\_ctrl\_push\_pos()**_](RateConverter__private_8h.md#function-dp__rateconverter_execute_ctrl_push_pos) _place on the converter's own input clock, where the output's CONTENT sits._ |
|  void | [**dp\_\_RateConverter\_set\_consumed**](#function-dp__rateconverter_set_consumed) ([**dp\_RateConverter\_state\_t**](structdp__RateConverter__state__t.md) \* s, size\_t consumed) <br>_Say what_ [_**dp\_RateConverter\_consumed()**_](RateConverter__core_8h.md#function-dp_rateconverter_consumed) _answers, for an owner whose call ended before the converter's._ |


























## Detailed Description


Kept out of [**RateConverter\_core.h**](RateConverter__core_8h.md) because no caller outside the library needs them: their users are RateSync's sizing and the receivers built on it, in C, and the converter's own tests and validators. A `_private.h` is not exported from the shared library (check\_installed\_headers.py); a component reaches it through the static archive, as async\_dsss\_pool reaches [**async\_dsss\_receiver\_private.h**](async__dsss__receiver__private_8h.md). A public header, and so an inline function in one, must not include it. 


    
## Public Functions Documentation




### function dp\_RateConverter\_get\_lone\_eye 

[_**dp\_RateConverter\_get\_data\_eye()**_](RateConverter__core_8h.md#function-dp_rateconverter_get_data_eye) _for a lone symbol: the same sum with no neighbor._
```C++
double dp_RateConverter_get_lone_eye (
    const dp_RateConverter_state_t * s
) 
```



The rectangle's optimum arms put a lone symbol at their designed place, so on them it reads only what the group delay's instant differs from that by, the arm truncation: under 0.0005 symbol on 1024 arms, 0.0039 on 64 arms at 16 input samples a symbol and two outputs. The root-raised cosine's is not near zero (+0.026 at span 4): its group delay names the arms' centroid, not the pulse's center.




**Parameters:**


* `s` Must be non-NULL. 



**Returns:**

As [**dp\_RateConverter\_get\_data\_eye()**](RateConverter__core_8h.md#function-dp_rateconverter_get_data_eye). 





        

<hr>



### function dp\_RateConverter\_output\_model 

_The converter's outputs as a linear map of the symbols and the noise, from its tables: what a timing detector's statistics are computed from (docs/design/ratesync-timing.md, 9.4)._ 
```C++
int dp_RateConverter_output_model (
    const dp_RateConverter_state_t * s,
    size_t n_out,
    const double * at,
    const int * deriv,
    double phase,
    int n0,
    size_t n_sym,
    double * resp,
    double * cov,
    uint32_t * arm,
    double * es
) 
```



Output `i` sits `at[i]` symbols after symbol 0's center on the timeline [**dp\_RateConverter\_get\_data\_eye()**](RateConverter__core_8h.md#function-dp_rateconverter_get_data_eye) uses: its instant is the one [**dp\_RateConverter\_get\_group\_delay()**](RateConverter__core_8h.md#function-dp_rateconverter_get_group_delay) names for that place, so the data eye's own output has `at =  dp_RateConverter_get_data_eye()`. `phase` places symbol 0 on the bank's grid, a fraction of a bank sample; a loop steered across the arms sees every phase, and a caller averages over it. For symbols `a_j`, `j = n0 .. n0 + n_sym - 1`, of the transmitted pulse at unit amplitude, and complex white noise of variance `s2` a sample at the converter's input,  exactly, for every symbol the output reads within the range given. `deriv[i]` non-zero reads the derivative bank (the paired call's `dy`) for output `i`; `arm[i]` returns the arm it reads, the index of `ml_c`. `*es` returns the transmitted symbol's energy in input samples, so Es/N0 `gamma` means `s2 = es / gamma`.


Computed per call from the tables, as [**dp\_RateConverter\_get\_data\_eye()**](RateConverter__core_8h.md#function-dp_rateconverter_get_data_eye) is: a sizing call made at create, not on the hot path.




**Parameters:**


* `s` A matched converter with derivative tables ([**dp\_RateConverter\_has\_derivative()**](RateConverter__core_8h.md#function-dp_rateconverter_has_derivative)). 
* `n_out` Outputs described, &gt; 0. 
* `at` Each output's place, in symbols after symbol 0's center. 
* `deriv` Each output's bank: 0 the bank, non-zero the derivative bank; NULL for all 0. 
* `phase` Symbol 0 on the bank's grid, in [0, 1). 
* `n0` The first symbol described. 
* `n_sym` Symbols described, &gt; 0. 
* `resp` `n_out x n_sym`, row-major. 
* `cov` `n_out x n_out`, row-major. 
* `arm` `n_out` arm indices; may be NULL. 
* `es` The symbol's energy in input samples; may be NULL. 



**Returns:**

DP\_OK; DP\_ERR\_INVALID for a bad argument or a converter with no derivative tables; DP\_ERR\_MEMORY when memory is refused. 





        

<hr>



### function dp\_\_RateConverter\_execute\_ctrl\_push\_pos 

[_**dp\_RateConverter\_execute\_ctrl\_push\_tap()**_](RateConverter__core_8h.md#function-dp_rateconverter_execute_ctrl_push_tap) _with no taps, also returning where each output sits on the terminal stage's input._
```C++
size_t dp__RateConverter_execute_ctrl_push_pos (
    dp_RateConverter_state_t * s,
    float _Complex x,
    double ctrl,
    float _Complex * out,
    double * pos,
    size_t max_out
) 
```



`out` is bit for bit the tap form's from the same state and input. `pos[j]` is [**dp\_resamp\_execute\_ctrl\_push\_pos()**](resamp__core_8h.md#function-dp_resamp_execute_ctrl_push_pos)'s for the terminal stage: the tick's place in terminal-stage inputs, relative to the one this call offers it, group delay not included. A call whose sample the integer stages swallow emits nothing and writes nothing. A plan with no fractional tail reports -1: its last stage emits on the input that completes it.


dp\_\_RateConverter\_pos\_to\_input() turns it into the converter's own input clock. Kept private: its caller is MpskReceiver's strobe time (doppler#3177), and the place it names is only as good as the group delay that converts it.




**Parameters:**


* `s` State. Must be non-NULL. 
* `x` One input sample. 
* `ctrl` As [**dp\_RateConverter\_execute\_ctrl\_push\_tap()**](RateConverter__core_8h.md#function-dp_rateconverter_execute_ctrl_push_tap). 
* `out` Terminal outputs. 
* `pos` Their places, parallel to `out`. Must be non-NULL. 
* `max_out` Capacity of `out` and `pos`. 



**Returns:**

Number of outputs written. 





        

<hr>



### function dp\_\_RateConverter\_inputs\_until 

_The inputs until the_ `k-th` _output from here, that one's included._
```C++
size_t dp__RateConverter_inputs_until (
    const dp_RateConverter_state_t * s,
    size_t k,
    double ctrl
) 
```



With `ctrl` on every one of them, the k-th output comes on that input or later, and on no input before.




**Parameters:**


* `s` State. Must be non-NULL, its last stage a resampler. 
* `k` Which output, 1 for the next. 
* `ctrl` As [**dp\_RateConverter\_execute\_ctrl\_push\_tap()**](RateConverter__core_8h.md#function-dp_rateconverter_execute_ctrl_push_tap). 



**Returns:**

The count, 1 or more. 





        

<hr>



### function dp\_\_RateConverter\_last\_push 

_One sample of_ [_**dp\_\_RateConverter\_run\_ahead()**_](RateConverter__private_8h.md#function-dp__rateconverter_run_ahead) _'s through the AGC and the last stage._
```C++
size_t dp__RateConverter_last_push (
    dp_RateConverter_state_t * s,
    float _Complex v,
    double ctrl,
    float _Complex * out,
    size_t max_out
) 
```





**Parameters:**


* `s` State. Must be non-NULL, its last stage a resampler. 
* `v` The sample. 
* `ctrl` As [**dp\_RateConverter\_execute\_ctrl\_push\_tap()**](RateConverter__core_8h.md#function-dp_rateconverter_execute_ctrl_push_tap). 
* `out` Outputs. 
* `max_out` Capacity of `out`. 



**Returns:**

Number of outputs written. 





        

<hr>



### function dp\_\_RateConverter\_pre\_decim 

_The converter inputs one terminal-stage input stands for: the decimation of the integer stages ahead of the terminal resampler, or of the whole plan when it has no fractional tail._ 
```C++
double dp__RateConverter_pre_decim (
    const dp_RateConverter_state_t * s
) 
```





**Parameters:**


* `s` State. Must be non-NULL. 



**Returns:**

The decimation, &gt;= 1. 





        

<hr>



### function dp\_\_RateConverter\_push\_block 

[_**dp\_RateConverter\_execute\_ctrl\_push()**_](RateConverter__core_8h.md#function-dp_rateconverter_execute_ctrl_push) _on each of_`n` _samples, at one control: the same outputs and the same state._
```C++
size_t dp__RateConverter_push_block (
    dp_RateConverter_state_t * s,
    const float _Complex * x,
    size_t n,
    double ctrl,
    float _Complex * out,
    size_t max_out
) 
```



No sample is lost: where the stages ahead have no memory for the block, the samples go through one by one.




**Parameters:**


* `s` State. Must be non-NULL, its last stage a resampler. 
* `x` The samples. 
* `n` How many. 
* `ctrl` As [**dp\_RateConverter\_execute\_ctrl\_push\_tap()**](RateConverter__core_8h.md#function-dp_rateconverter_execute_ctrl_push_tap). 
* `out` Outputs. 
* `max_out` Capacity of `out`. Must be room for all of them. 



**Returns:**

Number of outputs written. 





        

<hr>



### function dp\_\_RateConverter\_run\_ahead 

_The stages ahead of the last one, on a block._ 
```C++
int dp__RateConverter_run_ahead (
    dp_RateConverter_state_t * s,
    const float _Complex ** x,
    size_t * n
) 
```



With [**dp\_\_RateConverter\_last\_push()**](RateConverter__private_8h.md#function-dp__rateconverter_last_push) on each sample this leaves, in order, it is [**dp\_RateConverter\_execute\_ctrl\_push()**](RateConverter__core_8h.md#function-dp_rateconverter_execute_ctrl_push) on each input, output and state, for a loop that steers the last stage by what came out of it: the control reaches no stage ahead. One sample is left on every D-th input since create or reset (D is [**dp\_\_RateConverter\_pre\_decim()**](RateConverter__private_8h.md#function-dp__rateconverter_pre_decim)).




**Parameters:**


* `s` State. Must be non-NULL, its last stage a resampler. 
* `x` In: the samples. Out: what was left of them, in place when no stage is ahead, else in a buffer of the converter's, good until its next call on a block. 
* `n` In: how many. Out: how many were left. 



**Returns:**

1, or 0 with nothing run when memory is refused. 





        

<hr>



### function dp\_rc\_reader\_close 

_Release what a reader holds and zero it. A NULL, zeroed or closed reader is a no-op; closing twice is safe._ 
```C++
void dp_rc_reader_close (
    dp_rc_reader_t * r
) 
```





**Parameters:**


* `r` The reader; may be NULL. 




        

<hr>



### function dp\_rc\_reader\_open 

_Open a reader on a matched converter with derivative tables._ 
```C++
int dp_rc_reader_open (
    const dp_RateConverter_state_t * s,
    int with_noise,
    dp_rc_reader_t * r
) 
```





**Parameters:**


* `s` The converter. Must outlive the reader. 
* `with_noise` Non-zero to build the noise table the output model reads; the eyes read none. 
* `r` A zeroed or closed reader. 



**Returns:**

DP\_OK; DP\_ERR\_INVALID for a NULL argument, a reader that is already open (it is left as it was), or a converter with no derivative tables ([**dp\_RateConverter\_output\_model()**](RateConverter__private_8h.md#function-dp_rateconverter_output_model)'s refusal); DP\_ERR\_MEMORY when memory is refused. On a refusal `r` holds nothing and is closed. 





        

<hr>



### function dp\_rc\_reader\_output\_model 

[_**dp\_RateConverter\_output\_model()**_](RateConverter__private_8h.md#function-dp_rateconverter_output_model) _from an open reader._
```C++
int dp_rc_reader_output_model (
    const dp_rc_reader_t * r,
    size_t n_out,
    const double * at,
    const int * deriv,
    double phase,
    int n0,
    size_t n_sym,
    double * resp,
    double * cov,
    uint32_t * arm,
    double * es
) 
```



The same arguments, checks, outputs and bytes, `r` in place of the converter. The arguments are checked first, as the one-call function checks them; then whether the reader is current and opened with the noise table. Both refusals are DP\_ERR\_INVALID, and nothing is written.




**Parameters:**


* `r` An open reader. 
* `n_out` As [**dp\_RateConverter\_output\_model()**](RateConverter__private_8h.md#function-dp_rateconverter_output_model). 
* `at` As [**dp\_RateConverter\_output\_model()**](RateConverter__private_8h.md#function-dp_rateconverter_output_model). 
* `deriv` As [**dp\_RateConverter\_output\_model()**](RateConverter__private_8h.md#function-dp_rateconverter_output_model). 
* `phase` As [**dp\_RateConverter\_output\_model()**](RateConverter__private_8h.md#function-dp_rateconverter_output_model). 
* `n0` As [**dp\_RateConverter\_output\_model()**](RateConverter__private_8h.md#function-dp_rateconverter_output_model). 
* `n_sym` As [**dp\_RateConverter\_output\_model()**](RateConverter__private_8h.md#function-dp_rateconverter_output_model). 
* `resp` As [**dp\_RateConverter\_output\_model()**](RateConverter__private_8h.md#function-dp_rateconverter_output_model). 
* `cov` As [**dp\_RateConverter\_output\_model()**](RateConverter__private_8h.md#function-dp_rateconverter_output_model). 
* `arm` As [**dp\_RateConverter\_output\_model()**](RateConverter__private_8h.md#function-dp_rateconverter_output_model). 
* `es` As [**dp\_RateConverter\_output\_model()**](RateConverter__private_8h.md#function-dp_rateconverter_output_model). 



**Returns:**

DP\_OK; DP\_ERR\_INVALID for a bad argument, a reader that is closed, not current or opened without the noise table; DP\_ERR\_MEMORY when its scratch is refused, with nothing written. 





        

<hr>
## Public Static Functions Documentation




### function dp\_\_RateConverter\_pos\_to\_input 

_A_ [_**dp\_\_RateConverter\_execute\_ctrl\_push\_pos()**_](RateConverter__private_8h.md#function-dp__rateconverter_execute_ctrl_push_pos) _place on the converter's own input clock, where the output's CONTENT sits._
```C++
static inline double dp__RateConverter_pos_to_input (
    double pos,
    double decim,
    double gd
) 
```



`D pos + 1 - G`, relative to the input the call offered, with `D` the decimation ahead of the terminal stage ([**dp\_\_RateConverter\_pre\_decim()**](RateConverter__private_8h.md#function-dp__rateconverter_pre_decim)) and `G` the group delay ([**dp\_RateConverter\_get\_group\_delay()**](RateConverter__core_8h.md#function-dp_rateconverter_get_group_delay)). On an unsteered stream this is the converter's own contract: output `k` of a fresh stream carries the input at `k / rate - G`, which test\_RateConverter\_core.c holds output by output. Steered, it moves by what the steering has accumulated, which is the point.




**Parameters:**


* `pos` A place from [**dp\_\_RateConverter\_execute\_ctrl\_push\_pos()**](RateConverter__private_8h.md#function-dp__rateconverter_execute_ctrl_push_pos). 
* `decim` [**dp\_\_RateConverter\_pre\_decim()**](RateConverter__private_8h.md#function-dp__rateconverter_pre_decim), read once. 
* `gd` [**dp\_RateConverter\_get\_group\_delay()**](RateConverter__core_8h.md#function-dp_rateconverter_get_group_delay), read once. 



**Returns:**

The content's input-sample time, relative to the offered input. 





        

<hr>



### function dp\_\_RateConverter\_set\_consumed 

_Say what_ [_**dp\_RateConverter\_consumed()**_](RateConverter__core_8h.md#function-dp_rateconverter_consumed) _answers, for an owner whose call ended before the converter's._
```C++
static inline void dp__RateConverter_set_consumed (
    dp_RateConverter_state_t * s,
    size_t consumed
) 
```



A down-converter answers with its cascade's count. A call that had no memory for its mix has lost the block (0), and one whose sample the halfband holds has lost nothing (1), and the cascade saw neither.




**Parameters:**


* `s` Must be non-NULL. 
* `consumed` The answer. 




        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/RateConverter/RateConverter_private.h`

