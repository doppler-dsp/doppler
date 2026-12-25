

# File imdmeas\_core.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**imdmeas**](dir_2a8d4e9dde298cc63e616d81cd7ff06c.md) **>** [**imdmeas\_core.h**](imdmeas__core_8h.md)

[Go to the source code of this file](imdmeas__core_8h_source.md)

_IMDMeasure — two-tone intermodulation (IMD2/IMD3) and intercept._ [More...](#detailed-description)

* `#include "doppler/clib_common.h"`
* `#include "doppler/jm_perf.h"`
* `#include "doppler/measure/measure_core.h"`
* `#include "doppler/psd/psd_core.h"`
* `#include "doppler/dp_complex.h"`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_imdmeas\_state\_t**](structdp__imdmeas__state__t.md) <br>_IMDMeasure state: owned window, FFT plan and one-sided power scratch._  |






















## Public Functions

| Type | Name |
| ---: | :--- |
|  [**dp\_imd\_meas\_t**](structdp__imd__meas__t.md) | [**dp\_imdmeas\_analyze**](#function-dp_imdmeas_analyze) ([**dp\_imdmeas\_state\_t**](structdp__imdmeas__state__t.md) \* state, const float \* x, size\_t n\_in) <br>_Two-tone IMD/TOI of a real capture (finds the two strongest tones)._  |
|  [**dp\_imdmeas\_state\_t**](structdp__imdmeas__state__t.md) \* | [**dp\_imdmeas\_create**](#function-dp_imdmeas_create) (size\_t n, double fs, double full\_scale, size\_t bits, double dynamic\_range\_db) <br>_Create an IMDMeasure analyser (auto Kaiser window)._  |
|  void | [**dp\_imdmeas\_destroy**](#function-dp_imdmeas_destroy) ([**dp\_imdmeas\_state\_t**](structdp__imdmeas__state__t.md) \* state) <br>_Destroy an IMDMeasure analyser._  |
|  void | [**dp\_imdmeas\_reset**](#function-dp_imdmeas_reset) ([**dp\_imdmeas\_state\_t**](structdp__imdmeas__state__t.md) \* state) <br>_Reset the analyser (a no-op: each analyze() call is independent)._  |
|  size\_t | [**dp\_imdmeas\_spectrum\_dbfs**](#function-dp_imdmeas_spectrum_dbfs) ([**dp\_imdmeas\_state\_t**](structdp__imdmeas__state__t.md) \* state, const float \* x, size\_t x\_len, float \* out, size\_t max\_out) <br>_DC-centred dBFS magnitude spectrum of a capture (length nfft)._  |
|  size\_t | [**dp\_imdmeas\_spectrum\_dbfs\_max\_out**](#function-dp_imdmeas_spectrum_dbfs_max_out) ([**dp\_imdmeas\_state\_t**](structdp__imdmeas__state__t.md) \* state) <br>_Capacity (== nfft) of the spectrum\_dbfs output buffer._  |




























## Detailed Description


Drive two equal-amplitude tones f1&lt;f2; the analyser finds them as the two strongest lobes, integrates each fundamental and the intermodulation products (2f1-f2, 2f2-f1 for IMD3; f2-f1 for IMD2) over their window main lobes (folded into the analysed band), and reports the third/second-order intercepts.


Lifecycle: create -&gt; `[analyze]*` -&gt; destroy 


    
## Public Functions Documentation




### function dp\_imdmeas\_analyze 

_Two-tone IMD/TOI of a real capture (finds the two strongest tones)._ 
```C++
dp_imd_meas_t dp_imdmeas_analyze (
    dp_imdmeas_state_t * state,
    const float * x,
    size_t n_in
) 
```



Averages the Kaiser-windowed power spectrum over floor(n\_in / n) whole frames (a trailing partial frame is dropped), takes the two strongest bins more than spur\_guard\_bins from DC and from each other as f1 &lt; f2, and integrates each tone and the IM products 2f1-f2, 2f2-f1 and f2-f1 (folded into `[0, fs/2]`) over +/- lobe\_bins. `imd3_dbc` is the worse of the two third-order products; both IMD ratios are relative to the mean tone power. TOI = P\_tone + \|IMD3\|/2 and SOI = P\_tone + \|IMD2\| (dBFS).




**Parameters:**


* `state` The analyser. 
* `x` Real capture (float32), length `n_in`. 
* `n_in` Number of samples in `x`; at least n for a result. 



**Returns:**

the IMD metric record (by value; zeroed if no two tones are found or `n_in` &lt; n).



```C++
>>> from doppler.measure import IMDMeasure
>>> import numpy as np
>>> t = np.arange(4096)
>>> # two equal tones at 200 & 250 cycles, plus 3rd-order
>>> # products 40 dB down
>>> x = (np.cos(2*np.pi*200*t/4096) + np.cos(2*np.pi*250*t/4096)
...      + 0.01*np.cos(2*np.pi*150*t/4096)
...      + 0.01*np.cos(2*np.pi*300*t/4096)).astype(np.float32)
>>> r = IMDMeasure(n=4096, fs=1.0).analyze(x)
>>> round(r.f1, 4), round(r.f2, 4), round(r.imd3_dbc, 0)
(0.0488, 0.061, -40.0)
```
 


        

<hr>



### function dp\_imdmeas\_create 

_Create an IMDMeasure analyser (auto Kaiser window)._ 
```C++
dp_imdmeas_state_t * dp_imdmeas_create (
    size_t n,
    double fs,
    double full_scale,
    size_t bits,
    double dynamic_range_db
) 
```



The window is always Kaiser; its shape is auto-selected so the sidelobes sit below the requested dynamic range (see dp\_measure\_resolve\_dr()), keeping the resolution bandwidth as fine as `n` allows.




**Parameters:**


* `n` Capture/frame length (&gt;= 2). 
* `fs` Sample rate (Hz, &gt; 0). 
* `full_scale` Amplitude that equals 0 dBFS (&gt; 0). Ignored if bits &gt; 0. 
* `bits` ADC depth: bits&gt;0 sets the 0-dBFS reference to 2^(bits-1) and, unless overridden, the dynamic-range target. 
* `dynamic_range_db` Explicit sidelobe/dynamic-range target (dB); used when &gt; 0, else derived from `bits`. 



**Returns:**

Heap state, or NULL on bad args / allocation failure. 





        

<hr>



### function dp\_imdmeas\_destroy 

_Destroy an IMDMeasure analyser._ 
```C++
void dp_imdmeas_destroy (
    dp_imdmeas_state_t * state
) 
```





**Parameters:**


* `state` May be NULL. 




        

<hr>



### function dp\_imdmeas\_reset 

_Reset the analyser (a no-op: each analyze() call is independent)._ 
```C++
void dp_imdmeas_reset (
    dp_imdmeas_state_t * state
) 
```



Every analyze() / spectrum\_dbfs() call re-windows and re-transforms its own capture from scratch, so nothing is carried between calls to clear. The method exists only so IMDMeasure honours the same reset() contract as every other doppler object, letting a generic pipeline reset each stage uniformly.




**Parameters:**


* `state` The analyser (left unchanged).


```C++
>>> from doppler.measure import IMDMeasure
>>> m = IMDMeasure(n=4096, fs=1.0)
>>> m.reset()            # stateless: provided only for API uniformity
>>> m.reset() is None    # returns nothing; safe to call anytime
True
```
 


        

<hr>



### function dp\_imdmeas\_spectrum\_dbfs 

_DC-centred dBFS magnitude spectrum of a capture (length nfft)._ 
```C++
size_t dp_imdmeas_spectrum_dbfs (
    dp_imdmeas_state_t * state,
    const float * x,
    size_t x_len,
    float * out,
    size_t max_out
) 
```



The same windowed, zero-padded PSD the IMD metrics are read off, laid out DC-centred (fftshifted) and normalised to dBFS for an analyzer-display backdrop. Use it to see the two fundamentals and the intermodulation products that analyze() integrates.




**Parameters:**


* `state` The analyser. 
* `x` Real time-domain capture (length `x_len`); averaged over its whole n-sample frames like analyze(). 
* `x_len` Number of input samples. 
* `out` Destination buffer (length &gt;= `max_out`). 
* `max_out` Capacity of `out` (== nfft). 



**Returns:**

Number of bins written to `out:` min(nfft, `max_out`), or 0 when `x_len` &lt; n (no whole frame to transform).



```C++
>>> from doppler.measure import IMDMeasure
>>> import numpy as np
>>> t = np.arange(4096)
>>> x = (0.5*np.cos(2*np.pi*200*t/4096)
...      + 0.5*np.cos(2*np.pi*250*t/4096)).astype(np.float32)
>>> s = IMDMeasure(n=4096, fs=1.0).spectrum_dbfs(x)  # DC-centred dBFS
>>> s.shape
(8192,)
>>> round(float(s.max()), 1)   # each tone splits into two images
-12.0
```
 


        

<hr>



### function dp\_imdmeas\_spectrum\_dbfs\_max\_out 

_Capacity (== nfft) of the spectrum\_dbfs output buffer._ 
```C++
size_t dp_imdmeas_spectrum_dbfs_max_out (
    dp_imdmeas_state_t * state
) 
```





**Parameters:**


* `state` The analyser. 



**Returns:**

nfft, the zero-padded transform length (bins). 





        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/imdmeas/imdmeas_core.h`

