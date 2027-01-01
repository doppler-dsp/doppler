

# Struct dp\_RateConverter\_state\_t



[**ClassList**](annotated.md) **>** [**dp\_RateConverter\_state\_t**](structdp__RateConverter__state__t.md)



_Cascade state_  _owns all sub-stage C objects._[More...](#detailed-description)

* `#include <RateConverter_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  [**dp\_agc\_state\_t**](structdp__agc__state__t.md) \* | [**agc**](#variable-agc)  <br> |
|  double | [**agc\_alpha**](#variable-agc_alpha)  <br> |
|  double | [**agc\_bn\_sym**](#variable-agc_bn_sym)  <br> |
|  double | [**agc\_ref\_db**](#variable-agc_ref_db)  <br> |
|  struct [**dp\_RateConverter\_state\_t**](structdp__RateConverter__state__t.md) | [**agc\_tlm\_req**](#variable-agc_tlm_req)  <br> |
|  int | [**arm\_scale**](#variable-arm_scale)  <br> |
|  double | [**bank\_delay**](#variable-bank_delay)  <br> |
|  double | [**bank\_e0**](#variable-bank_e0)  <br> |
|  double | [**bank\_sps**](#variable-bank_sps)  <br> |
|  double | [**beta**](#variable-beta)  <br> |
|  size\_t | [**buf\_cap**](#variable-buf_cap)  <br> |
|  float \_Complex \* | [**bufs**](#variable-bufs)  <br> |
|  uint32\_t | [**cic\_headroom\_bits**](#variable-cic_headroom_bits)  <br> |
|  uint32\_t | [**cic\_precision**](#variable-cic_precision)  <br> |
|  int | [**compensate**](#variable-compensate)  <br> |
|  size\_t | [**consumed**](#variable-consumed)  <br> |
|  double | [**ctrl\_rate\_max**](#variable-ctrl_rate_max)  <br> |
|  [**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* | [**ctx**](#variable-ctx)  <br> |
|  uint32\_t | [**decim**](#variable-decim)  <br> |
|  double \* | [**ml\_c**](#variable-ml_c)  <br> |
|  float \* | [**ml\_dh**](#variable-ml_dh)  <br> |
|  int | [**n\_stages**](#variable-n_stages)  <br> |
|  bool | [**narrow\_pulse**](#variable-narrow_pulse)  <br> |
|  size\_t | [**num\_phases**](#variable-num_phases)  <br> |
|  char | [**prefix**](#variable-prefix)  <br> |
|  int | [**pulse**](#variable-pulse)  <br> |
|  double | [**pulse\_sps**](#variable-pulse_sps)  <br> |
|  double | [**rate**](#variable-rate)  <br> |
|  uint64\_t | [**reader\_gen**](#variable-reader_gen)  <br> |
|  size\_t | [**span**](#variable-span)  <br> |
|  void \* | [**stage\_ptrs**](#variable-stage_ptrs)  <br> |
|  [**dp\_rc\_stage\_t**](RateConverter__core_8h.md#enum-dp_rc_stage_t) | [**stage\_types**](#variable-stage_types)  <br> |












































## Detailed Description


Do not initialise directly; use [**dp\_RateConverter\_create()**](RateConverter__core_8h.md#function-dp_rateconverter_create). 


    
## Public Attributes Documentation




### variable agc 

```C++
dp_agc_state_t* dp_RateConverter_state_t::agc;
```



NULL when off — one branch per sample 
 


        

<hr>



### variable agc\_alpha 

```C++
double dp_RateConverter_state_t::agc_alpha;
```



detector EMA coefficient 
 


        

<hr>



### variable agc\_bn\_sym 

```C++
double dp_RateConverter_state_t::agc_bn_sym;
```



requested bandwidth, cycles/SYMBOL 
 


        

<hr>



### variable agc\_ref\_db 

```C++
double dp_RateConverter_state_t::agc_ref_db;
```



derived: 10\*log10(bank\_e0 / bank\_sps) 
 


        

<hr>



### variable agc\_tlm\_req 

```C++
struct dp_RateConverter_state_t dp_RateConverter_state_t::agc_tlm_req;
```



The telemetry attachment as REQUESTED, not as currently applied. Held here rather than only on the AGC because the AGC is destroyed and rebuilt whenever the plan changes (rc\_agc\_build), and may not exist yet when the attach arrives; keeping the request lets every rebuild re-apply it. Never packed into a state blob — telemetry is observation. See [**dp\_RateConverter\_set\_telemetry()**](RateConverter__core_8h.md#function-dp_rateconverter_set_telemetry). 


        

<hr>



### variable arm\_scale 

```C++
int dp_RateConverter_state_t::arm_scale;
```



DP\_RC\_ARM\_SAMPLED, DP\_RC\_ARM\_SYMBOL or DP\_RC\_ARM\_UNIT\_NOISE, set at create; config, never in a blob 
 


        

<hr>



### variable bank\_delay 

```C++
double dp_RateConverter_state_t::bank_delay;
```



where the matched bank's content sits behind the newest sample in its delay line, in terminal-stage inputs: the mean, over the arms an unsteered stream at the terminal rate visits, of each arm's centroid plus its lag, from the taps as built (config; 0 with no pulse) 
 


        

<hr>



### variable bank\_e0 

```C++
double dp_RateConverter_state_t::bank_e0;
```



what an arm returns for one unit symbol before scaling: sum h(t)^2 on that grid for the RRC, the sum of the tap weights (bank\_sps) for the rectangle; the sampled bank's normalizer (an optimum bank is normalized per arm instead), and the AGC's reference 
 


        

<hr>



### variable bank\_sps 

```C++
double dp_RateConverter_state_t::bank_sps;
```



symbol period on the terminal's grid 
 


        

<hr>



### variable beta 

```C++
double dp_RateConverter_state_t::beta;
```



RRC roll-off 
 


        

<hr>



### variable buf\_cap 

```C++
size_t dp_RateConverter_state_t::buf_cap;
```



capacity of each bufs[] entry, samples; 0 until the first execute, then grown to the largest n\_in seen (never shrinks) 


        

<hr>



### variable bufs 

```C++
float _Complex* dp_RateConverter_state_t::bufs[2];
```



Ping-pong intermediate buffers, grown lazily on first execute. 


        

<hr>



### variable cic\_headroom\_bits 

```C++
uint32_t dp_RateConverter_state_t::cic_headroom_bits;
```



bits of the word above unit amplitude 


        

<hr>



### variable cic\_precision 

```C++
uint32_t dp_RateConverter_state_t::cic_precision;
```



DP\_CIC\_PRECISION\_16, \_32 or \_64 
 


        

<hr>



### variable compensate 

```C++
int dp_RateConverter_state_t::compensate;
```



CIC droop-comp flag 
 


        

<hr>



### variable consumed 

```C++
size_t dp_RateConverter_state_t::consumed;
```



the last block call's length when all of it was taken, else 0; [**dp\_RateConverter\_consumed()**](RateConverter__core_8h.md#function-dp_rateconverter_consumed). It describes a call, not the signal, so it is not in the blob 


        

<hr>



### variable ctrl\_rate\_max 

```C++
double dp_RateConverter_state_t::ctrl_rate_max;
```



Config: the most the terminal stage's steered rate, its rate plus the control, may reach on the control path: the mirror of the lower clamp (DP\_RESAMP\_CTRL\_RATE\_MIN). +INFINITY, the default, is no bound, so a converter nobody bounds runs as before. A timing loop's owner sets it once, after create, to its outputs per symbol `m`: one input then yields at most `m` outputs (`ceil(rate + ctrl)`), and two on-time strobes need `m + 1`, so `rate + ctrl <= m` keeps one strobe per input (doppler#3289). The bound is exact only where 2^32 / ctrl\_rate\_max is an integer (a power of two): the terminal stage steps by floor(2^32 / delta), so at another value a steer at the bound can yield one output more. dp\_ratesync\_rate\_bound() gives the value a loop owner sets. Never set by a setter, so it is not in the blob. 


        

<hr>



### variable ctx 

```C++
dp_tlm_t* dp_RateConverter_state_t::ctx;
```



NULL = detached 
 


        

<hr>



### variable decim 

```C++
uint32_t dp_RateConverter_state_t::decim;
```



as passed by the caller 
 


        

<hr>



### variable ml\_c 

```C++
double* dp_RateConverter_state_t::ml_c;
```



per arm, the factor from THIS bank's y to the unit-noise arm the detector reads. The rectangle's: sqrt(q'R^-1 q) on DP\_RC\_ARM\_SYMBOL, 1 on DP\_RC\_ARM\_UNIT\_NOISE. The root-raised cosine's, whose bank b is the sampled one: 1 / sqrt(b' R b) 
 


        

<hr>



### variable ml\_dh 

```C++
float* dp_RateConverter_state_t::ml_dh;
```



the derivative in the timing, in SYMBOLS, of each arm scaled to unit noise gain, positive tau a symbol arriving later than the arm assumes: num\_phases x taps 


        

<hr>



### variable n\_stages 

```C++
int dp_RateConverter_state_t::n_stages;
```



active stage count 
 


        

<hr>



### variable narrow\_pulse 

```C++
bool dp_RateConverter_state_t::narrow_pulse;
```



Set when a rectangular pulse was selected with fewer than four output samples per symbol, where its matched filter degenerates to a 2-3 tap sum. Read by the binding, which turns it into a UserWarning. 


        

<hr>



### variable num\_phases 

```C++
size_t dp_RateConverter_state_t::num_phases;
```



terminal-stage arms (power of two) 
 


        

<hr>



### variable prefix 

```C++
char dp_RateConverter_state_t::prefix[DP_TLM_NAME_MAX];
```



as passed by the caller 
 


        

<hr>



### variable pulse 

```C++
int dp_RateConverter_state_t::pulse;
```



dp\_rc\_pulse\_t; DP\_RC\_PULSE\_NONE when not matched 
 


        

<hr>



### variable pulse\_sps 

```C++
double dp_RateConverter_state_t::pulse_sps;
```



symbol period in OUTPUT samples 
 


        

<hr>



### variable rate 

```C++
double dp_RateConverter_state_t::rate;
```



current rate ratio 
 


        

<hr>



### variable reader\_gen 

```C++
uint64_t dp_RateConverter_state_t::reader_gen;
```



changes whenever anything a reader of the output model or the eyes holds may have ([**RateConverter\_private.h**](RateConverter__private_8h.md), [**dp\_rc\_reader\_t**](structdp__rc__reader__t.md)): a committed rebuild of the plan and a successful set\_state(). 1 at create, never 0; not state, never in a blob, and reset() keeps it 


        

<hr>



### variable span 

```C++
size_t dp_RateConverter_state_t::span;
```



one-sided RRC span, symbols 
 


        

<hr>



### variable stage\_ptrs 

```C++
void* dp_RateConverter_state_t::stage_ptrs[DP_RC_MAX_STAGES];
```



sub-object per slot 
 


        

<hr>



### variable stage\_types 

```C++
dp_rc_stage_t dp_RateConverter_state_t::stage_types[DP_RC_MAX_STAGES];
```



stage type per slot 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/RateConverter/RateConverter_core.h`

