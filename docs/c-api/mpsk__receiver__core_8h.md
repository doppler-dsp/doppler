

# File mpsk\_receiver\_core.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**mpsk\_receiver**](dir_7dd9db0064eee02f2344cc7ae60c611e.md) **>** [**mpsk\_receiver\_core.h**](mpsk__receiver__core_8h.md)

[Go to the source code of this file](mpsk__receiver__core_8h_source.md)

_Pulse-shaped M-PSK receiver: a tuned matched front end and two loops._ [More...](#detailed-description)

* `#include "doppler/clib_common.h"`
* `#include "doppler/ddc/ddc_core.h"`
* `#include "doppler/ddcr/ddcr_core.h"`
* `#include "doppler/dp_state.h"`
* `#include "doppler/jm_perf.h"`
* `#include "doppler/mpsk_receiver/mpsk_rx_loops.h"`
* `#include "doppler/dp_complex.h"`
* `#include "doppler/ratesync/ratesync_core.h"`
* `#include "doppler/RateConverter/RateConverter_core.h"`
* `#include "doppler/resamp/resamp_core.h"`
* `#include "doppler/hbdecim/hbdecim_core.h"`
* `#include "doppler/cic/cic_core.h"`
* `#include "doppler/fir/fir_core.h"`
* `#include "doppler/resample/resample_core.h"`
* `#include "doppler/lo/lo_core.h"`
* `#include "doppler/nco/nco_core.h"`
* `#include "doppler/loop_filter/loop_filter_core.h"`
* `#include "doppler/lockdet/lockdet_core.h"`
* `#include "doppler/symsync/symsync_core.h"`
* `#include "doppler/agc/agc_core.h"`
* `#include "doppler/dp_tlm/dp_tlm_core.h"`
* `#include "doppler/telemetry/telemetry_core.h"`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) <br>_M-PSK receiver state._  |
| struct | [**dp\_mpsk\_shadow\_block\_t**](structdp__mpsk__shadow__block__t.md) <br>_One logged block of the shadow timing estimator._  |


## Public Types

