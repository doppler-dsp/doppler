

# File async\_dsss\_pool\_core.h



[**FileList**](files.md) **>** [**async\_dsss\_pool**](dir_8a6668f3097fb7847a23b1f65b3df26f.md) **>** [**async\_dsss\_pool\_core.h**](async__dsss__pool__core_8h.md)

[Go to the source code of this file](async__dsss__pool__core_8h_source.md)

_AsyncDsssPool_  _N AsyncDsssReceivers on one stream under a controller (docs/design/async-dsss-receiver.md §5-§8)._[More...](#detailed-description)

* `#include "doppler/clib_common.h"`
* `#include "doppler/jm_perf.h"`
* `#include "doppler/dp_parallel.h"`
* `#include "doppler/dp_state.h"`
* `#include "doppler/dp_tlm/dp_tlm_core.h"`
* `#include "doppler/async_dsss_receiver/async_dsss_receiver_core.h"`
* `#include "doppler/dll/dll_core.h"`
* `#include "doppler/lo/lo_core.h"`
* `#include "doppler/RateConverter/RateConverter_core.h"`
* `#include "doppler/mpsk_receiver/mpsk_receiver_core.h"`
* `#include "doppler/cic/cic_core.h"`
* `#include "doppler/resample/resample_core.h"`
* `#include "doppler/psd/psd_core.h"`
* `#include "doppler/detection/detection_core.h"`
* `#include "doppler/spectral/spectral_core.h"`
* `#include "doppler/doppler_channel/doppler_channel_core.h"`
* `#include "doppler/correlator/correlator_core.h"`
* `#include "doppler/fft/fft_core.h"`
* `#include "doppler/acc_trace/acc_trace_core.h"`
* `#include "doppler/carrier_acq/carrier_acq_core.h"`
* `#include "doppler/resamp/resamp_core.h"`
* `#include "doppler/hbdecim/hbdecim_core.h"`
* `#include "doppler/carrier_nda/carrier_nda_core.h"`
* `#include "doppler/ppe/ppe_core.h"`
* `#include "doppler/correlation/correlation_core.h"`
* `#include "doppler/wfm/wfm_frame.h"`
* `#include "doppler/ccsds/ccsds_415_frame.h"`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_async\_dsss\_pool\_state\_t**](structdp__async__dsss__pool__state__t.md) <br>_AsyncDsssPool state._  |






















## Public Functions

