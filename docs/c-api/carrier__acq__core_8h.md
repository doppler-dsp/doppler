

# File carrier\_acq\_core.h



[**FileList**](files.md) **>** [**carrier\_acq**](dir_92c8a71a0b308d7c304bd53eb19bc933.md) **>** [**carrier\_acq\_core.h**](carrier__acq__core_8h.md)

[Go to the source code of this file](carrier__acq__core_8h_source.md)

_CarrierAcquisition — PSDMF residual-carrier frequency refinement._ [More...](#detailed-description)

* `#include "doppler/clib_common.h"`
* `#include "doppler/dp_state.h"`
* `#include "doppler/jm_perf.h"`
* `#include "doppler/psd/psd_core.h"`
* `#include "doppler/detection/detection_core.h"`
* `#include "doppler/spectral/spectral_core.h"`
* `#include "doppler/correlator/correlator_core.h"`
* `#include "doppler/fft/fft_core.h"`
* `#include "doppler/acc_trace/acc_trace_core.h"`
* `#include "doppler/dp_tlm/dp_tlm_core.h"`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_carrier\_acq\_state\_t**](structdp__carrier__acq__state__t.md) <br>_CarrierAcquisition state: owned PSD and detector children, scratch, config and the running detection result._  |
| struct | [**dp\_carrier\_acq\_tlm\_t**](structdp__carrier__acq__tlm__t.md) <br>_Telemetry attachment: a borrowed context and this object's probe ids. NULL ctx (the default) means detached: every probe site is one predicted-not-taken branch per tested block. Not part of the state blob, and kept across reset() and set\_state()._  |






















## Public Functions