| Type | Name |
| ---: | :--- |
| enum  | [**dp\_mpsk\_shadow\_end\_t**](#enum-dp_mpsk_shadow_end_t)  <br>_Why a shadow block closed._  |
| typedef struct dp\_mpsk\_shadow | [**dp\_mpsk\_shadow\_t**](#typedef-dp_mpsk_shadow_t)  <br>_A receiver's shadow estimator and its log. Opaque._  |




















## Public Functions

| Type | Name |
| ---: | :--- |
|  size\_t | [**dp\_mpsk\_receiver\_bits**](#function-dp_mpsk_receiver_bits) ([**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) \* state, const float \_Complex \* x, size\_t x\_len, uint8\_t \* out, size\_t max\_out) <br>_Demodulate a cf32 block and emit hard Gray-coded bits._  |
|  size\_t | [**dp\_mpsk\_receiver\_bits\_max\_out**](#function-dp_mpsk_receiver_bits_max_out) ([**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) \* state, size\_t x\_len) <br>_Output capacity bits() needs for an_ `x_len-sample` _block._ |
|  size\_t | [**dp\_mpsk\_receiver\_bits\_real**](#function-dp_mpsk_receiver_bits_real) ([**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) \* state, const float \* x, size\_t x\_len, uint8\_t \* out, size\_t max\_out) <br>_Demodulate a real f32 block and emit hard Gray-coded bits._  |
|  size\_t | [**dp\_mpsk\_receiver\_bits\_real\_max\_out**](#function-dp_mpsk_receiver_bits_real_max_out) ([**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) \* state) <br>_Output-capacity hint for the generated binding's bits\_real()._  |
|  [**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) \* | [**dp\_mpsk\_receiver\_create**](#function-dp_mpsk_receiver_create) (int m, double sps, size\_t m\_out, int pulse, double rrc\_beta, int rrc\_span, double bn\_carrier, double zeta, double bn\_timing, double lock\_thresh, double init\_norm\_freq, int differential, size\_t num\_phases, int agc, double bn\_agc\_ratio) <br>_Create an M-PSK receiver._  |
|  [**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) \* | [**dp\_mpsk\_receiver\_create\_bpsk**](#function-dp_mpsk_receiver_create_bpsk) (double sample\_rate\_hz, double symbol\_rate\_hz, double carrier\_freq\_hz, int pulse, double rrc\_beta, int rrc\_span, double bn\_carrier, double bn\_timing, int differential, int agc) <br>_A BPSK receiver stated in the units a caller actually holds: Hz._  |
|  [**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) \* | [**dp\_mpsk\_receiver\_create\_real**](#function-dp_mpsk_receiver_create_real) (int m, double sps, size\_t m\_out, int pulse, double rrc\_beta, int rrc\_span, double bn\_carrier, double zeta, double bn\_timing, double lock\_thresh, double init\_norm\_freq, int differential, size\_t num\_phases, int agc, double bn\_agc\_ratio) <br>_Create the same receiver behind an R2C halfband: a real IF in._  |
|  void | [**dp\_mpsk\_receiver\_destroy**](#function-dp_mpsk_receiver_destroy) ([**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) \* state) <br>_Destroy an M-PSK receiver and release all memory._  |
|  double | [**dp\_mpsk\_receiver\_get\_agc\_gain\_db**](#function-dp_mpsk_receiver_get_agc_gain_db) (const [**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) \* state) <br>_Gain the front end's AGC is applying, in dB; 0.0 when_ `agc` _= 0._ |
|  double | [**dp\_mpsk\_receiver\_get\_bn\_agc\_ratio**](#function-dp_mpsk_receiver_get_bn_agc_ratio) (const [**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) \* state) <br>_AGC bandwidth ratio in use — derived unless pinned (§8.1)._  |
|  int | [**dp\_mpsk\_receiver\_get\_clipped**](#function-dp_mpsk_receiver_get_clipped) (const [**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) \* state) <br>_Has the cascade's CIC stage clipped its input since the last reset? A CIC bounds its input to its full scale (4.0 as built) and clips silently at and past that, which costs ~25 dB of EVM behind a perfectly healthy lock._  |
|  double | [**dp\_mpsk\_receiver\_get\_last\_error**](#function-dp_mpsk_receiver_get_last_error) (const [**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) \* state) <br>_Carrier loop phase discriminator (rad) — the residual phase the loop is trying to null; loop stress._  |
|  double | [**dp\_mpsk\_receiver\_get\_lock**](#function-dp_mpsk_receiver_get_lock) (const [**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) \* state) <br>_The raw carrier lock statistic: the EMA of the M-th-power NDA lock signal, near 1 when locked and near 0 on noise. It chatters at the threshold;_ `locked` _is the de-chattered decision made on it._ |
|  double | [**dp\_mpsk\_receiver\_get\_lock\_drop\_thresh**](#function-dp_mpsk_receiver_get_lock_drop_thresh) (const [**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) \* state) <br>_Carrier DROP threshold in use —_ `MPSK_RX_LOCK_DOWN` _x the declare threshold, the level hysteresis the pair is stated with._ |
|  [**dp\_lockdet\_rule\_t**](structdp__lockdet__rule__t.md) | [**dp\_mpsk\_receiver\_get\_lock\_rule**](#function-dp_mpsk_receiver_get_lock_rule) (const [**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) \* state) <br>_The carrier lock decision's whole rule: lock\_thresh, lock\_drop\_thresh and the verify counts (8 up, 32 down) that the two threshold getters leave out._  |
|  double | [**dp\_mpsk\_receiver\_get\_lock\_thresh**](#function-dp_mpsk_receiver_get_lock_thresh) (const [**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) \* state) <br>_Carrier lock DECLARE threshold in use — derived unless pinned (§8.1). It gates no loop and no output; see_ [_**mpsk\_rx\_loops.h**_](mpsk__rx__loops_8h.md) _._ |
|  int64\_t | [**dp\_mpsk\_receiver\_get\_lock\_time**](#function-dp_mpsk_receiver_get_lock_time) (const [**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) \* state) <br>_Symbols from reset to the FIRST carrier-lock declaration, or -1 if the receiver has not locked yet._  |
|  int | [**dp\_mpsk\_receiver\_get\_locked**](#function-dp_mpsk_receiver_get_locked) (const [**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) \* state) <br>_Binary carrier-lock flag from the loop's hysteretic (up/down verify-counted) lock detector — de-chattered, unlike the raw metric._  |
|  int | [**dp\_mpsk\_receiver\_get\_m**](#function-dp_mpsk_receiver_get_m) (const [**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) \* state) <br>_Constellation order M (2, 4 or 8), as constructed._  |
|  size\_t | [**dp\_mpsk\_receiver\_get\_m\_out**](#function-dp_mpsk_receiver_get_m_out) (const [**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) \* state) <br>_Terminal outputs per symbol (the old_ `n` _, now the cascade's)._ |
|  double | [**dp\_mpsk\_receiver\_get\_nco\_freq**](#function-dp_mpsk_receiver_get_nco_freq) (const [**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) \* state) <br>_Instantaneous NCO frequency command (carrier loop filter output, cycles/sample): mean tracks a ramp with no lag, variance is loop stress._  |
|  double | [**dp\_mpsk\_receiver\_get\_norm\_freq**](#function-dp_mpsk_receiver_get_norm_freq) (const [**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) \* state) <br>_Carrier frequency the receiver is tracking, cycles/sample at the input rate: the create-time centre plus the loop's own estimate._  |
|  size\_t | [**dp\_mpsk\_receiver\_get\_num\_phases**](#function-dp_mpsk_receiver_get_num_phases) (const [**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) \* state) <br>_Matched-filter bank arms in use — derived unless pinned (§8.1)._  |
|  double | [**dp\_mpsk\_receiver\_get\_settle\_time**](#function-dp_mpsk_receiver_get_settle_time) (const [**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) \* state) <br>_Symbols emitted before both loops have settled: where a steady-state measurement of the output may start._  |
|  double | [**dp\_mpsk\_receiver\_get\_sps**](#function-dp_mpsk_receiver_get_sps) (const [**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) \* state) <br>_Nominal samples per symbol at the receiver's input, as constructed;_ `timing_rate` _is the tracked value._ |
|  void | [**dp\_mpsk\_receiver\_get\_state**](#function-dp_mpsk_receiver_get_state) (const [**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) \* state, void \* blob) <br>_Serialize the receiver's running state into_ `blob` _._ |
|  double | [**dp\_mpsk\_receiver\_get\_sync\_lock\_drop\_thresh**](#function-dp_mpsk_receiver_get_sync_lock_drop_thresh) (const [**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) \* state) <br>_Timing DROP threshold on_ `sync.lock` _. Equal to the declare threshold when the timing loop carries no level hysteresis._ |
|  [**dp\_lockdet\_rule\_t**](structdp__lockdet__rule__t.md) | [**dp\_mpsk\_receiver\_get\_sync\_lock\_rule**](#function-dp_mpsk_receiver_get_sync_lock_rule) (const [**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) \* state) <br>_The timing lock decision's whole rule, on_ `sync.lock` _: its two levels and its verify counts, where the timing decision keeps its hysteresis._ |
|  double | [**dp\_mpsk\_receiver\_get\_sync\_lock\_thresh**](#function-dp_mpsk_receiver_get_sync_lock_thresh) (const [**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) \* state) <br>_Timing DECLARE threshold on_ `sync.lock` _, derived by symsync's own (rolloff, esno\_min, pfa, pd) geometry rather than pinned._ |
|  int | [**dp\_mpsk\_receiver\_get\_sync\_locked**](#function-dp_mpsk_receiver_get_sync_locked) (const [**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) \* state) <br>_Binary timing (sync) lock flag: the hysteretic detector on_ `sync.lock` _, under_[_**dp\_mpsk\_receiver\_get\_sync\_lock\_rule()**_](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_get_sync_lock_rule) __ _the decision its two threshold getters describe, and the_`<prefix>.sync.locked` _telemetry probe's value. An indicator only, like the carrier's: it steers no loop and gates no output._ |
|  double | [**dp\_mpsk\_receiver\_get\_timing\_rate**](#function-dp_mpsk_receiver_get_timing_rate) (const [**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) \* state) <br>_Smoothed tracked samples per symbol — departs from the nominal_ `sps` _by exactly the sample-clock offset the timing loop is tracking._ |
|  double | [**dp\_mpsk\_receiver\_get\_zeta**](#function-dp_mpsk_receiver_get_zeta) (const [**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) \* state) <br>_Loop damping in use — derived_ `1/sqrt(2)` _unless pinned (§8.1)._ |
|  void | [**dp\_mpsk\_receiver\_reset**](#function-dp_mpsk_receiver_reset) ([**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) \* state) <br>_Re-seed the front end and both loops to their create-time state._  |
|  void | [**dp\_mpsk\_receiver\_set\_norm\_freq**](#function-dp_mpsk_receiver_set_norm_freq) ([**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) \* state, double val) <br>_Retune to_ `val` _cycles/sample: moves the LO centre there and zeroes the loop's residual estimate, so norm\_freq reads back exactly._ |
|  int | [**dp\_mpsk\_receiver\_set\_state**](#function-dp_mpsk_receiver_set_state) ([**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) \* state, const void \* blob) <br>_Restore running state from a blob taken by_ [_**dp\_mpsk\_receiver\_get\_state()**_](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_get_state) _._ |
|  int | [**dp\_mpsk\_receiver\_set\_telemetry**](#function-dp_mpsk_receiver_set_telemetry) ([**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) \* state, [**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* tlm, const char \* prefix, uint32\_t decim) <br>_Attach (or detach) a telemetry context across the receiver. Registers the receiver's own "&lt;prefix&gt;.lock" probe (the carrier lock EMA), the carrier loop's "&lt;prefix&gt;.car.e" / ".freq" / ".nco" / ".locked", the decided symbol's "&lt;prefix&gt;.sym.i" / ".sym.q", and the symbol-timing loop's "&lt;prefix&gt;.sync.e" / ".ctrl" / ".rate" / ".lock" / ".locked" / ".mu"_  _thirteen probes emitted once per recovered symbol_ _then the front end's AGC under "&lt;prefix&gt;.agc" ("&lt;prefix&gt;.agc.gain\_db" and "&lt;prefix&gt;.agc.level\_db"; see_[_**dp\_agc\_set\_telemetry()**_](agc__core_8h.md#function-dp_agc_set_telemetry) _). Fifteen probes total, all thinned by_`decim` _. Passing NULL detaches everything._ |
|  int | [**dp\_mpsk\_receiver\_shadow\_attach**](#function-dp_mpsk_receiver_shadow_attach) ([**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) \* s, int pulse, double beta, int span, size\_t symbols, size\_t capacity, uint64\_t rx\_id) <br>_Attach a log-only timing estimator ("shadow mode")._  |
|  const [**dp\_mpsk\_shadow\_block\_t**](structdp__mpsk__shadow__block__t.md) \* | [**dp\_mpsk\_receiver\_shadow\_blocks**](#function-dp_mpsk_receiver_shadow_blocks) (const [**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) \* s, size\_t \* n) <br>_The logged blocks, oldest first._  |
|  void | [**dp\_mpsk\_receiver\_shadow\_detach**](#function-dp_mpsk_receiver_shadow_detach) ([**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) \* s) <br>_Detach and free the shadow and its log; nothing when none._  |
|  uint64\_t | [**dp\_mpsk\_receiver\_shadow\_dropped**](#function-dp_mpsk_receiver_shadow_dropped) (const [**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) \* s) <br>_Blocks that did not fit the log. Nonzero means the run is incomplete._  |
|  void | [**dp\_mpsk\_receiver\_shadow\_push**](#function-dp_mpsk_receiver_shadow_push) ([**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) \* s, const void \* x, size\_t size, float \_Complex lo, int n\_lo) <br>_Take one input into the shadow estimator. Called by the step functions; not for callers._  |
|  void | [**dp\_mpsk\_receiver\_shadow\_scene**](#function-dp_mpsk_receiver_shadow_scene) ([**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) \* s, const char \* label) <br>_Label the blocks that end from here on._  |
|  void | [**dp\_mpsk\_receiver\_shadow\_stop**](#function-dp_mpsk_receiver_shadow_stop) ([**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) \* s) <br>_Log the block in progress as unfinished (end DP\_MPSK\_SHADOW\_STOP); call once when the input ends._  |
|  size\_t | [**dp\_mpsk\_receiver\_state\_bytes**](#function-dp_mpsk_receiver_state_bytes) (const [**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) \* state) <br>_Size of this receiver's serialized state blob, in bytes._  |
|  size\_t | [**dp\_mpsk\_receiver\_steps**](#function-dp_mpsk_receiver_steps) ([**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) \* state, const float \_Complex \* x, size\_t x\_len, float \_Complex \* out, size\_t max\_out) <br>_Demodulate a cf32 block and emit the recovered symbols._  |
|  size\_t | [**dp\_mpsk\_receiver\_steps\_max\_out**](#function-dp_mpsk_receiver_steps_max_out) ([**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) \* state) <br>_Output-capacity hint for the generated binding's steps()._  |
|  size\_t | [**dp\_mpsk\_receiver\_steps\_real**](#function-dp_mpsk_receiver_steps_real) ([**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) \* state, const float \* x, size\_t x\_len, float \_Complex \* out, size\_t max\_out) <br>_Demodulate a real f32 block and emit the recovered symbols._  |
|  size\_t | [**dp\_mpsk\_receiver\_steps\_real\_max\_out**](#function-dp_mpsk_receiver_steps_real_max_out) ([**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) \* state) <br>_Output-capacity hint for the generated binding's steps\_real()._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) [**JM\_HOT**](jm__perf_8h.md#define-jm_hot) int | [**mpsk\_receiver\_step\_real\_ted**](#function-mpsk_receiver_step_real_ted) ([**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) \* s, float x, float \_Complex \* y\_out, int ted) <br>_Push one REAL input sample; emit a symbol if it completed one._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) [**JM\_HOT**](jm__perf_8h.md#define-jm_hot) int | [**mpsk\_receiver\_step\_ted**](#function-mpsk_receiver_step_ted) ([**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) \* s, float \_Complex x, float \_Complex \* y\_out, int ted) <br>_Push one input sample; emit a symbol if it completed one._  |



























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**MPSK\_RECEIVER\_R\_STATE\_MAGIC**](mpsk__receiver__core_8h.md#define-mpsk_receiver_r_state_magic)  `[**DP\_FOURCC**](dp__state_8h.md#define-dp_fourcc) ('M', 'P', 'S', 'R')`<br> |
| define  | [**MPSK\_RECEIVER\_R\_STATE\_VERSION**](mpsk__receiver__core_8h.md#define-mpsk_receiver_r_state_version)  `3u /\* v3: packs the carrier centre \*/`<br> |
| define  | [**MPSK\_RECEIVER\_STATE\_MAGIC**](mpsk__receiver__core_8h.md#define-mpsk_receiver_state_magic)  `[**DP\_FOURCC**](dp__state_8h.md#define-dp_fourcc) ('M', 'P', 'S', 'K')`<br> |
| define  | [**MPSK\_RECEIVER\_STATE\_VERSION**](mpsk__receiver__core_8h.md#define-mpsk_receiver_state_version)  `/* multi line expression */`<br> |

## Detailed Description


A complete inline modem for a continuous (unspread) M-PSK signal at **any** input rate. It is the top of the polyphase family, and it is composition rather than machinery — it owns no filter, no NCO and no interpolator of its own:



```C++
x ──> MatchedDDC ──────────────────────────────> y ──> loops ──> symbols
       LO mix · CIC/HB cascade · matched filter        │
         ^                            ^                │
         └── freq_ctrl ── carrier ────┴── rate_ctrl ───┘
```



### One object, two front ends



A **real** IF — the usual output of a single-ended ADC — is the same receiver behind an R2C halfband, and it is a `real` flag on this state rather than a second type:



```C++
f32 in ──> MatchedDdcr ────────────────────────> y ──> the SAME loops
            halfband R2C (2:1) · LO mix · cascade · MF
```



Every loop, discriminator and demapper decision is one implementation over one [**mpsk\_rx\_loops\_t**](structmpsk__rx__loops__t.md). What the front end changes is exactly three things, and each is a rate convention rather than an algorithm:



* **The LO runs at half the input rate.** The R2C halfband decimates 2:1 (with the fs/4 shift baked in) _before_ the mix, so the LO sees `sps/2` samples per symbol — which is why [**mpsk\_rx\_loops\_t**](structmpsk__rx__loops__t.md) takes `lo_sps` separately from `sps`. `norm_freq` stays caller-facing in cycles/sample at the **input** rate, so the real face halves it on the way in and doubles it on the way out. Ddcr's tuning law is `norm_freq = -(2*f_c + 0.5)`.
* \*\*`sps` must exceed `2 * m_out`,\*\* strictly, against `sps >= m_out` for the complex face: the cascade behind the halfband runs at twice the overall rate and Ddcr requires that below 0.5.
* \*\*`init_norm_freq` means the real IF centre\*\* rather than a baseband residual.




The hot path is not tagged. There are two `step` entry points, each force- inlined onto [**mpsk\_rx\_fold**](mpsk__rx__loops_8h.md#function-mpsk_rx_fold), so the front end is a compile-time fact inside the sample loop and `real` is read only on cold paths (destroy, reset, telemetry, the frequency accessors and the state triplet).



* [**dp\_ddc\_state\_t**](ddc__core_8h.md#typedef-dp_ddc_state_t) (the matched flavor) mixes, decimates and matched-filters in the dot products it was already doing. Its terminal polyphase stage IS the matched filter, and the arm that stage selects IS the fractional symbol-timing delay.
* [**mpsk\_rx\_loops\_t**](structmpsk__rx__loops__t.md) closes a symbol-timing loop on the cascade's `rate_ctrl` port and a carrier loop on the LO's `freq_ctrl` port. The timing half is [**ratesync\_loop\_t**](structratesync__loop__t.md) — literally RateSync's loop, not a copy of it.




Carrier recovery follows the project rule, now structurally rather than by convention: **predetection de-rotation** happens in the LO at the front of the chain, and **postdetection discrimination** on the matched-filtered symbols at the end of it. ONE discriminator steers the one LO: the NDA M-th-power error on the on-time strobe, needing no data and no symbol timing, running from the first symbol to the last.


There is no acquisition/tracking handover to a decision-directed error. There was one, opt-in, until doppler#877 measured what it bought: across the ten paired cells where it engaged it moved 99% of the recovered symbols and changed the symbol error rate by a mean factor of 0.9999 (t = 0.28). See [**mpsk\_rx\_loops.h**](mpsk__rx__loops_8h.md) for why the strobe is the only sample either discriminator could have read.



### What the cascade buys



`sps` is a **double**, and the front end plans itself. At `sps = 8` the plan is a halfband or two and a terminal stage; at `sps = 256` it is a CIC followed by the same terminal stage, so the matched filter costs the same bank either way (~34 taps/arm at both ends of a 64x span of input rates, against the 4225 taps/arm a single-stage design would need). An irrational `sps` — a free-running ADC clock against the symbol clock — is no harder than an integer one, because the terminal stage takes a double rate (its phase is a 32-bit word, 2^-32 of an input interval) and the loop only has to steer the strobe.


The M-fold phase ambiguity is unchanged: resolve it with differential demapping (`bits(..., differential=1)`) or a sync word downstream. A DSSS-MPSK receiver is still `Dll(segments) -> MpskReceiver`.




**Warning:**

**This object's outputs are not bit-identical to releases before the cascade rebuild.** The matched filter became a polyphase bank instead of a dense FIR and the interpolator became a bank arm instead of a Farrow, so symbols move at the float level. `bn_carrier` also changed units: it is now normalised to the **symbol rate**, like `bn_timing`, rather than to the input sample rate — at the old default `sps = 8` the same number is now an 8x wider loop. Detection performance is unchanged (the fused matched filter measures on the Es/N0 bound); exact-output pins are not.


Lifecycle: `dp_mpsk_receiver_create -> (steps / bits / reset)* -> _destroy`.


Both examples name every argument, in the constructor's own parameter order, so a reader can check a call against the signature without counting commas. Fifteen positional numbers cannot be read, and they were not being read: the complex example below carried SIXTEEN arguments to a fifteen-parameter function  one left behind by a retired parameter  and said so to nobody, because nothing in the tree compiles a header's example block.



```C++
// QPSK, 8 samples/symbol, I&D matched filter, NDA acquisition.
const int    m              = 4;     // QPSK
const double sps            = 8.0;   // samples per symbol
const size_t m_out          = 4;     // terminal outputs per symbol
const int    pulse          = MPSK_RX_PULSE_IANDD;
const double rrc_beta       = 0.35;  // pulse=rrc only; inert for I&D
const int    rrc_span       = 8;     //   "
const double bn_carrier     = 0.01;  // x symbol rate
const double zeta           = 0.707; // usual damping; 1.0 = critical
const double bn_timing      = 0.01;  // x symbol rate
const double lock_thresh    = 0.0;   // 0 derives; MPSK_RX_LOCK_THRESH_DEFAULT
const double init_norm_freq = 0.0;   // no prior carrier estimate
const int    differential   = 0;     // coherent demap
const size_t num_phases     = 0;     // 0 derives 64, the saturation point
const int    agc            = 1;     // one AGC, inside the cascade
const double bn_agc_ratio   = MPSK_RX_AGC_BW_RATIO;

dp_mpsk_receiver_state_t *rx = dp_mpsk_receiver_create (
    m, sps, m_out, pulse, rrc_beta, rrc_span, bn_carrier, zeta,
    bn_timing, lock_thresh, init_norm_freq, differential, num_phases,
    agc, bn_agc_ratio);
float _Complex sym[256];
size_t k = dp_mpsk_receiver_steps (rx, rx_in, rx_len, sym, 256);
double f = dp_mpsk_receiver_get_norm_freq (rx);  // tracked residual carrier
dp_mpsk_receiver_destroy (rx);
```



The real-IF face is the same call with `_real` on both ends. It lives here rather than on [**dp\_mpsk\_receiver\_create\_real()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_create_real) because a constructor's own example block is what jm renders as that class's Python `Examples`, so a C block THERE replaces the Python doctest instead of adding to it. Here it reaches a C reader and costs the Python face nothing.



```C++
// QPSK on a real IF at 0.2*fs, 32 samples/symbol, I&D matched filter.
// Same parameters as above; only the three noted in this block differ.
const int    m              = 4;
const double sps            = 32.0;  // > 2 * m_out: the cascade behind
const size_t m_out          = 0;     //   the R2C halfband runs at 2x, and
                                     //   0 derives m_out = 8
const int    pulse          = MPSK_RX_PULSE_IANDD;
const double rrc_beta       = 0.35;
const int    rrc_span       = 8;
const double bn_carrier     = 0.01;
const double zeta           = 0.0;   // 0 derives
const double bn_timing      = 0.01;
const double lock_thresh    = 0.0;   // 0 derives
const double init_norm_freq = 0.2;   // the real IF CENTRE, not a residual
const int    differential   = 0;
const size_t num_phases     = 0;     // 0 derives
const int    agc            = 1;
const double bn_agc_ratio   = 0.0;   // 0 derives

dp_mpsk_receiver_state_t *rx = dp_mpsk_receiver_create_real (
    m, sps, m_out, pulse, rrc_beta, rrc_span, bn_carrier, zeta,
    bn_timing, lock_thresh, init_norm_freq, differential, num_phases,
    agc, bn_agc_ratio);
float _Complex sym[256];
size_t k = dp_mpsk_receiver_steps_real (rx, rx_in, rx_len, sym, 256);
dp_mpsk_receiver_destroy (rx);
```
 



    
## Public Types Documentation




### enum dp\_mpsk\_shadow\_end\_t 

_Why a shadow block closed._ 
```C++
enum dp_mpsk_shadow_end_t {
    DP_MPSK_SHADOW_FULL = 0,
    DP_MPSK_SHADOW_RX_RESET,
    DP_MPSK_SHADOW_RESTORE,
    DP_MPSK_SHADOW_STOP
};
```




<hr>



### typedef dp\_mpsk\_shadow\_t 

_A receiver's shadow estimator and its log. Opaque._ 
```C++
typedef struct dp_mpsk_shadow dp_mpsk_shadow_t;
```




<hr>
## Public Functions Documentation




### function dp\_mpsk\_receiver\_bits 

_Demodulate a cf32 block and emit hard Gray-coded bits._ 
```C++
size_t dp_mpsk_receiver_bits (
    dp_mpsk_receiver_state_t * state,
    const float _Complex * x,
    size_t x_len,
    uint8_t * out,
    size_t max_out
) 
```



Like [**dp\_mpsk\_receiver\_steps()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_steps), but each recovered symbol is sliced to its nearest M-PSK point and unpacked to log2(M) hard bits (LSB-first). With the differential option set at create time, the Gray label is taken from the phase _difference_ between consecutive symbols (rotation-invariant — it resolves the M-fold carrier ambiguity), else from the absolute (coherent) decision.




**Parameters:**


* `state` Receiver state. Must be non-NULL. 
* `x` Input cf32 samples. 
* `x_len` Number of input samples. 
* `out` Output bytes (0/1); caller provides `max_out` capacity. 
* `max_out` Output capacity. 



**Returns:**

Number of bits written. 
```C++
>>> import numpy as np
>>> from doppler.track import MpskReceiver
>>> rng = np.random.default_rng(3)
>>> idx = rng.integers(0, 2, 3000)                  # BPSK payload bits
>>> tx = np.repeat(np.exp(1j * np.pi * idx), 8).astype(np.complex64)
>>> rx = MpskReceiver(m=2, sps=8, m_out=4, bn_carrier=0.005)
>>> b = rx.bits(tx)                                 # 1 hard bit/symbol
>>> b.size
2998
>>> # settled tail matches the payload, up to the BPSK
>>> # inversion ambiguity and the pipeline's one-symbol lead
>>> tail = np.mean(b[1001:2001] != idx[1000:2000])
>>> round(float(min(tail, 1 - tail)), 3)
0.0
```
 





        

<hr>



### function dp\_mpsk\_receiver\_bits\_max\_out 

_Output capacity bits() needs for an_ `x_len-sample` _block._
```C++
size_t dp_mpsk_receiver_bits_max_out (
    dp_mpsk_receiver_state_t * state,
    size_t x_len
) 
```



A block yields at most one symbol per input sample, of log2(M) bits each, so `x_len * log2(M)` bits always fit. The bound used to be the input length alone, which 8PSK at an `sps` below 3 outruns; the bits past it were dropped silently (doppler#2643).




**Parameters:**


* `state` Receiver state; its M sets the bits per symbol. 
* `x_len` Input samples in the block. 



**Returns:**

`x_len * log2(M)`. 





        

<hr>



### function dp\_mpsk\_receiver\_bits\_real 

_Demodulate a real f32 block and emit hard Gray-coded bits._ 
```C++
size_t dp_mpsk_receiver_bits_real (
    dp_mpsk_receiver_state_t * state,
    const float * x,
    size_t x_len,
    uint8_t * out,
    size_t max_out
) 
```



[**dp\_mpsk\_receiver\_bits()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_bits) taking real samples. Requires a state built by [**dp\_mpsk\_receiver\_create\_real()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_create_real). Hard Gray-coded bits, log2(m) bytes of 0/1 per recovered symbol, LSB-first: coherent, or from the phase difference of consecutive symbols when created with differential = 1.




**Parameters:**


* `state` Must be non-NULL. 
* `x` Real f32 input samples. 
* `x_len` Number of input samples. 
* `out` Output bytes (0/1); caller provides `max_out` capacity. 
* `max_out` Output capacity. 



**Returns:**

Number of bits written. 
```C++
>>> import numpy as np
>>> from doppler.track import MpskReceiverR
>>> rng = np.random.default_rng(3)
>>> idx = rng.integers(0, 2, 2400)                  # BPSK payload bits
>>> bb = np.repeat(np.exp(1j * np.pi * idx), 32)
>>> n = np.arange(bb.size)
>>> x = (0.4 * bb * np.exp(2j * np.pi * 0.25 * n)).real  # IF at fs/4
>>> x = np.ascontiguousarray(x.astype(np.float32))
>>> rx = MpskReceiverR(m=2, sps=32, m_out=8, init_norm_freq=0.25,
...                    bn_carrier=0.005)
>>> b = rx.bits(x)                                  # 1 hard bit/symbol
>>> b.size
2398
>>> # settled tail matches the payload, up to the BPSK
>>> # inversion ambiguity
>>> tail = np.mean(b[1500:2300] != idx[1500:2300])
>>> round(float(min(tail, 1 - tail)), 3)
0.0
```
 





        

<hr>



### function dp\_mpsk\_receiver\_bits\_real\_max\_out 

_Output-capacity hint for the generated binding's bits\_real()._ 
```C++
size_t dp_mpsk_receiver_bits_real_max_out (
    dp_mpsk_receiver_state_t * state
) 
```



Always returns 0, which the binding reads as "the input length is a safe
bound": `sps > 2 * m_out >= 4`, so a block yields at most `x_len / 4` symbols of at most 3 bits each, which is below the input length.




**Parameters:**


* `state` Receiver state (unused). 



**Returns:**

0. 





        

<hr>



### function dp\_mpsk\_receiver\_create 

_Create an M-PSK receiver._ 
```C++
dp_mpsk_receiver_state_t * dp_mpsk_receiver_create (
    int m,
    double sps,
    size_t m_out,
    int pulse,
    double rrc_beta,
    int rrc_span,
    double bn_carrier,
    double zeta,
    double bn_timing,
    double lock_thresh,
    double init_norm_freq,
    int differential,
    size_t num_phases,
    int agc,
    double bn_agc_ratio
) 
```





**Parameters:**


* `m` Constellation order M, 2/4/8 (default 4 = QPSK). 
* `sps` Samples per symbol; any double &gt;= `m_out` (8.0 by default, but 17.33389 is equally valid). 
* `m_out` Terminal outputs per symbol: even, 2..8. **0 (the default) derives it** — the largest even count in 2..8 the rate allows, via [**mpsk\_rx\_derive\_m\_out**](mpsk__rx__loops_8h.md#function-mpsk_rx_derive_m_out), which is `8` at the default `sps = 8`; pass a value only to pin one. Read it back with [**dp\_mpsk\_receiver\_get\_m\_out()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_get_m_out). Gardner needs the half-symbol gate. The derived answer reaches 8 for two reasons. The matched filter: the rectangle is one symbol wide, so its filter is an m\_out-tap sum spanning it, and a smaller m\_out samples the same integral more coarsely. Measured on QPSK at sps = 8 against EVM\_dB = -(Es/N0)\_dB, at 18 dB Es/N0: on the bound to 0.05 dB at 8, 0.8 dB off it at 4. And the M-th-power discriminator: `z^M` auto-convolves the spectrum M times, spreading energy over ~`M*Rs`, and whatever exceeds the update rate folds back onto itself. A clean strobe raises to a constant with nothing to fold, but every departure from clean (ISI, timing error, noise) is splattered M-fold and aliased — so the nonlinearity's tolerance for a coarse matched filter COLLAPSES as M grows. The first reason is M-independent; the second is not. Measured (halving m\_out from 8 to 4, each M at its own SER=1e-3 anchor): BPSK 1.7 dB, QPSK 1.6 dB, **8PSK 3.0 dB** — the last also sitting 0.87 dB from the fully-scattered EVM floor, i.e. barely distinguishable from noise. **So m\_out = 8 is not optional at M = 8.** **Never pair 2 with MPSK\_RX\_PULSE\_IANDD** — the filter degenerates to a two-tap sum, the eye barely opens and acquisition itself fails about half the time. Replaces the old `n` (NDA arm dumps/symbol), which the cascade's own outputs now serve. 
* `pulse` Matched-filter shape (default MPSK\_RX\_PULSE\_IANDD). 
* `rrc_beta` RRC roll-off in `[0, 1]` (default 0.35; RRC only). 
* `rrc_span` RRC one-sided span in symbols (default 8; RRC only). 
* `bn_carrier` Carrier loop noise bandwidth, **normalised to the symbol rate** (default 0.01). A carrier loop here closes around the matched filter, so its dead time is that filter's group delay — keep it a small fraction of the symbol rate, as a real receiver does. 
* `zeta` Damping factor for both loops. **0 (the default) derives it** as `1/sqrt(2)` ([**MPSK\_RX\_ZETA\_DEFAULT**](mpsk__rx__loops_8h.md#define-mpsk_rx_zeta_default)) — a constant rather than a computation, since nothing in this receiver moves the optimal damping and both loops already share one value. Read it back with [**dp\_mpsk\_receiver\_get\_zeta()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_get_zeta). 
* `bn_timing` Symbol-timing loop noise bandwidth, normalised to the symbol rate (default 0.01). 
* `lock_thresh` Declare threshold for the carrier lock indicator, on the carrier lock metric. **0 (the default) derives it** as `sigma_H0 * eta(Pfa)` = `0.1132 * 4.4159` = `0.4999` ([**MPSK\_RX\_LOCK\_THRESH\_DEFAULT**](mpsk__rx__loops_8h.md#define-mpsk_rx_lock_thresh_default)), which is the 0.5 that used to be hand-picked — so the derivation changed no behaviour, and is here because a number that was picked and a number that was derived look identical until one has to move. Read it back with [**dp\_mpsk\_receiver\_get\_lock\_thresh()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_get_lock_thresh). The drop threshold sits at 0.8x for level hysteresis, and both directions are verify-counted (8 symbols up / 32 down). The metric is `Re((z/|z|)^M)` smoothed by an EMA, whose noise-only sd is 0.1132 for **every** M, so the threshold is 4.42 noise sigmas — a per-look false-alarm probability of 5e-6. To pin your own, divide your Pfa's z-score into 0.1132 rather than picking by feel; see [**carrier\_nda\_core.h**](carrier__nda__core_8h.md) for the derivation and the measured verification. 
* `init_norm_freq` Seed carrier frequency, cycles/sample at the input rate (default 0.0). This is the centre the LO is tuned to; the loop tracks the residual around it. 
* `differential` bits(): differential (rotation-invariant) demap (default 0 = coherent). 
* `num_phases` Terminal-stage bank arms; a power of two. **0 (the default) derives it** as 64 ([**MPSK\_RX\_NUM\_PHASES\_DEFAULT**](mpsk__rx__loops_8h.md#define-mpsk_rx_num_phases_default)), the measured saturation point — against the 1024 that used to be the default, a 16x bank for no measurable gain. Read it back with [**dp\_mpsk\_receiver\_get\_num\_phases()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_get_num_phases). Sets the timing resolution to `1/num_phases` of an output period. 
* `agc` Non-zero (default) puts the receiver's ONE AGC in the front-end cascade, immediately before the terminal matched stage. **It serves BOTH loops** — carrier and timing both run on its output, so it is a dynamic element inside both, which is why [**mpsk\_rx\_agc\_bn**](mpsk__rx__loops_8h.md#function-mpsk_rx_agc_bn) sizes it against the SLOWER of the two rather than against timing alone. What differs is only why the level matters to each: the timing detector normalises by a slope computed at construction for a unit-amplitude stream ([**dp\_symsync\_ted\_slope**](symsync__core_8h.md#function-dp_symsync_ted_slope)), so a level error is a loop-gain error there directly; the carrier detector normalises by its own `|z|^M` ([**carrier\_nda\_disc**](carrier__nda__core_8h.md#function-carrier_nda_disc)), so it is immune to the level itself but still sees the AGC's transient. Pass 0 and the receiver is un-levelled: the timing loop is under-driven by `A^2`, which at an input amplitude of 0.25 is 16x. The reference is derived from the bank's own pulse energy, not chosen. 
* `bn_agc_ratio` That AGC's bandwidth as a fraction of the SLOWEST loop it feeds, `min(bn_carrier, bn_timing)` — see [**mpsk\_rx\_agc\_bn**](mpsk__rx__loops_8h.md#function-mpsk_rx_agc_bn). Must be in (0, 1); construction refuses 1 or above rather than warning, because at 1 the AGC is exactly as fast as a loop it feeds and past that it is faster, and two level-correcting loops at the same speed integrate against each other. **0 (the default) derives it** as `MPSK_RX_AGC_BW_RATIO` = 0.05, 20x slower than the slowest loop it feeds ([**MPSK\_RX\_AGC\_RATIO\_DEFAULT**](mpsk__rx__loops_8h.md#define-mpsk_rx_agc_ratio_default)); 0 is the one value below 1 that is a request rather than a rejection. Read it back with [**dp\_mpsk\_receiver\_get\_bn\_agc\_ratio()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_get_bn_agc_ratio). 



**Returns:**

Heap-allocated state, or NULL on invalid args / allocation failure.




**Note:**

**Zero means derive**, for `m_out`, `zeta`, `lock_thresh`, `num_phases` and `bn_agc_ratio` (gh-644). Every one of those validators previously REJECTED zero, so no working call site can be relying on it, which is what makes the derivation additive rather than a break. The derivation runs BEFORE the validation, so a derived answer faces the same guards a supplied one does. Each is reported back by a getter — without that, `0` would be an instruction whose result nobody can see. See docs/design/mpsk.md §8.1. 




**Note:**

Caller must call [**dp\_mpsk\_receiver\_destroy()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_destroy) when done. 





        

<hr>



### function dp\_mpsk\_receiver\_create\_bpsk 

_A BPSK receiver stated in the units a caller actually holds: Hz._ 
```C++
dp_mpsk_receiver_state_t * dp_mpsk_receiver_create_bpsk (
    double sample_rate_hz,
    double symbol_rate_hz,
    double carrier_freq_hz,
    int pulse,
    double rrc_beta,
    int rrc_span,
    double bn_carrier,
    double bn_timing,
    int differential,
    int agc
) 
```



Same core, same loops, same methods — this differs from [**dp\_mpsk\_receiver\_create()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_create) only in what it ASKS FOR, and that is the point. A caller with a capture holds a sample rate, a symbol rate and a carrier frequency, all in Hz. They do not hold `sps`: that is `fs / Rs`, a ratio this library computes for its own use in selecting a cascade and in costing it. Requiring it makes the caller derive an internal quantity, and then it spreads — because `sps` is in the constructor, `init_norm_freq` has to be cycles per SAMPLE, so stating a carrier offset needs `sps` and `fs` both, while the loop bandwidth on the next line is normalised to the SYMBOL rate. One constructor, two normalisations, and the conversion between them is the caller's problem.


So the conversion happens here, once: `sps = sample_rate_hz / symbol_rate_hz` and the LO centre is `carrier_freq_hz / sample_rate_hz`. Nothing on this signature is normalised to anything.


\*\*`m` is absent because the type says it.\*\* That is the cheapest parameter to remove and the easiest to miss: a fact carried by the class name is not a parameter on that class.


Every argument this does not take is a derive-request in the delegate below — `m_out`, `zeta`, `lock_thresh`, `num_phases`, `bn_agc_ratio` all ask create() for the derived answer, and the NDA tap is the one measured to work at every battery point. They are absent because nobody has a use for them here, not because they are unavailable: `MpskReceiver` still takes every one.




**Parameters:**


* `sample_rate_hz` ADC sample rate, Hz. Must be &gt; 0. 
* `symbol_rate_hz` Symbol rate, Hz. Must be &gt; 0, and must leave `sample_rate_hz / symbol_rate_hz` at or above the derived `m_out` — a rate that cannot be strobed is refused rather than approximated. 
* `carrier_freq_hz` Carrier centre, Hz (default 0 — complex baseband). `|carrier_freq_hz|` must be under `sample_rate_hz / 2`; a centre outside Nyquist is a mis-stated capture, not a tuning request. 
* `pulse` Matched-filter shape (default MPSK\_RX\_PULSE\_IANDD). 
* `rrc_beta` RRC roll-off in `[0, 1]` (default 0.35; RRC only). 
* `rrc_span` RRC one-sided span in symbols (default 8; RRC only). 
* `bn_carrier` Carrier loop noise bandwidth, normalised to the symbol rate (default 0.01). 
* `bn_timing` Symbol-timing loop noise bandwidth, normalised to the symbol rate (default 0.01). 
* `differential` bits(): differential (rotation-invariant) demap (default 0, coherent). 
* `agc` Front-end AGC (default 1). 



**Returns:**

Heap-allocated state, or NULL on invalid args / allocation failure. Destroy with [**dp\_mpsk\_receiver\_destroy()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_destroy) like any other.



```C++
>>> from doppler.track import BpskReceiver
>>> rx = BpskReceiver(sample_rate_hz=8e6, symbol_rate_hz=1e6)
>>> rx.m                 # the type says it
2
>>> rx.sps               # derived from the two rates, not asked for
8.0
```
 


        

<hr>



### function dp\_mpsk\_receiver\_create\_real 

_Create the same receiver behind an R2C halfband: a real IF in._ 
```C++
dp_mpsk_receiver_state_t * dp_mpsk_receiver_create_real (
    int m,
    double sps,
    size_t m_out,
    int pulse,
    double rrc_beta,
    int rrc_span,
    double bn_carrier,
    double zeta,
    double bn_timing,
    double lock_thresh,
    double init_norm_freq,
    int differential,
    size_t num_phases,
    int agc,
    double bn_agc_ratio
) 
```



The real-input face. **Every parameter means what it means on [**dp\_mpsk\_receiver\_create()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_create)** — same names, same order, same types, same derivations, the same "zero means derive" rule — because this is the same object and not a twin of it. Only the three rate conventions in this file's header block differ, and each is named against the parameter it touches below.


A real-valued IF is the usual output of a single-ended ADC, so this is the face that takes a digitiser's samples directly. Everything downstream — symbols, bits, telemetry, serialization — is one implementation shared with the complex face.




**Parameters:**


* `m` As [**dp\_mpsk\_receiver\_create()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_create). 
* `sps` Samples per symbol at the REAL input; any double **strictly greater than `2 * m_out`**. The cascade behind the halfband runs at twice the overall rate, and Ddcr requires that rate below 0.5 — so where the complex face accepts `sps >= m_out`, this one needs twice the headroom. Derived `m_out` honours the same bound ([**mpsk\_rx\_derive\_m\_out**](mpsk__rx__loops_8h.md#function-mpsk_rx_derive_m_out) takes the constraint, not the rate), so a caller cannot pair an `sps` and an `m_out` that will not construct. 
* `m_out` As [**dp\_mpsk\_receiver\_create()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_create); **0 derives** it against the strict `sps/2` cap above rather than `sps`. 
* `pulse` As [**dp\_mpsk\_receiver\_create()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_create). 
* `rrc_beta` As [**dp\_mpsk\_receiver\_create()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_create). 
* `rrc_span` As [**dp\_mpsk\_receiver\_create()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_create). 
* `bn_carrier` As [**dp\_mpsk\_receiver\_create()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_create). Still normalised to the SYMBOL rate: the halfband moves the LO's clock, not the loop's units. 
* `zeta` As [**dp\_mpsk\_receiver\_create()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_create); 0 derives. 
* `bn_timing` As [**dp\_mpsk\_receiver\_create()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_create). 
* `lock_thresh` As [**dp\_mpsk\_receiver\_create()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_create); 0 derives. 
* `init_norm_freq` The real IF **centre**, cycles/sample at the real input rate. An IF at `0.2 * fs` is `0.2`; the halved value the LO actually uses is this object's business, not the caller's. A real IF must be tuned near — this face does not acquire from a cold zero the way the complex one does, so the centre is where the tap's pull-in range sits _around_. 
* `differential` As [**dp\_mpsk\_receiver\_create()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_create). 
* `num_phases` As [**dp\_mpsk\_receiver\_create()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_create); 0 derives. 
* `agc` As [**dp\_mpsk\_receiver\_create()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_create). The AGC sits inside the cascade BEHIND the halfband, so it levels the analytic signal at the intermediate rate, which is also where the noise has already been filtered. 
* `bn_agc_ratio` As [**dp\_mpsk\_receiver\_create()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_create); 0 derives. 



**Returns:**

Heap-allocated state, or NULL on invalid args / allocation failure. Destroy with [**dp\_mpsk\_receiver\_destroy()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_destroy) like any other.


Deliberately carries NO example block, exactly like [**dp\_mpsk\_receiver\_create()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_create) above  the C usage MOVED to this file's header comment, it was not dropped. A constructor's own example block is what jm renders as the class's Python `Examples`, so a C block here does not add an example, it REPLACES the generated Python one. That is how `MpskReceiverR` came to be the one public class with no runnable example: it had looked covered only because a view used to inherit its parent's docstring, which just-makeit 0.70.1 correctly stopped doing.


(Written without naming the doxygen command itself: the command is recognised inside backticks too, so spelling it here would open a block that never closes and swallow every declaration below.) 


        

<hr>



### function dp\_mpsk\_receiver\_destroy 

_Destroy an M-PSK receiver and release all memory._ 
```C++
void dp_mpsk_receiver_destroy (
    dp_mpsk_receiver_state_t * state
) 
```





**Parameters:**


* `state` May be NULL. 




        

<hr>



### function dp\_mpsk\_receiver\_get\_agc\_gain\_db 

_Gain the front end's AGC is applying, in dB; 0.0 when_ `agc` _= 0._
```C++
double dp_mpsk_receiver_get_agc_gain_db (
    const dp_mpsk_receiver_state_t * state
) 
```



The cascade's own level correction, read back rather than inferred. This is the diagnostic for a level problem: a receiver that will not lock with a healthy `lock` statistic, or one whose timing loop behaves differently at two input levels, is asking about this number. It settles at `-10*log10(P_in / P_ref)` where `P_ref` is the power a unit-amplitude symbol stream has where the AGC sits, so a reading far from 0 dB says the input is far from the level the cascade was built for  which is fine, and is exactly what the AGC is for, but is worth knowing.


Separate from the cascade's filter response ([**dp\_RateConverter\_gain()**](RateConverter__core_8h.md#function-dp_rateconverter_gain)), which is computed from coefficients and stays 1.0; the two multiply.




**Parameters:**


* `state` Receiver state. Must be non-NULL. 



**Returns:**

The AGC's current gain in dB (from the cascade's AGC); 0.0 when the receiver was built with `agc` = 0. 





        

<hr>



### function dp\_mpsk\_receiver\_get\_bn\_agc\_ratio 

_AGC bandwidth ratio in use — derived unless pinned (§8.1)._ 
```C++
double dp_mpsk_receiver_get_bn_agc_ratio (
    const dp_mpsk_receiver_state_t * state
) 
```





**Parameters:**


* `state` Receiver state. Must be non-NULL. 



**Returns:**

bn\_agc\_ratio in (0, 1), as validated at create; reported even when the receiver was built with `agc` = 0. 





        

<hr>



### function dp\_mpsk\_receiver\_get\_clipped 

_Has the cascade's CIC stage clipped its input since the last reset? A CIC bounds its input to its full scale (4.0 as built) and clips silently at and past that, which costs ~25 dB of EVM behind a perfectly healthy lock._ 
```C++
int dp_mpsk_receiver_get_clipped (
    const dp_mpsk_receiver_state_t * state
) 
```





**Parameters:**


* `state` Receiver state. Must be non-NULL. 



**Returns:**

1 if the front end reports a clip since create/reset, else 0 (also 0 when the planned cascade has no CIC stage). 





        

<hr>



### function dp\_mpsk\_receiver\_get\_last\_error 

_Carrier loop phase discriminator (rad) — the residual phase the loop is trying to null; loop stress._ 
```C++
double dp_mpsk_receiver_get_last_error (
    const dp_mpsk_receiver_state_t * state
) 
```





**Parameters:**


* `state` Receiver state. Must be non-NULL. 



**Returns:**

The most recent discriminator output, radians; 0.0 before the first symbol and after reset. 





        

<hr>



### function dp\_mpsk\_receiver\_get\_lock 

_The raw carrier lock statistic: the EMA of the M-th-power NDA lock signal, near 1 when locked and near 0 on noise. It chatters at the threshold;_ `locked` _is the de-chattered decision made on it._
```C++
double dp_mpsk_receiver_get_lock (
    const dp_mpsk_receiver_state_t * state
) 
```





**Parameters:**


* `state` Receiver state. Must be non-NULL. 



**Returns:**

The lock EMA, nominally between -1 and 1; 0.0 before the first symbol and after reset. 





        

<hr>



### function dp\_mpsk\_receiver\_get\_lock\_drop\_thresh 

_Carrier DROP threshold in use —_ `MPSK_RX_LOCK_DOWN` _x the declare threshold, the level hysteresis the pair is stated with._
```C++
double dp_mpsk_receiver_get_lock_drop_thresh (
    const dp_mpsk_receiver_state_t * state
) 
```



Readable for the same reason the declare side is: a caller plotting the lock statistic needs both edges to know what the decision was reading, and deriving `0.8 *` in a plotting script puts a second copy of the hysteresis rule outside the object that owns it.




**Parameters:**


* `state` Receiver state. Must be non-NULL. 



**Returns:**

Drop threshold on the carrier lock EMA (`MPSK_RX_LOCK_DOWN * lock_thresh`). 





        

<hr>



### function dp\_mpsk\_receiver\_get\_lock\_rule 

_The carrier lock decision's whole rule: lock\_thresh, lock\_drop\_thresh and the verify counts (8 up, 32 down) that the two threshold getters leave out._ 
```C++
dp_lockdet_rule_t dp_mpsk_receiver_get_lock_rule (
    const dp_mpsk_receiver_state_t * state
) 
```





**Parameters:**


* `state` Receiver state. Must be non-NULL. 



**Returns:**

The rule ([**dp\_lockdet\_rule()**](lockdet__core_8h.md#function-dp_lockdet_rule)). 





        

<hr>



### function dp\_mpsk\_receiver\_get\_lock\_thresh 

_Carrier lock DECLARE threshold in use — derived unless pinned (§8.1). It gates no loop and no output; see_ [_**mpsk\_rx\_loops.h**_](mpsk__rx__loops_8h.md) _._
```C++
double dp_mpsk_receiver_get_lock_thresh (
    const dp_mpsk_receiver_state_t * state
) 
```





**Parameters:**


* `state` Receiver state. Must be non-NULL. 



**Returns:**

Declare threshold on the carrier lock EMA. 





        

<hr>



### function dp\_mpsk\_receiver\_get\_lock\_time 

_Symbols from reset to the FIRST carrier-lock declaration, or -1 if the receiver has not locked yet._ 
```C++
int64_t dp_mpsk_receiver_get_lock_time (
    const dp_mpsk_receiver_state_t * state
) 
```



The acquisition time, as a number a caller can read rather than infer by polling `locked` in a loop. Dated by the same hysteretic detector `dp_mpsk_receiver_get_locked()` reports, so the two cannot disagree.


In SYMBOLS, not seconds: `bn_carrier` and `bn_timing` are both normalised to the symbol rate, so a settling budget quoted in symbols is comparable across every input rate, and a caller with `Rs` divides once. Only the first declaration is dated — a drop and re-acquire does not restamp it, because the question this answers is "how long did this receiver take to
lock", not "when did it last hold". [**dp\_mpsk\_receiver\_reset()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_reset) clears it to -1.




**Parameters:**


* `state` Receiver state. Must be non-NULL. 



**Returns:**

Symbols from reset to the first lock declaration, or -1 if the receiver has never declared lock since create/reset. 





        

<hr>



### function dp\_mpsk\_receiver\_get\_locked 

_Binary carrier-lock flag from the loop's hysteretic (up/down verify-counted) lock detector — de-chattered, unlike the raw metric._ 
```C++
int dp_mpsk_receiver_get_locked (
    const dp_mpsk_receiver_state_t * state
) 
```





**Parameters:**


* `state` Receiver state. Must be non-NULL. 



**Returns:**

1 while carrier lock is declared, else 0 (0 after create and reset). 





        

<hr>



### function dp\_mpsk\_receiver\_get\_m 

_Constellation order M (2, 4 or 8), as constructed._ 
```C++
int dp_mpsk_receiver_get_m (
    const dp_mpsk_receiver_state_t * state
) 
```





**Parameters:**


* `state` Receiver state. Must be non-NULL. 



**Returns:**

M. 





        

<hr>



### function dp\_mpsk\_receiver\_get\_m\_out 

_Terminal outputs per symbol (the old_ `n` _, now the cascade's)._
```C++
size_t dp_mpsk_receiver_get_m_out (
    const dp_mpsk_receiver_state_t * state
) 
```





**Parameters:**


* `state` Receiver state. Must be non-NULL. 



**Returns:**

m\_out in use: the value passed to create, or the derived one when 0 was passed. 





        

<hr>



### function dp\_mpsk\_receiver\_get\_nco\_freq 

_Instantaneous NCO frequency command (carrier loop filter output, cycles/sample): mean tracks a ramp with no lag, variance is loop stress._ 
```C++
double dp_mpsk_receiver_get_nco_freq (
    const dp_mpsk_receiver_state_t * state
) 
```



The centre plus the full PI command (integrator AND proportional term), in the receiver's sign convention and at the input rate. Equals the centre before the first symbol. 

**Parameters:**


* `state` Receiver state. Must be non-NULL. 



**Returns:**

LO frequency being applied, cycles/sample at the input rate. 





        

<hr>



### function dp\_mpsk\_receiver\_get\_norm\_freq 

_Carrier frequency the receiver is tracking, cycles/sample at the input rate: the create-time centre plus the loop's own estimate._ 
```C++
double dp_mpsk_receiver_get_norm_freq (
    const dp_mpsk_receiver_state_t * state
) 
```



The estimate is the carrier loop filter's integrator (the frequency memory), excluding the proportional nudge; on a real-IF receiver it is converted from the LO's half rate back to the input rate. Equals the carrier center right after create, reset or a retune: that is `init_norm_freq`, or the last [**dp\_mpsk\_receiver\_set\_norm\_freq()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_set_norm_freq) value once one has been made (reset keeps a retuned center). 

**Parameters:**


* `state` Receiver state. Must be non-NULL. 



**Returns:**

Tracked carrier frequency, cycles/sample at the input rate. 





        

<hr>



### function dp\_mpsk\_receiver\_get\_num\_phases 

_Matched-filter bank arms in use — derived unless pinned (§8.1)._ 
```C++
size_t dp_mpsk_receiver_get_num_phases (
    const dp_mpsk_receiver_state_t * state
) 
```





**Parameters:**


* `state` Receiver state. Must be non-NULL. 



**Returns:**

Number of polyphase arms in the cascade's terminal stage. 





        

<hr>



### function dp\_mpsk\_receiver\_get\_settle\_time 

_Symbols emitted before both loops have settled: where a steady-state measurement of the output may start._ 
```C++
double dp_mpsk_receiver_get_settle_time (
    const dp_mpsk_receiver_state_t * state
) 
```



The timing loop's [**dp\_ratesync\_loop\_settle\_time()**](ratesync__core_8h.md#function-dp_ratesync_loop_settle_time) plus the carrier loop's [**dp\_loop\_filter\_settle\_time()**](loop__filter__core_8h.md#function-dp_loop_filter_settle_time) at DP\_LOOP\_FILTER\_SETTLE\_EPS, each from its own bandwidth and the shared damping. They add because the loops are in cascade: the carrier discriminator reads the on-time strobe, so the carrier settles after the timing has. At the default damping that is `2.59 / bn_timing + 2.59 / bn_carrier` symbols.


A design figure, known at construction, where [**dp\_mpsk\_receiver\_get\_lock\_time()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_get_lock_time) is an observation: `locked` declares on a statistic that crossed a threshold, which it does while the loops are still moving, so the first declaration comes well before this. It is the linear loops' figure, for a start inside each detector's range; a carrier offset's own transient is not counted.


Example (Python): 
> 
> 
> from doppler.track import MpskReceiver rx = MpskReceiver(m=2, sps=8, m\_out=4, bn\_carrier=0.01, 


... bn\_timing=0.005) 
> 
> 
> round(rx.settle\_time) 


779




**Parameters:**


* `state` Receiver state. Must be non-NULL. 



**Returns:**

Symbols, from the first one emitted; infinity when either bandwidth is 0. 





        

<hr>



### function dp\_mpsk\_receiver\_get\_sps 

_Nominal samples per symbol at the receiver's input, as constructed;_ `timing_rate` _is the tracked value._
```C++
double dp_mpsk_receiver_get_sps (
    const dp_mpsk_receiver_state_t * state
) 
```





**Parameters:**


* `state` Receiver state. Must be non-NULL. 



**Returns:**

Nominal samples per symbol. 





        

<hr>



### function dp\_mpsk\_receiver\_get\_state 

_Serialize the receiver's running state into_ `blob` _._
```C++
void dp_mpsk_receiver_get_state (
    const dp_mpsk_receiver_state_t * state,
    void * blob
) 
```



Writes `[header][f64 centre][front-end child][loops child]`, the header tagged with the face's magic (MPSK\_RECEIVER\_STATE\_MAGIC or MPSK\_RECEIVER\_R\_STATE\_MAGIC). The centre travels because [**dp\_mpsk\_receiver\_set\_norm\_freq()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_set_norm_freq) moves it; configuration restored by create (the cascade, its banks, the face) is not packed.




**Parameters:**


* `state` Receiver state. Must be non-NULL. 
* `blob` Destination; at least [**dp\_mpsk\_receiver\_state\_bytes()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_state_bytes) bytes, caller-owned. 




        

<hr>



### function dp\_mpsk\_receiver\_get\_sync\_lock\_drop\_thresh 

_Timing DROP threshold on_ `sync.lock` _. Equal to the declare threshold when the timing loop carries no level hysteresis._
```C++
double dp_mpsk_receiver_get_sync_lock_drop_thresh (
    const dp_mpsk_receiver_state_t * state
) 
```





**Parameters:**


* `state` Receiver state. Must be non-NULL. 



**Returns:**

Timing-loop lock drop threshold. 





        

<hr>



### function dp\_mpsk\_receiver\_get\_sync\_lock\_rule 

_The timing lock decision's whole rule, on_ `sync.lock` _: its two levels and its verify counts, where the timing decision keeps its hysteresis._
```C++
dp_lockdet_rule_t dp_mpsk_receiver_get_sync_lock_rule (
    const dp_mpsk_receiver_state_t * state
) 
```





**Parameters:**


* `state` Receiver state. Must be non-NULL. 



**Returns:**

The rule ([**dp\_lockdet\_rule()**](lockdet__core_8h.md#function-dp_lockdet_rule)). 





        

<hr>



### function dp\_mpsk\_receiver\_get\_sync\_lock\_thresh 

_Timing DECLARE threshold on_ `sync.lock` _, derived by symsync's own (rolloff, esno\_min, pfa, pd) geometry rather than pinned._
```C++
double dp_mpsk_receiver_get_sync_lock_thresh (
    const dp_mpsk_receiver_state_t * state
) 
```





**Parameters:**


* `state` Receiver state. Must be non-NULL. 



**Returns:**

Timing-loop lock declare threshold. 





        

<hr>



### function dp\_mpsk\_receiver\_get\_sync\_locked 

_Binary timing (sync) lock flag: the hysteretic detector on_ `sync.lock` _, under_[_**dp\_mpsk\_receiver\_get\_sync\_lock\_rule()**_](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_get_sync_lock_rule) __ _the decision its two threshold getters describe, and the_`<prefix>.sync.locked` _telemetry probe's value. An indicator only, like the carrier's: it steers no loop and gates no output._
```C++
int dp_mpsk_receiver_get_sync_locked (
    const dp_mpsk_receiver_state_t * state
) 
```





**Parameters:**


* `state` Receiver state. Must be non-NULL. 



**Returns:**

1 while timing lock is declared, else 0 (0 after create and reset). 





        

<hr>



### function dp\_mpsk\_receiver\_get\_timing\_rate 

_Smoothed tracked samples per symbol — departs from the nominal_ `sps` _by exactly the sample-clock offset the timing loop is tracking._
```C++
double dp_mpsk_receiver_get_timing_rate (
    const dp_mpsk_receiver_state_t * state
) 
```





**Parameters:**


* `state` Receiver state. Must be non-NULL. 



**Returns:**

Tracked samples per symbol at the input rate; equals the nominal `sps` after create and reset. 





        

<hr>



### function dp\_mpsk\_receiver\_get\_zeta 

_Loop damping in use — derived_ `1/sqrt(2)` _unless pinned (§8.1)._
```C++
double dp_mpsk_receiver_get_zeta (
    const dp_mpsk_receiver_state_t * state
) 
```





**Parameters:**


* `state` Receiver state. Must be non-NULL. 



**Returns:**

Damping factor shared by the carrier and timing loops. 





        

<hr>



### function dp\_mpsk\_receiver\_reset 

_Re-seed the front end and both loops to their create-time state._ 
```C++
void dp_mpsk_receiver_reset (
    dp_mpsk_receiver_state_t * state
) 
```



Clears the cascade's filter memory, the carrier and timing NCOs, the loop-filter integrators and the lock detectors, and returns the carrier estimate to `init_norm_freq`. The configuration (order, rate, pulse, bandwidths) is untouched, so the same input fed twice around a reset reproduces the same output bit-for-bit.




**Parameters:**


* `state` Must be non-NULL. 
```C++
>>> import numpy as np
>>> from doppler.track import MpskReceiver
>>> rng = np.random.default_rng(0)
>>> idx = rng.integers(0, 4, 300)
>>> tx = np.repeat(np.exp(1j * (2 * np.pi * idx / 4 + np.pi / 4)), 8)
>>> tx = tx.astype(np.complex64)
>>> rx = MpskReceiver(m=4, sps=8, m_out=4)
>>> first = rx.steps(tx)
>>> rx.reset()                                # back to the cold state
>>> np.array_equal(first, rx.steps(tx))       # same input, same output
True
```
 




        

<hr>



### function dp\_mpsk\_receiver\_set\_norm\_freq 

_Retune to_ `val` _cycles/sample: moves the LO centre there and zeroes the loop's residual estimate, so norm\_freq reads back exactly._
```C++
void dp_mpsk_receiver_set_norm_freq (
    dp_mpsk_receiver_state_t * state,
    double val
) 
```



The loop filter's integrator is rewritten to zero and the applied LO command is zeroed; nothing else (timing loop, lock detector, filter memory) is touched. 

**Parameters:**


* `state` Receiver state. Must be non-NULL. 
* `val` New carrier centre, cycles/sample at the input rate (on a real-IF receiver, the IF centre, as for `init_norm_freq`). 




        

<hr>



### function dp\_mpsk\_receiver\_set\_state 

_Restore running state from a blob taken by_ [_**dp\_mpsk\_receiver\_get\_state()**_](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_get_state) _._
```C++
int dp_mpsk_receiver_set_state (
    dp_mpsk_receiver_state_t * state,
    const void * blob
) 
```



The envelope is validated first (magic for this face, version, endian, size); then the front end's child blob and the loops' child blob are restored in that order, each validating its own envelope, and last the carrier centre, with the front end's LO retuned to it as [**dp\_mpsk\_receiver\_set\_norm\_freq()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_set_norm_freq) would. The receiver must have been built with the same face and parameters as the one that produced the blob.




**Parameters:**


* `state` Receiver state. Must be non-NULL. 
* `blob` Source blob, [**dp\_mpsk\_receiver\_state\_bytes()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_state_bytes) bytes. 



**Returns:**

DP\_OK on success, or DP\_ERR\_INVALID if any envelope is rejected. A rejection in the outer envelope leaves `state` untouched; a rejection by the loops' child blob comes after the front end was already restored. 





        

<hr>



### function dp\_mpsk\_receiver\_set\_telemetry 

_Attach (or detach) a telemetry context across the receiver. Registers the receiver's own "&lt;prefix&gt;.lock" probe (the carrier lock EMA), the carrier loop's "&lt;prefix&gt;.car.e" / ".freq" / ".nco" / ".locked", the decided symbol's "&lt;prefix&gt;.sym.i" / ".sym.q", and the symbol-timing loop's "&lt;prefix&gt;.sync.e" / ".ctrl" / ".rate" / ".lock" / ".locked" / ".mu"_  _thirteen probes emitted once per recovered symbol_ _then the front end's AGC under "&lt;prefix&gt;.agc" ("&lt;prefix&gt;.agc.gain\_db" and "&lt;prefix&gt;.agc.level\_db"; see_[_**dp\_agc\_set\_telemetry()**_](agc__core_8h.md#function-dp_agc_set_telemetry) _). Fifteen probes total, all thinned by_`decim` _. Passing NULL detaches everything._
```C++
int dp_mpsk_receiver_set_telemetry (
    dp_mpsk_receiver_state_t * state,
    dp_tlm_t * tlm,
    const char * prefix,
    uint32_t decim
) 
```





**Warning:**

The two AGC probes are NOT at the symbol rate the other thirteen are. That AGC sits pre-terminal in the cascade (RateConverter's tap, ahead of the stage the timing loop steers) and emits once per gain-update event, i.e. every `AGC_DECIM_DEFAULT` samples of that fixed-rate stream  so it reports on a grid that depends on the planned cascade, not on recovered symbols, and a run yields a different number of AGC records than carrier records. Compare the two by TIME, never by record index. This is deliberate: the AGC's bandwidth is quoted in the pre-terminal stream's units precisely so it is not coupled to the loop that is stretching the symbol grid (see [**dp\_RateConverter\_enable\_agc()**](RateConverter__core_8h.md#function-dp_rateconverter_enable_agc)).


Instrumenting it matters because it is FIRST in the chain, and a level error is the one kind no downstream loop can correct for itself: a TED normalises by its own construct-time slope, so it reads a level error as a loop-gain error (A^2 Gardner, A DTTL) with no other reference to catch it. This receiver also makes the AGC the slowest of its three loops by construction  [**mpsk\_rx\_agc\_bn()**](mpsk__rx__loops_8h.md#function-mpsk_rx_agc_bn) derives its bandwidth as a fraction of the slowest loop it feeds, and bn\_agc\_ratio is validated to (0, 1)  but that is a choice of THIS composition, and slowest does not by itself mean longest: settling is set by the bandwidth AND by how far the level starts from the reference, which is unknown at construction. Which is exactly why it has to be measured rather than inferred; the zero-referenced "&lt;prefix&gt;.agc.level\_db" is what makes that possible.


With `agc` = 0 at construction there is no AGC to attach and the two probes are simply absent (fourteen, not sixteen); this still returns DP\_OK.


Setup path, never hot; the context is borrowed and must outlive the attachment (SPSC rules in [**dp\_tlm/dp\_tlm\_core.h**](dp__tlm__core_8h.md)). 

**Parameters:**


* `state` Must be non-NULL. 
* `tlm` Telemetry context to attach, or NULL to detach. 
* `prefix` Probe-name prefix, e.g. "rx". 
* `decim` Emit every decim-th symbol (every decim-th gain update for the two AGC probes); &gt;= 1. 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID when the probe table cannot take the probes (the attach fails whole; everything detached). 
```C++
>>> import numpy as np
>>> from doppler.track import MpskReceiver
>>> from doppler.telemetry import Telemetry
>>> tlm = Telemetry(1 << 14)   # 15 probes x ~512 syms + headroom
>>> rx = MpskReceiver(m=4, sps=4, m_out=2)
>>> rx.set_telemetry(tlm, "rx")
>>> len(tlm.probe_names)
15
>>> rng = np.random.default_rng(7)
>>> syms = (1 - 2 * rng.integers(0, 2, 512)).astype(np.complex64)
>>> x = np.repeat(syms, 4)
>>> _ = rx.steps(x)
>>> recs = tlm.read()
>>> tlm.dropped        # size the ring, or the counts below diverge
0
>>> n_sync = len(recs[recs["probe"] == tlm.probe_id("rx.sync.e")])
>>> n_car = len(recs[recs["probe"] == tlm.probe_id("rx.car.e")])
>>> n_sync > 0 and n_sync == n_car
True
>>> n_agc = len(recs[recs["probe"] == tlm.probe_id("rx.agc.gain_db")])
>>> n_agc > 0 and n_agc != n_sync   # cascade grid, not symbol grid
True
```
 





        

<hr>



### function dp\_mpsk\_receiver\_shadow\_attach 

_Attach a log-only timing estimator ("shadow mode")._ 
```C++
int dp_mpsk_receiver_shadow_attach (
    dp_mpsk_receiver_state_t * s,
    int pulse,
    double beta,
    int span,
    size_t symbols,
    size_t capacity,
    uint64_t rx_id
) 
```



Builds [**dp\_timing\_est\_create\_matched()**](timing__est__core_8h.md#function-dp_timing_est_create_matched) at the receiver's LO rate and runs it on every post-LO sample, one block of `symbols` symbols after another, as dp\_ratesync\_acquire\_block() runs an attempt: the estimator is reset when an attempt starts and its clock then runs on from block to block. Every block is logged. Nothing it computes reaches the receiver: it never seeds, holds or steers a loop.


A receiver reset or a successful state restore logs the block in progress and starts a new attempt. [**dp\_mpsk\_receiver\_set\_norm\_freq()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_set_norm_freq) does not. Replaces a shadow already attached.




**Parameters:**


* `s` Receiver. Must be non-NULL. 
* `pulse` MPSK\_RX\_PULSE\_IANDD or MPSK\_RX\_PULSE\_RRC, as at create. 
* `beta` Root-raised-cosine roll-off, as at create. 
* `span` Root-raised-cosine span, as at create. 
* `symbols` Block length in symbols; 1 or more. 
* `capacity` Blocks the log holds. Later blocks are counted, not stored, and the log is then incomplete. 
* `rx_id` Copied into every block. 



**Returns:**

DP\_OK; DP\_ERR\_INVALID for a zero length or capacity, or an LO estimator that cannot be built (it needs an LO rate of 4 samples a symbol or more); DP\_ERR\_MEMORY when the log cannot. The receiver is unchanged on an error. 





        

<hr>



### function dp\_mpsk\_receiver\_shadow\_blocks 

_The logged blocks, oldest first._ 
```C++
const dp_mpsk_shadow_block_t * dp_mpsk_receiver_shadow_blocks (
    const dp_mpsk_receiver_state_t * s,
    size_t * n
) 
```





**Parameters:**


* `s` Receiver with a shadow attached. 
* `n` Receives their count. 



**Returns:**

The blocks, owned by the shadow. 





        

<hr>



### function dp\_mpsk\_receiver\_shadow\_detach 

_Detach and free the shadow and its log; nothing when none._ 
```C++
void dp_mpsk_receiver_shadow_detach (
    dp_mpsk_receiver_state_t * s
) 
```





**Parameters:**


* `s` Receiver. Must be non-NULL. 




        

<hr>



### function dp\_mpsk\_receiver\_shadow\_dropped 

_Blocks that did not fit the log. Nonzero means the run is incomplete._ 
```C++
uint64_t dp_mpsk_receiver_shadow_dropped (
    const dp_mpsk_receiver_state_t * s
) 
```





**Parameters:**


* `s` Receiver with a shadow attached. 



**Returns:**

Their count. 





        

<hr>



### function dp\_mpsk\_receiver\_shadow\_push 

_Take one input into the shadow estimator. Called by the step functions; not for callers._ 
```C++
void dp_mpsk_receiver_shadow_push (
    dp_mpsk_receiver_state_t * s,
    const void * x,
    size_t size,
    float _Complex lo,
    int n_lo
) 
```





**Parameters:**


* `s` Receiver with a shadow attached. Must be non-NULL. 
* `x` The input sample's bytes. 
* `size` Their count. 
* `lo` The post-LO sample this input produced; read only when `n_lo` is 1. 
* `n_lo` Post-LO samples this input produced, 0 or 1. 




        

<hr>



### function dp\_mpsk\_receiver\_shadow\_scene 

_Label the blocks that end from here on._ 
```C++
void dp_mpsk_receiver_shadow_scene (
    dp_mpsk_receiver_state_t * s,
    const char * label
) 
```





**Parameters:**


* `s` Receiver with a shadow attached. 
* `label` Up to 31 characters are kept. 




        

<hr>



### function dp\_mpsk\_receiver\_shadow\_stop 

_Log the block in progress as unfinished (end DP\_MPSK\_SHADOW\_STOP); call once when the input ends._ 
```C++
void dp_mpsk_receiver_shadow_stop (
    dp_mpsk_receiver_state_t * s
) 
```





**Parameters:**


* `s` Receiver with a shadow attached. 




        

<hr>



### function dp\_mpsk\_receiver\_state\_bytes 

_Size of this receiver's serialized state blob, in bytes._ 
```C++
size_t dp_mpsk_receiver_state_bytes (
    const dp_mpsk_receiver_state_t * state
) 
```



The envelope header, the carrier centre (a double), the front end's child blob and the loops' child blob. Fixed for a given construction (it depends on the face and the planned cascade, not on the stream).




**Parameters:**


* `state` Receiver state. Must be non-NULL. 



**Returns:**

Bytes [**dp\_mpsk\_receiver\_get\_state()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_get_state) writes and [**dp\_mpsk\_receiver\_set\_state()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_set_state) expects. 





        

<hr>



### function dp\_mpsk\_receiver\_steps 

_Demodulate a cf32 block and emit the recovered symbols._ 
```C++
size_t dp_mpsk_receiver_steps (
    dp_mpsk_receiver_state_t * state,
    const float _Complex * x,
    size_t x_len,
    float _Complex * out,
    size_t max_out
) 
```



Runs the per-sample loop (mix + cascade + matched filter, then the carrier and timing loops) over `x` and writes one cf32 symbol per recovered symbol period — roughly `x_len / sps` outputs. Read norm\_freq for the tracked carrier and lock for the carrier lock metric.




**Parameters:**


* `state` Receiver state. Must be non-NULL. 
* `x` Input cf32 samples. 
* `x_len` Number of input samples. 
* `out` Output symbols; caller provides `max_out` capacity. 
* `max_out` Output capacity. 



**Returns:**

Number of symbols written. 
```C++
>>> import numpy as np
>>> from doppler.track import MpskReceiver
>>> rng = np.random.default_rng(0)
>>> idx = rng.integers(0, 4, 3000)                  # QPSK symbols
>>> tx = np.repeat(np.exp(1j * (2 * np.pi * idx / 4 + np.pi / 4)), 8)
>>> tx = tx.astype(np.complex64)                    # 8 samples/symbol
>>> rx = MpskReceiver(m=4, sps=8, m_out=4, bn_carrier=0.02)
>>> sym = rx.steps(tx)                              # blind NDA acquire
>>> sym.size                                        # ~ x_len / sps
2998
>>> rx.lock > 0.8                                   # carrier locked
True
```
 





        

<hr>



### function dp\_mpsk\_receiver\_steps\_max\_out 

_Output-capacity hint for the generated binding's steps()._ 
```C++
size_t dp_mpsk_receiver_steps_max_out (
    dp_mpsk_receiver_state_t * state
) 
```



Always returns 0, which the binding reads as "the input length is a safe
bound": `sps >= m_out >= 2`, so a block never yields more symbols than it has samples.




**Parameters:**


* `state` Receiver state (unused). 



**Returns:**

0. 





        

<hr>



### function dp\_mpsk\_receiver\_steps\_real 

_Demodulate a real f32 block and emit the recovered symbols._ 
```C++
size_t dp_mpsk_receiver_steps_real (
    dp_mpsk_receiver_state_t * state,
    const float * x,
    size_t x_len,
    float _Complex * out,
    size_t max_out
) 
```



[**dp\_mpsk\_receiver\_steps()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_steps) taking real samples: the R2C halfband makes them complex before anything else touches them, and the per-sample body is the same one. Requires a state built by [**dp\_mpsk\_receiver\_create\_real()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_create_real). One cf32 symbol per recovered symbol period, about x\_len / sps of them; the carrier loop locks to one of m phases.




**Parameters:**


* `state` Must be non-NULL. 
* `x` Real f32 input samples. 
* `x_len` Number of input samples. 
* `out` Output symbols; caller provides `max_out` capacity. 
* `max_out` Output capacity. 



**Returns:**

Number of symbols written. 
```C++
>>> import numpy as np
>>> from doppler.track import MpskReceiverR
>>> rng = np.random.default_rng(3)
>>> idx = rng.integers(0, 4, 2400)                  # QPSK symbols
>>> bb = np.repeat(np.exp(2j * np.pi * idx / 4), 32)  # 32 sps
>>> n = np.arange(bb.size)
>>> x = (0.4 * bb * np.exp(2j * np.pi * 0.25 * n)).real  # IF at fs/4
>>> x = np.ascontiguousarray(x.astype(np.float32))
>>> rx = MpskReceiverR(m=4, sps=32, m_out=8, init_norm_freq=0.25)
>>> sym = rx.steps(x)
>>> sym.size                                        # ~ x_len / sps
2398
>>> rx.lock > 0.8                                   # carrier locked
True
```
 





        

<hr>



### function dp\_mpsk\_receiver\_steps\_real\_max\_out 

_Output-capacity hint for the generated binding's steps\_real()._ 
```C++
size_t dp_mpsk_receiver_steps_real_max_out (
    dp_mpsk_receiver_state_t * state
) 
```



Always returns 0, which the binding reads as "the input length is a safe
bound": `sps > 2 * m_out`, so a block never yields more symbols than it has samples.




**Parameters:**


* `state` Receiver state (unused). 



**Returns:**

0. 





        

<hr>



### function mpsk\_receiver\_step\_real\_ted 

_Push one REAL input sample; emit a symbol if it completed one._ 
```C++
JM_FORCEINLINE  JM_HOT int mpsk_receiver_step_real_ted (
    dp_mpsk_receiver_state_t * s,
    float x,
    float _Complex * y_out,
    int ted
) 
```



The real face's composition API — [**mpsk\_receiver\_step\_ted()**](mpsk__receiver__core_8h.md#function-mpsk_receiver_step_ted) behind an R2C halfband. Only the front end and the input type differ; everything after the front end is [**mpsk\_rx\_fold**](mpsk__rx__loops_8h.md#function-mpsk_rx_fold), shared verbatim, which is what makes "the loops behave identically regardless of front end" a claim about one body of code rather than about two.




**Parameters:**


* `s` State, built by [**dp\_mpsk\_receiver\_create\_real()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_create_real). Non-NULL. 
* `x` One real input sample. 
* `y_out` Receives the symbol when the return is 1. 
* `ted` RATESYNC\_TED\_GARDNER or RATESYNC\_TED\_DTTL — pass a literal for a specialised (branch-free) instantiation. 



**Returns:**

1 if a symbol was emitted (into `y_out`), 0 otherwise. 





        

<hr>



### function mpsk\_receiver\_step\_ted 

_Push one input sample; emit a symbol if it completed one._ 
```C++
JM_FORCEINLINE  JM_HOT int mpsk_receiver_step_ted (
    dp_mpsk_receiver_state_t * s,
    float _Complex x,
    float _Complex * y_out,
    int ted
) 
```



The composition API: mixes, decimates and matched-filters `x` through the front end at the loops' current control values, then folds every output it produced into both loops. The cascade rate is `m_out/sps <= 1`, so one input can complete at most two output periods and therefore at most one on-time strobe.




**Parameters:**


* `s` State. Must be non-NULL. 
* `x` One input sample. 
* `y_out` Receives the symbol when the return is 1. 
* `ted` RATESYNC\_TED\_GARDNER or RATESYNC\_TED\_DTTL — pass a literal for a specialised (branch-free) instantiation. 



**Returns:**

1 if a symbol was emitted (into `y_out`), 0 otherwise.




**Note:**

C only, with [**mpsk\_receiver\_step\_real\_ted()**](mpsk__receiver__core_8h.md#function-mpsk_receiver_step_real_ted): both fold through [**mpsk\_rx\_fold()**](mpsk__rx__loops_8h.md#function-mpsk_rx_fold), which is C-only ([**mpsk\_rx\_loops.h**](mpsk__rx__loops_8h.md)). A C++ caller uses [**dp\_mpsk\_receiver\_steps()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_steps). 





        

<hr>
## Macro Definition Documentation





### define MPSK\_RECEIVER\_R\_STATE\_MAGIC 

```C++
#define MPSK_RECEIVER_R_STATE_MAGIC `DP_FOURCC ('M', 'P', 'S', 'R')`
```



State-blob envelope magic for the real-IF face ("MPSR"); a blob from one face is refused by the other at the envelope. 


        

<hr>



### define MPSK\_RECEIVER\_R\_STATE\_VERSION 

```C++
#define MPSK_RECEIVER_R_STATE_VERSION `3u /* v3: packs the carrier centre */`
```



State-blob layout version for the real-IF face. 


        

<hr>



### define MPSK\_RECEIVER\_STATE\_MAGIC 

```C++
#define MPSK_RECEIVER_STATE_MAGIC `DP_FOURCC ('M', 'P', 'S', 'K')`
```



State-blob envelope magic for the complex-input face ("MPSK"). 


        

<hr>



### define MPSK\_RECEIVER\_STATE\_VERSION 

```C++
#define MPSK_RECEIVER_STATE_VERSION `/* multi line expression */`
```



State-blob layout version for the complex-input face. 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/mpsk_receiver/mpsk_receiver_core.h`

