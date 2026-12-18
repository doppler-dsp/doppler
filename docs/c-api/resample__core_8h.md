

# File resample\_core.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**resample**](dir_4efb1181c8663bd7a6953f73a4eb8dc9.md) **>** [**resample\_core.h**](resample__core_8h.md)

[Go to the source code of this file](resample__core_8h_source.md)

_Resample module — public C API._ 

* `#include "doppler/clib_common.h"`
* `#include <math.h>`
* `#include <stddef.h>`





































## Public Functions

| Type | Name |
| ---: | :--- |
|  void | [**dp\_ciccompmf**](#function-dp_ciccompmf) (double \* out, uint32\_t N, uint32\_t R, uint32\_t M) <br>_Design a CIC passband-droop compensator FIR filter. Implements the closed-form Bernoulli-series maximally-flat-error method from Molnar & Vucic (IEEE TCAS-II 58(12):926-930, 2011, DOI 10.1109/TCSII.2011.2172522). The compensator runs at the_ _decimated_ _(output) rate and should be applied after the CIC stage. DC gain is exactly 1.0. Odd M gives symmetric linear-phase taps; even M gives half-sample-shifted linear-phase taps._ |
|  double | [**dp\_kaiser\_beta**](#function-dp_kaiser_beta) (double atten) <br>_Compute the Kaiser window beta parameter from stopband attenuation. Uses the standard Kaiser-Hamming formulae: atten &gt; 50 dB: beta = 0.1102 \* (atten - 8.7) 21 &lt;= atten &lt;= 50 dB: beta = 0.5842\*(atten-21)^0.4 + 0.07886\*(atten-21) atten &lt; 21 dB: beta = 0.0 (rectangular window)_  |
|  int | [**dp\_kaiser\_num\_taps**](#function-dp_kaiser_num_taps) (int num\_phases, double atten, double pb, double sb) <br>_Estimate the taps-per-phase count for a polyphase Kaiser FIR bank. Applies the Kaiser length formula to the per-phase normalised prototype (pb/num\_phases, sb/num\_phases), rounds up to the next odd symmetrical length, then divides by num\_phases to give taps per branch. The result is the minimum num\_taps argument to pass to_ [_**dp\_Resampler\_create\_custom()**_](Resampler__core_8h.md#function-dp_resampler_create_custom) _._ |


## Public Static Functions

| Type | Name |
| ---: | :--- |
|  double | [**dp\_kaiser\_beta\_eval**](#function-dp_kaiser_beta_eval) (double atten) <br>_The Kaiser beta formula itself: the one implementation behind_ [_**dp\_kaiser\_beta()**_](resample__core_8h.md#function-dp_kaiser_beta) _and resamp's built-in bank._ |
|  size\_t | [**dp\_kaiser\_num\_taps\_eval**](#function-dp_kaiser_num_taps_eval) (size\_t num\_phases, double atten, double pb, double sb) <br>_The Kaiser taps-per-phase formula itself: the one implementation behind_ [_**dp\_kaiser\_num\_taps()**_](resample__core_8h.md#function-dp_kaiser_num_taps) _and resamp's built-in bank._ |


























## Public Functions Documentation




### function dp\_ciccompmf 

_Design a CIC passband-droop compensator FIR filter. Implements the closed-form Bernoulli-series maximally-flat-error method from Molnar & Vucic (IEEE TCAS-II 58(12):926-930, 2011, DOI 10.1109/TCSII.2011.2172522). The compensator runs at the_ _decimated_ _(output) rate and should be applied after the CIC stage. DC gain is exactly 1.0. Odd M gives symmetric linear-phase taps; even M gives half-sample-shifted linear-phase taps._
```C++
void dp_ciccompmf (
    double * out,
    uint32_t N,
    uint32_t R,
    uint32_t M
) 
```



The design is maximally flat at DC and is meant for a band. With the planner's order-4 CIC and 7 taps (DP\_RC\_CIC\_ORDER and DP\_RC\_COMP\_NTAPS in RateConverter\_core.c), \|CIC \* compensator\| is at most 0.20 dB over 0 .. 0.25 fs\_out for every ratio the planner produces (R = 8 .. 2048), where the uncompensated droop is 3.59 to 3.65 dB. Beyond the band the residual grows: at 0.40 fs\_out it is 2.76 to 2.81 dB (uncompensated 9.54 to 9.68 dB), and at 0.50 fs\_out 7.84 to 7.97 dB (uncompensated 15.47 to 15.69 dB). test\_resample\_core.c pins these numbers.




**Parameters:**


* `out` Output buffer; must hold at least M doubles. ALWAYS M  an out-of-range M is written as M zeros, not left alone, so a caller cannot pre-fill a fallback design here and expect it to survive. Size by M, never by the table bound. 
* `N` CIC filter order (number of integrator/comb stages, &gt;= 1). 
* `R` CIC decimation factor (&gt;= 2). 
* `M` Number of compensator taps: odd M in `[1, 19]`, even M in `[1, 18]`. The Bernoulli table is nine entries, so the two parities do not reach the same length; anything outside its own range yields the all-zero filter above.


```C++
>>> from doppler.resample import ciccompmf
>>> import numpy as np
>>> h = ciccompmf(4, 16, 5)
>>> h.shape, h.dtype
((5,), dtype('float64'))
>>> [round(float(v), 4) for v in h]
[0.029, -0.282, 1.5061, -0.282, 0.029]
```
 


        

<hr>



### function dp\_kaiser\_beta 

_Compute the Kaiser window beta parameter from stopband attenuation. Uses the standard Kaiser-Hamming formulae: atten &gt; 50 dB: beta = 0.1102 \* (atten - 8.7) 21 &lt;= atten &lt;= 50 dB: beta = 0.5842\*(atten-21)^0.4 + 0.07886\*(atten-21) atten &lt; 21 dB: beta = 0.0 (rectangular window)_ 
```C++
double dp_kaiser_beta (
    double atten
) 
```





**Parameters:**


* `atten` Desired stopband attenuation in dB (positive value). 



**Returns:**

Kaiser beta parameter (&gt;= 0.0).



```C++
>>> from doppler.resample import kaiser_beta
>>> round(kaiser_beta(60.0), 4)
5.6533
>>> kaiser_beta(20.0)
0.0
```
 


        

<hr>



### function dp\_kaiser\_num\_taps 

_Estimate the taps-per-phase count for a polyphase Kaiser FIR bank. Applies the Kaiser length formula to the per-phase normalised prototype (pb/num\_phases, sb/num\_phases), rounds up to the next odd symmetrical length, then divides by num\_phases to give taps per branch. The result is the minimum num\_taps argument to pass to_ [_**dp\_Resampler\_create\_custom()**_](Resampler__core_8h.md#function-dp_resampler_create_custom) _._
```C++
int dp_kaiser_num_taps (
    int num_phases,
    double atten,
    double pb,
    double sb
) 
```





**Parameters:**


* `num_phases` Number of polyphase branches (power of two). A value below 1 is not a bank; the function returns 0. 
* `atten` Desired stopband attenuation in dB. Below 8 dB the Kaiser length formula falls under one tap, and the prototype is floored at one. 
* `pb` Passband edge in cycles per sample at the branch (input) rate, so Nyquist is 0.5 (0 &lt; pb &lt; sb &lt; 1). 
* `sb` Stopband edge, same units as `pb`. 



**Returns:**

Taps per polyphase branch (&gt;= 1).



```C++
>>> from doppler.resample import kaiser_num_taps
>>> kaiser_num_taps(4096, 60.0, 0.4, 0.6)
19
```
 


        

<hr>
## Public Static Functions Documentation




### function dp\_kaiser\_beta\_eval 

_The Kaiser beta formula itself: the one implementation behind_ [_**dp\_kaiser\_beta()**_](resample__core_8h.md#function-dp_kaiser_beta) _and resamp's built-in bank._
```C++
static inline double dp_kaiser_beta_eval (
    double atten
) 
```



Header-inline so that resamp\_core, which sits below this module in the link graph, computes beta with this code and not a private copy of it, without a link edge to resample\_core (doppler#2652). [**dp\_kaiser\_beta()**](resample__core_8h.md#function-dp_kaiser_beta) is a call to it; prefer that public function everywhere else.




**Parameters:**


* `atten` Desired stopband attenuation in dB. 



**Returns:**

Kaiser beta: 0.1102 \* (atten - 8.7) above 50 dB, 0.5842 \* (atten - 21)^0.4 + 0.07886 \* (atten - 21) from 21 to 50 dB, and 0.0 below 21 dB. 





        

<hr>



### function dp\_kaiser\_num\_taps\_eval 

_The Kaiser taps-per-phase formula itself: the one implementation behind_ [_**dp\_kaiser\_num\_taps()**_](resample__core_8h.md#function-dp_kaiser_num_taps) _and resamp's built-in bank._
```C++
static inline size_t dp_kaiser_num_taps_eval (
    size_t num_phases,
    double atten,
    double pb,
    double sb
) 
```



Header-inline for the same reason as dp\_kaiser\_beta\_eval() (doppler#2652). `num_phases` must be at least 1, which [**dp\_kaiser\_num\_taps()**](resample__core_8h.md#function-dp_kaiser_num_taps) checks before calling it. Every other argument is total: the prototype length floors at one tap where the formula falls below it (an `atten` under 8 dB, or a NaN) and caps at 2^52, so the conversion to size\_t is always defined.




**Parameters:**


* `num_phases` Number of polyphase branches, &gt;= 1. 
* `atten` Desired stopband attenuation in dB; below 8 dB the prototype is one tap. 
* `pb` Passband edge, as for [**dp\_kaiser\_num\_taps()**](resample__core_8h.md#function-dp_kaiser_num_taps). 
* `sb` Stopband edge, same units as `pb`. 



**Returns:**

Taps per polyphase branch: the Kaiser length of the per-phase prototype, made odd, over `num_phases`, plus one. 





        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/resample/resample_core.h`

