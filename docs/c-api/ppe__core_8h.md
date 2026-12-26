

# File ppe\_core.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**ppe**](dir_2835f10376dc04900139beed5b4d2457.md) **>** [**ppe\_core.h**](ppe__core_8h.md)

[Go to the source code of this file](ppe__core_8h_source.md)

_Feedforward polynomial-phase estimator (frequency + chirp rate)._ [More...](#detailed-description)

* `#include "doppler/clib_common.h"`
* `#include "doppler/dp_parallel.h"`
* `#include "doppler/jm_perf.h"`
* `#include "doppler/fft/fft_core.h"`
* `#include "doppler/spectral/spectral_core.h"`
* `#include "doppler/dp_complex.h"`
* `#include "doppler/detection/detection_core.h"`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_ppe\_performance\_t**](structdp__ppe__performance__t.md) <br>_What one estimate can be expected to do, before it is made._  |
| struct | [**dp\_ppe\_result\_t**](structdp__ppe__result__t.md) <br>_Polynomial-phase estimate (one search)._  |
| struct | [**dp\_ppe\_share\_t**](structdp__ppe__share__t.md) <br> |
| struct | [**dp\_ppe\_state\_t**](structdp__ppe__state__t.md) <br>_PolynomialPhaseEstimator state (FFT plan + rate grid + scratch)._  |






















## Public Functions

