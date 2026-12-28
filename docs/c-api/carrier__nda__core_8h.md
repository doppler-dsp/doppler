

# File carrier\_nda\_core.h



[**FileList**](files.md) **>** [**carrier\_nda**](dir_6eb92e8a380cf8a945db661ecf671c65.md) **>** [**carrier\_nda\_core.h**](carrier__nda__core_8h.md)

[Go to the source code of this file](carrier__nda__core_8h_source.md)

_Non-data-aided (NDA) M-th-power carrier-tracking loop._ [More...](#detailed-description)

* `#include "doppler/boxcar/boxcar_core.h"`
* `#include "doppler/clib_common.h"`
* `#include "doppler/dp_state.h"`
* `#include "doppler/jm_perf.h"`
* `#include "doppler/lo/lo_core.h"`
* `#include "doppler/lockdet/lockdet_core.h"`
* `#include "doppler/loop_filter/loop_filter_core.h"`
* `#include "doppler/state_filter/state_filter_core.h"`
* `#include "doppler/dp_tlm/dp_tlm_core.h"`
* `#include <math.h>`
* `#include "doppler/telemetry/telemetry_core.h"`
* `#include "doppler/detection/detection_core.h"`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md) <br>_NDA M-th-power carrier loop state._  |
| struct | [**dp\_carrier\_nda\_tlm\_t**](structdp__carrier__nda__tlm__t.md) <br>_Telemetry attachment: a borrowed context + this object's probe ids. NULL ctx (the default) means detached — the probe site is then a single predicted-not-taken branch per block loop. Zeroed in state blobs and preserved across set\_state (DP\_DEFINE\_POD\_STATE\_TLM)._  |






















## Public Functions

