

# File dsss\_burst\_receiver\_core.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**dsss\_burst\_receiver**](dir_630068a67b306c85c8348e5ba842eaef.md) **>** [**dsss\_burst\_receiver\_core.h**](dsss__burst__receiver__core_8h.md)

[Go to the source code of this file](dsss__burst__receiver__core_8h_source.md)

_DsssBurstReceiver — the burst chain composed in C._ [More...](#detailed-description)

* `#include "doppler/clib_common.h"`
* `#include "doppler/jm_perf.h"`
* `#include "doppler/buffer/buffer.h"`
* `#include "doppler/dp_state.h"`
* `#include "doppler/burst_capture/burst_capture_core.h"`
* `#include "doppler/correlator/correlator_core.h"`
* `#include "doppler/burst_demod/burst_demod_core.h"`
* `#include "doppler/burst_despreader/burst_despreader_core.h"`
* `#include "doppler/ppe/ppe_core.h"`
* `#include "doppler/fft2d/fft2d_core.h"`
* `#include "doppler/spectral/spectral_core.h"`
* `#include "doppler/loop_filter/loop_filter_core.h"`
* `#include "doppler/detection/detection_core.h"`
* `#include "doppler/fft/fft_core.h"`
* `#include "doppler/pn/pn_core.h"`
* `#include "doppler/conv/conv_core.h"`
* `#include "doppler/rs/rs_core.h"`
* `#include "doppler/gold/gold_core.h"`
* `#include "doppler/mpsk/mpsk_core.h"`
* `#include "doppler/cvt/cvt_core.h"`
* `#include "doppler/wfm/wfm_frame.h"`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_dsss\_br\_event\_t**](structdp__dsss__br__event__t.md) <br>_One completed burst's event, as_ `events()` _hands it back._ |
| struct | [**dp\_dsss\_burst\_receiver\_state\_t**](structdp__dsss__burst__receiver__state__t.md) <br>_DsssBurstReceiver state._  |






















## Public Functions

