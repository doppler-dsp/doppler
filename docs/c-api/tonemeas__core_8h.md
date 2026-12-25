

# File tonemeas\_core.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**tonemeas**](dir_e0665d68cb2c2ff7feb28506d37a8bd1.md) **>** [**tonemeas\_core.h**](tonemeas__core_8h.md)

[Go to the source code of this file](tonemeas__core_8h_source.md)

_ToneMeasure — single-tone ADC/converter spectral measurement._ [More...](#detailed-description)

* `#include "doppler/clib_common.h"`
* `#include "doppler/jm_perf.h"`
* `#include "doppler/measure/measure_core.h"`
* `#include "doppler/psd/psd_core.h"`
* `#include "doppler/dp_complex.h"`
* `#include "doppler/fft/fft_core.h"`
* `#include "doppler/spectral/spectral_core.h"`
* `#include "doppler/acc_trace/acc_trace_core.h"`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_tonemeas\_state\_t**](structdp__tonemeas__state__t.md) <br>_ToneMeasure state: owned window, FFT plan and analysis scratch._  |






















## Public Functions

| Type | Name |
| ---: | :--- |
|  [**dp\_tone\_meas\_t**](structdp__tone__meas__t.md) | [**dp\_tonemeas\_analyze**](#function-dp_tonemeas_analyze) ([**dp\_tonemeas\_state\_t**](structdp__tonemeas__state__t.md) \* state, const float \* x, size\_t n\_in) <br>_Analyse a real capture into the single-tone metric bag._  |
|  [**dp\_tone\_meas\_t**](structdp__tone__meas__t.md) | [**dp\_tonemeas\_analyze\_complex**](#function-dp_tonemeas_analyze_complex) ([**dp\_tonemeas\_state\_t**](structdp__tonemeas__state__t.md) \* state, const float \_Complex \* x, size\_t n\_in) <br>_Analyse a complex baseband capture (two-sided spectrum)._  |
|  [**dp\_tonemeas\_state\_t**](structdp__tonemeas__state__t.md) \* | [**dp\_tonemeas\_create**](#function-dp_tonemeas_create) (size\_t n, double fs, size\_t n\_harmonics, double full\_scale, size\_t bits, double dynamic\_range\_db, size\_t dc\_guard) <br>_Create a ToneMeasure analyser (auto Kaiser window)._  |
|  void | [**dp\_tonemeas\_destroy**](#function-dp_tonemeas_destroy) ([**dp\_tonemeas\_state\_t**](structdp__tonemeas__state__t.md) \* state) <br>_Destroy a ToneMeasure analyser._  |
|  void | [**dp\_tonemeas\_reset**](#function-dp_tonemeas_reset) ([**dp\_tonemeas\_state\_t**](structdp__tonemeas__state__t.md) \* state) <br>_Reset the analyser (a no-op: it holds no state between calls)._  |
|  size\_t | [**dp\_tonemeas\_spectrum\_dbfs**](#function-dp_tonemeas_spectrum_dbfs) ([**dp\_tonemeas\_state\_t**](structdp__tonemeas__state__t.md) \* state, const float \* x, size\_t x\_len, float \* out, size\_t max\_out) <br>_DC-centred dBFS magnitude spectrum of a real capture (length nfft)._  |
|  size\_t | [**dp\_tonemeas\_spectrum\_dbfs\_max\_out**](#function-dp_tonemeas_spectrum_dbfs_max_out) ([**dp\_tonemeas\_state\_t**](structdp__tonemeas__state__t.md) \* state) <br>_Capacity of the_ [_**dp\_tonemeas\_spectrum\_dbfs()**_](tonemeas__core_8h.md#function-dp_tonemeas_spectrum_dbfs) _output buffer._ |
|  [**dp\_time\_stats\_t**](structdp__time__stats__t.md) | [**dp\_tonemeas\_time\_stats**](#function-dp_tonemeas_time_stats) ([**dp\_tonemeas\_state\_t**](structdp__tonemeas__state__t.md) \* state, const float \* x, size\_t n\_in) <br>_Time-domain statistics of a real capture._  |




























## Detailed Description


Owns a window + zero-padded FFT and analyses one time-domain capture (real or complex) into the full single-tone metric bag ([**dp\_tone\_meas\_t**](structdp__tone__meas__t.md)). Each component's power is integrated over its window MAIN LOBE and the noise sum excludes the leakage bins around DC, the fundamental and each harmonic — the IEEE Std 1241 method — so a full-scale tone reads ~0 dBFS regardless of where it lands between FFT bins.


Lifecycle: create -&gt; `[analyze / analyze_complex / time_stats]*` -&gt; destroy



```C++
// 16-bit ADC: window auto-picked for ~100 dB dynamic range.
dp_tonemeas_state_t *m = dp_tonemeas_create(8192, 1.0, 8, 1.0, 16, 0.0, 0);
dp_tone_meas_t r = dp_tonemeas_analyze(m, capture, 8192);  // r.enob, r.sfdr_dbc...
dp_tonemeas_destroy(m);
```
 


    
## Public Functions Documentation




### function dp\_tonemeas\_analyze 

_Analyse a real capture into the single-tone metric bag._ 
```C++
dp_tone_meas_t dp_tonemeas_analyze (
    dp_tonemeas_state_t * state,
    const float * x,
    size_t n_in
) 
```



The capture is cut into floor(`n_in` / n) non-overlapping frames of n samples (a trailing partial frame is ignored); their windowed power spectra are averaged and folded one-sided over `[0, fs/2]`. 0 dBFS is a sine of peak amplitude full\_scale. The fundamental is the strongest bin outside the DC guard; frequencies are in Hz.




**Parameters:**


* `state` The analyser. Its scratch is overwritten. 
* `x` Real time-domain capture, `n_in` samples. 
* `n_in` Number of samples in `x`; at least n for a result. 



**Returns:**

The metric record (by value). All fields are zero when `n_in` holds no full frame of n samples.



```C++
>>> from doppler.measure import ToneMeasure
>>> import numpy as np
>>> n, t = 4096, np.arange(4096)
>>> # full-scale tone at 300 cycles + a 2nd harmonic 40 dB down
>>> x = (np.cos(2*np.pi*300*t/n)
...      + 0.01*np.cos(2*np.pi*600*t/n)).astype(np.float32)
>>> r = ToneMeasure(n=n, fs=1.0).analyze(x)
>>> type(r).__name__
'ToneMetrics'
>>> abs(r.fund_dbfs) < 0.1, round(r.thd, 1)  # 0 dBFS tone, THD -40
(True, -40.0)
```
 


        

<hr>



### function dp\_tonemeas\_analyze\_complex 

_Analyse a complex baseband capture (two-sided spectrum)._ 
```C++
dp_tone_meas_t dp_tonemeas_analyze_complex (
    dp_tonemeas_state_t * state,
    const float _Complex * x,
    size_t n_in
) 
```



As [**dp\_tonemeas\_analyze()**](tonemeas__core_8h.md#function-dp_tonemeas_analyze), but over the DC-centred two-sided band `[-fs/2, fs/2)`: harmonics wrap rather than reflect, frequencies may be negative, and 0 dBFS is a complex exponential of amplitude full\_scale.




**Parameters:**


* `state` The analyser. Its scratch is overwritten. 
* `x` Complex baseband capture, `n_in` samples. 
* `n_in` Number of samples in `x`; at least n for a result. 



**Returns:**

The metric record (by value). All fields are zero when `n_in` holds no full frame of n samples.



```C++
>>> from doppler.measure import ToneMeasure
>>> import numpy as np
>>> i = np.arange(4096)
>>> x = np.exp(2j*np.pi*137*i/4096).astype(np.complex64)
>>> r = ToneMeasure(n=4096, fs=1.0).analyze_complex(x)
>>> round(r.fund_freq, 4), abs(r.fund_dbfs) < 0.2
(0.0334, True)
```
 


        

<hr>



### function dp\_tonemeas\_create 

_Create a ToneMeasure analyser (auto Kaiser window)._ 
```C++
dp_tonemeas_state_t * dp_tonemeas_create (
    size_t n,
    double fs,
    size_t n_harmonics,
    double full_scale,
    size_t bits,
    double dynamic_range_db,
    size_t dc_guard
) 
```



The window is always Kaiser; its shape is chosen automatically so the sidelobes sit below the requested dynamic range (see dp\_measure\_resolve\_dr()), keeping the resolution bandwidth as fine as `n` allows. The realised RBW is reported back in every result ([**dp\_tone\_meas\_t::rbw\_hz**](structdp__tone__meas__t.md#variable-rbw_hz)).




**Parameters:**


* `n` Capture/frame length (&gt;= 2). 
* `fs` Sample rate (Hz, &gt; 0). 
* `n_harmonics` Harmonics to track (k = 2..n\_harmonics). Its n\_harmonics + 1 bin slots are allocated here, so a count whose slots do not fit in memory is refused here, not at analysis. 
* `full_scale` Amplitude that equals 0 dBFS (&gt; 0). Ignored if bits &gt; 0. 
* `bits` ADC depth: bits&gt;0 sets the 0-dBFS reference to 2^(bits-1) and, unless overridden, the dynamic-range target (6.02\*bits + 1.76 + headroom). 
* `dynamic_range_db` Explicit sidelobe/dynamic-range target (dB); used when &gt; 0, else derived from `bits` (or a deep default when both are 0). 
* `dc_guard` Extra bins excluded beyond L around DC. 



**Returns:**

Heap state, or NULL on bad args / allocation failure, including an `n_harmonics` too large to hold. 




**Note:**

Caller must [**dp\_tonemeas\_destroy()**](tonemeas__core_8h.md#function-dp_tonemeas_destroy) when done. 





        

<hr>



### function dp\_tonemeas\_destroy 

_Destroy a ToneMeasure analyser._ 
```C++
void dp_tonemeas_destroy (
    dp_tonemeas_state_t * state
) 
```





**Parameters:**


* `state` May be NULL. 




        

<hr>



### function dp\_tonemeas\_reset 

_Reset the analyser (a no-op: it holds no state between calls)._ 
```C++
void dp_tonemeas_reset (
    dp_tonemeas_state_t * state
) 
```



Every analyze() / analyze\_complex() / time\_stats() / spectrum\_dbfs() call re-windows and re-transforms its own capture from scratch, so there is nothing carried between calls to clear. The method exists only so ToneMeasure honours the same reset() contract as every other doppler object, letting a generic pipeline reset each stage uniformly.




**Parameters:**


* `state` The analyser (left unchanged).


```C++
>>> from doppler.measure import ToneMeasure
>>> m = ToneMeasure(n=4096, fs=1.0)
>>> m.reset()            # stateless: provided only for API uniformity
>>> m.reset() is None    # returns nothing; safe to call anytime
True
```
 


        

<hr>



### function dp\_tonemeas\_spectrum\_dbfs 

_DC-centred dBFS magnitude spectrum of a real capture (length nfft)._ 
```C++
size_t dp_tonemeas_spectrum_dbfs (
    dp_tonemeas_state_t * state,
    const float * x,
    size_t x_len,
    float * out,
    size_t max_out
) 
```



The windowed, zero-padded magnitude spectrum behind the metrics, laid out DC-centred (fftshifted) and normalised to dBFS so it drops straight under an analyzer trace. Use it to eyeball where the fundamental, harmonics and spurs that analyze() quantifies actually sit.




**Parameters:**


* `state` The analyser. 
* `x` Real time-domain capture (length `x_len`). 
* `x_len` Number of input samples. 
* `out` Destination buffer (length &gt;= `max_out`). 
* `max_out` Capacity of `out` (== nfft); output is truncated to it. 



**Returns:**

Number of values written, `min(nfft, max_out)`, or 0 when `x_len` holds no full frame of n samples; from Python, the DC-centred dBFS magnitude spectrum, one value per FFT bin.



```C++
>>> from doppler.measure import ToneMeasure
>>> import numpy as np
>>> t = np.arange(4096)
>>> x = np.cos(2*np.pi*300*t/4096).astype(np.float32)  # full-scale
>>> s = ToneMeasure(n=4096, fs=1.0).spectrum_dbfs(x)  # DC-centred dBFS
>>> s.shape                     # zero-padded to next power of two
(8192,)
>>> round(float(s.max()), 1)   # two real images, ~6 dB each
-6.0
```
 


        

<hr>



### function dp\_tonemeas\_spectrum\_dbfs\_max\_out 

_Capacity of the_ [_**dp\_tonemeas\_spectrum\_dbfs()**_](tonemeas__core_8h.md#function-dp_tonemeas_spectrum_dbfs) _output buffer._
```C++
size_t dp_tonemeas_spectrum_dbfs_max_out (
    dp_tonemeas_state_t * state
) 
```





**Parameters:**


* `state` The analyser. 



**Returns:**

nfft, the zero-padded transform length (bins). 





        

<hr>



### function dp\_tonemeas\_time\_stats 

_Time-domain statistics of a real capture._ 
```C++
dp_time_stats_t dp_tonemeas_time_stats (
    dp_tonemeas_state_t * state,
    const float * x,
    size_t n_in
) 
```



Uses every sample of `x` (no framing). `rms` includes DC; `peak` and the crest factor are AC-coupled (the mean is removed first), and `papr_db` equals `crest_db`. `fs_util_pct` is the largest \|x\| as a percentage of the 0-dBFS amplitude. Crest is 0 dB for a constant or empty capture.




**Parameters:**


* `state` The analyser (only its full-scale reference is read). 
* `x` Real capture, `n_in` samples. 
* `n_in` Number of samples in `x`; 0 gives an all-zero record. 



**Returns:**

The statistics record (by value).



```C++
>>> from doppler.measure import ToneMeasure
>>> import numpy as np
>>> t = np.arange(4096)
>>> x = (0.8*np.cos(2*np.pi*50*t/4096)).astype(np.float32)
>>> ts = ToneMeasure(n=4096, fs=1.0).time_stats(x)
>>> round(ts.crest_db, 2), round(ts.fs_util_pct, 0)  # crest ~3.01 dB
(3.01, 80.0)
```
 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/tonemeas/tonemeas_core.h`

