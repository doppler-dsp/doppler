

# File ppe\_core.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**ppe**](dir_2835f10376dc04900139beed5b4d2457.md) **>** [**ppe\_core.h**](ppe__core_8h.md)

[Go to the source code of this file](ppe__core_8h_source.md)

_Feedforward polynomial-phase estimator (frequency + chirp rate)._ [More...](#detailed-description)

* `#include "doppler/clib_common.h"`
* `#include "doppler/jm_perf.h"`
* `#include "doppler/fft/fft_core.h"`
* `#include "doppler/spectral/spectral_core.h"`
* `#include "doppler/dp_complex.h"`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_ppe\_state\_t**](structdp__ppe__state__t.md) <br>_PolynomialPhaseEstimator state (FFT plan + rate grid + scratch)._  |
| struct | [**ppe\_result\_t**](structppe__result__t.md) <br>_Polynomial-phase estimate (one search)._  |






















## Public Functions

| Type | Name |
| ---: | :--- |
|  [**dp\_ppe\_state\_t**](structdp__ppe__state__t.md) \* | [**dp\_ppe\_create**](#function-dp_ppe_create) (size\_t max\_len, double max\_rate) <br>_Create a polynomial-phase estimator._  |
|  void | [**dp\_ppe\_destroy**](#function-dp_ppe_destroy) ([**dp\_ppe\_state\_t**](structdp__ppe__state__t.md) \* state) <br>_Destroy an estimator._  |
|  [**ppe\_result\_t**](structppe__result__t.md) | [**dp\_ppe\_estimate**](#function-dp_ppe_estimate) ([**dp\_ppe\_state\_t**](structdp__ppe__state__t.md) \* state, const float \_Complex \* x, size\_t n\_in) <br>_Estimate the normalized frequency and chirp rate of a complex segment via the coherent (chirp-rate x frequency) surface._  |
|  int | [**dp\_ppe\_grid**](#function-dp_ppe_grid) (size\_t max\_len, double max\_rate, size\_t \* nfft, size\_t \* n\_rate) <br>_The grid an estimator of this size searches, without building it._  |
|  void | [**dp\_ppe\_reset**](#function-dp_ppe_reset) ([**dp\_ppe\_state\_t**](structdp__ppe__state__t.md) \* state) <br>_Do nothing — the estimator keeps no running state between calls._  |




























## Detailed Description


Estimates the normalized frequency `f` (cycles/sample) and chirp rate `r` (cycles/sample^2) of a complex sequence by a **coherent 2-D matched-filter search**. For each chirp-rate hypothesis `r_i` in `[-max_rate, +max_rate]` the sequence is dechirped (multiplied by `exp`(-j\*pi\*r\_i\*m^2)) and FFT-ed; the resulting (chirp-rate x frequency) surface peaks at the true (r, f), refined sub-bin in both axes by parabolic interpolation. Being fully coherent it is the matched-filter-optimal estimator (holds at low SNR), and it collapses to a single FFT — pure Doppler — when `max_rate` = 0. One knob therefore spans near-static Doppler through severe LEO chirp.


The caller strips modulation first: data-aided (multiply by conj of the known symbols) keeps full SNR; non-data-aided raises an M-PSK stream to the M-th power (BPSK: square) — which doubles `f` and `r`, so the caller halves them.


Stateless by-value analyzer (the measure-suite pattern). Composes fft\_core + the spectral\_core window / find\_peaks free functions.



```C++
float _Complex y[512];
for (size_t m = 0; m < 512; m++)
  y[m] = cexpf (2.0f * 3.14159265f * 0.1f * (float)m * I);
dp_ppe_state_t *p = dp_ppe_create (512, 0.0); // Doppler only (single FFT)
ppe_result_t    e = dp_ppe_estimate (p, y, 512);
dp_ppe_destroy (p);
if (fabs (e.freq_norm - 0.1) > 1e-4) // cycles a sample
  return 1;
```
 


    
## Public Functions Documentation




### function dp\_ppe\_create 

_Create a polynomial-phase estimator._ 
```C++
dp_ppe_state_t * dp_ppe_create (
    size_t max_len,
    double max_rate
) 
```





**Parameters:**


* `max_len` Maximum input sequence length (&gt;= 4). 
* `max_rate` Chirp-rate search half-span (cycles/sample^2); 0 searches frequency only (a single FFT — near-static Doppler). 



**Returns:**

Heap state, or NULL on bad args / allocation failure. 





        

<hr>



### function dp\_ppe\_destroy 

_Destroy an estimator._ 
```C++
void dp_ppe_destroy (
    dp_ppe_state_t * state
) 
```





**Parameters:**


* `state` May be NULL. 




        

<hr>



### function dp\_ppe\_estimate 

_Estimate the normalized frequency and chirp rate of a complex segment via the coherent (chirp-rate x frequency) surface._ 
```C++
ppe_result_t dp_ppe_estimate (
    dp_ppe_state_t * state,
    const float _Complex * x,
    size_t n_in
) 
```



Runs the full 2-D matched-filter search in one shot: for each chirp-rate hypothesis the segment is dechirped and FFT-ed, and the peak of the resulting surface — refined sub-bin by parabolic interpolation on both axes — gives the estimate. With `max_rate` = 0 the rate axis collapses to a single FFT (pure Doppler) and the returned rate is forced to exactly 0.


Feed a segment whose modulation has already been stripped (data-aided by the known symbols, or non-data-aided by the M-th-power trick — remembering that raising to the M-th power scales both returned values by M). The result carries `freq_norm` (cycles/sample), `rate_norm` (cycles/sample^2), and `snr_db` (a rough peak-to-mean confidence).




**Parameters:**


* `state` Estimator handle; must be non-NULL. 
* `x` Complex segment (modulation already stripped by the caller). 
* `n_in` Segment length, in `[4, max_len]`. 



**Returns:**

The estimate; all fields are zeroed if `n_in` is out of range. 
```C++
>>> import numpy as np
>>> from doppler.estimation import PolynomialPhaseEstimator
>>> m = np.arange(512)
>>> f, r = 0.05, 1e-5               # true Doppler + chirp rate
>>> x = np.exp(2j*np.pi*(f*m + 0.5*r*m*m)).astype(np.complex64)
>>> p = PolynomialPhaseEstimator(max_len=512, max_rate=5e-5)
>>> e = p.estimate(x)                        # one-shot coherent search
>>> round(e.freq_norm, 4), round(e.rate_norm, 7)
(0.0501, 1e-05)
```
 





        

<hr>



### function dp\_ppe\_grid 

_The grid an estimator of this size searches, without building it._ 
```C++
int dp_ppe_grid (
    size_t max_len,
    double max_rate,
    size_t * nfft,
    size_t * n_rate
) 
```



[**dp\_ppe\_create()**](ppe__core_8h.md#function-dp_ppe_create) sizes itself with this, so the two cannot differ. One [**dp\_ppe\_estimate()**](ppe__core_8h.md#function-dp_ppe_estimate) call runs `n_rate` transforms of `nfft` points, so `n_rate * nfft` is its cost, and a designer can weigh it before any memory is asked for.




**Parameters:**


* `max_len` Maximum input sequence length (&gt;= 4). 
* `max_rate` Chirp-rate search half-span (cycles/sample^2), &gt;= 0. 
* `nfft` Receives the transform length, 4 \* next\_pow\_two(max\_len). 
* `n_rate` Receives the chirp-rate hypotheses: 1 at max\_rate 0, else an odd count from 3 to 8193. 



**Returns:**

DP\_OK; DP\_ERR\_INVALID, with neither output written, for an argument [**dp\_ppe\_create()**](ppe__core_8h.md#function-dp_ppe_create) refuses. 
```C++
size_t nfft, n_rate;
if (dp_ppe_grid (512, 5e-5, &nfft, &n_rate) != DP_OK)
  return 1;
// nfft is 2048 and n_rate 53: 108,544 points an estimate
```
 





        

<hr>



### function dp\_ppe\_reset 

_Do nothing — the estimator keeps no running state between calls._ 
```C++
void dp_ppe_reset (
    dp_ppe_state_t * state
) 
```



A feedforward analyzer computes each estimate purely from the segment it is handed, so there is nothing to clear. The method exists only to satisfy the common object protocol; calling it is always safe and has no effect.




**Parameters:**


* `state` Estimator handle (unused). 
```C++
>>> from doppler.estimation import PolynomialPhaseEstimator
>>> p = PolynomialPhaseEstimator(max_len=512, max_rate=0.0)
>>> p.reset()   # no-op: an estimate depends only on the next
>>> #           segment
```
 




        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/ppe/ppe_core.h`