| Type | Name |
| ---: | :--- |
|  int | [**dp\_dsss\_burst\_receiver\_configure\_search\_raw**](#function-dp_dsss_burst_receiver_configure_search_raw) ([**dp\_dsss\_burst\_receiver\_state\_t**](structdp__dsss__burst__receiver__state__t.md) \* state, size\_t doppler\_bins, size\_t n\_noncoh) <br>_Pin the acquisition search grid, bypassing the auto-sizing._  |
|  [**dp\_dsss\_burst\_receiver\_state\_t**](structdp__dsss__burst__receiver__state__t.md) \* | [**dp\_dsss\_burst\_receiver\_create\_desc**](#function-dp_dsss_burst_receiver_create_desc) (const uint8\_t \* acq\_code, size\_t acq\_code\_len, const uint8\_t \* data\_code, size\_t data\_code\_len, const [**dp\_wfm\_frame\_desc\_t**](structdp__wfm__frame__desc__t.md) \* frame, size\_t reps, size\_t spc, double chip\_rate, double cn0\_dbhz, double doppler\_uncertainty, double pfa, double pd, double carrier\_hz, double max\_rate, size\_t est\_segments, const char \*\* why) <br>_Create a receiver from the frame DESCRIPTION the transmitter spread, and no hand-counted frame length._  |
|  [**dp\_dsss\_burst\_receiver\_state\_t**](structdp__dsss__burst__receiver__state__t.md) \* | [**dp\_dsss\_burst\_receiver\_create\_frame**](#function-dp_dsss_burst_receiver_create_frame) (const uint8\_t \* acq\_code, size\_t acq\_code\_len, const uint8\_t \* data\_code, size\_t data\_code\_len, const [**dp\_wfm\_frame\_desc\_t**](structdp__wfm__frame__desc__t.md) \* frame, size\_t reps, size\_t spc, double chip\_rate, double cn0\_dbhz, double doppler\_uncertainty, double pfa, double pd, double carrier\_hz, double max\_rate, size\_t est\_segments) <br>_Find each burst by its preamble, capture it and demodulate its frame, all behind one push()._  |
|  void | [**dp\_dsss\_burst\_receiver\_destroy**](#function-dp_dsss_burst_receiver_destroy) ([**dp\_dsss\_burst\_receiver\_state\_t**](structdp__dsss__burst__receiver__state__t.md) \* state) <br>_Destroy a dsss\_burst\_receiver instance and release all memory._  |
|  size\_t | [**dp\_dsss\_burst\_receiver\_events**](#function-dp_dsss_burst_receiver_events) ([**dp\_dsss\_burst\_receiver\_state\_t**](structdp__dsss__burst__receiver__state__t.md) \* state, size\_t n, [**dp\_dsss\_br\_event\_t**](structdp__dsss__br__event__t.md) \* out, size\_t max\_out) <br>_The event record for each burst the last push() returned._  |
|  size\_t | [**dp\_dsss\_burst\_receiver\_events\_max\_out**](#function-dp_dsss_burst_receiver_events_max_out) ([**dp\_dsss\_burst\_receiver\_state\_t**](structdp__dsss__burst__receiver__state__t.md) \* state) <br>_Max records events() writes: one per burst the last push() returned._  |
|  double | [**dp\_dsss\_burst\_receiver\_get\_cn0\_dbhz\_est**](#function-dp_dsss_burst_receiver_get_cn0_dbhz_est) (const [**dp\_dsss\_burst\_receiver\_state\_t**](structdp__dsss__burst__receiver__state__t.md) \* state) <br>_Acquisition's C/N0 estimate for the most recent burst._  |
|  double | [**dp\_dsss\_burst\_receiver\_get\_demod\_cn0\_dbhz**](#function-dp_dsss_burst_receiver_get_demod_cn0_dbhz) (const [**dp\_dsss\_burst\_receiver\_state\_t**](structdp__dsss__burst__receiver__state__t.md) \* state) <br>_The demodulator's C/N0 for the most recent burst._  |
|  double | [**dp\_dsss\_burst\_receiver\_get\_demod\_timing\_chips**](#function-dp_dsss_burst_receiver_get_demod_timing_chips) (const [**dp\_dsss\_burst\_receiver\_state\_t**](structdp__dsss__burst__receiver__state__t.md) \* state) <br>_Burst-start error the demodulator measured, most recent burst._  |
|  double | [**dp\_dsss\_burst\_receiver\_get\_doppler\_hz\_est**](#function-dp_dsss_burst_receiver_get_doppler_hz_est) (const [**dp\_dsss\_burst\_receiver\_state\_t**](structdp__dsss__burst__receiver__state__t.md) \* state) <br>_Signed coarse Doppler of the most recent burst, from acquisition._  |
|  double | [**dp\_dsss\_burst\_receiver\_get\_doppler\_res\_hz**](#function-dp_dsss_burst_receiver_get_doppler_res_hz) (const [**dp\_dsss\_burst\_receiver\_state\_t**](structdp__dsss__burst__receiver__state__t.md) \* state) <br>_Width of the coarse Doppler estimate (acquisition's bin), Hz._  |
|  uint64\_t | [**dp\_dsss\_burst\_receiver\_get\_dropped**](#function-dp_dsss_burst_receiver_get_dropped) (const [**dp\_dsss\_burst\_receiver\_state\_t**](structdp__dsss__burst__receiver__state__t.md) \* state) <br>_Samples of look-back the capture discarded while a queued burst still needed them_  _never refused input, which push() does not do. A LOST BURST, not a statistic_ _a lifetime count that survives reset()._ |
|  double | [**dp\_dsss\_burst\_receiver\_get\_est\_freq\_hz**](#function-dp_dsss_burst_receiver_get_est_freq_hz) (const [**dp\_dsss\_burst\_receiver\_state\_t**](structdp__dsss__burst__receiver__state__t.md) \* state) <br>_The demodulator's residual-frequency estimate, most recent burst._  |
|  double | [**dp\_dsss\_burst\_receiver\_get\_est\_rate\_hz**](#function-dp_dsss_burst_receiver_get_est_rate_hz) (const [**dp\_dsss\_burst\_receiver\_state\_t**](structdp__dsss__burst__receiver__state__t.md) \* state) <br>_The demodulator's Doppler-rate estimate, most recent burst._  |
|  bool | [**dp\_dsss\_burst\_receiver\_get\_frame\_valid**](#function-dp_dsss_burst_receiver_get_frame_valid) (const [**dp\_dsss\_burst\_receiver\_state\_t**](structdp__dsss__burst__receiver__state__t.md) \* state) <br>_Whether the most recent burst's frame passed its check._  |
|  size\_t | [**dp\_dsss\_burst\_receiver\_get\_min\_gap**](#function-dp_dsss_burst_receiver_get_min_gap) (const [**dp\_dsss\_burst\_receiver\_state\_t**](structdp__dsss__burst__receiver__state__t.md) \* state) <br>_Dead air a caller must leave BETWEEN bursts, edge to edge._  |
|  uint64\_t | [**dp\_dsss\_burst\_receiver\_get\_n\_bursts**](#function-dp_dsss_burst_receiver_get_n_bursts) (const [**dp\_dsss\_burst\_receiver\_state\_t**](structdp__dsss__burst__receiver__state__t.md) \* state) <br>_Bursts demodulated over this receiver's lifetime._  |
|  size\_t | [**dp\_dsss\_burst\_receiver\_get\_pending**](#function-dp_dsss_burst_receiver_get_pending) (const [**dp\_dsss\_burst\_receiver\_state\_t**](structdp__dsss__burst__receiver__state__t.md) \* state) <br>_Detections the capture holds whose burst has not yet completed._  |
|  uint64\_t | [**dp\_dsss\_burst\_receiver\_get\_preamble\_start**](#function-dp_dsss_burst_receiver_get_preamble_start) (const [**dp\_dsss\_burst\_receiver\_state\_t**](structdp__dsss__burst__receiver__state__t.md) \* state) <br>_Stream-absolute preamble start of the most recent burst, samples._  |
|  size\_t | [**dp\_dsss\_burst\_receiver\_get\_refine\_span**](#function-dp_dsss_burst_receiver_get_refine_span) (const [**dp\_dsss\_burst\_receiver\_state\_t**](structdp__dsss__burst__receiver__state__t.md) \* state) <br>_Candidate preamble offsets the refine stage searches._  |
|  size\_t | [**dp\_dsss\_burst\_receiver\_get\_retain\_span**](#function-dp_dsss_burst_receiver_get_retain_span) (const [**dp\_dsss\_burst\_receiver\_state\_t**](structdp__dsss__burst__receiver__state__t.md) \* state) <br>_Look-back that must stay reachable: refine span + one burst._  |
|  void | [**dp\_dsss\_burst\_receiver\_get\_state**](#function-dp_dsss_burst_receiver_get_state) (const [**dp\_dsss\_burst\_receiver\_state\_t**](structdp__dsss__burst__receiver__state__t.md) \* state, void \* blob) <br>_Serialize_ `state's` _cross-call state into_`blob` _(caller-owned,_[_**dp\_dsss\_burst\_receiver\_state\_bytes()**_](dsss__burst__receiver__core_8h.md#function-dp_dsss_burst_receiver_state_bytes) _long)._ |
|  size\_t | [**dp\_dsss\_burst\_receiver\_llrs**](#function-dp_dsss_burst_receiver_llrs) ([**dp\_dsss\_burst\_receiver\_state\_t**](structdp__dsss__burst__receiver__state__t.md) \* state, size\_t n, float \* out, size\_t max\_out) <br>_The SOFT bits of every burst the last push() returned._  |
|  size\_t | [**dp\_dsss\_burst\_receiver\_llrs\_max\_out**](#function-dp_dsss_burst_receiver_llrs_max_out) ([**dp\_dsss\_burst\_receiver\_state\_t**](structdp__dsss__burst__receiver__state__t.md) \* state, size\_t n) <br>_Max LLRs llrs() writes: frame bits x the bursts the last push returned._  |
|  size\_t | [**dp\_dsss\_burst\_receiver\_push**](#function-dp_dsss_burst_receiver_push) ([**dp\_dsss\_burst\_receiver\_state\_t**](structdp__dsss__burst__receiver__state__t.md) \* state, const float \_Complex \* x, size\_t x\_len, uint8\_t \* out, size\_t max\_out) <br>_Stream samples; return the payload of EVERY burst that completed._  |
|  size\_t | [**dp\_dsss\_burst\_receiver\_push\_max\_out**](#function-dp_dsss_burst_receiver_push_max_out) ([**dp\_dsss\_burst\_receiver\_state\_t**](structdp__dsss__burst__receiver__state__t.md) \* state, size\_t x\_len) <br>_Max bits push() can write for an input of_ `x_len` _samples._ |
|  void | [**dp\_dsss\_burst\_receiver\_reset**](#function-dp_dsss_burst_receiver_reset) ([**dp\_dsss\_burst\_receiver\_state\_t**](structdp__dsss__burst__receiver__state__t.md) \* state) <br>_Return to searching: drop the history and clear every read-back._  |
|  int | [**dp\_dsss\_burst\_receiver\_set\_state**](#function-dp_dsss_burst_receiver_set_state) ([**dp\_dsss\_burst\_receiver\_state\_t**](structdp__dsss__burst__receiver__state__t.md) \* state, const void \* blob) <br>_Restore cross-call state from_ `blob` _(replacing it)._ |
|  size\_t | [**dp\_dsss\_burst\_receiver\_state\_bytes**](#function-dp_dsss_burst_receiver_state_bytes) (const [**dp\_dsss\_burst\_receiver\_state\_t**](structdp__dsss__burst__receiver__state__t.md) \* state) <br>_Byte size of_ `state's` _blob (envelope + payload + child)._ |



























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_DSSS\_BURST\_RECEIVER\_STATE\_MAGIC**](dsss__burst__receiver__core_8h.md#define-dp_dsss_burst_receiver_state_magic)  `[**DP\_FOURCC**](dp__state_8h.md#define-dp_fourcc)('D', 'B', 'R', 'X')`<br>_Per-object envelope tag: "DBRX" (DsssBurstReceiver)._  |
| define  | [**DP\_DSSS\_BURST\_RECEIVER\_STATE\_VERSION**](dsss__burst__receiver__core_8h.md#define-dp_dsss_burst_receiver_state_version)  `8u`<br>_Layout version of the DsssBurstReceiver state blob. 8: the capture's search child is the correlator's search flavor ('CORL', #2752 3.4b)._  |

## Detailed Description


Composes the three certified burst objects behind one push(): acquisition SEARCHES the stream, a refine stage recovers the exact preamble start, and the demodulator produces the payload. It owns the hand-off between them  the epoch, the fold, and the look-back reaching back to a burst start that has already gone past  which is the part every caller previously redid by hand. See docs/design/dsss-burst-receiver.md.


Lifecycle: create, then push() repeatedly, then destroy. There is no step()/steps(): a burst is a frame, not a sample.



```C++
uint8_t acq[31] = { 1, 1, 1, 1, 1, 0, 0, 1, 1, 0, 1, 0, 0, 1, 0, 0,
                    0, 0, 1, 0, 1, 0, 1, 1, 1, 0, 1, 1, 0, 0, 0 };
uint8_t data[8] = { 1, 0, 1, 1, 0, 0, 1, 0 }, sb[13] = { 0 };
const dp_wfm_seq_t sync = { .kind = DP_WFM_SEQ_LITERAL, .bits = sb, .len = 13 };
const dp_wfm_seq_t body = { .kind = DP_WFM_SEQ_DATA, .len = 32 };
dp_wfm_frame_desc_t f;
dp_wfm_frame_fixed (&f, NULL, 0, &sync, &body, 1);  // sync|data:32|crc16
dp_dsss_burst_receiver_state_t *rx = dp_dsss_burst_receiver_create_desc (
    acq, 31, data, 8, &f, 4, 4, 1.0e6, 55.0, 0.0, 1e-3, 0.9, 0.0, 0.0, 10,
    NULL);
if (!rx)
  return 1;
float _Complex samples[256] = { 0 };   // the stream goes here
uint8_t bits[(13 + 32 + 16) * 4];      // frame_syms per burst: sync|payload|CRC
size_t n = dp_dsss_burst_receiver_push (rx, samples, 256, bits,
                                        sizeof bits);
(void)n;                               // the bits are the FRAME as received
dp_dsss_burst_receiver_destroy (rx);
```
 


    
## Public Functions Documentation




### function dp\_dsss\_burst\_receiver\_configure\_search\_raw 

_Pin the acquisition search grid, bypassing the auto-sizing._ 
```C++
int dp_dsss_burst_receiver_configure_search_raw (
    dp_dsss_burst_receiver_state_t * state,
    size_t doppler_bins,
    size_t n_noncoh
) 
```



The escape hatch for a caller who wants a specific (doppler\_bins, n\_noncoh) rather than the grid the cn0\_dbhz/pfa/pd sizing chooses. Forwards to the embedded engine unchanged.




**Parameters:**


* `state` Must be non-NULL. 
* `doppler_bins` Coherent depth to pin, in `[1, reps]`. 
* `n_noncoh` Non-coherent looks to combine. 



**Returns:**

0 on success; DP\_ERR\_INVALID if the grid is out of range (this receiver's capture or its engine refused it); DP\_ERR\_MEMORY if the engine's rebuild could not allocate (its prior grid stays). 
```C++
>>> import numpy as np
>>> from doppler.dsss import DsssBurstReceiver
>>> from doppler.wfm import Frame
>>> rng = np.random.default_rng(0)
>>> desc = Frame(sync=np.zeros(13, np.uint8), payload=np.zeros(3, np.uint8),
...              crc="crc16")     # 13 + 3 + 16 = 32 symbols a burst
>>> rx = DsssBurstReceiver(
...     rng.integers(0, 2, 31).astype(np.uint8),
...     rng.integers(0, 2, 8).astype(np.uint8), desc, reps=4, spc=4)
>>> rx.configure_search_raw(doppler_bins=1, n_noncoh=1)
```
 





        

<hr>



### function dp\_dsss\_burst\_receiver\_create\_desc 

_Create a receiver from the frame DESCRIPTION the transmitter spread, and no hand-counted frame length._ 
```C++
dp_dsss_burst_receiver_state_t * dp_dsss_burst_receiver_create_desc (
    const uint8_t * acq_code,
    size_t acq_code_len,
    const uint8_t * data_code,
    size_t data_code_len,
    const dp_wfm_frame_desc_t * frame,
    size_t reps,
    size_t spc,
    double chip_rate,
    double cn0_dbhz,
    double doppler_uncertainty,
    double pfa,
    double pd,
    double carrier_hz,
    double max_rate,
    size_t est_segments,
    const char ** why
) 
```



The sync word is the description's field 0, `frame_syms` its layout's length (both from [**dp\_wfm\_frame\_desc\_rx**](wfm__frame_8h.md#function-dp_wfm_frame_desc_rx)), and a frame's verdict is [**dp\_wfm\_frame\_check**](wfm__frame_8h.md#function-dp_wfm_frame_check)'s with the kernels of both CCSDS links, so a frame with nothing to check is never valid (decisions D3 and D4 of docs/design/rx-frame-description.md). The description is copied (without its sequences), so the caller may free it at once. This is the one constructor: acquisition, refine and demodulation composed behind one push(), with the look-back span DERIVED from the geometry rather than asked of the caller.




**Parameters:**


* `acq_code` preamble code, 0/1 chips. 
* `acq_code_len` its length, chips. 
* `data_code` payload spreading code, 0/1 chips. 
* `data_code_len` its length, chips. 
* `frame` the description (`const  dp_wfm_frame_desc_t *`). 
* `reps` preamble code repetitions. 
* `spc` samples per chip. 
* `chip_rate` chips per second. 
* `cn0_dbhz` design C/N0 for the acquisition, dB-Hz (or NaN). 
* `doppler_uncertainty` Doppler search half-range, Hz (0 = native, half a cycle a code period). 
* `pfa` false-alarm probability, in (0, 1). 
* `pd` detection probability, in (0, 1). 
* `carrier_hz` the RF carrier, Hz: the chip clock then moves with the Doppler found, and the window captured for a burst holds the longest one in the range searched. 0 = the clock is taken as nominal. Any other value must be above the Doppler range searched, which is `doppler_uncertainty` and at least half a cycle a code period. 
* `max_rate` the Doppler rate expected, cycles/sample^2. 
* `est_segments` partials per acquisition period. 
* `why` on a NULL return, a static sentence naming the fix; may be `NULL`. 



**Returns:**

the receiver, or NULL with `why` set.



```C++
const uint8_t   sb[3] = { 1, 0, 1 }, acq[7] = { 1, 1, 1, 0, 1, 0, 0 };
const uint8_t   dcode[4] = { 1, 0, 1, 1 };
const dp_wfm_seq_t sync = { .kind = DP_WFM_SEQ_LITERAL, .bits = sb, .len = 3 };
const dp_wfm_seq_t data = { .kind = DP_WFM_SEQ_DATA, .len = 8 };
dp_wfm_frame_desc_t f;
dp_wfm_frame_fixed (&f, NULL, 0, &sync, &data, 1); // sync|data:8|crc16
const char *why = NULL;
dp_dsss_burst_receiver_state_t *rx = dp_dsss_burst_receiver_create_desc (
    acq, 7, dcode, 4, &f, 3, 2, 1e6, 60.0, 0.0, 1e-3, 0.9, 0.0, 0.0, 10,
    &why);
if (!rx || rx->frame_syms != 3 + 8 + 16)
  return 1;
dp_dsss_burst_receiver_destroy (rx);
```
 


        

<hr>



### function dp\_dsss\_burst\_receiver\_create\_frame 

_Find each burst by its preamble, capture it and demodulate its frame, all behind one push()._ 
```C++
dp_dsss_burst_receiver_state_t * dp_dsss_burst_receiver_create_frame (
    const uint8_t * acq_code,
    size_t acq_code_len,
    const uint8_t * data_code,
    size_t data_code_len,
    const dp_wfm_frame_desc_t * frame,
    size_t reps,
    size_t spc,
    double chip_rate,
    double cn0_dbhz,
    double doppler_uncertainty,
    double pfa,
    double pd,
    double carrier_hz,
    double max_rate,
    size_t est_segments
) 
```



Give it the preamble and payload spreading codes and the frame description the transmitter spread (a `Frame` or `FrameDesc`): the frame's first field is the sync word the receiver correlates for and its layout is the frame's length, so no length is counted by hand. The description is copied, so it need not outlive the receiver. A description the receiver cannot use raises `ValueError` naming the rules. C: this is [**dp\_dsss\_burst\_receiver\_create\_desc()**](dsss__burst__receiver__core_8h.md#function-dp_dsss_burst_receiver_create_desc) without its `why` out-parameter, so a refusal is a NULL return; call the `_desc` form to be told why.




**Parameters:**


* `acq_code` preamble code, 0/1 chips. 
* `acq_code_len` its length, chips. 
* `data_code` payload spreading code, 0/1 chips. 
* `data_code_len` its length, chips. 
* `frame` the description (`const  dp_wfm_frame_desc_t *`). 
* `reps` preamble code repetitions. 
* `spc` samples per chip. 
* `chip_rate` chips per second. 
* `cn0_dbhz` design C/N0 for the acquisition, dB-Hz (or NaN). 
* `doppler_uncertainty` Doppler search half-range, Hz (0 = native, half a cycle a code period). 
* `pfa` false-alarm probability, in (0, 1). 
* `pd` detection probability, in (0, 1). 
* `carrier_hz` the RF carrier, Hz: the chip clock then moves with the Doppler found, and the window captured for a burst holds the longest one in the range searched. 0 = the clock is taken as nominal. Any other value must be above the Doppler range searched, which is `doppler_uncertainty` and at least half a cycle a code period. 
* `max_rate` the Doppler rate expected, cycles/sample^2. 
* `est_segments` partials per acquisition period. 



**Returns:**

the receiver, or NULL.



```C++
>>> import numpy as np
>>> from doppler.dsss import DsssBurstReceiver
>>> from doppler.wfm import Frame
>>> rng = np.random.default_rng(0)
>>> acq = rng.integers(0, 2, 31).astype(np.uint8)
>>> dat = rng.integers(0, 2, 8).astype(np.uint8)
>>> desc = Frame(sync=np.zeros(13, np.uint8), payload=np.zeros(3, np.uint8),
...              crc="crc16")     # the 32-symbol frame the burst carries
>>> rx = DsssBurstReceiver(acq, dat, desc, reps=4, spc=4)
>>> rx.n_bursts
0
```
 


        

<hr>



### function dp\_dsss\_burst\_receiver\_destroy 

_Destroy a dsss\_burst\_receiver instance and release all memory._ 
```C++
void dp_dsss_burst_receiver_destroy (
    dp_dsss_burst_receiver_state_t * state
) 
```





**Parameters:**


* `state` May be NULL. 




        

<hr>



### function dp\_dsss\_burst\_receiver\_events 

_The event record for each burst the last push() returned._ 
```C++
size_t dp_dsss_burst_receiver_events (
    dp_dsss_burst_receiver_state_t * state,
    size_t n,
    dp_dsss_br_event_t * out,
    size_t max_out
) 
```



Row `i` describes the payload at `out[i*frame_syms ...]` of that push. A single push can complete many bursts and each needs its own event, so these are a list rather than the scalar read-backs  those still exist and still describe the LAST burst, but they cannot speak for the others.


`checked`, `units`, `ok`, `corrected` and `symbols` are what the frame's own `check()` counts. With an outer code, `symbols` rises before frames are lost. The bits push() returned are as received, not repaired: `deframe()` gives the repaired ones.


Valid until the next push(), reset() or set\_state(). Deliberately not serialized: it describes one call, and keeping it out of the blob is what holds state\_bytes() to a pure function of configuration.




**Parameters:**


* `state` Must be non-NULL. 
* `n` Ignored. The record count is whatever the last push() produced, not something a caller chooses; this parameter exists because every variable-output method carries one, and the binding uses it only as a floor on the buffer it allocates. 
* `out` Records, caller-owned, `max_out` long. 
* `max_out` Capacity of `out`; see events\_max\_out(). 



**Returns:**

Records written to `out`  `min(events_max_out(), max_out)`. 
```C++
>>> import numpy as np
>>> from doppler.dsss import DsssBurstReceiver
>>> from doppler.wfm import Frame
>>> rng = np.random.default_rng(0)
>>> desc = Frame(sync=np.zeros(13, np.uint8), payload=np.zeros(3, np.uint8),
...              crc="crc16")     # 13 + 3 + 16 = 32 symbols a burst
>>> rx = DsssBurstReceiver(
...     rng.integers(0, 2, 31).astype(np.uint8),
...     rng.integers(0, 2, 8).astype(np.uint8), desc, reps=4, spc=4)
>>> bits = rx.push(np.zeros(4096, dtype=np.complex64))
>>> len(rx.events()) == bits.size // 32   # one record per payload
True
```
 





        

<hr>



### function dp\_dsss\_burst\_receiver\_events\_max\_out 

_Max records events() writes: one per burst the last push() returned._ 
```C++
size_t dp_dsss_burst_receiver_events_max_out (
    dp_dsss_burst_receiver_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

The number of bursts the most recent push() completed. 





        

<hr>



### function dp\_dsss\_burst\_receiver\_get\_cn0\_dbhz\_est 

_Acquisition's C/N0 estimate for the most recent burst._ 
```C++
double dp_dsss_burst_receiver_get_cn0_dbhz_est (
    const dp_dsss_burst_receiver_state_t * state
) 
```



Backed out of the detection hit's statistic, so it saturates at the code's autocorrelation-sidelobe floor at high C/N0; not a measurement on the decoded symbols; compare [**dp\_dsss\_burst\_receiver\_get\_demod\_cn0\_dbhz()**](dsss__burst__receiver__core_8h.md#function-dp_dsss_burst_receiver_get_demod_cn0_dbhz).




**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

C/N0, dB-Hz. 





        

<hr>



### function dp\_dsss\_burst\_receiver\_get\_demod\_cn0\_dbhz 

_The demodulator's C/N0 for the most recent burst._ 
```C++
double dp_dsss_burst_receiver_get_demod_cn0_dbhz (
    const dp_dsss_burst_receiver_state_t * state
) 
```



Measured on the decoded symbols, referred to the channel and corrected for the sub-chip start error (see the `demod_cn0_dbhz` field).




**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

C/N0, dB-Hz. 





        

<hr>



### function dp\_dsss\_burst\_receiver\_get\_demod\_timing\_chips 

_Burst-start error the demodulator measured, most recent burst._ 
```C++
double dp_dsss_burst_receiver_get_demod_timing_chips (
    const dp_dsss_burst_receiver_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

Signed start error, chips (the sub-sample remainder after whole samples were removed). 





        

<hr>



### function dp\_dsss\_burst\_receiver\_get\_doppler\_hz\_est 

_Signed coarse Doppler of the most recent burst, from acquisition._ 
```C++
double dp_dsss_burst_receiver_get_doppler_hz_est (
    const dp_dsss_burst_receiver_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

Doppler estimate, Hz. 





        

<hr>



### function dp\_dsss\_burst\_receiver\_get\_doppler\_res\_hz 

_Width of the coarse Doppler estimate (acquisition's bin), Hz._ 
```C++
double dp_dsss_burst_receiver_get_doppler_res_hz (
    const dp_dsss_burst_receiver_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

Doppler resolution, Hz. 





        

<hr>



### function dp\_dsss\_burst\_receiver\_get\_dropped 

_Samples of look-back the capture discarded while a queued burst still needed them_  _never refused input, which push() does not do. A LOST BURST, not a statistic_ _a lifetime count that survives reset()._
```C++
uint64_t dp_dsss_burst_receiver_get_dropped (
    const dp_dsss_burst_receiver_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

Dropped samples, lifetime; forwarded from the embedded capture. 





        

<hr>



### function dp\_dsss\_burst\_receiver\_get\_est\_freq\_hz 

_The demodulator's residual-frequency estimate, most recent burst._ 
```C++
double dp_dsss_burst_receiver_get_est_freq_hz (
    const dp_dsss_burst_receiver_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

Residual frequency, Hz. 





        

<hr>



### function dp\_dsss\_burst\_receiver\_get\_est\_rate\_hz 

_The demodulator's Doppler-rate estimate, most recent burst._ 
```C++
double dp_dsss_burst_receiver_get_est_rate_hz (
    const dp_dsss_burst_receiver_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

Doppler rate, Hz/s. 





        

<hr>



### function dp\_dsss\_burst\_receiver\_get\_frame\_valid 

_Whether the most recent burst's frame passed its check._ 
```C++
bool dp_dsss_burst_receiver_get_frame_valid (
    const dp_dsss_burst_receiver_state_t * state
) 
```



The verdict of the frame's own check(): its stages are undone, a codeword is repaired where it can be, and every check has to come out good. Always false for a frame with nothing to check. Cleared by reset(); not serialized.




**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

true if the last demodulated frame checked. 





        

<hr>



### function dp\_dsss\_burst\_receiver\_get\_min\_gap 

_Dead air a caller must leave BETWEEN bursts, edge to edge._ 
```C++
size_t dp_dsss_burst_receiver_get_min_gap (
    const dp_dsss_burst_receiver_state_t * state
) 
```



Derived by the embedded capture from the geometry (see [**dp\_burst\_capture\_state\_t::min\_gap**](structdp__burst__capture__state__t.md#variable-min_gap)); 0 is a real answer. With `carrier_hz` set it also holds behind the shortest burst in the Doppler range, whose chip clock runs fast.




**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

Minimum gap, samples. 





        

<hr>



### function dp\_dsss\_burst\_receiver\_get\_n\_bursts 

_Bursts demodulated over this receiver's lifetime._ 
```C++
uint64_t dp_dsss_burst_receiver_get_n_bursts (
    const dp_dsss_burst_receiver_state_t * state
) 
```



Survives reset() (set\_state() restores it). Differs from the capture's count of windows emitted by any window the demodulator refused.




**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

Lifetime burst count. 





        

<hr>



### function dp\_dsss\_burst\_receiver\_get\_pending 

_Detections the capture holds whose burst has not yet completed._ 
```C++
size_t dp_dsss_burst_receiver_get_pending (
    const dp_dsss_burst_receiver_state_t * state
) 
```



A queued burst is emitted by the push() that delivers its last sample plus the trailing context (retain\_span).




**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

Queued detections, forwarded from the embedded capture. 





        

<hr>



### function dp\_dsss\_burst\_receiver\_get\_preamble\_start 

_Stream-absolute preamble start of the most recent burst, samples._ 
```C++
uint64_t dp_dsss_burst_receiver_get_preamble_start (
    const dp_dsss_burst_receiver_state_t * state
) 
```



The scalar read-backs below all describe the LAST burst demodulated; events() has one record per burst of the last push(). Each reads 0 after create and reset().




**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

Sample index of the preamble, counted from the first sample pushed since create or reset(). 





        

<hr>



### function dp\_dsss\_burst\_receiver\_get\_refine\_span 

_Candidate preamble offsets the refine stage searches._ 
```C++
size_t dp_dsss_burst_receiver_get_refine_span (
    const dp_dsss_burst_receiver_state_t * state
) 
```



Bounds start-to-start separation of two bursts the claim rule keeps apart; it is not the gap between them (see get\_min\_gap()).




**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

Refine span, samples. 





        

<hr>



### function dp\_dsss\_burst\_receiver\_get\_retain\_span 

_Look-back that must stay reachable: refine span + one burst._ 
```C++
size_t dp_dsss_burst_receiver_get_retain_span (
    const dp_dsss_burst_receiver_state_t * state
) 
```



Also the minimum trailing context: a burst closer than this to the end of what has been pushed is not emitted until more samples arrive.




**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

Retain span, samples. 





        

<hr>



### function dp\_dsss\_burst\_receiver\_get\_state 

_Serialize_ `state's` _cross-call state into_`blob` _(caller-owned,_[_**dp\_dsss\_burst\_receiver\_state\_bytes()**_](dsss__burst__receiver__core_8h.md#function-dp_dsss_burst_receiver_state_bytes) _long)._
```C++
void dp_dsss_burst_receiver_get_state (
    const dp_dsss_burst_receiver_state_t * state,
    void * blob
) 
```



Carries n\_bursts and the last burst's read-backs, then the capture's nested blob (look-back, detection queue, acquisition). Not carried: the codes and geometry (create() restores them), the last push's events/LLRs, and `frame_valid`.




**Parameters:**


* `state` Must be non-NULL. 
* `blob` Caller-owned buffer. 




        

<hr>



### function dp\_dsss\_burst\_receiver\_llrs 

_The SOFT bits of every burst the last push() returned._ 
```C++
size_t dp_dsss_burst_receiver_llrs (
    dp_dsss_burst_receiver_state_t * state,
    size_t n,
    float * out,
    size_t max_out
) 
```



`crealf(sym * derot)` IS the log-likelihood ratio up to a scale, and the demodulator used to compute it, slice it to one bit and free it. A hard decision throws away roughly 2 dB of the coding gain a soft-input decoder exists to deliver (`mpsk_soft_demap`'s own docstring), which is what makes a coded burst worth coding.


Concatenated the same way push()'s payloads are, one row of `frame_syms` per burst: burst `i` starts at `i * frame_syms`, in the order events() reports. The convention is `mpsk_soft_demap`'s — positive means bit 0, so `L < 0` reproduces exactly the bits push() returned. Spans the WHOLE frame rather than the payload alone, because a code covers what its description says it covers.


Valid until the next push(), reset() or set\_state(); deliberately not serialized, for the same reason events() is not: it describes one call.




**Parameters:**


* `state` Receiver handle. 
* `n` Ignored — the count is the last push's, not a request. 
* `out` Receives the LLRs. 
* `max_out` Capacity of `out`; see llrs\_max\_out(). 



**Returns:**

LLRs written. 
```C++
>>> import numpy as np
>>> from doppler.dsss import DsssBurstReceiver
>>> from doppler.wfm import Frame
>>> rng = np.random.default_rng(0)
>>> desc = Frame(sync=np.zeros(13, np.uint8), payload=np.zeros(3, np.uint8),
...              crc="crc16")     # 13 + 3 + 16 = 32 symbols a burst
>>> rx = DsssBurstReceiver(
...     rng.integers(0, 2, 31).astype(np.uint8),
...     rng.integers(0, 2, 8).astype(np.uint8), desc, reps=4, spc=4)
>>> bits = rx.push(np.zeros(4096, dtype=np.complex64))
>>> len(bits), len(rx.llrs(rx.llrs_max_out(1)))   # nothing decoded
(0, 0)
```
 





        

<hr>



### function dp\_dsss\_burst\_receiver\_llrs\_max\_out 

_Max LLRs llrs() writes: frame bits x the bursts the last push returned._ 
```C++
size_t dp_dsss_burst_receiver_llrs_max_out (
    dp_dsss_burst_receiver_state_t * state,
    size_t n
) 
```





**Parameters:**


* `state` Receiver handle. 
* `n` Ignored, as in llrs(). 



**Returns:**

LLRs the last push() produced (`bursts * frame_syms`); 0 after create, reset() or set\_state(). 





        

<hr>



### function dp\_dsss\_burst\_receiver\_push 

_Stream samples; return the payload of EVERY burst that completed._ 
```C++
size_t dp_dsss_burst_receiver_push (
    dp_dsss_burst_receiver_state_t * state,
    const float _Complex * x,
    size_t x_len,
    uint8_t * out,
    size_t max_out
) 
```



Retains `x` in the history ring and feeds the embedded acquisition. When a detection fires, the refine stage correlates the whole preamble to recover the exact preamble start  the quantity acquisition structurally cannot report, its code phase being a lag modulo one code period  and the burst is demodulated once its last sample has arrived.


EVERY SAMPLE OF `x` IS CONSUMED, and every burst that completes is returned by the call that completed it. Payloads are concatenated, so burst `i` occupies `out` from `i*frame_syms`, and `events()` returns the matching record for each. Returning 0 is normal, not an error: it means no burst completed in this call.


This is the contract doppler#1008 broke. push() used to return at most one burst per call AND abandon the rest of its input to do it, so a block carrying several bursts lost all but the first  measured at 6/6 decoded with 333-sample blocks against 1/6 with one large one. The history ring is a contiguous window over the stream and is never reset between bursts, so a payload whose tail falls outside one call is completed by a later one.




**Parameters:**


* `state` Must be non-NULL. 
* `x` Input samples (cf32), `x_len` long. 
* `x_len` Number of input samples. 
* `out` Payload bits, caller-owned, `max_out` long. 
* `max_out` Capacity of `out`; see push\_max\_out(). 



**Returns:**

Bits written to `out`  `n_bursts_returned * frame_syms`. 
```C++
>>> import numpy as np
>>> from doppler.dsss import DsssBurstReceiver
>>> from doppler.wfm import Frame
>>> rng = np.random.default_rng(0)
>>> desc = Frame(sync=np.zeros(13, np.uint8), payload=np.zeros(3, np.uint8),
...              crc="crc16")     # 13 + 3 + 16 = 32 symbols a burst
>>> rx = DsssBurstReceiver(
...     rng.integers(0, 2, 31).astype(np.uint8),
...     rng.integers(0, 2, 8).astype(np.uint8), desc, reps=4, spc=4)
>>> bits = rx.push(np.zeros(4096, dtype=np.complex64))
>>> bits.size            # silence carries no burst
0
```
 





        

<hr>



### function dp\_dsss\_burst\_receiver\_push\_max\_out 

_Max bits push() can write for an input of_ `x_len` _samples._
```C++
size_t dp_dsss_burst_receiver_push_max_out (
    dp_dsss_burst_receiver_state_t * state,
    size_t x_len
) 
```



push() returns EVERY burst it completed, so the bound scales with the input: distinct bursts cannot overlap, so they are at least one window apart, and a push of `x_len` samples can complete at most `x_len/window_len + 1` of them  plus every detection already queued from an earlier call, which is `q_cap`.




**Parameters:**


* `state` Must be non-NULL. 
* `x_len` Number of input samples the caller is about to push. 



**Returns:**

`(x_len/window_len + 1 + q_cap) * frame_syms`. 





        

<hr>



### function dp\_dsss\_burst\_receiver\_reset 

_Return to searching: drop the history and clear every read-back._ 
```C++
void dp_dsss_burst_receiver_reset (
    dp_dsss_burst_receiver_state_t * state
) 
```



Resets the embedded acquisition, discards the retained look-back, and clears all the event fields, so a fresh stream cannot inherit the previous burst's verdict. The lifetime counters (`n_bursts`, `dropped`) deliberately survive  a reset that zeroed them could hide that this receiver had already lost samples. Construction parameters are untouched.




**Parameters:**


* `state` Must be non-NULL. 
```C++
>>> import numpy as np
>>> from doppler.dsss import DsssBurstReceiver
>>> from doppler.wfm import Frame
>>> rng = np.random.default_rng(0)
>>> desc = Frame(sync=np.zeros(13, np.uint8), payload=np.zeros(3, np.uint8),
...              crc="crc16")     # 13 + 3 + 16 = 32 symbols a burst
>>> rx = DsssBurstReceiver(
...     rng.integers(0, 2, 31).astype(np.uint8),
...     rng.integers(0, 2, 8).astype(np.uint8), desc, reps=4, spc=4)
>>> _ = rx.push(np.zeros(1024, dtype=np.complex64))
>>> rx.reset()
```
 




        

<hr>



### function dp\_dsss\_burst\_receiver\_set\_state 

_Restore cross-call state from_ `blob` _(replacing it)._
```C++
int dp_dsss_burst_receiver_set_state (
    dp_dsss_burst_receiver_state_t * state,
    const void * blob
) 
```



Clears the last push's events and LLRs, and `frame_valid:` it is not in the blob, and this instance's last verdict would otherwise sit beside read-backs restored from another stream (doppler#2642). A rejected outer envelope changes nothing, but this object's scalars are written before the capture's child blob is checked, so a rejected child leaves them already restored.




**Parameters:**


* `state` Must be non-NULL; built with the same configuration as the blob's source. 
* `blob` A blob produced by [**dp\_dsss\_burst\_receiver\_get\_state()**](dsss__burst__receiver__core_8h.md#function-dp_dsss_burst_receiver_get_state). 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID if the envelope or any child rejects. 





        

<hr>



### function dp\_dsss\_burst\_receiver\_state\_bytes 

_Byte size of_ `state's` _blob (envelope + payload + child)._
```C++
size_t dp_dsss_burst_receiver_state_bytes (
    const dp_dsss_burst_receiver_state_t * state
) 
```



A pure function of configuration, so a blob restores into any instance built the same way.




**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

Envelope + 2 uint64 + 7 doubles + the capture's blob size. 





        

<hr>
## Macro Definition Documentation





### define DP\_DSSS\_BURST\_RECEIVER\_STATE\_MAGIC 

_Per-object envelope tag: "DBRX" (DsssBurstReceiver)._ 
```C++
#define DP_DSSS_BURST_RECEIVER_STATE_MAGIC `DP_FOURCC ('D', 'B', 'R', 'X')`
```




<hr>



### define DP\_DSSS\_BURST\_RECEIVER\_STATE\_VERSION 

_Layout version of the DsssBurstReceiver state blob. 8: the capture's search child is the correlator's search flavor ('CORL', #2752 3.4b)._ 
```C++
#define DP_DSSS_BURST_RECEIVER_STATE_VERSION `8u`
```




<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/dsss_burst_receiver/dsss_burst_receiver_core.h`