| Type | Name |
| ---: | :--- |
|  [**dp\_carrier\_acq\_state\_t**](structdp__carrier__acq__state__t.md) \* | [**dp\_carrier\_acq\_create**](#function-dp_carrier_acq_create) (double sample\_rate\_hz, double symbol\_rate\_hz, double resolution\_hz, size\_t zero\_pad, int window, float beta, const float \* psd\_template, size\_t psd\_template\_len, double pfa, double pd, double design\_snr, bool sequential, size\_t max\_n\_blocks) <br>_Create a PSD-template carrier acquisition (residual-carrier detector and estimator)._  |
|  void | [**dp\_carrier\_acq\_destroy**](#function-dp_carrier_acq_destroy) ([**dp\_carrier\_acq\_state\_t**](structdp__carrier__acq__state__t.md) \* state) <br>_Destroy a carrier\_acq instance and release all memory._  |
|  void | [**dp\_carrier\_acq\_get\_state**](#function-dp_carrier_acq_get_state) (const [**dp\_carrier\_acq\_state\_t**](structdp__carrier__acq__state__t.md) \* state, void \* blob) <br>_Serialize the running state into a caller-owned blob._  |
|  void | [**dp\_carrier\_acq\_reset**](#function-dp_carrier_acq_reset) ([**dp\_carrier\_acq\_state\_t**](structdp__carrier__acq__state__t.md) \* state) <br>_Reset to the post-create state: discard the running PSD average and detection state; n\_blocks/ready/residual\_hz return to their initial values. Config (psd/detector/dwell\_target) is untouched._  |
|  int | [**dp\_carrier\_acq\_set\_state**](#function-dp_carrier_acq_set_state) ([**dp\_carrier\_acq\_state\_t**](structdp__carrier__acq__state__t.md) \* state, const void \* blob) <br>_Restore the running state from a_ [_**dp\_carrier\_acq\_get\_state()**_](carrier__acq__core_8h.md#function-dp_carrier_acq_get_state) _blob._ |
|  int | [**dp\_carrier\_acq\_set\_telemetry**](#function-dp_carrier_acq_set_telemetry) ([**dp\_carrier\_acq\_state\_t**](structdp__carrier__acq__state__t.md) \* state, [**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* tlm, const char \* prefix, uint32\_t decim) <br>_Attach (or detach) a telemetry context and register the estimator's probes on it._  |
|  int | [**dp\_carrier\_acq\_set\_telemetry\_on**](#function-dp_carrier_acq_set_telemetry_on) ([**dp\_carrier\_acq\_state\_t**](structdp__carrier__acq__state__t.md) \* state, [**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* tlm, const char \* prefix, uint32\_t decim, int enable) <br>[_**dp\_carrier\_acq\_set\_telemetry()**_](carrier__acq__core_8h.md#function-dp_carrier_acq_set_telemetry) _for an estimator inside another object: its probes go on an enable that object registered._ |
|  size\_t | [**dp\_carrier\_acq\_state\_bytes**](#function-dp_carrier_acq_state_bytes) (const [**dp\_carrier\_acq\_state\_t**](structdp__carrier__acq__state__t.md) \* state) <br>_Size of this instance's serialized state blob._  |
|  void | [**dp\_carrier\_acq\_steps**](#function-dp_carrier_acq_steps) ([**dp\_carrier\_acq\_state\_t**](structdp__carrier__acq__state__t.md) \* state, const float \_Complex \* x, size\_t x\_len) <br>_Fold raw complex samples into the running PSD average and test for a detection. Accepts any chunk size across repeated calls_  _a partial trailing block is carried to the next call. A no-op once ready is true or the give-up cap (max\_n\_blocks in sequential mode, dwell\_target otherwise) has been reached._ |



























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_CARRIER\_ACQ\_STATE\_MAGIC**](carrier__acq__core_8h.md#define-dp_carrier_acq_state_magic)  `[**DP\_FOURCC**](dp__state_8h.md#define-dp_fourcc)('C', 'A', 'Q', 'R')`<br>_State-blob magic ("CAQR"); set\_state() rejects any other._  |
| define  | [**DP\_CARRIER\_ACQ\_STATE\_VERSION**](carrier__acq__core_8h.md#define-dp_carrier_acq_state_version)  `2u`<br>_State-blob layout version; bumped when the payload changes. Version 2: the nested detector blob is the one correlator's 'CORL', in its 1-D detector flavor (#2752 steps 3.2 and 3.3, between which no release was cut, so 3.3's change rides the same unreleased version)._  |

## Detailed Description


Runs AFTER Acquisition's own coarse Doppler search, as a one-shot matched-filter refinement stage: feed the already-despread symbol-rate stream via steps(), and once enough non-coherent looks have accumulated to cross a Pfa/Pd-driven detection threshold, ready becomes true and residual\_hz holds the sub-bin-refined residual carrier estimate, Hz.


Composes existing primitives rather than reimplementing them:



* [**dp\_psd\_state\_t**](structdp__psd__state__t.md): FFT + window + zero-pad + non-coherent power averaging (Welch's method)  the entire "measure the average
    power spectrum of what's coming in" half of the algorithm.
* the correlator's 1-D detector flavor ([**dp\_correlator\_create\_detector\_1d()**](correlator__core_8h.md#function-dp_correlator_create_detector_1d)): FFT-based circular correlation of the averaged power spectrum against a known template (the average PSD shape of a random rectangular-pulse BPSK symbol stream by default, or a caller-supplied override for a different pulse/modulation) plus a noise-referenced test statistic and argmax lag.
* detection\_core's [**dp\_det\_n\_noncoh()**](detection__core_8h.md#function-dp_det_n_noncoh)/dp\_det\_threshold(): det\_n\_noncoh (the same chi-square statistic Acquisition's own auto-config uses) drives the precomputed fixed-dwell/give-up cap; det\_threshold (sqrt(-2\*ln(pfa))) is reused as the tail-quantile stand-in inside the per-block CFAR ratio threshold below.




The per-block CFAR ratio threshold is NOT [**dp\_det\_threshold\_noncoherent()**](detection__core_8h.md#function-dp_det_threshold_noncoherent) (that statistic  a classic complex-correlator peak/noise envelope ratio  does not transfer to this object's real statistic, a power-spectrum-vs-known-template correlation; confirmed via Monte Carlo, ~5x too conservative). carrier\_acq\_ratio\_threshold() (carrier\_acq\_core.c) instead uses the derived H0 model for this specific statistic (an exact Gamma-sum mean/variance for the averaged, template-correlated periodogram) plus ONE empirically-calibrated tail-inflation constant (kappa, standing in for the argmax-over-nfft-correlated-lags extreme- value quantile a full closed form hasn't cleanly reduced to yet  see FINISHING\_PLAN.md's CarrierAcquisition section / the derive\_carrier\_acq\_statistic.py derivation for the full story, and revisit/refine kappa when time allows).


Only the default template generator (a sinc^2 shape, DC-centred to match [**dp\_psd\_power\_twosided()**](psd__core_8h.md#function-dp_psd_power_twosided)'s own bin order) and the 3-point parabolic sub-bin peak refinement (read directly off the detector's own det\_out, the map of the dump that fired  no second correlation pass needed) are new leaf code.


Lifecycle: create -&gt; steps()\* -&gt; (ready ? residual\_hz : keep feeding) -&gt; reset()/destroy



```C++
dp_carrier_acq_state_t *ca = dp_carrier_acq_create(
    4.092e6, 100e3, 0.0, 4, DP_PSD_WINDOW_HANN, 0.0f, NULL, 0, 1e-3, 0.9,
    2.0, true, 100000);
while (!ca->ready && ca->n_blocks < ca->max_n_blocks)
    dp_carrier_acq_steps(ca, block, block_len);
double hz = ca->residual_hz; // valid only when ca->ready
dp_carrier_acq_destroy(ca);
```
 


    
## Public Functions Documentation




### function dp\_carrier\_acq\_create 

_Create a PSD-template carrier acquisition (residual-carrier detector and estimator)._ 
```C++
dp_carrier_acq_state_t * dp_carrier_acq_create (
    double sample_rate_hz,
    double symbol_rate_hz,
    double resolution_hz,
    size_t zero_pad,
    int window,
    float beta,
    const float * psd_template,
    size_t psd_template_len,
    double pfa,
    double pd,
    double design_snr,
    bool sequential,
    size_t max_n_blocks
) 
```



In C the window is DP\_PSD\_WINDOW\_HANN, DP\_PSD\_WINDOW\_KAISER or DP\_PSD\_WINDOW\_BLACKMAN\_HARRIS; any other, the rectangular window included, returns NULL.




**Parameters:**


* `sample_rate_hz` Sample rate of the input stream, Hz (required). 
* `symbol_rate_hz` Symbol rate, Hz  builds the default template (required). 
* `resolution_hz` Desired FFT frequency resolution, Hz. &lt;= 0.0 is a sentinel meaning "auto": symbol\_rate\_hz/10.0. The block is round(sample\_rate\_hz/resolution\_hz) samples, floored at 3  a block of 1 or 2 gives no usable estimate (#1959). 
* `zero_pad` PSD zero-pad factor (&gt;= 1); see [**psd\_core.h**](psd__core_8h.md). 
* `window` "hann" (the default, and the window the threshold was fit at), "kaiser" or "blackman-harris". 
* `beta` Kaiser beta (ignored for hann/blackman-harris). 
* `psd_template` Known PSD-shape template override, length must equal nfft = next\_pow\_two(block \* zero\_pad), block as above; NULL/length-0 means "not supplied"  the default rectangular-pulse sinc^2 template (from symbol\_rate\_hz) is used. 
* `psd_template_len` Length of `psd_template` (0 if not supplied). 
* `pfa` Target per-test false-alarm probability. 
* `pd` Target detection probability. 
* `design_snr` Assumed per-sample amplitude SNR used ONLY to precompute dwell\_target via [**dp\_det\_n\_noncoh()**](detection__core_8h.md#function-dp_det_n_noncoh); not a live measurement. An optimistic guess only affects NON-sequential mode (which trusts this one-shot wait count outright)  sequential mode's own give-up bound is max\_n\_blocks, not dwell\_target, precisely so a wrong design\_snr can't stop it from trying more blocks once real data shows it needs to. 
* `sequential` True: test for a detection after EVERY block (the per-block CFAR ratio threshold  see carrier\_acq\_ratio\_threshold() in carrier\_acq\_core.c  tightens as more looks accumulate), stopping the moment one fires or max\_n\_blocks is reached. False: accumulate silently and test once, at dwell\_target. 
* `max_n_blocks` Sequential mode's own give-up cap (ignored by non-sequential mode, which stops at dwell\_target instead)  deliberately a SEPARATE, generous bound from dwell\_target; capping sequential mode at design\_snr's own point estimate would defeat the reason to test every block in the first place. 



**Returns:**

Heap-allocated state, or NULL on invalid argument or allocation failure. 




**Note:**

Caller must call [**dp\_carrier\_acq\_destroy()**](carrier__acq__core_8h.md#function-dp_carrier_acq_destroy) when done. 
```C++
>>> import numpy as np
>>> from doppler.acquire import CarrierAcquisition
>>> rng = np.random.default_rng(12345)
>>> bits = np.where(rng.integers(0, 2, 4000), 1.0, -1.0)
>>> data = np.repeat(bits, 8)                 # 8 samples/symbol BPSK
>>> t = np.arange(len(data))
>>> x = (data * np.exp(2j * np.pi * 123.0 * t / 8000.0)).astype(
...     np.complex64)  # residual carrier at 123 Hz
>>> ca = CarrierAcquisition(
...     sample_rate_hz=8000.0, symbol_rate_hz=1000.0,
...     psd_template=np.array([], dtype=np.float32))
>>> ca.steps(x)                   # fold the stream, testing each block
>>> ca.ready                      # detection fired
True
>>> round(ca.residual_hz, 0)      # recovered residual carrier, Hz
123.0
```
 





        

<hr>



### function dp\_carrier\_acq\_destroy 

_Destroy a carrier\_acq instance and release all memory._ 
```C++
void dp_carrier_acq_destroy (
    dp_carrier_acq_state_t * state
) 
```





**Parameters:**


* `state` May be NULL. 




        

<hr>



### function dp\_carrier\_acq\_get\_state 

_Serialize the running state into a caller-owned blob._ 
```C++
void dp_carrier_acq_get_state (
    const dp_carrier_acq_state_t * state,
    void * blob
) 
```





**Parameters:**


* `state` Instance to snapshot (non-NULL). 
* `blob` Destination of at least [**dp\_carrier\_acq\_state\_bytes()**](carrier__acq__core_8h.md#function-dp_carrier_acq_state_bytes) bytes. 




        

<hr>



### function dp\_carrier\_acq\_reset 

_Reset to the post-create state: discard the running PSD average and detection state; n\_blocks/ready/residual\_hz return to their initial values. Config (psd/detector/dwell\_target) is untouched._ 
```C++
void dp_carrier_acq_reset (
    dp_carrier_acq_state_t * state
) 
```



Use it to reuse one detector across successive captures: after a detection (or a give-up) the running average and counters are cleared, so the next steps() starts folding a fresh stream from zero.




**Parameters:**


* `state` Must be non-NULL. 
```C++
>>> import numpy as np
>>> from doppler.acquire import CarrierAcquisition
>>> ca = CarrierAcquisition(
...     sample_rate_hz=8000.0, symbol_rate_hz=1000.0,
...     psd_template=np.array([], dtype=np.float32))
>>> ca.steps(np.zeros(2048, dtype=np.complex64))  # accumulate looks
>>> ca.n_blocks > 0
True
>>> ca.reset()                    # discard the running PSD average
>>> ca.n_blocks
0
```
 




        

<hr>



### function dp\_carrier\_acq\_set\_state 

_Restore the running state from a_ [_**dp\_carrier\_acq\_get\_state()**_](carrier__acq__core_8h.md#function-dp_carrier_acq_get_state) _blob._
```C++
int dp_carrier_acq_set_state (
    dp_carrier_acq_state_t * state,
    const void * blob
) 
```



The instance must have been created with the same configuration as the one that produced the blob (see the block comment above).




**Parameters:**


* `state` Instance to overwrite (non-NULL). 
* `blob` Blob of [**dp\_carrier\_acq\_state\_bytes()**](carrier__acq__core_8h.md#function-dp_carrier_acq_state_bytes) bytes. 



**Returns:**

DP\_OK on success; DP\_ERR\_INVALID when the envelope does not match, nfft / dwell\_target / max\_n\_blocks differ from this instance, carry\_len &gt;= psd-&gt;k.n, residual\_hz is NaN or beyond +/- sample\_rate\_hz/2, or a child blob is rejected. A child rejection can leave the psd child already restored. 





        

<hr>



### function dp\_carrier\_acq\_set\_telemetry 

_Attach (or detach) a telemetry context and register the estimator's probes on it._ 
```C++
int dp_carrier_acq_set_telemetry (
    dp_carrier_acq_state_t * state,
    dp_tlm_t * tlm,
    const char * prefix,
    uint32_t decim
) 
```



Five probes, emitted once per TESTED block  every block in sequential mode, once at dwell\_target otherwise  and thinned by decim:
* "&lt;prefix&gt;.stat": the test statistic the decision compares, the correlator's peak over its noise estimate (dimensionless);
* "&lt;prefix&gt;.thr": the threshold it was compared against at this block count (the ratio a detection must exceed; it falls as blocks accrue);
* "&lt;prefix&gt;.hz": the frequency of the correlation peak, Hz, refined to a sub-bin as the decision's residual\_hz is  so on the block that decides, it IS residual\_hz;
* "&lt;prefix&gt;.n": blocks folded so far (n\_blocks);
* "&lt;prefix&gt;.ready": the decision, 0 or 1.




A dwell that reaches its give-up cap without deciding shows as a last record with ".ready" 0 at ".n" equal to the cap.


A record's `n` is the last input sample of the block tested, whatever blocks the input came in: the probes are on the enable "&lt;prefix&gt;.dwell", numbered from the attach, and from a reset or a restored state on. Setup path, never hot; the context is borrowed and must outlive the attachment (SPSC rules in [**dp\_tlm/dp\_tlm\_core.h**](dp__tlm__core_8h.md)). Passing NULL detaches.




**Parameters:**


* `state` Must be non-NULL. 
* `tlm` Telemetry context to attach, or NULL to detach. 
* `prefix` Probe-name prefix; NULL means "ca". 
* `decim` Emit every decim-th tested block; &gt;= 1. 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID on decim 0, a prefix too long for a probe's name, or a probe table without room for all five (the attach fails whole; the object stays as it was). 
```C++
>>> import numpy as np
>>> from doppler.acquire import CarrierAcquisition
>>> from doppler.telemetry import Telemetry
>>> tlm = Telemetry(1 << 12)
>>> ca = CarrierAcquisition(
...     sample_rate_hz=8000.0, symbol_rate_hz=1000.0,
...     psd_template=np.array([], dtype=np.float32))
>>> ca.set_telemetry(tlm, "ca")
>>> sorted(tlm.probe_names)
['ca.hz', 'ca.n', 'ca.ready', 'ca.stat', 'ca.thr']
>>> rng = np.random.default_rng(12345)
>>> bits = np.where(rng.integers(0, 2, 4000), 1.0, -1.0)
>>> data = np.repeat(bits, 8)
>>> t = np.arange(len(data))
>>> ca.steps((data * np.exp(2j * np.pi * 123.0 * t / 8000.0)).astype(
...     np.complex64))
>>> recs = tlm.read()        # five records per tested block
>>> len(recs) % 5
0
>>> name = {i: n for n, i in tlm.probe_names.items()}
>>> last = {name[int(r["probe"])]: float(r["value"]) for r in recs[-5:]}
>>> last["ca.ready"], round(last["ca.hz"]), last["ca.stat"] > last["ca.thr"]
(1.0, 123, True)
```
 





        

<hr>



### function dp\_carrier\_acq\_set\_telemetry\_on 

[_**dp\_carrier\_acq\_set\_telemetry()**_](carrier__acq__core_8h.md#function-dp_carrier_acq_set_telemetry) _for an estimator inside another object: its probes go on an enable that object registered._
```C++
int dp_carrier_acq_set_telemetry_on (
    dp_carrier_acq_state_t * state,
    dp_tlm_t * tlm,
    const char * prefix,
    uint32_t decim,
    int enable
) 
```



See [**dp\_dll\_set\_telemetry\_on()**](dll__core_8h.md#function-dp_dll_set_telemetry_on), which it is the same as.




**Parameters:**


* `state` Must be non-NULL. 
* `tlm` Telemetry context to attach, or NULL to detach. 
* `prefix` Probe-name prefix, as there. 
* `decim` Emit every decim-th tested block; &gt;= 1. 
* `enable` The composer's enable, 0 for the block's, or DP\_TLM\_OWN for what [**dp\_carrier\_acq\_set\_telemetry()**](carrier__acq__core_8h.md#function-dp_carrier_acq_set_telemetry) does. 



**Returns:**

As [**dp\_carrier\_acq\_set\_telemetry()**](carrier__acq__core_8h.md#function-dp_carrier_acq_set_telemetry); also DP\_ERR\_INVALID on an enable the context never issued. 





        

<hr>



### function dp\_carrier\_acq\_state\_bytes 

_Size of this instance's serialized state blob._ 
```C++
size_t dp_carrier_acq_state_bytes (
    const dp_carrier_acq_state_t * state
) 
```





**Parameters:**


* `state` Instance to size (non-NULL). 



**Returns:**

Bytes: envelope + own running fields + the psd and detector child blobs + a fixed carry region of psd-&gt;k.n samples. 





        

<hr>



### function dp\_carrier\_acq\_steps 

_Fold raw complex samples into the running PSD average and test for a detection. Accepts any chunk size across repeated calls_  _a partial trailing block is carried to the next call. A no-op once ready is true or the give-up cap (max\_n\_blocks in sequential mode, dwell\_target otherwise) has been reached._
```C++
void dp_carrier_acq_steps (
    dp_carrier_acq_state_t * state,
    const float _Complex * x,
    size_t x_len
) 
```





**Parameters:**


* `state` Must be non-NULL. 
* `x` Raw complex input samples (cf32). 
* `x_len` Number of samples in `x`. 
```C++
>>> import numpy as np
>>> from doppler.acquire import CarrierAcquisition
>>> rng = np.random.default_rng(12345)
>>> bits = np.where(rng.integers(0, 2, 4000), 1.0, -1.0)
>>> data = np.repeat(bits, 8)                 # 8 samples/symbol BPSK
>>> t = np.arange(len(data))
>>> x = (data * np.exp(2j * np.pi * 123.0 * t / 8000.0)).astype(
...     np.complex64)  # residual carrier at 123 Hz
>>> ca = CarrierAcquisition(
...     sample_rate_hz=8000.0, symbol_rate_hz=1000.0,
...     psd_template=np.array([], dtype=np.float32))
>>> ca.steps(x)                   # fold the stream, testing each block
>>> ca.ready
True
>>> round(ca.residual_hz, 0)      # recovered residual carrier, Hz
123.0
```
 




        

<hr>
## Macro Definition Documentation





### define DP\_CARRIER\_ACQ\_STATE\_MAGIC 

_State-blob magic ("CAQR"); set\_state() rejects any other._ 
```C++
#define DP_CARRIER_ACQ_STATE_MAGIC `DP_FOURCC ('C', 'A', 'Q', 'R')`
```




<hr>



### define DP\_CARRIER\_ACQ\_STATE\_VERSION 

_State-blob layout version; bumped when the payload changes. Version 2: the nested detector blob is the one correlator's 'CORL', in its 1-D detector flavor (#2752 steps 3.2 and 3.3, between which no release was cut, so 3.3's change rides the same unreleased version)._ 
```C++
#define DP_CARRIER_ACQ_STATE_VERSION `2u`
```




<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/carrier_acq/carrier_acq_core.h`