| Type | Name |
| ---: | :--- |
|  double | [**dp\_ppe\_cost**](#function-dp_ppe_cost) (size\_t max\_len, double max\_rate) <br>_The most one estimate costs, in transform points, without building the estimator._  |
|  [**dp\_ppe\_state\_t**](structdp__ppe__state__t.md) \* | [**dp\_ppe\_create**](#function-dp_ppe_create) (size\_t max\_len, double max\_rate) <br>_Create a polynomial-phase estimator._  |
|  void | [**dp\_ppe\_destroy**](#function-dp_ppe_destroy) ([**dp\_ppe\_state\_t**](structdp__ppe__state__t.md) \* state) <br>_Destroy an estimator._  |
|  [**dp\_ppe\_result\_t**](structdp__ppe__result__t.md) | [**dp\_ppe\_estimate**](#function-dp_ppe_estimate) ([**dp\_ppe\_state\_t**](structdp__ppe__state__t.md) \* state, const float \_Complex \* x, size\_t n\_in) <br>_Estimate the normalized frequency and chirp rate of a complex segment via the coherent (chirp-rate x frequency) surface._  |
|  int | [**dp\_ppe\_get\_threads**](#function-dp_ppe_get_threads) (const [**dp\_ppe\_state\_t**](structdp__ppe__state__t.md) \* state) <br>_Threads the search over the chirp rates is split across, the caller included: what_ [_**dp\_ppe\_set\_threads()**_](ppe__core_8h.md#function-dp_ppe_set_threads) _asked for, at most one for every eight rates._ |
|  int | [**dp\_ppe\_grid**](#function-dp_ppe_grid) (size\_t max\_len, double max\_rate, size\_t \* nfft, size\_t \* n\_rate) <br>_The grid an estimator of this size searches, without building it._  |
|  int | [**dp\_ppe\_meets**](#function-dp_ppe_meets) (size\_t n, double snr, double rate, double max\_rate, double pfa, size\_t n\_short, double p\_right) <br>_Is an estimate over_ `n` _samples right, and past its threshold, with probability_`p_right` _or more?_ |
|  double | [**dp\_ppe\_noise\_cells**](#function-dp_ppe_noise_cells) (size\_t n, double max\_rate, double t) <br>_How many independent noise cells the search is worth, at a level._  |
|  double | [**dp\_ppe\_noise\_design**](#function-dp_ppe_noise_design) (size\_t n, double max\_rate, double pfa, double \* t) <br>_The_ `snr_db` _that noise alone passes with probability_`pfa` _, without building an estimator._ |
|  double | [**dp\_ppe\_noise\_threshold\_db**](#function-dp_ppe_noise_threshold_db) (const [**dp\_ppe\_state\_t**](structdp__ppe__state__t.md) \* state, size\_t n, double pfa) <br>_The_ `snr_db` _that noise alone passes with probability_`pfa` _._ |
|  [**dp\_ppe\_performance\_t**](structdp__ppe__performance__t.md) | [**dp\_ppe\_performance**](#function-dp_ppe_performance) (const [**dp\_ppe\_state\_t**](structdp__ppe__state__t.md) \* state, size\_t n, double snr\_db, double rate\_norm, double pfa) <br>_How often an estimate over_ `n` _samples is right, and how close: the question to ask when choosing a length._ |
|  [**dp\_ppe\_performance\_t**](structdp__ppe__performance__t.md) | [**dp\_ppe\_performance\_design**](#function-dp_ppe_performance_design) (size\_t n, double snr, double rate, double max\_rate, double pfa, size\_t n\_short) <br>_How often an estimate over_ `n` _samples is right, and how close, without building an estimator._ |
|  void | [**dp\_ppe\_reset**](#function-dp_ppe_reset) ([**dp\_ppe\_state\_t**](structdp__ppe__state__t.md) \* state) <br>_Do nothing — the estimator keeps no running state between calls._  |
|  int | [**dp\_ppe\_set\_threads**](#function-dp_ppe_set_threads) ([**dp\_ppe\_state\_t**](structdp__ppe__state__t.md) \* state, int n) <br>_Set how many threads share the search over the chirp rates._  |
|  size\_t | [**dp\_ppe\_spectrum**](#function-dp_ppe_spectrum) ([**dp\_ppe\_state\_t**](structdp__ppe__state__t.md) \* state, const float \_Complex \* x, size\_t x\_len, double rate\_norm, float \* out, size\_t max\_out) <br>_The spectrum an estimate reads its peak from, to look at or draw._  |
|  size\_t | [**dp\_ppe\_spectrum\_max\_out**](#function-dp_ppe_spectrum_max_out) ([**dp\_ppe\_state\_t**](structdp__ppe__state__t.md) \* state) <br>_Points_ [_**dp\_ppe\_spectrum()**_](ppe__core_8h.md#function-dp_ppe_spectrum) _writes:_`nfft` _._ |




























## Detailed Description


Estimates the normalized frequency `f` (cycles/sample) and chirp rate `r` (cycles/sample^2) of a complex sequence by a **coherent 2-D matched-filter search**. For each chirp-rate hypothesis `r_i` in `[-max_rate, +max_rate]` the sequence is dechirped (multiplied by `exp`(-j\*pi\*r\_i\*m^2)) and FFT-ed; the resulting (chirp-rate x frequency) surface peaks at the true (r, f), refined sub-bin in both axes by parabolic interpolation. Being fully coherent it is the matched-filter-optimal estimator (holds at low SNR), and it collapses to a single FFT — pure Doppler — when `max_rate` = 0. One knob therefore spans near-static Doppler through severe LEO chirp.


The caller strips modulation first: data-aided (multiply by conj of the known symbols) keeps full SNR; non-data-aided raises an M-PSK stream to the M-th power (BPSK: square) — which doubles `f` and `r`, so the caller halves them.


Stateless by-value analyzer (the measure-suite pattern). Composes fft\_core + the spectral\_core window / find\_peaks free functions.



```C++
float _Complex y[512];
for (size_t m = 0; m < 512; m++)
  y[m] = cexpf (2.0f * 3.14159265f * 0.1f * (float)m * I);
dp_ppe_state_t *p = dp_ppe_create (512, 0.0); // Doppler only (single FFT)
dp_ppe_result_t    e = dp_ppe_estimate (p, y, 512);
dp_ppe_destroy (p);
if (fabs (e.freq_norm - 0.1) > 1e-4) // cycles a sample
  return 1;
```
 


    
## Public Functions Documentation




### function dp\_ppe\_cost 

_The most one estimate costs, in transform points, without building the estimator._ 
```C++
double dp_ppe_cost (
    size_t max_len,
    double max_rate
) 
```



The points of every transform [**dp\_ppe\_estimate()**](ppe__core_8h.md#function-dp_ppe_estimate) makes, summed, so that a designer can weigh a search before any memory is asked for. With eight rates or fewer that is `n_rate * nfft`. A longer search transforms every rate at a little over `2 * max_len` points and the likely ones again at `nfft`. How many that is depends on the signal, and noise alone needs the most: here it is taken as a quarter of the rates or 100, whichever is more, and never more than there are. The quarter is measured and not a bound: `validate_ppe_screen` fails when a draw needs more.


It never falls as either argument grows.




**Parameters:**


* `max_len` Maximum input sequence length (&gt;= 4). 
* `max_rate` Chirp-rate search half-span (cycles/sample^2), &gt;= 0. 



**Returns:**

The points; NaN for an argument [**dp\_ppe\_create()**](ppe__core_8h.md#function-dp_ppe_create) refuses. 
```C++
if (dp_ppe_cost (512, 0.0) != 2048.0)     // one transform
  return 1;
// 53 rates at 1,024 points, and at most all of them again at 2,048
if (dp_ppe_cost (512, 5e-5) != 53.0 * (1024.0 + 2048.0))
  return 1;
```
 





        

<hr>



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
dp_ppe_result_t dp_ppe_estimate (
    dp_ppe_state_t * state,
    const float _Complex * x,
    size_t n_in
) 
```



Runs the full 2-D matched-filter search in one shot: for each chirp-rate hypothesis the segment is dechirped and FFT-ed, and the peak of the resulting surface — refined sub-bin by parabolic interpolation on both axes — gives the estimate. With `max_rate` = 0 the rate axis collapses to a single FFT (pure Doppler) and the returned rate is forced to exactly 0.


A search of more than eight rates is made in two passes. Every rate is first transformed at a little over twice the segment's length. They are transformed again at `nfft` from the highest first peak down, until one is more than 0.25 dB under the highest second peak so far, and so are the neighbours of the best. The estimate is read from the second pass alone. It can differ from that of a search of every rate at `nfft` only where the best rate read more than 0.25 dB low in the first pass. The 0.25 dB is measured: a bound would be 3 dB, and on noise would transform nearly every rate again. `validate_ppe_screen` makes both searches. On noise, with and without a tone over the whole segment, none of 6,000 estimates differed at the sizes AsyncDsssReceiver's hand-over searches, and one of 1,500,000 at 512 samples. With a tone there for only a half to a twelfth of the segment it was none of 2,000 and three of 500,000. One that does differ has a peak lower than the best by less than what the best read low by, less 0.25 dB. The first pass can be split across threads: [**dp\_ppe\_set\_threads()**](ppe__core_8h.md#function-dp_ppe_set_threads). On a segment much shorter than `max_len` the rates are nearly level and most are transformed twice, so it gains nothing: build the estimator for the length it is given.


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



### function dp\_ppe\_get\_threads 

_Threads the search over the chirp rates is split across, the caller included: what_ [_**dp\_ppe\_set\_threads()**_](ppe__core_8h.md#function-dp_ppe_set_threads) _asked for, at most one for every eight rates._
```C++
int dp_ppe_get_threads (
    const dp_ppe_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

The count, &gt;= 1. 





        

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



[**dp\_ppe\_create()**](ppe__core_8h.md#function-dp_ppe_create) sizes itself with this, so the two cannot differ. What an estimate over the grid costs is [**dp\_ppe\_cost()**](ppe__core_8h.md#function-dp_ppe_cost).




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



### function dp\_ppe\_meets 

_Is an estimate over_ `n` _samples right, and past its threshold, with probability_`p_right` _or more?_
```C++
int dp_ppe_meets (
    size_t n,
    double snr,
    double rate,
    double max_rate,
    double pfa,
    size_t n_short,
    double p_right
) 
```



The same answer as `p_wrong + p_miss <= 1 - p_right` from [**dp\_ppe\_performance\_design()**](ppe__core_8h.md#function-dp_ppe_performance_design), for a search over lengths: past 4,096 samples it builds the full window only when the answer is close.




**Parameters:**


* `n` As [**dp\_ppe\_performance\_design()**](ppe__core_8h.md#function-dp_ppe_performance_design) takes it, and so are the next five. 
* `snr` One sample's SNR, a ratio. 
* `rate` The tone's own chirp rate, cycles/sample^2. 
* `max_rate` The estimator's chirp-rate half-span. 
* `pfa` The false-alarm probability of the threshold. 
* `n_short` Samples that may be missing. 
* `p_right` The probability asked for, in (0, 1). 



**Returns:**

1 if it is; 0 if not, or for an argument out of range. 
```C++
// the shortest power of two that is right 99 times in 100 at -15 dB
size_t n = 4;
while (!dp_ppe_meets (n, 0.0316, 0.0, 0.0, 1e-3, 0, 0.99))
  n *= 2;
if (n != 2048)
  return 1;
```
 





        

<hr>



### function dp\_ppe\_noise\_cells 

_How many independent noise cells the search is worth, at a level._ 
```C++
double dp_ppe_noise_cells (
    size_t n,
    double max_rate,
    double t
) 
```



The estimator takes the maximum of a smooth surface: its Kaiser window correlates neighbouring frequencies, and the zero padding and the parabola read between the bins. So the maximum of noise is higher than that of `n` separate bins. The chance it passes `t` times a bin's mean is `1 - exp(-cells exp(-t))`, with  the surface's expected upcrossings of `t` over `exp(-t)` (Rice's rate along frequency, and its two-dimensional form over the chirp rates). `s` and `q` are the standard deviations of the sample index and of half its square, weighted by the squared window; `s` is 0.133 n. Nothing is fitted. At the level of a `pfa` of 1e-3 it is 1.7 to 2 times `n` with no rate search.




**Parameters:**


* `n` Samples in the segment, &gt;= 4. 
* `max_rate` The estimator's chirp-rate half-span, &gt;= 0. 
* `t` The level, in means of a noise bin's power, &gt;= 1. 



**Returns:**

The count; NaN for an argument out of range. 
```C++
const double c = dp_ppe_noise_cells (3268, 0.0, 15.62);
if (fabs (c / 3268.0 - 1.86) > 0.01) // not one cell a sample
  return 1;
```
 





        

<hr>



### function dp\_ppe\_noise\_design 

_The_ `snr_db` _that noise alone passes with probability_`pfa` _, without building an estimator._
```C++
double dp_ppe_noise_design (
    size_t n,
    double max_rate,
    double pfa,
    double * t
) 
```



[**dp\_ppe\_noise\_threshold\_db()**](ppe__core_8h.md#function-dp_ppe_noise_threshold_db) for a designer: what it promises, and where it was measured, is written there.




**Parameters:**


* `n` Samples in the segment, &gt;= 4. 
* `max_rate` The estimator's chirp-rate half-span, &gt;= 0. 
* `pfa` The probability, in (0, 1), and low enough for the count to hold: a threshold under 1.5 bin means is refused, as 0.5 is at 4 samples and 0.9 at 16. 
* `t` Receives the same threshold in means of a noise bin's power, for a detection probability; may be NULL. 



**Returns:**

The threshold in dB; NaN, with `t` not written, for an argument out of range. 
```C++
double t;
const double db = dp_ppe_noise_design (3268, 0.0, 1e-3, &t);
if (fabs (db - 14.44) > 0.01 || fabs (t - 15.62) > 0.01)
  return 1;
```
 





        

<hr>



### function dp\_ppe\_noise\_threshold\_db 

_The_ `snr_db` _that noise alone passes with probability_`pfa` _._
```C++
double dp_ppe_noise_threshold_db (
    const dp_ppe_state_t * state,
    size_t n,
    double pfa
) 
```



Compare an estimate's `snr_db` with this to ask whether there was a tone at all: on noise it is passed with probability about `pfa`. It grows with the length and with the chirp-rate span, because both give noise more places to peak, so ask for it at the length you estimate over.


How close it is was measured at a `pfa` of 1e-3 with no rate search (docs/design/ppe.md, section 6). On Gaussian noise, at 3,352 and 4,692 samples, the rate is within 10% of `pfa`. On squared Gaussian noise, what a BPSK caller's squaring leaves, it is under `pfa` there. A short segment passes more often than `pfa` on Gaussian noise, at 512 samples already: `snr_db` is taken against the mean of the segment's own spectrum, and a short one's mean varies. With a rate search the threshold counts the rates too, and its accuracy is not certified.




**Parameters:**


* `state` Estimator handle; must be non-NULL. 
* `n` Samples in the segment, in `[4, max_len]`. 
* `pfa` The probability, in (0, 1), and as low as [**dp\_ppe\_noise\_design()**](ppe__core_8h.md#function-dp_ppe_noise_design) asks. 



**Returns:**

The threshold in dB, or NaN for an argument out of range. 
```C++
>>> import numpy as np
>>> from doppler.estimation import PolynomialPhaseEstimator
>>> p = PolynomialPhaseEstimator(max_len=4096, max_rate=0.0)
>>> thr = p.noise_threshold_db(4096, 1e-3)
>>> round(thr, 2)
14.51
>>> rng = np.random.default_rng(1)
>>> w = rng.standard_normal((4096, 2)) @ np.array([1, 1j])
>>> bool(p.estimate(w.astype(np.complex64)).snr_db > thr)   # noise
False
>>> tone = np.exp(2j * np.pi * 0.1 * np.arange(4096))
>>> x = (w + 0.2 * tone).astype(np.complex64)               # -17 dB
>>> bool(p.estimate(x).snr_db > thr)
True
```
 





        

<hr>



### function dp\_ppe\_performance 

_How often an estimate over_ `n` _samples is right, and how close: the question to ask when choosing a length._
```C++
dp_ppe_performance_t dp_ppe_performance (
    const dp_ppe_state_t * state,
    size_t n,
    double snr_db,
    double rate_norm,
    double pfa
) 
```



For a tone in Gaussian noise. An estimate fails in two ways. Noise can read higher at some other frequency, and then the frequency returned is wrong (`p_wrong`). Or the right peak can sit under the threshold that keeps noise out, and a caller who checks it refuses a good estimate (`p_miss`). Both are bounds: a checked estimate is lost with a probability of at most their sum, and `p_wrong` is well above the real rate where it is large. `p_miss` is one from 16 samples up: under that a peak can be missed a little more often than it says. When the peak is right, `freq_sd` is how far off it is, for a steady tone and no rate search.


With a chirp or a rate search `freq_sd` is too small. By how much, as test\_ppe\_core.c measures it at -11 dB a sample:



* A chirp nobody searches: 1.5 times at 1 dB of `chirp_loss_db` and 4.6 times at 3 dB. The frequency found is the one mid-segment, so the drift from there to either end comes on top.
* A rate search, 512 samples: `freq_norm` is the first sample's frequency, and the error of the rate is in it: 4.6 times. Mid-segment, `freq_norm + rate_norm * (n - 1) / 2`, it is 1.3 times.




A tone whose frequency changes loses part of its peak when the estimator does not search chirp rates. `chirp_loss_db` is that loss, and the other numbers include it. With a search it is 0, and the rates searched are counted as more places for noise to peak.




**Parameters:**


* `state` Estimator handle; must be non-NULL. Its `max_rate` is the search the answer is for. 
* `n` Samples in the segment, in `[4, max_len]`. 
* `snr_db` One sample's signal power over its noise power, dB: the input's, not the `snr_db` an estimate returns. 
* `rate_norm` The tone's own chirp rate, cycles/sample^2; 0 for a steady tone. With a rate search it must lie inside `max_rate`. 
* `pfa` The false-alarm probability the threshold is set for, as [**dp\_ppe\_noise\_threshold\_db()**](ppe__core_8h.md#function-dp_ppe_noise_threshold_db) takes it. 



**Returns:**

The expectation; every field NaN for an argument out of range. 
```C++
>>> from doppler.estimation import PolynomialPhaseEstimator
>>> p = PolynomialPhaseEstimator(max_len=4096, max_rate=0.0)
>>> for n in (1024, 1280, 1536):       # how long, at -15 dB?
...     e = p.performance(n, -15.0, 0.0, 1e-3)
...     print(n, round(e.p_wrong + e.p_miss, 3))
1024 0.146
1280 0.034
1536 0.006
```
 





        

<hr>



### function dp\_ppe\_performance\_design 

_How often an estimate over_ `n` _samples is right, and how close, without building an estimator._
```C++
dp_ppe_performance_t dp_ppe_performance_design (
    size_t n,
    double snr,
    double rate,
    double max_rate,
    double pfa,
    size_t n_short
) 
```



[**dp\_ppe\_performance()**](ppe__core_8h.md#function-dp_ppe_performance) for a designer, who chooses a length before there is an estimator to ask: what the numbers mean is written there. This one takes the SNR as a power ratio, and `n_short`.




**Parameters:**


* `n` Samples in the segment, &gt;= 4. 
* `snr` One sample's signal power over its noise power, a ratio and not dB, &gt; 0. 
* `rate` The tone's own chirp rate, cycles/sample^2. With a rate search it must lie inside `max_rate`. 
* `max_rate` The estimator's chirp-rate half-span, &gt;= 0. 
* `pfa` The false-alarm probability the threshold is set for, as [**dp\_ppe\_noise\_design()**](ppe__core_8h.md#function-dp_ppe_noise_design) takes it. 
* `n_short` Samples that may be missing when the estimate is made: `p_miss` is for a segment that much shorter, held to the threshold of the full one. 0 for none; at least 4 samples must be left. 



**Returns:**

The expectation; every field NaN for an argument out of range. 
```C++
// 1,024 samples at -15 dB, no chirp, noise passing once in 1,000
// missed at most 12.9 % of the time, wrong at most 1.7 %
const dp_ppe_performance_t e
    = dp_ppe_performance_design (1024, 0.0316, 0.0, 0.0, 1e-3, 0);
if (fabs (e.p_miss - 0.129) > 0.001
    || fabs (e.p_wrong - 0.0171) > 0.0002)
  return 1;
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



### function dp\_ppe\_set\_threads 

_Set how many threads share the search over the chirp rates._ 
```C++
int dp_ppe_set_threads (
    dp_ppe_state_t * state,
    int n
) 
```



One until this is called. The estimate is the same to the bit at any count. The threads start at the first estimate after this and wait between calls; [**dp\_ppe\_destroy()**](ppe__core_8h.md#function-dp_ppe_destroy) ends them. A search of eight rates or fewer has nothing to share and always runs on the caller.




**Parameters:**


* `state` Must be non-NULL, and in no call on another thread. 
* `n` Threads, the caller included; 1 for none of its own, 0 or less for one a usable processor. 



**Returns:**

DP\_OK. [**dp\_ppe\_get\_threads()**](ppe__core_8h.md#function-dp_ppe_get_threads) has the count in use. 
```C++
>>> from doppler.estimation import PolynomialPhaseEstimator
>>> p = PolynomialPhaseEstimator(max_len=512, max_rate=5e-5)
>>> p.threads
1
>>> p.set_threads(2)
>>> p.threads
2
```
 





        

<hr>



### function dp\_ppe\_spectrum 

_The spectrum an estimate reads its peak from, to look at or draw._ 
```C++
size_t dp_ppe_spectrum (
    dp_ppe_state_t * state,
    const float _Complex * x,
    size_t x_len,
    double rate_norm,
    float * out,
    size_t max_out
) 
```



One row of [**dp\_ppe\_estimate()**](ppe__core_8h.md#function-dp_ppe_estimate)'s search: the segment with the chirp `rate_norm` taken out, in the same window and the same transform. In dB over the row's own mean, so at the estimate's `rate_norm` the peak stands `snr_db` high, to within the interpolation between two points, and the noise threshold draws straight onto it.




**Parameters:**


* `state` Must be non-NULL. 
* `x` The segment, as given to [**dp\_ppe\_estimate()**](ppe__core_8h.md#function-dp_ppe_estimate). 
* `x_len` Its length, 4 to `max_len`. 
* `rate_norm` Chirp rate to take out, cycles/sample^2. 
* `out` `nfft` points: point `k` is at `k / nfft - 0.5` cycles/sample. 
* `max_out` Room in `out`; at least `nfft`. 



**Returns:**

`nfft`, or 0 with nothing written for a length out of range, a rate that is not finite, or too little room. 
```C++
>>> import numpy as np
>>> from doppler.estimation import PolynomialPhaseEstimator
>>> x = np.exp(2j * np.pi * 0.125 * np.arange(512)).astype(np.complex64)
>>> p = PolynomialPhaseEstimator(max_len=512)
>>> db = p.spectrum(x)
>>> k = int(np.argmax(db))
>>> k / p.nfft - 0.5                                   # cycles a sample
0.125
>>> bool(abs(db[k] - p.estimate(x).snr_db) < 0.1)
True
```
 





        

<hr>



### function dp\_ppe\_spectrum\_max\_out 

_Points_ [_**dp\_ppe\_spectrum()**_](ppe__core_8h.md#function-dp_ppe_spectrum) _writes:_`nfft` _._
```C++
size_t dp_ppe_spectrum_max_out (
    dp_ppe_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

`nfft`. 





        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/ppe/ppe_core.h`

