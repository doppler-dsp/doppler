

# File measure\_core.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**measure**](dir_0caaff9683efc5ec33140a5572570268.md) **>** [**measure\_core.h**](measure__core_8h.md)

[Go to the source code of this file](measure__core_8h_source.md)

_Measure module — shared result structs and module-level helpers._ [More...](#detailed-description)

* `#include "doppler/clib_common.h"`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_loop\_bn\_t**](structdp__loop__bn__t.md) <br>_What_ [_**dp\_loop\_bn()**_](measure__core_8h.md#function-dp_loop_bn) _reads: one-sided Bn T, its 95% interval, and the quantities a reader needs to judge it._ |
| struct | [**dp\_loop\_bn\_twin\_t**](structdp__loop__bn__twin__t.md) <br>_What_ [_**dp\_loop\_bn\_twin()**_](measure__core_8h.md#function-dp_loop_bn_twin) _reads: one-sided Bn T from the timing difference of a noisy loop and a noiseless twin, its 95% interval, and the quantities a reader needs to judge it._ |
| struct | [**imd\_meas\_t**](structimd__meas__t.md) <br>_Two-tone intermodulation result (IMD2/IMD3/TOI)._  |
| struct | [**npr\_meas\_t**](structnpr__meas__t.md) <br>_Noise Power Ratio (notched-noise loading) result._  |
| struct | [**time\_stats\_t**](structtime__stats__t.md) <br>_Time-domain capture statistics (AC-coupled crest/PAPR)._  |
| struct | [**tone\_meas\_t**](structtone__meas__t.md) <br>_Single-tone dynamic-measurement bag._  |


## Public Types

| Type | Name |
| ---: | :--- |
| enum  | [**measure\_\_core\_8h\_1adf764cbdea00d65edcd07bb9953ad2b7**](#enum-measure__core_8h_1adf764cbdea00d65edcd07bb9953ad2b7)  <br>[_**dp\_loop\_bn\_t::status**_](structdp__loop__bn__t.md#variable-status) _._ |




















## Public Functions

| Type | Name |
| ---: | :--- |
|  double | [**dp\_coherent\_freq**](#function-dp_coherent_freq) (double fs, double f\_target, size\_t N) <br>_Nearest leakage-free coherent test frequency._  |
|  [**dp\_loop\_bn\_t**](structdp__loop__bn__t.md) | [**dp\_loop\_bn**](#function-dp_loop_bn) (const double \* x, const double \* y, size\_t records, size\_t n, size\_t L, size\_t transient) <br>_The delivered noise bandwidth Bn T of ANY tracking loop that can be driven and read._  |
|  [**dp\_loop\_bn\_twin\_t**](structdp__loop__bn__twin__t.md) | [**dp\_loop\_bn\_twin**](#function-dp_loop_bn_twin) (const double \* d, size\_t records, size\_t n, size\_t batch, const double \* w, size\_t w\_records, size\_t w\_n, size\_t w\_batch) <br>_The delivered noise bandwidth Bn T of any timing loop that locks, from a noisy loop and a noiseless twin run on the SAME data and start._  |
|  void | [**dp\_loop\_multisine**](#function-dp_loop_multisine) (double \* x, size\_t n, size\_t L, const double \* amp) <br>_Fill_ `x` _(n samples) with the L-periodic multisine of amplitude_`amp[k - 1]` _at bin k = 1 .. L/2 and Schroeder phases._ |
|  int | [**dp\_loop\_multisine\_phases**](#function-dp_loop_multisine_phases) (double \* phi, size\_t L, const double \* amp, const double \* power) <br>_The Schroeder phases_ [_**dp\_loop\_multisine()**_](measure__core_8h.md#function-dp_loop_multisine) _uses, so a caller can evaluate the same drive at other times (a continuous-time stimulus)._ |
|  size\_t | [**dp\_measure\_min\_samples**](#function-dp_measure_min_samples) (double fs, double target\_rbw, size\_t bits, double dynamic\_range\_db, int complex\_input) <br>_Samples needed to reach a target resolution bandwidth._  |
|  double | [**dp\_measure\_proc\_gain**](#function-dp_measure_proc_gain) (size\_t nfft) <br>_FFT processing gain in dB: 10\*log10(nfft / 2)._  |
|  size\_t | [**dp\_measure\_rec\_nfft**](#function-dp_measure_rec_nfft) (size\_t n, size\_t pad) <br>_Recommended zero-padded transform length: next\_pow\_two(n \* max(pad, 1))._  |


## Public Static Functions

| Type | Name |
| ---: | :--- |
|  double | [**measure\_dr\_from\_bits**](#function-measure_dr_from_bits) (size\_t bits) <br>_Default dynamic-range target (dB) implied by an ADC bit depth._  |
|  double | [**measure\_resolve\_dr**](#function-measure_resolve_dr) (double dynamic\_range\_db, size\_t bits) <br>_Resolve the dynamic-range target from the override/bits/default chain._  |

























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_LOOP\_BN\_DECADES**](measure__core_8h.md#define-dp_loop_bn_decades)  `6`<br>_Decades of bin index a result's shares are reported over (bins 1-9, 10-99, ..., 10^5 and up)._  |
| define  | [**DP\_LOOP\_BN\_TWIN\_BIAS\_80**](measure__core_8h.md#define-dp_loop_bn_twin_bias_80)  `0.006`<br>_The estimator's own bias at a batch of 80 / bn symbols: S\_d reads +0.6% high (+1.2% at 40 / bn), so_ `bn` _reads that much LOW. Measured from the exact batch-means expectation (_`validate_loop_enbw --kat` _); not corrected._ |
| define  | [**DP\_LOOP\_BN\_TWIN\_SYSTEMATIC**](measure__core_8h.md#define-dp_loop_bn_twin_systematic)  `0.016`<br>_The measured systematic of_ [_**dp\_loop\_bn\_twin()**_](measure__core_8h.md#function-dp_loop_bn_twin) _: the largest \|S\_d - truth\| / truth at the headline batch over the known-answer cases (_`validate_loop_enbw --kat` _, white and MA(1) input, delay 0 and 1). Add it to the statistical interval in quadrature; it is NOT in_`lo` _/_`hi` _._ |
| define  | [**MEASURE\_DR\_DEFAULT\_DB**](measure__core_8h.md#define-measure_dr_default_db)  `120.0`<br>_Dynamic-range target (dB) when neither_ `bits` _nor an explicit override is given (general DUT): deep enough for ~19-bit measurements. The fallback of measure\_resolve\_dr()._ |
| define  | [**MEASURE\_DR\_MARGIN\_DB**](measure__core_8h.md#define-measure_dr_margin_db)  `12.0`<br>_Sidelobe headroom (dB) below the ideal converter SNR._  |
| define  | [**MEASURE\_PAD**](measure__core_8h.md#define-measure_pad)  `2u`<br>_Zero-pad factor every measurement object hands its PSD core: nfft = next\_pow\_two(n \* MEASURE\_PAD), so a capture of n samples is transformed at no less than twice its own length._  |
| define  | [**MEASURE\_SPUR\_SIDELOBES**](measure__core_8h.md#define-measure_spur_sidelobes)  `1.0`<br>_Extra main-lobe widths excluded past the first null when searching for spurs (or, in IMDMeasure, for the second tone), so a component's near-in sidelobes are never mistaken for a spur._  |

## Detailed Description


The `doppler.measure` objects (ToneMeasure, …) each own a window + FFT and analyse a time-domain capture, returning one of these plain-C result bags by value. Every spectral metric integrates a component's power over its window MAIN LOBE (IEEE Std 1241) rather than reading a single peak bin, so the reading is independent of where the tone falls between FFT bins. 


    
## Public Types Documentation




### enum measure\_\_core\_8h\_1adf764cbdea00d65edcd07bb9953ad2b7 

[_**dp\_loop\_bn\_t::status**_](structdp__loop__bn__t.md#variable-status) _._
```C++
enum measure__core_8h_1adf764cbdea00d65edcd07bb9953ad2b7 {
    DP_LOOP_BN_OK = 0,
    DP_LOOP_BN_ARGS = 1,
    DP_LOOP_BN_SHORT = 2,
    DP_LOOP_BN_FEW = 3
};
```




<hr>
## Public Functions Documentation




### function dp\_coherent\_freq 

_Nearest leakage-free coherent test frequency._ 
```C++
double dp_coherent_freq (
    double fs,
    double f_target,
    size_t N
) 
```



Snaps `f_target` to `J * fs / N` where J is the nearest integer cycle count that is coprime with N — an integer number of cycles in the capture (no leakage) with J coprime to N (so quantisation-noise correlation is minimised).


J starts at round(f\_target \* N / fs), is clamped to `[1, N-1]`, then moved by the smallest distance that makes it coprime with N; on a tie the higher J wins.




**Parameters:**


* `fs` Sample rate (Hz, &gt; 0). 
* `f_target` Desired test frequency (Hz). 
* `N` Capture length (samples, &gt;= 2). 



**Returns:**

The coherent frequency J \* fs / N (Hz), or 0 if N &lt; 2 or fs &lt;= 0. 





        

<hr>



### function dp\_loop\_bn 

_The delivered noise bandwidth Bn T of ANY tracking loop that can be driven and read._ 
```C++
dp_loop_bn_t dp_loop_bn (
    const double * x,
    const double * y,
    size_t records,
    size_t n,
    size_t L,
    size_t transient
) 
```



The loop is driven by a timing modulation `x` (symbols) that is periodic in `L`, one period per segment, with energy at EVERY bin 1 .. L/2 (see [**dp\_loop\_multisine()**](measure__core_8h.md#function-dp_loop_multisine)), and its tracked timing `y` is read, `records` independent records of `n` samples each (`y[s * n + i]`; independent data and noise seeds). The first `transient` samples of each record are discarded (use 10 / bn); the rest is `M = (n - transient) / L` segments. The closed-loop transfer function is H = Y / X, and with H(0) = 1 (a type-2 loop; known, never estimated)  (the trapezoid on bins 0 .. L/2, bin L/2 at half weight: spectrally accurate for the smooth periodic \|H\|^2 of a discrete loop, where the rectangle rule misses by \|H(0)\|^2 / (2 L)). Per record the complex H\_s,k = Y\_s,k / X\_k is averaged over its segments; across records  is unbiased because the records are independent. The knowledge the caller keeps: the loop must be linear at the drive's amplitude (measure at A and 2A and compare), and `L` at least 10 / bn.


Reads nothing of the loop: a RateSync loop, a symbol synchronizer, a DLL or a simulated filter all go through the same arrays.




**Parameters:**


* `x` Drive, `n` samples, periodic in `L`. 
* `y` Readings, `records * n` samples. 
* `records` S, at least 3 (10 or more for a useful interval). 
* `n` Samples per record. 
* `L` Segment length, even, at least 8. 
* `transient` Samples discarded at the start of each record. 



**Returns:**

The result by value; `status` says whether `bn` is a number. 





        

<hr>



### function dp\_loop\_bn\_twin 

_The delivered noise bandwidth Bn T of any timing loop that locks, from a noisy loop and a noiseless twin run on the SAME data and start._ 
```C++
dp_loop_bn_twin_t dp_loop_bn_twin (
    const double * d,
    size_t records,
    size_t n,
    size_t batch,
    const double * w,
    size_t w_records,
    size_t w_n,
    size_t w_batch
) 
```



Run two identical loops, seeded identically (true timing and true rate, acquisition off), on the same data; one sees the noise, one does not. The pattern jitter is common to both and cancels in the difference `d = tau_noisy - tau_clean`. `records` independent records of `n` samples (symbols) each are read, `d[s * n + i]`; the caller has discarded the start-up transient (10 / bn). A linear loop has H(0) = 1, so the density of d at f = 0 is S\_d(0) = S\_w / K^2 (S\_w the detector noise, K the loop's gain) and its total variance is var(d) = (S\_w / K^2) 2 Bn T, hence  with NO K in it: a property of d's spectrum alone, the noise-bandwidth definition. S\_d(0) is the TWO-sided density at f = 0 per symbol, the long-run variance sum\_k gamma(k), estimated by batch means: per record, b times the sample variance of the means of its n / b batches (the record's batch-mean average removed, divisor batches - 1); var(d) is about the record mean, divisor n - 1. With the one-sided density the 1/2 would drop out. The interval is a leave-one-record-out jackknife of the ratio mean(var) / (2 mean(S)), t on `records - 1`.


`batch` is the batch length, `batch == 0` meaning n / 10 (ten batches a record: give n = 400 / bn symbols, so a batch is 40 / bn). It must be long against the loop's time constant 1 / bn: `plateau` says whether the estimate stopped moving between `batch / 2` and `batch`. When `w` is given (open-pair readings: the detector output of the noisy minus the noiseless loop, both OPEN, `w_records` records of `w_n` samples), S\_w(0) is estimated the same way (`w_batch`, 0: w\_n / 200; the detector noise is short-memory, use short batches) and `k_pair = sqrt (s_w / s_d)` is returned.


MEASURED PROPERTIES (run `validate_loop_enbw --kat`): on a known loop (the real loop filter, no detector, K = 0.8, white and MA(1) input, delay 0 and 1; 200 records of 3.2e6 symbols, batch 80 / bn) the estimate recovers the exact Bn T within DP\_LOOP\_BN\_TWIN\_SYSTEMATIC (1.6%), after the statistical interval; the estimator's own bias at that batch is DP\_LOOP\_BN\_TWIN\_BIAS\_80 LOW. Both are properties of the method, in addition to `lo`/`hi`. Two more: the twin assumes the noisy loop stays near the noiseless one (check `max |d|` against the detector's linear range) and, for K\_pair, that the detector noise has a flat spectrum over the loop's band.



```C++
#include <doppler/awgn/awgn_core.h>
#include <doppler/loop_filter/loop_filter_core.h>
#include <doppler/measure/measure_core.h>
#include <stdio.h>

// A known loop: the library's filter, detector gain 0.8, driven by white
// detector noise (the timing difference of a noisy loop and its twin is
// this loop's response to the noise alone). 20 records of 40,000 symbols.
int
main (void)
{
  enum { R = 20, N = 40000 };
  static double         d[R * N];
  static float _Complex g[N];
  dp_loop_filter_state_t lf = { 0 };
  dp_loop_filter_init (&lf, 0.02, 0.707, 1.0);
  for (int r = 0; r < R; r++)
    {
      dp_awgn_state_t *a = dp_awgn_create (100 + r, 1.0f);
      dp_awgn_generate (a, N, g, N);
      double phi = 0.0;
      lf.integ   = 0.0;
      for (int i = 0; i < N; i++)
        {
          phi += dp_loop_filter_step (&lf, (double)crealf (g[i]) - 0.8 * phi);
          d[(size_t)r * N + i] = phi;
        }
      dp_awgn_destroy (a);
    }
  // batch 0: n / 10 = 4000 symbols = 80 / bn
  dp_loop_bn_twin_t t = dp_loop_bn_twin (d, R, N, 0, NULL, 0, 0, 0);
  printf ("Bn T = %.5f [%.5f, %.5f], exact %.5f\n", t.bn, t.lo, t.hi,
          dp_loop_filter_delivered_bandwidth (0.02, 0.707, 0.8, 0.0));
  return t.status == DP_LOOP_BN_OK && t.bn > 0.0 ? 0 : 1;
}
```





**Parameters:**


* `d` Timing differences, `records * n` samples. 
* `records` At least 3 (about 100 or more for a few percent). 
* `n` Samples per record, at least 2 batches. 
* `batch` Batch length for d (0: n / 10). 
* `w` Open-pair detector differences, or NULL. 
* `w_records` Records of w (at least 3) when w is given. 
* `w_n` Samples per record of w. 
* `w_batch` Batch length for w (0: w\_n / 200). 



**Returns:**

The result by value; `status` says whether `bn` is a number. 





        

<hr>



### function dp\_loop\_multisine 

_Fill_ `x` _(n samples) with the L-periodic multisine of amplitude_`amp[k - 1]` _at bin k = 1 .. L/2 and Schroeder phases._
```C++
void dp_loop_multisine (
    double * x,
    size_t n,
    size_t L,
    const double * amp
) 
```



Phases phi\_k = -2 pi sum\_{j&lt;k} (k - j) p\_j, p\_j = A\_j^2 / sum A^2: a low crest factor. The Nyquist bin's phase is forced to 0 (a real cosine there is only cos(pi n)), its amplitude used as is. Writes nothing for a NULL, an odd or short `L`, or an all-zero `amp`.




**Parameters:**


* `x` Output, `n` samples. 
* `n` Samples to write (the period tiled). 
* `L` Period, even, at least 8. 
* `amp` Tone amplitudes, `L / 2` of them (bin k = 1 .. L/2). 




        

<hr>



### function dp\_loop\_multisine\_phases 

_The Schroeder phases_ [_**dp\_loop\_multisine()**_](measure__core_8h.md#function-dp_loop_multisine) _uses, so a caller can evaluate the same drive at other times (a continuous-time stimulus)._
```C++
int dp_loop_multisine_phases (
    double * phi,
    size_t L,
    const double * amp,
    const double * power
) 
```



`phi[0 .. L/2]` (bin 0 is zero), radians: bin k's cosine is `amp[k - 1] cos(2 pi k t / L + phi[k])`. The one home of the rule. Schroeder's low crest factor holds for the waveform whose tone powers are the weights the phases are built from: `power[k - 1]` when given (NULL: `amp[k - 1]^2`, the drive itself). A caller whose constraint is on the DERIVATIVE of the drive (a timing modulation applied as a clock-rate profile) passes the derivative's powers `(2 pi f_k amp[k - 1])^2`.




**Parameters:**


* `phi` Output, `L / 2 + 1` phases (bin 0 is zero). 
* `L` Period, even, at least 8. 
* `amp` Tone amplitudes, `L / 2` of them. 
* `power` Tone powers for the phase weights, `L / 2`, or NULL. 



**Returns:**

DP\_LOOP\_BN\_OK, or DP\_LOOP\_BN\_ARGS for a NULL, an odd or short `L`, or an all-zero `amp`. 





        

<hr>



### function dp\_measure\_min\_samples 

_Samples needed to reach a target resolution bandwidth._ 
```C++
size_t dp_measure_min_samples (
    double fs,
    double target_rbw,
    size_t bits,
    double dynamic_range_db,
    int complex_input
) 
```



Plans a capture for the same auto-Kaiser window the measurement objects use: the dynamic-range target (from `dynamic_range_db`, else `bits`) selects the Kaiser beta, whose ENBW (read from a PSD kernel at a reference length, so it is the analysers' own periodic window, #2053) sets the bins-per-RBW. RBW = ENBW \* fs / n, so n = ceil(ENBW \* fs / target\_rbw).




**Parameters:**


* `fs` Sample rate (Hz, &gt; 0). 
* `target_rbw` Desired resolution bandwidth (Hz). When &lt;= 0 it defaults to span/1000, where span = fs/2 for real captures and fs for complex (`complex_input`). 
* `bits` ADC depth: sets the dynamic-range target when no explicit override is given. 
* `dynamic_range_db` Explicit dynamic-range target (dB); used when &gt; 0. 
* `complex_input` Non-zero if the capture is complex (span = fs). 



**Returns:**

Required capture length, or 0 on bad args. 





        

<hr>



### function dp\_measure\_proc\_gain 

_FFT processing gain in dB: 10\*log10(nfft / 2)._ 
```C++
double dp_measure_proc_gain (
    size_t nfft
) 
```



How far a single bin's noise sits below the total noise power for an nfft-point transform of a real capture. A transform shorter than two bins has no gain to report (nfft = 1 would read -3 dB and nfft = 0 -inf), so it is refused with NaN, which no caller can mistake for a gain.




**Parameters:**


* `nfft` Transform length (bins), at least 2. 



**Returns:**

Processing gain (dB), or NaN when `nfft` &lt; 2. 





        

<hr>



### function dp\_measure\_rec\_nfft 

_Recommended zero-padded transform length: next\_pow\_two(n \* max(pad, 1))._ 
```C++
size_t dp_measure_rec_nfft (
    size_t n,
    size_t pad
) 
```



The same rule the measurement objects apply (with pad = [**MEASURE\_PAD**](measure__core_8h.md#define-measure_pad)), exposed so a caller can plan an FFT size before building an analyser.




**Parameters:**


* `n` Capture length (samples). 
* `pad` Zero-pad factor; 0 is treated as 1. 



**Returns:**

The smallest power of two &gt;= n \* pad (1 when n is 0). 





        

<hr>
## Public Static Functions Documentation




### function measure\_dr\_from\_bits 

_Default dynamic-range target (dB) implied by an ADC bit depth._ 
```C++
static inline double measure_dr_from_bits (
    size_t bits
) 
```



Ideal quantisation SNR is 6.02\*bits + 1.76 dB; add MEASURE\_DR\_MARGIN\_DB of headroom so the window's first sidelobe sits below the converter's own floor.




**Parameters:**


* `bits` ADC depth in bits (&gt; 0). 



**Returns:**

Dynamic-range / sidelobe-attenuation target in dB. 





        

<hr>



### function measure\_resolve\_dr 

_Resolve the dynamic-range target from the override/bits/default chain._ 
```C++
static inline double measure_resolve_dr (
    double dynamic_range_db,
    size_t bits
) 
```





**Parameters:**


* `dynamic_range_db` Explicit target (dB); used when &gt; 0. 
* `bits` ADC depth; used (via measure\_dr\_from\_bits) when the override is unset and bits &gt; 0. 



**Returns:**

Dynamic-range / sidelobe-attenuation target in dB. 





        

<hr>
## Macro Definition Documentation





### define DP\_LOOP\_BN\_DECADES 

_Decades of bin index a result's shares are reported over (bins 1-9, 10-99, ..., 10^5 and up)._ 
```C++
#define DP_LOOP_BN_DECADES `6`
```




<hr>



### define DP\_LOOP\_BN\_TWIN\_BIAS\_80 

_The estimator's own bias at a batch of 80 / bn symbols: S\_d reads +0.6% high (+1.2% at 40 / bn), so_ `bn` _reads that much LOW. Measured from the exact batch-means expectation (_`validate_loop_enbw --kat` _); not corrected._
```C++
#define DP_LOOP_BN_TWIN_BIAS_80 `0.006`
```




<hr>



### define DP\_LOOP\_BN\_TWIN\_SYSTEMATIC 

_The measured systematic of_ [_**dp\_loop\_bn\_twin()**_](measure__core_8h.md#function-dp_loop_bn_twin) _: the largest \|S\_d - truth\| / truth at the headline batch over the known-answer cases (_`validate_loop_enbw --kat` _, white and MA(1) input, delay 0 and 1). Add it to the statistical interval in quadrature; it is NOT in_`lo` _/_`hi` _._
```C++
#define DP_LOOP_BN_TWIN_SYSTEMATIC `0.016`
```




<hr>



### define MEASURE\_DR\_DEFAULT\_DB 

_Dynamic-range target (dB) when neither_ `bits` _nor an explicit override is given (general DUT): deep enough for ~19-bit measurements. The fallback of measure\_resolve\_dr()._
```C++
#define MEASURE_DR_DEFAULT_DB `120.0`
```




<hr>



### define MEASURE\_DR\_MARGIN\_DB 

_Sidelobe headroom (dB) below the ideal converter SNR._ 
```C++
#define MEASURE_DR_MARGIN_DB `12.0`
```



A B-bit ADC's spur/noise floor sits at -(6.02\*B+1.76) dBc, so measure\_dr\_from\_bits() targets sidelobes this much deeper to be sure window leakage stays under the floor being measured. 


        

<hr>



### define MEASURE\_PAD 

_Zero-pad factor every measurement object hands its PSD core: nfft = next\_pow\_two(n \* MEASURE\_PAD), so a capture of n samples is transformed at no less than twice its own length._ 
```C++
#define MEASURE_PAD `2u`
```




<hr>



### define MEASURE\_SPUR\_SIDELOBES 

_Extra main-lobe widths excluded past the first null when searching for spurs (or, in IMDMeasure, for the second tone), so a component's near-in sidelobes are never mistaken for a spur._ 
```C++
#define MEASURE_SPUR_SIDELOBES `1.0`
```




<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/measure/measure_core.h`