| Type | Name |
| ---: | :--- |
|  size\_t | [**dp\_async\_dsss\_pool\_bad\_frames**](#function-dp_async_dsss_pool_bad_frames) (const [**dp\_async\_dsss\_pool\_state\_t**](structdp__async__dsss__pool__state__t.md) \* state, size\_t receiver) <br>_Frames one receiver found whose check failed._  |
|  [**dp\_async\_dsss\_pool\_state\_t**](structdp__async__dsss__pool__state__t.md) \* | [**dp\_async\_dsss\_pool\_create**](#function-dp_async_dsss_pool_create) (const uint8\_t \* code, size\_t code\_len, size\_t n\_receivers, double chip\_rate, double symbol\_rate, double sample\_rate, int m, double cn0\_dbhz, double pfa, double pd, double doppler\_uncertainty, size\_t segments, size\_t sps, int differential, double refine\_max\_error\_db, size\_t refine\_samples\_per\_symbol, double refine\_design\_margin\_db, size\_t refine\_n\_fft, size\_t refine\_zero\_pad, bool refine\_sequential, size\_t refine\_max\_n\_blocks, double carrier\_freq\_hz, double fade\_hold\_s, bool reacquire, const [**dp\_wfm\_frame\_desc\_t**](structdp__wfm__frame__desc__t.md) \* frame, double doppler\_rate, int threads, bool refine, int max\_errors, size\_t target\_errors, double conf) <br>[_**dp\_async\_dsss\_pool\_create\_why()**_](async__dsss__pool__core_8h.md#function-dp_async_dsss_pool_create_why) _without the sentence: the same pool, and NULL in the same cases._ |
|  [**dp\_async\_dsss\_pool\_state\_t**](structdp__async__dsss__pool__state__t.md) \* | [**dp\_async\_dsss\_pool\_create\_ccsds415**](#function-dp_async_dsss_pool_create_ccsds415) (const uint8\_t \* code, size\_t code\_len, size\_t n\_receivers, double carrier\_freq\_hz, double sample\_rate, double symbol\_rate, int threads, const char \*\* why) <br>_Receive several satellites' CCSDS 415.1-B-1 links at once and read their frames, with only the settings that link leaves open: the_ `Ccsds415Pool` _view (_[_**doppler/ccsds/ccsds\_415.h**_](ccsds__415_8h.md) _)._ |
|  [**dp\_async\_dsss\_pool\_state\_t**](structdp__async__dsss__pool__state__t.md) \* | [**dp\_async\_dsss\_pool\_create\_why**](#function-dp_async_dsss_pool_create_why) (const uint8\_t \* code, size\_t code\_len, size\_t n\_receivers, double chip\_rate, double symbol\_rate, double sample\_rate, int m, double cn0\_dbhz, double pfa, double pd, double doppler\_uncertainty, size\_t segments, size\_t sps, int differential, double refine\_max\_error\_db, size\_t refine\_samples\_per\_symbol, double refine\_design\_margin\_db, size\_t refine\_n\_fft, size\_t refine\_zero\_pad, bool refine\_sequential, size\_t refine\_max\_n\_blocks, double carrier\_freq\_hz, double fade\_hold\_s, bool reacquire, const [**dp\_wfm\_frame\_desc\_t**](structdp__wfm__frame__desc__t.md) \* frame, double doppler\_rate, int threads, bool refine, int max\_errors, size\_t target\_errors, double conf, const char \*\* why) <br>_Receive several satellites' CCSDS 415.1-B-1 links at once and read their frames:_ `AsyncDsssPool(code)` _is the whole call._ |
|  void | [**dp\_async\_dsss\_pool\_destroy**](#function-dp_async_dsss_pool_destroy) ([**dp\_async\_dsss\_pool\_state\_t**](structdp__async__dsss__pool__state__t.md) \* state) <br>_Destroy a pool and every receiver._  |
|  void | [**dp\_async\_dsss\_pool\_end**](#function-dp_async_dsss_pool_end) ([**dp\_async\_dsss\_pool\_state\_t**](structdp__async__dsss__pool__state__t.md) \* state) <br>_The recording is over: bring out what is still inside, and make every receiver's good\_frames(), bad\_frames() and fer() final._  |
|  int | [**dp\_async\_dsss\_pool\_enough**](#function-dp_async_dsss_pool_enough) (const [**dp\_async\_dsss\_pool\_state\_t**](structdp__async__dsss__pool__state__t.md) \* state, size\_t receiver) <br>_Non-zero once one receiver has counted_ `target_errors` _bad frames, enough for its fer() to be a good estimate._ |
|  [**dp\_rate\_interval\_t**](structdp__rate__interval__t.md) | [**dp\_async\_dsss\_pool\_fer**](#function-dp_async_dsss_pool_fer) (const [**dp\_async\_dsss\_pool\_state\_t**](structdp__async__dsss__pool__state__t.md) \* state, size\_t receiver) <br>_One receiver's frame error rate, with its exact interval:_ [_**dp\_async\_dsss\_receiver\_fer()**_](async__dsss__receiver__core_8h.md#function-dp_async_dsss_receiver_fer) _, a lower limit._ |
|  size\_t | [**dp\_async\_dsss\_pool\_frame\_bits**](#function-dp_async_dsss_pool_frame_bits) (const [**dp\_async\_dsss\_pool\_state\_t**](structdp__async__dsss__pool__state__t.md) \* state, size\_t receiver, size\_t i, uint8\_t \* out, size\_t max\_out, const char \*\* why) <br>_The whole frame, decoded, as_ [_**dp\_async\_dsss\_receiver\_frame\_bits()**_](async__dsss__receiver__core_8h.md#function-dp_async_dsss_receiver_frame_bits) _gives it._ |
|  size\_t | [**dp\_async\_dsss\_pool\_frame\_bits\_max\_out**](#function-dp_async_dsss_pool_frame_bits_max_out) (const [**dp\_async\_dsss\_pool\_state\_t**](structdp__async__dsss__pool__state__t.md) \* state) <br>_Room for any whole frame of the last push(), in bits._  |
|  size\_t | [**dp\_async\_dsss\_pool\_frame\_data**](#function-dp_async_dsss_pool_frame_data) (const [**dp\_async\_dsss\_pool\_state\_t**](structdp__async__dsss__pool__state__t.md) \* state, size\_t receiver, size\_t i, uint8\_t \* out, size\_t max\_out, const char \*\* why) <br>_A frame's payload: the bits of its data field, decoded._  |
|  size\_t | [**dp\_async\_dsss\_pool\_frame\_data\_max\_out**](#function-dp_async_dsss_pool_frame_data_max_out) (const [**dp\_async\_dsss\_pool\_state\_t**](structdp__async__dsss__pool__state__t.md) \* state) <br>_Room for the data of any frame of the last push(), in bits._  |
|  size\_t | [**dp\_async\_dsss\_pool\_frames**](#function-dp_async_dsss_pool_frames) (const [**dp\_async\_dsss\_pool\_state\_t**](structdp__async__dsss__pool__state__t.md) \* state, size\_t receiver, [**dp\_frame\_reader\_row\_t**](structdp__frame__reader__row__t.md) \* out, size\_t max\_out) <br>_The good frames of one receiver that ended in the last push(), one row each._  |
|  size\_t | [**dp\_async\_dsss\_pool\_frames\_max\_out**](#function-dp_async_dsss_pool_frames_max_out) (const [**dp\_async\_dsss\_pool\_state\_t**](structdp__async__dsss__pool__state__t.md) \* state) <br>_The most rows frames() can return: the largest count any receiver has for the last push()._  |
|  size\_t | [**dp\_async\_dsss\_pool\_get\_coherent\_bins**](#function-dp_async_dsss_pool_get_coherent_bins) (const [**dp\_async\_dsss\_pool\_state\_t**](structdp__async__dsss__pool__state__t.md) \* state) <br>_The receivers' slow-time depth D, epochs per coherent block (_ [_**dp\_async\_dsss\_receiver\_get\_coherent\_bins()**_](async__dsss__receiver__core_8h.md#function-dp_async_dsss_receiver_get_coherent_bins) _); alike for all._ |
|  double | [**dp\_async\_dsss\_pool\_get\_conf**](#function-dp_async_dsss_pool_get_conf) (const [**dp\_async\_dsss\_pool\_state\_t**](structdp__async__dsss__pool__state__t.md) \* state) <br>_Confidence of fer()'s interval._  |
|  double | [**dp\_async\_dsss\_pool\_get\_fade\_hold\_s**](#function-dp_async_dsss_pool_get_fade_hold_s) (const [**dp\_async\_dsss\_pool\_state\_t**](structdp__async__dsss__pool__state__t.md) \* state) <br>_The hold time in force, seconds:_ `fade_hold_s` _._ |
|  int | [**dp\_async\_dsss\_pool\_get\_max\_errors**](#function-dp_async_dsss_pool_get_max_errors) (const [**dp\_async\_dsss\_pool\_state\_t**](structdp__async__dsss__pool__state__t.md) \* state) <br>_Wrong bits a frame's marker may have and still be found, the same for every receiver._  |
|  void | [**dp\_async\_dsss\_pool\_get\_state**](#function-dp_async_dsss_pool_get_state) (const [**dp\_async\_dsss\_pool\_state\_t**](structdp__async__dsss__pool__state__t.md) \* state, void \* blob) <br>_Write the state into_ `blob:` _the clock, the release counts, the thread count (a mutator's value, #2022), the samples carried to the next whole period, the ghost rule's history (each receiver's carriers and code-lock flags over its window), and each receiver's state, and the search's, which carries the exclusions the controller gave it. The last push's symbols do not travel._ |
|  size\_t | [**dp\_async\_dsss\_pool\_get\_target\_errors**](#function-dp_async_dsss_pool_get_target_errors) (const [**dp\_async\_dsss\_pool\_state\_t**](structdp__async__dsss__pool__state__t.md) \* state) <br>_Bad frames after which_ `enough` _reads true._ |
|  int | [**dp\_async\_dsss\_pool\_get\_threads**](#function-dp_async_dsss_pool_get_threads) (const [**dp\_async\_dsss\_pool\_state\_t**](structdp__async__dsss__pool__state__t.md) \* state) <br>_Workers push() steps the receivers on, the calling thread included: what set\_threads() asked for, at most n\_receivers + 1 (1 for one receiver), and the online cores for 0. Where a dwell of the search ends, the search uses the requested count instead._  |
|  int | [**dp\_async\_dsss\_pool\_ghost\_of**](#function-dp_async_dsss_pool_ghost_of) (const [**dp\_async\_dsss\_pool\_state\_t**](structdp__async__dsss__pool__state__t.md) \* state, size\_t i, size\_t j) <br>_Whether receiver_ `j` _tracks a Doppler-offset sidelobe of receiver_`i's` _signal, by the controller's ghost rule (header step 3) over the history it holds now._ |
|  size\_t | [**dp\_async\_dsss\_pool\_good\_frames**](#function-dp_async_dsss_pool_good_frames) (const [**dp\_async\_dsss\_pool\_state\_t**](structdp__async__dsss__pool__state__t.md) \* state, size\_t receiver) <br>_Frames one receiver gave out whose check passed._  |
|  size\_t | [**dp\_async\_dsss\_pool\_push**](#function-dp_async_dsss_pool_push) ([**dp\_async\_dsss\_pool\_state\_t**](structdp__async__dsss__pool__state__t.md) \* state, const float \_Complex \* x, size\_t x\_len) <br>_Step every receiver on one block, running the controller at every group of code periods it completes._  |
|  [**dp\_async\_dsss\_receiver\_state\_t**](structdp__async__dsss__receiver__state__t.md) \* | [**dp\_async\_dsss\_pool\_receiver**](#function-dp_async_dsss_pool_receiver) (const [**dp\_async\_dsss\_pool\_state\_t**](structdp__async__dsss__pool__state__t.md) \* state, size\_t receiver) <br>_Borrow receiver_ `receiver` _, for C-only configuration: its chain settings (_[_**dp\_async\_dsss\_receiver\_configure\_chain\_raw()**_](async__dsss__receiver__core_8h.md#function-dp_async_dsss_receiver_configure_chain_raw) _), which every chain it builds keeps._ |
|  void | [**dp\_async\_dsss\_pool\_reset**](#function-dp_async_dsss_pool_reset) ([**dp\_async\_dsss\_pool\_state\_t**](structdp__async__dsss__pool__state__t.md) \* state) <br>_Every receiver back to idle and the search to no exclusions; the clock, the release counts, the search's period count and the ghost history back to 0._  |
|  int | [**dp\_async\_dsss\_pool\_set\_fade\_hold\_s**](#function-dp_async_dsss_pool_set_fade_hold_s) ([**dp\_async\_dsss\_pool\_state\_t**](structdp__async__dsss__pool__state__t.md) \* state, double fade\_hold\_s) <br>_Change how long each receiver holds on when its signal disappears:_ `fade_hold_s` _, while it runs._ |
|  int | [**dp\_async\_dsss\_pool\_set\_state**](#function-dp_async_dsss_pool_set_state) ([**dp\_async\_dsss\_pool\_state\_t**](structdp__async__dsss__pool__state__t.md) \* state, const void \* blob) <br>_Restore the state, whole or not at all._ `DP_ERR_INVALID` _on a blob of another object or version, another receiver count, a carry of a group (DP\_ASYNC\_DSSS\_POOL\_PERIODS\_PER\_JOIN periods) or more, a ghost history control() cannot leave (a length past the window, a flag other than 0 or 1, a nonzero entry outside a ring's span, or a history on a receiver not tracking), or a receiver blob its receiver refuses; a refusal leaves the pool and every receiver as they were._ |
|  int | [**dp\_async\_dsss\_pool\_set\_telemetry**](#function-dp_async_dsss_pool_set_telemetry) ([**dp\_async\_dsss\_pool\_state\_t**](structdp__async__dsss__pool__state__t.md) \* state, [**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* tlm, const char \* prefix, uint32\_t decim) <br>_Attach (or detach) a telemetry context across every receiver._  |
|  int | [**dp\_async\_dsss\_pool\_set\_threads**](#function-dp_async_dsss_pool_set_threads) ([**dp\_async\_dsss\_pool\_state\_t**](structdp__async__dsss__pool__state__t.md) \* state, int n) <br>_Set the workers push() steps the receivers on._  |
|  size\_t | [**dp\_async\_dsss\_pool\_state\_bytes**](#function-dp_async_dsss_pool_state_bytes) (const [**dp\_async\_dsss\_pool\_state\_t**](structdp__async__dsss__pool__state__t.md) \* state) <br>_Bytes in the blob_ [_**dp\_async\_dsss\_pool\_get\_state()**_](async__dsss__pool__core_8h.md#function-dp_async_dsss_pool_get_state) _writes: the envelope, the pool's own fields, and every receiver's own blob._ |
|  [**dp\_async\_dsss\_receiver\_status\_t**](structdp__async__dsss__receiver__status__t.md) | [**dp\_async\_dsss\_pool\_status**](#function-dp_async_dsss_pool_status) (const [**dp\_async\_dsss\_pool\_state\_t**](structdp__async__dsss__pool__state__t.md) \* state, size\_t receiver) <br>_Receiver_ `receiver's` _status, now._ |
|  size\_t | [**dp\_async\_dsss\_pool\_symbols**](#function-dp_async_dsss_pool_symbols) (const [**dp\_async\_dsss\_pool\_state\_t**](structdp__async__dsss__pool__state__t.md) \* state, size\_t receiver, float \_Complex \* out, size\_t max\_out) <br>_The symbols receiver_ `receiver` _emitted during the last push()._ |
|  size\_t | [**dp\_async\_dsss\_pool\_symbols\_max\_out**](#function-dp_async_dsss_pool_symbols_max_out) (const [**dp\_async\_dsss\_pool\_state\_t**](structdp__async__dsss__pool__state__t.md) \* state) <br>_The most symbols symbols() can return: the largest count any receiver emitted during the last push()._  |



























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_ASYNC\_DSSS\_POOL\_GHOST\_EPS\_HZ**](async__dsss__pool__core_8h.md#define-dp_async_dsss_pool_ghost_eps_hz)  `10.0`<br> |
| define  | [**DP\_ASYNC\_DSSS\_POOL\_GHOST\_LOCK\_FRAC**](async__dsss__pool__core_8h.md#define-dp_async_dsss_pool_ghost_lock_frac)  `0.2`<br> |
| define  | [**DP\_ASYNC\_DSSS\_POOL\_GHOST\_STILL\_HZ**](async__dsss__pool__core_8h.md#define-dp_async_dsss_pool_ghost_still_hz)  `10.0`<br> |
| define  | [**DP\_ASYNC\_DSSS\_POOL\_GHOST\_WINDOW\_S**](async__dsss__pool__core_8h.md#define-dp_async_dsss_pool_ghost_window_s)  `0.2`<br> |
| define  | [**DP\_ASYNC\_DSSS\_POOL\_MAX\_RECEIVERS**](async__dsss__pool__core_8h.md#define-dp_async_dsss_pool_max_receivers)  `[**DP\_ASYNC\_DSSS\_RX\_MAX\_PEAKS**](async__dsss__receiver__core_8h.md#define-dp_async_dsss_rx_max_peaks)`<br> |
| define  | [**DP\_ASYNC\_DSSS\_POOL\_NO\_RECEIVER**](async__dsss__pool__core_8h.md#define-dp_async_dsss_pool_no_receiver)  `(-1)`<br> |
| define  | [**DP\_ASYNC\_DSSS\_POOL\_PERIODS\_PER\_JOIN**](async__dsss__pool__core_8h.md#define-dp_async_dsss_pool_periods_per_join)  `16u`<br> |
| define  | [**DP\_ASYNC\_DSSS\_POOL\_STATE\_MAGIC**](async__dsss__pool__core_8h.md#define-dp_async_dsss_pool_state_magic)  `[**DP\_FOURCC**](dp__state_8h.md#define-dp_fourcc) ('A', 'D', 'P', 'L')`<br> |
| define  | [**DP\_ASYNC\_DSSS\_POOL\_STATE\_VERSION**](async__dsss__pool__core_8h.md#define-dp_async_dsss_pool_state_version)  `/* multi line expression */`<br> |

## Detailed Description


The pool owns one search and N receivers that each hold one signal (docs/design/async-dsss-receiver.md §5). A pooled receiver has no search of its own: holding nothing, it is idle (DP\_ASYNC\_DSSS\_RX\_IDLE) and costs nothing until the controller seeds it. The search is a receiver in search-only mode ([**dp\_async\_dsss\_receiver\_set\_search\_only()**](async__dsss__receiver__private_8h.md#function-dp_async_dsss_receiver_set_search_only)): it runs the receivers' own pick on each dwell and reports the survivors instead of seeding itself. N idle receivers therefore cost one search, not N.



* **One search, while any receiver is idle.** push() feeds each whole code period to the search first, its tiles across the workers, and only while some receiver is idle: with every receiver holding there is nobody to hand a detection to, so it stops, and a fresh search starts on the period one is free.
* **Then the receivers, in parallel.** The same periods go to every receiver, one per task on the `dp_parallel` workers when at least two hold a signal (idle ones cost nothing, so they run inline). A receiver touches only its own state, so the result does not depend on the thread count: one thread and N give the same bytes.
* **Then the controller, serially, once a group of DP\_ASYNC\_DSSS\_POOL\_PERIODS\_PER\_JOIN code periods.** A receiver is fed exactly one code period (`code_len * sample_rate / chip_rate` samples, its floor when that is not whole) per call, the search and the receivers a group of those periods at a time, the workers joined once a group, on the grid of the samples pushed since create, reset or end; push() keeps what is left past the last whole group and feeds it with the next push. Every call and every controller step is then a position in the stream, not a call boundary, so any blocking of one stream gives the same receivers, the same releases and the same symbols. The cost is latency: up to one group of a push waits for the next, and a release or a seed comes up to a group's periods less one after the period that called for it. It reads every receiver's status() and:
  * **releases the lost.** A receiver whose release rule fired (the emitter left, or the seed never locked) goes back to idle, and `released_lost` counts it. With `reacquire` the receiver lets go by itself, on its symbol lock alone; without it, it is lost once both lock flags are down, and the controller resets it.
  * **resolves duplicates.** Two receivers that hold a signal (refining or tracking) within one chip of each other's code phase, circularly, hold the same signal. The one that keeps it is the one tracking over the one refining, then the one in its state longer (status().state\_samples: the first to lock), then the higher status().cn0\_dbhz\_est  the C/N0 the search estimated at its seed, not a live one: the receiver keeps none while tracking  then the lower index. The other is reset to idle.
  * **releases ghosts.** A receiver can take a strong emitter's Doppler-offset sidelobe, hundreds of chips from the emitter's own phase, where the duplicate key cannot see it: it despreads the emitter's own data. Two of its traits give it away together (doppler#2529), each over the same trailing window of [**DP\_ASYNC\_DSSS\_POOL\_GHOST\_WINDOW\_S**](async__dsss__pool__core_8h.md#define-dp_async_dsss_pool_ghost_window_s) of whole code periods, both receivers tracking throughout:
    * its carrier moves in lockstep with a stronger holder's (a higher status().cn0\_dbhz\_est: stronger at its seed, as the search estimated it, since no receiver keeps a running estimate), a whole nonzero number k of lattice steps away: the carrier delta's mean is within [**DP\_ASYNC\_DSSS\_POOL\_GHOST\_EPS\_HZ**](async__dsss__pool__core_8h.md#define-dp_async_dsss_pool_ghost_eps_hz) of k times chip\_rate / (2 code\_len), and its standard deviation below [**DP\_ASYNC\_DSSS\_POOL\_GHOST\_STILL\_HZ**](async__dsss__pool__core_8h.md#define-dp_async_dsss_pool_ghost_still_hz). A sidelobe sits on its parent's carrier a tile away, and the carrier loop, updating once a code period from a squaring combine, reads that modulo half the epoch rate. Two emitters' carriers move apart.
    * its Dll holds code lock in fewer than [**DP\_ASYNC\_DSSS\_POOL\_GHOST\_LOCK\_FRAC**](async__dsss__pool__core_8h.md#define-dp_async_dsss_pool_ghost_lock_frac) of the window's periods: a sidelobe is not the code's triangle. Neither alone will do: a distinct emitter can co-move with another on the lattice (but holds code lock), and a true track near the floor loses code lock (but its carrier is its own). A ghost on its parent's own carrier (k = 0) is not this rule's: a true emitter sharing a stronger one's carrier looks the same (docs/design/async-dsss-receiver.md §8). It leaves by the loss release, and is held while it decodes its parent's data (its symbol lock up). [**dp\_async\_dsss\_pool\_ghost\_of()**](async__dsss__pool__core_8h.md#function-dp_async_dsss_pool_ghost_of) is the test. The ghost is reset to idle, its ring emptied. Whether the search seeds that cell again is the search's sidelobe rule ([**dp\_async\_dsss\_receiver\_set\_rank()**](async__dsss__receiver__core_8h.md#function-dp_async_dsss_receiver_set_rank)): it models one clean code period, and a data transition in the parent's epoch can read its sidelobes far above that, where only the gate stands, so a re-seed is a rate, not excluded (doppler#3263 measures it).


  * **seeds the idle receivers.** The search's picks of the period just fed, strongest first, go to the idle receivers in index order ([**dp\_async\_dsss\_receiver\_seed()**](async__dsss__receiver__core_8h.md#function-dp_async_dsss_receiver_seed)), each with its code phase at the receivers' next sample. A receiver whose refine declines its seed is idle again by itself. That seed's phase was excluded from the search until then, so it comes back only if a later dwell finds it.
  * **sets the search's levers.** Every holder's code phase, the ones just seeded included, becomes the search's exclusions ([**dp\_async\_dsss\_receiver\_set\_exclusions()**](async__dsss__receiver__core_8h.md#function-dp_async_dsss_receiver_set_exclusions)), so it never names a signal already held, and its pick count is the receivers still idle (one while none is, when the search is not fed). Both take effect at its next dwell.


* **Reports.** status() is a receiver's status now, symbols() the symbols it emitted during the last push(); both are as of the last whole period fed, since the controller runs right after it, so a released receiver never reads lost.




Each restart of the search aligns its dwells to the block grid of the pool's stream (a fresh search is reset at its first period).


Lifecycle: create, then push() any number of times, reset() at any point, destroy.



```C++
>>> import numpy as np
>>> from doppler.dsss import AsyncDsssPool
>>> from doppler.wfm import Gold
>>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
>>> pool = AsyncDsssPool(code, n_receivers=3, chip_rate=3.069e6,
...                      symbol_rate=2700.0, sample_rate=6.138e6,
...                      doppler_uncertainty=500.0, threads=1, frame=None)
>>> pool.n_receivers
3
>>> pool.push(np.zeros(4096, dtype=np.complex64))   # holders: none
0
>>> [pool.status(i).state for i in range(3)]         # all idle
[3, 3, 3]
```
 


    
## Public Functions Documentation




### function dp\_async\_dsss\_pool\_bad\_frames 

_Frames one receiver found whose check failed._ 
```C++
size_t dp_async_dsss_pool_bad_frames (
    const dp_async_dsss_pool_state_t * state,
    size_t receiver
) 
```




```C++
>>> import numpy as np
>>> from doppler.ccsds import ccsds415_chip_rate
>>> from doppler.dsss import AsyncDsssPool
>>> from doppler.wfm import Ccsds415Frame, Gold, Synth
>>> code, frame = Gold().generate(1023), Ccsds415Frame(2)
>>> fs = 2 * ccsds415_chip_rate(2.2e9)
>>> data = np.unpackbits(np.frombuffer(b"ABCDEFGH", np.uint8))
>>> tx = Synth(type="dsss", fs=fs, sps=2, symbol_rate=3000.0,
...            data_code=code, frame=frame, data=data)
>>> pool = AsyncDsssPool(code, frame=frame, sample_rate=fs)
>>> _ = pool.push(tx.steps(int(0.9 * fs)))   # the first frame passes
>>> pool.bad_frames(0)
0
```





**Parameters:**


* `state` Must be non-NULL. 
* `receiver` 0 to n\_receivers - 1. 



**Returns:**

The count since creation or the last reset(); 0 for a `receiver` past the pool. 





        

<hr>



### function dp\_async\_dsss\_pool\_create 

[_**dp\_async\_dsss\_pool\_create\_why()**_](async__dsss__pool__core_8h.md#function-dp_async_dsss_pool_create_why) _without the sentence: the same pool, and NULL in the same cases._
```C++
dp_async_dsss_pool_state_t * dp_async_dsss_pool_create (
    const uint8_t * code,
    size_t code_len,
    size_t n_receivers,
    double chip_rate,
    double symbol_rate,
    double sample_rate,
    int m,
    double cn0_dbhz,
    double pfa,
    double pd,
    double doppler_uncertainty,
    size_t segments,
    size_t sps,
    int differential,
    double refine_max_error_db,
    size_t refine_samples_per_symbol,
    double refine_design_margin_db,
    size_t refine_n_fft,
    size_t refine_zero_pad,
    bool refine_sequential,
    size_t refine_max_n_blocks,
    double carrier_freq_hz,
    double fade_hold_s,
    bool reacquire,
    const dp_wfm_frame_desc_t * frame,
    double doppler_rate,
    int threads,
    bool refine,
    int max_errors,
    size_t target_errors,
    double conf
) 
```





**Parameters:**


* `code` The code and its length, chips. 
* `n_receivers` Receivers, the most signals held. 
* `chip_rate` The rates, Hz. 
* `m` PSK order: 2 (BPSK). 
* `cn0_dbhz` The design point. 
* `doppler_uncertainty` Half the searched span, Hz. 
* `segments` The tracking chain's grid. 
* `differential` Differential demap. 
* `refine_max_error_db` The refine's. 
* `refine_design_margin_db` The refine's. 
* `refine_sequential` The refine's. 
* `carrier_freq_hz` The carrier, Hz; 0 for none. 
* `fade_hold_s` The release rule. 
* `frame` What a frame looks like; NULL for none. 
* `doppler_rate` The Doppler rate bound, Hz/s. 
* `threads` Worker threads; 0 for the default. 
* `refine` Refine before tracking. 
* `max_errors` The frame reader's; -1, 0 and 0 leave them alone. 



**Returns:**

The pool, or NULL where [**dp\_async\_dsss\_pool\_create\_why()**](async__dsss__pool__core_8h.md#function-dp_async_dsss_pool_create_why) refuses. 





        

<hr>



### function dp\_async\_dsss\_pool\_create\_ccsds415 

_Receive several satellites' CCSDS 415.1-B-1 links at once and read their frames, with only the settings that link leaves open: the_ `Ccsds415Pool` _view (_[_**doppler/ccsds/ccsds\_415.h**_](ccsds__415_8h.md) _)._
```C++
dp_async_dsss_pool_state_t * dp_async_dsss_pool_create_ccsds415 (
    const uint8_t * code,
    size_t code_len,
    size_t n_receivers,
    double carrier_freq_hz,
    double sample_rate,
    double symbol_rate,
    int threads,
    const char ** why
) 
```



[**dp\_async\_dsss\_pool\_create()**](async__dsss__pool__core_8h.md#function-dp_async_dsss_pool_create) with the arguments [**dp\_ccsds\_415\_rx()**](ccsds__415_8h.md#function-dp_ccsds_415_rx) fills, as [**dp\_async\_dsss\_receiver\_create\_ccsds415()**](async__dsss__receiver__core_8h.md#function-dp_async_dsss_receiver_create_ccsds415) reads them for one receiver, and like that receiver each of these finds its bits' sign in the frame's code-only window ([**dp\_async\_dsss\_receiver\_configure\_reference()**](async__dsss__receiver__core_8h.md#function-dp_async_dsss_receiver_configure_reference)). status().polarity\_known says when; until then its symbols may be inverted. A released receiver forgets the sign, so the next signal it takes starts without one. One is released when its symbol lock has been down for [**DP\_CCSDS\_415\_FADE\_HOLD\_S**](ccsds__415_8h.md#define-dp_ccsds_415_fade_hold_s), whatever its code lock says; [**dp\_async\_dsss\_pool\_set\_fade\_hold\_s()**](async__dsss__pool__core_8h.md#function-dp_async_dsss_pool_set_fade_hold_s) changes that time. For another frame, or any other setting, build an AsyncDsssPool.




**Parameters:**


* `code` The mission's spreading code, one chip a byte (0/1): 1,023 chips. Any other length is refused. 
* `code_len` Its length; must be [**DP\_CCSDS\_415\_SF**](ccsds__415_8h.md#define-dp_ccsds_415_sf). 
* `n_receivers` Receivers in the pool, 1 to [**DP\_ASYNC\_DSSS\_POOL\_MAX\_RECEIVERS**](async__dsss__pool__core_8h.md#define-dp_async_dsss_pool_max_receivers). 
* `carrier_freq_hz` The carrier, F\_fwd: 2.2 to 2.8 GHz at the point; built from [**DP\_CCSDS\_415\_RX\_FC\_MIN()**](ccsds__415_8h.md#define-dp_ccsds_415_rx_fc_min) at `symbol_rate` to [**DP\_CCSDS\_415\_RX\_FC\_MAX**](ccsds__415_8h.md#define-dp_ccsds_415_rx_fc_max) at `sample_rate`. 
* `sample_rate` The rate of the samples push() is fed, complex samples a second: 11 MSa/s ([**DP\_CCSDS\_415\_FS**](ccsds__415_8h.md#define-dp_ccsds_415_fs)) by default. The receivers' error rate is measured at 11 MSa/s only. 
* `symbol_rate` Data symbols a second; the point is tested at [**DP\_CCSDS\_415\_SYM\_TEST**](ccsds__415_8h.md#define-dp_ccsds_415_sym_test), the default. It sets the design C/N0, 4 dB of Es/N0 at this rate. The most is one a code period; the least is what the Doppler's rate leaves the loops: about 1,450 to 3,100 at 2.2 GHz, and 1,550 to 3,950 at 2.8 GHz. 
* `threads` Worker threads; 0 is the pool's own choice. 
* `why` Set to the refusal's sentence; may be NULL. 



**Returns:**

The pool, or NULL with `why` set: [**dp\_ccsds\_415\_rx()**](ccsds__415_8h.md#function-dp_ccsds_415_rx)'s refusals, `n_receivers` out of range, or `threads` &lt; 0.



```C++
>>> import numpy as np
>>> from doppler.dsss import Ccsds415Pool
>>> from doppler.wfm import Gold
>>> code = np.asarray(Gold().generate(1023), np.uint8)
>>> pool = Ccsds415Pool(code, n_receivers=2, carrier_freq_hz=2.8e9)
>>> pool.n_receivers
2
```
 


        

<hr>



### function dp\_async\_dsss\_pool\_create\_why 

_Receive several satellites' CCSDS 415.1-B-1 links at once and read their frames:_ `AsyncDsssPool(code)` _is the whole call._
```C++
dp_async_dsss_pool_state_t * dp_async_dsss_pool_create_why (
    const uint8_t * code,
    size_t code_len,
    size_t n_receivers,
    double chip_rate,
    double symbol_rate,
    double sample_rate,
    int m,
    double cn0_dbhz,
    double pfa,
    double pd,
    double doppler_uncertainty,
    size_t segments,
    size_t sps,
    int differential,
    double refine_max_error_db,
    size_t refine_samples_per_symbol,
    double refine_design_margin_db,
    size_t refine_n_fft,
    size_t refine_zero_pad,
    bool refine_sequential,
    size_t refine_max_n_blocks,
    double carrier_freq_hz,
    double fade_hold_s,
    bool reacquire,
    const dp_wfm_frame_desc_t * frame,
    double doppler_rate,
    int threads,
    bool refine,
    int max_errors,
    size_t target_errors,
    double conf,
    const char ** why
) 
```



It has `n_receivers` receivers built alike, one for each satellite it can hold. Every other argument changes something about the link.


Every parameter after `n_receivers` and before `threads` is [**dp\_async\_dsss\_receiver\_create()**](async__dsss__receiver__core_8h.md#function-dp_async_dsss_receiver_create)'s, passed through to each receiver unchanged; see it for each one's meaning, range and default. Each receiver's search engine is then set to one thread.




**Parameters:**


* `code` Spreading code, 0/1 chips. 
* `code_len` Chips in `code`. 
* `n_receivers` Receivers, 1 to [**DP\_ASYNC\_DSSS\_POOL\_MAX\_RECEIVERS**](async__dsss__pool__core_8h.md#define-dp_async_dsss_pool_max_receivers); the most signals the pool holds at once (default 3). 
* `chip_rate` Chip rate, Hz; 0 takes it from `carrier_freq_hz` (AsyncDsssReceiver's). 
* `symbol_rate` Symbol rate, Hz. 
* `sample_rate` The rate of the samples pushed, Hz: any ratio to chip\_rate of at least one. 0 is two samples a chip, or 11 MSa/s where `chip_rate` is 0 too. 
* `m` PSK order: 2 (BPSK). Any other is refused, and `why` names it: QPSK and 8PSK are not supported yet (doppler#4159). 
* `cn0_dbhz` Design C/N0, dB-Hz; 0 is an Es/N0 of 4 dB at `symbol_rate`. 
* `pfa` Search false-alarm probability. 
* `pd` Search detection probability. 
* `doppler_uncertainty` Doppler search half-range, Hz. 
* `segments` Dll segments per code period. 
* `sps` Demodulator samples per symbol. 
* `differential` Differential detection (nonzero) or coherent. 
* `refine_max_error_db` Refine stage's allowed loss, dB. 
* `refine_samples_per_symbol` With `refine_n_fft`, the refine stage's block (AsyncDsssReceiver's). 
* `refine_design_margin_db` Refine stage's design margin, dB; acts only with the fine estimate off (no design at this configuration). 
* `refine_n_fft` With `refine_samples_per_symbol`, the refine stage's block. 
* `refine_zero_pad` Refine stage's zero-pad factor; acts only with the fine estimate off. 
* `refine_sequential` Refine stage's sequential mode; acts only with the fine estimate off. 
* `refine_max_n_blocks` Refine stage's block cap. 
* `carrier_freq_hz` RF carrier for code aiding, Hz; 0 = none. 
* `fade_hold_s` The release rule's hold time, s (default 2.0 here: a pool whose receivers never release never frees one). 0 = never lost. 
* `reacquire` The receiver's own release-to-search. 
* `frame` What a frame of the signals looks like, or NULL for symbols only: every receiver reads its own frames, and the gap a frame opens with sets the search's depth (AsyncDsssReceiver's). 
* `doppler_rate` Doppler rate bound, Hz/s. The receivers' carrier loops are second order. A rate steeper than [**dp\_async\_dsss\_receiver\_max\_doppler\_rate()**](async__dsss__receiver__core_8h.md#function-dp_async_dsss_receiver_max_doppler_rate) is refused, and `why` gives the most they hold: 67 Hz/s at the 415.1-B-1 floor and 2.2 GHz, 62 at 2.8 GHz, and half that with `refine` off. For more, pre-compensate the signals or run an AsyncDsssReceiver with `refine` on for each. 
* `threads` Workers push() steps the receivers on, the calling thread included: 1 = serial, 0 = the online cores (default). Beside the receivers at most `n_receivers` + 1 run (one for one receiver): the controller's search is one more task there. Where a dwell of the search ends it runs before them instead, on the requested count. A search one epoch deep takes at most one worker a Doppler tile; a deeper one fans its once-a-block stages (async-dsss-receiver.md §5). 
* `refine` The receivers' own refine: false hands a seed straight to tracking, and is refused, as the receiver refuses it, when the search's depth is under 25 ([**dp\_async\_dsss\_receiver\_create()**](async__dsss__receiver__core_8h.md#function-dp_async_dsss_receiver_create)). Default true. 
* `max_errors` Leave them at -1, 0 and 0. Each receiver's frame reader's (AsyncDsssReceiver's). 
* `why` Where a refusal's sentence goes: it names the argument, the value given and what is taken instead. NULL when the pool is built. Good until this thread's next refusal. May be NULL. 



**Returns:**

A new pool, every receiver idle; NULL on an invalid argument, or one any receiver refuses. 




**Note:**

Caller must call [**dp\_async\_dsss\_pool\_destroy()**](async__dsss__pool__core_8h.md#function-dp_async_dsss_pool_destroy) when done. 
```C++
>>> import numpy as np
>>> from doppler.dsss import AsyncDsssPool
>>> from doppler.wfm import Gold
>>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
>>> pool = AsyncDsssPool(code, n_receivers=3, chip_rate=3.069e6,
...                      symbol_rate=2700.0, sample_rate=6.138e6,
...                      doppler_uncertainty=500.0, threads=1,
...                      frame=None)
>>> (pool.n_receivers, pool.threads, pool.coherent_bins)
(3, 1, 1)
>>> # one receiver for each peak of the search, and it gives 16
>>> AsyncDsssPool(code, n_receivers=17, frame=None)
Traceback (most recent call last):
    ...
ValueError: n_receivers is 17 and must be 1 to 16: ...
```
 





        

<hr>



### function dp\_async\_dsss\_pool\_destroy 

_Destroy a pool and every receiver._ 
```C++
void dp_async_dsss_pool_destroy (
    dp_async_dsss_pool_state_t * state
) 
```





**Parameters:**


* `state` May be NULL. 




        

<hr>



### function dp\_async\_dsss\_pool\_end 

_The recording is over: bring out what is still inside, and make every receiver's good\_frames(), bad\_frames() and fer() final._ 
```C++
void dp_async_dsss_pool_end (
    dp_async_dsss_pool_state_t * state
) 
```



[**dp\_async\_dsss\_receiver\_end()**](async__dsss__receiver__core_8h.md#function-dp_async_dsss_receiver_end) on each receiver that holds a signal, after the samples push() was still holding back. Read frames() once more after it. Every receiver is then free, and the counts go on; `released_lost` counts each signal this let go. What is pushed next is searched afresh, also when no receiver held a signal yet.



```C++
>>> import numpy as np
>>> from doppler.ccsds import ccsds415_chip_rate
>>> from doppler.dsss import AsyncDsssPool
>>> from doppler.wfm import Ccsds415Frame, Gold, Synth
>>> code, frame = Gold().generate(1023), Ccsds415Frame(2)
>>> fs = 2 * ccsds415_chip_rate(2.2e9)
>>> data = np.unpackbits(np.frombuffer(b"ABCDEFGH", np.uint8))
>>> tx = Synth(type="dsss", fs=fs, sps=2, symbol_rate=3000.0,
...            data_code=code, frame=frame, data=data)
>>> pool = AsyncDsssPool(code, frame=frame, sample_rate=fs)
>>> n = int(4 * frame.nbits / 3000 * fs)      # four frames, no more
>>> _ = pool.push(tx.steps(n))
>>> len(pool.frames(0))
2
>>> pool.end()
>>> np.packbits(pool.frame_data(0, 0)).tobytes()  # the last one
b'GH'
>>> pool.good_frames(0), pool.bad_frames(0)
(3, 0)
```





**Parameters:**


* `state` Must be non-NULL. 




        

<hr>



### function dp\_async\_dsss\_pool\_enough 

_Non-zero once one receiver has counted_ `target_errors` _bad frames, enough for its fer() to be a good estimate._
```C++
int dp_async_dsss_pool_enough (
    const dp_async_dsss_pool_state_t * state,
    size_t receiver
) 
```




```C++
>>> import numpy as np
>>> from doppler.ccsds import ccsds415_chip_rate
>>> from doppler.dsss import AsyncDsssPool
>>> from doppler.wfm import Ccsds415Frame, Gold, Synth
>>> code, frame = Gold().generate(1023), Ccsds415Frame(2)
>>> fs = 2 * ccsds415_chip_rate(2.2e9)
>>> data = np.unpackbits(np.frombuffer(b"ABCDEFGH", np.uint8))
>>> tx = Synth(type="dsss", fs=fs, sps=2, symbol_rate=3000.0,
...            data_code=code, frame=frame, data=data)
>>> pool = AsyncDsssPool(code, frame=frame, sample_rate=fs)
>>> _ = pool.push(tx.steps(int(0.9 * fs)))   # the first frame passes
>>> pool.enough(0)          # it waits for 200 bad frames
0
```





**Parameters:**


* `state` Must be non-NULL. 
* `receiver` 0 to n\_receivers - 1. 



**Returns:**

0 or 1; 0 for a `receiver` past the pool. 





        

<hr>



### function dp\_async\_dsss\_pool\_fer 

_One receiver's frame error rate, with its exact interval:_ [_**dp\_async\_dsss\_receiver\_fer()**_](async__dsss__receiver__core_8h.md#function-dp_async_dsss_receiver_fer) _, a lower limit._
```C++
dp_rate_interval_t dp_async_dsss_pool_fer (
    const dp_async_dsss_pool_state_t * state,
    size_t receiver
) 
```



It runs from creation or the last reset() over every signal the receiver has held, through the pool's releases. While two receivers hold one signal, until the pool drops one, both count its frames.



```C++
>>> import numpy as np
>>> from doppler.ccsds import ccsds415_chip_rate
>>> from doppler.dsss import AsyncDsssPool
>>> from doppler.wfm import Ccsds415Frame, Gold, Synth
>>> code, frame = Gold().generate(1023), Ccsds415Frame(2)
>>> fs = 2 * ccsds415_chip_rate(2.2e9)
>>> data = np.unpackbits(np.frombuffer(b"ABCDEFGH", np.uint8))
>>> tx = Synth(type="dsss", fs=fs, sps=2, symbol_rate=3000.0,
...            data_code=code, frame=frame, data=data)
>>> pool = AsyncDsssPool(code, frame=frame, sample_rate=fs)
>>> _ = pool.push(tx.steps(int(0.9 * fs)))   # the first frame passes
>>> r = pool.fer(0)
>>> (r.errors, r.symbols)      # none bad of three
(0, 3)
```





**Parameters:**


* `state` Must be non-NULL. 
* `receiver` 0 to n\_receivers - 1. 



**Returns:**

The rate with its interval; 0 to 1 while no frame was counted, and for a `receiver` past the pool. 





        

<hr>



### function dp\_async\_dsss\_pool\_frame\_bits 

_The whole frame, decoded, as_ [_**dp\_async\_dsss\_receiver\_frame\_bits()**_](async__dsss__receiver__core_8h.md#function-dp_async_dsss_receiver_frame_bits) _gives it._
```C++
size_t dp_async_dsss_pool_frame_bits (
    const dp_async_dsss_pool_state_t * state,
    size_t receiver,
    size_t i,
    uint8_t * out,
    size_t max_out,
    const char ** why
) 
```




```C++
>>> import numpy as np
>>> from doppler.ccsds import ccsds415_chip_rate
>>> from doppler.dsss import AsyncDsssPool
>>> from doppler.wfm import Ccsds415Frame, Gold, Synth
>>> code, frame = Gold().generate(1023), Ccsds415Frame(2)
>>> fs = 2 * ccsds415_chip_rate(2.2e9)
>>> data = np.unpackbits(np.frombuffer(b"ABCDEFGH", np.uint8))
>>> tx = Synth(type="dsss", fs=fs, sps=2, symbol_rate=3000.0,
...            data_code=code, frame=frame, data=data)
>>> pool = AsyncDsssPool(code, frame=frame, sample_rate=fs)
>>> _ = pool.push(tx.steps(int(0.9 * fs)))   # the first frame passes
>>> frame.read_field(pool.frame_bits(0, 0), "scid")
42
```





**Parameters:**


* `state` Must be non-NULL. 
* `receiver` 0 to n\_receivers - 1. 
* `i` The frame's row in [**dp\_async\_dsss\_pool\_frames()**](async__dsss__pool__core_8h.md#function-dp_async_dsss_pool_frames). 
* `out` Receives the bits, one per byte. 
* `max_out` Capacity of `out`. 
* `why` On refusal, receives a static sentence; may be NULL. 



**Returns:**

Bits written, or 0 with `why` set: no such receiver, or what [**dp\_async\_dsss\_receiver\_frame\_bits()**](async__dsss__receiver__core_8h.md#function-dp_async_dsss_receiver_frame_bits) refuses. 





        

<hr>



### function dp\_async\_dsss\_pool\_frame\_bits\_max\_out 

_Room for any whole frame of the last push(), in bits._ 
```C++
size_t dp_async_dsss_pool_frame_bits_max_out (
    const dp_async_dsss_pool_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

The length of the longest. 





        

<hr>



### function dp\_async\_dsss\_pool\_frame\_data 

_A frame's payload: the bits of its data field, decoded._ 
```C++
size_t dp_async_dsss_pool_frame_data (
    const dp_async_dsss_pool_state_t * state,
    size_t receiver,
    size_t i,
    uint8_t * out,
    size_t max_out,
    const char ** why
) 
```




```C++
>>> import numpy as np
>>> from doppler.ccsds import ccsds415_chip_rate
>>> from doppler.dsss import AsyncDsssPool
>>> from doppler.wfm import Ccsds415Frame, Gold, Synth
>>> code, frame = Gold().generate(1023), Ccsds415Frame(2)
>>> fs = 2 * ccsds415_chip_rate(2.2e9)
>>> data = np.unpackbits(np.frombuffer(b"ABCDEFGH", np.uint8))
>>> tx = Synth(type="dsss", fs=fs, sps=2, symbol_rate=3000.0,
...            data_code=code, frame=frame, data=data)
>>> pool = AsyncDsssPool(code, frame=frame, sample_rate=fs)
>>> _ = pool.push(tx.steps(int(0.9 * fs)))   # the first frame passes
>>> [np.packbits(pool.frame_data(0, i)).tobytes() for i in range(3)]
[b'CD', b'EF', b'GH']
```





**Parameters:**


* `state` Must be non-NULL. 
* `receiver` 0 to n\_receivers - 1. 
* `i` The frame's row in [**dp\_async\_dsss\_pool\_frames()**](async__dsss__pool__core_8h.md#function-dp_async_dsss_pool_frames). 
* `out` Receives the bits, one per byte. 
* `max_out` Capacity of `out`. 
* `why` On refusal, receives a static sentence; may be NULL. 



**Returns:**

Bits written, or 0 with `why` set: no such receiver, or what [**dp\_async\_dsss\_receiver\_frame\_data()**](async__dsss__receiver__core_8h.md#function-dp_async_dsss_receiver_frame_data) refuses. 





        

<hr>



### function dp\_async\_dsss\_pool\_frame\_data\_max\_out 

_Room for the data of any frame of the last push(), in bits._ 
```C++
size_t dp_async_dsss_pool_frame_data_max_out (
    const dp_async_dsss_pool_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

The length of the longest. 





        

<hr>



### function dp\_async\_dsss\_pool\_frames 

_The good frames of one receiver that ended in the last push(), one row each._ 
```C++
size_t dp_async_dsss_pool_frames (
    const dp_async_dsss_pool_state_t * state,
    size_t receiver,
    dp_frame_reader_row_t * out,
    size_t max_out
) 
```



The rows are [**dp\_async\_dsss\_receiver\_frames()**](async__dsss__receiver__core_8h.md#function-dp_async_dsss_receiver_frames)'s: `at` is the input sample the frame's marker begins at, counted from the first sample the pool was given, and alike for all receivers. A push replaces the rows, and set\_state() and reset() clear them.



```C++
>>> import numpy as np
>>> from doppler.ccsds import ccsds415_chip_rate
>>> from doppler.dsss import AsyncDsssPool
>>> from doppler.wfm import Ccsds415Frame, Gold, Synth
>>> code, frame = Gold().generate(1023), Ccsds415Frame(2)
>>> fs = 2 * ccsds415_chip_rate(2.2e9)
>>> data = np.unpackbits(np.frombuffer(b"ABCDEFGH", np.uint8))
>>> tx = Synth(type="dsss", fs=fs, sps=2, symbol_rate=3000.0,
...            data_code=code, frame=frame, data=data)
>>> pool = AsyncDsssPool(code, frame=frame, sample_rate=fs)
>>> _ = pool.push(tx.steps(int(0.9 * fs)))   # the first frame passes
>>> f = pool.frames(0)
>>> f["data_bits"].tolist()
[16, 16, 16]
>>> np.round(np.diff(f["at"]) * 3000 / fs).tolist()    # in symbols
[491.0, 491.0]
```





**Parameters:**


* `state` Must be non-NULL. 
* `receiver` 0 to n\_receivers - 1. 
* `out` Receives the rows. 
* `max_out` Capacity of `out` in rows. 



**Returns:**

Rows written; 0 for a `receiver` past the pool and for a pool with no frame. 





        

<hr>



### function dp\_async\_dsss\_pool\_frames\_max\_out 

_The most rows frames() can return: the largest count any receiver has for the last push()._ 
```C++
size_t dp_async_dsss_pool_frames_max_out (
    const dp_async_dsss_pool_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

The number of rows. 





        

<hr>



### function dp\_async\_dsss\_pool\_get\_coherent\_bins 

_The receivers' slow-time depth D, epochs per coherent block (_ [_**dp\_async\_dsss\_receiver\_get\_coherent\_bins()**_](async__dsss__receiver__core_8h.md#function-dp_async_dsss_receiver_get_coherent_bins) _); alike for all._
```C++
size_t dp_async_dsss_pool_get_coherent_bins (
    const dp_async_dsss_pool_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

D, read from receiver 0. 





        

<hr>



### function dp\_async\_dsss\_pool\_get\_conf 

_Confidence of fer()'s interval._ 
```C++
double dp_async_dsss_pool_get_conf (
    const dp_async_dsss_pool_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

The number in force; 0 where no frames are read. 





        

<hr>



### function dp\_async\_dsss\_pool\_get\_fade\_hold\_s 

_The hold time in force, seconds:_ `fade_hold_s` _._
```C++
double dp_async_dsss_pool_get_fade_hold_s (
    const dp_async_dsss_pool_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

create()'s value, or the last one set. 





        

<hr>



### function dp\_async\_dsss\_pool\_get\_max\_errors 

_Wrong bits a frame's marker may have and still be found, the same for every receiver._ 
```C++
int dp_async_dsss_pool_get_max_errors (
    const dp_async_dsss_pool_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

The number used, never the -1 that asks for it to be worked out; -1 where the pool reads no frames. 





        

<hr>



### function dp\_async\_dsss\_pool\_get\_state 

_Write the state into_ `blob:` _the clock, the release counts, the thread count (a mutator's value, #2022), the samples carried to the next whole period, the ghost rule's history (each receiver's carriers and code-lock flags over its window), and each receiver's state, and the search's, which carries the exclusions the controller gave it. The last push's symbols do not travel._
```C++
void dp_async_dsss_pool_get_state (
    const dp_async_dsss_pool_state_t * state,
    void * blob
) 
```





**Parameters:**


* `state` Must be non-NULL. 
* `blob` Destination; at least [**dp\_async\_dsss\_pool\_state\_bytes()**](async__dsss__pool__core_8h.md#function-dp_async_dsss_pool_state_bytes) bytes. 




        

<hr>



### function dp\_async\_dsss\_pool\_get\_target\_errors 

_Bad frames after which_ `enough` _reads true._
```C++
size_t dp_async_dsss_pool_get_target_errors (
    const dp_async_dsss_pool_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

The number in force; 0 where no frames are read. 





        

<hr>



### function dp\_async\_dsss\_pool\_get\_threads 

_Workers push() steps the receivers on, the calling thread included: what set\_threads() asked for, at most n\_receivers + 1 (1 for one receiver), and the online cores for 0. Where a dwell of the search ends, the search uses the requested count instead._ 
```C++
int dp_async_dsss_pool_get_threads (
    const dp_async_dsss_pool_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

The effective worker count, &gt;= 1. 





        

<hr>



### function dp\_async\_dsss\_pool\_ghost\_of 

_Whether receiver_ `j` _tracks a Doppler-offset sidelobe of receiver_`i's` _signal, by the controller's ghost rule (header step 3) over the history it holds now._
```C++
int dp_async_dsss_pool_ghost_of (
    const dp_async_dsss_pool_state_t * state,
    size_t i,
    size_t j
) 
```



Both tests over the last [**DP\_ASYNC\_DSSS\_POOL\_GHOST\_WINDOW\_S**](async__dsss__pool__core_8h.md#define-dp_async_dsss_pool_ghost_window_s) of controller steps: `j's` carrier minus `i's` has a mean within [**DP\_ASYNC\_DSSS\_POOL\_GHOST\_EPS\_HZ**](async__dsss__pool__core_8h.md#define-dp_async_dsss_pool_ghost_eps_hz) of a nonzero multiple of `lattice_hz` and a standard deviation below [**DP\_ASYNC\_DSSS\_POOL\_GHOST\_STILL\_HZ**](async__dsss__pool__core_8h.md#define-dp_async_dsss_pool_ghost_still_hz), and `j` held code lock in fewer than [**DP\_ASYNC\_DSSS\_POOL\_GHOST\_LOCK\_FRAC**](async__dsss__pool__core_8h.md#define-dp_async_dsss_pool_ghost_lock_frac) of those steps. Both must have tracked the whole window. Which of the two is stronger is the controller's question, not this one's.




**Parameters:**


* `state` Must be non-NULL. 
* `i` The stronger holder. 
* `j` The candidate ghost. 



**Returns:**

1 if `j` is `i's` ghost; 0 otherwise, and for an index past the pool or `i` equal to `j`. 





        

<hr>



### function dp\_async\_dsss\_pool\_good\_frames 

_Frames one receiver gave out whose check passed._ 
```C++
size_t dp_async_dsss_pool_good_frames (
    const dp_async_dsss_pool_state_t * state,
    size_t receiver
) 
```




```C++
>>> import numpy as np
>>> from doppler.ccsds import ccsds415_chip_rate
>>> from doppler.dsss import AsyncDsssPool
>>> from doppler.wfm import Ccsds415Frame, Gold, Synth
>>> code, frame = Gold().generate(1023), Ccsds415Frame(2)
>>> fs = 2 * ccsds415_chip_rate(2.2e9)
>>> data = np.unpackbits(np.frombuffer(b"ABCDEFGH", np.uint8))
>>> tx = Synth(type="dsss", fs=fs, sps=2, symbol_rate=3000.0,
...            data_code=code, frame=frame, data=data)
>>> pool = AsyncDsssPool(code, frame=frame, sample_rate=fs)
>>> _ = pool.push(tx.steps(int(0.9 * fs)))   # the first frame passes
>>> pool.good_frames(0)
3
```





**Parameters:**


* `state` Must be non-NULL. 
* `receiver` 0 to n\_receivers - 1. 



**Returns:**

The count since creation or the last reset(); 0 for a `receiver` past the pool. 





        

<hr>



### function dp\_async\_dsss\_pool\_push 

_Step every receiver on one block, running the controller at every group of code periods it completes._ 
```C++
size_t dp_async_dsss_pool_push (
    dp_async_dsss_pool_state_t * state,
    const float _Complex * x,
    size_t x_len
) 
```



Hands every whole group of DP\_ASYNC\_DSSS\_POOL\_PERIODS\_PER\_JOIN code periods it completes to the search and every receiver, one period a call (header steps 1 and 2), keeps each one's symbols for symbols(), and after each group releases the lost, resolves duplicates, releases ghosts, seeds the idle receivers and sets the search's levers (step 3). The samples past the last whole group are kept for the next push. Accepts any block size, and state carries across calls: the result is a function of the stream, not of its blocking.




**Parameters:**


* `state` Must be non-NULL. 
* `x` Input cf32 samples. 
* `x_len` Number of input samples. 



**Returns:**

The receivers holding a signal (refining or tracking) at the end of the block. 
```C++
>>> import numpy as np
>>> from doppler.dsss import AsyncDsssPool
>>> from doppler.wfm import Gold
>>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
>>> pool = AsyncDsssPool(code, n_receivers=2, chip_rate=3.069e6,
...                      symbol_rate=2700.0, sample_rate=6.138e6,
...                      doppler_uncertainty=500.0, threads=1, frame=None)
>>> pool.push(np.zeros(2046, dtype=np.complex64))
0
```
 





        

<hr>



### function dp\_async\_dsss\_pool\_receiver 

_Borrow receiver_ `receiver` _, for C-only configuration: its chain settings (_[_**dp\_async\_dsss\_receiver\_configure\_chain\_raw()**_](async__dsss__receiver__core_8h.md#function-dp_async_dsss_receiver_configure_chain_raw) _), which every chain it builds keeps._
```C++
dp_async_dsss_receiver_state_t * dp_async_dsss_pool_receiver (
    const dp_async_dsss_pool_state_t * state,
    size_t receiver
) 
```



[**dp\_async\_dsss\_receiver\_configure\_lock\_raw()**](async__dsss__receiver__core_8h.md#function-dp_async_dsss_receiver_configure_lock_raw) retunes only the Dll the receiver holds at the call: every seed and hand-over builds a fresh track chain with the derived lock sizing, so a lock set through the borrow on an idle receiver never reaches a tracking chain, and one set while tracking lasts until the next release. Call it on a tracking receiver, as its own header says, and again after each hand-over.


Not for telemetry: [**dp\_async\_dsss\_pool\_set\_telemetry()**](async__dsss__pool__core_8h.md#function-dp_async_dsss_pool_set_telemetry) is the one route that keeps a context to one producer. A borrowed receiver is pooled: it does not search, and the controller seeds it only from the search's picks.




**Parameters:**


* `state` Must be non-NULL. 
* `receiver` 0 to n\_receivers - 1. 



**Returns:**

The receiver, owned by the pool; NULL past the pool. 





        

<hr>



### function dp\_async\_dsss\_pool\_reset 

_Every receiver back to idle and the search to no exclusions; the clock, the release counts, the search's period count and the ghost history back to 0._ 
```C++
void dp_async_dsss_pool_reset (
    dp_async_dsss_pool_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 
```C++
>>> import numpy as np
>>> from doppler.dsss import AsyncDsssPool
>>> from doppler.wfm import Gold
>>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
>>> pool = AsyncDsssPool(code, chip_rate=3.069e6, symbol_rate=2700.0,
...                      sample_rate=6.138e6, doppler_uncertainty=500.0, threads=1,
...                      frame=None)
>>> _ = pool.push(np.zeros(2046, dtype=np.complex64))
>>> pool.samples
2046
>>> pool.reset()
>>> pool.samples
0
```
 




        

<hr>



### function dp\_async\_dsss\_pool\_set\_fade\_hold\_s 

_Change how long each receiver holds on when its signal disappears:_ `fade_hold_s` _, while it runs._
```C++
int dp_async_dsss_pool_set_fade_hold_s (
    dp_async_dsss_pool_state_t * state,
    double fade_hold_s
) 
```



A clock already counting goes on and is held to the new time, so a shorter one may let go at the next sample. The value is saved with the state.




**Parameters:**


* `state` Must be non-NULL. 
* `fade_hold_s` Seconds, finite and &gt;= 0; at least one input sample with `reacquire` on. 



**Returns:**

`DP_OK`, or `DP_ERR_INVALID` with nothing changed. 





        

<hr>



### function dp\_async\_dsss\_pool\_set\_state 

_Restore the state, whole or not at all._ `DP_ERR_INVALID` _on a blob of another object or version, another receiver count, a carry of a group (DP\_ASYNC\_DSSS\_POOL\_PERIODS\_PER\_JOIN periods) or more, a ghost history control() cannot leave (a length past the window, a flag other than 0 or 1, a nonzero entry outside a ring's span, or a history on a receiver not tracking), or a receiver blob its receiver refuses; a refusal leaves the pool and every receiver as they were._
```C++
int dp_async_dsss_pool_set_state (
    dp_async_dsss_pool_state_t * state,
    const void * blob
) 
```





**Parameters:**


* `state` Must be non-NULL; built with the same code, receiver count and geometry as the writer. 
* `blob` A blob from [**dp\_async\_dsss\_pool\_get\_state()**](async__dsss__pool__core_8h.md#function-dp_async_dsss_pool_get_state). 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID as above. 





        

<hr>



### function dp\_async\_dsss\_pool\_set\_telemetry 

_Attach (or detach) a telemetry context across every receiver._ 
```C++
int dp_async_dsss_pool_set_telemetry (
    dp_async_dsss_pool_state_t * state,
    dp_tlm_t * tlm,
    const char * prefix,
    uint32_t decim
) 
```



Receiver i reports under "&lt;prefix&gt;.r&lt;i&gt;" exactly as [**dp\_async\_dsss\_receiver\_set\_telemetry()**](async__dsss__receiver__core_8h.md#function-dp_async_dsss_receiver_set_telemetry) describes, on the one context, on any number of workers: the records, their order and what a full ring drops are those of one worker. One sample number may differ: a change that a full ring dropped, and that [**dp\_tlm\_flush()**](dp__tlm__core_8h.md#function-dp_tlm_flush) writes straight after a set\_state(), is on the sample it came on, and with one worker on the one it was last tried on. The thread that calls push() is the one that writes the context's ring, so the reader may be on another thread as with any object. Each worker writes into a store of its receiver's, and push() moves them on after each group of code periods.


The stores are made here, in set\_threads() or in set\_state(), never in a push: for the ten receivers of a 415.1-B-1 pool 12 MiB of address space, of which a group touches what it writes. One worker needs none. A receiver whose chain was changed since ([**dp\_async\_dsss\_pool\_receiver()**](async__dsss__pool__core_8h.md#function-dp_async_dsss_pool_receiver)) may need more than its store holds: push() then runs on one worker until telemetry is attached again.


A record is on the pushed sample its event closed on, however the input is cut into pushes; dp\_tlm\_set\_now() before a push names its first sample. What a push leaves over, less than a group of code periods, runs with the next push and keeps its samples: where a caller's numbers jump between the two, it counts as lying directly before the new push.


Whole or nothing: every receiver's names must fit before any registers on `tlm` (they are first attached to a scratch context), and a refusal leaves the pool on its previous context, or detached. The attachment is a request kept on the pool, so a receiver the controller resets keeps reporting under the same names.




**Parameters:**


* `state` Must be non-NULL. 
* `tlm` Context to attach, or NULL to detach every receiver. 
* `prefix` Probe-name prefix; NULL means "pool". 
* `decim` Emit every decim-th event on each probe; &gt;= 1. 



**Returns:**

`DP_OK`; `DP_ERR_INVALID` on decim 0, a prefix too long for a receiver's names, or no room for them; `DP_ERR_MEMORY` where the receivers' stores cannot be allocated. 
```C++
>>> import numpy as np
>>> from doppler.dsss import AsyncDsssPool
>>> from doppler.telemetry import Telemetry
>>> from doppler.wfm import Gold
>>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
>>> pool = AsyncDsssPool(code, n_receivers=2, chip_rate=3.069e6,
...                      symbol_rate=2700.0, sample_rate=6.138e6,
...                      doppler_uncertainty=500.0, frame=None)
>>> tlm = Telemetry(1 << 16)
>>> pool.set_telemetry(tlm, "pool")
>>> sorted(p for p in tlm.probe_names if p.endswith(".state"))
['pool.r0.state', 'pool.r1.state']
```
 





        

<hr>



### function dp\_async\_dsss\_pool\_set\_threads 

_Set the workers push() steps the receivers on._ 
```C++
int dp_async_dsss_pool_set_threads (
    dp_async_dsss_pool_state_t * state,
    int n
) 
```



The receivers' results do not change with it (header step 2); only the time a push takes does. A mutator's value, so it travels in the state blob (#2022).




**Parameters:**


* `state` Must be non-NULL. 
* `n` 1 = serial, 0 = the online cores. Beside the receivers at most n\_receivers + 1 run (1 for one receiver); where a dwell of the search ends, the search uses the requested count. 



**Returns:**

`DP_OK`; `DP_ERR_INVALID` (unchanged) on a negative `n`; `DP_ERR_MEMORY` (unchanged) where a telemetry context is attached and its receivers' stores cannot be allocated. 
```C++
>>> import numpy as np
>>> from doppler.dsss import AsyncDsssPool
>>> from doppler.wfm import Gold
>>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
>>> pool = AsyncDsssPool(code, n_receivers=2, chip_rate=3.069e6,
...                      symbol_rate=2700.0, sample_rate=6.138e6,
...                      doppler_uncertainty=500.0, frame=None)
>>> pool.set_threads(1)
>>> pool.threads
1
```
 





        

<hr>



### function dp\_async\_dsss\_pool\_state\_bytes 

_Bytes in the blob_ [_**dp\_async\_dsss\_pool\_get\_state()**_](async__dsss__pool__core_8h.md#function-dp_async_dsss_pool_get_state) _writes: the envelope, the pool's own fields, and every receiver's own blob._
```C++
size_t dp_async_dsss_pool_state_bytes (
    const dp_async_dsss_pool_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

The blob size in bytes; it depends on the receiver count, the code period and each receiver's own state size. 





        

<hr>



### function dp\_async\_dsss\_pool\_status 

_Receiver_ `receiver's` _status, now._
```C++
dp_async_dsss_receiver_status_t dp_async_dsss_pool_status (
    const dp_async_dsss_pool_state_t * state,
    size_t receiver
) 
```



[**dp\_async\_dsss\_receiver\_status()**](async__dsss__receiver__core_8h.md#function-dp_async_dsss_receiver_status) of that receiver, as of the last whole code period fed, after the controller's step on it: a receiver the controller released reads idle. A `receiver` past the pool returns a zeroed record with `state` [**DP\_ASYNC\_DSSS\_POOL\_NO\_RECEIVER**](async__dsss__pool__core_8h.md#define-dp_async_dsss_pool_no_receiver).




**Parameters:**


* `state` Must be non-NULL. 
* `receiver` 0 to n\_receivers - 1. 



**Returns:**

The status record. 
```C++
>>> import numpy as np
>>> from doppler.dsss import AsyncDsssPool
>>> from doppler.wfm import Gold
>>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
>>> pool = AsyncDsssPool(code, n_receivers=2, chip_rate=3.069e6,
...                      symbol_rate=2700.0, sample_rate=6.138e6,
...                      doppler_uncertainty=500.0, threads=1, frame=None)
>>> (pool.status(0).state, pool.status(2).state)  # 3 idle; 2 is past
(3, -1)
```
 





        

<hr>



### function dp\_async\_dsss\_pool\_symbols 

_The symbols receiver_ `receiver` _emitted during the last push()._
```C++
size_t dp_async_dsss_pool_symbols (
    const dp_async_dsss_pool_state_t * state,
    size_t receiver,
    float _Complex * out,
    size_t max_out
) 
```



Empty for a receiver that was idle, refining or lost throughout the push, and for a `receiver` past the pool. Tracking emits symbols whether or not they are a signal's ([**dp\_async\_dsss\_receiver\_steps()**](async__dsss__receiver__core_8h.md#function-dp_async_dsss_receiver_steps)): read status().locked for that. A push replaces them, and set\_state() and reset() clear them.




**Parameters:**


* `state` Must be non-NULL. 
* `receiver` 0 to n\_receivers - 1. 
* `out` Output symbols. 
* `max_out` Capacity of `out`; the symbols past it are not written. 



**Returns:**

Symbols written. 
```C++
>>> import numpy as np
>>> from doppler.dsss import AsyncDsssPool
>>> from doppler.wfm import Gold
>>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
>>> pool = AsyncDsssPool(code, n_receivers=2, chip_rate=3.069e6,
...                      symbol_rate=2700.0, sample_rate=6.138e6,
...                      doppler_uncertainty=500.0, threads=1, frame=None)
>>> _ = pool.push(np.zeros(2046, dtype=np.complex64))
>>> pool.symbols(0).size                    # idle: nothing yet
0
```
 





        

<hr>



### function dp\_async\_dsss\_pool\_symbols\_max\_out 

_The most symbols symbols() can return: the largest count any receiver emitted during the last push()._ 
```C++
size_t dp_async_dsss_pool_symbols_max_out (
    const dp_async_dsss_pool_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

The largest per-receiver symbol count from the last push(); 0 before the first push and after reset() or set\_state(). 





        

<hr>
## Macro Definition Documentation





### define DP\_ASYNC\_DSSS\_POOL\_GHOST\_EPS\_HZ 

```C++
#define DP_ASYNC_DSSS_POOL_GHOST_EPS_HZ `10.0`
```



How near the lattice the mean carrier delta must sit, Hz. 


        

<hr>



### define DP\_ASYNC\_DSSS\_POOL\_GHOST\_LOCK\_FRAC 

```C++
#define DP_ASYNC_DSSS_POOL_GHOST_LOCK_FRAC `0.2`
```



The code-lock fraction a ghost holds below: of the window's steps, the share with status().code\_locked set. 


        

<hr>



### define DP\_ASYNC\_DSSS\_POOL\_GHOST\_STILL\_HZ 

```C++
#define DP_ASYNC_DSSS_POOL_GHOST_STILL_HZ `10.0`
```



The stillness limit: the carrier delta's standard deviation over the window must be below this, Hz. 


        

<hr>



### define DP\_ASYNC\_DSSS\_POOL\_GHOST\_WINDOW\_S 

```C++
#define DP_ASYNC_DSSS_POOL_GHOST_WINDOW_S `0.2`
```



The ghost rule's window, s: the trailing span both its tests read (doppler#2529). 


        

<hr>



### define DP\_ASYNC\_DSSS\_POOL\_MAX\_RECEIVERS 

```C++
#define DP_ASYNC_DSSS_POOL_MAX_RECEIVERS `DP_ASYNC_DSSS_RX_MAX_PEAKS`
```



Most receivers a pool runs: one pick per peak a dwell reports ([**DP\_ASYNC\_DSSS\_RX\_MAX\_PEAKS**](async__dsss__receiver__core_8h.md#define-dp_async_dsss_rx_max_peaks)), so every idle receiver can be seeded from one dwell. 


        

<hr>



### define DP\_ASYNC\_DSSS\_POOL\_NO\_RECEIVER 

```C++
#define DP_ASYNC_DSSS_POOL_NO_RECEIVER `(-1)`
```



`status().state` for a receiver index past the pool: no such receiver. 


        

<hr>



### define DP\_ASYNC\_DSSS\_POOL\_PERIODS\_PER\_JOIN 

```C++
#define DP_ASYNC_DSSS_POOL_PERIODS_PER_JOIN `16u`
```



Code periods the receivers step between joins: push() feeds the search and every receiver M periods at a time, on a grid of M periods counted from create, reset or end, each receiver call still one period, and the controller runs once at the end of each M (async-dsss-receiver.md §5). Joining once a period cost about 18 of the pool's 60 ns a sample at the 415.1-B-1 point (nine receivers tracking, the search running), so fewer joins is the pool's main cost lever. At 16: `make bench-ab A=967275d78` (its commit, 3b41f5dd1), the push row at 415.1 with K = 9 and 16 threads: 54 to 43.5 ns a sample at 2.2 GHz and 66 to 43.2 at 2.8 GHz, on one host (the dev box), with a CONFIRM run and no row slower in both. The size is that measurement's, not derived (doppler#2778). 


        

<hr>



### define DP\_ASYNC\_DSSS\_POOL\_STATE\_MAGIC 

```C++
#define DP_ASYNC_DSSS_POOL_STATE_MAGIC `DP_FOURCC ('A', 'D', 'P', 'L')`
```



FourCC type tag ("ADPL") stamped in a pool state blob's header. 


        

<hr>



### define DP\_ASYNC\_DSSS\_POOL\_STATE\_VERSION 

```C++
#define DP_ASYNC_DSSS_POOL_STATE_VERSION `/* multi line expression */`
```



Layout version of the pool state blob; a mismatch is rejected. v4, not 3: 'ADPL' v3 was the cell-receiver pool this one replaced (v0.48.0 - v0.73.0), and v0.74.0 shipped this pool as v2. Each version of a magic names one layout, so this pool steps past every number the magic has carried (#2569; scripts/check\_state\_versions.py). 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/async_dsss_pool/async_dsss_pool_core.h`