| Type | Name |
| ---: | :--- |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) [**JM\_HOT**](jm__perf_8h.md#define-jm_hot) int | [**dp\_carrier\_nda\_arm\_step**](#function-dp_carrier_nda_arm_step) ([**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md) \* s, float \_Complex d, double \* pe, double \* lock) <br>_Slide the moving-average arm by one sample; discriminate the output._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) int | [**dp\_carrier\_nda\_block\_step**](#function-dp_carrier_nda_block_step) (float \_Complex z, uint32\_t len, uint32\_t \* n, double \* num, double \* den, double \* ratio) <br>_One look of the block lock: the ratio of sums over disjoint blocks,_ `R = sum(I^2 - Q^2) / sum(I^2 + Q^2)` _, M = 2._ |
|  void | [**dp\_carrier\_nda\_configure\_lock**](#function-dp_carrier_nda_configure_lock) ([**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md) \* state, double up\_thresh, double down\_thresh, uint32\_t n\_up, uint32\_t n\_down) <br>_Re-tune the carrier lock detector's geometry directly._  |
|  [**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md) \* | [**dp\_carrier\_nda\_create**](#function-dp_carrier_nda_create) (double bn, double zeta, double init\_norm\_freq, size\_t sps, int n, int m) <br>_Create an NDA carrier loop instance._  |
|  void | [**dp\_carrier\_nda\_destroy**](#function-dp_carrier_nda_destroy) ([**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md) \* state) <br>_Destroy an NDA carrier loop instance and release all memory._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) void | [**dp\_carrier\_nda\_disc**](#function-dp_carrier_nda_disc) (float \_Complex z, int m, double \* pe, double \* lock) <br>_The M-th-power discriminator on an arm sample, normalized by its own amplitude law._  |
|  double | [**dp\_carrier\_nda\_get\_block\_thresh**](#function-dp_carrier_nda_get_block_thresh) (const [**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md) \* state) <br>_The block lock's threshold on R (0 when the EMA decides)._  |
|  double | [**dp\_carrier\_nda\_get\_bn**](#function-dp_carrier_nda_get_bn) (const [**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md) \* state) <br>_Loop noise bandwidth currently in use._  |
|  double | [**dp\_carrier\_nda\_get\_last\_error**](#function-dp_carrier_nda_get_last_error) (const [**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md) \* state) <br>_Last phase error from the M-th-power discriminator, raw._  |
|  double | [**dp\_carrier\_nda\_get\_lock**](#function-dp_carrier_nda_get_lock) (const [**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md) \* state) <br>_Lock-signal EMA: Re((z/\|z\|)^M) smoothed per sample by DP\_CARRIER\_NDA\_LOCK\_ALPHA._  |
|  double | [**dp\_carrier\_nda\_get\_lock\_interval**](#function-dp_carrier_nda_get_lock_interval) (const [**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md) \* state) <br>_Samples between two decisions of the block lock._  |
|  [**dp\_lockdet\_rule\_t**](structdp__lockdet__rule__t.md) | [**dp\_carrier\_nda\_get\_lock\_rule**](#function-dp_carrier_nda_get_lock_rule) (const [**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md) \* state) <br>_The lock decision's rule (thresholds and verify counts)._  |
|  int | [**dp\_carrier\_nda\_get\_locked**](#function-dp_carrier_nda_get_locked) (const [**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md) \* state) <br>_Current lock decision (1 = locked, 0 = not), with the configured verify-count / hysteresis rule applied (see dp\_carrier\_nda\_configure\_lock)._  |
|  int | [**dp\_carrier\_nda\_get\_m**](#function-dp_carrier_nda_get_m) (const [**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md) \* state) <br>_Constellation order the discriminator strips._  |
|  int | [**dp\_carrier\_nda\_get\_n**](#function-dp_carrier_nda_get_n) (const [**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md) \* state) <br>_Arm-window divisor: the moving average spans sps / n samples._  |
|  double | [**dp\_carrier\_nda\_get\_nco\_freq**](#function-dp_carrier_nda_get_nco_freq) (const [**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md) \* state) <br>_Instantaneous NCO frequency command = centre + full loop-filter output (integ + kp\*e), cycles/sample. Mean rides a ramp with no lag; variance is the loop stress. See the impl for the estimator-vs-command distinction._  |
|  double | [**dp\_carrier\_nda\_get\_nco\_phase\_ahead**](#function-dp_carrier_nda_get_nco_phase_ahead) (const [**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md) \* state, size\_t ahead) <br>_The carrier phase the NCO will apply_ `ahead` _samples from now, with no loop update in between._ |
|  double | [**dp\_carrier\_nda\_get\_norm\_freq**](#function-dp_carrier_nda_get_norm_freq) (const [**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md) \* state) <br>_Tracked carrier frequency: the NCO centre plus the loop's integrated correction (integrator only, smoothed), spread over the update period._  |
|  double | [**dp\_carrier\_nda\_get\_norm\_rate**](#function-dp_carrier_nda_get_norm_rate) (const [**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md) \* state) <br>_The rate the loop has found, cycles per sample per sample._  |
|  int | [**dp\_carrier\_nda\_get\_order**](#function-dp_carrier_nda_get_order) (const [**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md) \* state) <br>_The loop's order._  |
|  double | [**dp\_carrier\_nda\_get\_settle\_time**](#function-dp_carrier_nda_get_settle_time) (const [**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md) \* state) <br>_Samples until the loop has settled from a phase step._  |
|  size\_t | [**dp\_carrier\_nda\_get\_sps**](#function-dp_carrier_nda_get_sps) (const [**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md) \* state) <br>_Samples per symbol the arm window is sized from._  |
|  void | [**dp\_carrier\_nda\_get\_state**](#function-dp_carrier_nda_get_state) (const [**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md) \* state, void \* blob) <br>_Serialize the full loop state into_ `blob` _._ |
|  void | [**dp\_carrier\_nda\_hold**](#function-dp_carrier_nda_hold) ([**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md) \* state) <br>_Hold the loop: the NCO runs on the integrator alone until the next update._  |
|  void | [**dp\_carrier\_nda\_hold\_here**](#function-dp_carrier_nda_hold_here) ([**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md) \* state) <br>_Mark the point a coast returns to: this frequency, and the averages and the lock's block as they are._  |
|  void | [**dp\_carrier\_nda\_init**](#function-dp_carrier_nda_init) ([**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md) \* s, double bn, double zeta, double init\_norm\_freq, size\_t sps, int n, int m) <br>_Initialise an NDA carrier loop in place (no allocation)._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) double | [**dp\_carrier\_nda\_loop\_error**](#function-dp_carrier_nda_loop_error) (double pe) <br>_The discriminator's error as a unit-slope loop takes it: divided by DP\_CARRIER\_NDA\_DISC\_SLOPE. The one place every loop on this discriminator scales it_  __[_**dp\_carrier\_nda\_steer()**_](carrier__nda__core_8h.md#function-dp_carrier_nda_steer) _and MpskReceiver's_[_**dp\_mpsk\_rx\_steer()**_](mpsk__rx__loops_8h.md#function-dp_mpsk_rx_steer) __ _so_`bn` _means the closed loop's noise bandwidth at high SNR for every M (#3224). Dividing by 2 is exact._ |
|  double | [**dp\_carrier\_nda\_max\_norm\_rate**](#function-dp_carrier_nda_max_norm_rate) (const [**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md) \* state, double slope) <br>_The steepest steady rate a second-order loop starts on and holds._  |
|  void | [**dp\_carrier\_nda\_reset**](#function-dp_carrier_nda_reset) ([**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md) \* state) <br>_Re-seed the loop to its create-time frequency/phase; keep config._  |
|  double | [**dp\_carrier\_nda\_rest\_phase**](#function-dp_carrier_nda_rest_phase) (const [**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md) \* state, double rate, double slope) <br>_How far off the signal's phase a loop rests on a steady rate._  |
|  int | [**dp\_carrier\_nda\_set\_block\_lock**](#function-dp_carrier_nda_set_block_lock) ([**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md) \* state, uint32\_t len, double pfa, uint32\_t n\_up, uint32\_t n\_down) <br>_Decide the lock on a block: the ratio of sums over_ `len` _updates, against the exact threshold at_`pfa` _._ |
|  int | [**dp\_carrier\_nda\_set\_bn**](#function-dp_carrier_nda_set_bn) ([**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md) \* state, double val) <br>_Retune bn, keeping zeta. A bn outside_ [_**dp\_loop\_filter\_params\_ok()**_](loop__filter__core_8h.md#function-dp_loop_filter_params_ok) _is refused (_`DP_ERR_INVALID` _) and changes nothing: the gains, their rad-&gt;cycle scale and the reported bn all stay (doppler#2112). As a writable property a refusal raises ValueError (doppler#1987)._ |
|  void | [**dp\_carrier\_nda\_set\_coast**](#function-dp_carrier_nda_set_coast) ([**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md) \* state, int coast) <br>_Hold the loop through a dropout, or run it (the default)._  |
|  int | [**dp\_carrier\_nda\_set\_denominator**](#function-dp_carrier_nda_set_denominator) ([**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md) \* state, double alpha, double gamma\_d) <br>_Choose what divides the phase error: the update's power averaged with weight_ `alpha` _, less the caller's noise power when_`gamma_d` _is set._ |
|  void | [**dp\_carrier\_nda\_set\_norm\_freq**](#function-dp_carrier_nda_set_norm_freq) ([**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md) \* state, double val) <br>_Re-seed the loop at a new carrier frequency._  |
|  int | [**dp\_carrier\_nda\_set\_norm\_rate**](#function-dp_carrier_nda_set_norm_rate) ([**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md) \* state, double val) <br>_Give a third-order loop the rate its carrier moves at._  |
|  int | [**dp\_carrier\_nda\_set\_order**](#function-dp_carrier_nda_set_order) ([**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md) \* state, int order, double bn) <br>_Choose the loop's order: 2, the default, or 3._  |
|  int | [**dp\_carrier\_nda\_set\_rate\_average**](#function-dp_carrier_nda_set_rate_average) ([**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md) \* state, double t\_avg) <br>_Average the rate a coast runs on, over_ `t_avg` _updates._ |
|  int | [**dp\_carrier\_nda\_set\_state**](#function-dp_carrier_nda_set_state) ([**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md) \* state, const void \* blob) <br>_Restore a state written by_ [_**dp\_carrier\_nda\_get\_state()**_](carrier__nda__core_8h.md#function-dp_carrier_nda_get_state) _._ |
|  int | [**dp\_carrier\_nda\_set\_telemetry**](#function-dp_carrier_nda_set_telemetry) ([**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md) \* state, [**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* tlm, const char \* prefix, uint32\_t decim) <br>_Attach (or detach) a telemetry context and register the carrier loop's probes on it. Registers seven probes, a record of each at every update, which is every input sample (use_ `decim` _to thin the stream): "&lt;prefix&gt;.lock" (the lock statistic: the EMA, ~1 when phase-locked, or the last block's R), "&lt;prefix&gt;.e" (the M-th-power phase discriminator — the loop stress), "&lt;prefix&gt;.freq" (the tracked carrier frequency, cycles/sample), "&lt;prefix&gt;.locked" (the verify-counted lockdet decision, 0/1), "&lt;prefix&gt;.nco" (the full NCO command, cycles/sample), "&lt;prefix&gt;.freq\_rate" (the rate in use, cycles/sample^2) and "&lt;prefix&gt;.freq\_rate\_held" (the averaged one a mark would take, the same unit); the last two are 0 at order 2. Passing NULL detaches. Setup path, never hot: call before the producer thread starts stepping; the context is borrowed and must outlive the attachment (SPSC rules in_[_**dp\_tlm/dp\_tlm\_core.h**_](dp__tlm__core_8h.md) _)._ |
|  int | [**dp\_carrier\_nda\_set\_telemetry\_on**](#function-dp_carrier_nda_set_telemetry_on) ([**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md) \* state, [**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* tlm, const char \* prefix, uint32\_t decim, int enable) <br>[_**dp\_carrier\_nda\_set\_telemetry()**_](carrier__nda__core_8h.md#function-dp_carrier_nda_set_telemetry) _for a CarrierNda inside another object: its probes go on an enable that object registered._ |
|  int | [**dp\_carrier\_nda\_set\_update\_period**](#function-dp_carrier_nda_set_update_period) ([**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md) \* state, double t\_upd) <br>_Set the loop's update period:_ `t_upd` _samples a loop update._ |
|  double | [**dp\_carrier\_nda\_settle\_time**](#function-dp_carrier_nda_settle_time) (const [**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md) \* state, double delay) <br>_How long this loop takes to settle from a phase step with a detector delay the owner states, in samples._  |
|  double | [**dp\_carrier\_nda\_start\_share**](#function-dp_carrier_nda_start_share) (double bn, double rate, double freq) <br>_How much of what a third-order loop can start from two errors use up between them: up to 1 it pulls in, past 1 it may not._  |
|  size\_t | [**dp\_carrier\_nda\_state\_bytes**](#function-dp_carrier_nda_state_bytes) (const [**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md) \* state) <br>_Serialized-state byte size._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) [**JM\_HOT**](jm__perf_8h.md#define-jm_hot) void | [**dp\_carrier\_nda\_steer**](#function-dp_carrier_nda_steer) ([**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md) \* s, double pe) <br>_Steer the NCO with a phase error through the loop filter._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) [**JM\_HOT**](jm__perf_8h.md#define-jm_hot) void | [**dp\_carrier\_nda\_steer\_at**](#function-dp_carrier_nda_steer_at) ([**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md) \* s, double pe, int order) <br>[_**dp\_carrier\_nda\_steer()**_](carrier__nda__core_8h.md#function-dp_carrier_nda_steer) _with the loop's order given._ |
|  size\_t | [**dp\_carrier\_nda\_steps**](#function-dp_carrier_nda_steps) ([**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md) \* state, const float \_Complex \* x, size\_t x\_len, float \_Complex \* out, size\_t max\_out) <br>_De-rotate a cf32 block with the recovered carrier and return the de-rotated stream (one output per input sample)._  |
|  size\_t | [**dp\_carrier\_nda\_steps\_max\_out**](#function-dp_carrier_nda_steps_max_out) ([**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md) \* state) <br>_Output capacity hint for_ [_**dp\_carrier\_nda\_steps()**_](carrier__nda__core_8h.md#function-dp_carrier_nda_steps) _: always 0._ |
|  void | [**dp\_carrier\_nda\_tlm\_cols**](#function-dp_carrier_nda_tlm_cols) (const [**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md) \* s, int32\_t \* id, double \* v, size\_t stride, size\_t n) <br>_Name the columns_ [_**dp\_carrier\_nda\_tlm\_row()**_](carrier__nda__core_8h.md#function-dp_carrier_nda_tlm_row) _left and convert them to the probes' units, in place._ |
|  void | [**dp\_carrier\_nda\_tlm\_flush**](#function-dp_carrier_nda_tlm_flush) (const [**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md) \* s) <br>_Report the update just made: a block of one event._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) void | [**dp\_carrier\_nda\_tlm\_row**](#function-dp_carrier_nda_tlm_row) (const [**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md) \* s, double \* v) <br>_The telemetry row of the update just made._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) [**JM\_HOT**](jm__perf_8h.md#define-jm_hot) void | [**dp\_carrier\_nda\_update**](#function-dp_carrier_nda_update) ([**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md) \* s, float \_Complex z, double noise\_pw) <br>_One loop update on a caller's integrate-and-dump_ `z:` _the discriminator with the configured denominator, the configured lock statistic, and the steer._ |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) [**JM\_HOT**](jm__perf_8h.md#define-jm_hot) void | [**dp\_carrier\_nda\_update\_at**](#function-dp_carrier_nda_update_at) ([**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md) \* s, float \_Complex z, double noise\_pw, int order) <br>[_**dp\_carrier\_nda\_update()**_](carrier__nda__core_8h.md#function-dp_carrier_nda_update) _with the loop's order given, as_[_**dp\_carrier\_nda\_steer\_at()**_](carrier__nda__core_8h.md#function-dp_carrier_nda_steer_at) _._ |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) [**JM\_HOT**](jm__perf_8h.md#define-jm_hot) float \_Complex | [**dp\_carrier\_nda\_wipeoff**](#function-dp_carrier_nda_wipeoff) ([**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md) \* s, float \_Complex x) <br>_Per-sample carrier wipe-off: de-rotate_ `x` _by the NCO, advance it._ |
|  void | [**dp\_carrier\_nda\_wipeoff\_block**](#function-dp_carrier_nda_wipeoff_block) ([**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md) \* state, const float \_Complex \* x, size\_t n, float \_Complex \* out) <br>_Wipe the carrier off a block of samples between two updates._  |



























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_CARRIER\_NDA\_BACK\_BN**](carrier__nda__core_8h.md#define-dp_carrier_nda_back_bn)  `5.0`<br>_How long a third-order loop that comes back from a coast holds its rate when lock does not come, in units of_ `1/bn` _updates: the loop's normal pull-in time ("The acquisition contract" above). Held longer, a rate far off keeps the loop from ever pulling in; not held at all, the pull-in itself spoils the rate (native/validation/carrier\_nda\_fade.c)._ |
| define  | [**DP\_CARRIER\_NDA\_BLOCK\_MAX\_LEN**](carrier__nda__core_8h.md#define-dp_carrier_nda_block_max_len)  `10000000u`<br>_The largest block a block lock takes, updates. Its threshold is_ [_**dp\_det\_threshold\_f()**_](detection__core_8h.md#function-dp_det_threshold_f) _'s F(len, len) quantile, a bisection on a continued fraction capped at 300 terms. Against scipy's_`f.isf` _, the threshold r it gives holds to 1e-9 relative at 1e7 and fails outright between 2e8 and 5e8 (r even turns negative at 2^31). A block of 1e7 code periods is about 50 minutes at the 415.1-B-1 point._ |
| define  | [**DP\_CARRIER\_NDA\_DEN\_AVERAGED**](carrier__nda__core_8h.md#define-dp_carrier_nda_den_averaged)  `1`<br>_An average of_ `|z|^2` _(an EMA, booted as a cumulative mean). Its mean is signal plus noise, so the gain is_`gamma/(gamma + 1)` _at update SNR gamma. M = 2 only._ |
| define  | [**DP\_CARRIER\_NDA\_DEN\_LIMITER**](carrier__nda__core_8h.md#define-dp_carrier_nda_den_limiter)  `0`<br>_The denominator in force (the state's_ `den` _, which_[_**dp\_carrier\_nda\_set\_denominator()**_](carrier__nda__core_8h.md#function-dp_carrier_nda_set_denominator) _derives from its arguments): the update's own_`|z|^2` _, a per-update limiter (the default, and the one_[_**dp\_carrier\_nda\_disc()**_](carrier__nda__core_8h.md#function-dp_carrier_nda_disc) _computes). Gain_`E[1/(1 + n/A)]` _, falling with SNR._ |
| define  | [**DP\_CARRIER\_NDA\_DEN\_STEP**](carrier__nda__core_8h.md#define-dp_carrier_nda_den_step)  `13.815510557964274`<br>_The averaged and unit denominators' floor, as a fraction of the update's own_ `|z|^2` _: the denominator is never under_`|z|^2 / this` _, so the error 2IQ over it, at most_`|z|^2` _over it, is never past this in magnitude. Derived from a chosen rate, 1e-6: on noise alone_`|z|^2` _over its mean is exponential,_`P(|z|^2 > x mean) = e^-x` _, so x = -ln(1e-6) engages the floor on one update in 10^6. With a signal the unit form compares_`|z|^2` _with the signal's power_`A^2` _(its denominator's value), the noncentral chi-square tail_`Q_1(sqrt(2 gamma), sqrt(2 x gamma))` _at update SNR gamma: at the 415.1-B-1 floor's window sums, 2.6e-9 at gamma 2.397 (2.2 GHz) and 1.3e-7 at 1.884 (2.8 GHz), under the noise-only rate; the averaged form, against_`A^2 + N` _, 7e-14 and 3e-12. Printed by test\_carrier\_nda\_core.c's 17c through_[_**dp\_marcum\_q()**_](detection__core_8h.md#function-dp_marcum_q) _. Otherwise it engages only on a level step the running average has not yet followed (a burst, a gain step upstream), which the quotient would hand the loop unbounded._ |
| define  | [**DP\_CARRIER\_NDA\_DEN\_UNIT**](carrier__nda__core_8h.md#define-dp_carrier_nda_den_unit)  `2`<br>_That average less the caller's noise power, clamped between avg \* gamma\_d/(gamma\_d + 1) and avg, with gamma\_d the design update SNR: gain 1 where the estimate holds, never above the design point's, never the averaged form's sign. M = 2 only._  |
| define  | [**DP\_CARRIER\_NDA\_DISC\_SLOPE**](carrier__nda__core_8h.md#define-dp_carrier_nda_disc_slope)  `2.0`<br>_The discriminator's slope at lock, error per radian of carrier phase, at every M:_ `sin 2 theta` _at M = 2 and the {1, 1/2, 1/4} scale that makes it 2 at 4 and 8 too._**What has slope 2** _is the raw discriminator output:_[_**dp\_carrier\_nda\_disc()**_](carrier__nda__core_8h.md#function-dp_carrier_nda_disc) _,_`last_error` _, the_`.e` _probe and_[_**dp\_carrier\_nda\_get\_last\_error()**_](carrier__nda__core_8h.md#function-dp_carrier_nda_get_last_error) _._**What the filter is handed** _has slope 1: a loop filter's gains assume the rest of its loop has unit gain (_[_**dp\_loop\_filter\_init()**_](loop__filter__core_8h.md#function-dp_loop_filter_init) _), so the error reaches the filter divided by this, through_[_**dp\_carrier\_nda\_loop\_error()**_](carrier__nda__core_8h.md#function-dp_carrier_nda_loop_error) _, and_`bn` _and_`zeta` _are then the closed loop's (#3224)._ |
| define  | [**DP\_CARRIER\_NDA\_EPS**](carrier__nda__core_8h.md#define-dp_carrier_nda_eps)  `1e-12`<br>_Numerical guard on the arm sample's power \|z\|^2: at or below it (or NaN) the discriminator outputs 0 for both phase error and lock signal (not tunable)._  |
| define  | [**DP\_CARRIER\_NDA\_HOLD\_SHARE**](carrier__nda__core_8h.md#define-dp_carrier_nda_hold_share)  `0.5`<br>_The share of a second-order loop's noise-free limit that it starts on and holds with noise._ [_**dp\_carrier\_nda\_max\_norm\_rate()**_](carrier__nda__core_8h.md#function-dp_carrier_nda_max_norm_rate) _has the evidence._ |
| define  | [**DP\_CARRIER\_NDA\_INV\_2PI**](carrier__nda__core_8h.md#define-dp_carrier_nda_inv_2pi)  `0.15915494309189535 /\* 1 / (2\*pi) \*/`<br>_1/(2\*pi): rad -&gt; cycles scale folded into the loop gains so the loop filter outputs the NCO control in cycles/sample._  |
| define  | [**DP\_CARRIER\_NDA\_LOCK\_ALPHA**](carrier__nda__core_8h.md#define-dp_carrier_nda_lock_alpha)  `0.05`<br>_EMA smoothing (per sample) for the lock metric: alpha = det\_ema\_alpha(0.0, 15.9), giving N\_eff = (2-alpha)/alpha = 39 effective looks (&gt;= the 30-look floor)._  |
| define  | [**DP\_CARRIER\_NDA\_LOCK\_NORM\_SD**](carrier__nda__core_8h.md#define-dp_carrier_nda_lock_norm_sd)  `0.11322770341445956`<br>_Analytic H0 sd of the limited lock statistic AFTER the EMA above: sqrt(Var\_look \* alpha/(2-alpha)) with Var\_look = 1/2 exactly, for every M. A threshold of_ `eta * this` _has per-look Pfa = Q(eta)._ |
| define  | [**DP\_CARRIER\_NDA\_START\_FREQ**](carrier__nda__core_8h.md#define-dp_carrier_nda_start_freq)  `0.38`<br>_The largest frequency error a loop at_ `m` _= 2 pulls in from without a slip, on a steady carrier, in units of_`bn` _cycles an update._[_**dp\_carrier\_nda\_start\_share()**_](carrier__nda__core_8h.md#function-dp_carrier_nda_start_share) _has the evidence._ |
| define  | [**DP\_CARRIER\_NDA\_START\_RATE**](carrier__nda__core_8h.md#define-dp_carrier_nda_start_rate)  `0.1`<br>_The fastest carrier a third-order loop finds by itself, with no frequency error, in units of_ `bn` _^2 cycles an update squared._[_**dp\_carrier\_nda\_start\_share()**_](carrier__nda__core_8h.md#function-dp_carrier_nda_start_share) _has the evidence._ |
| define  | [**DP\_CARRIER\_NDA\_STATE\_MAGIC**](carrier__nda__core_8h.md#define-dp_carrier_nda_state_magic)  `[**DP\_FOURCC**](dp__state_8h.md#define-dp_fourcc) ('C', 'N', 'D', 'A')`<br>_State-blob magic for CarrierNda (FourCC "CNDA")._  |
| define  | [**DP\_CARRIER\_NDA\_STATE\_VERSION**](carrier__nda__core_8h.md#define-dp_carrier_nda_state_version)  `/* multi line expression */`<br>_State-blob layout version (v6: the composer's options)._  |
| define  | [**DP\_CARRIER\_NDA\_TLM\_COLS**](carrier__nda__core_8h.md#define-dp_carrier_nda_tlm_cols)  `7`<br> |

## Detailed Description


A carrier-recovery loop that locks **without data and without symbol timing** — the cold-start / acquisition counterpart to the decision-directed [**dp\_carrier\_mpsk\_state\_t**](structdp__carrier__mpsk__state__t.md) loop. Per sample it de-rotates the input with the integer-phase [**dp\_lo\_state\_t**](structdp__lo__state__t.md) NCO (carrier wipe-off); it filters the de-rotated samples through a free-running I/Q **boxcar moving average** of `sps/n` samples (one output per input sample — no rate change), and on every sample runs the **M-th-power** phase discriminator, filters the error through an embedded [**dp\_loop\_filter\_state\_t**](structdp__loop__filter__state__t.md), and steers the NCO frequency + phase.


Raising the arm sample `z` to the Mth power strips the M-PSK data modulation, leaving M times the carrier phase — so the discriminator is **independent of the data symbols and of symbol timing**. That is what lets it acquire a bare/unmodulated carrier, or a modulated carrier before timing lock. It is the M-fold-ambiguous acquisition aid; a decision-directed loop gives the low-jitter steady state (resolve the M-fold ambiguity downstream).


The M-th power is computed by **repeated complex squaring** (`z²`→`z⁴`→`z⁸`) of the **unit-magnitude** sample `z/|z|`. Each level yields a phase error and a lock signal:
* `phase_error` = `Im((z/|z|)^M)` scaled by `1, ½, ¼` for M = 2, 4, 8 — the scale normalizes the phase-detector gain so the S-curve slope at lock is 2 for every M (one `bn` behaves identically across M).
* `lock_signal` = `Re((z/|z|)^M)` — the M-th power of a **limited** sample, so it is bounded in ±1 and its H0 variance is 1/2 for **every** M. ~1 when phase-locked, zero-mean with no carrier. That M-independence is what makes one `lock_thresh` mean one Pfa at every order; the threshold chain is derived above `DP_CARRIER_NDA_LOCK_ALPHA`. Its EMA (`lock`) is the carrier lock metric. See `docs/design/mpsk.md` §4.2, "Limiting — what makes the
threshold a Pfa", for the derivation.




The block API (dp\_carrier\_nda\_steps) is the Python face and emits the de-rotated sample stream; the JM\_FORCEINLINE [**dp\_carrier\_nda\_wipeoff()**](carrier__nda__core_8h.md#function-dp_carrier_nda_wipeoff)/\_arm\_step()/\_steer() are the same loop's three steps as a C composition API, for a caller that runs the loop inside its own sample loop.




**Note:**

**The input SCALE does not matter, and there is no AGC here.** The discriminator divides out its own amplitude law (`|z|^M`) exactly, so both outputs — and with them the loop gain — are invariant to input scale over the whole float range: measured identical to 6.5e-7 relative from an amplitude of 1e-5 to 1e15, at every M  a few float eps, which is the rounding floor a float detector has and not a level dependence. The measurement is test\_carrier\_nda\_core.c section 9; this file carried a tighter 5e-7 that the test itself had already corrected, so the number here now comes from the thing that runs it. This loop used to embed a slow arm AGC whose only job was to manufacture `|z| = 1` so a raw `Im(z^M)` would behave; that condition no longer has to be manufactured, and the AGC is gone. A receiver needs exactly one AGC, for its own signal path, and not one per detector (`docs/design/mpsk.md` §3.2, "The NDA discriminator +
lock signal").


**SCALE is not Es/N0, and only the first of them is invariant here.** Section 9 scales a clean phasor, so it holds signal and noise in the same ratio; that is homogeneity of degree zero, plus — the reason the test earns its place — a float-RANGE gate, since forming `|z|^M` at the end instead returns 0 below `|z| = 0.032` and NaN above 1e4 at M = 8. It says nothing about level relative to NOISE, and it should not be read as though it did: per-sample division by the instantaneous `|s+n|` is a hard limiter, so the S-curve slope genuinely does depend on Es/N0. That dependence is measured, as loop SNR against the un-normalised form across 0–20 dB and every M, in `docs/design/mpsk.md` §3.2 — the penalty is real at 0–3 dB, where the link cannot be closed anyway, and from ~6 dB up normalising is equal or better. This distinction was read the other way once (gh-795), which is why it is spelled out rather than implied.




**
**

A caller must start the residual carrier inside a window, and there are two separate limits on that window. Which one binds decides whether a violation is obvious or silent, so both belong here rather than only in the design of whatever composes this.


**Loop capture, roughly `k * bn / M`.** Where pull-in is prompt and predictable: `k` is 1/4 for settling within `2/bn` samples (the validation report's §2.5 seeding rule), and a residual inside `bn/M` settles within `5/bn`. This is the tighter bound at every shipped setting and it is the one a caller normally meets. Violating it is LOUD: the tracked frequency walks and `locked` never asserts, which is unmistakable in telemetry.


**The aliasing ceiling, `1/(2M)` cycles per sample.** The discriminator runs once per input sample, so an M-th power folds when the residual advances more than half a cycle per update  i.e. at a residual of `1/(2M)` cyc/sample, with stable false locks spaced `1/M` apart. The M-fold ambiguity is therefore a FREQUENCY ambiguity as well as a phase one. Violating this is SILENT and it is this object's worst failure mode: the loop sits still at the wrong frequency and reports a healthy lock statistic  measured on QPSK at a residual of one quarter the update rate, tracked frequency 2e-6 against a true 0.03125 and a lock statistic of +0.83 against the ~1.0 a real lock reads. Nothing self-referenced detects it: the constellation is stationary, so EVM and blind M2M4 both look clean. It takes an external frequency reference, a sync word, or a coarse estimate seeded through `init_norm_freq`.


**Both scale as `1/M`,** so an 8PSK caller needs four times tighter tuning than BPSK at the same bandwidth. See `docs/design/mpsk.md` §3.4 and §3.5.




**
**

The ceiling is linear in the rate the discriminator updates at, and nothing else in the loop depends on that rate  so it is free margin for whoever picks it. Stepping this object per input sample, which is what dp\_carrier\_nda\_steps does, is the widest setting available and puts the ceiling tens of times beyond loop capture. A composer that instead taps a DECIMATED stream inherits a proportionally tighter ceiling: at two samples per symbol it falls to one symbol rate over M, which is the regime the QPSK false lock above was measured in. The rule for a composition is to choose the tap so the ceiling stays clear of loop capture at every M it supports, which makes the silent failure structurally unreachable and leaves only the loud one.




**
**

`bn` (with `zeta`) is the closed loop's: the discriminator's slope at lock, 2 at every M, is divided out before the loop filter ([**dp\_carrier\_nda\_loop\_error()**](carrier__nda__core_8h.md#function-dp_carrier_nda_loop_error), #3224), so `bn` is the loop's noise bandwidth and `zeta` its damping whenever the discriminator's gain is its high-SNR value. Measured, test\_carrier\_nda\_core.c section 18: 1.00 to 1.04 of `bn` at every M and denominator. At finite SNR the gain falls by what each denominator gives, and the loop's bandwidth and damping with it:
* the limiter (the default): its gain falls with the SNR at the discriminator (0.62 at 3.8 dB a look); there `bn` is the design value of a loop that runs narrower;
* the averaged form: `gamma/(gamma + 1)` at update SNR gamma;
* the unit form: 1, while the caller's noise power holds. Until #3224 the slope went undivided and the loop ran about 1.67 times wider than `bn` said, at a damping near 1.0.






**
**

A composer that runs the loop on its own integrate-and-dump (a despreader's window sum once a code period, say) drives it through the composition API, [**dp\_carrier\_nda\_wipeoff()**](carrier__nda__core_8h.md#function-dp_carrier_nda_wipeoff) once a sample and [**dp\_carrier\_nda\_update()**](carrier__nda__core_8h.md#function-dp_carrier_nda_update) once a sum, and sets up to three options, each off by default, so [**dp\_carrier\_nda\_steps()**](carrier__nda__core_8h.md#function-dp_carrier_nda_steps) and every existing caller are unchanged:
* **the update period**, [**dp\_carrier\_nda\_set\_update\_period()**](carrier__nda__core_8h.md#function-dp_carrier_nda_set_update_period): `bn` becomes per update and the loop's command is spread over the samples of an update, as `Costas` does;
* **the denominator**, [**dp\_carrier\_nda\_set\_denominator()**](carrier__nda__core_8h.md#function-dp_carrier_nda_set_denominator): the phase error over an average of `|z|^2` (the averaged form, gain `gamma/(gamma+1)`), or over that average less the caller's noise power, clamped (the unit form, gain 1), in place of the per-update limiter;
* **a block lock**, [**dp\_carrier\_nda\_set\_block\_lock()**](carrier__nda__core_8h.md#function-dp_carrier_nda_set_block_lock): the ratio of sums `R = sum(I^2 - Q^2) / sum(I^2 + Q^2)` over a block, against the exact Beta threshold at a Pfa, in place of the per-sample EMA. The two M-th-power options are derived at M = 2 only and refused at 4 and 8, whose laws are not derived. The derivation and the numbers at the 415.1-B-1 point are docs/design/async-dsss-receiver.md, "The
pre-despread carrier loop" (in §4.10, the tracking stage).






**
**

[**dp\_carrier\_nda\_set\_order()**](carrier__nda__core_8h.md#function-dp_carrier_nda_set_order) puts a [**dp\_state\_filter\_state\_t**](structdp__state__filter__state__t.md) behind the discriminator in place of the second-order filter, which is the default. The loop then follows a frequency ramp with no steady error and carries it through a dropout. Its owner makes exactly one [**dp\_carrier\_nda\_update()**](carrier__nda__core_8h.md#function-dp_carrier_nda_update) or [**dp\_carrier\_nda\_hold()**](carrier__nda__core_8h.md#function-dp_carrier_nda_hold) every update period: those are its clock. It has a lower gain edge, which the second order has not, so a detector gain far under 1 makes it unstable. docs/design/carrier-nda.md has the design.




**
**

`n` sets the arm window to `sps / n` samples, and the window is not free: the arm averages across data transitions, so its coherent gain after the M-th power falls as the window widens. For the half-symbol arm (`n = 2`) the gain is `1/2 + 1/(M+1)`  5/6 at BPSK, 7/10 at QPSK, 11/18 at 8PSK  against unity for a constant-modulus input. A caller choosing `n` is choosing a sensitivity loss, and the validation report is the evidence for what each choice costs.



```C++
// QPSK NDA carrier loop, 8 samples/symbol, 2-sample moving-average arm
dp_carrier_nda_state_t *c = dp_carrier_nda_create(0.01, 0.707, 0.0, 8, 4, 4);
float _Complex derot[1024];
size_t k = dp_carrier_nda_steps(c, rx, rx_len, derot, 1024);
double f = dp_carrier_nda_get_norm_freq(c); // tracked carrier (cyc/sample)
dp_carrier_nda_destroy(c);
```
 


    
## Public Functions Documentation




### function dp\_carrier\_nda\_arm\_step 

_Slide the moving-average arm by one sample; discriminate the output._ 
```C++
JM_FORCEINLINE  JM_HOT int dp_carrier_nda_arm_step (
    dp_carrier_nda_state_t * s,
    float _Complex d,
    double * pe,
    double * lock
) 
```



The arm is a free-running boxcar **moving average** of the last `arm_len` de-rotated samples — one output per input sample, **no rate change** (not a decimating integrate-and-dump). It updates the running window sum in O(1) (add `d`, subtract the sample leaving the window), runs the M-th-power discriminator on the window average, writes `pe` and `lock`, and returns 1 every call.




**Parameters:**


* `s` Carrier loop state. Must be non-NULL. 
* `d` One de-rotated sample (from dp\_carrier\_nda\_wipeoff). 
* `pe` Receives the phase error. 
* `lock` Receives the lock signal. 



**Returns:**

Always 1 (one discriminator output per input sample). 





        

<hr>



### function dp\_carrier\_nda\_block\_step 

_One look of the block lock: the ratio of sums over disjoint blocks,_ `R = sum(I^2 - Q^2) / sum(I^2 + Q^2)` _, M = 2._
```C++
JM_FORCEINLINE int dp_carrier_nda_block_step (
    float _Complex z,
    uint32_t len,
    uint32_t * n,
    double * num,
    double * den,
    double * ratio
) 
```



On noise `(R + 1) / 2` is Beta(len / 2, len / 2), so the threshold is exact ([**dp\_det\_ratio\_threshold()**](detection__core_8h.md#function-dp_det_ratio_threshold)). This loop's block lock and MpskReceiver's are both this.




**Parameters:**


* `z` The sample, any scale. 
* `len` Looks a block, &gt;= 1. 
* `n` Looks in the block so far; back to 0 when it ends. 
* `num` Its numerator so far, the same. 
* `den` Its denominator so far, the same. 
* `ratio` Written when a block ends: its R, 0 for a block of zeros. 



**Returns:**

1 when this look ends a block, else 0. 





        

<hr>



### function dp\_carrier\_nda\_configure\_lock 

_Re-tune the carrier lock detector's geometry directly._ 
```C++
void dp_carrier_nda_configure_lock (
    dp_carrier_nda_state_t * state,
    double up_thresh,
    double down_thresh,
    uint32_t n_up,
    uint32_t n_down
) 
```



Full lockdet control, mirroring [**dp\_costas\_configure\_lock()**](costas__core_8h.md#function-dp_costas_configure_lock): a split declare/drop threshold pair on the lock-signal EMA (level hysteresis) and both verify counts (time hysteresis). Defaults (0.5/0.4, 64 up / 32 down) start from MpskReceiver's own carrier lock-indicator thresholds, but size n\_up independently: `lock` is a fast per-sample EMA, so consecutive looks are highly autocorrelated and MpskReceiver's own n\_up=8 does not compound the false-declare rate the way it would for independent looks (direct Monte Carlo against a noise-only, no-carrier input found real false locks at n\_up=8; n\_up=64 was the smallest verify count that reliably eliminated them  see carrier\_nda\_core.c's CARRIER\_NDA\_LOCK\_DEFAULT\_\* comment for the exact trial data). A live lock survives the re-tune; the in-flight verify run restarts. It re-tunes the EMA's rule: with a block lock set ([**dp\_carrier\_nda\_set\_block\_lock()**](carrier__nda__core_8h.md#function-dp_carrier_nda_set_block_lock)), it returns to the EMA first, so block\_thresh and the rule in force never disagree.




**Parameters:**


* `state` Must be non-NULL. 
* `up_thresh` Declare threshold on the lock-signal EMA. 
* `down_thresh` Drop threshold; choose &lt;= up\_thresh for level hysteresis. 
* `n_up` Consecutive above-threshold samples to declare; clamped &gt;= 1. 
* `n_down` Consecutive below-threshold samples to drop; clamped &gt;= 1. 
```C++
>>> from doppler.track import CarrierNda
>>> c = CarrierNda(bn=0.01, sps=8, n=4, m=4)
>>> c.locked
False
>>> c.configure_lock(0.6, 0.5, 16, 64)   # tighter declare, slower drop
```
 




        

<hr>



### function dp\_carrier\_nda\_create 

_Create an NDA carrier loop instance._ 
```C++
dp_carrier_nda_state_t * dp_carrier_nda_create (
    double bn,
    double zeta,
    double init_norm_freq,
    size_t sps,
    int n,
    int m
) 
```





**Parameters:**


* `bn` Loop noise bandwidth (default 0.01), of the closed loop at high SNR; it falls with the SNR per arm as the discriminator's gain does. 
* `zeta` Damping factor (default 0.707). 
* `init_norm_freq` Seed carrier frequency, cycles/sample (default 0.0). 
* `sps` Samples per symbol (default 8). 
* `n` MA window divisor: window = sps/n (default 4; spsn==0). 
* `m` Constellation order M, 2/4/8 (default 4 = QPSK). 



**Returns:**

Heap-allocated state, or NULL on invalid args / allocation failure. 




**Note:**

Caller must call [**dp\_carrier\_nda\_destroy()**](carrier__nda__core_8h.md#function-dp_carrier_nda_destroy) when done. 





        

<hr>



### function dp\_carrier\_nda\_destroy 

_Destroy an NDA carrier loop instance and release all memory._ 
```C++
void dp_carrier_nda_destroy (
    dp_carrier_nda_state_t * state
) 
```





**Parameters:**


* `state` May be NULL. 




        

<hr>



### function dp\_carrier\_nda\_disc 

_The M-th-power discriminator on an arm sample, normalized by its own amplitude law._ 
```C++
JM_FORCEINLINE void dp_carrier_nda_disc (
    float _Complex z,
    int m,
    double * pe,
    double * lock
) 
```



Runs the repeated-squaring recursion `z²`→`z⁴`→`z⁸` on the **unit- magnitude** sample `z/|z|` and writes the phase error (= scaled `Im((z/|z|)^M)`) and the lock signal (`Re((z/|z|)^M)`). Both outputs are therefore invariant to the input's scale, which is what lets this loop run with no AGC in front of it — see the amplitude note at the top of this file, and docs/design/mpsk.md §3.2, "The NDA discriminator + lock
signal", for the squaring-loss measurement that says normalizing is equal or better from ~6 dB Es/N0 up: loop SNR against the raw form, 4e5 samples per point, tabulated over 0–20 dB and M = 2/4/8.




**Parameters:**


* `z` Arm moving-average sample (any scale; only its phase is used). 
* `m` Constellation order (2, 4, 8). 
* `pe` Receives the phase error. 
* `lock` Receives the lock signal. 




        

<hr>



### function dp\_carrier\_nda\_get\_block\_thresh 

_The block lock's threshold on R (0 when the EMA decides)._ 
```C++
double dp_carrier_nda_get_block_thresh (
    const dp_carrier_nda_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

The threshold set\_block\_lock() derived, or 0. 





        

<hr>



### function dp\_carrier\_nda\_get\_bn 

_Loop noise bandwidth currently in use._ 
```C++
double dp_carrier_nda_get_bn (
    const dp_carrier_nda_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

bn per update, cycles an update: cycles/sample at the default update period of 1. The create() value or the last one [**dp\_carrier\_nda\_set\_bn()**](carrier__nda__core_8h.md#function-dp_carrier_nda_set_bn) accepted. 





        

<hr>



### function dp\_carrier\_nda\_get\_last\_error 

_Last phase error from the M-th-power discriminator, raw._ 
```C++
double dp_carrier_nda_get_last_error (
    const dp_carrier_nda_state_t * state
) 
```



Im((z/\|z\|)^M) scaled by 1, 1/2, 1/4 for M = 2, 4, 8, which equalizes the S-curve slope across M at DP\_CARRIER\_NDA\_DISC\_SLOPE (2); with an averaged or unit denominator, 2IQ over that denominator, slope 2 at unit amplitude. This is the discriminator's output, as the `.e` probe reads it, NOT what the loop filter is handed: the filter takes it divided by the slope, [**dp\_carrier\_nda\_loop\_error()**](carrier__nda__core_8h.md#function-dp_carrier_nda_loop_error), slope 1.




**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

Dimensionless error, bounded in magnitude by 1 with the limiter and by DP\_CARRIER\_NDA\_DEN\_STEP with the averaged or unit denominator; 0 before the first sample. 





        

<hr>



### function dp\_carrier\_nda\_get\_lock 

_Lock-signal EMA: Re((z/\|z\|)^M) smoothed per sample by DP\_CARRIER\_NDA\_LOCK\_ALPHA._ 
```C++
double dp_carrier_nda_get_lock (
    const dp_carrier_nda_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

Value from -1 to 1; ~1 at lock, zero-mean (sd DP\_CARRIER\_NDA\_LOCK\_NORM\_SD) with no carrier; 0 after create/reset. 





        

<hr>



### function dp\_carrier\_nda\_get\_lock\_interval 

_Samples between two decisions of the block lock._ 
```C++
double dp_carrier_nda_get_lock_interval (
    const dp_carrier_nda_state_t * state
) 
```



A block's updates times the update period: what [**dp\_lockdet\_set\_rates()**](lockdet__core_8h.md#function-dp_lockdet_set_rates) asks for as `interval`, to size the verify counts in time. 

**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

The samples; 0 when the EMA decides, whose decisions repeat one another and are not sized by a count. 
```C++
>>> from doppler.track import CarrierNda
>>> c = CarrierNda(bn=0.005, m=2)
>>> c.lock_interval
0.0
>>> c.set_update_period(3500.0)
>>> c.set_block_lock(34, 1e-3, 3, 7)
>>> c.lock_interval
119000.0
```
 





        

<hr>



### function dp\_carrier\_nda\_get\_lock\_rule 

_The lock decision's rule (thresholds and verify counts)._ 
```C++
dp_lockdet_rule_t dp_carrier_nda_get_lock_rule (
    const dp_carrier_nda_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

The rule the lock detector holds. 





        

<hr>



### function dp\_carrier\_nda\_get\_locked 

_Current lock decision (1 = locked, 0 = not), with the configured verify-count / hysteresis rule applied (see dp\_carrier\_nda\_configure\_lock)._ 
```C++
int dp_carrier_nda_get_locked (
    const dp_carrier_nda_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

1 when locked, 0 otherwise (0 after create/reset). 





        

<hr>



### function dp\_carrier\_nda\_get\_m 

_Constellation order the discriminator strips._ 
```C++
int dp_carrier_nda_get_m (
    const dp_carrier_nda_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

M: 2, 4 or 8, fixed at create. 





        

<hr>



### function dp\_carrier\_nda\_get\_n 

_Arm-window divisor: the moving average spans sps / n samples._ 
```C++
int dp_carrier_nda_get_n (
    const dp_carrier_nda_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

n, fixed at create. 





        

<hr>



### function dp\_carrier\_nda\_get\_nco\_freq 

_Instantaneous NCO frequency command = centre + full loop-filter output (integ + kp\*e), cycles/sample. Mean rides a ramp with no lag; variance is the loop stress. See the impl for the estimator-vs-command distinction._ 
```C++
double dp_carrier_nda_get_nco_freq (
    const dp_carrier_nda_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

Frequency in cycles/sample; the seed frequency until the loop has run. 





        

<hr>



### function dp\_carrier\_nda\_get\_nco\_phase\_ahead 

_The carrier phase the NCO will apply_ `ahead` _samples from now, with no loop update in between._
```C++
double dp_carrier_nda_get_nco_phase_ahead (
    const dp_carrier_nda_state_t * state,
    size_t ahead
) 
```



[**dp\_carrier\_nda\_wipeoff()**](carrier__nda__core_8h.md#function-dp_carrier_nda_wipeoff) advances the NCO by its centre increment plus the loop's control, both fixed between updates, so `ahead` samples on the phase word is that sum `ahead` times, in the NCO's own 32-bit arithmetic: exact for every sample before the next update. A composition holding samples not yet wiped asks this for the phase at the newest one.




**Parameters:**


* `state` Must be non-NULL. 
* `ahead` Samples from the next one to be wiped (0 = that one). 



**Returns:**

Phase in cycles, in [0, 1). 





        

<hr>



### function dp\_carrier\_nda\_get\_norm\_freq 

_Tracked carrier frequency: the NCO centre plus the loop's integrated correction (integrator only, smoothed), spread over the update period._ 
```C++
double dp_carrier_nda_get_norm_freq (
    const dp_carrier_nda_state_t * state
) 
```



Under a frequency ramp a second-order loop's lags the true carrier by the Type-II ramp error, and a third-order one's does not; see [**dp\_carrier\_nda\_get\_nco\_freq()**](carrier__nda__core_8h.md#function-dp_carrier_nda_get_nco_freq) for the full command.




**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

Frequency in cycles/sample; the seed frequency until the loop has run. 





        

<hr>



### function dp\_carrier\_nda\_get\_norm\_rate 

_The rate the loop has found, cycles per sample per sample._ 
```C++
double dp_carrier_nda_get_norm_rate (
    const dp_carrier_nda_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

The rate; 0 at order 2. 





        

<hr>



### function dp\_carrier\_nda\_get\_order 

_The loop's order._ 
```C++
int dp_carrier_nda_get_order (
    const dp_carrier_nda_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

2 or 3. 





        

<hr>



### function dp\_carrier\_nda\_get\_settle\_time 

_Samples until the loop has settled from a phase step._ 
```C++
double dp_carrier_nda_get_settle_time (
    const dp_carrier_nda_state_t * state
) 
```



From then on its phase error stays within 2 % of the step (DP\_LOOP\_FILTER\_SETTLE\_EPS), at either order and with the arm's delay counted. With an update period set, the arm is taken as a sum over that period. It is the loop's answer near lock and with a strong signal: a frequency error to pull in from comes on top, and at a low SNR the discriminator's gain falls and the loop is slower. 

**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

The samples; infinity when `bn` is 0. 
```C++
>>> from doppler.track import CarrierNda
>>> c = CarrierNda(bn=0.005, sps=8, n=4, m=4)
>>> c.settle_time
518.0
>>> c.set_order(3, 0.005)
>>> c.settle_time
1122.0
```
 





        

<hr>



### function dp\_carrier\_nda\_get\_sps 

_Samples per symbol the arm window is sized from._ 
```C++
size_t dp_carrier_nda_get_sps (
    const dp_carrier_nda_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

sps, in samples, fixed at create. 





        

<hr>



### function dp\_carrier\_nda\_get\_state 

_Serialize the full loop state into_ `blob` _._
```C++
void dp_carrier_nda_get_state (
    const dp_carrier_nda_state_t * state,
    void * blob
) 
```



A whole-struct snapshot (config, NCO, loop filter, boxcar arm, lock EMA and detector) with the telemetry attachment zeroed.




**Parameters:**


* `state` Must be non-NULL. 
* `blob` Caller-owned buffer of at least [**dp\_carrier\_nda\_state\_bytes()**](carrier__nda__core_8h.md#function-dp_carrier_nda_state_bytes) bytes. 




        

<hr>



### function dp\_carrier\_nda\_hold 

_Hold the loop: the NCO runs on the integrator alone until the next update._ 
```C++
void dp_carrier_nda_hold (
    dp_carrier_nda_state_t * state
) 
```



[**dp\_carrier\_nda\_steer()**](carrier__nda__core_8h.md#function-dp_carrier_nda_steer) commands `(integ + kp*e) / t_upd` cycles a sample, and [**dp\_carrier\_nda\_wipeoff()**](carrier__nda__core_8h.md#function-dp_carrier_nda_wipeoff) applies that command every sample until the next update: the proportional term `kp*e` is spread over the update's `t_upd` samples, a phase step of `kp*e` in all. A composer that stops updating (a coast, or a period whose update it skips) would otherwise go on applying that step every update interval, a frequency bias of `kp*e / t_upd` for as long as it holds. This sets the command to `integ / t_upd`, the integrator's frequency, as a coast should run. The integrator, the lock and the NCO's phase are unchanged; the next update steers as usual.


At order 3 it is also the filter's update without a measurement, so the frequency moves on by the rate: call it once every period that has no [**dp\_carrier\_nda\_update()**](carrier__nda__core_8h.md#function-dp_carrier_nda_update).




**Parameters:**


* `state` Must be non-NULL. 




        

<hr>



### function dp\_carrier\_nda\_hold\_here 

_Mark the point a coast returns to: this frequency, and the averages and the lock's block as they are._ 
```C++
void dp_carrier_nda_hold_here (
    dp_carrier_nda_state_t * state
) 
```



Call while the loop is known to be on its signal. The updates between the last mark and the loss were made on noise, and set\_coast() undoes them. A retune of the update period carries the mark with it. A new seed, a reset, or a new denominator or lock drops it.


At order 3 the mark is a frequency and a rate, and it moves on by that rate every period, so a coast goes back to where the marked ramp is now. Writing `norm_rate` is a new mark too, at the present frequency.




**Parameters:**


* `state` Must be non-NULL. 
```C++
>>> import numpy as np
>>> from doppler.track import CarrierNda
>>> x = np.exp(2j * np.pi * 0.01 * np.arange(4000)).astype(np.complex64)
>>> loop = CarrierNda(bn=0.01, sps=8, n=4, m=2)
>>> for block in np.split(x, 4):        # as the samples arrive
...     _ = loop.steps(block)
...     if loop.locked:                 # still on the signal: mark it
...         loop.hold_here()
>>> loop.locked, round(loop.norm_freq, 4)
(True, 0.01)
```
 




        

<hr>



### function dp\_carrier\_nda\_init 

_Initialise an NDA carrier loop in place (no allocation)._ 
```C++
void dp_carrier_nda_init (
    dp_carrier_nda_state_t * s,
    double bn,
    double zeta,
    double init_norm_freq,
    size_t sps,
    int n,
    int m
) 
```





**Parameters:**


* `s` State to initialise. Must be non-NULL. 
* `bn` Loop noise bandwidth, cycles/sample (per-sample loop). 
* `zeta` Damping factor (1.0 = critical; 0.707 usual). 
* `init_norm_freq` Seed carrier frequency, cycles/sample. 
* `sps` Samples per symbol. 
* `n` MA window divisor: window = sps/n samples (sps % n == 0, sps/n &lt;= DP\_BOXCAR\_MAX\_LEN). 
* `m` Constellation order M (2, 4, 8).

Unguarded, as the by-value path: the caller checks (bn, zeta) with [**dp\_loop\_filter\_params\_ok()**](loop__filter__core_8h.md#function-dp_loop_filter_params_ok) first. Outside it the loop filter is not written at all  config\_loop refuses and changes nothing  so an in-place init leaves the gains and bn/zeta unset, since seed() zeroes integ (doppler#2103). 


        

<hr>



### function dp\_carrier\_nda\_loop\_error 

_The discriminator's error as a unit-slope loop takes it: divided by DP\_CARRIER\_NDA\_DISC\_SLOPE. The one place every loop on this discriminator scales it_  __[_**dp\_carrier\_nda\_steer()**_](carrier__nda__core_8h.md#function-dp_carrier_nda_steer) _and MpskReceiver's_[_**dp\_mpsk\_rx\_steer()**_](mpsk__rx__loops_8h.md#function-dp_mpsk_rx_steer) __ _so_`bn` _means the closed loop's noise bandwidth at high SNR for every M (#3224). Dividing by 2 is exact._
```C++
JM_FORCEINLINE double dp_carrier_nda_loop_error (
    double pe
) 
```





**Parameters:**


* `pe` The discriminator's output. 



**Returns:**

The error in radians of carrier phase, slope 1 at lock. 





        

<hr>



### function dp\_carrier\_nda\_max\_norm\_rate 

_The steepest steady rate a second-order loop starts on and holds._ 
```C++
double dp_carrier_nda_max_norm_rate (
    const dp_carrier_nda_state_t * state,
    double slope
) 
```



A second-order loop follows a ramp from a phase that is off by a steady angle ([**dp\_carrier\_nda\_rest\_phase()**](carrier__nda__core_8h.md#function-dp_carrier_nda_rest_phase)), and its discriminator gives no more than `1/m` radians of error. Past `slope * ki / m` it has no angle to rest at and slips without end; with noise it slips sooner. This is DP\_CARRIER\_NDA\_HOLD\_SHARE of that:  The share is measured at `m` = 2 with the SNR-true denominator ([**dp\_carrier\_nda\_set\_denominator()**](carrier__nda__core_8h.md#function-dp_carrier_nda_set_denominator)) and a phase variance of 1/200 rad^2, at `bn` from 0.0074 to 0.04. `carrier_nda_fade.c hold` prints it: no slip in 300 runs of 600 s, and no start lost of 4,000 that began within 0.1 `bn` of the carrier. That is the loop's alone: an owner's lock flags may need a lower rate. Nothing is claimed for `m` of 4 or 8, or for a noisier loop. A third-order loop follows a steady rate with no angle and has no limit.




**Parameters:**


* `state` Must be non-NULL. 
* `slope` The detector's slope over the one the loop is designed for, &gt; 0: 1 where the signal and the noise are what [**dp\_carrier\_nda\_set\_denominator()**](carrier__nda__core_8h.md#function-dp_carrier_nda_set_denominator) was told, less where the owner's arm sum loses some of the signal. 



**Returns:**

Cycles per sample per sample, as [**dp\_carrier\_nda\_set\_norm\_rate()**](carrier__nda__core_8h.md#function-dp_carrier_nda_set_norm_rate) takes them; infinity at order 3. 
```C++
#include "doppler/carrier_nda/carrier_nda_core.h"
#include <stdio.h>
int main (void)
{
  dp_carrier_nda_state_t *c
      = dp_carrier_nda_create (0.01, 0.707, 0.0, 8, 1, 2);
  const double top = dp_carrier_nda_max_norm_rate (c, 1.0);
  printf ("%.3f\n", dp_carrier_nda_rest_phase (c, top, 1.0));
  dp_carrier_nda_destroy (c);
  return 0;  // prints 0.262: 15 degrees
}
```
 





        

<hr>



### function dp\_carrier\_nda\_reset 

_Re-seed the loop to its create-time frequency/phase; keep config._ 
```C++
void dp_carrier_nda_reset (
    dp_carrier_nda_state_t * state
) 
```



Restores the object to its post-create state: the carrier NCO is reset to the seed frequency it was constructed with (init\_norm\_freq) with zero phase, the moving-average arm, the loop-filter integrator and the lock EMA are cleared, and the lock detector is dropped. The configured (bn, zeta), the arm geometry (sps, n) and the constellation order m are preserved, so the same object can re-acquire a fresh capture.




**Parameters:**


* `state` Must be non-NULL. 
```C++
>>> import numpy as np
>>> from doppler.track import CarrierNda
>>> c = CarrierNda(bn=0.01, zeta=0.707, init_norm_freq=0.0,
...                sps=8, n=4, m=4)
>>> rng = np.random.default_rng(0)
>>> k = np.arange(40000)
>>> x = (np.exp(2j * np.pi * 0.001 * k) + 0.05 * (
...      rng.standard_normal(k.size)
...      + 1j * rng.standard_normal(k.size))).astype(np.complex64)
>>> _ = c.steps(x)
>>> round(c.norm_freq, 4), round(c.lock, 2)   # acquired the carrier
(0.001, 0.99)
>>> c.reset()
>>> round(c.norm_freq, 4), round(c.lock, 2)   # back to seed, unlocked
(0.0, 0.0)
```
 




        

<hr>



### function dp\_carrier\_nda\_rest\_phase 

_How far off the signal's phase a loop rests on a steady rate._ 
```C++
double dp_carrier_nda_rest_phase (
    const dp_carrier_nda_state_t * state,
    double rate,
    double slope
) 
```



A second-order loop rests where its discriminator's mean output is the rate over `ki`: `asin (m |rate| / (slope ki)) / m`. A lock statistic formed on the loop's output is lower by `cos (m angle)`, so an owner sizes its locks for it. A third-order loop rests at 0.




**Parameters:**


* `state` Must be non-NULL. 
* `rate` Cycles per sample per sample, as [**dp\_carrier\_nda\_set\_norm\_rate()**](carrier__nda__core_8h.md#function-dp_carrier_nda_set_norm_rate) takes them. 
* `slope` As [**dp\_carrier\_nda\_max\_norm\_rate()**](carrier__nda__core_8h.md#function-dp_carrier_nda_max_norm_rate) takes it. 



**Returns:**

The angle's size, radians; NaN for a rate with nowhere to rest. 





        

<hr>



### function dp\_carrier\_nda\_set\_block\_lock 

_Decide the lock on a block: the ratio of sums over_ `len` _updates, against the exact threshold at_`pfa` _._
```C++
int dp_carrier_nda_set_block_lock (
    dp_carrier_nda_state_t * state,
    uint32_t len,
    double pfa,
    uint32_t n_up,
    uint32_t n_down
) 
```



`R = sum(I^2 - Q^2) / sum(I^2 + Q^2)` over a block of updates, dumped once a block. On noise alone `(R + 1)/2` is exactly `Beta(len/2, len/2)`: the block's own total power is the noise reference, so the threshold needs no noise estimate. It is that law's upper `pfa` point, through [**dp\_det\_threshold\_f()**](detection__core_8h.md#function-dp_det_threshold_f) (`R > r` is `X/Y > (1 + r)/(1 - r)` for `X, Y` chi-square on `len` degrees). The decision takes `n_up` blocks above it to declare and `n_down` below it to drop (one threshold, time hysteresis only). `lock` then reads the last block's R.


`len` 0 returns to the per-sample EMA and its default rule ([**dp\_carrier\_nda\_configure\_lock()**](carrier__nda__core_8h.md#function-dp_carrier_nda_configure_lock)'s). M = 2 only. Either way the lock decision restarts unlocked, and the block in progress is cleared.




**Parameters:**


* `state` Must be non-NULL. 
* `len` Updates a block, 2 to DP\_CARRIER\_NDA\_BLOCK\_MAX\_LEN; or 0 for the EMA. 
* `pfa` The false-alarm rate a block, in (0, 1/2): at 1/2 or more the threshold is at or under 0 and the lock declares on noise as often as not. 
* `n_up` Blocks above the threshold to declare; clamped &gt;= 1. 
* `n_down` Blocks below it to drop; clamped &gt;= 1. 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID (nothing changes) for an M other than 2, a `len` of 1 or past DP\_CARRIER\_NDA\_BLOCK\_MAX\_LEN, or a `pfa` out of range. 
```C++
>>> from doppler.track import CarrierNda
>>> c = CarrierNda(bn=0.012, sps=8, n=1, m=2)
>>> c.set_block_lock(31, 1e-3, 2, 3)
>>> round(c.block_thresh, 3)   # the Beta(15.5, 15.5) upper 1e-3 point
0.518
```
 





        

<hr>



### function dp\_carrier\_nda\_set\_bn 

_Retune bn, keeping zeta. A bn outside_ [_**dp\_loop\_filter\_params\_ok()**_](loop__filter__core_8h.md#function-dp_loop_filter_params_ok) _is refused (_`DP_ERR_INVALID` _) and changes nothing: the gains, their rad-&gt;cycle scale and the reported bn all stay (doppler#2112). As a writable property a refusal raises ValueError (doppler#1987)._
```C++
int dp_carrier_nda_set_bn (
    dp_carrier_nda_state_t * state,
    double val
) 
```





**Parameters:**


* `state` Must be non-NULL. 
* `val` New loop noise bandwidth, cycles/sample. 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID if refused (nothing changes). 





        

<hr>



### function dp\_carrier\_nda\_set\_coast 

_Hold the loop through a dropout, or run it (the default)._ 
```C++
void dp_carrier_nda_set_coast (
    dp_carrier_nda_state_t * state,
    int coast
) 
```



On entry the loop goes back to the last hold\_here(), if there is one, and the NCO runs at that integrator's frequency from the phase it has now: the phase at the mark is old, and going back to it would throw away the phase the signal returns on. While held the carrier is still wiped off, and no update is made, so the lock has no new evidence: it is down, and needs its whole count to declare again.


At order 3 the frequency goes on along the marked rate, one [**dp\_carrier\_nda\_hold()**](carrier__nda__core_8h.md#function-dp_carrier_nda_hold) or [**dp\_carrier\_nda\_update()**](carrier__nda__core_8h.md#function-dp_carrier_nda_update) a period. When the coast ends the loop pulls in with that rate held, until lock is declared or for DP\_CARRIER\_NDA\_BACK\_BN `/ bn` updates. A second coast in the same dropout is the first one continued: what the loop did in between is dropped. That holds without a hold\_here() too: a coast then marks where it starts, and the mark lasts until the loop is back, by lock or by that many updates.


Setting the value it already has changes nothing.




**Parameters:**


* `state` Must be non-NULL. 
* `coast` True to hold, False to run. C: nonzero or 0. 
```C++
>>> import numpy as np
>>> from doppler.track import CarrierNda
>>> x = np.exp(2j * np.pi * 0.01 * np.arange(4000)).astype(np.complex64)
>>> rng = np.random.default_rng(1)
>>> noise = rng.standard_normal(4000).astype(np.complex64)
>>> loop = CarrierNda(bn=0.01, sps=8, n=4, m=2)
>>> _ = loop.steps(x)
>>> loop.locked, round(loop.norm_freq, 4)
(True, 0.01)
>>> loop.hold_here()                    # on the signal: mark it
>>> good = loop.norm_freq
>>> _ = loop.steps(noise)               # it is gone, and the loop walks
>>> loop.norm_freq == good
False
>>> loop.set_coast(True)
>>> _ = loop.steps(noise)               # held: no walk
>>> loop.norm_freq == good, loop.locked
(True, False)
>>> loop.set_coast(False)               # it is back
```
 




        

<hr>



### function dp\_carrier\_nda\_set\_denominator 

_Choose what divides the phase error: the update's power averaged with weight_ `alpha` _, less the caller's noise power when_`gamma_d` _is set._
```C++
int dp_carrier_nda_set_denominator (
    dp_carrier_nda_state_t * state,
    double alpha,
    double gamma_d
) 
```



One parametrization covers the three forms:
* `alpha = 1, gamma_d = 0`: one update's own `|z|^2`, the limiter (the default; [**dp\_carrier\_nda\_disc()**](carrier__nda__core_8h.md#function-dp_carrier_nda_disc)'s arithmetic, exactly);
* `alpha < 1, gamma_d = 0`: the average, the averaged form;
* `gamma_d > 0`: the average less the noise, clamped between the design point's signal share, `avg * gamma_d/(gamma_d + 1)`, and the average itself, the unit form. At update SNR `gamma` the limiter's gain falls with the SNR, the averaged form's is `gamma/(gamma + 1)`, and the unit form's is 1 while the caller's noise power holds ([**dp\_carrier\_nda\_update()**](carrier__nda__core_8h.md#function-dp_carrier_nda_update)). The clamp keeps the unit form's gain at most the design point's 1, and its sign the average's, at boot or when the noise estimate is off.




Every form but the limiter is derived at M = 2 only and refused at M = 4 and 8. Setting a form clears the running average; the loop's other state is untouched.




**Parameters:**


* `state` Must be non-NULL. 
* `alpha` The average's EMA weight an update, in (0, 1]: 1/256 at the 415.1-B-1 point, 1 for the limiter. 
* `gamma_d` The design update SNR, linear: &gt; 0 for the unit form, 0 otherwise. 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID (nothing changes) for an `alpha` outside (0, 1], a `gamma_d` negative or not finite, or a form other than the limiter at an M other than 2. 
```C++
>>> from doppler.track import CarrierNda
>>> c = CarrierNda(bn=0.01, sps=8, n=1, m=2)
>>> c.set_denominator(1.0 / 256.0, 2.4)   # the unit form, gamma_d 3.8 dB
>>> c.set_denominator(1.0, 0.0)           # back to the limiter
```
 





        

<hr>



### function dp\_carrier\_nda\_set\_norm\_freq 

_Re-seed the loop at a new carrier frequency._ 
```C++
void dp_carrier_nda_set_norm_freq (
    dp_carrier_nda_state_t * state,
    double val
) 
```



Not a gentle nudge: it resets the loop filter, re-initializes the NCO (phase included) at `val`, clears the moving-average arm, the lock EMA and the lock decision, and makes `val` the frequency a later [**dp\_carrier\_nda\_reset()**](carrier__nda__core_8h.md#function-dp_carrier_nda_reset) returns to. At order 3 it also puts the rate back to 0, so write the frequency first and `norm_rate` after it.




**Parameters:**


* `state` Must be non-NULL. 
* `val` New carrier centre frequency, cycles/sample. 




        

<hr>



### function dp\_carrier\_nda\_set\_norm\_rate 

_Give a third-order loop the rate its carrier moves at._ 
```C++
int dp_carrier_nda_set_norm_rate (
    dp_carrier_nda_state_t * state,
    double val
) 
```



It is the rate a coast runs on until the loop has found one of its own, and the average behind that starts over. The frequency is kept, and it is the hold point from here on, with this rate.


**On a steep ramp the loop has to be told.** With no rate given it finds a slow one by itself and never a fast one. At the CCSDS 415.1 point it pulls in on 29 Hz/s, which is 0.03 `bn`^2 cycles an update squared, and not on the 1,334 and 1,697 Hz/s of an overhead pass, 1.4 and 1.9 `bn`^2. There, a rate within 10 % is enough, and so is one within 100 Hz/s: `carrier_nda_fade.c told` prints the losses.




**Parameters:**


* `state` Must be non-NULL. 
* `val` Cycles per sample per sample: `R / fs^2` for R Hz/s, taken as given, as set\_norm\_freq takes a frequency. 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID (nothing changes) at order 2, which has no rate. 





        

<hr>



### function dp\_carrier\_nda\_set\_order 

_Choose the loop's order: 2, the default, or 3._ 
```C++
int dp_carrier_nda_set_order (
    dp_carrier_nda_state_t * state,
    int order,
    double bn
) 
```



On a live loop. The tracked frequency and the hold point's go with it; the rate starts at 0 going to order 3 and is dropped going to 2. At the order it already has it is a retune to `bn`. Order 3's bandwidth is `bn` too, and `zeta` does not apply to it.


Order 3 is unstable when the detector's gain is under about a quarter of its nominal one, and nothing refuses that. At `m` of 4 and 8 noise alone lowers it so far: the arm sum's SNR has to be above 4.5 dB at 4 and 10.6 dB at 8, which at the CCSDS 415.1 point is an Es/N0 of 5.8 and 11.9 dB. At `m` of 2 with a known SNR it is stable at that point's 4 dB, with 10 dB to spare. `carrier_nda_fade.c need` prints the three.


The rate starts at 0, and on a steep ramp the loop does not find it by itself: give it with [**dp\_carrier\_nda\_set\_norm\_rate()**](carrier__nda__core_8h.md#function-dp_carrier_nda_set_norm_rate), which has the figures.




**Parameters:**


* `state` Must be non-NULL. 
* `order` 2 or 3. 
* `bn` Loop noise bandwidth, as [**dp\_carrier\_nda\_set\_bn()**](carrier__nda__core_8h.md#function-dp_carrier_nda_set_bn). 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID (nothing changes) for another order, or a `bn` either filter refuses: at order 3 it has a largest value, DP\_STATE\_FILTER\_BNT\_MAX. 
```C++
>>> import numpy as np
>>> from doppler.track import CarrierNda
>>> n = np.arange(20000)
>>> x = np.exp(2j * np.pi * (0.001 * n + 0.5 * 2e-7 * n**2))  # a ramp
>>> c = CarrierNda(bn=0.005, sps=8, n=4, m=2)
>>> _ = c.steps(x[:4000].astype(np.complex64))
>>> c.set_order(3, 0.005)
>>> _ = c.steps(x[4000:].astype(np.complex64))
>>> c.order, round(c.norm_rate, 9)     # it has found the ramp
(3, 2e-07)
>>> abs(c.last_error) < 1e-4           # and follows it with no error
True
```
 





        

<hr>



### function dp\_carrier\_nda\_set\_rate\_average 

_Average the rate a coast runs on, over_ `t_avg` _updates._
```C++
int dp_carrier_nda_set_rate_average (
    dp_carrier_nda_state_t * state,
    double t_avg
) 
```



[**dp\_state\_filter\_set\_rate\_average()**](state__filter__core_8h.md#function-dp_state_filter_set_rate_average) on the loop's filter; 0, which is where set\_order() starts it, averages nothing. A long average has less noise and is later on a rate that changes. [**dp\_state\_filter\_coast\_noise()**](state__filter__core_8h.md#function-dp_state_filter_coast_noise) and [**dp\_state\_filter\_coast\_lag()**](state__filter__core_8h.md#function-dp_state_filter_coast_lag) on `sf` give both, in cycles an update.




**Parameters:**


* `state` Must be non-NULL. 
* `t_avg` Updates; finite and &gt;= 0. 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID (nothing changes) at order 2 or for a `t_avg` the filter refuses. 
```C++
>>> import numpy as np
>>> from doppler.track import CarrierNda
>>> rng = np.random.default_rng(3)
>>> n = np.arange(20000)
>>> x = np.exp(2j * np.pi * (0.001 * n + 0.5 * 2e-7 * n**2))  # a ramp
>>> x += 0.5 * (rng.normal(size=n.size) + 1j * rng.normal(size=n.size))
>>> c = CarrierNda(bn=0.005, sps=8, n=4, m=2)
>>> c.set_order(3, 0.005)
>>> c.set_rate_average(4000.0)
>>> _ = c.steps(x.astype(np.complex64))
>>> now = c.norm_rate                  # the rate in use, noise and all
>>> c.set_coast(True)                  # a coast runs on the average
>>> abs(c.norm_rate - 2e-7) < abs(now - 2e-7) / 2
True
```
 





        

<hr>



### function dp\_carrier\_nda\_set\_state 

_Restore a state written by_ [_**dp\_carrier\_nda\_get\_state()**_](carrier__nda__core_8h.md#function-dp_carrier_nda_get_state) _._
```C++
int dp_carrier_nda_set_state (
    dp_carrier_nda_state_t * state,
    const void * blob
) 
```



Restores every field, config included, but keeps the receiver's own telemetry attachment. The payload is decoded into a temporary and checked first, so on rejection `state` is untouched.




**Parameters:**


* `state` Must be non-NULL. 
* `blob` Blob from [**dp\_carrier\_nda\_get\_state()**](carrier__nda__core_8h.md#function-dp_carrier_nda_get_state). 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID on a magic, version, endian or size mismatch or a payload the object's check refuses. 





        

<hr>



### function dp\_carrier\_nda\_set\_telemetry 

_Attach (or detach) a telemetry context and register the carrier loop's probes on it. Registers seven probes, a record of each at every update, which is every input sample (use_ `decim` _to thin the stream): "&lt;prefix&gt;.lock" (the lock statistic: the EMA, ~1 when phase-locked, or the last block's R), "&lt;prefix&gt;.e" (the M-th-power phase discriminator — the loop stress), "&lt;prefix&gt;.freq" (the tracked carrier frequency, cycles/sample), "&lt;prefix&gt;.locked" (the verify-counted lockdet decision, 0/1), "&lt;prefix&gt;.nco" (the full NCO command, cycles/sample), "&lt;prefix&gt;.freq\_rate" (the rate in use, cycles/sample^2) and "&lt;prefix&gt;.freq\_rate\_held" (the averaged one a mark would take, the same unit); the last two are 0 at order 2. Passing NULL detaches. Setup path, never hot: call before the producer thread starts stepping; the context is borrowed and must outlive the attachment (SPSC rules in_[_**dp\_tlm/dp\_tlm\_core.h**_](dp__tlm__core_8h.md) _)._
```C++
int dp_carrier_nda_set_telemetry (
    dp_carrier_nda_state_t * state,
    dp_tlm_t * tlm,
    const char * prefix,
    uint32_t decim
) 
```





**Parameters:**


* `state` Must be non-NULL. 
* `tlm` Telemetry context to attach, or NULL to detach. 
* `prefix` Probe-name prefix, e.g. "car" or "rx.car". 
* `decim` Emit every decim-th update; &gt;= 1. 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID when the probe table cannot take all seven probes (the attach fails whole; everything stays detached). 
```C++
>>> import numpy as np
>>> from doppler.track import CarrierNda
>>> from doppler.telemetry import Telemetry
>>> tlm = Telemetry(1 << 14)
>>> c = CarrierNda(bn=0.01, sps=8, n=4, m=4)
>>> c.set_telemetry(tlm, "car", decim=8)
>>> sorted(tlm.probe_names)
['car.e', 'car.freq', 'car.freq_rate', 'car.freq_rate_held', 'car.lock', 'car.locked', 'car.nco']
>>> x = np.exp(2j * np.pi * 0.005 * np.arange(4096)).astype(
...     np.complex64)
>>> _ = c.steps(x)
>>> recs = tlm.read()
>>> len(recs[recs["probe"] == tlm.probe_id("car.e")]) == 4096 // 8
True
```
 





        

<hr>



### function dp\_carrier\_nda\_set\_telemetry\_on 

[_**dp\_carrier\_nda\_set\_telemetry()**_](carrier__nda__core_8h.md#function-dp_carrier_nda_set_telemetry) _for a CarrierNda inside another object: its probes go on an enable that object registered._
```C++
int dp_carrier_nda_set_telemetry_on (
    dp_carrier_nda_state_t * state,
    dp_tlm_t * tlm,
    const char * prefix,
    uint32_t decim,
    int enable
) 
```



See [**dp\_dll\_set\_telemetry\_on()**](dll__core_8h.md#function-dp_dll_set_telemetry_on), which it is the same as; a composer that updates the loop itself ([**dp\_carrier\_nda\_update()**](carrier__nda__core_8h.md#function-dp_carrier_nda_update)) fills [**dp\_carrier\_nda\_tlm\_row()**](carrier__nda__core_8h.md#function-dp_carrier_nda_tlm_row) into its own rows.




**Parameters:**


* `state` Must be non-NULL. 
* `tlm` Telemetry context to attach, or NULL to detach. 
* `prefix` Probe-name prefix, as there. 
* `decim` Emit every decim-th update; &gt;= 1. 
* `enable` The composer's enable, 0 for the block's, or DP\_TLM\_OWN for what [**dp\_carrier\_nda\_set\_telemetry()**](carrier__nda__core_8h.md#function-dp_carrier_nda_set_telemetry) does. 



**Returns:**

As [**dp\_carrier\_nda\_set\_telemetry()**](carrier__nda__core_8h.md#function-dp_carrier_nda_set_telemetry); also DP\_ERR\_INVALID on an enable the context never issued. 





        

<hr>



### function dp\_carrier\_nda\_set\_update\_period 

_Set the loop's update period:_ `t_upd` _samples a loop update._
```C++
int dp_carrier_nda_set_update_period (
    dp_carrier_nda_state_t * state,
    double t_upd
) 
```



For a composer that updates the loop once a block ([**dp\_carrier\_nda\_update()**](carrier__nda__core_8h.md#function-dp_carrier_nda_update) once a sum, [**dp\_carrier\_nda\_wipeoff()**](carrier__nda__core_8h.md#function-dp_carrier_nda_wipeoff) once a sample). The loop is designed per update: `bn` becomes the noise bandwidth times the update period (`B_L * t_upd / fs`), and the filter's output, a frequency in cycles an update, is spread over the update's samples ([**dp\_carrier\_nda\_steer()**](carrier__nda__core_8h.md#function-dp_carrier_nda_steer)). The frequency readouts follow. The configured `bn` and `zeta` are kept. On a running loop the integrator, which holds cycles an update, is rescaled by the new period over the old, so the tracked frequency (cycles a sample) and the command held for the next sample are unchanged by the call; the NCO and the lock are not touched.


[**dp\_carrier\_nda\_steps()**](carrier__nda__core_8h.md#function-dp_carrier_nda_steps) runs the loop once a sample, so it is defined at the default 1 only: at any other period it writes nothing and returns 0.




**Parameters:**


* `state` Must be non-NULL. 
* `t_upd` Samples an update, finite and &gt;= 1 (it may be fractional: a code period of 2,750.4 samples). 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID (nothing changes) for a period that is not finite or under 1, and at order 3: set the period first, then the order. 
```C++
>>> import numpy as np
>>> from doppler.track import CarrierNda
>>> c = CarrierNda(bn=0.012, sps=8, n=1, m=2)
>>> c.set_update_period(3500.0)   # once a code period of 3,500 samples
>>> len(c.steps(np.ones(8, dtype=np.complex64)))   # steps() is per sample
0
```
 





        

<hr>



### function dp\_carrier\_nda\_settle\_time 

_How long this loop takes to settle from a phase step with a detector delay the owner states, in samples._ 
```C++
double dp_carrier_nda_settle_time (
    const dp_carrier_nda_state_t * state,
    double delay
) 
```



[**dp\_state\_filter\_loop\_settle\_time()**](state__filter__core_8h.md#function-dp_state_filter_loop_settle_time) of the filter in use, at the 2 % every object's `settle_time` is read at (DP\_LOOP\_FILTER\_SETTLE\_EPS). For an owner whose own sums delay the error: [**dp\_carrier\_nda\_get\_settle\_time()**](carrier__nda__core_8h.md#function-dp_carrier_nda_get_settle_time) knows this object's arm alone.




**Parameters:**


* `state` Must be non-NULL. 
* `delay` Detector delay in updates, &gt;= 0, as [**dp\_state\_filter\_loop\_stable()**](state__filter__core_8h.md#function-dp_state_filter_loop_stable) takes it: 0.5 for a sum over one update period. 



**Returns:**

The samples; infinity for a loop that is off or not stable. 





        

<hr>



### function dp\_carrier\_nda\_start\_share 

_How much of what a third-order loop can start from two errors use up between them: up to 1 it pulls in, past 1 it may not._ 
```C++
double dp_carrier_nda_start_share (
    double bn,
    double rate,
    double freq
) 
```



For an owner that starts the loop from an estimate, to decide whether the estimate has to give the rate as well ([**dp\_carrier\_nda\_set\_norm\_rate()**](carrier__nda__core_8h.md#function-dp_carrier_nda_set_norm_rate)). A rate and a frequency error share one budget:  Each at its own limit is not enough: together they are a share of 2, and starts are lost there. Measured at `m` = 2 with the SNR-true denominator ([**dp\_carrier\_nda\_set\_denominator()**](carrier__nda__core_8h.md#function-dp_carrier_nda_set_denominator)) and a phase variance of 1/200 rad^2, at `bn` from 0.0074 to 0.04: `carrier_nda_fade.c norate 1000` lost none of 1,000 starts at any share up to 1. A start inside the budget pulls in; it may slip a cycle on the way, before the loop's lock is declared. Nothing is claimed for `m` of 4 or 8, or for a noisier loop.




**Parameters:**


* `bn` Loop noise bandwidth, &gt; 0, as [**dp\_carrier\_nda\_set\_order()**](carrier__nda__core_8h.md#function-dp_carrier_nda_set_order) takes it. 
* `rate` The rate the loop is not told, cycles an update squared. 
* `freq` The error of the frequency it starts at, cycles an update. 



**Returns:**

The share, &gt;= 0. 
```C++
#include "doppler/carrier_nda/carrier_nda_core.h"
#include <stdio.h>
int main (void)
{
  const double bn = 0.01;
  printf ("%.2f\n", dp_carrier_nda_start_share (bn, 5e-6, 1.9e-3));
  return 0;  // prints 1.00: half of each
}
```
 





        

<hr>



### function dp\_carrier\_nda\_state\_bytes 

_Serialized-state byte size._ 
```C++
size_t dp_carrier_nda_state_bytes (
    const dp_carrier_nda_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL (its contents do not affect the size). 



**Returns:**

Bytes: the [**dp\_state\_hdr\_t**](structdp__state__hdr__t.md) envelope plus the whole struct. 





        

<hr>



### function dp\_carrier\_nda\_steer 

_Steer the NCO with a phase error through the loop filter._ 
```C++
JM_FORCEINLINE  JM_HOT void dp_carrier_nda_steer (
    dp_carrier_nda_state_t * s,
    double pe
) 
```



Filters `pe` and stores the PI filter's output (`integ + kp*pe`, in cycles an update) spread over the update's `t_upd` samples, cycles a sample, as the frequency control the next [**dp\_carrier\_nda\_wipeoff()**](carrier__nda__core_8h.md#function-dp_carrier_nda_wipeoff) feeds the LO. At the default `t_upd` of 1 the division is exact and the control is the filter's output.


At order 3 the state filter takes the error, in cycles, in place of the PI filter. After a coast it does so with its rate held, until lock is declared or for DP\_CARRIER\_NDA\_BACK\_BN `/ bn` updates.




**Parameters:**


* `s` Carrier loop state. Must be non-NULL. 
* `pe` Phase error from the NDA discriminator (dp\_carrier\_nda\_arm\_step). 




        

<hr>



### function dp\_carrier\_nda\_steer\_at 

[_**dp\_carrier\_nda\_steer()**_](carrier__nda__core_8h.md#function-dp_carrier_nda_steer) _with the loop's order given._
```C++
JM_FORCEINLINE  JM_HOT void dp_carrier_nda_steer_at (
    dp_carrier_nda_state_t * s,
    double pe,
    int order
) 
```



For a loop over samples that reads the order once, outside: with a constant 2 none of the third order's code is in it.




**Parameters:**


* `s` Carrier loop state. Must be non-NULL. 
* `pe` Phase error from the NDA discriminator. 
* `order` The loop's own order, [**dp\_carrier\_nda\_get\_order()**](carrier__nda__core_8h.md#function-dp_carrier_nda_get_order). 




        

<hr>



### function dp\_carrier\_nda\_steps 

_De-rotate a cf32 block with the recovered carrier and return the de-rotated stream (one output per input sample)._ 
```C++
size_t dp_carrier_nda_steps (
    dp_carrier_nda_state_t * state,
    const float _Complex * x,
    size_t x_len,
    float _Complex * out,
    size_t max_out
) 
```



Runs the non-data-aided carrier loop over the block: each sample is wiped off by the integer-phase NCO, the de-rotated sample slides the I/Q moving-average arm, and the M-th-power discriminator (which strips the M-PSK data modulation) steers the NCO frequency and phase. Because the discriminator is data- and timing-independent, this acquires the carrier with no symbol timing and no data present — a bare carrier, or a modulated carrier before timing lock. It resolves to one of m carrier phases (M-fold ambiguity, resolved downstream). Read norm\_freq for the tracked carrier (cycles/sample) and lock for the carrier lock metric.




**Parameters:**


* `state` Must be non-NULL. 
* `x` Input samples (average power at or below unity). 
* `x_len` Number of input samples. 
* `out` De-rotated samples, one per input. 
* `max_out` Capacity of `out`. 



**Returns:**

Number of de-rotated samples written to `out` (equals `x_len`); 0, with nothing written, when an update period other than 1 is set ([**dp\_carrier\_nda\_set\_update\_period()**](carrier__nda__core_8h.md#function-dp_carrier_nda_set_update_period)). 
```C++
>>> import numpy as np
>>> from doppler.track import CarrierNda
>>> c = CarrierNda(bn=0.01, zeta=0.707, init_norm_freq=0.0,
...                sps=8, n=4, m=4)
>>> rng = np.random.default_rng(0)
>>> k = np.arange(40000)
>>> x = (np.exp(2j * np.pi * 0.001 * k) + 0.05 * (
...      rng.standard_normal(k.size)
...      + 1j * rng.standard_normal(k.size))).astype(np.complex64)
>>> y = c.steps(x)                 # de-rotated toward DC
>>> y.shape[0]
40000
>>> round(c.norm_freq, 4)          # tracked carrier, cycles/sample
0.001
>>> c.lock > 0.5                    # carrier lock metric, ~1 at lock
True
```
 





        

<hr>



### function dp\_carrier\_nda\_steps\_max\_out 

_Output capacity hint for_ [_**dp\_carrier\_nda\_steps()**_](carrier__nda__core_8h.md#function-dp_carrier_nda_steps) _: always 0._
```C++
size_t dp_carrier_nda_steps_max_out (
    dp_carrier_nda_state_t * state
) 
```



The output is one sample per input, so size `out` to the input length.




**Parameters:**


* `state` Unused. 



**Returns:**

0 (no state-derived bound). 





        

<hr>



### function dp\_carrier\_nda\_tlm\_cols 

_Name the columns_ [_**dp\_carrier\_nda\_tlm\_row()**_](carrier__nda__core_8h.md#function-dp_carrier_nda_tlm_row) _left and convert them to the probes' units, in place._
```C++
void dp_carrier_nda_tlm_cols (
    const dp_carrier_nda_state_t * s,
    int32_t * id,
    double * v,
    size_t stride,
    size_t n
) 
```





**Parameters:**


* `s` Must be non-NULL. 
* `id` Receives the probe id of each column. 
* `v` The first row's first column of this loop. 
* `stride` Values from one row to the next. 
* `n` Rows. 




        

<hr>



### function dp\_carrier\_nda\_tlm\_flush 

_Report the update just made: a block of one event._ 
```C++
void dp_carrier_nda_tlm_flush (
    const dp_carrier_nda_state_t * s
) 
```



For a caller that steps the loop itself. On an enable of its own the event is on the first sample of the last [**dp\_tlm\_event\_take()**](dp__tlm__core_8h.md#function-dp_tlm_event_take). Records "&lt;prefix&gt;.lock" (the lock-signal EMA), "&lt;prefix&gt;.e" (the M-th-power phase discriminator — the loop stress), "&lt;prefix&gt;.freq" (the tracked carrier, NCO centre + integrated correction, cycles/sample) and "&lt;prefix&gt;.locked" (the verify-counted lockdet decision, 0/1) and "&lt;prefix&gt;.nco" (the full NCO command, centre plus `integ + kp*e` spread over the update, cycles/sample: [**dp\_carrier\_nda\_get\_nco\_freq()**](carrier__nda__core_8h.md#function-dp_carrier_nda_get_nco_freq)), and at order 3 "&lt;prefix&gt;.freq\_rate" and "&lt;prefix&gt;.freq\_rate\_held", 0 at order 2. A composer that updates once a block calls this once an update; summed over the update's samples, `.nco` is the phase the LO advanced by.




**Parameters:**


* `s` Must be non-NULL; detached, this does nothing. 




        

<hr>



### function dp\_carrier\_nda\_tlm\_row 

_The telemetry row of the update just made._ 
```C++
JM_FORCEINLINE void dp_carrier_nda_tlm_row (
    const dp_carrier_nda_state_t * s,
    double * v
) 
```



What a kernel leaves of an update: the fields as the loop holds them, a column for each probe in the order of [**dp\_carrier\_nda\_tlm\_cols()**](carrier__nda__core_8h.md#function-dp_carrier_nda_tlm_cols), which names and converts them after the kernel. An object that runs this loop inside its own puts them in its own row.




**Parameters:**


* `s` Must be non-NULL. 
* `v` Receives [**DP\_CARRIER\_NDA\_TLM\_COLS**](carrier__nda__core_8h.md#define-dp_carrier_nda_tlm_cols) values. 




        

<hr>



### function dp\_carrier\_nda\_update 

_One loop update on a caller's integrate-and-dump_ `z:` _the discriminator with the configured denominator, the configured lock statistic, and the steer._
```C++
JM_FORCEINLINE  JM_HOT void dp_carrier_nda_update (
    dp_carrier_nda_state_t * s,
    float _Complex z,
    double noise_pw
) 
```



The composition API's update, for a caller that forms its own arm (a despread window sum, once a code period) and calls [**dp\_carrier\_nda\_wipeoff()**](carrier__nda__core_8h.md#function-dp_carrier_nda_wipeoff) once a sample in between. With every option at its default it is exactly [**dp\_carrier\_nda\_steps()**](carrier__nda__core_8h.md#function-dp_carrier_nda_steps)'s per-sample update: [**dp\_carrier\_nda\_disc()**](carrier__nda__core_8h.md#function-dp_carrier_nda_disc) on `z`, the lock EMA and its decision, the steer.


A held loop ([**dp\_carrier\_nda\_set\_coast()**](carrier__nda__core_8h.md#function-dp_carrier_nda_set_coast)) takes no update: the call does nothing at order 2, and what [**dp\_carrier\_nda\_hold()**](carrier__nda__core_8h.md#function-dp_carrier_nda_hold) does at order 3.



* **The error** is `Im(z^M)` over the configured denominator: `|z|^M` (the limiter, [**dp\_carrier\_nda\_disc()**](carrier__nda__core_8h.md#function-dp_carrier_nda_disc)), the running average of `|z|^2` (averaged, M = 2), or that average less `noise_pw`, clamped (unit, M = 2). The running average takes `z` before it divides, and boots as a cumulative mean: the weight is the larger of 1/n and `den_alpha`.
* **The lock** is the EMA of `Re((z/|z|)^M)` and its decision, or, with a block lock set, the ratio of sums over the block, decided once a block against its threshold.






**Parameters:**


* `s` Carrier loop state. Must be non-NULL. 
* `z` The update's arm sample (any scale). 
* `noise_pw` The noise power in `z's` own units (`E|n|^2` of one update), read by the unit denominator only; pass 0 otherwise. 




        

<hr>



### function dp\_carrier\_nda\_update\_at 

[_**dp\_carrier\_nda\_update()**_](carrier__nda__core_8h.md#function-dp_carrier_nda_update) _with the loop's order given, as_[_**dp\_carrier\_nda\_steer\_at()**_](carrier__nda__core_8h.md#function-dp_carrier_nda_steer_at) _._
```C++
JM_FORCEINLINE  JM_HOT void dp_carrier_nda_update_at (
    dp_carrier_nda_state_t * s,
    float _Complex z,
    double noise_pw,
    int order
) 
```





**Parameters:**


* `s` Carrier loop state. Must be non-NULL. 
* `z` The update's arm sample (any scale). 
* `noise_pw` The noise power in `z's` own units. 
* `order` The loop's own order, [**dp\_carrier\_nda\_get\_order()**](carrier__nda__core_8h.md#function-dp_carrier_nda_get_order). 




        

<hr>



### function dp\_carrier\_nda\_wipeoff 

_Per-sample carrier wipe-off: de-rotate_ `x` _by the NCO, advance it._
```C++
JM_FORCEINLINE  JM_HOT float _Complex dp_carrier_nda_wipeoff (
    dp_carrier_nda_state_t * s,
    float _Complex x
) 
```





**Parameters:**


* `s` Carrier loop state. Must be non-NULL. 
* `x` One input sample. 



**Returns:**

The de-rotated sample to feed the moving-average arm. 





        

<hr>



### function dp\_carrier\_nda\_wipeoff\_block 

_Wipe the carrier off a block of samples between two updates._ 
```C++
void dp_carrier_nda_wipeoff_block (
    dp_carrier_nda_state_t * state,
    const float _Complex * x,
    size_t n,
    float _Complex * out
) 
```



[**dp\_carrier\_nda\_wipeoff()**](carrier__nda__core_8h.md#function-dp_carrier_nda_wipeoff) for a composer that updates once a block, by [**dp\_lo\_mix\_down()**](lo__core_8h.md#function-dp_lo_mix_down): the NCO ends on the same phase word, and each output is within one step of the NCO's phase table of the exact product.




**Parameters:**


* `state` Must be non-NULL. 
* `x` `n` input samples. 
* `n` How many: at most those left before the next update. 
* `out` `n` output samples; must not overlap `x`. 




        

<hr>
## Macro Definition Documentation





### define DP\_CARRIER\_NDA\_BACK\_BN 

_How long a third-order loop that comes back from a coast holds its rate when lock does not come, in units of_ `1/bn` _updates: the loop's normal pull-in time ("The acquisition contract" above). Held longer, a rate far off keeps the loop from ever pulling in; not held at all, the pull-in itself spoils the rate (native/validation/carrier\_nda\_fade.c)._
```C++
#define DP_CARRIER_NDA_BACK_BN `5.0`
```




<hr>



### define DP\_CARRIER\_NDA\_BLOCK\_MAX\_LEN 

_The largest block a block lock takes, updates. Its threshold is_ [_**dp\_det\_threshold\_f()**_](detection__core_8h.md#function-dp_det_threshold_f) _'s F(len, len) quantile, a bisection on a continued fraction capped at 300 terms. Against scipy's_`f.isf` _, the threshold r it gives holds to 1e-9 relative at 1e7 and fails outright between 2e8 and 5e8 (r even turns negative at 2^31). A block of 1e7 code periods is about 50 minutes at the 415.1-B-1 point._
```C++
#define DP_CARRIER_NDA_BLOCK_MAX_LEN `10000000u`
```




<hr>



### define DP\_CARRIER\_NDA\_DEN\_AVERAGED 

_An average of_ `|z|^2` _(an EMA, booted as a cumulative mean). Its mean is signal plus noise, so the gain is_`gamma/(gamma + 1)` _at update SNR gamma. M = 2 only._
```C++
#define DP_CARRIER_NDA_DEN_AVERAGED `1`
```




<hr>



### define DP\_CARRIER\_NDA\_DEN\_LIMITER 

_The denominator in force (the state's_ `den` _, which_[_**dp\_carrier\_nda\_set\_denominator()**_](carrier__nda__core_8h.md#function-dp_carrier_nda_set_denominator) _derives from its arguments): the update's own_`|z|^2` _, a per-update limiter (the default, and the one_[_**dp\_carrier\_nda\_disc()**_](carrier__nda__core_8h.md#function-dp_carrier_nda_disc) _computes). Gain_`E[1/(1 + n/A)]` _, falling with SNR._
```C++
#define DP_CARRIER_NDA_DEN_LIMITER `0`
```




<hr>



### define DP\_CARRIER\_NDA\_DEN\_STEP 

_The averaged and unit denominators' floor, as a fraction of the update's own_ `|z|^2` _: the denominator is never under_`|z|^2 / this` _, so the error 2IQ over it, at most_`|z|^2` _over it, is never past this in magnitude. Derived from a chosen rate, 1e-6: on noise alone_`|z|^2` _over its mean is exponential,_`P(|z|^2 > x mean) = e^-x` _, so x = -ln(1e-6) engages the floor on one update in 10^6. With a signal the unit form compares_`|z|^2` _with the signal's power_`A^2` _(its denominator's value), the noncentral chi-square tail_`Q_1(sqrt(2 gamma), sqrt(2 x gamma))` _at update SNR gamma: at the 415.1-B-1 floor's window sums, 2.6e-9 at gamma 2.397 (2.2 GHz) and 1.3e-7 at 1.884 (2.8 GHz), under the noise-only rate; the averaged form, against_`A^2 + N` _, 7e-14 and 3e-12. Printed by test\_carrier\_nda\_core.c's 17c through_[_**dp\_marcum\_q()**_](detection__core_8h.md#function-dp_marcum_q) _. Otherwise it engages only on a level step the running average has not yet followed (a burst, a gain step upstream), which the quotient would hand the loop unbounded._
```C++
#define DP_CARRIER_NDA_DEN_STEP `13.815510557964274`
```




<hr>



### define DP\_CARRIER\_NDA\_DEN\_UNIT 

_That average less the caller's noise power, clamped between avg \* gamma\_d/(gamma\_d + 1) and avg, with gamma\_d the design update SNR: gain 1 where the estimate holds, never above the design point's, never the averaged form's sign. M = 2 only._ 
```C++
#define DP_CARRIER_NDA_DEN_UNIT `2`
```




<hr>



### define DP\_CARRIER\_NDA\_DISC\_SLOPE 

_The discriminator's slope at lock, error per radian of carrier phase, at every M:_ `sin 2 theta` _at M = 2 and the {1, 1/2, 1/4} scale that makes it 2 at 4 and 8 too._**What has slope 2** _is the raw discriminator output:_[_**dp\_carrier\_nda\_disc()**_](carrier__nda__core_8h.md#function-dp_carrier_nda_disc) _,_`last_error` _, the_`.e` _probe and_[_**dp\_carrier\_nda\_get\_last\_error()**_](carrier__nda__core_8h.md#function-dp_carrier_nda_get_last_error) _._**What the filter is handed** _has slope 1: a loop filter's gains assume the rest of its loop has unit gain (_[_**dp\_loop\_filter\_init()**_](loop__filter__core_8h.md#function-dp_loop_filter_init) _), so the error reaches the filter divided by this, through_[_**dp\_carrier\_nda\_loop\_error()**_](carrier__nda__core_8h.md#function-dp_carrier_nda_loop_error) _, and_`bn` _and_`zeta` _are then the closed loop's (#3224)._
```C++
#define DP_CARRIER_NDA_DISC_SLOPE `2.0`
```




<hr>



### define DP\_CARRIER\_NDA\_EPS 

_Numerical guard on the arm sample's power \|z\|^2: at or below it (or NaN) the discriminator outputs 0 for both phase error and lock signal (not tunable)._ 
```C++
#define DP_CARRIER_NDA_EPS `1e-12`
```




<hr>



### define DP\_CARRIER\_NDA\_HOLD\_SHARE 

_The share of a second-order loop's noise-free limit that it starts on and holds with noise._ [_**dp\_carrier\_nda\_max\_norm\_rate()**_](carrier__nda__core_8h.md#function-dp_carrier_nda_max_norm_rate) _has the evidence._
```C++
#define DP_CARRIER_NDA_HOLD_SHARE `0.5`
```




<hr>



### define DP\_CARRIER\_NDA\_INV\_2PI 

_1/(2\*pi): rad -&gt; cycles scale folded into the loop gains so the loop filter outputs the NCO control in cycles/sample._ 
```C++
#define DP_CARRIER_NDA_INV_2PI `0.15915494309189535 /* 1 / (2*pi) */`
```




<hr>



### define DP\_CARRIER\_NDA\_LOCK\_ALPHA 

_EMA smoothing (per sample) for the lock metric: alpha = det\_ema\_alpha(0.0, 15.9), giving N\_eff = (2-alpha)/alpha = 39 effective looks (&gt;= the 30-look floor)._ 
```C++
#define DP_CARRIER_NDA_LOCK_ALPHA `0.05`
```




<hr>



### define DP\_CARRIER\_NDA\_LOCK\_NORM\_SD 

_Analytic H0 sd of the limited lock statistic AFTER the EMA above: sqrt(Var\_look \* alpha/(2-alpha)) with Var\_look = 1/2 exactly, for every M. A threshold of_ `eta * this` _has per-look Pfa = Q(eta)._
```C++
#define DP_CARRIER_NDA_LOCK_NORM_SD `0.11322770341445956`
```




<hr>



### define DP\_CARRIER\_NDA\_START\_FREQ 

_The largest frequency error a loop at_ `m` _= 2 pulls in from without a slip, on a steady carrier, in units of_`bn` _cycles an update._[_**dp\_carrier\_nda\_start\_share()**_](carrier__nda__core_8h.md#function-dp_carrier_nda_start_share) _has the evidence._
```C++
#define DP_CARRIER_NDA_START_FREQ `0.38`
```




<hr>



### define DP\_CARRIER\_NDA\_START\_RATE 

_The fastest carrier a third-order loop finds by itself, with no frequency error, in units of_ `bn` _^2 cycles an update squared._[_**dp\_carrier\_nda\_start\_share()**_](carrier__nda__core_8h.md#function-dp_carrier_nda_start_share) _has the evidence._
```C++
#define DP_CARRIER_NDA_START_RATE `0.1`
```




<hr>



### define DP\_CARRIER\_NDA\_STATE\_MAGIC 

_State-blob magic for CarrierNda (FourCC "CNDA")._ 
```C++
#define DP_CARRIER_NDA_STATE_MAGIC `DP_FOURCC ('C', 'N', 'D', 'A')`
```




<hr>



### define DP\_CARRIER\_NDA\_STATE\_VERSION 

_State-blob layout version (v6: the composer's options)._ 
```C++
#define DP_CARRIER_NDA_STATE_VERSION `/* multi line expression */`
```




<hr>



### define DP\_CARRIER\_NDA\_TLM\_COLS 

```C++
#define DP_CARRIER_NDA_TLM_COLS `7`
```



Probes of the carrier loop: the columns of its row. 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/carrier_nda/carrier_nda_core.h`

