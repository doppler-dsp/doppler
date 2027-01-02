

# File despreader\_core.h



[**FileList**](files.md) **>** [**despreader**](dir_0568e7ebbbbb935946ff07943e2ec07c.md) **>** [**despreader\_core.h**](despreader__core_8h.md)

[Go to the source code of this file](despreader__core_8h_source.md)

_Continuous DSSS despreader — Costas carrier loop + DLL code loop._ [More...](#detailed-description)

* `#include "doppler/clib_common.h"`
* `#include "doppler/costas/costas_core.h"`
* `#include "doppler/detection/detection_core.h"`
* `#include "doppler/dll/dll_core.h"`
* `#include "doppler/dp_state.h"`
* `#include "doppler/jm_perf.h"`
* `#include "doppler/lo/lo_core.h"`
* `#include "doppler/lockdet/lockdet_core.h"`
* `#include "doppler/loop_filter/loop_filter_core.h"`
* `#include "doppler/dp_tlm/dp_tlm_core.h"`
* `#include "doppler/dp_complex.h"`
* `#include "doppler/telemetry/telemetry_core.h"`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_despreader\_state\_t**](structdp__despreader__state__t.md) <br>_Despreader state._  |






















## Public Functions

| Type | Name |
| ---: | :--- |
|  size\_t | [**dp\_despreader\_bits**](#function-dp_despreader_bits) ([**dp\_despreader\_state\_t**](structdp__despreader__state__t.md) \* state, const float \_Complex \* x, size\_t x\_len, uint8\_t \* out, size\_t max\_out) <br>_Despread a CF32 block and bit-sync the prompts into hard data bits._  |
|  size\_t | [**dp\_despreader\_bits\_max\_out**](#function-dp_despreader_bits_max_out) ([**dp\_despreader\_state\_t**](structdp__despreader__state__t.md) \* state) <br>_No fixed cap on bits() output (at most one bit per code period, so never more bits than input samples)._  |
|  void | [**dp\_despreader\_configure\_carrier\_lock**](#function-dp_despreader_configure_carrier_lock) ([**dp\_despreader\_state\_t**](structdp__despreader__state__t.md) \* state, double up\_thresh, double down\_thresh, uint32\_t n\_up, uint32\_t n\_down) <br>_Re-tune the embedded carrier loop's lock detector directly._  |
|  int | [**dp\_despreader\_configure\_code\_lock**](#function-dp_despreader_configure_code_lock) ([**dp\_despreader\_state\_t**](structdp__despreader__state__t.md) \* state, double pfa, size\_t n\_looks, double ref\_snr\_db) <br>_Re-tune the embedded code loop's lock detector._  |
|  [**dp\_despreader\_state\_t**](structdp__despreader__state__t.md) \* | [**dp\_despreader\_create**](#function-dp_despreader_create) (const uint8\_t \* code, size\_t code\_len, size\_t sps, double init\_norm\_freq, double init\_chip, double bn\_carrier, double bn\_code, double bn\_fll, double zeta, double spacing, size\_t periods\_per\_bit) <br>_Create a continuous DSSS despreader (COPIES_ `code` _)._ |
|  void | [**dp\_despreader\_destroy**](#function-dp_despreader_destroy) ([**dp\_despreader\_state\_t**](structdp__despreader__state__t.md) \* state) <br>_Destroy a despreader and release all memory._  |
|  size\_t | [**dp\_despreader\_get\_bit\_phase**](#function-dp_despreader_get_bit_phase) (const [**dp\_despreader\_state\_t**](structdp__despreader__state__t.md) \* state) <br>_The detected data-bit boundary, in code periods._  |
|  double | [**dp\_despreader\_get\_bn\_carrier**](#function-dp_despreader_get_bn_carrier) (const [**dp\_despreader\_state\_t**](structdp__despreader__state__t.md) \* state) <br>_Carrier loop noise bandwidth, normalized to the code-period (symbol) rate._  |
|  double | [**dp\_despreader\_get\_bn\_code**](#function-dp_despreader_get_bn_code) (const [**dp\_despreader\_state\_t**](structdp__despreader__state__t.md) \* state) <br>_Code loop noise bandwidth, normalized to the code-period rate._  |
|  int | [**dp\_despreader\_get\_carrier\_locked**](#function-dp_despreader_get_carrier_locked) (const [**dp\_despreader\_state\_t**](structdp__despreader__state__t.md) \* state) <br>_Carrier lock decision (1 = locked): the embedded Costas loop's verify-counted detector on its lock-metric EMA (see dp\_costas\_configure\_lock)._  |
|  int | [**dp\_despreader\_get\_code\_locked**](#function-dp_despreader_get_code_locked) (const [**dp\_despreader\_state\_t**](structdp__despreader__state__t.md) \* state) <br>_Code lock decision (1 = locked): the embedded DLL's verify-counted CFAR detector (see dp\_dll\_configure\_lock); live in composition — the despreader runs the same always-on detector dp\_dll\_steps does._  |
|  double | [**dp\_despreader\_get\_code\_phase**](#function-dp_despreader_get_code_phase) (const [**dp\_despreader\_state\_t**](structdp__despreader__state__t.md) \* state) <br>_The code loop's current prompt code phase, chips._  |
|  double | [**dp\_despreader\_get\_code\_rate**](#function-dp_despreader_get_code_rate) (const [**dp\_despreader\_state\_t**](structdp__despreader__state__t.md) \* state) <br>_Chips the embedded DLL advances per nominal chip: ~1.0, and its departure from 1 is the code-rate (clock) offset being tracked._  |
|  double | [**dp\_despreader\_get\_lock\_metric**](#function-dp_despreader_get_lock_metric) (const [**dp\_despreader\_state\_t**](structdp__despreader__state__t.md) \* state) <br>_The embedded Costas loop's lock statistic: the EMA of \|Re P\|/\|P\| over the prompt correlations, 1 when locked._ `carrier_locked` _is the de-chattered decision made on it._ |
|  double | [**dp\_despreader\_get\_norm\_freq**](#function-dp_despreader_get_norm_freq) (const [**dp\_despreader\_state\_t**](structdp__despreader__state__t.md) \* state) <br>_The carrier loop's tracked frequency, cycles/sample._  |
|  void | [**dp\_despreader\_get\_state**](#function-dp_despreader_get_state) (const [**dp\_despreader\_state\_t**](structdp__despreader__state__t.md) \* state, void \* blob) <br>_Serialize both loops and the running bit-sync state into_ `blob` _. The code copy and telemetry attachment do not travel._ |
|  int | [**dp\_despreader\_init**](#function-dp_despreader_init) ([**dp\_despreader\_state\_t**](structdp__despreader__state__t.md) \* ch, const uint8\_t \* code, size\_t code\_len, size\_t sps, double init\_norm\_freq, double init\_chip, double bn\_carrier, double bn\_code, double bn\_fll, double zeta, double spacing, size\_t periods\_per\_bit) <br>_Initialise a despreader in place; BORROWS_ `code` _._ |
|  void | [**dp\_despreader\_reset**](#function-dp_despreader_reset) ([**dp\_despreader\_state\_t**](structdp__despreader__state__t.md) \* state) <br>_Re-seed both loops to the create-time frequency/phase; keep config._  |
|  int | [**dp\_despreader\_set\_bn\_carrier**](#function-dp_despreader_set_bn_carrier) ([**dp\_despreader\_state\_t**](structdp__despreader__state__t.md) \* state, double val) <br>_Retune the carrier loop bandwidth, keeping zeta (_ [_**dp\_costas\_set\_bn()**_](costas__core_8h.md#function-dp_costas_set_bn) _)._ |
|  int | [**dp\_despreader\_set\_bn\_code**](#function-dp_despreader_set_bn_code) ([**dp\_despreader\_state\_t**](structdp__despreader__state__t.md) \* state, double val) <br>_Retune the code loop bandwidth, keeping zeta (_ [_**dp\_dll\_set\_bn()**_](dll__core_8h.md#function-dp_dll_set_bn) _)._ |
|  void | [**dp\_despreader\_set\_norm\_freq**](#function-dp_despreader_set_norm_freq) ([**dp\_despreader\_state\_t**](structdp__despreader__state__t.md) \* state, double val) <br>_Re-seed the carrier NCO at_ `val` _(_[_**dp\_costas\_set\_norm\_freq()**_](costas__core_8h.md#function-dp_costas_set_norm_freq) _)._ |
|  int | [**dp\_despreader\_set\_state**](#function-dp_despreader_set_state) ([**dp\_despreader\_state\_t**](structdp__despreader__state__t.md) \* state, const void \* blob) <br>_Restore state written by_ [_**dp\_despreader\_get\_state()**_](despreader__core_8h.md#function-dp_despreader_get_state) _._ |
|  int | [**dp\_despreader\_set\_telemetry**](#function-dp_despreader_set_telemetry) ([**dp\_despreader\_state\_t**](structdp__despreader__state__t.md) \* state, [**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* tlm, const char \* prefix, uint32\_t decim) <br>_Attach (or detach) a telemetry context across the despreader. Pure forwarder — the despreader registers no probes of its own: the carrier loop registers "&lt;prefix&gt;.car.lock" / ".e" / ".freq" / ".locked" / ".nco" / ".freq\_rate" / ".order" and the code loop registers "&lt;prefix&gt;.code.e" / ".rate" / ".lock" / ".locked" / ".nco" / ".prompt\_amp" / ".offset\_pwr" / ".early" / ".late" (the ".locked" pair are the loops' verify-counted lockdet decisions, 0/1; ".freq" / ".rate" the filters' integrators and ".nco" their complete commands, see_ [_**dp\_costas\_set\_telemetry()**_](costas__core_8h.md#function-dp_costas_set_telemetry) _and_[_**dp\_dll\_set\_telemetry()**_](dll__core_8h.md#function-dp_dll_set_telemetry) _) — sixteen probes, all thinned by_`decim` _and emitted once per code period (the despreader flushes both loops at its per-period update). A record's_`n` _is the input sample whose arrival completed the period, whatever blocks the input came in: both loops' probes are on the enable "&lt;prefix&gt;.epoch", numbered from the attach, and from a reset or a restored state on. The two ".locked" flags are recorded when they change, not at every period (_[_**dp\_tlm\_probe\_state()**_](dp__tlm__core_8h.md#function-dp_tlm_probe_state) _). Passing NULL detaches both loops. Setup path, never hot; the context is borrowed and must outlive the attachment (SPSC rules in_[_**dp\_tlm/dp\_tlm\_core.h**_](dp__tlm__core_8h.md) _)._ |
|  int | [**dp\_despreader\_set\_telemetry\_on**](#function-dp_despreader_set_telemetry_on) ([**dp\_despreader\_state\_t**](structdp__despreader__state__t.md) \* state, [**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* tlm, const char \* prefix, uint32\_t decim, int enable) <br>[_**dp\_despreader\_set\_telemetry()**_](despreader__core_8h.md#function-dp_despreader_set_telemetry) _for a despreader inside another object: its probes go on an enable that object registered._ |
|  size\_t | [**dp\_despreader\_state\_bytes**](#function-dp_despreader_state_bytes) (const [**dp\_despreader\_state\_t**](structdp__despreader__state__t.md) \* state) <br>_Byte size of the state blob._  |
|  size\_t | [**dp\_despreader\_steps**](#function-dp_despreader_steps) ([**dp\_despreader\_state\_t**](structdp__despreader__state__t.md) \* state, const float \_Complex \* x, size\_t x\_len, float \_Complex \* out, size\_t max\_out) <br>_Track carrier and code and despread a CF32 block, one prompt symbol per code period._  |
|  size\_t | [**dp\_despreader\_steps\_max\_out**](#function-dp_despreader_steps_max_out) ([**dp\_despreader\_state\_t**](structdp__despreader__state__t.md) \* state) <br>_No fixed cap on steps() output (one prompt per code period, so never more prompts than input samples)._  |



























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_DESPREADER\_STATE\_MAGIC**](despreader__core_8h.md#define-dp_despreader_state_magic)  `[**DP\_FOURCC**](dp__state_8h.md#define-dp_fourcc) ('D', 'S', 'P', 'R')`<br> |
| define  | [**DP\_DESPREADER\_STATE\_VERSION**](despreader__core_8h.md#define-dp_despreader_state_version)  `/* multi line expression */`<br> |

## Detailed Description


A complete continuous despreader for a DSSS-BPSK signal: it composes a [**dp\_costas\_state\_t**](structdp__costas__state__t.md) carrier loop and a [**dp\_dll\_state\_t**](structdp__dll__state__t.md) code loop on a single shared integrate-and-dump. It wipes the carrier a run at a time, up to the sample that closes the code period (dp\_lo\_mix\_down, the Costas NCO), and feeds each de-rotated sample to the DLL's early/prompt/late correlators (dp\_dll\_accumulate); per code period it dumps the prompt and updates both loops — the code loop on the early/late envelopes, the carrier loop on the same prompt symbol. `steps()` emits one prompt per period; `bits()` bit-syncs the prompts into hard data bits (a data bit spans `periods_per_bit` code periods).


It is seeded by acquisition (the FFT search supplies the coarse carrier frequency + code phase); the loops then track the residual. Set `bn_fll > 0` for FLL-assisted carrier pull-in.


Where a stream is split into calls moves the last bits of a prompt, because a run starts at each call. The loops steer on the prompts, so now and then a sample on a period's edge falls in the neighbouring prompt. The same calls give the same bytes, across get\_state / set\_state too.


Lifecycle: `dp_despreader_create -> (steps / bits / reset)* -> dp_despreader_destroy`.



```C++
uint8_t code[127] = { ... };  // one code period, 0/1 chips
dp_despreader_state_t *ch = dp_despreader_create(code, 127, 8, 0.0, 0.0,
                                      0.05, 0.005, 0.0, 0.707, 0.5, 1);
float _Complex sym[64];
size_t k = dp_despreader_steps(ch, rx, rx_len, sym, 64);  // prompt per period
dp_despreader_destroy(ch);
```
 


    
## Public Functions Documentation




### function dp\_despreader\_bits 

_Despread a CF32 block and bit-sync the prompts into hard data bits._ 
```C++
size_t dp_despreader_bits (
    dp_despreader_state_t * state,
    const float _Complex * x,
    size_t x_len,
    uint8_t * out,
    size_t max_out
) 
```



The same tracking kernel as [**dp\_despreader\_steps()**](despreader__core_8h.md#function-dp_despreader_steps), followed by bit synchronisation: the per-period prompts are coherently summed across each detected bit boundary (a data bit spans `periods_per_bit` code periods) and one hard 0/1 bit is emitted per data bit. The bit boundary is estimated on-line from the prompt sign-flip histogram. The first (partial) bit after create or reset is not emitted; with periods\_per\_bit == 1 every prompt yields one bit.


**Polarity is the library's one rule** ([**mpsk\_core.h**](mpsk__core_8h.md), [**dp\_mpsk\_bpsk\_bit()**](mpsk__core_8h.md#function-dp_mpsk_bpsk_bit)): bit b is sent as `1 - 2b`, so a bit is 1 when its summed Re(prompt) is NEGATIVE and 0 when it is zero or positive  the inverse of [**dp\_bin\_to\_nrz()**](cvt__core_8h.md#function-dp_bin_to_nrz), and the same decision [**dp\_nrz\_to\_bin()**](cvt__core_8h.md#function-dp_nrz_to_bin) makes. The carrier loop is a Costas loop, so the decisions are absolute relative to the phase it locks at: a carrier that arrives at phase 0 decodes as sent, one at pi decodes complemented, and a loop pulling in from an unseeded offset may land on either. Resolving that is a sync word's job (see doppler.detection.SyncFinder's `inverted`), not this object's.




**Parameters:**


* `state` Must be non-NULL. 
* `x` Input CF32 samples. 
* `x_len` Number of input samples. 
* `out` Output buffer for hard bits, 0/1 (&gt;= `max_out`). 
* `max_out` Capacity of `out` in bits. 



**Returns:**

Number of data bits written into `out`. 
```C++
>>> import numpy as np
>>> from doppler.dsss import Despreader
>>> rng = np.random.default_rng(3)
>>> code = rng.integers(0, 2, 31).astype(np.uint8)
>>> chips = np.where(code & 1, -1.0, 1.0)
>>> bits = rng.integers(0, 2, 40).astype(np.uint8)
>>> syms = np.where(bits == 1, -1.0, 1.0)
>>> rx = np.concatenate(
...     [s * np.repeat(chips, 4) for s in syms]).astype(np.complex64)
>>> d = Despreader(code=code, sps=4)
>>> data = d.bits(rx)                       # hard data bits
>>> float(np.mean(data != bits[:data.size]))  # raw: 1 - 2b at phase 0
0.0
>>> d.reset()
>>> flipped = d.bits(-rx)                   # the same carrier at pi
>>> bool(np.all(flipped == 1 - bits[:flipped.size]))   # complemented
True
```
 





        

<hr>



### function dp\_despreader\_bits\_max\_out 

_No fixed cap on bits() output (at most one bit per code period, so never more bits than input samples)._ 
```C++
size_t dp_despreader_bits_max_out (
    dp_despreader_state_t * state
) 
```





**Parameters:**


* `state` Despreader state (unused). 



**Returns:**

Always 0, meaning "no fixed capacity": size the output to the input length. 





        

<hr>



### function dp\_despreader\_configure\_carrier\_lock 

_Re-tune the embedded carrier loop's lock detector directly._ 
```C++
void dp_despreader_configure_carrier_lock (
    dp_despreader_state_t * state,
    double up_thresh,
    double down_thresh,
    uint32_t n_up,
    uint32_t n_down
) 
```



Thin forwarder to [**dp\_costas\_configure\_lock()**](costas__core_8h.md#function-dp_costas_configure_lock) on the embedded Costas loop — symmetric with [**dp\_despreader\_get\_carrier\_locked()**](despreader__core_8h.md#function-dp_despreader_get_carrier_locked) exposing its state: state is readable, so config should be writable too, rather than forcing a caller who needs this control to drop to raw Dll+Costas composition instead of Despreader. See [**dp\_costas\_configure\_lock()**](costas__core_8h.md#function-dp_costas_configure_lock) for the parameter semantics. 

**Parameters:**


* `state` Must be non-NULL. 
* `up_thresh` Declare threshold on the lock-metric EMA. 
* `down_thresh` Drop threshold (&lt;= up\_thresh for level hysteresis). 
* `n_up` Consecutive above-threshold symbols to declare. 
* `n_down` Consecutive below-threshold symbols to drop. 
```C++
>>> import numpy as np
>>> from doppler.dsss import Despreader
>>> d = Despreader(code=np.zeros(31, dtype=np.uint8), sps=2)
>>> d.configure_carrier_lock(0.9, 0.8, 4, 16)  # tighter declare/drop
```
 




        

<hr>



### function dp\_despreader\_configure\_code\_lock 

_Re-tune the embedded code loop's lock detector._ 
```C++
int dp_despreader_configure_code_lock (
    dp_despreader_state_t * state,
    double pfa,
    size_t n_looks,
    double ref_snr_db
) 
```



Thin forwarder to [**dp\_dll\_configure\_lock()**](dll__core_8h.md#function-dp_dll_configure_lock) on the embedded DLL — the derived (pfa-style) entry point, matching Despreader's role as the "easy" composed API (Dll's raw escape hatch, [**dp\_dll\_configure\_lock\_raw()**](dll__core_8h.md#function-dp_dll_configure_lock_raw), stays a Dll-only control for a caller that composes Dll+Costas directly). See [**dp\_dll\_configure\_lock()**](dll__core_8h.md#function-dp_dll_configure_lock) for the parameter semantics. 

**Parameters:**


* `state` Must be non-NULL. 
* `pfa` Per-decision false-alarm probability, in (0, 1). 
* `n_looks` Non-coherent integration depth N (looks); clamped &gt;= 1. 
* `ref_snr_db` Noise-reference estimator SNR in dB (&gt; 0), or 0 to derive from `n_looks` (see [**dp\_dll\_configure\_lock()**](dll__core_8h.md#function-dp_dll_configure_lock)). 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID when `pfa` is outside (0, 1). 
```C++
>>> import numpy as np
>>> from doppler.dsss import Despreader
>>> d = Despreader(code=np.zeros(31, dtype=np.uint8), sps=2)
>>> d.configure_code_lock(1e-3, 20)
>>> d.code_locked
False
>>> d.configure_code_lock(2.0, 20)
Traceback (most recent call last):
    ...
ValueError: configure_code_lock failed (rc=-4)
```
 





        

<hr>



### function dp\_despreader\_create 

_Create a continuous DSSS despreader (COPIES_ `code` _)._
```C++
dp_despreader_state_t * dp_despreader_create (
    const uint8_t * code,
    size_t code_len,
    size_t sps,
    double init_norm_freq,
    double init_chip,
    double bn_carrier,
    double bn_code,
    double bn_fll,
    double zeta,
    double spacing,
    size_t periods_per_bit
) 
```



A complete tracking despreader for a continuous DSSS-BPSK stream: it composes a Costas carrier loop and an early/prompt/late DLL code loop over a single shared per-sample integrate-and-dump. Seed it from acquisition (the coarse carrier frequency and code phase) and the loops track the residual; steps() emits one prompt symbol per code period, and bits() bit-syncs those prompts into hard data bits (a data bit spans `periods_per_bit` code periods).




**Parameters:**


* `code` Spreading code (0/1 chips), one period; copied. 
* `code_len` Code length (chips per period); with the code loop's floats, inside [**dp\_dll\_params\_ok()**](dll__core_8h.md#function-dp_dll_params_ok), or create refuses. 
* `sps` Samples per chip. 
* `init_norm_freq` Seed carrier frequency, cycles/sample (the acquisition estimate). 
* `init_chip` Seed code phase, chips (the acquisition estimate). 
* `bn_carrier` Carrier loop noise bandwidth, normalized to the code-period (symbol) rate. 
* `bn_code` Code loop noise bandwidth, normalized to the code-period rate. A code Doppler is tracked with zero steady-state error whatever its size (the integrator holds the rate); only the acquisition transient of an unseeded step is bounded: its phase peak near (rate step) / wn, wn = 8 zeta bn\_code / (4 zeta^2 + 1), must stay inside the correlation triangle, since the discriminator is not periodic. Measured at the default 0.005 (wn 0.0094): held to twice wn, lost from 2.8, where `delta * code_len` chips per period is 7e-5 at 127 chips and 9e-6 at
  * Past that, seed the rate or widen `bn_code` (see [**dp\_dll\_create()**](dll__core_8h.md#function-dp_dll_create)). 


* `bn_fll` Carrier FLL-assist bandwidth (0 = pure PLL); set &gt; 0 for FLL-assisted carrier pull-in. 
* `zeta` Damping factor shared by both second-order loops. 
* `spacing` DLL early/late correlator tap offset, chips. 
* `periods_per_bit` Code periods per data bit (1 = one bit per period). 



**Returns:**

Heap-allocated state, or NULL if `code` is NULL, the code loop's arguments fail [**dp\_dll\_params\_ok()**](dll__core_8h.md#function-dp_dll_params_ok), the carrier loop's (`bn_carrier`, `zeta`) fail [**dp\_loop\_filter\_params\_ok()**](loop__filter__core_8h.md#function-dp_loop_filter_params_ok), `bn_fll` fails [**dp\_loop\_filter\_fll\_bn\_ok()**](loop__filter__core_8h.md#function-dp_loop_filter_fll_bn_ok) (negative, NaN, or one whose gain overflows), or on allocation failure. 




**Note:**

Caller must call [**dp\_despreader\_destroy()**](despreader__core_8h.md#function-dp_despreader_destroy) when done. 
```C++
>>> import numpy as np
>>> from doppler.dsss import Despreader
>>> rng = np.random.default_rng(3)
>>> code = rng.integers(0, 2, 31).astype(np.uint8)   # one code period
>>> chips = np.where(code & 1, -1.0, 1.0)    # 0 -> +1, 1 -> -1
>>> bits = rng.integers(0, 2, 40).astype(np.uint8)  # 1 bit/period
>>> syms = np.where(bits == 1, -1.0, 1.0)
>>> rx = np.concatenate(
...     [s * np.repeat(chips, 4) for s in syms]).astype(np.complex64)
>>> d = Despreader(code, sps=4)          # seed a fresh tracking loop
>>> data = d.bits(rx)                        # hard data bits, 1/period
>>> float(np.mean(data != bits[:data.size]))  # raw: phase 0 is known
0.0
```
 





        

<hr>



### function dp\_despreader\_destroy 

_Destroy a despreader and release all memory._ 
```C++
void dp_despreader_destroy (
    dp_despreader_state_t * state
) 
```





**Parameters:**


* `state` May be NULL. 




        

<hr>



### function dp\_despreader\_get\_bit\_phase 

_The detected data-bit boundary, in code periods._ 
```C++
size_t dp_despreader_get_bit_phase (
    const dp_despreader_state_t * state
) 
```



The argmax of the prompt sign-flip histogram: bits() starts a bit when `epoch_count % periods_per_bit` equals this. Always 0 when periods\_per\_bit is 1, and 0 before any flip has been seen.




**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

Bit phase in `[0, periods_per_bit)`. 





        

<hr>



### function dp\_despreader\_get\_bn\_carrier 

_Carrier loop noise bandwidth, normalized to the code-period (symbol) rate._ 
```C++
double dp_despreader_get_bn_carrier (
    const dp_despreader_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

The bandwidth the Costas loop runs at. 





        

<hr>



### function dp\_despreader\_get\_bn\_code 

_Code loop noise bandwidth, normalized to the code-period rate._ 
```C++
double dp_despreader_get_bn_code (
    const dp_despreader_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

The bandwidth the DLL runs at. 





        

<hr>



### function dp\_despreader\_get\_carrier\_locked 

_Carrier lock decision (1 = locked): the embedded Costas loop's verify-counted detector on its lock-metric EMA (see dp\_costas\_configure\_lock)._ 
```C++
int dp_despreader_get_carrier_locked (
    const dp_despreader_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

1 when the carrier is declared locked, else 0. 





        

<hr>



### function dp\_despreader\_get\_code\_locked 

_Code lock decision (1 = locked): the embedded DLL's verify-counted CFAR detector (see dp\_dll\_configure\_lock); live in composition — the despreader runs the same always-on detector dp\_dll\_steps does._ 
```C++
int dp_despreader_get_code_locked (
    const dp_despreader_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

1 when the code is declared locked, else 0. 





        

<hr>



### function dp\_despreader\_get\_code\_phase 

_The code loop's current prompt code phase, chips._ 
```C++
double dp_despreader_get_code_phase (
    const dp_despreader_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

The embedded DLL's prompt position within the code period, in chips (derived from its code NCO on every sample). 





        

<hr>



### function dp\_despreader\_get\_code\_rate 

_Chips the embedded DLL advances per nominal chip: ~1.0, and its departure from 1 is the code-rate (clock) offset being tracked._ 
```C++
double dp_despreader_get_code_rate (
    const dp_despreader_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

The code loop's rate, chips per nominal chip. 





        

<hr>



### function dp\_despreader\_get\_lock\_metric 

_The embedded Costas loop's lock statistic: the EMA of \|Re P\|/\|P\| over the prompt correlations, 1 when locked._ `carrier_locked` _is the de-chattered decision made on it._
```C++
double dp_despreader_get_lock_metric (
    const dp_despreader_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

The lock-metric EMA, between 0 and 1. 





        

<hr>



### function dp\_despreader\_get\_norm\_freq 

_The carrier loop's tracked frequency, cycles/sample._ 
```C++
double dp_despreader_get_norm_freq (
    const dp_despreader_state_t * state
) 
```



The Costas loop-filter integrator's frequency (the NCO's frequency word), without the per-symbol proportional phase nudge. Equals `init_norm_freq` before the first code period completes.




**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

Carrier frequency estimate, cycles/sample. 





        

<hr>



### function dp\_despreader\_get\_state 

_Serialize both loops and the running bit-sync state into_ `blob` _. The code copy and telemetry attachment do not travel._
```C++
void dp_despreader_get_state (
    const dp_despreader_state_t * state,
    void * blob
) 
```





**Parameters:**


* `state` Must be non-NULL. 
* `blob` Destination; at least [**dp\_despreader\_state\_bytes()**](despreader__core_8h.md#function-dp_despreader_state_bytes) bytes. 




        

<hr>



### function dp\_despreader\_init 

_Initialise a despreader in place; BORROWS_ `code` _._
```C++
int dp_despreader_init (
    dp_despreader_state_t * ch,
    const uint8_t * code,
    size_t code_len,
    size_t sps,
    double init_norm_freq,
    double init_chip,
    double bn_carrier,
    double bn_code,
    double bn_fll,
    double zeta,
    double spacing,
    size_t periods_per_bit
) 
```



The by-value counterpart to [**dp\_despreader\_create()**](despreader__core_8h.md#function-dp_despreader_create): the caller retains ownership of `code` (it is not copied or freed). Seeds the carrier NCO at `init_norm_freq` and the code phase at `init_chip` (the acquisition estimate). The carrier loop's update period is one code period (`code_len * sps` samples).


Guarded like [**dp\_despreader\_create()**](despreader__core_8h.md#function-dp_despreader_create), and writing nothing on a refusal: the code loop's arguments go through [**dp\_dll\_params\_ok()**](dll__core_8h.md#function-dp_dll_params_ok) (`code_len`, `init_chip`, `bn_code`, `zeta`, `spacing`, one segment; outside it the loop reads past the code, doppler#2103), the carrier loop's (`bn_carrier`, `zeta`) through [**dp\_loop\_filter\_params\_ok()**](loop__filter__core_8h.md#function-dp_loop_filter_params_ok) at one update a symbol (or its gains go NaN, doppler#2112), and `bn_fll` through [**dp\_loop\_filter\_fll\_bn\_ok()**](loop__filter__core_8h.md#function-dp_loop_filter_fll_bn_ok). The bit-sync histogram, allocated when `periods_per_bit` &gt; 1, is allocated first, so a failure leaves `ch` as it was too.




**Parameters:**


* `ch` State to initialise. Must be non-NULL. 
* `code` Spreading code (0/1 chips), one period; borrowed. 
* `code_len` Code length (chips per period); see above. 
* `sps` Samples per chip. 
* `init_norm_freq` Seed carrier frequency, cycles/sample. 
* `init_chip` Seed code phase, chips. 
* `bn_carrier` Carrier loop noise bandwidth. 
* `bn_code` Code loop noise bandwidth. 
* `bn_fll` Carrier FLL-assist bandwidth (0 = pure PLL). 
* `zeta` Damping factor for both loops. 
* `spacing` DLL early/late tap offset, chips. 
* `periods_per_bit` Code periods per data bit (1 = one bit per period). 



**Returns:**

DP\_OK; DP\_ERR\_INVALID for an argument outside the loops' own domains, or DP\_ERR\_MEMORY when the bit-sync histogram cannot be allocated  either way with nothing written. 





        

<hr>



### function dp\_despreader\_reset 

_Re-seed both loops to the create-time frequency/phase; keep config._ 
```C++
void dp_despreader_reset (
    dp_despreader_state_t * state
) 
```



Restores the carrier NCO to `init_norm_freq` and the code phase to `init_chip`, zeroes the loop-filter accumulators and the bit-sync histogram, and clears the lock detectors — the spreading code and every configured bandwidth are preserved. Use it to re-run the same despreader over an independent stream and get a fresh instance's result.




**Parameters:**


* `state` Must be non-NULL. 
```C++
>>> import numpy as np
>>> from doppler.dsss import Despreader
>>> rng = np.random.default_rng(3)
>>> code = rng.integers(0, 2, 31).astype(np.uint8)
>>> chips = np.where(code & 1, -1.0, 1.0)
>>> syms = np.where(rng.integers(0, 2, 40) == 1, -1.0, 1.0)
>>> rx = np.concatenate(
...     [s * np.repeat(chips, 4) for s in syms]).astype(np.complex64)
>>> d = Despreader(code=code, sps=4)
>>> first = d.bits(rx)
>>> d.reset()                          # re-seed to acquisition
>>> np.array_equal(first, d.bits(rx))  # same result as a fresh object
True
```
 




        

<hr>



### function dp\_despreader\_set\_bn\_carrier 

_Retune the carrier loop bandwidth, keeping zeta (_ [_**dp\_costas\_set\_bn()**_](costas__core_8h.md#function-dp_costas_set_bn) _)._
```C++
int dp_despreader_set_bn_carrier (
    dp_despreader_state_t * state,
    double val
) 
```





**Parameters:**


* `state` Must be non-NULL. 
* `val` New bandwidth, normalized to the code-period rate. 



**Returns:**

DP\_OK; DP\_ERR\_INVALID, changing nothing, outside the loop filter's domain ([**dp\_costas\_configure()**](costas__core_8h.md#function-dp_costas_configure)). 





        

<hr>



### function dp\_despreader\_set\_bn\_code 

_Retune the code loop bandwidth, keeping zeta (_ [_**dp\_dll\_set\_bn()**_](dll__core_8h.md#function-dp_dll_set_bn) _)._
```C++
int dp_despreader_set_bn_code (
    dp_despreader_state_t * state,
    double val
) 
```





**Parameters:**


* `state` Must be non-NULL. 
* `val` New bandwidth, normalized to the code-period rate. 



**Returns:**

DP\_OK; DP\_ERR\_INVALID, changing nothing, outside the loop filter's domain ([**dp\_dll\_configure()**](dll__core_8h.md#function-dp_dll_configure)). 





        

<hr>



### function dp\_despreader\_set\_norm\_freq 

_Re-seed the carrier NCO at_ `val` _(_[_**dp\_costas\_set\_norm\_freq()**_](costas__core_8h.md#function-dp_costas_set_norm_freq) _)._
```C++
void dp_despreader_set_norm_freq (
    dp_despreader_state_t * state,
    double val
) 
```



Clears the carrier loop filter and makes `val` the new seed, so a later [**dp\_despreader\_reset()**](despreader__core_8h.md#function-dp_despreader_reset) returns to `val` rather than to the create-time frequency. The code loop is untouched.




**Parameters:**


* `state` Must be non-NULL. 
* `val` New carrier frequency, cycles/sample. 




        

<hr>



### function dp\_despreader\_set\_state 

_Restore state written by_ [_**dp\_despreader\_get\_state()**_](despreader__core_8h.md#function-dp_despreader_get_state) _._
```C++
int dp_despreader_set_state (
    dp_despreader_state_t * state,
    const void * blob
) 
```





**Parameters:**


* `state` Must be non-NULL; built with the same code and periods\_per\_bit as the writer. 
* `blob` Source blob of [**dp\_despreader\_state\_bytes()**](despreader__core_8h.md#function-dp_despreader_state_bytes) bytes. 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID if the envelope or a child blob is rejected. 





        

<hr>



### function dp\_despreader\_set\_telemetry 

_Attach (or detach) a telemetry context across the despreader. Pure forwarder — the despreader registers no probes of its own: the carrier loop registers "&lt;prefix&gt;.car.lock" / ".e" / ".freq" / ".locked" / ".nco" / ".freq\_rate" / ".order" and the code loop registers "&lt;prefix&gt;.code.e" / ".rate" / ".lock" / ".locked" / ".nco" / ".prompt\_amp" / ".offset\_pwr" / ".early" / ".late" (the ".locked" pair are the loops' verify-counted lockdet decisions, 0/1; ".freq" / ".rate" the filters' integrators and ".nco" their complete commands, see_ [_**dp\_costas\_set\_telemetry()**_](costas__core_8h.md#function-dp_costas_set_telemetry) _and_[_**dp\_dll\_set\_telemetry()**_](dll__core_8h.md#function-dp_dll_set_telemetry) _) — sixteen probes, all thinned by_`decim` _and emitted once per code period (the despreader flushes both loops at its per-period update). A record's_`n` _is the input sample whose arrival completed the period, whatever blocks the input came in: both loops' probes are on the enable "&lt;prefix&gt;.epoch", numbered from the attach, and from a reset or a restored state on. The two ".locked" flags are recorded when they change, not at every period (_[_**dp\_tlm\_probe\_state()**_](dp__tlm__core_8h.md#function-dp_tlm_probe_state) _). Passing NULL detaches both loops. Setup path, never hot; the context is borrowed and must outlive the attachment (SPSC rules in_[_**dp\_tlm/dp\_tlm\_core.h**_](dp__tlm__core_8h.md) _)._
```C++
int dp_despreader_set_telemetry (
    dp_despreader_state_t * state,
    dp_tlm_t * tlm,
    const char * prefix,
    uint32_t decim
) 
```





**Parameters:**


* `state` Must be non-NULL. 
* `tlm` Telemetry context to attach, or NULL to detach. 
* `prefix` Probe-name prefix, e.g. "ch0". 
* `decim` Emit every decim-th code period; &gt;= 1. 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID when the probe table cannot take all sixteen probes (the attach fails whole; everything detached). 
```C++
>>> import numpy as np
>>> from doppler.dsss import Despreader
>>> from doppler.telemetry import Telemetry
>>> tlm = Telemetry(1 << 12)
>>> code = (np.arange(31) % 2).astype(np.uint8)
>>> ch = Despreader(code=code, sps=4)
>>> ch.set_telemetry(tlm, "ch0")
>>> names = sorted(tlm.probe_names)
>>> names[:7]
['ch0.car.e', 'ch0.car.freq', 'ch0.car.freq_rate', 'ch0.car.lock', 'ch0.car.locked', 'ch0.car.nco', 'ch0.car.order']
>>> names[7:]
['ch0.code.e', 'ch0.code.early', 'ch0.code.late', 'ch0.code.lock', 'ch0.code.locked', 'ch0.code.nco', 'ch0.code.offset_pwr', 'ch0.code.prompt_amp', 'ch0.code.rate']
>>> chips = 1.0 - 2.0 * (np.arange(31) % 2)
>>> x = np.tile(np.repeat(chips, 4), 40).astype(np.complex64)
>>> _ = ch.steps(x)
>>> recs = tlm.read_dict()   # of a value, one per code period
>>> len(recs["ch0.car.e"]), len(recs["ch0.code.e"])
(39, 39)
>>> len(recs["ch0.code.locked"])   # of a flag, its first and each change
1
```
 





        

<hr>



### function dp\_despreader\_set\_telemetry\_on 

[_**dp\_despreader\_set\_telemetry()**_](despreader__core_8h.md#function-dp_despreader_set_telemetry) _for a despreader inside another object: its probes go on an enable that object registered._
```C++
int dp_despreader_set_telemetry_on (
    dp_despreader_state_t * state,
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
* `decim` Emit every decim-th code period; &gt;= 1. 
* `enable` The composer's enable, 0 for the block's, or DP\_TLM\_OWN for what [**dp\_despreader\_set\_telemetry()**](despreader__core_8h.md#function-dp_despreader_set_telemetry) does. 



**Returns:**

As [**dp\_despreader\_set\_telemetry()**](despreader__core_8h.md#function-dp_despreader_set_telemetry); also DP\_ERR\_INVALID on an enable the context never issued. 





        

<hr>



### function dp\_despreader\_state\_bytes 

_Byte size of the state blob._ 
```C++
size_t dp_despreader_state_bytes (
    const dp_despreader_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

Header + the Costas and DLL child blobs + the bit-sync histogram (periods\_per\_bit entries when periods\_per\_bit &gt; 1)
* the bit-sync scalars. 







        

<hr>



### function dp\_despreader\_steps 

_Track carrier and code and despread a CF32 block, one prompt symbol per code period._ 
```C++
size_t dp_despreader_steps (
    dp_despreader_state_t * state,
    const float _Complex * x,
    size_t x_len,
    float _Complex * out,
    size_t max_out
) 
```



The continuous kernel: per input sample it wipes the carrier (Costas NCO) and correlates the de-rotated sample against the early/prompt/late code taps (DLL); per code period it dumps the prompt integrate-and-dump, updates the code loop on the early/late envelopes and the carrier loop on the same prompt, and emits that prompt. A partial period is carried in state across calls, so a long stream can be fed in blocks; where it is split moves the last bits of the prompts. Each emitted symbol's sign is the BPSK decision; its phase and magnitude are the soft information.




**Parameters:**


* `state` Must be non-NULL. 
* `x` Input CF32 samples. 
* `x_len` Number of input samples. 
* `out` Output buffer for prompt symbols (&gt;= `max_out`). 
* `max_out` Capacity of `out` in symbols. 



**Returns:**

Number of prompt symbols written into `out`. 
```C++
>>> import numpy as np
>>> from doppler.dsss import Despreader
>>> from doppler.mpsk import mpsk_demap
>>> rng = np.random.default_rng(3)
>>> code = rng.integers(0, 2, 31).astype(np.uint8)  # one code period
>>> chips = np.where(code & 1, -1.0, 1.0)            # 0 -> +1, 1 -> -1
>>> bits = rng.integers(0, 2, 40).astype(np.uint8)  # 1 bit / period
>>> syms = np.where(bits == 1, -1.0, 1.0)
>>> rx = np.concatenate(
...     [s * np.repeat(chips, 4) for s in syms]).astype(np.complex64)
>>> d = Despreader(code=code, sps=4)
>>> prompt = d.steps(rx)                 # one prompt per code period
>>> hard = mpsk_demap(prompt, m=2)          # negative is a 1
>>> float(np.mean(hard != bits[:hard.size]))   # payload recovered
0.0
```
 





        

<hr>



### function dp\_despreader\_steps\_max\_out 

_No fixed cap on steps() output (one prompt per code period, so never more prompts than input samples)._ 
```C++
size_t dp_despreader_steps_max_out (
    dp_despreader_state_t * state
) 
```





**Parameters:**


* `state` Despreader state (unused). 



**Returns:**

Always 0, meaning "no fixed capacity": size the output to the input length. 





        

<hr>
## Macro Definition Documentation





### define DP\_DESPREADER\_STATE\_MAGIC 

```C++
#define DP_DESPREADER_STATE_MAGIC `DP_FOURCC ('D', 'S', 'P', 'R')`
```



FourCC type tag ("DSPR") stamped in a despreader state blob. 


        

<hr>



### define DP\_DESPREADER\_STATE\_VERSION 

```C++
#define DP_DESPREADER_STATE_VERSION `/* multi line expression */`
```



Layout version of the despreader state blob; a mismatch is rejected. 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/despreader/despreader_core.h`

