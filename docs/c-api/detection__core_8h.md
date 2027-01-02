

# File detection\_core.h



[**FileList**](files.md) **>** [**detection**](dir_c7528e0bd68524c48f260a564c045102.md) **>** [**detection\_core.h**](detection__core_8h.md)

[Go to the source code of this file](detection__core_8h_source.md)

_Detection-theory utilities for the amplitude-ratio test statistic._ [More...](#detailed-description)

* `#include <stddef.h>`
* `#include <stdint.h>`
* `#include "doppler/clib_common.h"`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_det\_onmid\_t**](structdp__det__onmid__t.md) <br>_Block lock sizing for one operating point (see_ [_**dp\_det\_size\_onmid()**_](detection__core_8h.md#function-dp_det_size_onmid) _)._ |
| struct | [**dp\_det\_rate\_t**](structdp__det__rate__t.md) <br>_A rate from a fixed number of trials, with its interval._  |






















## Public Functions

| Type | Name |
| ---: | :--- |
|  double | [**dp\_det\_cn0\_to\_snr**](#function-dp_det_cn0_to_snr) (double cn0\_dbhz, double fs) <br>_The per-sample amplitude SNR this module's functions take, from a C/N0 and a sample rate._  |
|  int | [**dp\_det\_dwell**](#function-dp_det_dwell) (double snr, double pd\_min, double pfa, int max\_dwell) <br>_Minimum dwell such that Pd &gt;= pd\_min for the given SNR and Pfa._  |
|  int | [**dp\_det\_dwell\_gauss**](#function-dp_det_dwell_gauss) (double mean, double var, double pd, double pfa) <br>_Looks a Gaussian statistic must average to separate H1 from H0._  |
|  int | [**dp\_det\_dwell\_power**](#function-dp_det_dwell_power) (double snr\_power, double pd\_min, double pfa, int max\_dwell) <br>_Minimum dwell such that Pd &gt;= pd\_min for the power detector._  |
|  double | [**dp\_det\_ema\_alpha**](#function-dp_det_ema_alpha) (double snr\_in\_db, double snr\_out\_db) <br>_EMA coefficient for a target estimator SNR (DC level in noise)._  |
|  int | [**dp\_det\_n\_noncoh**](#function-dp_det_n_noncoh) (double snr, int n\_coh, double pd\_min, double pfa, int max\_n\_noncoh) <br>_Minimum non-coherent looks achieving Pd &gt;= pd\_min at fixed n\_coh._  |
|  double | [**dp\_det\_pd**](#function-dp_det_pd) (double snr, int dwell, double threshold) <br>_Detection probability for given per-sample amplitude SNR and dwell._  |
|  double | [**dp\_det\_pd\_cfar**](#function-dp_det_pd_cfar) (double snr, int dwell, double threshold, double k, double leak, double leak\_cells) <br>_Pd of a cell-averaging CFAR test: the gate is_ [_**dp\_det\_pd()**_](detection__core_8h.md#function-dp_det_pd) _'s threshold scaled by a noise reference MEASURED as the mean magnitude of k cells, the test cell's own included._ |
|  double | [**dp\_det\_pd\_noncoherent**](#function-dp_det_pd_noncoherent) (double snr, int n\_coh, int n\_noncoh, double threshold) <br>_Detection probability for n\_noncoh non-coherent looks._  |
|  double | [**dp\_det\_pd\_power**](#function-dp_det_pd_power) (double snr\_power, int dwell, double power\_threshold) <br>_Detection probability for the power detector._  |
|  double | [**dp\_det\_pfa\_cell**](#function-dp_det_pfa_cell) (double pfa, double n\_cells) <br>_The per-cell false-alarm probability that gives a search of n\_cells independent cells the false-alarm probability pfa (Sidak)._  |
|  double | [**dp\_det\_q\_inv**](#function-dp_det_q_inv) (double p) <br>_Upper-tail quantile of the standard normal: the eta with Q(eta) = p._  |
|  [**dp\_det\_rate\_t**](structdp__det__rate__t.md) | [**dp\_det\_rate\_interval**](#function-dp_det_rate_interval) (double successes, double trials, double conf) <br>_The interval on a rate measured over a FIXED number of trials._  |
|  int | [**dp\_det\_ratio\_block\_len**](#function-dp_det_ratio_block_len) (double gamma, double phase\_var, double pfa, double pd, int max\_n) <br>_The least block whose ratio of sums detects with probability_ `pd` _at its exact threshold for_`pfa` _._ |
|  int | [**dp\_det\_ratio\_lock\_len**](#function-dp_det_ratio_lock_len) (double gamma, double phase\_var, double pfa, double pd, double max\_threshold, int max\_n) <br>_The least block that detects with probability_ `pd` _and whose threshold is no higher than_`max_threshold` _._ |
|  double | [**dp\_det\_ratio\_pd**](#function-dp_det_ratio_pd) (int n, double pfa, double gamma, double phase\_var) <br>_The probability that a block's ratio of sums exceeds its threshold under signal, exact for a Gaussian phase jitter._  |
|  double | [**dp\_det\_ratio\_threshold**](#function-dp_det_ratio_threshold) (double pfa, int n) <br>_The threshold on a block's ratio of sums_ `R = sum(I^2 - Q^2) / sum(I^2 + Q^2)` _at a false-alarm rate, exact on noise._ |
|  [**dp\_det\_onmid\_t**](structdp__det__onmid__t.md) | [**dp\_det\_size\_onmid**](#function-dp_det_size_onmid) (double mean, double var, double pfa, double pd, double budget) <br>_Size a two-sample (on-time and mid) block lock._  |
|  double | [**dp\_det\_snr**](#function-dp_det_snr) (int dwell, double pd\_min, double pfa) <br>_Minimum per-sample amplitude SNR achieving Pd &gt;= pd\_min._  |
|  double | [**dp\_det\_snr\_power**](#function-dp_det_snr_power) (int dwell, double pd\_min, double pfa) <br>_Minimum per-sample power SNR achieving Pd &gt;= pd\_min._  |
|  double | [**dp\_det\_snr\_to\_cn0**](#function-dp_det_snr_to_cn0) (double snr, double fs) <br>_The C/N0, dB-Hz, of a per-sample amplitude SNR at a sample rate: the inverse of_ [_**dp\_det\_cn0\_to\_snr()**_](detection__core_8h.md#function-dp_det_cn0_to_snr) _._ |
|  double | [**dp\_det\_threshold**](#function-dp_det_threshold) (double pfa) <br>_Threshold eta for a given false-alarm probability._  |
|  double | [**dp\_det\_threshold\_f**](#function-dp_det_threshold_f) (double pfa, int n) <br>_Upper quantile of F(n, n) — the exact H0 law for a ratio test whose noise reference is estimated from as many samples as the signal sum._  |
|  double | [**dp\_det\_threshold\_f\_dof**](#function-dp_det_threshold_f_dof) (double pfa, int d1, int d2) <br>_Threshold for a power over a noise floor ESTIMATED from other cells: the upper-pfa quantile of F(d1, d2)._  |
|  double | [**dp\_det\_threshold\_gauss**](#function-dp_det_threshold_gauss) (double mean, double pd, double pfa) <br>_Declare threshold for a Gaussian statistic sized by det\_dwell\_gauss._  |
|  double | [**dp\_det\_threshold\_noncoherent**](#function-dp_det_threshold_noncoherent) (double pfa, int n\_noncoh) <br>_CFAR threshold eta\_nc for a non-coherent detector of n\_noncoh looks._  |
|  double | [**dp\_det\_threshold\_power**](#function-dp_det_threshold_power) (double pfa) <br>_Power threshold p from Pfa for the power detector._  |
|  double | [**dp\_det\_transition\_tail**](#function-dp_det_transition_tail) (size\_t B, double pe, uint32\_t k, int model) <br>_Tail of the decision-transition count in a block of_ `B` _decisions._ |
|  int | [**dp\_det\_transition\_threshold**](#function-dp_det_transition_threshold) (size\_t B, double pe, double target, uint32\_t \* k\_out, double \* miss) <br>_Smallest transition threshold meeting a false-update target._  |
|  int | [**dp\_det\_verify\_count**](#function-dp_det_verify_count) (double p\_look, double p\_target) <br>_Verify count: consecutive looks needed to compound to a budget._  |
|  double | [**dp\_det\_verify\_delay**](#function-dp_det_verify_delay) (double p\_look, int n) <br>_Expected looks until a run of n consecutive successes completes._  |
|  double | [**dp\_marcum\_q**](#function-dp_marcum_q) (int m, double a, double b) <br>_Marcum Q function Q\_M(a, b) for integer M &gt;= 1._  |



























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_DET\_TRANS\_DATA**](detection__core_8h.md#define-dp_det_trans_data)  `1`<br> |
| define  | [**DP\_DET\_TRANS\_GAP**](detection__core_8h.md#define-dp_det_trans_gap)  `0`<br> |

## Detailed Description


The doppler detector forms the test statistic:


test\_stat = peak\_mag / noise\_est


With M-point coherent integration (dwell = M) and per-sample amplitude SNR `snr` (signal amplitude / noise amplitude, linear):


Under H0 (noise only): test\_stat ~ Rayleigh(1) Under H1 (signal+noise): test\_stat ~ Rice(a, 1), a = sqrt(2\*M) \* snr


False-alarm probability (threshold-only, M-independent):


Pfa = exp(-eta^2/2) =&gt; eta = sqrt(-2 ln Pfa) (exact)


Detection probability:


Pd = Q\_1(a, eta) (Marcum Q function, order 1)


All functions are stateless and thread-safe. 


    
## Public Functions Documentation




### function dp\_det\_cn0\_to\_snr 

_The per-sample amplitude SNR this module's functions take, from a C/N0 and a sample rate._ 
```C++
double dp_det_cn0_to_snr (
    double cn0_dbhz,
    double fs
) 
```



Power SNR per sample is (C/N0)/fs, and snr is its square root: the convention of [**dp\_det\_pd()**](detection__core_8h.md#function-dp_det_pd), [**dp\_det\_dwell()**](detection__core_8h.md#function-dp_det_dwell) and every coherent function here.




**Parameters:**


* `cn0_dbhz` Carrier-to-noise density, dB-Hz. 
* `fs` Sample rate, Hz. 



**Returns:**

sqrt(10^(cn0\_dbhz/10) / fs).



```C++
>>> from doppler.detection import det_cn0_to_snr, det_snr_to_cn0
>>> round(det_cn0_to_snr(cn0_dbhz=60.0, fs=1e6), 12)   # 0 dB per sample
1.0
>>> round(det_snr_to_cn0(snr=det_cn0_to_snr(45.0, 2e6), fs=2e6), 9)
45.0
```
 


        

<hr>



### function dp\_det\_dwell 

_Minimum dwell such that Pd &gt;= pd\_min for the given SNR and Pfa._ 
```C++
int dp_det_dwell (
    double snr,
    double pd_min,
    double pfa,
    int max_dwell
) 
```



Iterates dwell = 1, 2, ..., max\_dwell, computing [**dp\_det\_pd()**](detection__core_8h.md#function-dp_det_pd) at each step. Returns the first dwell that satisfies the Pd requirement, or -1 if none is found within max\_dwell iterations.




**Parameters:**


* `snr` Per-sample amplitude SNR (linear). 
* `pd_min` Required detection probability, in (0, 1), e.g. 0.9. 
* `pfa` False-alarm probability, in (0, 1); used to derive eta. 
* `max_dwell` Search upper bound; prevents infinite loops for low SNR. 



**Returns:**

Minimum dwell &gt;= 1, or -1 if not achievable or if either probability is outside (0, 1).



```C++
>>> from doppler.detection import det_dwell
>>> det_dwell(snr=0.5, pd_min=0.9, pfa=1e-6, max_dwell=256)
84
```
 


        

<hr>



### function dp\_det\_dwell\_gauss 

_Looks a Gaussian statistic must average to separate H1 from H0._ 
```C++
int dp_det_dwell_gauss (
    double mean,
    double var,
    double pd,
    double pfa
) 
```



The classic sizing: with a per-look H0 variance `var` and an H1 mean `mean` (H0 mean zero), block-averaging `n` looks shrinks the H0 spread as `1/n`, and the smallest `n` whose H0 and H1 tails clear both budgets is


`n = var * ((Q_inv(pfa) - Q_inv(pd)) / mean)^2`


`Q_inv(pd)` is negative for `pd > 0.5`, so the difference is the total separation both tails must fit inside.




**Parameters:**


* `mean` H1 mean of one look, &gt; 0 (H0 mean is taken as zero). 
* `var` H0 variance of one look, &gt; 0. 
* `pd` Required detection probability, in (0, 1). 
* `pfa` Allowed false-alarm probability, in (0, 1) and below `pd`. 



**Returns:**

Looks needed, rounded up and clamped to &gt;= 1; -1 on invalid input.



```C++
>>> from doppler.detection import det_dwell_gauss
>>> det_dwell_gauss(mean=0.4, var=0.5, pd=0.99, pfa=1e-5)
136
>>> det_dwell_gauss(mean=0.8, var=0.5, pd=0.99, pfa=1e-5)   # 2x mean
34
>>> det_dwell_gauss(mean=0.0, var=0.5, pd=0.99, pfa=1e-5)   # no signal
-1
```
 


        

<hr>



### function dp\_det\_dwell\_power 

_Minimum dwell such that Pd &gt;= pd\_min for the power detector._ 
```C++
int dp_det_dwell_power (
    double snr_power,
    double pd_min,
    double pfa,
    int max_dwell
) 
```





**Parameters:**


* `snr_power` Per-sample power SNR (linear). 
* `pd_min` Required detection probability, in (0, 1). 
* `pfa` False-alarm probability, in (0, 1); used to derive p. 
* `max_dwell` Search upper bound. 



**Returns:**

Minimum dwell &gt;= 1, or -1 if not achievable or if either probability is outside (0, 1).



```C++
>>> from doppler.detection import det_dwell_power
>>> det_dwell_power(
...     snr_power=0.25, pd_min=0.9, pfa=1e-6, max_dwell=256)
84
```
 


        

<hr>



### function dp\_det\_ema\_alpha 

_EMA coefficient for a target estimator SNR (DC level in noise)._ 
```C++
double dp_det_ema_alpha (
    double snr_in_db,
    double snr_out_db
) 
```



Sizes a first-order EMA `y = (1-alpha)*y + alpha*x` that estimates a DC level from noisy i.i.d. measurements x. Per sample the estimator SNR (mean^2 / variance) is `snr_in`; the EMA improves it by its variance reduction `(2-alpha)/alpha`, so the output SNR is `snr_out = snr_in * (2-alpha)/alpha`. Solving for the coefficient:


alpha = 2 \* snr\_in / (snr\_in + snr\_out) (SNRs linear)


Returns 1.0 (no averaging) when snr\_out\_db &lt;= snr\_in\_db. Typical inputs: a signal-free power reference \|n\|^2 is exponential (0 dB per sample); a lock signal at known C/N0 has per-look SNR from its coherent integration (minus squaring loss), and this picks the smoothing bandwidth that makes the lock decision variable meet a chosen decision SNR.




**Parameters:**


* `snr_in_db` Per-sample estimator SNR, dB (mean^2 / variance). 
* `snr_out_db` Desired EMA-output estimator SNR, dB. 



**Returns:**

EMA coefficient alpha in (0, 1].



```C++
>>> from doppler.detection import det_ema_alpha
>>> det_ema_alpha(0.0, 0.0)      # no gain requested -> no averaging
1.0
>>> round(1 / det_ema_alpha(0.0, 20.0), 1)   # 20 dB gain ~ 50 looks
50.5
>>> round(1 / det_ema_alpha(10.0, 30.0), 1)  # same 20 dB gain, shifted
50.5
```
 


        

<hr>



### function dp\_det\_n\_noncoh 

_Minimum non-coherent looks achieving Pd &gt;= pd\_min at fixed n\_coh._ 
```C++
int dp_det_n_noncoh (
    double snr,
    int n_coh,
    double pd_min,
    double pfa,
    int max_n_noncoh
) 
```



Iterates n\_noncoh = 1, 2, ..., max\_n\_noncoh, recomputing the threshold (det\_threshold\_noncoherent, which grows with the look count) at each step. Returns the first look count that meets the Pd requirement, or -1 if none does within max\_n\_noncoh. Used by the acquisition engine's (M, N\_nc) split.




**Parameters:**


* `snr` Per-sample amplitude SNR (linear). 
* `n_coh` Coherent integration length in samples (dwell \* N). 
* `pd_min` Required detection probability, in (0, 1), e.g. 0.9. 
* `pfa` Per-test false-alarm probability, in (0, 1). 
* `max_n_noncoh` Search upper bound on the look count. 



**Returns:**

Minimum n\_noncoh &gt;= 1, or -1 if not achievable or if either probability is outside (0, 1).



```C++
>>> from doppler.detection import det_n_noncoh
>>> det_n_noncoh(
...     snr=2.0, n_coh=16, pd_min=0.9, pfa=1e-3, max_n_noncoh=64)
1
```
 


        

<hr>



### function dp\_det\_pd 

_Detection probability for given per-sample amplitude SNR and dwell._ 
```C++
double dp_det_pd (
    double snr,
    int dwell,
    double threshold
) 
```



Computes Pd = Q\_1(a, eta) where a = sqrt(2 \* dwell) \* snr.


At snr = 0, det\_pd returns Pfa (the false-alarm rate, as expected for a noise-only input). As snr or dwell increase, Pd approaches 1.




**Parameters:**


* `snr` Per-sample amplitude SNR (signal / noise amplitude, linear). snr = 0 gives Pd = Pfa. 
* `dwell` Coherent integration depth; must be &gt;= 1. 
* `threshold` Test-stat threshold eta, e.g. from [**dp\_det\_threshold()**](detection__core_8h.md#function-dp_det_threshold). 



**Returns:**

Detection probability in &#91;0, 1&#93;.



```C++
>>> from doppler.detection import det_pd, det_threshold
>>> thr = det_threshold(pfa=1e-6)
>>> round(det_pd(snr=1.613, dwell=8, threshold=thr), 2)  # Pd 0.9
0.9
>>> round(det_pd(snr=0.0, dwell=8, threshold=thr), 6)    # Pd = Pfa
1e-06
```
 


        

<hr>



### function dp\_det\_pd\_cfar 

_Pd of a cell-averaging CFAR test: the gate is_ [_**dp\_det\_pd()**_](detection__core_8h.md#function-dp_det_pd) _'s threshold scaled by a noise reference MEASURED as the mean magnitude of k cells, the test cell's own included._
```C++
double dp_det_pd_cfar (
    double snr,
    int dwell,
    double threshold,
    double k,
    double leak,
    double leak_cells
) 
```



[**dp\_det\_pd()**](detection__core_8h.md#function-dp_det_pd) prices the noise as known. A detector that measures it pays twice: the reference is noisy, and it contains the signal. With T = threshold\*sqrt(2/pi) in mean-magnitude units, the test fires when the peak R clears T times the mean of the k cells; moving the peak's own share to the left, R (1 - T/k) &gt; T (k-1)/k S, so the peak faces T (k-1)/(k-T) S, S the mean of the OTHER k-1 cells. S is Gaussian to good approximation  Rayleigh cells of mean sqrt(pi/2) and variance (4-pi)/2  raised by the signal energy `leak` that sits in those cells (sidelobes, and what a straddle slid out of the peak), spread over `leak_cells` of them: a cell holding non-centrality nu^2 has mean magnitude ~ sqrt(pi/2 + nu^2), exact at 0 and for a large one. The expectation over S is 2-point Gauss-Hermite ([**dp\_gauss\_hermite()**](util__core_8h.md#function-dp_gauss_hermite)), within 5e-5 of 6 points.


k -&gt; infinity is [**dp\_det\_pd()**](detection__core_8h.md#function-dp_det_pd) at `threshold` exactly, and a reference too small to hold the gate (k &lt;= T + 1) is answered as [**dp\_det\_pd()**](detection__core_8h.md#function-dp_det_pd).




**Parameters:**


* `snr` Per-sample amplitude SNR of the test cell. 
* `dwell` Coherent integration length M, as in [**dp\_det\_pd()**](detection__core_8h.md#function-dp_det_pd). 
* `threshold` The known-noise threshold eta, as [**dp\_det\_threshold()**](detection__core_8h.md#function-dp_det_threshold). 
* `k` Reference cells, the test cell included. 
* `leak` Signal non-centrality energy in the other k-1 cells, in the units of [**dp\_det\_pd()**](detection__core_8h.md#function-dp_det_pd)'s a^2 = 2 M snr^2; &lt;= 0 is none. 
* `leak_cells` Cells that energy is spread over, at most k-1; &lt;= 0 spreads it over all of them. 



**Returns:**

Detection probability, between 0 and 1.



```C++
>>> from doppler.detection import det_pd, det_pd_cfar, det_threshold
>>> eta = det_threshold(pfa=1e-3)
>>> round(det_pd(snr=0.3, dwell=64, threshold=eta), 4)   # noise known
0.4285
>>> round(det_pd_cfar(0.3, 64, eta, 128.0, 0.0, 0.0), 4)  # 128-cell ref
0.4068
>>> round(det_pd_cfar(0.3, 64, eta, 128.0, 40.0, 4.0), 4)  # signal in it
0.3299
>>> round(det_pd_cfar(0.3, 64, eta, 1e12, 0.0, 0.0), 4)   # k -> inf
0.4285
```
 


        

<hr>



### function dp\_det\_pd\_noncoherent 

_Detection probability for n\_noncoh non-coherent looks._ 
```C++
double dp_det_pd_noncoherent (
    double snr,
    int n_coh,
    int n_noncoh,
    double threshold
) 
```



Computes Pd = Q\_{n\_noncoh}(a, threshold) with the non-centrality a = sqrt(2 \* n\_coh \* n\_noncoh) \* snr. At n\_noncoh = 1 this is exactly det\_pd(snr, n\_coh, threshold); at snr = 0 it returns the per-test Pfa.




**Parameters:**


* `snr` Per-sample amplitude SNR (signal / noise amplitude). 
* `n_coh` Coherent integration length in samples (dwell \* N). 
* `n_noncoh` Number of non-coherent looks; must be &gt;= 1. 
* `threshold` Threshold eta\_nc, e.g. from [**dp\_det\_threshold\_noncoherent()**](detection__core_8h.md#function-dp_det_threshold_noncoherent). 



**Returns:**

Detection probability in &#91;0, 1&#93;.



```C++
>>> from doppler.detection import det_pd_noncoherent, det_pd
>>> from doppler.detection import det_threshold_noncoherent
>>> from doppler.detection import det_threshold
>>> eta = det_threshold(pfa=1e-6)
>>> det_pd_noncoherent(snr=0.5, n_coh=8, n_noncoh=1, threshold=eta) \
...     == det_pd(snr=0.5, dwell=8, threshold=eta)  # -> coherent
True
>>> eta4 = det_threshold_noncoherent(pfa=1e-3, n_noncoh=4)
>>> round(det_pd_noncoherent(
...     snr=0.3, n_coh=16, n_noncoh=4, threshold=eta4), 2)
0.19
```
 


        

<hr>



### function dp\_det\_pd\_power 

_Detection probability for the power detector._ 
```C++
double dp_det_pd_power (
    double snr_power,
    int dwell,
    double power_threshold
) 
```



Pd = Q\_1(sqrt(2·dwell·snr\_power), sqrt(2·power\_threshold))




**Parameters:**


* `snr_power` Per-sample power SNR (signal power / noise power at the correlator output, linear). 0 gives Pd = Pfa. 
* `dwell` Coherent integration depth; must be &gt;= 1. 
* `power_threshold` Threshold p, e.g. from [**dp\_det\_threshold\_power()**](detection__core_8h.md#function-dp_det_threshold_power). 



**Returns:**

Detection probability in &#91;0, 1&#93;.



```C++
>>> from doppler.detection import det_pd_power, det_threshold_power
>>> thr = det_threshold_power(pfa=1e-6)
>>> round(det_pd_power(
...     snr_power=2.6017, dwell=8, power_threshold=thr), 2)
0.9
```
 The result equals [**dp\_det\_pd()**](detection__core_8h.md#function-dp_det_pd) at the equivalent amplitude SNR: power SNR `s` corresponds to amplitude SNR `sqrt(s)`, and the Q\_1 arguments match. 


        

<hr>



### function dp\_det\_pfa\_cell 

_The per-cell false-alarm probability that gives a search of n\_cells independent cells the false-alarm probability pfa (Sidak)._ 
```C++
double dp_det_pfa_cell (
    double pfa,
    double n_cells
) 
```



The search false-alarms when ANY cell does, so n cells each at pc miss together with probability (1 - pc)^n. Solving 1 - (1 - pc)^n = pfa gives pc = 1 - (1 - pfa)^(1/n), computed through [**dp\_complement\_power()**](util__core_8h.md#function-dp_complement_power) because the direct form cancels at the small pfa every search uses.


Exact for independent cells, and for Gaussian noise an upper bound on the search's Pfa at ANY correlation between cells (Sidak's inequality): the events \|z\_i\| &lt;= c are symmetric convex sets, whose joint probability under a Gaussian is at least their product. Bonferroni's pfa/n, the first term of the same series, holds for any noise distribution too, at a cost of about pfa/2 relative  ~1e-4 dB of threshold at pfa = 1e-3. A shared CFAR reference makes the cells' test sets data-dependent, where the inequality is well motivated rather than proven.




**Parameters:**


* `pfa` The search's false-alarm probability, in (0, 1). 
* `n_cells` Independent cells searched, &gt;= 1 (any real count). 



**Returns:**

The per-cell pfa to set each threshold from; NaN for `pfa` outside (0, 1) or `n_cells` below 1.



```C++
>>> from doppler.detection import det_pfa_cell
>>> det_pfa_cell(pfa=1e-3, n_cells=1.0)          # one cell: pfa itself
0.001
>>> round(det_pfa_cell(pfa=1e-3, n_cells=1000.0) * 1e6, 6)
1.0005
```
 


        

<hr>



### function dp\_det\_q\_inv 

_Upper-tail quantile of the standard normal: the eta with Q(eta) = p._ 
```C++
double dp_det_q_inv (
    double p
) 
```



`Q(eta) = 0.5*erfc(eta/sqrt(2))`, so this is `sqrt(2)*erfcinv(2p)`. Everything below is expressed in it, and a caller thresholding its own zero-mean Gaussian statistic wants `det_q_inv(pfa) * sd_H0`.


**Signed, and that matters.** Above the median the quantile is negative, which is exactly why [**dp\_det\_dwell\_gauss()**](detection__core_8h.md#function-dp_det_dwell_gauss)'s `Q_inv(pfa) - Q_inv(pd)` is a sum of two tails rather than a difference: every caller's `pd` is above 0.5. Clamping it to zero there halves the dwell without failing anything.




**Parameters:**


* `p` Tail probability in (0, 1). 



**Returns:**

Quantile in H0 sigmas  positive below the median, exactly 0 at it, negative above. NaN for p outside (0, 1)  not 0.0, which is the median's quantile.



```C++
>>> from doppler.detection import det_q_inv, det_threshold
>>> round(det_q_inv(p=5e-6), 4)     # the carrier lock metric's 4.42 sigma
4.4172
>>> round(det_q_inv(p=0.5), 4)      # the median
0.0
>>> round(det_q_inv(p=0.99), 4)     # above it: NEGATIVE, by design
-2.3263
>>> round(det_threshold(pfa=5e-6), 4)   # the OTHER law -- not this one
4.9409
```
 


        

<hr>



### function dp\_det\_rate\_interval 

_The interval on a rate measured over a FIXED number of trials._ 
```C++
dp_det_rate_t dp_det_rate_interval (
    double successes,
    double trials,
    double conf
) 
```



For a detection rate, a false-alarm rate or the share of trials that locked: the number of trials was chosen, and the successes were counted. It is the Wilson score interval, which stays between 0 and 1 and does not shrink to a point when every trial succeeds or none does.


An error rate whose run stopped on an ERROR count is the other experiment, with the trials as what was counted: [**dp\_ber\_confidence()**](ber__core_8h.md#function-dp_ber_confidence).




**Parameters:**


* `successes` Trials that succeeded, 0 to `trials`. It may be a fraction, for the interval about an expected count. 
* `trials` Trials made. 
* `conf` Two-sided confidence in (0, 1); anything else selects 0.95. 



**Returns:**

The rate and its interval. With no trials nothing is known: `p_hat` is NAN and the limits are 0 and 1. A count below 0 or above `trials` is refused, with NAN in all three.



```C++
>>> from doppler.detection import det_rate_interval
>>> r = det_rate_interval(95, 100)
>>> round(r.p_hat, 2), round(r.lo, 3), round(r.hi, 3)
(0.95, 0.888, 0.978)
>>> r = det_rate_interval(0, 100)       # none seen is not a rate of zero
>>> r.lo, round(r.hi, 3)
(0.0, 0.037)
```
 


        

<hr>



### function dp\_det\_ratio\_block\_len 

_The least block whose ratio of sums detects with probability_ `pd` _at its exact threshold for_`pfa` _._
```C++
int dp_det_ratio_block_len (
    double gamma,
    double phase_var,
    double pfa,
    double pd,
    int max_n
) 
```



Sizes a block lock on R from the operating point: the smallest `n` with det\_ratio\_pd(n, pfa, gamma, phase\_var) &gt;= `pd`, searched by doubling and then bisection (the probability rises with `n`). Both sides are exact for the model, so the block's decisions have the stated rates, and blocks are disjoint, so verify counts on them count independent decisions. At the 415.1-B-1 floor's window sums (`gamma` 2.397 and 1.884) it is 33 at 2.2 GHz and 43 at 2.8 GHz at 1/200 rad^2 (4.05 deg, the unit form at the async receiver's rule bn), and 34 and 43 at 4.40 and 4.50 deg; the receiver sizes at its loop's delivered bandwidth ([**dp\_async\_dsss\_receiver\_carrier\_phase\_var()**](async__dsss__receiver__core_8h.md#function-dp_async_dsss_receiver_carrier_phase_var), 5.295 and 5.219e-3 rad^2), 34 and 43.




**Parameters:**


* `gamma` Signal-to-noise ratio a term, linear, &gt; 0. 
* `phase_var` Phase jitter, rad^2, &gt;= 0. 
* `pfa` The false-alarm rate a block, in (0, 1). 
* `pd` The detection probability a block, in (0, 1). 
* `max_n` The longest block to consider (&gt;= 2). 



**Returns:**

The block length, 2 to `max_n`; 0 for an argument out of range, or when no block that long reaches `pd`.



```C++
>>> import math
>>> from doppler.detection import det_ratio_block_len
>>> det_ratio_block_len(2.397, math.radians(4.40) ** 2, 1e-3, 0.99, 10**7)
34
>>> det_ratio_block_len(1.884, math.radians(4.50) ** 2, 1e-3, 0.99, 10**7)
43
```
 


        

<hr>



### function dp\_det\_ratio\_lock\_len 

_The least block that detects with probability_ `pd` _and whose threshold is no higher than_`max_threshold` _._
```C++
int dp_det_ratio_lock_len (
    double gamma,
    double phase_var,
    double pfa,
    double pd,
    double max_threshold,
    int max_n
) 
```



Sizes a lock that a strong signal must be able to hold. The least block that detects, det\_ratio\_block\_len(), is a few terms on a strong signal, and a short block needs a high threshold (the first example: 0.935 for five terms), which a steady phase error keeps a good signal under for ever. The ratio of a signal `theta` radians off is about `cos(2 theta)`, so the threshold you allow says how far off it may sit. A longer block has a lower threshold and detects no worse, so both conditions hold from the returned length up.




**Parameters:**


* `gamma` Signal-to-noise ratio a term, linear, &gt; 0. 
* `phase_var` Phase jitter, rad^2, &gt;= 0. 
* `pfa` The false-alarm rate a block, in (0, 1). 
* `pd` The detection probability a block, in (0, 1). 
* `max_threshold` The highest threshold allowed, &gt; 0. At 1 or more it asks nothing, and this is det\_ratio\_block\_len(). 
* `max_n` The longest block to consider (&gt;= 2). 



**Returns:**

The block length, 2 to `max_n`; 0 for an argument out of range, or when no block that long does both.



```C++
>>> from doppler.detection import det_ratio_block_len, det_ratio_lock_len
>>> from doppler.detection import det_ratio_threshold
>>> n = det_ratio_block_len(100.0, 1e-3, 1e-3, 0.99, 10**7)
>>> n, round(det_ratio_threshold(1e-3, n), 3)      # a strong signal
(5, 0.935)
>>> n = det_ratio_lock_len(100.0, 1e-3, 1e-3, 0.99, 0.5, 10**7)
>>> n, round(det_ratio_threshold(1e-3, n), 3)
(34, 0.498)
```
 


        

<hr>



### function dp\_det\_ratio\_pd 

_The probability that a block's ratio of sums exceeds its threshold under signal, exact for a Gaussian phase jitter._ 
```C++
double dp_det_ratio_pd (
    int n,
    double pfa,
    double gamma,
    double phase_var
) 
```



Each term is `z = A d e^{j theta} + noise`, `|d| = 1`, the noise complex Gaussian; `gamma` is `A^2 / E|noise|^2` and `phase_var` the jitter `E[theta^2]`, Gaussian and independent from term to term. With `r` the threshold det\_ratio\_threshold() gives for (`n`, `pfa`), `R > r` is `W = sum((1 - r) I^2 - (1 + r) Q^2) > 0`, a sum of independent terms. Its characteristic function is one term's to the power `n`, and the probability is its inversion (Gil-Pelaez): a quadrature over the jitter at +/-8 sigma and Simpson's rule on the frequency axis, in real arithmetic. At `gamma` 0 it is the false-alarm rate, `pfa`.


The frequency step is scaled to the integrand's oscillation, `w = |E W| / sd(W)` a unit of the scaled axis (about `sqrt(n gamma / 2)`), at 32 points a period and never under 400 panel pairs. The axis ends at 40, or where a bound on what is left is under 1e-16. Two regions:
* **w up to about 9.8e3** (at most 10^6 panel pairs; at n 2, gamma up to about 10^7.95): the quadrature's value, within 5e-9 from n 34 on, at a jitter up to 0.5 rad^2. A shorter block's integrand has not died away at 40, and jitter makes it longer. Without jitter the value is off by up to 1e-10 at n 13, 2e-7 at n 8, 2.3e-5 at n 5, 1e-3 at n 3 and 0.06 at n 1 (worst at a small `pfa`); with it, by up to 2.5e-5 at n 13 and 4.3e-4 at n 8 ([#4341](https://github.com/doppler-dsp/doppler/issues/4341)). Near the top of this region one call takes about 0.13 s, so det\_ratio\_block\_len()'s few dozen calls take seconds there, against microseconds at a lock's design point.
* **Past it**: the limit, 1 when `E W > 0` and 0 when it is below, not exact but bounded. Chebyshev on W puts the other side's probability under `Var W / (E W)^2 = 1 / w^2`; the cap is set where `w` reaches about 9.8e3 (32 points a period over the axis's 40 sd at 10^6 panel pairs), so the bound is 1.04e-8 at the boundary and smaller beyond, and the two regions meet within it (test\_detection\_core.c). `E W < 0`, the 0 side, occurs at any gamma once `exp(-2 phase_var) < r (1 + 1/gamma)` (a term's mean is `A^2 exp(-2 phase_var) - r (A^2 + 2)`). Returning 0 there is correct by the same Chebyshev bound: `P(W > 0) <= 1 / w^2`, at most 1.04e-8 in this region. (Over n 2 to 10^7, gamma 10^-3 to 10^12 and phase\_var 10^-4 to 30 rad^2 the largest `w` on that side is 4.4, searched with this function's own mean and variance: `|E W|` is then at most about `r` times the terms' spread, and `r` shrinks as `1/sqrt(n)`.)




A Gaussian for the ratio (the delta method) is optimistic in the lower tail, where a detection probability near 1 is read: at `gamma` 2.397 and 4.40 deg it gives 0.992 at n = 31, where this gives 0.982, and the measurement 0.982 (test\_detection\_core.c's ratio section).




**Parameters:**


* `n` Terms in the block (&gt;= 1). 
* `pfa` The false-alarm rate the threshold is for, in (0, 1). 
* `gamma` Signal-to-noise ratio a term, linear, &gt;= 0. 
* `phase_var` Phase jitter, rad^2, &gt;= 0. 



**Returns:**

The detection probability; NaN on invalid input.



```C++
>>> import math
>>> from doppler.detection import det_ratio_pd
>>> s2 = math.radians(4.40) ** 2
>>> round(det_ratio_pd(31, 1e-3, 2.397, s2), 3)
0.982
>>> round(det_ratio_pd(34, 1e-3, 2.397, s2), 3)
0.992
>>> round(det_ratio_pd(31, 1e-3, 0.0, 0.0), 6)  # noise alone: the pfa
0.001
```
 


        

<hr>



### function dp\_det\_ratio\_threshold 

_The threshold on a block's ratio of sums_ `R = sum(I^2 - Q^2) / sum(I^2 + Q^2)` _at a false-alarm rate, exact on noise._
```C++
double dp_det_ratio_threshold (
    double pfa,
    int n
) 
```



On noise alone (I, Q independent zero-mean Gaussians of one variance) `(R + 1)/2` is exactly `Beta(n/2, n/2)`: the block's own total power is the noise reference, so no noise estimate enters. `R > r` is `X/Y > (1 + r)/(1 - r)` with `X = sum(I^2)` and `Y = sum(Q^2)` chi-square on `n` degrees each, so `r = (g - 1)/(g + 1)` with `g = det_threshold_f(pfa,
n)`. It is the lock statistic of an NDA BPSK carrier loop (I and Q of a squared-out phase) and of a symbol lock on the same form.




**Parameters:**


* `pfa` The false-alarm rate a block, in (0, 1). 
* `n` Terms in the block (&gt;= 1). 



**Returns:**

The threshold on R, in (-1, 1): positive for `pfa` under 1/2 (the F point is above 1), 0 at 1/2, negative above it; NaN on invalid input. A lock wants `pfa` well under 1/2.



```C++
>>> from doppler.detection import det_ratio_threshold
>>> round(det_ratio_threshold(1e-3, 31), 3)
0.518
>>> round(det_ratio_threshold(1e-3, 34), 3)
0.498
```
 


        

<hr>



### function dp\_det\_size\_onmid 

_Size a two-sample (on-time and mid) block lock._ 
```C++
dp_det_onmid_t dp_det_size_onmid (
    double mean,
    double var,
    double pfa,
    double pd,
    double budget
) 
```



Sizes the block with dp\_det\_dwell\_gauss(mean, var, pd, pfa), the threshold with dp\_det\_threshold\_gauss(mean, pd, pfa), and the verify counts with dp\_det\_verify\_count(pfa, budget) (up) and dp\_det\_verify\_count(1 - pd, budget) (down). The caller supplies the measured moments of its own statistic; `var` is the H0 long-run variance S(0) = Σₖ γₖ, not the per-symbol variance γ0, because the block mean's variance is the sum of every lag's covariance. For the half-symbol-overlap rectangle only lag 1 is non-zero, so S(0) = γ0 + 2γ1 there; a pulse with more overlap (RRC has γ2 != 0) needs the full sum.




**Parameters:**


* `mean` H1 mean of the per-symbol statistic at the operating point. 
* `var` H0 long-run variance S(0) = Σₖ γₖ of the block mean's sum (the per-symbol variance plus twice each lag's covariance). Deviation: on strongly anti-correlated terms (RRC 0.35) the sizer understates Pfa at small B: 1.39e-3 at B = 33 against 1e-3. The cause is the finite-block variance and a tail heavier than Gaussian, and the split is not measured here (#3571). 
* `pfa` Per-block false-alarm target, in (0, 1). 
* `pd` Per-block detection target, in (pfa, 1). 
* `budget` Per-decision false-transition budget, in (0, 1). 



**Returns:**

The sizing. A refusal returns avgs == 0, the same as the other sizers: a refused operating point is never given a plausible block. Refused for a mean or variance that is not positive, a pfa or pd outside its range, a budget outside (0, 1), or a block below one look.



```C++
>>> from doppler.detection import det_size_onmid
>>> z = det_size_onmid(0.462, 0.914, 1e-3, 0.99, 1e-6)
>>> z.avgs, (z.n_up, z.n_down)
(126, (2, 3))
>>> det_size_onmid(0.0, 0.914, 1e-3, 0.99, 1e-6).avgs
0
```
 


        

<hr>



### function dp\_det\_snr 

_Minimum per-sample amplitude SNR achieving Pd &gt;= pd\_min._ 
```C++
double dp_det_snr (
    int dwell,
    double pd_min,
    double pfa
) 
```



Binary search over SNR in &#91;0, hi&#93; where hi is doubled from 1.0 until det\_pd(hi, dwell, threshold) &gt;= pd\_min. 64 bisection iterations yield ~1e-19 relative precision on the final interval.




**Parameters:**


* `dwell` Coherent integration depth; must be &gt;= 1. 
* `pd_min` Required detection probability, in (0, 1). 
* `pfa` False-alarm probability, in (0, 1); used to derive eta. 



**Returns:**

Minimum amplitude SNR &gt;= 0; NaN if either probability is outside (0, 1).



```C++
>>> from doppler.detection import det_snr, det_pd, det_threshold
>>> snr = det_snr(dwell=8, pd_min=0.9, pfa=1e-6)
>>> round(snr, 3)
1.613
>>> pd = det_pd(snr=snr, dwell=8, threshold=det_threshold(pfa=1e-6))
>>> abs(pd - 0.9) < 1e-9   # det_snr inverts det_pd, to tolerance
True
```
 


        

<hr>



### function dp\_det\_snr\_power 

_Minimum per-sample power SNR achieving Pd &gt;= pd\_min._ 
```C++
double dp_det_snr_power (
    int dwell,
    double pd_min,
    double pfa
) 
```





**Parameters:**


* `dwell` Coherent integration depth; must be &gt;= 1. 
* `pd_min` Required detection probability, in (0, 1). 
* `pfa` False-alarm probability, in (0, 1). 



**Returns:**

Minimum power SNR &gt;= 0; NaN if either probability is outside (0, 1).



```C++
>>> from doppler.detection import (det_snr_power, det_pd_power,
...                                det_threshold_power)
>>> sp = det_snr_power(dwell=8, pd_min=0.9, pfa=1e-6)
>>> round(sp, 4)
2.6017
>>> pd = det_pd_power(snr_power=sp, dwell=8,
...                   power_threshold=det_threshold_power(pfa=1e-6))
>>> abs(pd - 0.9) < 1e-9   # det_snr_power inverts det_pd_power
True
```
 


        

<hr>



### function dp\_det\_snr\_to\_cn0 

_The C/N0, dB-Hz, of a per-sample amplitude SNR at a sample rate: the inverse of_ [_**dp\_det\_cn0\_to\_snr()**_](detection__core_8h.md#function-dp_det_cn0_to_snr) _._
```C++
double dp_det_snr_to_cn0 (
    double snr,
    double fs
) 
```





**Parameters:**


* `snr` Per-sample amplitude SNR (linear, &gt; 0). 
* `fs` Sample rate, Hz. 



**Returns:**

20 log10(snr) + 10 log10(fs).



```C++
>>> from doppler.detection import det_snr_to_cn0
>>> round(det_snr_to_cn0(snr=1.0, fs=1e6), 12)
60.0
```
 


        

<hr>



### function dp\_det\_threshold 

_Threshold eta for a given false-alarm probability._ 
```C++
double dp_det_threshold (
    double pfa
) 
```



Exact closed-form inversion of Pfa = exp(-eta^2/2):


eta = sqrt(-2 \* ln(pfa))


The threshold is independent of dwell and SNR; it depends only on the desired Pfa.




**Parameters:**


* `pfa` Desired false-alarm probability, in (0, 1). 



**Returns:**

Threshold eta &gt; 0; NaN for `pfa` outside (0, 1).



```C++
>>> from doppler.detection import det_threshold
>>> round(det_threshold(pfa=1e-6), 4)
5.2565
```
 


        

<hr>



### function dp\_det\_threshold\_f 

_Upper quantile of F(n, n) — the exact H0 law for a ratio test whose noise reference is estimated from as many samples as the signal sum._ 
```C++
double dp_det_threshold_f (
    double pfa,
    int n
) 
```



A chi-square threshold (det\_threshold\_noncoherent) prices a statistic normalised by a KNOWN noise power. When the noise power is instead estimated from n same-burst samples (the BurstDespreader lock test: sum Re^2 against sum Im^2), the ratio's tail fattens to F(n, n) and the chi-square gate realizes tens of times the priced pfa (41x at n = 16, pfa = 1e-3). This helper returns the exact gate: P(chi2\_n / chi2\_n &gt; g) = I\_{1/(1+g)}(n/2, n/2) = pfa, solved on the regularized incomplete beta — valid for every n &gt;= 1, odd included. As n grows the estimate hardens and g approaches the known-noise value. Threshold a BurstDespreader as `lock_stat > sqrt(stat_n * det_threshold_f(pfa, stat_n))`.




**Parameters:**


* `pfa` Tail probability budget, in (0, 1). 
* `n` Degrees of freedom on each side (&gt;= 1). 



**Returns:**

The F(n, n) upper-pfa quantile; NaN on invalid input.



```C++
>>> from doppler.detection import det_threshold_f
>>> round(det_threshold_f(1e-3, 2), 6)  # exact: (1 - pfa)/pfa
999.0
>>> round(det_threshold_f(1e-3, 4), 4)
53.4358
>>> round(det_threshold_f(1e-3, 64), 4)  # hardens toward known-noise
2.1931
```
 


        

<hr>



### function dp\_det\_threshold\_f\_dof 

_Threshold for a power over a noise floor ESTIMATED from other cells: the upper-pfa quantile of F(d1, d2)._ 
```C++
double dp_det_threshold_f_dof (
    double pfa,
    int d1,
    int d2
) 
```



The statistic is a ratio of means: a test power of `d1` degrees of freedom over a floor averaged from reference cells holding `d2` in all. A complex cell counts 2, a real one 1. For one complex cell against the mean of N others, `d1 = 2` and `d2 = 2 N`; for K of them summed against a floor of the same N lags, `d1 = 2 K` and `d2 = 2 K N`, with the test sum divided by K. The reference cells must be independent of the test cell and of each other, and hold noise alone.


det\_threshold\_noncoherent() prices the same power over a KNOWN floor. With the floor estimated the tail is heavier, and that gate delivers more false alarms than it is asked for: at 1e-6, one real cell against 26 needs a power ratio of 40.3, not 23.9. As `d2` grows the two agree. `det_threshold_f(pfa, n)` is `det_threshold_f_dof(pfa, n, n)`.




**Parameters:**


* `pfa` Tail probability of ONE test, in (0, 1); for the largest of many cells pass det\_pfa\_cell() of the whole search's. 
* `d1` Degrees of freedom of the test power (&gt;= 1). 
* `d2` Degrees of freedom of the floor (&gt;= 1). 



**Returns:**

The threshold on the ratio of means; NaN on invalid input.



```C++
>>> from doppler.detection import det_threshold_f_dof
>>> round(det_threshold_f_dof(1e-3, 2, 2), 6)  # exact: (1 - pfa)/pfa
999.0
>>> round(det_threshold_f_dof(1e-6, 1, 26), 1)
40.3
>>> round(det_threshold_f_dof(1e-6, 1, 1000000), 1)  # the floor known
23.9
```
 


        

<hr>



### function dp\_det\_threshold\_gauss 

_Declare threshold for a Gaussian statistic sized by det\_dwell\_gauss._ 
```C++
double dp_det_threshold_gauss (
    double mean,
    double pd,
    double pfa
) 
```



The crossover point that meets both budgets at once, in the statistic's own units:


`thresh = Q_inv(pfa) * mean / (Q_inv(pfa) - Q_inv(pd))`


Independent of the variance and of the look count  those set how many looks are needed to reach this point, not where it is.




**Parameters:**


* `mean` H1 mean of one look, &gt; 0. 
* `pd` Required detection probability, in (0, 1). 
* `pfa` Allowed false-alarm probability, in (0, 1) and below `pd`. 



**Returns:**

Threshold in the statistic's units; NaN on invalid input.



```C++
>>> from doppler.detection import det_threshold_gauss
>>> round(det_threshold_gauss(mean=0.4, pd=0.99, pfa=1e-5), 4)
0.2588
>>> round(det_threshold_gauss(mean=0.8, pd=0.99, pfa=1e-5), 4)  # scales
0.5176
```
 


        

<hr>



### function dp\_det\_threshold\_noncoherent 

_CFAR threshold eta\_nc for a non-coherent detector of n\_noncoh looks._ 
```C++
double dp_det_threshold_noncoherent (
    double pfa,
    int n_noncoh
) 
```



Solves marcum\_q(n\_noncoh, 0, eta\_nc) = pfa (the order-M central tail, monotone decreasing in eta\_nc) by bisection. For n\_noncoh = 1 this is the exact closed form sqrt(-2 ln pfa) (== det\_threshold).




**Parameters:**


* `pfa` Per-test false-alarm probability in (0, 1). 
* `n_noncoh` Number of non-coherent looks; must be &gt;= 1. 



**Returns:**

Threshold eta\_nc on the normalized statistic R; NaN for `pfa` outside (0, 1).



```C++
>>> from doppler.detection import det_threshold_noncoherent
>>> from doppler.detection import det_threshold
>>> round(det_threshold_noncoherent(pfa=1e-3, n_noncoh=4), 3)
5.111
>>> det_threshold_noncoherent(pfa=1e-6, n_noncoh=1) == det_threshold(
...     pfa=1e-6)
True
```
 


        

<hr>



### function dp\_det\_threshold\_power 

_Power threshold p from Pfa for the power detector._ 
```C++
double dp_det_threshold_power (
    double pfa
) 
```



Exact closed-form: P(Exponential(1) &gt; p) = exp(-p) = Pfa, so


p = -ln(Pfa)




**Parameters:**


* `pfa` Desired false-alarm probability, in (0, 1). 



**Returns:**

Threshold p &gt; 0; NaN for `pfa` outside (0, 1).



```C++
>>> from doppler.detection import det_threshold_power
>>> round(det_threshold_power(pfa=1e-6), 3)   # -ln(1e-6) = 6*ln(10)
13.816
```
 


        

<hr>



### function dp\_det\_transition\_tail 

_Tail of the decision-transition count in a block of_ `B` _decisions._
```C++
double dp_det_transition_tail (
    size_t B,
    double pe,
    uint32_t k,
    int model
) 
```



The hold counts N\_c, the number of adjacent decision pairs (B − 1 of them) whose decisions differ. Under DP\_DET\_TRANS\_GAP (constant truth, decisions with iid errors of probability `pe`) N\_c is computed exactly by a two-state dynamic programme over the error state, because the flips come in pairs and are not independent: this returns P(N\_c &gt;= k), the probability that a gap block would be counted as data (the false update). Under DP\_DET\_TRANS\_DATA (fair iid data) each adjacent pair differs with probability one half independently of the errors, so N\_c is Binomial(B − 1, 1/2) and this returns P(N\_c &lt; k), the probability that a data block would be held (the miss).




**Parameters:**


* `B` Decisions in the block, 2 to 4096. 
* `pe` Decision error probability, in from 0 to 1 inclusive. 
* `k` Transition threshold, in from 0 to B − 1 inclusive. 
* `model` DP\_DET\_TRANS\_GAP or DP\_DET\_TRANS\_DATA. 



**Returns:**

The tail probability in from 0 to 1 inclusive, or -1 for an argument out of range.



```C++
>>> from doppler.detection import det_transition_tail
>>> f"{det_transition_tail(126, 0.019, 19, 0):.2e}"
'8.46e-05'
>>> det_transition_tail(126, 0.019, 200, 0)
-1.0
```
 


        

<hr>



### function dp\_det\_transition\_threshold 

_Smallest transition threshold meeting a false-update target._ 
```C++
int dp_det_transition_threshold (
    size_t B,
    double pe,
    double target,
    uint32_t * k_out,
    double * miss
) 
```



Returns the smallest k with P(N\_c &gt;= k) &lt;= target under the gap model AND P(N\_c &lt; k) &lt;= target under the data model, so a data block is almost never held and a gap block almost never updates. If no k meets both, the function returns DP\_ERR\_INVALID and `miss` receives the smallest achievable max(gap tail, data miss), so the caller sees the shortfall.




**Parameters:**


* `B` Decisions in the block, 2 to 4096. 
* `pe` Decision error probability, in from 0 to 1 inclusive. 
* `target` Target probability, in (0, 1). 
* `k_out` Receives the smallest k meeting both sides on success (may be NULL on failure). 
* `miss` Receives max(gap tail, data miss) at the threshold on success, or the smallest achievable on failure (may be NULL). 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID.



```C++
>>> from doppler.detection import det_transition_threshold
>>> k, _miss = det_transition_threshold(126, 0.019, 5e-4)
>>> k
17
```
 


        

<hr>



### function dp\_det\_verify\_count 

_Verify count: consecutive looks needed to compound to a budget._ 
```C++
int dp_det_verify_count (
    double p_look,
    double p_target
) 
```



n consecutive independent looks at per-look probability p compound to ~p^n, so the smallest n with `p_look^n <= p_target` is `ceil(ln p_target / ln p_look)` (clamped to &gt;= 1).


That `~` is a BUDGET, and deliberately the conservative side of one: a consecutive-run detector's exact declare rate is `p^n (1-p)/(1-p^n)` ([**lockdet\_core.h**](lockdet__core_8h.md)), which is lower, so sizing on p^n over-provisions n rather than under. The gap is ~p  negligible where a detector is really sized, 10% at p = 0.1  so pick n here and predict what a caller will observe with [**dp\_det\_verify\_delay()**](detection__core_8h.md#function-dp_det_verify_delay).


One function serves both sides of a lock detector ([**lockdet\_core.h**](lockdet__core_8h.md)): the declare count from (per-look pfa, false-declare budget) and the drop count from (per-look miss rate 1 - pd, false-drop budget). Degenerate inputs resolve naturally: a target already met by one look returns 1; p\_look &gt;= 1 can never compound below a smaller target and returns INT\_MAX.




**Parameters:**


* `p_look` Per-look probability (pfa or 1 - pd), in &#91;0, 1&#93;. 
* `p_target` Compound probability budget, in (0, 1). 



**Returns:**

Smallest verify count n with p\_look^n &lt;= p\_target, saturating at INT\_MAX when n exceeds an int (when 1 - p\_look &lt; -ln(p\_target) / INT\_MAX); -1 for a probability outside its range.



```C++
>>> from doppler.detection import det_verify_count
>>> det_verify_count(1e-3, 1e-6)   # two 1e-3 looks reach 1e-6
2
>>> det_verify_count(1e-3, 1e-9)
3
>>> det_verify_count(0.5, 1e-3)    # drop side: pd = 0.5 per look
10
>>> det_verify_count(1e-3, 0.5)    # budget already met -> 1
1
```
 


        

<hr>



### function dp\_det\_verify\_delay 

_Expected looks until a run of n consecutive successes completes._ 
```C++
double dp_det_verify_delay (
    double p_look,
    int n
) 
```



The mean waiting time of the consecutive-run process a lockdet verify counter implements: at per-look success probability p, the first run of n straight successes takes on average


`E[T]` = (1 - p^n) / (p^n \* (1 - p)) looks,


which is the declare latency bought by a verify count of n (multiply by the look period for time). Limits are handled exactly: p = 1 gives n (the run completes immediately), p = 0 gives infinity.




**Parameters:**


* `p_look` Per-look success probability (e.g. pd), in &#91;0, 1&#93;. 
* `n` Run length (the verify count); clamped to &gt;= 1. 



**Returns:**

Expected number of looks to the first length-n run; NaN for `p_look` outside &#91;0, 1&#93;.



```C++
>>> from doppler.detection import det_verify_delay
>>> det_verify_delay(1.0, 8)             # certain hits: exactly n
8.0
>>> round(det_verify_delay(0.5, 2), 6)   # 2 straight coin heads: 6
6.0
>>> round(det_verify_delay(0.9, 8), 1)
13.2
```
 


        

<hr>



### function dp\_marcum\_q 

_Marcum Q function Q\_M(a, b) for integer M &gt;= 1._ 
```C++
double dp_marcum_q (
    int m,
    double a,
    double b
) 
```



Probability that a Rice(a, sigma=1) random variable exceeds b. For M=1: Q\_1(a, b) = P(Rice(a,1) &gt; b). General integer M relates to the noncentral chi-squared CDF with 2M degrees of freedom.


Computed via the Poisson-weighted chi-squared series (exact for M=1):


Q\_M(a, b) = sum\_{k=0}^inf w\_k \* Q\_{M+k}(0, b)


where: w\_k = exp(-u) \* u^k/k! (u = a^2/2) Q\_n(0,b) = exp(-v) \* sum\_{j=0}^{n-1} v^j/j! (v = b^2/2)


Each iteration advances both the Poisson weight and the chi-sum in O(1) using the recurrences w\_{k+1} = w\_k \* u/(k+1) and Q\_{n+1}(0,b) = Q\_n(0,b) + exp(-v)\*v^n/n!.


The window is CENTRED on the Poisson mode k ~ u = a^2/2 and its half-width scales as 12\*sqrt(u+1) + 60 terms, so the term count grows with `a` rather than being the fixed ~60 this comment used to claim: about 60 terms at a = 0, but ~187 at a = 15. That scaling is the whole point  a Poisson(u) distribution's mass sits at k ~ u with spread ~sqrt(u), so a fixed window anchored at k = 0 misses it entirely once `a` is large, which is a real bug this code already carries a comment about (see marcum\_q.c). Total cost: O(sqrt(u) + M).


Special cases:
* a = 0: Q\_M(0, b) = exp(-b^2/2) \* sum\_{j=0}^{M-1} (b^2/2)^j/j!
* b &lt;= 0: Q\_M(a, b) = 1.0






**Parameters:**


* `m` Integration order; must be &gt;= 1. 
* `a` Non-centrality parameter (signal strength). a = 0 for H0. 
* `b` Threshold (same units as test\_stat). 



**Returns:**

Q\_M(a, b) in &#91;0, 1&#93;.



```C++
>>> from doppler.detection import marcum_q
>>> round(marcum_q(m=1, a=0.0, b=1.0), 5)  # P(Rayleigh>1) = exp(-.5)
0.60653
>>> round(marcum_q(m=1, a=0.0, b=2.0), 5)   # exp(-2)
0.13534
>>> round(marcum_q(m=2, a=0.0, b=2.0), 5)   # 3*exp(-2)
0.40601
>>> round(marcum_q(m=1, a=2.0, b=1.0), 5)   # signal present (a=2)
0.91811
```
 


        

<hr>
## Macro Definition Documentation





### define DP\_DET\_TRANS\_DATA 

```C++
#define DP_DET_TRANS_DATA `1`
```



Transition-count model: fair iid data (the data block's hold miss). 


        

<hr>



### define DP\_DET\_TRANS\_GAP 

```C++
#define DP_DET_TRANS_GAP `0`
```



Transition-count model: constant truth (the gap). 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/detection/detection_core.h`

